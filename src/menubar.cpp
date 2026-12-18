#include "app.h"
#include "devices.h"
#include "experience.h"
#include "hub.h"
#include "layers.h"
#include "notch.h"
#include "ui.h"

namespace
{
constexpr int kBarHeightDip = 28;
constexpr UINT kMenuHoverLeaveTimer = 77;

struct MenuActionItem
{
    const wchar_t* label;
    WORD key;
    bool ctrl;
    bool shift;
    bool alt;
    int winOp; // 0 = shortcut, 1 = minimize, 2 = maximize/restore, 3 = snapLeft, 4 = snapRight, 5 = close, 6 = front
};

struct MenuBarWnd
{
    HWND h = nullptr;
    HMONITOR monitor = nullptr;
    RECT shown{};
    HitMap hits;
    POINT pointer{-1, -1};
    int dpi = 96;
    bool suppressed = false;
    bool reserved = false;
    RECT rVol{};
};

vector<std::unique_ptr<MenuBarWnd>> bars;

wstring externalExe(HWND target)
{
    if (!target || !IsWindow(target))
        return {};
    DWORD pid = 0;
    GetWindowThreadProcessId(target, &pid);
    if (!pid || pid == GetCurrentProcessId())
        return {};
    HANDLE proc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!proc)
        return {};
    wchar_t path[1024]{};
    DWORD len = DWORD(std::size(path));
    bool ok = QueryFullProcessImageNameW(proc, 0, path, &len) != FALSE;
    CloseHandle(proc);
    return ok ? lower(fs::path(path).filename().wstring()) : L"";
}

wstring friendlyAppName(HWND target, wstring& outExe)
{
    outExe = externalExe(target);
    if (outExe.empty())
    {
        if (app.studio || app.panel || app.fly)
            return L"AuraBar";
        return L"Desktop";
    }
    if (outExe == L"chrome.exe")
        return L"Chrome";
    if (outExe == L"msedge.exe")
        return L"Edge";
    if (outExe == L"brave.exe")
        return L"Brave";
    if (outExe == L"firefox.exe")
        return L"Firefox";
    if (outExe == L"code.exe" || outExe == L"code - insiders.exe")
        return L"VS Code";
    if (outExe == L"explorer.exe")
        return L"Explorer";
    if (outExe == L"windowsterminal.exe")
        return L"Terminal";
    if (outExe == L"pwsh.exe" || outExe == L"powershell.exe")
        return L"PowerShell";
    if (outExe == L"notepad.exe")
        return L"Notepad";
    if (outExe == L"winword.exe")
        return L"Word";
    if (outExe == L"excel.exe")
        return L"Excel";
    if (outExe == L"powerpnt.exe")
        return L"PowerPoint";
    if (outExe == L"spotify.exe")
        return L"Spotify";
    if (outExe == L"discord.exe")
        return L"Discord";
    if (outExe == L"taskmgr.exe")
        return L"Task Manager";

    wstring stem = fs::path(outExe).stem().wstring();
    if (!stem.empty())
        stem[0] = towupper(stem[0]);
    if (stem.size() > 20)
        stem.resize(20);
    return stem;
}

