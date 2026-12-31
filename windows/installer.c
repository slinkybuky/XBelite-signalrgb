#ifndef UNICODE
#define UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <strsafe.h>

#define TITLE L"XBelite SignalRGB"
#define SETUP_RESOURCE 101

static BOOL extract_setup(HINSTANCE instance, const wchar_t *path)
{
    HRSRC resource = FindResourceW(instance, MAKEINTRESOURCEW(SETUP_RESOURCE), RT_RCDATA);
    if (!resource)
        return FALSE;

    HGLOBAL payload = LoadResource(instance, resource);
    if (!payload)
        return FALSE;

    const void *data = LockResource(payload);
    DWORD size = SizeofResource(instance, resource);
    if (!data || !size)
        return FALSE;

    HANDLE file = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE)
        return FALSE;

    DWORD count = 0;
    BOOL written = WriteFile(file, data, size, &count, NULL);
    CloseHandle(file);
    return written && count == size;
}

static DWORD run_setup(const wchar_t *path, BOOL advanced)
{
    wchar_t command[MAX_PATH + 80];
    const wchar_t *options = advanced ? L"/NORESTART" : L"/SILENT /NORESTART";
    if (FAILED(StringCchPrintfW(command, ARRAYSIZE(command), L"\"%s\" %s", path, options)))
        return ERROR_INSUFFICIENT_BUFFER;

    STARTUPINFOW startup = {.cb = sizeof(startup)};
    PROCESS_INFORMATION process = {0};
    if (!CreateProcessW(path, command, NULL, NULL, FALSE, 0, NULL, NULL, &startup, &process))
        return GetLastError();

    DWORD status = ERROR_GEN_FAILURE;
    WaitForSingleObject(process.hProcess, INFINITE);
    GetExitCodeProcess(process.hProcess, &status);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return status;
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE previous, wchar_t *args, int show)
{
    (void)previous;
    (void)show;
    BOOL advanced = lstrcmpiW(args, L"/advanced") == 0;
    if (!advanced && MessageBoxW(NULL,
        L"Install Xbox Elite Series 2 lighting for SignalRGB using your Documents folder?"
        L"\n\nOpen Uninstall XBelite SignalRGB from the Start menu to remove it later.",
        TITLE, MB_OKCANCEL | MB_ICONQUESTION) != IDOK)
        return 0;

    wchar_t temp[MAX_PATH], folder[MAX_PATH], setup[MAX_PATH];
    DWORD length = GetTempPathW(ARRAYSIZE(temp), temp);
    DWORD status = ERROR_PATH_NOT_FOUND;
    if (length && length < ARRAYSIZE(temp) && GetTempFileNameW(temp, L"xbl", 0, folder)) {
        if (DeleteFileW(folder) && CreateDirectoryW(folder, NULL)) {
            if (SUCCEEDED(StringCchPrintfW(setup, ARRAYSIZE(setup), L"%s\\setup.exe", folder))) {
                if (extract_setup(instance, setup))
                    status = run_setup(setup, advanced);
                DeleteFileW(setup);
            }
            RemoveDirectoryW(folder);
        }
    }

    if (status) {
        if (status != 2) /* Inno Setup returns 2 when the user cancels before installation. */
            MessageBoxW(NULL, L"Setup could not complete the installation.", TITLE, MB_OK | MB_ICONERROR);
        return 1;
    }
    MessageBoxW(NULL, L"Installation complete. Restart SignalRGB to load the plugin.\n\n"
        L"To remove it later, search the Start menu for Uninstall XBelite SignalRGB.",
        TITLE, MB_OK | MB_ICONINFORMATION);
    return 0;
}
