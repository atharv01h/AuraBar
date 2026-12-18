#include "experience.h"
#include "search.h"
#include "hub.h"
#include "glass.h"
#include "layers.h"
#include "notch.h"
#include "clip.h"
#include "telemetry.h"
#include <wtsapi32.h>
#include "devices.h"
void readNetwork();
#include <VersionHelpers.h>
#include <roapi.h>
#pragma comment(                                                                                             \
    linker,                                                                                                  \
    "/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")
#ifdef AURA_INTEGRATION
int integration(const wstring&);
#endif
int watch(DWORD);
int benchmark(bool);
std::optional<unsigned> wallpaper();
extern std::optional<unsigned> wallpaperColor;
namespace
{
ULONG cookie = 0;
bool refreshPending = false;
void observeApps();
int lastPower = -1;
int lastCharging = -1;
void powerUpdate(bool notify)
{
    bool pulse = false;
    bool changed = refreshBatteryState(notify, &pulse);
    auto b = queryBattery(false);
    int source = b.acOnline ? 1 : 0;
    int chg = b.charging ? 1 : 0;
    if (notify && lastPower >= 0 && (source != lastPower || chg != lastCharging))
    {
        wstring heading = b.charging ? L"Charging" : source ? L"Plugged in" : L"On battery";
        if (app.cfg.island)
            islandNotice(heading.c_str());
        else if (app.cfg.notch && (app.cfg.notchFeatures & NotchPower) && primaryNotchHandle())
            notchNotifyBattery(b.percent, b.charging, b.acOnline, b.low, b.critical);
        else if (!app.fly)
            showOsd(b.charging ? L"\uE83E" : L"\uEBA0",
                    heading + (b.present ? L" · " + to_wstring(b.percent) + L"%" : L""),
                    b.present ? b.percent : -1, b.charging ? 0x34c759 : 0);
        pushEvent(System, L"Power source changed", b.statusLabel + L" · " + batteryText(),
                  source ? Attached : Detached);
        if (pulse && motionEnabled())
            for (auto& bar : app.bars)
                SetTimer(bar->h, 1, frameMs(bar->h), nullptr);
    }
    if (changed && app.fly)
        redraw(app.fly);
    if (!notify && app.cfg.notch && (app.cfg.notchFeatures & NotchPower) && primaryNotchHandle() &&
        (b.low || b.critical))
        notchNotifyBattery(b.percent, b.charging, b.acOnline, b.low, b.critical);
    lastPower = source;
    lastCharging = chg;
}
void trayIcon(bool add)
{
    if (app.testing)
        return;
    NOTIFYICONDATAW n{sizeof n};
    n.hWnd = app.main;
    n.uID = 1;
    n.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    n.uCallbackMessage = notifyMsg;
    n.hIcon = LoadIconW(module(), MAKEINTRESOURCEW(1));
    wcscpy_s(n.szTip, L"AuraBar · Right-click for recovery");
    Shell_NotifyIconW(add ? NIM_ADD : NIM_DELETE, &n);
}
void registerSearch()
{
    if (app.testing)
        return;
    UnregisterHotKey(app.main, 1);
    int mode = app.cfg.hotkey;
    UINT mods[] = {MOD_CONTROL | MOD_ALT, MOD_CONTROL | MOD_SHIFT, MOD_CONTROL | MOD_SHIFT | MOD_ALT};
    if (mode < 3 && !RegisterHotKey(app.main, 1, mods[mode] | MOD_NOREPEAT, VK_SPACE))
    {
        SetWindowTextW(app.main, L"AuraBar • search shortcut unavailable");
        NOTIFYICONDATAW n{sizeof n};
        n.hWnd = app.main;
        n.uID = 1;
        n.uFlags = NIF_INFO;
        n.dwInfoFlags = NIIF_WARNING;
        wcscpy_s(n.szInfoTitle, L"Aura Search shortcut unavailable");
        wcscpy_s(n.szInfo,
                 L"Choose another shortcut under Aura Studio › Search. The search button remains available.");
        Shell_NotifyIconW(NIM_MODIFY, &n);
    }
    else
        SetWindowTextW(app.main, L"AuraBar");
}
void clockTick()
{
    SYSTEMTIME st;
    GetLocalTime(&st);
    KillTimer(app.main, timerClock);
    if (app.cfg.clock)
        SetTimer(app.main, timerClock, (app.cfg.seconds ? 1 : 60 - st.wSecond) * 1000 - st.wMilliseconds + 32,
                 nullptr);
    for (auto& b : app.bars)
        redraw(b->h);
    redrawMenuBars();
    redrawNotches();
}
LRESULT CALLBACK coreProc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    if (app.taskbarCreated && msg == app.taskbarCreated)
    {
        trayIcon(true);
        restore();
        invalidateWallpapers();
        SetTimer(h, timerMonitor, 500, nullptr);
        return 0;
    }
    switch (msg)
    {
    case WM_CLIPBOARDUPDATE:
        clipOnUpdate();
        return 0;
    case WM_APP + 96:
        notchRefreshPrivacy();
        return 0;
    case WM_APP + 95:
        refreshNotifications(false);
        return 0;
    case WM_APP + 114:
        hub::finishJob();
        return 0;
    case WM_HOTKEY:
        if (wp == 3)
        {
            hub::open(hub::Pocket);
            return 0;
        }
        if (wp == 1)
            showPanel();
        else if (wp == 2)
            restore();
        return 0;
    case notifyMsg:
        if (lp == WM_RBUTTONUP)
            aboutMenu(h);
        else if (lp == WM_LBUTTONUP)
            showStudio();
        return 0;
    case WM_SETTINGCHANGE:
        if (wp == SPI_SETDESKWALLPAPER)
        {
            invalidateWallpapers();
            if (!app.quitting)
            {
                if (app.cfg.theme == 10 && !lite())
                    wallpaperColor = wallpaper();
                applyVisuals();
            }
            return 0;
        }
        if (wp == SPI_SETWORKAREA)
        {
            if (!app.quitting)
                PostMessageW(h, refreshMsg, 0, 0);
            return 0;
        }
        [[fallthrough]];
    case WM_DISPLAYCHANGE:
        invalidateWallpapers();
        SetTimer(h, timerMonitor, 220, nullptr);
        return 0;
    case WM_DWMCOLORIZATIONCOLORCHANGED:
    case monitorMsg:
        SetTimer(h, timerMonitor, 220, nullptr);
        return 0;
    case WM_APP + 76: {
        wstring previous = networkIcon();
        readNetwork();
        if (previous != networkIcon())
            islandNotice(L"Network changed");
        for (auto& b : app.bars)
        {
            redraw(b->h);
            if (b->pillRight)
                redraw(b->pillRight);
        }
        redrawMenuBars();
        return 0;
    }
    case WM_APP + 87:
        if (deviceNotice(h, wp, lp))
        {
            if (app.fly)
                redraw(app.fly);
            for (auto& b : app.bars)
                if (b->pillRight)
                    redraw(b->pillRight);
            redrawMenuBars();
            redrawNotches();
        }
        return 0;
    case WM_APP + 94:
        pollAudio();
        if (app.fly)
            redraw(app.fly);
        for (auto& b : app.bars)
            if (b->pillRight)
                redraw(b->pillRight);
        redrawMenuBars();
        redrawNotches();
        return 0;
    case WM_POWERBROADCAST:
        if (wp == PBT_APMSUSPEND)
        {
            clearBanners();
            return TRUE;
        }
        if (wp == PBT_APMPOWERSTATUSCHANGE || wp == PBT_POWERSETTINGCHANGE)
        {
            powerUpdate(true);
            for (auto& b : app.bars)
                redraw(b->h);
            redrawMenuBars();
            redrawNotches();
            if (app.fly)
                redraw(app.fly);
        }
        if (wp == PBT_APMRESUMEAUTOMATIC || wp == PBT_APMRESUMESUSPEND)
        {
            powerUpdate(false);
            clockTick();
            checkTimers();
            invalidateWallpapers();
            SetTimer(h, timerMonitor, 400, nullptr);
        }
        return TRUE;
    case WM_WTSSESSION_CHANGE:
        if (wp == WTS_SESSION_LOCK || wp == WTS_SESSION_UNLOCK)
        {
            app.locked = wp == WTS_SESSION_LOCK;
            if (app.locked)
                clearBanners();
            refresh();
            layerRestack();
            if (!app.locked)
                SetTimer(h, timerMonitor, 250, nullptr);
        }
        return 0;
    case WM_TIMECHANGE:
        clockTick();
        return 0;
    case WM_QUERYENDSESSION:
        restore();
        return TRUE;
    case WM_ENDSESSION:
        if (wp)
            restore();
        return 0;
    case shellMsg: {
        PIDLIST_ABSOLUTE* list = nullptr;
        LONG evt;
        if (auto block = SHChangeNotification_Lock(HANDLE(wp), DWORD(lp), &list, &evt))
            SHChangeNotification_Unlock(block);
        SetTimer(h, 15, 1500, nullptr);
        return 0;
    }
    case readyMsg:
        if (!cookie && !app.testing)
            observeApps();
        queryReady();
        return 0;
    case refreshMsg:
        if (!refreshPending)
        {
            refreshPending = true;
            SetTimer(h, timerRefresh, 85, nullptr);
        }
        return 0;
    case WM_DEVICECHANGE:
        if (wp == 0x8000 || wp == 0x8004)
        {
            pushEvent(System, wp == 0x8000 ? L"Device connected" : L"Device removed",
                      L"Windows reported a hardware change.", wp == 0x8000 ? Attached : Detached);
            notchNotifyDevice(wp == 0x8000 ? L"Device Connected" : L"Device Removed", L"Hardware change");
        }
        return TRUE;
    case WM_TIMER:
        if(wp==89){checkTimers();return 0;}
        if (wp == 70)
        {
            KillTimer(h, 70);
            if (!app.testing)
                openItem(h, Item(L"Shut down", L"off", L"Power", Kind::Action));
            return 0;
        }
        if (wp == 71)
        {
            hub::restorePending();
            return 0;
        }
        if (wp == 91)
        {
            KillTimer(h, 91);
            if (!app.testing && app.cfg.blur >= 2 && !lite() && !batterySavingMode() && !wallpaperColor)
            {
                wallpaperColor = wallpaper();
                for (auto& b : app.bars)
                    redraw(b->h);
            }
            return 0;
        }
        if (wp == timerStats)
        {
            updateStats();
            for (auto& b : app.bars)
                b->layout();
            return 0;
        }
        KillTimer(h, wp);
        if (wp == timerRefresh)
        {
            refreshPending = false;
            refresh();
        }
        if (wp == timerClock)
            clockTick();
        if (wp == timerMonitor)
            monitors();
        if (wp == 15)
            submit({}, false, true);
        return 0;
    case WM_CLOSE:
        app.quitting = true;
        restore();
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}
BOOL CALLBACK display(HMONITOR m, HDC, LPRECT, LPARAM)
{
    MONITORINFO mi{sizeof mi};
    if (!GetMonitorInfoW(m, &mi))
        return TRUE;
    if (!app.cfg.allMonitors && !(mi.dwFlags & MONITORINFOF_PRIMARY))
        return TRUE;
    auto b = std::make_unique<Bar>();
    b->monitor = m;
    auto r = mi.rcWork;
    DWORD ex = WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE;
    if (glassShouldUseNoRedirection())
        ex |= WS_EX_NOREDIRECTIONBITMAP;
    if (HWND h = CreateWindowExW(ex, L"AuraBar.View", L"AuraBar", WS_POPUP, r.left, r.top, 1, 1,
                                 nullptr, nullptr, module(), b.get()))
    {
        layerRegister(h, LayerBand::Dock, m);
        app.bars.push_back(std::move(b));
    }
    return TRUE;
}
void clearBars()
{
    thumbnail(nullptr, -1);
    for (auto& b : app.bars)
    {
        layerUnregister(b->h);
        releaseEdge(b->h);
        DestroyWindow(b->h);
    }
    app.bars.clear();
    clearMenuBars();
    clearNotches();
}
void observeApps()
{
    PIDLIST_ABSOLUTE ids[2]{};
    SHChangeNotifyEntry entries[2]{};
    int n = 0;
    for (auto id : {&FOLDERID_Programs, &FOLDERID_CommonPrograms})
    {
        if (SUCCEEDED(SHGetKnownFolderIDList(*id, 0, nullptr, &ids[n])))
        {
            entries[n] = {ids[n], TRUE};
            ++n;
        }
    }
    if (n)
        cookie = SHChangeNotifyRegister(
            app.main, SHCNRF_ShellLevel | SHCNRF_InterruptLevel | SHCNRF_NewDelivery,
            SHCNE_CREATE | SHCNE_DELETE | SHCNE_RENAMEITEM | SHCNE_UPDATEDIR, shellMsg, n, entries);
    for (auto p : ids)
        CoTaskMemFree(p);
}
} // namespace
void registerClass(const wchar_t* name, WNDPROC proc, HBRUSH bg)
{
    WNDCLASSW wc{};
    wc.hInstance = module();
    wc.lpfnWndProc = proc;
    wc.lpszClassName = name;
    wc.hbrBackground = bg;
    wc.hIcon = LoadIconW(module(), MAKEINTRESOURCEW(1));
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    RegisterClassW(&wc);
}
static bool g_topoValid = false;
static bool g_lastNoRedir = false, g_lastAllMon = false, g_lastNotchMon = false;
static bool g_lastMenuBar = false, g_lastNotch = false;

