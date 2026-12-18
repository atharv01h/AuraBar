#include "search.h"
#include "experience.h"
#include "devices.h"
#include <psapi.h>
#include <fstream>
#include <chrono>
#include <iomanip>
#include "capture.h"
#include "glass.h"
#include "hub.h"
#include "notch.h"
using Clock = std::chrono::steady_clock;
namespace
{
double ms(Clock::time_point start)
{
    return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
}
void pump(int duration)
{
    auto start = Clock::now();
    do
    {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        auto left = duration - int(ms(start));
        if (left <= 0)
            break;
        MsgWaitForMultipleObjectsEx(0, nullptr, left, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
    } while (true);
}
ULONGLONG ticks(FILETIME f)
{
    return (ULONGLONG(f.dwHighDateTime) << 32) + f.dwLowDateTime;
}
double cpu()
{
    FILETIME c, e, k, u;
    GetProcessTimes(GetCurrentProcess(), &c, &e, &k, &u);
    return (ticks(k) + ticks(u)) / 10000.;
}
void sample(std::ofstream& out, const char* name)
{
    PROCESS_MEMORY_COUNTERS_EX2 m{sizeof m};
    auto h = GetCurrentProcess();
    if (!GetProcessMemoryInfo(h, reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&m), sizeof m))
    {
        out << name << " error\n";
        return;
    }
    MEMORYSTATUSEX sys{sizeof sys};
    GlobalMemoryStatusEx(&sys);
    out << name << " private_ws_KiB=" << m.PrivateWorkingSetSize / 1024
        << " private_commit_KiB=" << m.PrivateUsage / 1024 << " total_ws_KiB=" << m.WorkingSetSize / 1024
        << " free_system_KiB=" << sys.ullAvailPhys / 1024 << " GDI=" << GetGuiResources(h, GR_GDIOBJECTS)
        << " USER=" << GetGuiResources(h, GR_USEROBJECTS) << std::endl;
}
} // namespace
int benchmark(bool ultra)
{
    testConfig = binary().parent_path() / L"benchmark-settings.json";
    std::ofstream out(binary().parent_path() / (ultra                  ? "lite.txt"
                                                : app.cfg.profile >= 3 ? "premium.txt"
                                                : app.cfg.profile == 1 ? "perf.txt"
                                                                       : "balanced.txt"));
    out << std::fixed << std::setprecision(3);
    if (app.bars.empty())
        return 1;
    for (auto& b : app.bars)
        UpdateWindow(b->h);
    FILETIME c, e, k, u, now;
    GetProcessTimes(GetCurrentProcess(), &c, &e, &k, &u);
    GetSystemTimePreciseAsFileTime(&now);
    out << "startup_to_bar_ms=" << (ticks(now) - ticks(c)) / 10000. << std::endl;
    pump(1500);
    capture(app.bars[0]->h, L"bar.bmp");
    if (!app.menuBars.empty())
    {
        RECT mr = bounds(app.menuBars[0]);
        out << "menubar visible=" << IsWindowVisible(app.menuBars[0]) << " w=" << width(mr)
            << " h=" << height(mr) << " glass=" << glassIsAttached(app.menuBars[0]) << std::endl;
        capture(app.menuBars[0], L"menubar.bmp");
    }
    if (HWND nh = primaryNotchHandle())
    {
        capture(nh, L"notch_compact.bmp");
        notchSetMode(NotchMode::Expanded);
        pump(260);
        capture(nh, L"notch_expanded.bmp");
        if (GetEnvironmentVariableW(L"AURABAR_CAPTURE", nullptr, 0))
        {
            int ndpi = GetDpiForWindow(nh);
            auto tap = [&](int xDip, const wchar_t* file) {
                LPARAM lp = MAKELPARAM(scale(xDip, ndpi), scale(22, ndpi));
                SendMessageW(nh, WM_LBUTTONUP, 0, lp);
                pump(120);
                capture(nh, file);
            };
            tap(97, L"notch_focus.bmp");
            tap(151, L"notch_vault.bmp");
            tap(205, L"notch_clips.bmp");
            tap(263, L"notch_system.bmp");
            tap(321, L"notch_alerts.bmp");
            SendMessageW(nh, WM_LBUTTONUP, 0, MAKELPARAM(scale(43, ndpi), scale(22, ndpi)));
            pump(60);
        }
        notchSetMode(NotchMode::Compact);
        pump(220);
    }
    if(!ultra && motionEnabled()){
        auto dock=app.bars.front().get();
        auto it=std::find_if(dock->slots.begin(),dock->slots.end(),[](auto& a){return a.type==Cell::App;});
        if(it!=dock->slots.end()){
            int i=int(it-dock->slots.begin());
            auto r=it->r;
            SendMessageW(dock->h,WM_MOUSEMOVE,0,MAKELPARAM((r.left+r.right)/2,(r.top+r.bottom)/2));
            pump(180);
            capture(dock->h,L"hover.bmp");
            if(i<int(dock->springs.size()))out<<"hover_lift="<<dock->springs[i].lift<<" neighbour="<<(i?dock->springs[i-1].lift:0.)<<std::endl;
            SendMessageW(dock->h,WM_MOUSELEAVE,0,0);pump(350);
        }
    }
    sample(out, "idle");
    auto start = Clock::now();
    double idle = cpu();
    pump(5000);
    out << "idle_cpu_one_core_pct=" << 100 * (cpu() - idle) / ms(start) << std::endl;
    start = Clock::now();
    showPanel();
    out << "cold_open_ms=" << ms(start) << std::endl;
    if (!app.panel)
        return 2;
    while (!app.ready && ms(start) < 15000)
        pump(50);
    out << "apps=" << app.apps.size() << " catalog_ms=" << ms(start) << std::endl;
    HWND input = FindWindowExW(app.panel, nullptr, L"Edit", nullptr);
    if (!input)
        return 3;
    auto typing = Clock::now();
    auto editCPU = cpu();
    for (auto q : {L"n", L"no", L"not", L"note", L"notep", L"notepad"})
        SetWindowTextW(input, q);
    out << "six_edits_ms=" << ms(typing) << std::endl;
    pump(1300);
    out << "typing_and_index_cpu_ms=" << cpu() - editCPU << std::endl;
    if(GetEnvironmentVariableW(L"AURABAR_CAPTURE",nullptr,0)){
        SetWindowTextW(input,L"app:notepad");
        pump(300);
    }
    capture(app.panel, L"search.bmp");
    sample(out, "active_search");
    SendMessageW(input, WM_KEYDOWN, VK_DOWN, 0);
    SendMessageW(input, WM_KEYDOWN, VK_UP, 0);
    SendMessageW(input, WM_KEYDOWN, VK_ESCAPE, 0);
    if (app.panel)
        return 4;
    pump(250);
    sample(out, "before_cycles");
    vector<double> latency;
    for (int i = 0; i < 25; i++)
    {
        start = Clock::now();
        showPanel();
        latency.push_back(ms(start));
        if (!app.panel)
            return 5;
        DestroyWindow(app.panel);
        pump(15);
    }
    std::sort(latency.begin(), latency.end());
    out << "warm_n=25 median_ms=" << latency[12] << " p95_ms=" << latency[23] << std::endl;
    sample(out, "after_cycles");
    if (!ultra && GetEnvironmentVariableW(L"AURABAR_CAPTURE", nullptr, 0))
    {
        SetTimer(app.main, 103, 350, [](HWND h, UINT, UINT_PTR id, DWORD) {
            KillTimer(h, id);
            if (app.popup)
            {
                capture(app.popup, L"menu.bmp");
                PostMessageW(app.popup, WM_KEYDOWN, VK_ESCAPE, 0);
            }
        });
        aboutMenu(app.main);
    }
    for (int n : {0, 1, 2})
    {
        openFly(n);
        pump(n == 0 ? 1250 : 440);
        if (!app.fly)
            return 11;
        capture(app.fly, n == 0 ? L"center.bmp" : n == 1 ? L"calendar.bmp" : L"island.bmp");
        if (!n)
        {
            auto s = devices();
            out << "endpoint_available=" << (s.volume >= 0) << " mic_available=" << s.micAvailable
                << " brightness_available=" << (s.brightness >= 0) << " wifi_read=" << !s.radio.empty()
                << " bluetooth_read=" << !s.bluetooth.empty() << " network_read=" << !s.link.empty()
                << " battery_read=" << (batteryText() != L"Power settings") << std::endl;
            sample(out, "control_center");
        }
        if (n == 1)
        {
            SendMessageW(app.fly, WM_KEYDOWN, VK_RIGHT, 0);
            SendMessageW(app.fly, WM_KEYDOWN, VK_LEFT, 0);
        }
        SendMessageW(app.fly, WM_KEYDOWN, VK_ESCAPE, 0);
        if (app.fly)
            return 12;
    }
    if(GetEnvironmentVariableW(L"AURABAR_CAPTURE",nullptr,0)){
        const wchar_t* names[]={L"wifi.bmp",L"bluetooth.bmp",L"mixer.bmp",L"display.bmp",L"power.bmp",L"focus.bmp",L"inbox.bmp",L"chimes.bmp",L"clocks.bmp",L"rules.bmp"};
        for(int pane=Wifi;pane<=Rules;pane++){
            showDetail(pane);
            pump(390);
            if(!app.fly)return 18;
            capture(app.fly,names[pane-Wifi]);
        }
        showDetail(Home);
        pump(450);
        DestroyWindow(app.fly);
    }
    app.cfg.island = 1;
    auto previous = GetForegroundWindow();
    islandNotice(L"Power status");
    if (!app.fly || GetForegroundWindow() != previous ||
        !(GetWindowLongPtrW(app.fly, GWL_EXSTYLE) & WS_EX_NOACTIVATE))
        return 14;
    pump(3700);
    if (app.fly)
        return 15;
    app.cfg.island = 0;
    out << "passive_island=ok" << std::endl;
    showPanel(true);
    pump(240);
    if (!app.panel)
        return 13;
    capture(app.panel, L"start.bmp");
    DestroyWindow(app.panel);
    showPanel(false);
    pump(240);
    capture(app.panel, L"empty.bmp");
    DestroyWindow(app.panel);
    app.cfg.theme = 3;
    app.cfg.layout = 5;
    apply();
    for (auto& b : app.bars)
        UpdateWindow(b->h);
    pump(280);
    capture(app.bars.front()->h, L"light.bmp");
    showPanel(false);
    pump(250);
    capture(app.panel, L"lightsearch.bmp");
    DestroyWindow(app.panel);
    if(GetEnvironmentVariableW(L"AURABAR_CAPTURE",nullptr,0)){openFly(Home);pump(600);capture(app.fly,L"day.bmp");DestroyWindow(app.fly);}
    app.cfg.theme = 0;
    app.cfg.layout = 1;
    apply();
    showStudio();
    pump(450);
    if (!app.studio)
        return 6;
    out << "studio visible=" << IsWindowVisible(app.studio) << " iconic=" << IsIconic(app.studio)
        << " foreground=" << (GetForegroundWindow() == app.studio) << std::endl;
    capture(app.studio, L"studio.bmp");

    for (int i = 0; i < 15; i++)
    {
        SendDlgItemMessageW(app.studio, 400 + i, BM_CLICK, 0, 0);
        if (app.cfg.theme != i)
            return 7;
        pump(35);
    }
    if(GetEnvironmentVariableW(L"AURABAR_CAPTURE",nullptr,0)){
        auto list=GetDlgItem(app.studio,90);
        for(int page:{9,10,1,15,16}){
            SendMessageW(list,LB_SETCURSEL,page,0);
            SendMessageW(app.studio,WM_COMMAND,MAKEWPARAM(90,LBN_SELCHANGE),LPARAM(list));pump(120);
            capture(app.studio, page == 9 ? L"motion.bmp"
                                : page == 10 ? L"tray.bmp"
                                : page == 1 ? L"studio_glass.bmp"
                                : page == 15 ? L"studio_menubar.bmp"
                                             : L"studio_notch.bmp");
        }
    }
    auto studioNav = GetDlgItem(app.studio, 90);
    SendMessageW(studioNav, LB_SETCURSEL, 7, 0);
    SendMessageW(app.studio, WM_COMMAND, MAKEWPARAM(90, LBN_SELCHANGE), LPARAM(studioNav));
    pump(120);
    capture(app.studio, L"preferences.bmp");
    SendMessageW(app.studio, WM_CLOSE, 0, 0);
    if (app.cfg.theme != 0 || app.studio)
        return 8;
    out << "studio_themes=15 cancel=ok" << std::endl;
    for (int i = 0; i < 4; i++)
    {
        app.cfg.edge = i;
        app.cfg.layout = i + 1;
        apply();
        pump(80);
    }
    auto b = app.bars.front().get();
    b->collapse(true);
    pump(400);
    if (width(bounds(b->h)) != 3)
        return 9;
    b->collapse(false);
    out << "edges=4 collapse=ok" << std::endl;
    for (int i = 0; i <= hub::Options; i++)
    {
        hub::open(i);
        pump(i == hub::Health ? 1500 : 200);
        if (!hub::window || hub::rows.empty())
            return 16;
        auto filename = wstring(hub::names[i]) + L".bmp";
        capture(hub::window, filename.c_str());
        if (i == hub::Health)
            sample(out, "health");
    }
    DestroyWindow(hub::window);
    if (hub::window)
        return 17;
    out << "hub_pages=8 closed=ok" << std::endl;
    pump(600);
    sample(out, "after_tools");
    PROCESS_MEMORY_COUNTERS counters{sizeof counters};
    if (GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof counters))
        out << "peak_ws_KiB=" << counters.PeakWorkingSetSize / 1024 << std::endl;
    return app.apps.empty() ? 10 : 0;
}