vector<MenuActionItem> menuItemsFor(const wstring& exe, int cat)
{
    // cat: 0 = File, 1 = View, 2 = Window
    bool browser = exe == L"chrome.exe" || exe == L"msedge.exe" || exe == L"brave.exe" || exe == L"firefox.exe";
    bool vscode = exe == L"code.exe" || exe == L"code - insiders.exe";
    bool explorer = exe == L"explorer.exe";

    if (cat == 0)
    {
        if (browser)
            return {{L"New Tab\tCtrl+T", 'T', true, false, false, 0},
                    {L"New Window\tCtrl+N", 'N', true, false, false, 0},
                    {L"Private Window", WORD(exe == L"firefox.exe" ? 'P' : 'N'), true, true, false, 0},
                    {L"Reopen Closed Tab", 'T', true, true, false, 0}};
        if (vscode)
            return {{L"Open File…\tCtrl+O", 'O', true, false, false, 0},
                    {L"New Window", 'N', true, true, false, 0},
                    {L"Save\tCtrl+S", 'S', true, false, false, 0},
                    {L"Find in Files", 'F', true, true, false, 0}};
        if (explorer)
            return {{L"New Tab\tCtrl+T", 'T', true, false, false, 0},
                    {L"New Window\tCtrl+N", 'N', true, false, false, 0},
                    {L"New Folder", 'N', true, true, false, 0},
                    {L"Focus Address Bar", 'L', true, false, false, 0}};
        return {{L"New Window\tCtrl+N", 'N', true, false, false, 0},
                {L"Open…\tCtrl+O", 'O', true, false, false, 0},
                {L"Save\tCtrl+S", 'S', true, false, false, 0},
                {L"Find…\tCtrl+F", 'F', true, false, false, 0}};
    }
    if (cat == 1)
    {
        if (browser)
            return {{L"Reload Page\tCtrl+R", 'R', true, false, false, 0},
                    {L"Downloads\tCtrl+J", 'J', true, false, false, 0},
                    {L"History\tCtrl+H", 'H', true, false, false, 0},
                    {L"Full Screen\tF11", VK_F11, false, false, false, 0}};
        if (vscode)
            return {{L"Command Palette", 'P', true, true, false, 0},
                    {L"Toggle Terminal", VK_OEM_3, true, false, false, 0},
                    {L"Toggle Sidebar\tCtrl+B", 'B', true, false, false, 0}};
        if (explorer)
            return {{L"Refresh\tF5", VK_F5, false, false, false, 0},
                    {L"Properties\tAlt+Enter", VK_RETURN, false, false, true, 0}};
        return {{L"Zoom In\tCtrl++", VK_OEM_PLUS, true, false, false, 0},
                {L"Zoom Out\tCtrl+-", VK_OEM_MINUS, true, false, false, 0},
                {L"Full Screen\tF11", VK_F11, false, false, false, 0}};
    }
    return {{L"Bring to Front", 0, false, false, false, 6},
            {L"Minimize", 0, false, false, false, 1},
            {L"Maximize / Restore", 0, false, false, false, 2},
            {L"Tile Left", 0, false, false, false, 3},
            {L"Tile Right", 0, false, false, false, 4},
            {L"Close Window", 0, false, false, false, 5}};
}

void runMenuAction(HWND owner, HWND target, const wstring& expectedExe, const MenuActionItem& act)
{
    if (app.testing)
        return;
    if (!target || !IsWindow(target) || externalExe(target) != expectedExe)
        return;
    if (act.winOp == 6)
    {
        foreground(target);
        return;
    }
    if (act.winOp == 1)
    {
        ShowWindowAsync(target, SW_MINIMIZE);
        return;
    }
    if (act.winOp == 2)
    {
        ShowWindowAsync(target, IsZoomed(target) ? SW_RESTORE : SW_MAXIMIZE);
        foreground(target);
        return;
    }
    if (act.winOp == 5)
    {
        PostMessageW(target, WM_CLOSE, 0, 0);
        return;
    }
    if (!foreground(target) || GetForegroundWindow() != target)
        return;
    if (act.winOp == 3 || act.winOp == 4)
    {
        keys(VK_LWIN, act.winOp == 3 ? VK_LEFT : VK_RIGHT);
        return;
    }
    for (int vk : {VK_LWIN, VK_RWIN, VK_CONTROL, VK_MENU, VK_SHIFT})
        if (GetAsyncKeyState(vk) < 0)
            return;
    INPUT in[8]{};
    UINT n = 0;
    auto pushKey = [&](WORD vk, bool up) {
        auto& e = in[n++];
        e.type = INPUT_KEYBOARD;
        e.ki.wVk = vk;
        e.ki.dwFlags = up ? KEYEVENTF_KEYUP : 0;
    };
    if (act.ctrl)
        pushKey(VK_CONTROL, false);
    if (act.shift)
        pushKey(VK_SHIFT, false);
    if (act.alt)
        pushKey(VK_MENU, false);
    pushKey(act.key, false);
    pushKey(act.key, true);
    if (act.alt)
        pushKey(VK_MENU, true);
    if (act.shift)
        pushKey(VK_SHIFT, true);
    if (act.ctrl)
        pushKey(VK_CONTROL, true);
    if (GetForegroundWindow() == target)
        SendInput(n, in, sizeof(INPUT));
    (void)owner;
}

