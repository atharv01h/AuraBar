#include "app.h"
#include "hub.h"
#include "devices.h"
#include "experience.h"
#include <powrprof.h>
#include <wincrypt.h>
namespace
{
bool spawn(const wstring& name, const wstring& args)
{
    wchar_t sys[MAX_PATH]{};
    if (!GetSystemDirectoryW(sys, MAX_PATH))
        return false;
    auto path = wstring(sys) + L"\\" + name;
    auto cmd = L"\"" + path + L"\" " + args;
    STARTUPINFOW si{sizeof si};
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(path.c_str(), cmd.data(), nullptr, nullptr, FALSE, CREATE_NEW_CONSOLE, nullptr, sys,
                        &si, &pi))
        return false;
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}
bool action(HWND h, const Item& item)
{
    auto& a = item.id;
    if (a.size() == 5 && a.starts_with(L"hub:") && a[4] >= '0' && a[4] <= '7')
    {
        hub::open(a[4] - '0');
        return true;
    }
    if (a == L"downloads")
    {
        auto path = known(FOLDERID_Downloads);
        if (!local(path))
            return false;
        openItem(h, Item(L"Downloads", path, L"Folder", Kind::Folder));
        return true;
    }
    if (app.testing)
        return false;
    if (a == L"snip")
    {
        systemShortcut('S');
        return true;
    }
    if (a == L"tasks")
        return spawn(L"taskmgr.exe", L"");
    if (a == L"clearclip")
    {
        if (!confirm(h,
                     L"Clear the current Windows clipboard? Pinned items and Windows history stay separate."))
            return true;
        if (!OpenClipboard(h))
            return false;
        bool ok = EmptyClipboard();
        CloseClipboard();
        return ok;
    }
    if (a == L"cancelpower")
    {
        bool cancelled = KillTimer(app.main, 70);
        MessageBoxW(h, cancelled ? L"Reminder cancelled." : L"No pending AuraBar shutdown.", L"AuraBar",
                    MB_OK);
        return true;
    }
    if (a.starts_with(L"power:"))
    {
        int n = _wtoi(a.substr(6).c_str());
        if (n < 1 || n > 1440 || a != L"power:" + to_wstring(n))
            return false;
        if (!confirm(
                h, L"Ask to shut down in " + to_wstring(n) +
                       L" minutes? Search Cancel shutdown to cancel. Exiting AuraBar cancels this reminder."))
            return true;
        return SetTimer(app.main, 70, n * 60000, nullptr) != 0;
    }
    if (a == L"studio")
    {
        showStudio();
        return true;
    }
    if (a == L"clip_enable")
    {
        showDetail(14);
        return true;
    }
    if (a == L"lock")
        return !confirm(h,L"Lock this computer now?")||LockWorkStation();
    if (!confirm(h, item.name + L" now? Save your work before continuing."))
        return true;
    if (a == L"sleep")
        return SetSuspendState(FALSE, FALSE, FALSE);
    if (a == L"logout")
        return ExitWindowsEx(EWX_LOGOFF, 0);
    if (a == L"restart" || a == L"off")
        return spawn(L"shutdown.exe", a == L"off" ? L"/s /t 0" : L"/r /t 0");
    return false;
}
bool copyText(HWND h, const wstring& s)
{
    auto bytes = (s.size() + 1) * sizeof(wchar_t);
    auto mem = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (!mem)
        return false;
    if (auto p = GlobalLock(mem))
    {
        memcpy(p, s.c_str(), bytes);
        GlobalUnlock(mem);
        if (OpenClipboard(h))
        {
            bool ok = EmptyClipboard() && SetClipboardData(CF_UNICODETEXT, mem);
            CloseClipboard();
            if (ok)
                return true;
        }
    }
    GlobalFree(mem);
    return false;
}
bool launch(HWND h, const Item& item, bool& cancelled)
{
    if (item.kind == Kind::Action)
        return action(h, item);
    if (item.kind == Kind::Answer)
        return copyText(h, item.name);
    if (item.kind == Kind::Cmd || item.kind == Kind::Power)
    {
        if (!app.cfg.commands ||
            !confirm(h,
                     L"Run this command with your account permissions? It can change or delete files.\n\n" +
                         item.name))
            return true;
        if (item.kind == Kind::Cmd)
            return spawn(L"cmd.exe", L"/d /k " + item.name);
        wchar_t b[2048];
        DWORD n = 2048;
        if (!CryptBinaryToStringW(reinterpret_cast<const BYTE*>(item.name.data()),
                                  DWORD(item.name.size() * 2), CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF, b,
                                  &n))
            return false;
        return spawn(L"WindowsPowerShell\\v1.0\\powershell.exe",
                     L"-NoProfile -NoExit -EncodedCommand " + wstring(b));
    }
    auto path = item.id;
    if (item.kind == Kind::App)
    {
        if (std::none_of(app.apps.begin(), app.apps.end(), [&](auto& a) { return a.id == item.id; }))
            return false;
        path = L"shell:AppsFolder\\" + item.id.substr(4);
    }
    else if (item.kind == Kind::Setting)
    {
        if (!path.starts_with(L"ms-settings:"))
            return false;
    }
    else
    {
        if (item.kind == Kind::Exe)
        {
            if (!path.starts_with(L"exe:"))
                return false;
            path = path.substr(4);
        }
        if (!local(path) || GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES)
            return false;
        if (item.kind == Kind::Exe && !lower(path).ends_with(L".exe"))
            return false;
        if (item.kind == Kind::File)
        {
            auto ext = lower(fs::path(path).extension().wstring());
            static const vector<wstring> docs = {L".txt", L".pdf",  L".png",  L".jpg", L".jpeg",
                                                 L".bmp", L".gif",  L".mp3",  L".wav", L".mp4",
                                                 L".mkv", L".docx", L".xlsx", L".pptx"};
            if (std::find(docs.begin(), docs.end(), ext) == docs.end() &&
                !confirm(h, L"This file may run code. Open it with Windows?\n\n" + path))
            {
                cancelled = true;
                return true;
            }
        }
    }
    SHELLEXECUTEINFOW se{sizeof se};
    se.fMask = SEE_MASK_FLAG_NO_UI | SEE_MASK_NOASYNC;
    se.hwnd = h;
    se.lpFile = path.c_str();
    se.nShow = SW_SHOWNORMAL;
    return ShellExecuteExW(&se) != FALSE;
}
} // namespace
void openItem(HWND h, Item item)
{
    bool cancelled = false;
    if (!launch(h, item, cancelled))
    {
        warn(h, L"Windows could not open this item. It may have moved or be unavailable.");
        return;
    }
    if (!cancelled && item.kind == Kind::Folder)
        hub::rememberFolder(item.id);
    if (!cancelled && app.cfg.recent && !app.cfg.privacy &&
        (item.kind == Kind::App || item.kind == Kind::Exe || item.kind == Kind::File))
    {
        if (app.launches.size() >= 128 && !app.launches.contains(item.id))
            app.launches.erase(app.launches.begin());
        auto& n = app.launches[item.id];
        n = std::min(100, n + 1);
        auto& v = app.history;
        std::erase_if(v, [&](auto& x) { return x.id == item.id; });
        v.insert(v.begin(), item);
        if (v.size() > 12)
            v.pop_back();
    }
}