static void syncRuntimeServices()
{
    registerSearch();
    KillTimer(app.main, timerStats);
    auto& s = app.cfg;
    static bool watching = false;
    bool requested = (s.tray && !lite()) || s.island;
    if (requested != watching)
    {
        watchNetwork(requested ? app.main : nullptr);
        watching = requested;
    }
    updateStats();
    if (s.cpu || s.network || s.ram || s.battery)
        SetTimer(app.main, timerStats, lite() ? 6000 : 2500, nullptr);
    startAmbientDevices(app.main);
    clipSyncListener(app.main);
}

void monitors()
{
    if (app.menu)
    {
        SetTimer(app.main, timerMonitor, 500, nullptr);
        return;
    }
    if (app.cfg.theme == 10 && !lite())
        wallpaperColor = wallpaper();
    else
    {
        wallpaperColor.reset();
        if (!app.testing && app.cfg.blur >= 2 && !lite() && !batterySavingMode())
            SetTimer(app.main, 91, 140, nullptr);
    }
    syncTheme();
    clearBars();
    EnumDisplayMonitors(nullptr, nullptr, display, 0);
    syncMenuBars();
    syncNotches();
    for (auto& b : app.bars)
        updateEdge(*b);
    refresh();
    g_topoValid = true;
    g_lastNoRedir = glassShouldUseNoRedirection();
    g_lastAllMon = app.cfg.allMonitors != 0;
    g_lastNotchMon = app.cfg.notchMonitors != 0;
    g_lastMenuBar = app.cfg.menuBar != 0;
    g_lastNotch = app.cfg.notch != 0;
}