void openAppDropdown(HWND owner, POINT anchor, int cat, const wstring& exe)
{
    HWND target = app.activeExternal;
    auto list = menuItemsFor(exe, cat);
    if (list.empty())
        return;
    Menu m;
    for (int i = 0; i < int(list.size()); ++i)
    {
        if (cat == 2 && i == 5)
            m.sep();
        m.add(i + 1, safeMenu(list[i].label));
    }
    app.menu = true;
    int choice = m.show(owner, &anchor);
    app.menu = false;
    if (choice >= 1 && choice <= int(list.size()))
        runMenuAction(owner, target, exe, list[choice - 1]);
}

void openAuraDropdown(HWND owner, POINT anchor)
{
    Menu m;
    m.add(1, L"About AuraBar");
    m.add(2, L"Aura Studio…");
    m.add(3, L"Command Center");
    m.sep();
    m.add(4, L"Aura Search");
    m.add(5, L"Control Center");
    m.add(6, L"Notification Center");
    m.sep();
    const wchar_t* profNames[] = {L"Battery Saver", L"Performance", L"Balanced", L"Ultra"};
    m.add(7, wstring(L"Profile: ") + profNames[std::clamp(app.cfg.profile, 0, 3)], true);
    m.add(8, L"Restore Windows Taskbar");
    m.sep();
    m.add(9, L"Quit AuraBar");
    app.menu = true;
    int choice = m.show(owner, &anchor);
    app.menu = false;
    switch (choice)
    {
    case 1:
        aboutMenu(owner);
        break;
    case 2:
        showStudio();
        break;
    case 3:
        hub::open(0);
        break;
    case 4:
        showPanel(false);
        break;
    case 5:
        openFly(Home);
        break;
    case 6:
        openFly(Inbox);
        break;
    case 7:
        showStudio();
        break;
    case 8:
        restore();
        break;
    case 9:
        PostMessageW(app.main, WM_CLOSE, 0, 0);
        break;
    }
}

bool abnFullscreen = false;

void updateMenuBarReservation(MenuBarWnd& mb, bool want)
{
    if (app.testing || !mb.h)
        return;
    bool isPrimary = !bars.empty() && bars.front().get() == &mb;
    bool wantReserve = app.cfg.reserveSpace || app.cfg.notchVisibility == 4 || app.cfg.dockVisibility == 4;
    bool shouldReserve = want && isPrimary && wantReserve && app.cfg.edge != 1 && !mb.suppressed;
    if (!shouldReserve)
    {
        if (mb.reserved)
        {
            releaseEdge(mb.h);
            mb.reserved = false;
        }
        return;
    }
    APPBARDATA data{sizeof data};
    data.hWnd = mb.h;
    data.uCallbackMessage = WM_APP + 118;
    if (!mb.reserved)
    {
        if (!SHAppBarMessage(ABM_NEW, &data))
            return;
        mb.reserved = true;
    }
    data.uEdge = ABE_TOP;
    data.rc = mb.shown;
    SHAppBarMessage(ABM_QUERYPOS, &data);
    data.rc.bottom = data.rc.top + height(mb.shown);
    SHAppBarMessage(ABM_SETPOS, &data);
}

