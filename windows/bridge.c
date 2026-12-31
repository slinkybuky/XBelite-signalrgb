#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <windows.h>
#include <setupapi.h>
#include <stdbool.h>

#include "gip-packet.h"

#define PORT 47652
#define GIP_ENUMERATE 0x40001cd0
#define SINGLETON L"Local\\XBeliteSignalRgbPreview"
#define STOP_EVENT L"Local\\XBeliteSignalRgbPreviewStop"

struct controller {
    HANDLE handle;
    HANDLE io_event;
    uint64_t id;
    uint8_t sequence;
};

static bool finish_io(HANDLE handle, OVERLAPPED *operation, BOOL completed,
                      DWORD *length, DWORD timeout)
{
    if (!completed && GetLastError() != ERROR_IO_PENDING)
        return false;
    if (!completed && WaitForSingleObject(operation->hEvent, timeout) != WAIT_OBJECT_0) {
        CancelIoEx(handle, operation);
        GetOverlappedResult(handle, operation, length, TRUE);
        return false;
    }
    return GetOverlappedResult(handle, operation, length, FALSE) != FALSE;
}

static void close_controller(struct controller *pad)
{
    if (pad->handle != INVALID_HANDLE_VALUE)
        CloseHandle(pad->handle);
    pad->handle = INVALID_HANDLE_VALUE;
    pad->id = 0;
}

static bool one_wired_elite(void)
{
    static const wchar_t prefix[] = L"USB\\VID_045E&PID_0B00\\";
    const int prefix_length = (int)(sizeof(prefix) / sizeof(prefix[0])) - 1;
    HDEVINFO devices = SetupDiGetClassDevsW(NULL, L"USB", NULL,
                                           DIGCF_PRESENT | DIGCF_ALLCLASSES);
    if (devices == INVALID_HANDLE_VALUE)
        return false;

    unsigned matched = 0;
    SP_DEVINFO_DATA device = {.cbSize = sizeof(device)};
    for (DWORD i = 0; SetupDiEnumDeviceInfo(devices, i, &device); i++) {
        wchar_t id[256] = {0};
        if (SetupDiGetDeviceInstanceIdW(devices, &device, id,
                                       (DWORD)(sizeof(id) / sizeof(id[0])), NULL) &&
            CompareStringOrdinal(id, prefix_length, prefix, prefix_length, TRUE) == CSTR_EQUAL)
            matched++;
    }
    SetupDiDestroyDeviceInfoList(devices);
    return matched == 1;
}

static bool find_controller(struct controller *pad)
{
    close_controller(pad);
    if (!one_wired_elite())
        return false;

    pad->handle = CreateFileW(L"\\\\.\\XboxGIP", GENERIC_READ | GENERIC_WRITE,
                              FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                              OPEN_EXISTING, FILE_FLAG_OVERLAPPED, NULL);
    if (pad->handle == INVALID_HANDLE_VALUE)
        return false;

    DWORD length;
    OVERLAPPED announce = {.hEvent = pad->io_event};
    ResetEvent(pad->io_event);
    BOOL completed = DeviceIoControl(pad->handle, GIP_ENUMERATE, NULL, 0, NULL, 0,
                                     &length, &announce);
    if (!finish_io(pad->handle, &announce, completed, &length, 250)) {
        close_controller(pad);
        return false;
    }

    ULONGLONG deadline = GetTickCount64() + 350;
    while (GetTickCount64() < deadline) {
        uint8_t packet[4096];
        OVERLAPPED read = {.hEvent = pad->io_event};
        ResetEvent(pad->io_event);
        completed = ReadFile(pad->handle, packet, (DWORD)sizeof(packet), &length, &read);
        if (!finish_io(pad->handle, &read, completed, &length, 80))
            continue;

        uint64_t id = elite_hello_id(packet, length);
        if (!id)
            continue;
        if (pad->id && pad->id != id) {
            close_controller(pad);
            return false;
        }
        pad->id = id;
    }

    if (!pad->id) {
        close_controller(pad);
        return false;
    }
    pad->sequence = 1;
    return true;
}

static bool send_gip(struct controller *pad, uint8_t command, uint8_t flags,
                     const uint8_t *payload, uint8_t length)
{
    uint8_t packet[GIP_HEADER_SIZE + 5];
    make_gip_packet(packet, pad->id, command, flags, pad->sequence, payload, length);
    pad->sequence = (uint8_t)(pad->sequence % 255u + 1u);

    DWORD written;
    DWORD packet_length = GIP_HEADER_SIZE + (DWORD)length;
    OVERLAPPED write = {.hEvent = pad->io_event};
    ResetEvent(pad->io_event);
    BOOL completed = WriteFile(pad->handle, packet, packet_length, &written, &write);
    return finish_io(pad->handle, &write, completed, &written, 120) &&
           written == packet_length;
}

static bool send_color(struct controller *pad, const uint8_t *rgb, bool unlock)
{
    if (unlock) {
        const uint8_t enable[] = {3};
        if (!send_gip(pad, 0x4d, 0x10, enable, sizeof(enable)))
            return false;
    }

    uint8_t preview[] = {1, 0, 0, 0, 0};
    if (rgb) {
        preview[0] = 0;
        memcpy(preview + 2, rgb, 3);
    }
    return send_gip(pad, 0x0e, 0x00, preview, sizeof(preview));
}

