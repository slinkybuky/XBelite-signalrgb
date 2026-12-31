#define WIN32_LEAN_AND_MEAN
#include "restart-signalrgb.h"

#include <commctrl.h>
#include <restartmanager.h>
#include <shellapi.h>
#include <shlobj.h>
#include <strsafe.h>
#include <tlhelp32.h>

#define TITLE L"XBelite SignalRGB"
#define RESTART_BUTTON 100

static DWORD find_signalrgb(void)
{
    DWORD session;
    if (!ProcessIdToSessionId(GetCurrentProcessId(), &session))
        return 0;

    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE)
        return 0;

    PROCESSENTRY32W entry = {.dwSize = sizeof(entry)};
    DWORD pid = 0;
    for (BOOL valid = Process32FirstW(snapshot, &entry); valid; valid = Process32NextW(snapshot, &entry)) {
        DWORD current_session;
        if (lstrcmpiW(entry.szExeFile, L"SignalRgb.exe") == 0 &&
            ProcessIdToSessionId(entry.th32ProcessID, &current_session) && current_session == session) {
            pid = entry.th32ProcessID;
            break;
        }
    }
    CloseHandle(snapshot);
    return pid;
}

static void request_quit(HANDLE process, DWORD pid)
{
    RM_UNIQUE_PROCESS app = {.dwProcessId = pid};
    FILETIME exit_time, kernel, user;
    if (!GetProcessTimes(process, &app.ProcessStartTime, &exit_time, &kernel, &user))
        return;

    DWORD session;
    WCHAR key[CCH_RM_SESSION_KEY + 1];
    if (RmStartSession(&session, 0, key) != ERROR_SUCCESS)
        return;

    if (RmRegisterResources(session, 0, NULL, 1, &app, 0, NULL) == ERROR_SUCCESS) {
        RM_PROCESS_INFO info;
        UINT needed = 0, count = 1;
        DWORD reason = 0;
        if (RmGetList(session, &needed, &count, &info, &reason) == ERROR_SUCCESS &&
            count == 1 && info.Process.dwProcessId == pid && reason == 0)
            RmShutdown(session, 0, NULL);
    }
    RmEndSession(session);
}

struct wait_state {
    HANDLE process;
    BOOL exited;
    BOOL timed_out;
};

static HRESULT CALLBACK wait_callback(HWND dialog, UINT event, WPARAM elapsed, LPARAM data, LONG_PTR state)
{
    (void)data;
    struct wait_state *wait = (struct wait_state *)state;
    if (event == TDN_TIMER) {
        wait->exited = WaitForSingleObject(wait->process, 0) == WAIT_OBJECT_0;
        wait->timed_out = elapsed >= 30000;
        if (wait->exited || wait->timed_out)
            SendMessageW(dialog, TDM_CLICK_BUTTON, IDCANCEL, 0);
    }
    return S_OK;
}

static BOOL wait_for_exit(HANDLE process)
{
    if (WaitForSingleObject(process, 0) == WAIT_OBJECT_0)
        return TRUE;

    struct wait_state state = {.process = process};
    TASKDIALOGCONFIG wait = {
        .cbSize = sizeof(wait),
        .dwFlags = TDF_CALLBACK_TIMER | TDF_ALLOW_DIALOG_CANCELLATION,
        .dwCommonButtons = TDCBF_CANCEL_BUTTON,
        .pszWindowTitle = TITLE,
        .pszMainInstruction = L"Waiting for SignalRGB to close",
        .pszContent = L"If SignalRGB is still open, choose Quit from its system tray icon. "
                      L"Setup will reopen it once it exits.",
        .pfCallback = wait_callback,
        .lpCallbackData = (LONG_PTR)&state,
    };
    if (FAILED(TaskDialogIndirect(&wait, NULL, NULL, NULL)) || state.timed_out) {
        MessageBoxW(NULL, L"SignalRGB is still running. Quit it from its system tray icon and reopen it.",
                    TITLE, MB_OK | MB_ICONWARNING);
    }
    return state.exited;
}

