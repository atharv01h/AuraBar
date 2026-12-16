#include "hub.h"
#include "devices.h"
namespace hub
{
namespace
{
struct Action
{
    const wchar_t* label;
    WORD key;
    bool ctrl, shift;
};
using Provider = vector<Action>;
Provider actions(const wstring& appName)
{
    if (appName == L"chrome.exe" || appName == L"msedge.exe" || appName == L"brave.exe" ||
        appName == L"firefox.exe")
        return {{L"New tab", 'T', true, false},
                {L"Reopen tab", 'T', true, true},
                {L"Downloads", 'J', true, false},
                {L"History", 'H', true, false},
                {L"Private window", WORD(appName == L"firefox.exe" ? 'P' : 'N'), true, true}};
    if (appName == L"code.exe" || appName == L"code - insiders.exe")
        return {{L"Command palette", 'P', true, true},
                {L"Toggle terminal", VK_OEM_3, true, false},
                {L"Find in files", 'F', true, true},
                {L"Open file", 'O', true, false}};
    if (appName == L"explorer.exe")
        return {{L"New folder", 'N', true, true},
                {L"Refresh", VK_F5, false, false},
                {L"Focus address bar", 'L', true, false},
                {L"New tab", 'T', true, false}};
    if (appName == L"winword.exe" || appName == L"excel.exe" || appName == L"powerpnt.exe" ||
        appName == L"notepad.exe")
        return {{L"Save", 'S', true, false},
                {L"Print dialog", 'P', true, false},
                {L"Open", 'O', true, false},
                {L"Find", 'F', true, false}};
    return {};
}
wstring executable(HWND h)
{
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (!pid || pid == GetCurrentProcessId())
        return {};
    HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!p)
        return {};
    wchar_t path[2048]{};
    DWORD n = 2048;
    bool ok = QueryFullProcessImageNameW(p, 0, path, &n);
    CloseHandle(p);
    return ok ? lower(fs::path(path).filename().wstring()) : L"";
}
void send(HWND h, DWORD pid, wstring appName, Action a)
{
    if (app.testing)
        return;
    DWORD actual = 0;
    GetWindowThreadProcessId(h, &actual);
    if (!pid || actual != pid || executable(h) != appName || !IsWindowVisible(h))
        return speak(L"Target changed. Reopen Command Center.");
    for (int vk : {VK_LWIN, VK_RWIN, VK_CONTROL, VK_MENU, VK_SHIFT})
        if (GetAsyncKeyState(vk) < 0)
            return speak(L"Release modifier keys and try again.");
    if (!foreground(h) || GetForegroundWindow() != h)
        return speak(L"Windows denied focus. No shortcut sent.");
    INPUT in[6]{};
    UINT n = 0;
    auto key = [&](WORD k, bool up) {
        auto& e = in[n++];
        e.type = INPUT_KEYBOARD;
        e.ki.wVk = k;
        e.ki.dwFlags = up ? KEYEVENTF_KEYUP : 0;
    };
    if (a.ctrl)
        key(VK_CONTROL, false);
    if (a.shift)
        key(VK_SHIFT, false);
    key(a.key, false);
    key(a.key, true);
    if (a.shift)
        key(VK_SHIFT, true);
    if (a.ctrl)
        key(VK_CONTROL, true);
    if (GetForegroundWindow() != h || SendInput(n, in, sizeof(INPUT)) != n)
        return speak(L"Windows blocked the shortcut.");
    DestroyWindow(window);
}
} // namespace
void actionRows()
{
    HWND h = target;
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    auto name = executable(h);
    auto list = actions(name);
    if (list.empty())
        row(L"System actions", L"No supported shortcut profile for the previous window.");
    auto add = [&](int i, wstring label, wstring detail, std::function<void()> click) {
        if (app.cfg.actionMask & (1 << i))
            row(label, detail, L"Run", click);
    };
    for (int j = 0; j < 16; j++)
    {
        int i = (j + app.cfg.actionFirst) % 16;
        if (i < int(list.size()))
        {
            auto a = list[i];
            add(i, a.label, L"Send shortcut to " + name, [=] { send(h, pid, name, a); });
        }
        if (i == 8)
            add(i, L"Play or pause", L"System media key", [] { keys(VK_MEDIA_PLAY_PAUSE); });
        if (i == 9)
            add(i, L"Previous track", L"System media key", [] { keys(VK_MEDIA_PREV_TRACK); });
        if (i == 10)
            add(i, L"Next track", L"System media key", [] { keys(VK_MEDIA_NEXT_TRACK); });
        if (i == 11)
            add(i, L"Sound and display", L"Control Center", [] {
                DestroyWindow(window);
                openFly(0);
            });
        if (i == 12)
            add(i, L"Screenshot", L"Windows Snipping Tool", [] {
                DestroyWindow(window);
                systemShortcut('S');
            });
        if (i == 13)
            add(i, L"Focus and notifications", L"Windows Settings",
                [] { navigate(L"Focus", L"notifications"); });
        if (i == 14 && enabled(Health))
            add(i, L"Performance", L"AuraHealth", [] { open(Health); });
    }
    row(L"Customize shortcuts", L"App shortcuts share positions across profiles.", L"Edit", [list] {
        Menu m;
        for (int i = 0; i < int(list.size()); i++)
            m.add(1 + i, list[i].label, (app.cfg.actionMask & (1 << i)) != 0);
        const wchar_t* general[] = {L"Play",       L"Previous", L"Next",       L"Sound",
                                    L"Screenshot", L"Focus",    L"Performance"};
        for (int i = 0; i < 7; i++)
            m.add(i + 9, general[i], (app.cfg.actionMask & (1 << (i + 8))) != 0);
        m.sep();
        m.add(40, L"Rotate order");
        m.add(41, L"Show all");
        int n = m.show(window);
        if (n == 40)
            change(&Settings::actionFirst, app.cfg.actionFirst >= 14  ? 0
                                           : app.cfg.actionFirst == 4 ? 8
                                                                      : app.cfg.actionFirst + 1);
        if (n == 41)
            change(&Settings::actionMask, 65535);
        if (n >= 1 && n <= 15)
            change(&Settings::actionMask, app.cfg.actionMask ^ (1 << (n - 1)));
    });
}
} // namespace hub