void paintBar(MenuBarWnd& w)
{
    Surface d(w.h, w.hits, 0, w.pointer);
    auto& c = d.c;
    int bw = d.w, bh = d.ht;

    // Subtle glass bottom separation hairline
    d.stroke(0, bh - 1, bw, bh - 1, d.mat.rimTop, 1, d.mat.darkInk ? 30 : 38);

    bool darkInk = c.fg < 0x808080;
    auto pillHover = [&](int id, int x, int y, int pw, int ph, bool active = false) {
        d.hit.add(id, d.r(x, y, pw, ph));
        bool over = w.hits.hover == id;
        if (over || active)
            d.rect(x, y, pw, ph, active ? blend(d.fill, c.accent, 18) : c.fg, 6, 0,
                   active ? 155 : (darkInk ? 20 : 28));
        return over || active;
    };

    int notchHalf = app.cfg.notch ? notchClearanceHalfDip(w.monitor) : 0;
    int centerLeft = bw / 2 - notchHalf;
    int centerRight = bw / 2 + notchHalf;

    // 1. Left Cluster: AuraBar mark + active external app + app actions
    int lx = 10;
    int auraW = 92;
    if (lx + auraW < centerLeft)
    {
        pillHover(1, lx, 3, auraW, bh - 6);
        d.diamond(lx + 14, bh / 2, 7);
        d.label(lx + 26, 3, auraW - 30, bh - 6, L"AuraBar", 13, c.fg, true, false);
        lx += auraW + 4;
    }

    wstring exe;
    wstring appTitle = friendlyAppName(app.activeExternal, exe);
    int titleW = std::clamp(int(appTitle.size()) * 8 + 18, 56, std::max(56, centerLeft - lx));
    if (lx + titleW <= centerLeft)
    {
        pillHover(2, lx, 3, titleW, bh - 6);
        d.label(lx + 8, 3, titleW - 14, bh - 6, appTitle, 13, c.fg, true, false);
        lx += titleW + 4;
    }

    if (app.cfg.menuAppActions && !exe.empty())
    {
        const wchar_t* cats[] = {L"File", L"View", L"Window"};
        for (int ci = 0; ci < 3; ++ci)
        {
            int cw = ci == 2 ? 62 : 46;
            if (lx + cw > centerLeft)
                break;
            pillHover(3 + ci, lx, 3, cw, bh - 6);
            d.label(lx, 3, cw, bh - 6, cats[ci], 12, c.fg, false, true);
            lx += cw + 2;
        }
    }

    // 2. Right Cluster: Date/Clock/Bell, Control Center, Search, Battery, Volume, Bluetooth, Wi-Fi, Focus
    int rx = bw - 8;

    // Clock + Date + Notification unread dot
    wstring timeStr = clockText(app.cfg.seconds);
    wstring dateStr = app.cfg.showDate ? dateText() + L"  " : L"";
    int notes = unread();
    wstring clkText = dateStr + timeStr;
    int clkW = std::clamp(int(clkText.size()) * 7 + (notes > 0 ? 28 : 18), 72, 220);
    if (rx - clkW >= centerRight)
    {
        int x0 = rx - clkW;
        pillHover(20, x0, 3, clkW, bh - 6, false);
        d.label(x0 + 8, 3, clkW - (notes > 0 ? 24 : 14), bh - 6, clkText, 12, c.fg, true, false);
        if (notes > 0)
            d.ellipse(x0 + clkW - 14, bh / 2 - 3, 6, 6, c.accent, 0, 245);
        rx = x0 - 3;
    }

    // Control Center (macOS twin toggle switches vector)
    int ccW = 30;
    if (rx - ccW >= centerRight)
    {
        int x0 = rx - ccW;
        bool active = app.fly != nullptr;
        pillHover(21, x0, 3, ccW, bh - 6, active);
        int cx = x0 + ccW / 2, cy = bh / 2;
        d.rect(cx - 7, cy - 6, 14, 5, active ? c.accent : d.muted, 3, 0, active ? 180 : 120);
        d.ellipse(cx + 2, cy - 5, 3, 3, active ? 0xffffff : c.fg, 0, 245);
        d.rect(cx - 7, cy + 1, 14, 5, active ? c.accent : d.muted, 3, 0, active ? 180 : 120);
        d.ellipse(cx - 5, cy + 2, 3, 3, active ? 0xffffff : c.fg, 0, 245);
        rx = x0 - 3;
    }

    // Search
    int srW = 26;
    if (rx - srW >= centerRight)
    {
        int x0 = rx - srW;
        pillHover(22, x0, 3, srW, bh - 6, app.panel != nullptr);
        d.glyph(x0 + 2, 3, bh - 6, L"\uE721", 13, app.panel ? c.accent : c.fg);
        rx = x0 - 3;
    }

    // Battery & Immediate Charging Bolt (shown right from launch)
    auto bat = queryBattery(false);
    if (bat.present || bat.acOnline)
    {
        wstring pct = bat.present ? to_wstring(std::max(0, bat.percent)) + L"%" : L"AC";
        int batW = bat.present ? 58 + (int(pct.size()) > 3 ? 6 : 0) : 42;
        if (rx - batW >= centerRight)
        {
            int x0 = rx - batW;
            pillHover(23, x0, 3, batW, bh - 6);
            unsigned chgCol = darkInk ? 0x15803d : 0x34c759;
            unsigned critCol = darkInk ? 0xc81e1e : 0xff453a;
            unsigned warnCol = darkInk ? 0xb45309 : 0xff9f0a;
            bool plugged = bat.charging || bat.acOnline;
            unsigned fillCol = plugged        ? chgCol
                               : bat.critical ? critCol
                               : bat.low      ? warnCol
                                              : c.fg;
            if (bat.present)
            {
                d.label(x0 + 4, 3, 28, bh - 6, pct, 11, plugged ? chgCol : c.fg, true, true);
                int bx = x0 + 34, by = bh / 2 - 5;
                d.rect(bx, by, 18, 10, plugged ? chgCol : d.muted, 3, 1);
                d.rect(bx + 18, by + 3, 2, 4, plugged ? chgCol : d.muted, 1);
                int fillW = std::max(2, 14 * std::max(0, bat.percent) / 100);
                d.rect(bx + 2, by + 2, fillW, 6, fillCol, 1);
                if (plugged)
                {
                    int zx = bx + 9, zy = by + 5;
                    POINT bolt[6] = {{zx + 2, zy - 7}, {zx - 3, zy}, {zx, zy},
                                     {zx - 2, zy + 7}, {zx + 3, zy}, {zx, zy}};
                    d.polygon(bolt, 6, darkInk ? 0x052e16 : 0xfef08a, 245);
                }
            }
            else
                d.glyph(x0 + 8, 3, bh - 6, L"\uE83E", 14, chgCol);
            rx = x0 - 3;
        }
    }

    // Volume (hover reveals numeric %)
    auto ds = devices();
    if (!lite())
    {
        bool volHover = w.hits.hover == 24;
        int volW = (volHover && ds.volume >= 0) ? 54 : 26;
        if (rx - volW >= centerRight)
        {
            int x0 = rx - volW;
            w.rVol = d.r(x0, 0, volW, bh);
            pillHover(24, x0, 3, volW, bh - 6, false);
            const wchar_t* spk = ds.muted        ? L"\uE74F"
                                 : ds.volume >= 66 ? L"\uE995"
                                 : ds.volume >= 33 ? L"\uE994"
                                                   : L"\uE993";
            d.glyph(x0 + 3, 3, bh - 6, spk, 13, ds.muted ? d.muted : c.fg);
            if (volHover && ds.volume >= 0)
                d.label(x0 + 25, 3, 26, bh - 6, to_wstring(ds.volume), 11, c.fg, true, false);
            rx = x0 - 3;
        }
    }

    // Bluetooth
    int btW = 24;
    if (rx - btW >= centerRight)
    {
        int x0 = rx - btW;
        bool btOn = ds.bluetooth == L"On";
        pillHover(25, x0, 3, btW, bh - 6);
        d.glyph(x0 + 1, 3, bh - 6, L"\uE702", 13, btOn ? c.accent : d.muted);
        rx = x0 - 2;
    }

    // Wi-Fi
    int wfW = 26;
    if (rx - wfW >= centerRight)
    {
        int x0 = rx - wfW;
        pillHover(26, x0, 3, wfW, bh - 6);
        d.glyph(x0 + 2, 3, bh - 6, networkIcon(), 13, ds.radio == L"Off" ? d.muted : c.fg);
        rx = x0 - 2;
    }

    // Focus / DND
    bool foc = focused() || app.cfg.quiet != 0;
    int fcW = foc ? 66 : 26;
    if (rx - fcW >= centerRight)
    {
        int x0 = rx - fcW;
        pillHover(27, x0, 3, fcW, bh - 6, foc);
        d.glyph(x0 + 2, 3, bh - 6, L"\uE708", 13, foc ? c.accent : d.muted);
        if (foc)
            d.label(x0 + 24, 3, fcW - 28, bh - 6, app.cfg.quiet ? L"DND" : L"Focus", 11, c.accent, true, false);
    }
}