static int stop_bridge(void)
{
    HANDLE stop = OpenEventW(EVENT_MODIFY_STATE, FALSE, STOP_EVENT);
    if (!stop)
        return 0;
    SetEvent(stop);
    CloseHandle(stop);
    HANDLE mutex = OpenMutexW(SYNCHRONIZE | MUTEX_MODIFY_STATE, FALSE, SINGLETON);
    if (!mutex)
        return 0;
    DWORD result = WaitForSingleObject(mutex, 3000);
    if (result == WAIT_OBJECT_0 || result == WAIT_ABANDONED)
        ReleaseMutex(mutex);
    CloseHandle(mutex);
    return result == WAIT_TIMEOUT ? 1 : 0;
}

static int run_bridge(HANDLE stop)
{
    WSADATA winsock;
    if (WSAStartup(MAKEWORD(2, 2), &winsock))
        return 1;

    SOCKET server = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    struct controller pad = {
        .handle = INVALID_HANDLE_VALUE,
        .io_event = CreateEventW(NULL, TRUE, FALSE, NULL),
    };
    struct sockaddr_in address = {.sin_family = AF_INET, .sin_port = htons(PORT)};
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    u_long nonblocking = 1;
    BOOL exclusive = TRUE;
    int result = 1;
    if (server == INVALID_SOCKET || !pad.io_event ||
        setsockopt(server, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, (const char *)&exclusive,
                   sizeof(exclusive)) == SOCKET_ERROR ||
        ioctlsocket(server, FIONBIO, &nonblocking) == SOCKET_ERROR ||
        bind(server, (const struct sockaddr *)&address, sizeof(address)) == SOCKET_ERROR)
        goto cleanup;

    ULONGLONG expires = 0;
    ULONGLONG refresh_at = 0;
    ULONGLONG retry_at = 0;
    ULONGLONG check_at = 0;
    ULONGLONG next_send = 0;
    uint8_t desired[3], previous[3];
    bool active = false;
    result = 0;

    while (WaitForSingleObject(stop, 0) == WAIT_TIMEOUT) {
        fd_set ready;
        FD_ZERO(&ready);
        FD_SET(server, &ready);
        struct timeval wait = {.tv_usec = 20000};
        if (select(0, &ready, NULL, NULL, &wait) == SOCKET_ERROR) {
            result = 1;
            break;
        }

        ULONGLONG now = GetTickCount64();
        /* Keep the latest frame if input accumulated during a driver call. */
        for (unsigned i = 0; i < 64; i++) {
            char packet[8];
            int size = recv(server, packet, sizeof(packet), 0);
            if (size == SOCKET_ERROR) {
                if (WSAGetLastError() == WSAEMSGSIZE)
                    continue;
                break;
            }
            if (size == 3) {
                memcpy(desired, packet, sizeof(desired));
                expires = now + 2000;
            } else if (size == 7 && memcmp(packet, "restore", 7) == 0) {
                expires = 0;
            }
        }

        if (now >= expires) {
            if (active)
                send_color(&pad, NULL, false);
            active = false;
            close_controller(&pad);
            continue;
        }

        if (pad.handle == INVALID_HANDLE_VALUE) {
            if (now < retry_at)
                continue;
            retry_at = now + 1500;
            if (!find_controller(&pad))
                continue;
            check_at = now + 2000;
        } else if (now >= check_at) {
            check_at = now + 2000;
            if (!one_wired_elite()) {
                if (active)
                    send_color(&pad, NULL, false);
                active = false;
                close_controller(&pad);
                continue;
            }
        }

        bool unlock = !active || now >= refresh_at;
        if (now < next_send || (!unlock && !memcmp(desired, previous, sizeof(desired))))
            continue;

        next_send = now + 32;
        if (!send_color(&pad, desired, unlock)) {
            active = false;
            close_controller(&pad);
            continue;
        }
        if (unlock)
            refresh_at = now + 500;
        active = true;
        memcpy(previous, desired, sizeof(previous));
    }

    if (active)
        send_color(&pad, NULL, false);

cleanup:
    close_controller(&pad);
    if (pad.io_event)
        CloseHandle(pad.io_event);
    if (server != INVALID_SOCKET)
        closesocket(server);
    WSACleanup();
    return result;
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE previous, wchar_t *args, int show)
{
    (void)instance;
    (void)previous;
    (void)show;
    if (lstrcmpW(args, L"--stop") == 0)
        return stop_bridge();

    HANDLE mutex = CreateMutexW(NULL, TRUE, SINGLETON);
    if (!mutex)
        return 1;
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        CloseHandle(mutex);
        return 0;
    }

    HANDLE stop = CreateEventW(NULL, TRUE, FALSE, STOP_EVENT);
    int result = stop ? run_bridge(stop) : 1;
    if (stop)
        CloseHandle(stop);
    ReleaseMutex(mutex);
    CloseHandle(mutex);
    return result;
}
