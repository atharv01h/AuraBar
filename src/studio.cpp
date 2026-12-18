#include "hub.h"
#include "ui.h"
#include "devices.h"
#include "search.h"
#include "glass.h"
#include "clip.h"
#include <commdlg.h>
#include <psapi.h>

namespace
{
constexpr const wchar_t* pages[] = {
    L"Liquid Glass", L"Dock Layout",  L"Sections",    L"Behavior",      L"Search",
    L"Widgets",      L"Performance",  L"Profiles",    L"About",         L"Fine tuning",
    L"Ranking",      L"Start & panels", L"Control Center", L"Themes",    L"App library",
    L"Menu Bar",     L"AuraNotch"};
constexpr const wchar_t* symbols[] = {
    L"\uE790", L"\uE8A1", L"\uECA5", L"\uE7C9", L"\uE721",
    L"\uE9D9", L"\uE9D9", L"\uE8B7", L"\uE946", L"\uE771",
    L"\uE8CB", L"\uE80F", L"\uE995", L"\uE790", L"\uE8F1",
    L"\uE8A4", L"\uEC0A"};
constexpr int order[] = {13, 0, 9, 1, 2, 3, 4, 10, 14, 11, 12, 5, 6, 7, 8, 15, 16};

bool isSliderOpt(const Option& o)
{
    return o.hi - o.lo > 12;
}
bool isToggleOpt(const Option& o)
{
    return o.lo == 0 && o.hi == 1 && wstring(o.choices) == L"Off|On";
}
bool isSegmentOpt(const Option& o)
{
    return !isToggleOpt(o) && !isSliderOpt(o) && (o.hi - o.lo) >= 1 && (o.hi - o.lo) <= 3 && *o.choices;
}

struct SliderHit
{
    size_t optIdx;
    RECT trackDip;
};
struct ToggleHit
{
    int id;
    int value;
    RECT boxDip;
};

struct Studio
{
    int page = 13, dpi = 96;
    HFONT font = nullptr;
    HFONT iconFont = nullptr;
    Settings saved;
    vector<Settings> undo;
    vector<HWND> controls;
    HWND nav = nullptr;
    vector<SliderHit> sliders;
    vector<ToggleHit> segHits;
    vector<ToggleHit> notchChips;
    int dragSlider = -1;

    int px(int n) const { return scale(n, dpi); }
    int toDip(int pxVal) const { return MulDiv(pxVal, 96, dpi); }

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

    int rowStride() const
    {
        int count = 0;
        for (const auto& o : settingsSchema)
            if (o.page == page)
                ++count;
        return count >= 13 ? 30 : count >= 10 ? 35 : count >= 8 ? 41 : 47;
    }