void applyVisuals()
{
    auto& s = app.cfg;
    bool curNoRedir = glassShouldUseNoRedirection();
    bool needRebuild = !g_topoValid || app.bars.empty() || curNoRedir != g_lastNoRedir ||
                       bool(s.allMonitors) != g_lastAllMon || bool(s.notchMonitors) != g_lastNotchMon ||
                       bool(s.menuBar) != g_lastMenuBar || bool(s.notch) != g_lastNotch;
    if (needRebuild)
    {
        monitors();
        syncRuntimeServices();
        clockTick();
        return;
    }
    syncTheme();
    if (s.theme == 10 && !lite())
    {
        if (!wallpaperColor)
            wallpaperColor = wallpaper();
    }
    else
        wallpaperColor.reset();
    syncRuntimeServices();
    for (auto& b : app.bars)
    {
        releaseEdge(b->h);
        updateEdge(*b);
        b->layout();
    }
    for (auto mb : app.menuBars)
        if (mb && IsWindow(mb))
            redraw(mb);
    redrawNotches();
    refresh();
    if (app.fly && IsWindow(app.fly))
        redraw(app.fly);
    if (app.panel && IsWindow(app.panel))
        redraw(app.panel);
    if (app.studio && IsWindow(app.studio))
        redraw(app.studio);
    clockTick();
}