MenuBarWnd* findBar(HWND h)
{
    for (auto& b : bars)
        if (b->h == h)
            return b.get();
    return nullptr;
}

LRESULT CALLBACK menuBarProc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    auto* w = findBar(h);
    POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
    switch (msg)
    {
    case WM_ERASEBKGND:
        return 1;
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_PAINT:
        if (w)
            paintBar(*w);
        else
        {
            PAINTSTRUCT ps;
            BeginPaint(h, &ps);
            EndPaint(h, &ps);
        }
        return 0;
    case WM_APP + 118:
        if (wp == ABN_FULLSCREENAPP)
        {
            abnFullscreen = (lp != 0);
            PostMessageW(app.main, refreshMsg, 0, 0);
        }
        else if ((wp == ABN_POSCHANGED || wp == ABN_STATECHANGE) && w && w->reserved)
        {
            APPBARDATA data{sizeof data};
            data.hWnd = h;
            data.uEdge = ABE_TOP;
            data.rc = w->shown;
            SHAppBarMessage(ABM_QUERYPOS, &data);
            data.rc.bottom = data.rc.top + height(w->shown);
            SHAppBarMessage(ABM_SETPOS, &data);
            PostMessageW(app.main, refreshMsg, 0, 0);
        }
        return 0;
    case WM_DPICHANGED:
        if (w)
        {
            w->dpi = GetDpiForWindow(h);
            updateMenuBarReservation(*w, !w->suppressed);
        }
        PostMessageW(app.main, monitorMsg, 0, 0);
        return 0;
    case WM_NCDESTROY:
        layerUnregister(h);
        releaseEdge(h);
        glassDetach(h);
        return 0;
    case WM_MOUSEMOVE:
        if (w)
        {
            w->pointer = pt;
            w->hits.track(h, lp);
        }
        return 0;
    case WM_MOUSELEAVE:
        if (w)
        {
            w->pointer = {-1, -1};
            w->hits.track(h, lp, true);
        }
        return 0;
    case WM_MOUSEWHEEL:
        if (w)
        {
            ScreenToClient(h, &pt);
            if (inside(w->rVol, pt))
            {
                auto ds = devices();
                if (ds.volume >= 0)
                {
                    int delta = GET_WHEEL_DELTA_WPARAM(wp) > 0 ? 4 : -4;
                    int nv = std::clamp(ds.volume + delta, 0, 100);
                    if (setAudio(nv))
                    {
                        pollAudio();
                        redrawMenuBars();
                        showOsd(nv == 0 ? L"\uE74F" : L"\uE995", L"Volume", nv);
                    }
                }
            }
            return 0;
        }
        return 0;
    case WM_MBUTTONUP:
        if (w && w->hits.hit(pt) == 24)
        {
            setAudio(-1);
            pollAudio();
            redrawMenuBars();
            auto ds = devices();
            showOsd(ds.muted ? L"\uE74F" : L"\uE995", ds.muted ? L"Muted" : L"Volume", ds.muted ? 0 : ds.volume);
        }
        return 0;
    case WM_LBUTTONUP:
    case WM_RBUTTONUP: {
        if (!w)
            return 0;
        bool right = (msg == WM_RBUTTONUP);
        int id = w->hits.hit(pt);
        RECT br{0, 0, 0, 0};
        for (auto& boxPair : w->hits.boxes)
            if (boxPair.first == id)
                br = boxPair.second;
        POINT anchor{w->shown.left + br.left, w->shown.bottom};
        wstring exe;
        friendlyAppName(app.activeExternal, exe);

        if (id == 1)
            openAuraDropdown(h, anchor);
        else if (id == 2 && !exe.empty())
            openAppDropdown(h, anchor, 2, exe);
        else if (id >= 3 && id <= 5 && !exe.empty())
            openAppDropdown(h, anchor, id - 3, exe);
        else if (id == 20)
            openFly(right ? Calendar : Inbox);
        else if (id == 21)
            openFly(right ? Display : Home);
        else if (id == 22)
            showPanel(false);
        else if (id == 23)
            openFly(Power);
        else if (id == 24)
            openFly(Mixer);
        else if (id == 25)
        {
            if (right)
                toggleRadio(h, false);
            else
                openFly(Bluetooth);
        }
        else if (id == 26)
            openFly(Wifi);
        else if (id == 27)
        {
            if (right)
                openFly(Focus);
            else
            {
                activityAction(h, Focus, 450);
                redrawMenuBars();
            }
        }
        return 0;
    }
    }
    return DefWindowProcW(h, msg, wp, lp);
}