static BOOL launch_signalrgb(const wchar_t *previous_path)
{
    if (find_signalrgb())
        return TRUE;

    wchar_t local[MAX_PATH], launcher[MAX_PATH];
    if (SUCCEEDED(SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA, NULL, SHGFP_TYPE_CURRENT, local)) &&
        SUCCEEDED(StringCchPrintfW(launcher, ARRAYSIZE(launcher), L"%s\\VortxEngine\\SignalRgbLauncher.exe", local)) &&
        GetFileAttributesW(launcher) != INVALID_FILE_ATTRIBUTES &&
        (INT_PTR)ShellExecuteW(NULL, L"open", launcher, NULL, NULL, SW_SHOWNORMAL) > 32)
        return TRUE;

    if (*previous_path && GetFileAttributesW(previous_path) != INVALID_FILE_ATTRIBUTES) {
        wchar_t folder[MAX_PATH];
        if (SUCCEEDED(StringCchCopyW(folder, ARRAYSIZE(folder), previous_path))) {
            wchar_t *last = wcsrchr(folder, L'\\');
            if (last)
                *last = L'\0';
            return (INT_PTR)ShellExecuteW(NULL, L"open", previous_path, NULL, last ? folder : NULL,
                                          SW_SHOWNORMAL) > 32;
        }
    }
    return FALSE;
}

void offer_signalrgb_restart(BOOL uninstall)
{
    const TASKDIALOG_BUTTON restart = {RESTART_BUTTON, L"&Restart SignalRGB"};
    TASKDIALOGCONFIG done = {
        .cbSize = sizeof(done),
        .dwFlags = TDF_ALLOW_DIALOG_CANCELLATION | TDF_POSITION_RELATIVE_TO_WINDOW,
        .dwCommonButtons = TDCBF_CLOSE_BUTTON,
        .pszWindowTitle = TITLE,
        .pszMainInstruction = uninstall ? L"Uninstallation complete" : L"Installation complete",
        .pszContent = uninstall ? L"Restart SignalRGB to unload the plugin." :
            L"Restart SignalRGB to load the plugin. To remove it later, search the Start menu for Uninstall XBelite SignalRGB.",
        .cButtons = 1,
        .pButtons = &restart,
        .nDefaultButton = IDCLOSE,
    };
    int clicked = IDCLOSE;
    if (FAILED(TaskDialogIndirect(&done, &clicked, NULL, NULL))) {
        MessageBoxW(NULL, L"Restart SignalRGB to apply the changes.", TITLE, MB_OK | MB_ICONINFORMATION);
        return;
    }
    if (clicked != RESTART_BUTTON)
        return;

    wchar_t previous_path[MAX_PATH] = {0};
    DWORD pid = find_signalrgb();
    if (pid) {
        HANDLE process = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
        if (!process) {
            MessageBoxW(NULL, L"Setup could not access SignalRGB. Quit it from the tray and reopen it.",
                        TITLE, MB_OK | MB_ICONWARNING);
            return;
        }
        DWORD length = ARRAYSIZE(previous_path);
        if (!QueryFullProcessImageNameW(process, 0, previous_path, &length))
            previous_path[0] = L'\0';
        request_quit(process, pid);
        BOOL closed = wait_for_exit(process);
        CloseHandle(process);
        if (!closed)
            return;
    }

    if (!launch_signalrgb(previous_path))
        MessageBoxW(NULL, L"SignalRGB could not be reopened. Open it from the Start menu.",
                    TITLE, MB_OK | MB_ICONWARNING);
}

#ifdef XBELITE_UNINSTALL_RESTART
int WINAPI wWinMain(HINSTANCE instance, HINSTANCE previous, LPWSTR args, int show)
{
    (void)instance;
    (void)previous;
    (void)args;
    (void)show;
    offer_signalrgb_restart(TRUE);
    return 0;
}
#endif