void apply()
{
    if (app.fly)
        DestroyWindow(app.fly);
    if (app.panel)
        DestroyWindow(app.panel);
    syncRuntimeServices();
    monitors();
    clockTick();
}
int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR raw, int)
{
    SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32);
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    wstring arg = raw;
    auto first = arg.find_first_not_of(L" \t\r\n");
    arg = first == wstring::npos ? L"" : arg.substr(first, arg.find_last_not_of(L" \t\r\n") - first + 1);
#ifdef AURA_INTEGRATION
    return integration(arg);
#endif
    if (arg.starts_with(L"--watch "))
        return watch(wcstoul(arg.c_str() + 8, nullptr, 10));
    app.testing = arg == L"--benchmark-premium" || arg == L"--benchmark" || arg == L"--benchmark-lite" ||
                  arg == L"--benchmark-perf";
    HANDLE mutex = nullptr;
    if (!app.testing)
    {
        mutex = CreateMutexW(nullptr, FALSE, L"Local\\AuraBar.Desktop.Atharv");
        if (!mutex || GetLastError() == ERROR_ALREADY_EXISTS)
        {
            if (auto h = FindWindowW(L"AuraBar.Controller", nullptr))
            {
                if (arg == L"--restore")
                    PostMessageW(h, WM_HOTKEY, 2, 0);
                else if (arg == L"--exit")
                    PostMessageW(h, WM_CLOSE, 0, 0);
                else if (arg != L"--startup")
                    PostMessageW(h, WM_HOTKEY, 1, 0);
            }
            return 0;
        }
    }
    if (FAILED(RoInitialize(RO_INIT_SINGLETHREADED)))
        return 2;
    if (FAILED(OleInitialize(nullptr)))
        return 2;
    INITCOMMONCONTROLSEX ic{sizeof ic, ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&ic);
    registerClass(L"AuraBar.Controller", coreProc);
    registerClass(L"AuraBar.View", barProc);
    registerClass(L"AuraTip", previewProc);
    app.main = CreateWindowW(app.testing ? L"STATIC" : L"AuraBar.Controller", L"AuraBar", WS_POPUP, 0, 0, 0,
                             0, nullptr, nullptr, module(), nullptr);
    if (!app.main)
        return 3;
    if (app.testing)
        SetWindowLongPtrW(app.main, GWLP_WNDPROC, LONG_PTR(coreProc));
    if (!app.testing)
    {
        recoveryOnStartup();
        if (arg == L"--restore" || arg == L"--exit")
            return 0;
        OSVERSIONINFOEXW ver{sizeof(ver)};
        ver.dwBuildNumber = 22000;
        if (!VerifyVersionInfoW(&ver, VER_BUILDNUMBER,
                                VerSetConditionMask(0, VER_BUILDNUMBER, VER_GREATER_EQUAL)) ||
            !GetShellWindow())
        {
            if (arg != L"--startup")
            {
                warn(nullptr, L"AuraBar requires Windows 11 and an active Windows desktop.");
                return 4;
            }
        }
        if (!loadSettings(config(), app.cfg))
            loadSettings(config().wstring() + L".bak", app.cfg);
        if (RegisterHotKey(app.main, 2, MOD_ALT | MOD_CONTROL | MOD_SHIFT | MOD_NOREPEAT, 'R'))
            SetPropW(app.main, L"Emergency", HANDLE(1));
        app.taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
        WTSRegisterSessionNotification(app.main, NOTIFY_FOR_THIS_SESSION);
        trayIcon(true);
        if (hub::enabled(hub::Pocket))
            RegisterHotKey(app.main, 3, MOD_ALT | MOD_CONTROL | MOD_NOREPEAT, 'P');
        startPowerNotifications(app.main);
        powerUpdate(false);
        if (!lite())
            startNotifications(app.main);
    }
    if (app.testing)
    {
        startPowerNotifications(app.main);
        powerUpdate(false);
    }
    if (arg == L"--benchmark-premium")
        app.cfg.profile = 3;
    if (arg == L"--benchmark-perf")
        app.cfg.profile = 1;
    if (arg == L"--benchmark-lite")
        app.cfg.profile = 0;
    startEvents();
    apply();
    if (!app.cfg.pins.empty())
        submit({}, false, true);
    int status = 0;
    if (app.testing)
        status = benchmark(lite());
    else
    {
        MSG msg{};
        while (GetMessageW(&msg, nullptr, 0, 0) > 0)
        {
            if (app.studio && (msg.hwnd == app.studio || IsChild(app.studio, msg.hwnd)) &&
                IsDialogMessageW(app.studio, &msg))
                continue;
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    app.quitting = true;
    restoreGammaRamp();
    clipSyncListener(nullptr);
    restore();
    stopNotifications();
    stopPowerNotifications();
    clearBanners();stopCues();watchNetwork(nullptr);
    stopEvents();
    trayIcon(false);
    if (cookie)
        SHChangeNotifyDeregister(cookie);
    if (app.panel)
        DestroyWindow(app.panel);
    if (app.studio)
        DestroyWindow(app.studio);
    if (app.fly)
        DestroyWindow(app.fly);
    hub::shutdown();
    searchStop();
    clearBars();
    notchShutdownWatchers();
    shutdownTelemetry();
    closeDevices(true);
    if (!app.testing)
    {
        WTSUnRegisterSessionNotification(app.main);
        UnregisterHotKey(app.main, 1);
        UnregisterHotKey(app.main, 2);
        UnregisterHotKey(app.main, 3);
    }
    DestroyWindow(app.main);
    layerShutdown();
    glassShutdownThread();
    if (mutex)
        CloseHandle(mutex);
    OleUninitialize();
    RoUninitialize();
    return status;
}
