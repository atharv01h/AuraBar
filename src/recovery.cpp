#include "app.h"
namespace
{
HANDLE watcher = nullptr;
HANDLE dismiss = nullptr;
void releaseWatcher()
{
    if (dismiss)
    {
        SetEvent(dismiss);
        CloseHandle(dismiss);
        dismiss = nullptr;
    }
    if (watcher)
    {
        WaitForSingleObject(watcher, 500);
        CloseHandle(watcher);
        watcher = nullptr;
    }
}
auto marker()
{
    return dataDir() / L"restore.pending";
}
bool autoHide()
{
    APPBARDATA d{sizeof d};
    return (SHAppBarMessage(ABM_GETSTATE, &d) & ABS_AUTOHIDE) != 0;
}
bool change(HWND h, bool on)
{
    APPBARDATA d{sizeof d};
    d.hWnd = h;
    d.lParam = on ? ABS_AUTOHIDE : 0;
    SHAppBarMessage(ABM_SETSTATE, &d);
    return autoHide() == on;
}
bool pending()
{
    return GetFileAttributesW(marker().c_str()) != INVALID_FILE_ATTRIBUTES;
}
bool repair(HWND h)
{
    if (!pending())
        return true;
    if (!GetShellWindow() || !change(h, false))
        return false;
    return DeleteFileW(marker().c_str()) != FALSE;
}
} // namespace
int watch(DWORD pid)
{
    HANDLE parent = OpenProcess(SYNCHRONIZE, FALSE, pid);
    if (!parent)
        return 1;
    auto eventName = L"Local\\AuraBar.Guard." + to_wstring(pid);
    HANDLE ready = OpenEventW(EVENT_MODIFY_STATE, FALSE, eventName.c_str());
    if (!ready)
    {
        CloseHandle(parent);
        return 2;
    }
    HANDLE stop = OpenEventW(SYNCHRONIZE, FALSE, (eventName + L".Stop").c_str());
    if (!stop)
    {
        CloseHandle(ready);
        CloseHandle(parent);
        return 2;
    }
    SetEvent(ready);
    CloseHandle(ready);
    HANDLE targets[]{parent, stop};
    auto result = WaitForMultipleObjects(2, targets, FALSE, INFINITE);
    CloseHandle(parent);
    CloseHandle(stop);
    if (result == WAIT_OBJECT_0 + 1)
        return 0;
    if (!pending())
        return 0;
    auto h = CreateWindowW(L"STATIC", L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, module(), nullptr);
    bool ok = false;
    for (int n = 0; n < 12 && !ok; n++)
    {
        ok = repair(h);
        if (!ok)
            Sleep(500);
    }
    DestroyWindow(h);
    return ok ? 0 : 3;
}
bool replace(HWND h)
{
    if (app.testing || app.replacing || !GetShellWindow())
        return false;
    if (!confirm(h, L"Use AuraBar as the primary bar for this session?\n\nWindows auto-hide will be enabled. "
                    L"Move to the screen edge for Explorer. Exit AuraBar or press Ctrl + Alt + Shift + R to "
                    L"restore the prior state."))
        return false;
    if (autoHide())
    {
        app.replacing = true;
        return true;
    }
    if (!GetPropW(app.main, L"Emergency"))
    {
        warn(h, L"Recovery shortcut unavailable. Staying in Companion mode.");
        return false;
    }
    if (pending())
    {
        warn(h, L"Restore the previous taskbar change before enabling replacement.");
        return false;
    }
    releaseWatcher();
    auto id = to_wstring(GetCurrentProcessId());
    auto eventName = L"Local\\AuraBar.Guard." + id;
    HANDLE ready = CreateEventW(nullptr, TRUE, FALSE, eventName.c_str());
    if (!ready || GetLastError() == ERROR_ALREADY_EXISTS)
    {
        if (ready)
            CloseHandle(ready);
        return false;
    }
    dismiss = CreateEventW(nullptr, TRUE, FALSE, (eventName + L".Stop").c_str());
    if (!dismiss || GetLastError() == ERROR_ALREADY_EXISTS)
    {
        if (dismiss)
            CloseHandle(dismiss);
        dismiss = nullptr;
        CloseHandle(ready);
        return false;
    }
    auto path = binary().wstring(), cmd = L"\"" + path + L"\" --watch " + id;
    PROCESS_INFORMATION pi{};
    STARTUPINFOW si{sizeof si};
    bool ok = CreateProcessW(path.c_str(), cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si,
                             &pi) != FALSE;
    if (ok)
    {
        ok = WaitForSingleObject(ready, 4000) == WAIT_OBJECT_0 &&
             WaitForSingleObject(pi.hProcess, 0) == WAIT_TIMEOUT;
        CloseHandle(pi.hThread);
        watcher = pi.hProcess;
    }
    CloseHandle(ready);
    std::error_code ec;
    fs::create_directories(dataDir(), ec);
    if (ok && !ec)
    {
        auto file = CreateFileW(marker().c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                                FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file != INVALID_HANDLE_VALUE)
        {
            DWORD n = 0;
            ok = WriteFile(file, "restore", 7, &n, nullptr) && n == 7 && FlushFileBuffers(file);
            CloseHandle(file);
            if (ok && change(app.main, true))
            {
                app.replacing = true;
                return true;
            }
            repair(app.main);
        }
    }
    if (!pending())
        releaseWatcher();
    warn(h, L"Recovery or auto-hide could not be verified. Staying in Companion mode.");
    return false;
}
void restore()
{
    if (app.testing)
        return;
    app.replacing = false;
    if (repair(app.main))
        releaseWatcher();
    else if (!app.quitting)
        warn(app.main, L"Could not verify restoration. Open Windows Settings > Personalization > Taskbar > "
                       L"Taskbar behaviors to check auto-hide.");
}
void recoveryOnStartup()
{
    if (!app.testing && pending())
        restore();
}
