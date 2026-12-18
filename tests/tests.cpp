#include "search.h"
#include "devices.h"
#include "glass.h"
#include "layers.h"
#include "motion.h"
#include <roapi.h>
#include <iostream>
#include <fstream>
#define CHECK(x)                                                                                             \
    do                                                                                                       \
    {                                                                                                        \
        if (!(x))                                                                                            \
        {                                                                                                    \
            std::cerr << "Failed at line " << __LINE__ << ": " << #x << "\n";                                \
            return 1;                                                                                        \
        }                                                                                                    \
    } while (false)
int main(int argc, char** argv)
{
    SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32);
    CHECK(argc == 2);
    CHECK(SUCCEEDED(RoInitialize(RO_INIT_MULTITHREADED)));
    std::string test = argv[1];
    if (test == "commands_natural")
    {
        State s;
        s.apps.emplace_back(L"Notepad", L"app:notepad");
        auto run = [&](wstring q) { return rankResults(parseQuery(q, Scope::All), s, {}, {}); };
        CHECK(run(L"Open Notepad").at(0).kind == Kind::App);
        CHECK(run(L"25% of 1500").at(0).name == L"375");
        CHECK(run(L"45 * 25").at(0).name == L"1125");
        CHECK(run(L"32 f to c").at(0).name == L"0");
        CHECK(run(L"1 km in m").at(0).name == L"1000");
        CHECK(run(L"1 km in kg").empty());
        CHECK(run(L"shutdown in 30 minutes").at(0).id == L"power:30");
        CHECK(run(L"shutdown in 30 minutes & calc").empty());
        CHECK(run(L"shutdown in 0 minutes").empty());
        CHECK(run(L"Open Task Manager").at(0).id == L"tasks");
        CHECK(run(L"Wi-Fi settings").at(0).kind == Kind::Setting);
        CHECK(run(L"Open downloads").at(0).id == L"downloads");
        CHECK(run(L"show CPU usage").at(0).id == L"hub:5");
        CHECK(run(L"clear clipboard").at(0).id == L"clearclip");
    }
    else if (test == "catalog_ranking")
    {
        State s;
        s.apps = discover();
        CHECK(!s.apps.empty());
        int verified = 0;
        for (auto& a : s.apps)
        {
            // Deliberately give an exact file match every usage advantage on both publication passes.
            Item file(a.name, L"C:\\Docs\\conflict", L"File", Kind::File);
            s.history = {file};
            s.launches[file.id] = 100;
            auto q = parseQuery(a.name, Scope::All);
            if (q.explicitFilter || a.name.size() > 256)
                continue;
            auto first = rankResults(q, s, {}, {});
            auto delayed = rankResults(q, s, {}, {file});
            CHECK(!first.empty() && !delayed.empty());
            CHECK(first.front().kind == Kind::App && first.front().id == delayed.front().id);
            CHECK(lower(first.front().name) == lower(a.name));
            ++verified;
        }
        std::cout << "verified app titles=" << verified << " catalog=" << s.apps.size() << "\n";
        CHECK(verified > 0);
    }
    else if (test == "scopes")
    {
        State s;
        s.apps = {{L"Code", L"app:editor", L"App", Kind::App, L"shared"},
                  {L"Code", L"app:link", L"App", Kind::App, L"shared"}};
        CHECK(rankResults(parseQuery(L"code", Scope::Apps), s, {}, {}, true).size() == 1);
        CHECK(!parseQuery(L"app:demo", Scope::All).useIndex(s.cfg));
        CHECK(!parseQuery(L"settings:demo", Scope::All).useIndex(s.cfg));
        CHECK(!parseQuery(L"cmd:echo", Scope::All).useIndex(s.cfg));
        CHECK(parseQuery(L"folder:demo", Scope::All).useIndex(s.cfg));
        std::atomic_uint gen = 4;
        for (auto scope : {Scope::Folders, Scope::Documents, Scope::Images, Scope::Web})
        {
            bool error = false;
            auto rows = indexed(L"test", 4, gen, error, scope == Scope::Web, scope);
            CHECK(!error);
            auto shown = rankResults(parseQuery(L"test", scope), s, {}, rows);
            for (auto& x : shown)
                CHECK(categoryOf(x) == scope);
        }
    }
    else if (test == "intent")
    {
        State data;
        for (wstring name : {L"Google Chrome", L"Visual Studio Code", L"Spotify", L"Notepad", L"Calculator"})
            data.apps.emplace_back(name, L"app:" + name);
        vector<Item> files;
        for (wstring name : {L"Chrome", L"VS Code", L"notepad", L"Spotify", L"Calculator", L"notepad.txt",
                             L"resume.pdf", L"cover.jpg"})
            files.emplace_back(name, L"C:\\Docs\\" + name, L"File", Kind::File);
        data.history = files;
        for (auto& x : files)
            data.launches[x.id] = 100;
        files.emplace_back(L"Projects", L"C:\\Projects", L"Folder", Kind::Folder);
        vector<Item> extra{{L"Bluetooth", L"ms-settings:bluetooth", L"Settings", Kind::Setting}};
        auto find = [&](wstring q) { return rankResults(parseQuery(q, Scope::All), data, extra, files); };
        for (auto q : {L"chrome", L"VS Code", L"calculator", L"Spotify", L"notepad", L"notpead", L"VSC",
                       L"goog", L"calc", L"app:chrome"})
        {
            auto hits = find(q);
            CHECK(!hits.empty() && hits.front().kind == Kind::App);
        }
        CHECK(find(L"app:chrome").size() == 1);
        data.apps.emplace_back(L"Editor 2.0", L"app:editor");
        files.emplace_back(L"Editor 2.0", L"C:\\Docs\\Editor 2.0", L"File", Kind::File);
        CHECK(find(L"Editor 2.0").at(0).kind == Kind::App);
        CHECK(find(L"file:Editor 2.0").at(0).kind == Kind::File);
        CHECK(find(L"notepad.txt").at(0).kind == Kind::File);
        CHECK(find(L"file:resume").at(0).name == L"resume.pdf");
        CHECK(find(L"folder:projects").at(0).kind == Kind::Folder);
        CHECK(find(L"settings:bluetooth").at(0).kind == Kind::Setting);
        CHECK(find(L"image:cover").size() == 1 && find(L"doc:cover").empty());
        CHECK(find(L"cmd:ipconfig").empty());
        data.cfg.commands = 1;
        CHECK(find(L"cmd:ipconfig").at(0).kind == Kind::Cmd);
        data.cfg.aliases[L"app:Notepad"] = L"scratch";
        CHECK(find(L"scratch").at(0).name == L"Notepad");
        auto hits = find(L"chrome");
        CHECK(keepSelection(hits, hits.back().id, true) == int(hits.size()) - 1);
        CHECK(keepSelection(hits, hits.back().id, false) == 0);
        data.cfg.files = 0;
        CHECK(find(L"file:resume").empty());
    }
    else if (test == "migration")
    {
        auto path =
            fs::temp_directory_path() / (L"auramigrate-" + to_wstring(GetCurrentProcessId()) + L".json");
        CHECK(!fs::exists(path));
        std::ofstream(path) << R"({"version":1,"theme":6,"edge":3,"pins":["app:Test"]})";
        Settings s;
        CHECK(loadSettings(path, s) && s.theme == 6 && s.edge == 3 && s.pins.size() == 1 && s.priority);
        s.aliases[L"app:Test"] = L"custom";
        s.tiles = {4, 2, 1};
        CHECK(saveSettings(path, s, false));
        Settings t;
        CHECK(loadSettings(path, t) && t.aliases == s.aliases && t.tiles == s.tiles && t.pins == s.pins);
        std::ofstream(path) << R"({"version":2,"tiles":[3,3]})";
        CHECK(!loadSettings(path, t));
        fs::remove(path);
    }
    else if (test == "ranking")
    {
        CHECK(score(L"notepad", L"note") > score(L"onenote", L"note"));
        CHECK(score(L"notepad", L"notpead") > score(L"other", L"notpead"));
        CHECK(score(L"notepad", L"ntpd") > 0);
        CHECK(score(L"東京", L"東") > 0);
        CHECK(score(L"", L"abc") == 0);
        CHECK(score(wstring(500, L'a'), wstring(64, L'b')) == 0);
    }
    else if (test == "calculator")
    {
        CHECK(calculate(L"=(3+4)*-2") == -14);
        CHECK(calculate(L"1+8/4") == 3);
        for (auto s : {L"1/0", L"2+()1", L"2foo", L"(1+4", L"()1", L"1&2"})
            CHECK(!calculate(s));
        CHECK(!calculate(wstring(500, L'(')));
    }
    else if (test == "commands")
    {
        Settings s;
        CHECK(suggestions(L"cmd echo hello", s).empty());
        CHECK(suggestions(L"ps Write-Output 1", s).empty());
        s.commands = 1;
        CHECK(suggestions(L"cmd echo hello", s).front().kind == Kind::Cmd);
        CHECK(suggestions(L"ps echo 1", s).front().kind == Kind::Power);
        CHECK(!local(L"\\\\server\\folder"));
        CHECK(!local(L"C:\\apps\\..\\bad.exe"));
        CHECK(!local(L"C:\\app.exe:stream"));
        CHECK(!local(L"file://something"));
    }
    else if (test == "catalog")
    {
        auto items = discover();
        CHECK(!items.empty() && items.size() <= 4096);
        unsigned resolved = 0;
        for (auto& x : items)
        {
            PIDLIST_ABSOLUTE p = nullptr;
            if (SUCCEEDED(SHParseDisplayName((L"shell:AppsFolder\\" + x.id.substr(4)).c_str(), nullptr, &p, 0,
                                             nullptr)))
            {
                CoTaskMemFree(p);
                ++resolved;
            }
        }
        std::cout << "resolved=" << resolved << " catalog=" << items.size() << "\n";
        CHECK(resolved > 0);
    }
    else if (test == "index")
    {
        std::atomic_uint gen = 1;
        bool err = false;
        CHECK(indexed(L"ab' OR 1=1", 1, gen, err).empty() && !err);
        auto rows = indexed(L"pdf", 1, gen, err);
        std::cout << "local indexed hits=" << rows.size() << " error=" << err << "\n";
        CHECK(!err);
        CHECK(rows.size() <= 32);
        for (auto& r : rows)
            CHECK(local(r.id));
        ++gen;
        CHECK(indexed(L"pdf", 1, gen, err).empty());
    }
    else if (test == "contrast")
    {
        auto lum = [](unsigned c) {
            auto ch = [](unsigned a) {
                double v = (a & 255) / 255.;
                return v <= 0.04045 ? v / 12.92 : pow((v + .055) / 1.055, 2.4);
            };
            return .2126 * ch(c >> 16) + .7152 * ch(c >> 8) + .0722 * ch(c);
        };
        for (auto& p : themes)
            for (auto bg : {p.bg, p.end, blend(p.end, p.accent, 18)})
            {
                auto a = lum(bg), b = lum(p.fg);
                CHECK((std::max(a, b) + .05) / (std::min(a, b) + .05) >= 4.5);
            }
    }
    else if (test == "search_priority")
    {
        State s;
        s.apps = {{L"Note", L"app:note"}, {L"Notepad", L"app:notepad"}, {L"Notepad++", L"app:npp"},
                  {L"OneNote", L"app:onenote"}};
        s.launches[L"app:onenote"] = 50;
        vector<Item> extra{{L"Note Settings", L"ms-settings:note", L"Settings", Kind::Setting}};
        vector<Item> files{{L"note.txt", L"C:\\Docs\\note.txt", L"File", Kind::File},
                           {L"Note", L"C:\\Docs\\Note", L"Folder", Kind::Folder},
                           {L"note.html", L"C:\\Docs\\note.html", L"File", Kind::File}};
        auto hits = rankResults(parseQuery(L"note", Scope::All), s, extra, files, true);
        CHECK(hits.size() >= 6);
        CHECK(hits[0].id == L"app:note"); // 1. Exact app match first
        CHECK(hits[1].kind == Kind::App && hits[2].kind == Kind::App); // 2-3. Relevant & frequent apps
        size_t setIdx = 0, fileIdx = 0, webIdx = 0;
        for (size_t i = 0; i < hits.size(); ++i)
        {
            if (hits[i].kind == Kind::Setting)
                setIdx = i;
            else if (hits[i].id == L"C:\\Docs\\note.txt")
                fileIdx = i;
            else if (hits[i].id == L"C:\\Docs\\note.html")
                webIdx = i;
        }
        CHECK(setIdx > 2 && fileIdx > setIdx && webIdx > fileIdx); // 4. Settings > 5. Files > 6. Web
    }
    else if (test == "battery")
    {
        auto chg = classifyBattery(true, 57, true, true, false, false, false, false, -1, -1, 15000, 45000, 30000);
        CHECK(chg.present && chg.charging && !chg.discharging && !chg.full && !chg.critical);
        CHECK(chg.statusLabel == L"Charging" && chg.chargeSeconds == 3600);
        auto plug = classifyBattery(true, 57, true, false, false, false, false, false, -1, -1, 0, 45000, 25000);
        CHECK(plug.acOnline && !plug.charging && !plug.full && plug.statusLabel == L"Plugged in · Not charging");
        auto full = classifyBattery(true, 100, true, false, false, false, false, false, -1, -1, 0, 45000, 45000);
        CHECK(full.full && !full.charging && full.statusLabel == L"Fully charged");
        auto crit = classifyBattery(true, 8, false, false, true, true, false, true, 900, -1, -10000, 45000, 3600);
        CHECK(crit.critical && !crit.charging && crit.saver && crit.remainingSeconds == 900);
        auto desk = classifyBattery(false, -1, true, false, false, false, false, false, -1, -1, 0, 0, 0);
        CHECK(!desk.present && desk.percent == -1 && desk.statusLabel == L"AC power · No battery");
    }
    else if (test == "glass_engine")
    {
        Settings s;
        for (int gm = 0; gm <= 7; ++gm)
        {
            s.glassMode = gm;
            for (int th : {0, 3})
            {
                s.theme = th;
                auto m = resolveGlass(s);
                CHECK(int(m.mode) == gm);
                CHECK(contrastRatio(m.bg, m.fg) >= 4.5);
            }
        }
        s.reducedTransparency = 1;
        auto rt = resolveGlass(s);
        CHECK(!rt.liveHostBackdrop && rt.refraction == 0.0f && rt.blurStdDev == 0.0f);
        s.reducedTransparency = 0;
        s.highContrast = 1;
        auto hc = resolveGlass(s);
        CHECK(!hc.liveHostBackdrop && hc.refraction == 0.0f && contrastRatio(hc.bg, hc.fg) >= 4.5);
        int rec = recommendProfile();
        CHECK(rec >= 0 && rec <= 3);
        s.highContrast = 0;
        s.reducedTransparency = 0;
        s.glow = 90;
        auto sg = resolveGlass(s);
        CHECK(sg.glowStrength > 0.8f && sg.cyanGlow != 0 && sg.violetGlow != 0);
    }
    else if (test == "motion_engine")
    {
        motion::Spring sp;
        sp.snap(100.0);
        sp.setTarget(240.0);
        CHECK(!sp.settled());
        for (int step = 0; step < 180 && sp.step(1.0 / 120.0); ++step)
            ;
        CHECK(sp.settled() && std::abs(sp.value - 240.0) < 0.01);

        motion::SpringRect sr;
        sr.snap(0, 0, 200, 30, 15);
        sr.setTarget(0, 0, 420, 180, 22);
        for (int step = 0; step < 200 && sr.step(1.0 / 60.0); ++step)
            ;
        CHECK(sr.settled() && std::abs(sr.w.value - 420.0) < 0.05 && std::abs(sr.h.value - 180.0) < 0.05);

        double stiff = 0.0, damp = 0.0;
        motion::springParams(60, 150, 1, stiff, damp);
        CHECK(stiff > 50.0 && damp > 5.0);
        CHECK(motion::stagger(0, 0.5) == 1.0 && motion::easeOutCubic(-1.0) == 0.0);
    }
    else if (test == "search_clip")
    {
        auto pq = parseQuery(L"clip:hello", Scope::All);
        CHECK(pq.clipOnly && pq.explicitFilter && pq.text == L"hello");
        State st;
        st.cfg.clipHistory = 0;
        auto hitsOff = rankResults(pq, st, {}, {});
        CHECK(hitsOff.size() == 1 && hitsOff[0].id == L"clip_enable");
    }
    else if (test == "modules_v4")
    {
        auto dir = fs::temp_directory_path() / (L"AuraBar-v4-" + to_wstring(GetCurrentProcessId()) + L"-" +
                                                to_wstring(GetTickCount64()));
        CHECK(fs::create_directory(dir));
        auto p = dir / L"v4.json";
        Settings s, t;
        s.glassMode = 2;
        s.blurAmount = 80;
        s.refraction = 70;
        s.menuBar = 1;
        s.notch = 1;
        s.notchStyle = 2;
        s.clipHistory = 1;
        s.glow = 91;
        s.signatureCurve = 1;
        s.notchSize = 2;
        s.splitDesktop = 1;
        s.dockRecycle = 1;
        s.gamingAutoPause = 1;
        s.modules = {{0, 4}, {1, 2}, {35, 1}, {36, 1}};
        CHECK(saveSettings(p, s));
        CHECK(loadSettings(p, t));
        CHECK(t.glassMode == 2 && t.blurAmount == 80 && t.notchStyle == 2 && t.clipHistory == 1);
        CHECK(t.glow == 91 && t.signatureCurve == 1 && t.notchSize == 2 && t.splitDesktop == 1 &&
              t.dockRecycle == 1 && t.gamingAutoPause == 1);
        CHECK(t.modules == s.modules);

        std::ofstream(p) << R"({"version":4,"modules":[{"id":0,"span":3}]})";
        CHECK(!loadSettings(p, t));
        std::ofstream(p) << R"({"version":4,"modules":[{"id":0,"span":1},{"id":0,"span":2}]})";
        CHECK(!loadSettings(p, t));
        std::ofstream(p) << R"({"version":4,"modules":[{"id":99,"span":1}]})";
        CHECK(!loadSettings(p, t));
        fs::remove(p);
        fs::remove(p.wstring() + L".bak");
        fs::remove(dir);
    }
    else if (test == "layer_manager")
    {
        WindowSnapshot base;
        CHECK(evaluateVisibility(VisibilityMode::AlwaysOnTop, base) == LayerPlacement::TopmostVisible);

        WindowSnapshot locked = base;
        locked.sessionLocked = true;
        for (int vm = 0; vm <= 4; ++vm)
            CHECK(evaluateVisibility(VisibilityMode(vm), locked) == LayerPlacement::Hidden);

        WindowSnapshot uac = base;
        uac.secureDesktop = true;
        for (int vm = 0; vm <= 4; ++vm)
            CHECK(evaluateVisibility(VisibilityMode(vm), uac) == LayerPlacement::Hidden);

        WindowSnapshot fsWin = base;
        fsWin.foregroundIsFullscreen = true;
        fsWin.yieldFullscreenSetting = true;
        fsWin.foregroundIsOwn = false;
        for (int vm = 0; vm <= 4; ++vm)
            CHECK(evaluateVisibility(VisibilityMode(vm), fsWin) == LayerPlacement::Hidden);

        WindowSnapshot desk = base;
        desk.foregroundIsDesktop = true;
        CHECK(evaluateVisibility(VisibilityMode::DesktopOnly, desk) == LayerPlacement::TopmostVisible);

        WindowSnapshot appOverlap = base;
        appOverlap.foregroundOverlapsRect = true;
        CHECK(evaluateVisibility(VisibilityMode::DesktopOnly, appOverlap) == LayerPlacement::Hidden);

        WindowSnapshot maxSnap = base;
        maxSnap.foregroundOverlapsRect = true;
        maxSnap.foregroundIsMaximizedOrSnapped = true;
        CHECK(evaluateVisibility(VisibilityMode::Intelligent, maxSnap) == LayerPlacement::TopmostCollapsed);
        maxSnap.edgeHovered = true;
        CHECK(evaluateVisibility(VisibilityMode::Intelligent, maxSnap) == LayerPlacement::TopmostVisible);

        WindowSnapshot hideSnap = base;
        CHECK(evaluateVisibility(VisibilityMode::AutoHide, hideSnap) == LayerPlacement::TopmostCollapsed);
        hideSnap.edgeHovered = true;
        CHECK(evaluateVisibility(VisibilityMode::AutoHide, hideSnap) == LayerPlacement::TopmostVisible);

        RECT rc{0, 0, 200, 32};
        CHECK(pointInGlassGeometry({100, 16}, rc, 14, GlassShape::SculptedNotch));
        CHECK(!pointInGlassGeometry({1, 2}, rc, 14, GlassShape::SculptedNotch));
        CHECK(!pointInGlassGeometry({1, 1}, rc, 16, GlassShape::Rounded));
        CHECK(pointInGlassGeometry({100, 16}, rc, 16, GlassShape::Rounded));

        // Verify monotonic Z-order band invariant: Notch > Dock > MenuBar among topmost windows.
        HWND mb = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"STATIC", L"",
                                  WS_POPUP | WS_VISIBLE, -100, -100, 20, 10, nullptr, nullptr, nullptr, nullptr);
        HWND dk = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"STATIC", L"",
                                  WS_POPUP | WS_VISIBLE, -100, -100, 20, 10, nullptr, nullptr, nullptr, nullptr);
        HWND nt = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"STATIC", L"",
                                  WS_POPUP | WS_VISIBLE, -100, -100, 20, 10, nullptr, nullptr, nullptr, nullptr);
        CHECK(mb && dk && nt);
        layerRegister(mb, LayerBand::MenuBar);
        layerRegister(dk, LayerBand::Dock);
        layerRegister(nt, LayerBand::Notch);
        layerSetState(mb, true, false);
        layerSetState(dk, true, false);
        layerSetState(nt, true, false);
        layerRestack();
        auto rank = [&](HWND target) {
            int pos = 0;
            for (HWND w = GetTopWindow(nullptr); w; w = GetNextWindow(w, GW_HWNDNEXT), ++pos)
                if (w == target)
                    return pos;
            return 99999;
        };
        int rNt = rank(nt), rDk = rank(dk), rMb = rank(mb);
        CHECK(rNt < rDk && rDk < rMb);
        layerUnregister(mb);
        layerUnregister(dk);
        layerUnregister(nt);
        DestroyWindow(mb);
        DestroyWindow(dk);
        DestroyWindow(nt);
    }
    else if (test == "visibility_v5")
    {
        auto dir = fs::temp_directory_path() / (L"AuraBar-v5-" + to_wstring(GetCurrentProcessId()) + L"-" +
                                                to_wstring(GetTickCount64()));
        CHECK(fs::create_directory(dir));
        auto p = dir / L"v5.json";

        std::ofstream(p) << R"({"version":4,"reserveSpace":1,"hide":0})";
        Settings m1;
        CHECK(loadSettings(p, m1) && m1.dockVisibility == 4 && m1.reserveSpace == 1 && m1.hide == 0);

        std::ofstream(p) << R"({"version":4,"reserveSpace":0,"hide":1})";
        Settings m2;
        CHECK(loadSettings(p, m2) && m2.dockVisibility == 3 && m2.hide == 1);

        Settings s, t;
        s.notchVisibility = 1;
        s.dockVisibility = 4;
        CHECK(saveSettings(p, s));
        CHECK(loadSettings(p, t) && t.notchVisibility == 1 && t.dockVisibility == 4 && t.reserveSpace == 1);

        std::ofstream(p) << R"({"version":5,"notchVisibility":9})";
        CHECK(!loadSettings(p, t));

        fs::remove(p);
        fs::remove(p.wstring() + L".bak");
        fs::remove(dir);
    }
    else if (test == "configuration" || test == "malformed")
    {
        auto dir = fs::temp_directory_path() / (L"AuraBar-test-" + to_wstring(GetCurrentProcessId()) + L"-" +
                                                to_wstring(GetTickCount64()));
        CHECK(fs::create_directory(dir));
        auto p = dir / L"test.json";
        Settings s, t;
        if (test == "configuration")
        {
            s.commands = 1;
            s.pins = {L"app:example.東京", L"app:tools"};
            for (int i = 0; i < 15; i++)
            {
                s.theme = i;
                CHECK(saveSettings(p, s));
                CHECK(loadSettings(p, t));
                CHECK(t.theme == i && t.pins == s.pins);
            }
            CHECK(loadSettings(p.wstring() + L".bak", t) && t.theme == 13);
            t.pins.clear();
            CHECK(loadSettings(p, t, true) && !t.commands && t.pins.empty());
            s.pins.clear();
            CHECK(saveSettings(p, s));
            CHECK(loadSettings(p, t) && t.pins.empty());
            fs::remove(p.wstring() + L".bak");
        }
        else
        {
            for (auto data :
                 {R"({)", R"({"version":1,"theme":12})", R"({"version":1,"gap":1.5})",
                  R"({"version":1,"script":"run"})", R"({"version":1,"pins":["exe:C:\\..\\bad.exe"]})",
                  R"({"version":1,"pins":["app:x","app:x"]})", R"({"version":1,"pins":["https://invalid"]})"})
            {
                std::ofstream(p) << data;
                CHECK(!loadSettings(p, t));
            }
            std::ofstream(p) << std::string(80000, ' ');
            CHECK(!loadSettings(p, t));
        }
        fs::remove(p);
        fs::remove(dir);
    }
    else
        return 2;
    RoUninitialize();
    return 0;
}