BOOL CALLBACK enumMonMenu(HMONITOR m, HDC, LPRECT, LPARAM)
{
    MONITORINFO mi{sizeof mi};
    if (!GetMonitorInfoW(m, &mi))
        return TRUE;
    if (!app.cfg.allMonitors && !(mi.dwFlags & MONITORINFOF_PRIMARY))
        return TRUE;
    auto mb = std::make_unique<MenuBarWnd>();
    mb->monitor = m;
    DWORD ex = WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE;
    if (glassShouldUseNoRedirection())
        ex |= WS_EX_NOREDIRECTIONBITMAP;
    mb->h = CreateWindowExW(ex, L"AuraBar.MenuBar", L"AuraBar Menu Bar", WS_POPUP, mi.rcMonitor.left,
                            mi.rcMonitor.top, 1, 1, nullptr, nullptr, module(), nullptr);
    if (!mb->h)
        return TRUE;
    mb->dpi = GetDpiForWindow(mb->h);
    int bh = scale(kBarHeightDip, mb->dpi);
    mb->shown = {mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right, mi.rcMonitor.top + bh};
    bars.push_back(std::move(mb));
    auto* ptr = bars.back().get();
    app.menuBars.push_back(ptr->h);
    layerRegister(ptr->h, LayerBand::MenuBar, m);
    layerSetState(ptr->h, true, false);
    updateMenuBarReservation(*ptr, true);
    SetWindowPos(ptr->h, nullptr, ptr->shown.left, ptr->shown.top, width(ptr->shown), bh,
                 SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_NOACTIVATE);
    shape(ptr->h, 0, lite() ? 100 : app.cfg.opacity);
    ShowWindow(ptr->h, SW_SHOWNA);
    layerRestack(m);
    redraw(ptr->h);
    UpdateWindow(ptr->h);
    return TRUE;
}
} // namespace

