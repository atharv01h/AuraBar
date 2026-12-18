#include "experience.h"
#include "devices.h"
#include "hub.h"
#include "glass.h"
#include "notch.h"
#include <fstream>
namespace hub
{
void togglePin(size_t);
}
#include <roapi.h>
#include <iostream>
#define REQUIRE(c)                                                                                           \
    do                                                                                                       \
    {                                                                                                        \
        if (!(c))                                                                                            \
        {                                                                                                    \
            std::cerr << "check failed at " << __LINE__ << ": " << #c << "\n";                               \
            return 1;                                                                                        \
        }                                                                                                    \
    } while (false)
namespace
{
constexpr auto name = L"AuraBar.Test.Fixture";
LRESULT CALLBACK fixtureProc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_TIMER || msg == WM_CLOSE)
    {
        DestroyWindow(h);
        return 0;
    }
    if (msg == WM_DESTROY)
    {
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}
void pump(DWORD duration)
{
    ULONGLONG end = GetTickCount64() + duration;
    while (GetTickCount64() < end)
    {
        MSG m;
        while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&m);
            DispatchMessageW(&m);
        }
        MsgWaitForMultipleObjectsEx(0, nullptr, 20, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
    }
}
} // namespace
int integration(const wstring& arg)
{
    REQUIRE(SUCCEEDED(RoInitialize(RO_INIT_SINGLETHREADED)));
    if (arg.empty())
    {
        registerClass(name, fixtureProc, HBRUSH(COLOR_WINDOW + 1));
        auto h = CreateWindowW(name, L"AuraBar integration test", WS_OVERLAPPEDWINDOW, 120, 120, 310, 110,
                               nullptr, nullptr, module(), nullptr);
        REQUIRE(h);
        SetTimer(h, 1, 8000, nullptr);
        ShowWindow(h, SW_SHOWNORMAL);
        MSG m;
        while (GetMessageW(&m, nullptr, 0, 0) > 0)
        {
            TranslateMessage(&m);
            DispatchMessageW(&m);
        }
        return 0;
    }
    REQUIRE((arg == L"--shelf" || arg == L"--tests" || arg==L"--experience") && !FindWindowW(name, nullptr));
    auto dir = fs::temp_directory_path() / (L"AuraIntegration-" + to_wstring(GetCurrentProcessId()) + L"-" +
                                            to_wstring(GetTickCount64()));
    REQUIRE(fs::create_directory(dir));
    testConfig = dir / L"isolated.json";
    if (arg == L"--shelf")
    {
        REQUIRE(config().parent_path() == dir);
        app.ready = true;
        hub::pocketAdd(L"private local note", false);
        hub::togglePin(0);
        auto vault = dir / L"workspace.dat";
        REQUIRE(fs::exists(vault));
        std::ifstream in(vault, std::ios::binary);
        std::string raw((std::istreambuf_iterator<char>(in)), {});
        in.close();
        wstring phrase = L"private local note";
        REQUIRE(raw.find(std::string(reinterpret_cast<const char*>(phrase.data()), phrase.size() * 2)) ==
                std::string::npos);
        hub::pocketAdd(L"temporary", false);
        hub::clearSession();
        hub::loadShelf();
        hub::rows.clear();
        hub::pocketRows();
        REQUIRE(hub::rows.size() == 3 && hub::rows.back().name.find(phrase) != wstring::npos);
        app.cfg.privacy = 1;
        hub::rows.clear();
        hub::pocketRows();
        REQUIRE(hub::rows.size() == 1);
        app.cfg.privacy = 0;
        hub::clearSession();
        std::ofstream(vault, std::ios::binary | std::ios::trunc) << "corrupted";
        hub::loadShelf();
        hub::pocketAdd(L"test", false);
        hub::togglePin(0);
        REQUIRE(fs::file_size(vault) == 9);
        hub::clearSession();
        fs::remove(vault);
        fs::remove(dir);
        RoUninitialize();
        return 0;
    }
    app.testing = true;
    app.main = CreateWindowW(L"STATIC", L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, module(), nullptr);
    if(arg==L"--experience"){
        for(int i=0;i<12;i++){
            auto a=synth(i,1,100),b=synth(i,2,100),c=synth(i,3,100);
            REQUIRE(a.size()>20000&&a.size()<40000&&a!=b&&a!=c&&b!=c&&c.size()>20000&&c.size()<40000);
            auto wav=dir/L"test.wav";
            std::ofstream(wav,std::ios::binary).write(reinterpret_cast<char*>(a.data()),a.size());
            vector<BYTE> read;
            REQUIRE(loadWave(wav.wstring(),read,100)&&read==a);
            REQUIRE(loadWave(wav.wstring(),read,0)&&std::all_of(read.begin()+44,read.end(),[](BYTE v){return !v;}));
            std::ofstream(wav,std::ios::binary)<<"RIFFbad";
            REQUIRE(!loadWave(wav.wstring(),read,50));
            fs::remove(wav);
        }
        REQUIRE(!setAudio(0)&&!setAudio(-1,true)&&!setLight(1)&&!sessionLevel(0,50));
        activityAction(app.main,Focus,450);REQUIRE(focused());
        activityAction(app.main,Focus,450);REQUIRE(!focused());
        pushEvent(Workspace,L"test",L"first");
        pushEvent(Workspace,L"test",L"first");
        pushEvent(Transfer,L"test",L"second");
        REQUIRE(unread()==2);
        activityAction(app.main,Inbox,430+Workspace);REQUIRE(unread()==1);
        activityAction(app.main,Inbox,600);REQUIRE(!unread());
        for(int i=0;i<70;i++)pushEvent(Time,to_wstring(i),L"test");
        REQUIRE(unread()==64);
        activityAction(app.main,Inbox,411);REQUIRE(!unread());
        for(int mode=Wifi;mode<=Rules;mode++){
            showDetail(mode);pump(60);REQUIRE(app.fly&&IsWindowVisible(app.fly));
        }
        app.cfg.menuBar = 1;
        app.cfg.notch = 1;
        syncMenuBars();
        syncNotches();
        pump(60);
        REQUIRE(!app.menuBars.empty() && IsWindowVisible(app.menuBars.front()));
        REQUIRE(primaryNotchHandle() && IsWindowVisible(primaryNotchHandle()));
        notchSetMode(NotchMode::Expanded);
        pump(80);
        REQUIRE(notchMode() == NotchMode::Expanded);
        notchSetMode(NotchMode::Compact);
        pump(60);
        clearNotches();
        clearMenuBars();
        REQUIRE(!primaryNotchHandle() && app.menuBars.empty());
        DestroyWindow(app.fly);DestroyWindow(app.main);
        glassShutdownThread();
        REQUIRE(!fs::exists(testConfig));fs::remove(dir);
        RoUninitialize();return 0;
    }
    Item fixture(L"Fixture", L"exe:" + binary().wstring(), L"Test", Kind::Exe);
    Item extra(L"Other", L"app:Test");
    pin(fixture);
    pin(extra);
    movePin(1, 0);
    Settings s;
    REQUIRE(loadSettings(testConfig, s) && s.pins.size() == 2 && s.pins[0] == extra.id);
    pin(extra);
    REQUIRE(loadSettings(testConfig, s) && s.pins.size() == 1);
    openItem(app.main, fixture);
    HWND h = nullptr;
    for (int i = 0; i < 60 && !h; i++)
    {
        pump(50);
        h = FindWindowW(name, nullptr);
    }
    REQUIRE(h);
    pump(150);
    refresh();
    auto found = std::find_if(app.groups.begin(), app.groups.end(), [&](auto& g) {
        return g.item.id == fixture.id && !g.windows.empty() && g.windows[0] == h;
    });
    REQUIRE(found != app.groups.end());
    switchTo(h, false);
    for (int i = 0; i < 40 && GetForegroundWindow() != h; i++)
        pump(25);
    REQUIRE(GetForegroundWindow() == h);
    switchTo(h, true);
    pump(380);
    REQUIRE(IsIconic(h));
    switchTo(h, false);
    pump(380);
    REQUIRE(!IsIconic(h));
    PostMessageW(h, WM_CLOSE, 0, 0);
    pump(200);
    REQUIRE(!IsWindow(h));
    pin(fixture);
    REQUIRE(loadSettings(testConfig, s) && s.pins.empty());
    fs::remove(testConfig);
    fs::remove(testConfig.wstring() + L".bak");
    fs::remove(dir);
    DestroyWindow(app.main);
    glassShutdownThread();
    RoUninitialize();
    return 0;
}