    void build()
    {
        for (auto h : controls)
            DestroyWindow(h);
        controls.clear();
        sliders.clear();
        segHits.clear();
        notchChips.clear();
        dragSlider = -1;

        int step = rowStride();
        int rowH = step <= 31 ? 26 : step <= 36 ? 30 : 34;
        int y = 104;
        for (size_t i = 0; i < settingsSchema.size(); ++i)
        {
            auto& o = settingsSchema[i];
            if (o.page != page)
                continue;
            if (isSliderOpt(o))
            {
                sliders.push_back({i, {505, y + rowH / 2 - 10, 725, y + rowH / 2 + 10}});
                y += step;
                continue;
            }
            if (isSegmentOpt(o))
            {
                int nSeg = o.hi - o.lo + 1;
                int x0 = 492, totalW = 296, sw = (totalW - (nSeg - 1) * 4) / nSeg;
                for (int k = 0; k < nSeg; ++k)
                    segHits.push_back({int(i), o.lo + k, {x0 + k * (sw + 4), y + 2, x0 + k * (sw + 4) + sw, y + rowH - 2}});
                y += step;
                continue;
            }
            if (isToggleOpt(o))
            {
                button(app.cfg.*o.field ? L"On" : L"Off", 680, y, 108, 600 + int(i), rowH);
                y += step;
                continue;
            }
            auto h = add(L"COMBOBOX", L"", 522, y, 266, 340, 100 + int(i),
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
            SendMessageW(h, CB_SETITEMHEIGHT, WPARAM(-1), px(rowH - 6));
            SendMessageW(h, CB_SETCURSEL, app.cfg.*o.field - o.lo, 0);
            y += step;
        }

        if (page == 13)
        {
            for (int i = 0; i < 15; i++)
                button(themes[i].name, 226 + (i % 3) * 192, 106 + i / 3 * 73, 181, 400 + i, 64);
            button(L"Preview Search", 226, 488, 180, 20);
            button(L"Control Center", 418, 488, 180, 21);
            button(L"Preview Start", 610, 488, 180, 22);
        }
        if (page == 16)
        {
            const wchar_t* nfLabels[] = {L"Media",     L"Charging", L"OSD",     L"Timers",   L"Calendar",
                                         L"Downloads", L"Privacy",  L"AuraDrop", L"CPU/RAM", L"Clipboard"};
            int cy = std::max(354, y + 34);
            for (int k = 0; k < 10; ++k)
            {
                int col = k % 3, row = k / 3;
                int x0 = 226 + col * 190, y0 = cy + row * 40;
                notchChips.push_back({k, (app.cfg.notchFeatures >> k) & 1, {x0, y0, x0 + 180, y0 + 32}});
            }
            (void)nfLabels;
        }
        if (page == 6)
            button(L"Refresh telemetry", 226, 488, 196, 11);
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
            button(L"Open data folder", 236, 344, 194, 10);
            button(L"Command Center", 445, 344, 195, 25);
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
            button(L"Edit control modules", 236, 451, 204, 23);
            button(L"Preview calendar", 455, 451, 194, 24);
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

    static unsigned studioPaneBg(const GlassMaterial& mat) { return mat.bg; }
    static unsigned studioSidebarBg(const GlassMaterial& mat)
    {
        return mat.darkInk ? blend(mat.bg, 0xe8eef6, 48) : blend(mat.bg, 0x050811, 24);
    }
    static unsigned studioRowBg(const GlassMaterial& mat)
    {
        return blend(mat.bg, mat.fg, mat.darkInk ? 5 : 6);
    }
    void paint()
    {
        auto c = palette(app.cfg);
        auto mat = resolveGlass(app.cfg);
        c.bg = mat.bg;
        c.end = mat.end;
        c.fg = mat.fg;
        c.accent = mat.accent;

        auto h = app.studio;
        Canvas g(h, c, app.cfg.profile, 0);
        auto text = [&](int x, int y, int w, wstring s, int size = 14, bool bold = false,
                        unsigned color = 0, bool center = false) {
            g.label(box(px(x), px(y), px(w), px(30)), s, px(size), color ? color : c.fg, center, false, bold);
        };
        auto muted = mat.muted;
        g.rect(box(0, 0, px(820), px(615)), studioPaneBg(mat));
        g.rect(box(0, 0, px(204), px(615)), studioSidebarBg(mat));
        g.line({px(204), 0}, {px(204), px(615)}, mat.line, 1, 140);
        g.icon(box(px(18), px(17), px(34), px(34)), LoadIconW(module(), MAKEINTRESOURCEW(1)));
        text(60, 18, 134, L"Aura Studio", 17, true);
        text(226, 18, 450, pages[page], 25, true);
        text(227, 54, 568,
             page == 13   ? L"Choose a palette or switch Liquid Glass appearance modes."
             : page == 14 ? L"Local aliases and portable applications"
             : page == 16 ? L"Customize AuraNotch geometry, monitor coverage, and active modules."
                          : L"Changes preview live across AuraBar. Select Apply to save.",
             13, false, muted);

        int step = rowStride();
        int rowH = step <= 31 ? 26 : step <= 36 ? 30 : 34;
        unsigned rowCol = studioRowBg(mat);
        int y = 104;
        for (size_t i = 0; i < settingsSchema.size(); ++i)
        {
            const auto& o = settingsSchema[i];
            if (o.page != page)
                continue;
            g.rect(box(px(222), px(y - 3), px(574), px(rowH + 4)), rowCol, px(11), 0, 255);
            text(238, y + (rowH - 28) / 2, 250, o.title, 13, true);
            y += step;
        }

        // Render interactive Direct2D Glass Sliders
        for (const auto& sl : sliders)
        {
            const auto& o = settingsSchema[sl.optIdx];
            int val = app.cfg.*o.field;
            double frac = double(std::clamp(val, o.lo, o.hi) - o.lo) / std::max(1, o.hi - o.lo);
            int tx0 = px(sl.trackDip.left), tx1 = px(sl.trackDip.right), ty = px((sl.trackDip.top + sl.trackDip.bottom) / 2);
            int fillW = std::max(px(6), int(std::lround((tx1 - tx0) * frac)));
            g.rect(box(tx0, ty - px(3), tx1 - tx0, px(6)), mat.line, px(3));
            g.rect(box(tx0, ty - px(3), fillW, px(6)), c.accent, px(3));
            int kx = tx0 + int(std::lround((tx1 - tx0) * frac));
            g.ellipse(box(kx - px(8), ty - px(8), px(16), px(16)), c.accent);
            g.ellipse(box(kx - px(5), ty - px(5), px(10), px(10)), 0xffffff);
            text(732, toDip(ty) - 15, 58, to_wstring(val), 12, true, c.accent, true);
        }

        // Render interactive Segmented Controls
        for (const auto& seg : segHits)
        {
            const auto& o = settingsSchema[seg.id];
            bool active = app.cfg.*o.field == seg.value;
            wstring choices = o.choices;
            wstring lbl;
            int idx = seg.value - o.lo;
            for (int k = 0; k <= idx; ++k)
            {
                auto at = choices.find(L'|');
                lbl = choices.substr(0, at);
                if (at != wstring::npos)
                    choices.erase(0, at + 1);
            }
            RECT r = box(px(seg.boxDip.left), px(seg.boxDip.top), px(width(seg.boxDip)), px(height(seg.boxDip)));
            g.glassCard(r, active ? blend(mat.cardBg, c.accent, 28) : mat.cardBg, px(8), 0, active, true, false);
            g.label(r, lbl, px(11), active ? c.accent : c.fg, true, false, active);
        }

        if (page == 16)
        {
            int hdrY = notchChips.empty() ? 328 : (notchChips.front().boxDip.top - 26);
            text(226, hdrY, 540, L"Active AuraNotch Capabilities", 14, true);
            const wchar_t* nfLabels[] = {L"Media & Eq", L"Charging",  L"OSD Bars", L"Timer/Watch", L"Calendar",
                                         L"Downloads",  L"Mic & Cam", L"AuraDrop", L"CPU / RAM",   L"Clipboard"};
            for (size_t k = 0; k < notchChips.size(); ++k)
            {
                const auto& ch = notchChips[k];
                bool on = (app.cfg.notchFeatures >> k) & 1;
                RECT r = box(px(ch.boxDip.left), px(ch.boxDip.top), px(width(ch.boxDip)), px(height(ch.boxDip)));
                g.glassCard(r, on ? blend(mat.cardBg, c.accent, 24) : mat.cardBg, px(10), 0, on, true, false);
                RECT lr = box(r.left + px(12), r.top, width(r) - px(16), height(r));
                g.label(lr, wstring(on ? L"✓  " : L"    ") + nfLabels[k], px(12), on ? c.accent : muted, false, false,
                        on);
            }
        }
        if (page == 15)
        {
            g.glassCard(box(px(222), px(214), px(574), px(94)), mat.cardBg, px(14), 0);
            text(238, 224, 540, L"Adaptive Liquid Glass Menu Bar", 14, true);
            text(238, 252, 540,
                 L"Displays the Aura menu, foreground app shortcuts, and AuraNotch clearance.",
                 12, false, muted);
            text(238, 272, 540,
                 L"Includes interactive system icons and immediate battery charger status.",
                 12, false, muted);
        }
        if (page == 12)
            text(236, 411, 550, L"Switch to Edit mode in Control Center to drag, resize (1×1/2×1/2×2), or add modules.",
                 13, false, muted);
        if (page == 14)
        {
            text(236, 115, 535, L"Application alias", 17, true);
            text(236, 300, 535, L"Portable application folder", 17, true);
            text(236, 333, 535, app.cfg.portable.empty() ? L"No folder selected" : app.cfg.portable, 13, false,
                 muted);
            text(236, 424, 535, L"Only local .exe files directly inside this folder are indexed.", 13, false,
                 muted);
        }
        if (page == 6)
        {
            const wchar_t* profNames[] = {L"Efficiency", L"Balanced (Low Power)", L"Balanced", L"Ultra Premium"};
            int rec = recommendProfile();
            g.glassCard(box(px(222), px(304), px(574), px(170)), mat.cardBg, px(14), 0);
            text(238, 314, 540,
                 wstring(L"Recommended for your hardware: ") + profNames[std::clamp(rec, 0, 3)], 14, true,
                 c.accent);
            text(238, 344, 540,
                 glassAvailable() ? L"AuraGlass Engine: DirectComposition + HostBackdrop Active"
                                  : L"AuraGlass Engine: Software Compatibility Mode",
                 13, false, c.fg);
            PROCESS_MEMORY_COUNTERS_EX2 m{};
            m.cb = sizeof m;
            if (GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&m),
                                     sizeof m))
            {
                text(238, 376, 540,
                     L"Private Working Set: " + to_wstring(m.PrivateWorkingSetSize / 1024) +
                         L" KiB    ·    Private Commit: " + to_wstring(m.PrivateUsage / 1024) + L" KiB",
                     12, false, muted);
                text(238, 404, 540,
                     L"Total Working Set: " + to_wstring(m.WorkingSetSize / 1024) +
                         L" KiB    ·    GDI / USER: " + to_wstring(GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS)) +
                         L" / " + to_wstring(GetGuiResources(GetCurrentProcess(), GR_USEROBJECTS)),
                     12, false, muted);
            }
        }
        if (page == 7)
        {
            text(226, 111, 446, L"Profiles include Liquid Glass, Menu Bar, Notch, Dock, and Search.");
            text(226, 139, 446, L"Imports preserve your pins and disable shell commands.");
            text(226, 305, 446, L"Apply writes an atomic backup of the last valid settings.");
        }
        if (page == 8)
        {
            g.glassCard(box(px(222), px(108), px(574), px(214)), mat.cardBg, px(16), 0);
            text(238, 120, 520, L"AuraBar 3.0  ·  Signature Glass Edition (x64)", 18, true);
            text(238, 154, 520, L"Created and Developed by Atharv Hatwar", 14, true, c.accent);
            text(238, 194, 520, L"Local search & privacy-first telemetry. No cloud or explorer injection.", 13);
            text(238, 226, 520, L"Emergency Recovery Shortcut:  Ctrl + Alt + Shift + R", 13);
            text(238, 258, 520,
                 glassAvailable() ? L"Compositor: Windows.UI.Composition HostBackdrop + D2D1"
                                  : L"Compositor: Software D2D Fallback",
                 12, false, muted);
        }

