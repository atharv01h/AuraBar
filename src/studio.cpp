#include "hub.h"
#include "ui.h"
#include "devices.h"
#include "search.h"
#include <commdlg.h>
#include <psapi.h>
namespace
{
constexpr const wchar_t* pages[] = {L"Appearance",  L"Layout",      L"Sections",    L"Behavior",
                                    L"Search",      L"Widgets",     L"Performance", L"Profiles",
                                    L"About",       L"Fine tuning", L"Ranking",     L"Start & panels",
                                    L"System tray", L"Themes",      L"App library"};
constexpr const wchar_t* symbols[] = {L"\uE790", L"\uE8A1", L"\uECA5", L"\uE7C9", L"\uE721",
                                      L"\uE9D9", L"\uE9D9", L"\uE8B7", L"\uE946", L"\uE771",
                                      L"\uE8CB", L"\uE80F", L"\uE995", L"\uE790", L"\uE8F1"};
constexpr int order[] = {13, 0, 9, 1, 2, 3, 4, 10, 14, 11, 12, 5, 6, 7, 8};
struct Studio
{
    int page = 13, dpi = 96;
    HFONT font = nullptr;
    Settings saved;
    vector<Settings> undo;
    vector<HWND> controls;
    HWND nav = nullptr;
    int px(int n) { return scale(n, dpi); }
    HWND add(const wchar_t* cls, const wchar_t* text, int x, int y, int w, int ht, int id, int style)
    {
        HWND h = CreateWindowExW(0, cls, text, WS_VISIBLE | WS_CHILD | WS_TABSTOP | style, px(x), px(y),
                                 px(w), px(ht), app.studio, HMENU(INT_PTR(id)), module(), nullptr);
        SendMessageW(h, WM_SETFONT, WPARAM(font), TRUE);
        return h;
    }
    void button(const wchar_t* text, int x, int y, int w, int id, int height = 34)
    {
        controls.push_back(add(L"BUTTON", text, x, y, w, height, id, BS_OWNERDRAW));
    }
    void record()
    {
        if (undo.size() >= 40)
            undo.erase(undo.begin());
        undo.push_back(app.cfg);
    }
    void build()
    {
        for (auto h : controls)
            DestroyWindow(h);
        controls.clear();
        int y = 117;
        for (size_t i = 0; i < settingsSchema.size(); ++i)
        {
            auto& o = settingsSchema[i];
            if (o.page != page)
                continue;
            if (o.lo == 0 && o.hi == 1 && wstring(o.choices) == L"Off|On")
            {
                button(app.cfg.*o.field ? L"On" : L"Off", 675, y, 108, 600 + int(i));
                y += 51;
                continue;
            }
            auto h = add(L"COMBOBOX", L"", 526, y, 260, 360, 100 + int(i),
                         CBS_DROPDOWNLIST | CBS_HASSTRINGS | CBS_OWNERDRAWFIXED | WS_VSCROLL);
            controls.push_back(h);
            wstring choices = o.choices;
            for (int n = o.lo; n <= o.hi; ++n)
            {
                auto at = choices.find(L'|');
                wstring label = o.field == &Settings::theme ? themes[n].name
                                : *o.choices                ? choices.substr(0, at)
                                                            : to_wstring(n);
                if (at != wstring::npos)
                    choices.erase(0, at + 1);
                SendMessageW(h, CB_ADDSTRING, 0, LPARAM(label.c_str()));
            }
            SendMessageW(h, CB_SETITEMHEIGHT, WPARAM(-1), px(26));
            SendMessageW(h, CB_SETCURSEL, app.cfg.*o.field - o.lo, 0);
            y += 51;
        }
        if (page == 13)
        {
            for (int i = 0; i < 15; i++)
                button(themes[i].name, 226 + (i % 3) * 192, 109 + i / 3 * 73, 181, 400 + i, 64);
            button(L"Preview Search", 226, 490, 180, 20);
            button(L"Control Center", 418, 490, 180, 21);
            button(L"Preview Start", 610, 490, 180, 22);
        }
        if (page == 6)
            button(L"Refresh measurements", 237, 312, 202, 11);
        if (page == 7)
        {
            button(L"Import profile…", 236, 180, 235, 5);
            button(L"Export profile…", 488, 180, 235, 6);
            button(L"Restore last backup", 236, 232, 235, 7);
            button(L"Reset defaults", 488, 232, 235, 8);
        }
        if (page == 9)
        {
            button(L"Background tint…", 236, 354, 235, 12);
            button(L"Gradient tint…", 488, 354, 235, 13);
            button(L"Accent color…", 236, 406, 235, 14);
            button(L"Clear colors", 488, 406, 235, 15);
        }
        if (page == 8)
        {
            button(L"Open data folder", 236, 334, 194, 10);
            button(L"Apply and edit tools", 445, 334, 195, 25);
        }
        if (page == 4 || page == 10)
            button(L"Preview Search", 236, 490, 194, 20);
        if (page == 11)
        {
            button(L"Preview Start", 236, 473, 194, 22);
            button(L"Preview Search", 445, 473, 194, 20);
        }
        if (page == 12)
        {
            button(L"Edit control tiles", 236, 451, 194, 23);
            button(L"Preview calendar", 445, 451, 194, 24);
        }
        if (page == 14)
        {
            auto h =
                add(L"COMBOBOX", L"", 236, 158, 531, 300, 70, CBS_DROPDOWNLIST | CBS_HASSTRINGS | WS_VSCROLL);
            controls.push_back(h);
            for (auto& x : app.apps)
                SendMessageW(h, CB_ADDSTRING, 0, LPARAM(x.name.c_str()));
            auto edit = add(L"EDIT", L"", 236, 210, 270, 32, 71, WS_BORDER | ES_AUTOHSCROLL);
            SendMessageW(edit, EM_SETLIMITTEXT, 48, 0);
            SendMessageW(edit, EM_SETCUEBANNER, TRUE, LPARAM(L"Type an alias"));
            controls.push_back(edit);
            button(L"Set alias", 518, 208, 113, 72);
            button(L"Remove", 642, 208, 125, 73);
            button(L"Choose folder…", 236, 379, 200, 74);
            button(L"Clear folder", 452, 379, 160, 75);
            if (!app.apps.empty())
            {
                SendMessageW(h, CB_SETCURSEL, 0, 0);
                aliasText();
            }
            else if (!app.ready)
                submit({}, false, true);
        }
        button(L"Undo", 225, 562, 90, 4);
        button(L"Cancel", 567, 562, 100, IDCANCEL);
        button(L"Apply", 681, 562, 109, IDOK);
        EnableWindow(GetDlgItem(app.studio, 4), !undo.empty());
        redraw(app.studio);
        redraw(nav);
    }
    void aliasText()
    {
        int n = int(SendDlgItemMessageW(app.studio, 70, CB_GETCURSEL, 0, 0));
        if (n < 0 || n >= int(app.apps.size()))
            return;
        auto it = app.cfg.aliases.find(app.apps[n].id);
        SetDlgItemTextW(app.studio, 71, it == app.cfg.aliases.end() ? L"" : it->second.c_str());
    }
    void chooseFolder()
    {
        ComPtr<IFileOpenDialog> dlg;
        if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg))))
            return;
        dlg->SetOptions(FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST | FOS_DONTADDTORECENT);
        ComPtr<IShellItem> item;
        if (FAILED(dlg->Show(app.studio)) || FAILED(dlg->GetResult(&item)))
            return;
        PWSTR path = nullptr;
        if (FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)))
            return;
        wstring dir = path;
        CoTaskMemFree(path);
        if (!local(dir) || (GetFileAttributesW(dir.c_str()) & FILE_ATTRIBUTE_REPARSE_POINT))
            return warn(app.studio, L"Choose a local folder on a fixed disk.");
        record();
        app.cfg.portable = dir;
        build();
    }
    void paint()
    {
        auto c = palette(app.cfg);
        auto h = app.studio;
        Canvas g(h, c, app.cfg.profile);
        auto text = [&](int x, int y, int w, wstring s, int size = 14, bool bold = false,
                        unsigned color = 0) {
            g.label(box(px(x), px(y), px(w), px(32)), s, px(size), color ? color : c.fg, false, false, bold);
        };
        auto muted = blend(c.fg, c.end, 25);
        g.rect(box(0, 0, px(199), px(615)), blend(c.bg, 0, 10));
        g.icon(box(px(18), px(17), px(35), px(35)), LoadIconW(module(), MAKEINTRESOURCEW(1)));
        text(62, 18, 134, L"Aura Studio", 18, true);
        text(226, 21, 450, pages[page], 26, true);
        text(227, 57, 568,
             page == 13   ? L"Choose a theme and see it on your desktop."
             : page == 14 ? L"Local aliases and portable applications"
                          : L"Changes preview live. Select Apply to save.",
             14, false, muted);
        int y = 116;
        for (auto& o : settingsSchema)
            if (o.page == page)
            {
                g.rect(box(px(225), px(y - 6), px(570), px(45)), blend(c.bg, c.fg, 5), px(c.curve));
                text(241, y, 270, o.title, 14, true);
                y += 51;
            }
        if (page == 12)
            text(236, 411, 550, L"Use the pencil to reorder, add or remove controls.", 13, false, muted);
        if (page == 14)
        {
            text(236, 115, 535, L"Application alias", 17, true);
            text(236, 300, 535, L"Portable application folder", 17, true);
            text(236, 333, 535, app.cfg.portable.empty() ? L"No folder selected" : app.cfg.portable, 13,
                 false, muted);
            text(236, 424, 535, L"Only local .exe files directly inside this folder are indexed.", 13, false,
                 muted);
        }
        if (page == 6)
        {
            PROCESS_MEMORY_COUNTERS_EX2 m{};
            m.cb = sizeof m;
            if (GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&m),
                                     sizeof m))
            {
                text(226, 176, 405,
                     L"Private working set     " + to_wstring(m.PrivateWorkingSetSize / 1024) + L" KiB");
                text(226, 212, 405,
                     L"Private commit             " + to_wstring(m.PrivateUsage / 1024) + L" KiB");
                text(226, 248, 405,
                     L"Total working set        " + to_wstring(m.WorkingSetSize / 1024) + L" KiB");
            }
        }
        if (page == 7)
        {
            text(226, 111, 446, L"Profiles include appearance, behavior and search.");
            text(226, 139, 446, L"Imports preserve your pins and disable commands.");
            text(226, 305, 446, L"Apply writes a local backup of the last valid settings.");
        }
        if (page == 8)
        {
            text(226, 118, 440, L"AuraBar   2.2.0   /   x64", 18, true);
            text(226, 156, 440, L"AuraBar — Created and Developed by Atharv Hatwar");
            text(226, 205, 440, L"Local search. No telemetry or automatic updates.");
            text(226, 239, 440, L"Recovery shortcut    Ctrl + Alt + Shift + R");
            text(226, 270, 440, L"Use the tray menu to restore the Windows taskbar.");
        }

        g.rect(box(px(225), px(543), px(570), 1), blend(c.end, c.fg, 18));
        text(339, 562, 214, themes[app.cfg.theme].name, 13, true, c.accent);
    }
    void draw(const DRAWITEMSTRUCT& d)
    {
        auto c = palette(app.cfg);
        auto dc = d.hDC;
        int save = SaveDC(dc);
        SetBkMode(dc, TRANSPARENT);
        SelectObject(dc, font);
        auto fill = [&](RECT r, unsigned color, int radius = 0) {
            SelectObject(dc, GetStockObject(DC_BRUSH));
            SetDCBrushColor(dc, rgb(color));
            SelectObject(dc, GetStockObject(NULL_PEN));
            if (radius)
                RoundRect(dc, r.left, r.top, r.right, r.bottom, px(radius * 2), px(radius * 2));
            else
                FillRect(dc, &r, HBRUSH(GetStockObject(DC_BRUSH)));
        };
        auto label = [&](RECT r, const wstring& t, unsigned col, bool center = false) {
            SetTextColor(dc, rgb(col));
            DrawTextW(dc, t.c_str(), -1, &r,
                      DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS | (center ? DT_CENTER : 0));
        };
        auto r = d.rcItem;
        bool on = d.itemState & ODS_SELECTED;
        if (d.CtlType == ODT_LISTBOX && d.itemID < std::size(pages))
        {
            int n = order[d.itemID];
            fill(r, blend(c.bg, 0, 10));
            if (on)
                fill(r, blend(c.bg, c.accent, 20), 11);
            r.left += px(14);
            auto f = CreateFontW(-px(16), 0, 0, 0, 400, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0,
                                 L"Segoe Fluent Icons");
            SelectObject(dc, f);
            label(r, symbols[n], on ? c.accent : c.fg);
            SelectObject(dc, font);
            DeleteObject(f);
            r.left += px(31);
            label(r, pages[n], on ? c.accent : c.fg);
        }
        else if (d.CtlType == ODT_COMBOBOX && d.itemID != UINT(-1))
        {
            wchar_t txt[128]{};
            SendMessageW(d.hwndItem, CB_GETLBTEXT, d.itemID, LPARAM(txt));
            fill(r, blend(c.bg, on ? c.accent : c.fg, on ? 20 : 10));
            r.left += px(9);
            label(r, txt, c.fg);
        }
        else if (d.CtlType == ODT_BUTTON)
        {
            fill(r, c.end);
            if (d.CtlID >= 600 && d.CtlID < 600 + std::size(settingsSchema))
            {
                auto& o = settingsSchema[d.CtlID - 600];
                bool enabled = app.cfg.*o.field != 0;
                fill(r, blend(c.bg, c.fg, 5));
                label(box(px(2), 0, px(44), px(34)), enabled ? L"On" : L"Off", c.fg, true);
                fill(box(px(52), px(5), px(46), px(24)), enabled ? c.accent : blend(c.bg, c.fg, 35), 12);
                fill(box(px(enabled ? 77 : 55), px(8), px(18), px(18)), enabled ? c.bg : c.fg, 9);
            }
            else if (d.CtlID >= 400 && d.CtlID < 415)
            {
                int n = d.CtlID - 400;
                auto t = themes[n];
                fill(r, app.cfg.theme == n ? c.accent : blend(c.end, c.fg, 18), 12);
                InflateRect(&r, -px(2), -px(2));
                fill(r, t.bg, 11);
                fill(box(px(13), px(12), px(155), px(17)), blend(t.end, t.fg, 14), t.curve / 2);
                fill(box(px(19), px(16), px(10), px(10)), t.accent, 4);
                fill(box(px(34), px(16), px(41), px(10)), t.end, t.curve / 2);
                for (int j = 0; j < 3; j++)
                    fill(box(px(83 + 14 * j), px(16), px(10), px(10)), blend(t.accent, t.fg, j * 36), 3);
                fill(box(px(143), px(19), px(18), px(4)), t.fg, 2);
                r.top += px(29);
                r.left += px(11);
                label(r, t.name, t.fg);
            }
            else
            {
                bool primary = d.CtlID == IDOK;
                fill(r, primary ? c.accent : blend(c.end, c.fg, on ? 21 : 9), 10);
                label(r, title(d.hwndItem),
                      primary                        ? c.bg
                      : (d.itemState & ODS_DISABLED) ? blend(c.fg, c.end, 50)
                                                     : c.fg,
                      true);
            }
            if (d.itemState & ODS_FOCUS)
                DrawFocusRect(dc, &r);
        }
        RestoreDC(dc, save);
    }
    void transfer(bool save)
    {
        wchar_t path[2048]{};
        OPENFILENAMEW f{sizeof f};
        f.hwndOwner = app.studio;
        f.lpstrFile = path;
        f.nMaxFile = 2048;
        f.lpstrDefExt = L"json";
        f.lpstrFilter = L"Aura profile (*.json)\0*.json\0\0";
        f.Flags = OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST | (save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
        if (!(save ? GetSaveFileNameW(&f) : GetOpenFileNameW(&f)))
            return;
        if (!local(path) || !lower(path).ends_with(L".json") || lower(path) == lower(config().wstring()))
            return warn(app.studio, L"Choose a local JSON profile outside the current settings file.");
        Settings s = app.cfg;
        if (save)
        {
            s.pins.clear();
            s.aliases.clear();
            s.portable.clear();s.wave.clear();s.sounds=0;
            s.commands = 0;
            if (!saveSettings(path, s, false))
                warn(app.studio, L"Cannot write the profile.");
        }
        else if (loadSettings(path, s, true))
        {
            record();
            app.cfg = s;
            apply();
            build();
        }
        else
            warn(app.studio, L"Invalid or unsupported profile. Nothing changed.");
    }

    void command(int id, int code, HWND control)
    {
        if (id == 90 && code == LBN_SELCHANGE)
        {
            int n = int(SendMessageW(nav, LB_GETCURSEL, 0, 0));
            if (n >= 0 && n < int(std::size(order)))
            {
                page = order[n];
                build();
            }
            return;
        }
        if (id >= 600 && id < 600 + int(settingsSchema.size()))
        {
            auto& o = settingsSchema[id - 600];
            record();
            app.cfg.*o.field = !(app.cfg.*o.field);
            SetWindowTextW(control, app.cfg.*o.field ? L"On" : L"Off");
            apply();
            redraw(control);
            EnableWindow(GetDlgItem(app.studio, 4), TRUE);
            return;
        }
        if (id >= 400 && id < 415)
        {
            record();
            app.cfg.syncTheme = 0;
            app.cfg.theme = id - 400;
            apply();
            darkTitle(app.studio);
            for (auto child : controls)
                redraw(child);
            redraw(nav);
            redraw(app.studio);
            EnableWindow(GetDlgItem(app.studio, 4), TRUE);
            return;
        }
        if (id == 70 && code == CBN_SELCHANGE)
        {
            aliasText();
            return;
        }
        if (id == 72 || id == 73)
        {
            int n = int(SendDlgItemMessageW(app.studio, 70, CB_GETCURSEL, 0, 0));
            if (n < 0 || n >= int(app.apps.size()))
                return;
            auto key = app.apps[n].id;
            auto alias = title(GetDlgItem(app.studio, 71));
            if (id == 72 && (alias.empty() || alias.find_first_of(L":\t\r\n") != wstring::npos ||
                             (!app.cfg.aliases.contains(key) && app.cfg.aliases.size() >= 32)))
                return warn(app.studio, L"Choose a short alias without a colon. The limit is 32 aliases.");
            record();
            if (id == 72)
                app.cfg.aliases[key] = alias;
            else
                app.cfg.aliases.erase(key);
            aliasText();
            EnableWindow(GetDlgItem(app.studio, 4), TRUE);
            return;
        }
        if (id == 74)
        {
            chooseFolder();
            return;
        }
        if (id == 75)
        {
            record();
            app.cfg.portable.clear();
            build();
            return;
        }
        if (id == 25)
        {
            command(IDOK, 0, nullptr);
            if (!app.studio)
                hub::open(hub::Options);
            return;
        }
        if (id == 20 || id == 22)
        {
            showPanel(id == 22);
            return;
        }
        if (id == 21 || id == 23 || id == 24)
        {
            openFly(id == 24 ? 1 : 0);
            if (id == 23 && app.fly)
                PostMessageW(app.fly, WM_APP + 91, 0, 0);
            return;
        }
        if (id >= 100 && id < 100 + int(settingsSchema.size()) && code == CBN_SELCHANGE)
        {
            auto& o = settingsSchema[id - 100];
            int value = int(SendMessageW(control, CB_GETCURSEL, 0, 0)) + o.lo;
            if (value < o.lo || value > o.hi)
                return;
            record();
            app.cfg.*o.field = value;
            apply();
            redraw(app.studio);
            redraw(nav);
            EnableWindow(GetDlgItem(app.studio, 4), TRUE);
            return;
        }
        auto pins = app.cfg.pins;
        switch (id)
        {
        case IDOK:
            if (!saveSettings(config(), app.cfg))
                return warn(app.studio, L"Could not save settings. Check the data folder.");
            if (!app.cfg.recent)
            {
                app.history.clear();
                app.launches.clear();
            }
            if (saved.portable != app.cfg.portable)
                submit({}, false, true);
            DestroyWindow(app.studio);
            return;
        case IDCANCEL:
            app.cfg = saved;
            app.cfg.pins = pins;
            apply();
            DestroyWindow(app.studio);
            return;
        case 4:
            if (undo.empty())
                return;
            app.cfg = undo.back();
            undo.pop_back();
            break;
        case 5:
        case 6:
            transfer(id == 6);
            return;
        case 7: {
            Settings backup;
            if (!loadSettings(config().wstring() + L".bak", backup))
                return warn(app.studio, L"No valid backup found.");
            record();
            app.cfg = backup;
            break;
        }
        case 8:
            record();
            app.cfg = Settings{};
            break;
        case 10: {
            std::error_code ec;
            fs::create_directories(dataDir(), ec);
            openItem(app.studio, Item(L"Data", dataDir().wstring(), L"Folder", Kind::Folder));
            return;
        }
        case 11:
            redraw(app.studio);
            return;
        case 12:
        case 13:
        case 14: {
            static COLORREF colors[16]{};
            auto c = palette(app.cfg);
            CHOOSECOLORW select{sizeof select};
            select.hwndOwner = app.studio;
            select.lpCustColors = colors;
            select.Flags = CC_FULLOPEN | CC_RGBINIT;
            select.rgbResult = rgb(id == 12 ? c.bg : id == 13 ? c.end : c.accent);
            if (!ChooseColorW(&select))
                return;
            record();
            int value = int(rgb(select.rgbResult));
            if (id == 12)
                app.cfg.tint = value;
            else if (id == 13)
                app.cfg.tintEnd = value;
            else
                app.cfg.highlight = value;
            break;
        }
        case 15:
            record();
            app.cfg.tint = app.cfg.tintEnd = app.cfg.highlight = -1;
            break;
        default:
            return;
        }
        app.cfg.pins = pins;
        apply();
        build();
        redraw(nav);
    }
} studio;
LRESULT CALLBACK studioProc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    auto& s = studio;
    switch (msg)
    {
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
        s.paint();
        return 0;

    case WM_MEASUREITEM:
        reinterpret_cast<MEASUREITEMSTRUCT*>(lp)->itemHeight = s.px(28);
        return TRUE;
    case WM_DRAWITEM:
        s.draw(*reinterpret_cast<DRAWITEMSTRUCT*>(lp));
        return TRUE;
    case WM_CLOSE:
        s.command(IDCANCEL, 0, nullptr);
        return 0;
    case WM_COMMAND:
        s.command(LOWORD(wp), HIWORD(wp), HWND(lp));
        return 0;
    case WM_DESTROY:
        DeleteObject(s.font);
        s = Studio{};
        app.studio = nullptr;
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}
} // namespace
void showStudio()
{
    if (app.studio)
    {
        foreground(app.studio);
        return;
    }
    registerClass(L"AuraStudio", studioProc);
    auto& s = studio;
    s.saved = app.cfg;
    auto a = work(MonitorFromPoint(cursor(), MONITOR_DEFAULTTONEAREST));
    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN;
    auto h = app.studio = CreateWindowExW(WS_EX_CONTROLPARENT, L"AuraStudio", L"Aura Studio", style, a.left,
                                          a.top, 1, 1, nullptr, nullptr, module(), nullptr);
    if (!h)
        return;
    s.dpi = std::max(
        64, std::min({int(GetDpiForWindow(h)), (height(a) - 48) * 96 / 615, (width(a) - 18) * 96 / 820}));
    darkTitle(h);
    RECT r = box(0, 0, s.px(820), s.px(615));
    AdjustWindowRectExForDpi(&r, style, FALSE, WS_EX_CONTROLPARENT, s.dpi);
    SetWindowPos(h, nullptr, a.left + (width(a) - width(r)) / 2, a.top + (height(a) - height(r)) / 2,
                 width(r), height(r), SWP_NOZORDER);
    s.font = CreateFontW(-s.px(14), 0, 0, 0, 400, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0,
                         L"Segoe UI");
    s.nav = s.add(L"LISTBOX", L"", 10, 68, 178, 540, 90,
                  LBS_NOTIFY | LBS_OWNERDRAWFIXED | LBS_HASSTRINGS | LBS_NOINTEGRALHEIGHT);
    SendMessageW(s.nav, LB_SETITEMHEIGHT, 0, s.px(36));
    for (auto n : order)
        SendMessageW(s.nav, LB_ADDSTRING, 0, LPARAM(pages[n]));
    SendMessageW(s.nav, LB_SETCURSEL, 0, 0);
    s.build();
    SetWindowPos(h, HWND_TOP, 0, 0, 0, 0, SWP_SHOWWINDOW | SWP_NOMOVE | SWP_NOSIZE);
    SetForegroundWindow(h);
    SetFocus(s.nav);
    UpdateWindow(h);
}

void studioCatalogChanged()
{
    if (app.studio && studio.page == 14 && !GetWindowTextLengthW(GetDlgItem(app.studio, 71)))
        studio.build();
}