int menuBarHeightPx(HMONITOR mon)
{
    for (auto& b : bars)
        if (b->monitor == mon && !b->suppressed)
            return height(b->shown);
    return app.cfg.menuBar ? scale(kBarHeightDip, 96) : 0;
}

void clearMenuBars()
{
    abnFullscreen = false;
    for (auto& b : bars)
    {
        layerUnregister(b->h);
        updateMenuBarReservation(*b, false);
        DestroyWindow(b->h);
    }
    bars.clear();
    app.menuBars.clear();
}

void syncMenuBars()
{
    clearMenuBars();
    if (!app.cfg.menuBar)
        return;
    registerClass(L"AuraBar.MenuBar", menuBarProc);
    EnumDisplayMonitors(nullptr, nullptr, enumMonMenu, 0);
}

void redrawMenuBars()
{
    for (auto& b : bars)
        if (b->h && !b->suppressed)
            redraw(b->h);
}

void suppressMenuBars(HWND fg, bool locked)
{
    bool secureDesktop = !app.testing && isSecureDesktopActive();
    for (auto& b : bars)
    {
        auto snap = captureMonitorSnapshot(b->monitor, b->shown, false,
                                           app.fly != nullptr || app.panel != nullptr || app.menu,
                                           app.cfg.fullscreen != 0);
        snap.sessionLocked = app.locked || locked;
        snap.secureDesktop = secureDesktop;
        if (abnFullscreen && !snap.foregroundIsDesktop)
            snap.foregroundIsFullscreen = true;
        bool wantHide = snap.sessionLocked || snap.secureDesktop ||
                        (snap.foregroundIsFullscreen && app.cfg.fullscreen);
        if (!wantHide && !app.cfg.reserveSpace && app.cfg.notchVisibility == 1 && !snap.foregroundIsDesktop &&
            snap.foregroundOverlapsRect && !snap.interactiveActive)
            wantHide = true;
        if (b->suppressed != wantHide)
        {
            b->suppressed = wantHide;
            ShowWindow(b->h, wantHide ? SW_HIDE : SW_SHOWNA);
            layerSetState(b->h, !wantHide, false);
            updateMenuBarReservation(*b, !wantHide);
        }
        else
        {
            layerSetState(b->h, !wantHide, false);
        }
        (void)fg;
    }
}