        g.rect(box(px(225), px(543), px(570), 1), mat.line);
        text(334, 564, 220, themes[app.cfg.theme].name, 13, true, c.accent);
    }

    void draw(const DRAWITEMSTRUCT& d)
    {
        auto mat = resolveGlass(app.cfg);
        auto c = palette(app.cfg);
        c.bg = mat.bg;
        c.end = mat.end;
        c.fg = mat.fg;
        c.accent = mat.accent;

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
        bool on = (d.itemState & ODS_SELECTED) != 0;
        unsigned sideBg = studioSidebarBg(mat);
        unsigned rowCol = studioRowBg(mat);
        unsigned paneBg = studioPaneBg(mat);
        if (d.CtlType == ODT_LISTBOX && d.itemID < std::size(order))
        {
            int n = order[d.itemID];
            fill(r, sideBg);
            if (on)
                fill(r, blend(sideBg, c.accent, mat.darkInk ? 18 : 22), 9);
            r.left += px(14);
            SelectObject(dc, iconFont ? iconFont : font);
            label(r, symbols[n], on ? c.accent : c.fg);
            SelectObject(dc, font);
            r.left += px(26);
            label(r, pages[n], on ? c.accent : c.fg);
        }
        else if (d.CtlType == ODT_COMBOBOX && d.itemID != UINT(-1))
        {
            wchar_t txt[128]{};
            SendMessageW(d.hwndItem, CB_GETLBTEXT, d.itemID, LPARAM(txt));
            fill(r, blend(paneBg, on ? c.accent : c.fg, on ? 22 : 8));
            r.left += px(9);
            label(r, txt, c.fg);
        }
        else if (d.CtlType == ODT_BUTTON)
        {
            bool isToggle = d.CtlID >= 600 && d.CtlID < 600 + std::size(settingsSchema);
            fill(r, isToggle ? rowCol : paneBg);
            if (isToggle)
            {
                auto& o = settingsSchema[d.CtlID - 600];
                bool enabled = app.cfg.*o.field != 0;
                label(box(px(4), 0, px(42), height(r)), enabled ? L"On" : L"Off", enabled ? c.accent : c.fg, true);
                int pillH = std::min(px(22), height(r) - px(4));
                int py0 = (height(r) - pillH) / 2;
                fill(box(px(52), py0, px(46), pillH), enabled ? c.accent : blend(rowCol, c.fg, 26), 11);
                fill(box(px(enabled ? 78 : 55), py0 + px(3), pillH - px(6), pillH - px(6)),
                     enabled ? (colorLuminance(c.accent) > 0.45 ? 0x0a0e1a : 0xffffff) : 0xffffff, 9);
            }
            else if (d.CtlID >= 400 && d.CtlID < 415)
            {
                int n = d.CtlID - 400;
                auto t = themes[n];
                fill(r, app.cfg.theme == n ? c.accent : blend(paneBg, c.fg, 14), 12);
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
                bool active = (d.itemState & ODS_SELECTED) != 0;
                fill(r, primary ? c.accent : blend(rowCol, c.fg, active ? 16 : 6), 10);
                label(r, title(d.hwndItem),
                      primary                        ? (colorLuminance(c.accent) > 0.45 ? 0x0a0e1a : 0xffffff)
                      : (d.itemState & ODS_DISABLED) ? mat.muted
                                                     : c.fg,
                      true);
            }
            if (d.itemState & ODS_FOCUS)
                DrawFocusRect(dc, &r);
        }
        RestoreDC(dc, save);
    }

    void updateSliderAt(int idx, int clientX, bool rec)
    {
        if (idx < 0 || idx >= int(sliders.size()))
            return;
        const auto& sl = sliders[idx];
        const auto& o = settingsSchema[sl.optIdx];
        int dx = toDip(clientX);
        double frac = double(dx - sl.trackDip.left) / std::max(1L, sl.trackDip.right - sl.trackDip.left);
        frac = std::clamp(frac, 0.0, 1.0);
        int next = o.lo + int(std::lround(frac * (o.hi - o.lo)));
        if (next != app.cfg.*o.field)
        {
            if (rec)
                record();
            app.cfg.*o.field = next;
            applyVisuals();
            EnableWindow(GetDlgItem(app.studio, 4), TRUE);
            redraw(app.studio);
        }
    }

    bool mouseDown(POINT pt)
    {
        POINT dp{toDip(pt.x), toDip(pt.y)};
        for (int i = 0; i < int(sliders.size()); ++i)
        {
            if (inside(sliders[i].trackDip, dp))
            {
                dragSlider = i;
                SetCapture(app.studio);
                updateSliderAt(i, pt.x, true);
                return true;
            }
        }
        for (const auto& seg : segHits)
        {
            if (inside(seg.boxDip, dp))
            {
                const auto& o = settingsSchema[seg.id];
                if (app.cfg.*o.field != seg.value)
                {
                    record();
                    app.cfg.*o.field = seg.value;
                    applyVisuals();
                    EnableWindow(GetDlgItem(app.studio, 4), TRUE);
                    redraw(app.studio);
                }
                return true;
            }
        }
        for (const auto& ch : notchChips)
        {
            if (inside(ch.boxDip, dp))
            {
                record();
                app.cfg.notchFeatures ^= (1 << ch.id);
                applyVisuals();
                EnableWindow(GetDlgItem(app.studio, 4), TRUE);
                redraw(app.studio);
                return true;
            }
        }
        return false;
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
        if (save)
        {
            auto s = app.cfg;
            s.pins.clear();
            s.aliases.clear();
            s.portable.clear();
            s.wave.clear();
            s.sounds = 0;
            s.commands = 0;
            if (!saveSettings(path, s, false))
                warn(app.studio, L"Cannot write the profile.");
            return;
        }
        auto pins = app.cfg.pins;
        Settings imported = app.cfg;
        if (loadSettings(path, imported, true))
        {
            record();
            app.cfg = imported;
            app.cfg.pins = pins;
            apply();
            build();
            EnableWindow(GetDlgItem(app.studio, 4), TRUE);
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
            applyVisuals();
            redraw(control);
            EnableWindow(GetDlgItem(app.studio, 4), TRUE);
            return;
        }
        if (id >= 400 && id < 415)
        {
            record();
            app.cfg.syncTheme = 0;
            app.cfg.theme = id - 400;
            applyVisuals();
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
            applyVisuals();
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
            clipSyncListener(app.main);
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
    case WM_LBUTTONDOWN:
        if (s.mouseDown({GET_X_LPARAM(lp), GET_Y_LPARAM(lp)}))
            return 0;
        break;
    case WM_MOUSEMOVE:
        if (s.dragSlider >= 0 && (wp & MK_LBUTTON))
        {
            s.updateSliderAt(s.dragSlider, GET_X_LPARAM(lp), false);
            return 0;
        }
        break;
    case WM_LBUTTONUP:
    case WM_CAPTURECHANGED:
        if (s.dragSlider >= 0)
        {
            if (msg == WM_LBUTTONUP)
                ReleaseCapture();
            s.dragSlider = -1;
            return 0;
        }
        break;
    case WM_MEASUREITEM:
        reinterpret_cast<MEASUREITEMSTRUCT*>(lp)->itemHeight = s.px(28);
        return TRUE;
    case WM_CTLCOLORLISTBOX: {
        auto col = Studio::studioSidebarBg(resolveGlass(app.cfg));
        SetBkColor(HDC(wp), rgb(col));
        SetDCBrushColor(HDC(wp), rgb(col));
        return LRESULT(GetStockObject(DC_BRUSH));
    }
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
        DeleteObject(s.iconFont);
        s = Studio{};
        app.studio = nullptr;
        glassReleaseTransient(h);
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
    s.iconFont = CreateFontW(-s.px(15), 0, 0, 0, 400, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0,
                             L"Segoe Fluent Icons");
    s.nav = s.add(L"LISTBOX", L"", 10, 68, 184, 512, 90,
                  LBS_NOTIFY | LBS_OWNERDRAWFIXED | LBS_HASSTRINGS | LBS_NOINTEGRALHEIGHT);
    SendMessageW(s.nav, LB_SETITEMHEIGHT, 0, s.px(29));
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
