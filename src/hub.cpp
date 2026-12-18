#include "hub.h"
#include "ui.h"
#include "search.h"
namespace hub
{
namespace
{
HitMap map;
HBRUSH brush = nullptr;
HFONT font = nullptr;
bool changing = false;
int pressed = -1;
int shown = 5;
constexpr const wchar_t* icons[] = {L"\uE896", L"\uE7A7", L"\uE8A9", L"\uE8B7",
                                    L"\uEA18", L"\uE9D9", L"\uE945", L"\uE713"};
constexpr const wchar_t* hints[] = {
    L"Drop files or text here. Originals stay in place unless you choose Move or Rename.",
    L"Session recovery   /   Unsaved application state cannot be recovered.",
    L"Capture supported windows and restore their position on available monitors.",
    L"Local shelf   /   References point to originals. Notes store a copy.",
    L"Read-only privacy and security snapshot   /   Windows manages protection.",
    L"One-shot diagnostics   /   Only scans while open or on request.",
    L"Shortcuts target the app active when you opened this window.",
    L"Select a tool to enable or disable it. Changes are saved locally."};
void preferences()
{
    for (int i = 0; i < Options; ++i)
        row(names[i], hints[i], enabled(i) ? L"On" : L"Off",
            [i] { change(&Settings::tools, app.cfg.tools ^ (1 << i)); });
    row(L"Private mode", L"Pause recovery recording and hide stored items.", app.cfg.privacy ? L"On" : L"Off",
        [] { change(&Settings::privacy, !app.cfg.privacy); });
    row(L"History and shelf limit", L"Maximum entries per list. Oldest temporary entries expire first.",
        to_wstring(app.cfg.capacity),
        [] { change(&Settings::capacity, app.cfg.capacity >= 64 ? 8 : std::min(64, app.cfg.capacity * 2)); });
    row(L"Temporary retention", L"Session entries expire on access. Pinned entries are retained.",
        to_wstring(app.cfg.ttl) + L" h", [] {
            change(&Settings::ttl, app.cfg.ttl == 1 ? 8 : app.cfg.ttl == 8 ? 24 : 1);
        });
    row(L"Command Center button", L"Access remains available through the tray menu.",
        app.cfg.hubButton ? L"Visible" : L"Hidden", [] { change(&Settings::hubButton, !app.cfg.hubButton); });
    row(L"Automatic workspace snapshot", L"Keep one in-memory layout before a restore.",
        app.cfg.snapshot ? L"On" : L"Off", [] { change(&Settings::snapshot, !app.cfg.snapshot); });
    row(L"Startup applications", L"Manage at sign-in in Windows Settings.", L"Windows ↗",
        [] { navigate(L"Startup", L"startupapps"); });
    row(L"Appearance and shortcuts", L"Aura Studio   /   Search, colors, layout and backups", L"Open",
        [] { showStudio(); });
}
void paint(HWND h)
{
    Surface d(h, map);
    auto c = d.c;
    int w = d.w - 204;
    d.rect(0, 0, 173, d.ht, blend(c.bg, 0, 11));
    d.g.icon(d.r(18, 21, 28, 28), LoadIconW(module(), MAKEINTRESOURCEW(1)));
    d.label(55, 17, 112, 36, L"AuraBar", 19, c.fg, true);
    d.label(19, 58, 150, 24, L"Command Center", 13, d.muted);
    for (int i = 0; i <= Options; i++)
    {
        int y = 96 + i * 43;
        if (!enabled(i))
            continue;
        map.add(i, d.r(10, y, 153, 37));
        if (i == page || map.hover == i)
            d.rect(10, y, 153, 37, i == page ? blend(c.bg,d.tone(i),18) : d.tile, 11);
        d.glyph(16, y + 2, 34, icons[i], 16, d.tone(i));
        d.label(53, y, 106, 37, names[i], 14, i == page ? c.accent : c.fg, true);
    }
    d.label(196, 16, w - 92, 38, names[page], 24, c.fg, true);
    d.button(10, d.w - 56, 18, 36, 33, L"\uE711", false, true, 13);
    d.label(196, 55, w - 14, 25, hints[page], 13, d.muted);
    bool field = IsWindowVisible(edit) != FALSE;
    int top = field ? 139 : 90;
    if (field)
    {
        d.rect(195, 86, w - 16, 41, d.line, 10, 1);
        d.glyph(202, 90, 32, page == Pocket ? L"\uE721" : L"\uE70F", 15, c.accent);
    }
    shown = std::max(1, (d.ht - top - 63) / 62);
    offset = std::clamp(offset, 0, std::max(0, int(rows.size()) - shown));
    for (int k = 0; k < shown && k + offset < int(rows.size()); k++)
    {
        int i = offset + k, y = top + 62 * k;
        auto& a = rows[i];
        if (a.click)
            map.add(100 + i, d.r(195, y, w - 16, 55));
        bool accent = selected == i;
        d.card(195, y, w - 16, 55, accent ? blend(d.tile, d.tone(page), 14) : map.hover == 100 + i ? d.fill : d.tile,
               c.curve, accent, map.hover == 100 + i);
        int tw = w - (a.click ? 158 : 44);
        d.label(209, y + 4, tw, 24, a.name, 14, c.fg, true);
        d.label(209, y + 27, tw, 22, a.detail, 12, d.muted);
        if (a.click)
            d.button(100 + i, d.w - 134, y + 12, 99, 31, a.verb, accent);
    }
    if (rows.size() <= 3 && offset == 0 && d.ht - top - int(rows.size()) * 62 >= 200 && !app.cfg.privacy)
    {
        int y = top + int(rows.size()) * 62 + 18;
        const wchar_t* advice = page == Pocket   ? L"Drag a file here or type a note above"
                                : page == Resume ? L"Build a reusable layout"
                                : page == Undo   ? L"Keep recovery history local"
                                                 : L"Work on a copy";
        const wchar_t* detail =
            page == Pocket   ? L"Pin a note to keep it across restarts. Drag a saved item out to reuse it."
            : page == Resume ? L"Choose Coding, Office, Study, Gaming or Personal when capturing."
            : page == Undo   ? L"Records expire with this session. Turn on private mode to pause recording."
                             : L"Keep this panel open to see the result.";
        d.card(195, y, w - 16, 121, d.tile, c.curve);
        d.glyph(211, y + 16, 36, icons[page], 25, c.accent);
        d.label(254, y + 17, w - 96, 36, advice, 16, c.fg, true);
        d.label(216, y + 59, w - 52, 37, detail, 13, d.muted);
    }
    d.rect(195, d.ht - 56, w - 16, 1, d.line);
    d.label(196, d.ht - 49, w - 134, 38,
            message.empty() ? L"↑ ↓   Select      Enter   Run      Esc   Close" : message, 12, c.accent,
            true);
    if (int(rows.size()) > shown)
    {
        d.button(11, d.w - 107, d.ht - 46, 33, 32, L"\uE70E", false, true);
        d.button(12, d.w - 66, d.ht - 46, 33, 32, L"\uE70D", false, true);
    }
}
void move(int n)
{
    selected = std::clamp(n, 0, std::max(0, int(rows.size()) - 1));
    offset = std::clamp(offset, std::max(0, selected - shown + 1), selected);
    redraw(window);
}
void invoke(int i)
{
    if (i < 0 || i >= int(rows.size()))
        return;
    auto op = rows[i].click;
    if (!op)
        return;
    message.clear();
    op();
    if (window)
        rebuild();
}
LRESULT CALLBACK fieldProc(HWND h, UINT m, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR)
{
    if ((m == WM_PAINT || m == WM_PRINTCLIENT) && GetWindowTextLengthW(h) == 0)
    {
        auto rc = DefSubclassProc(h, m, wp, lp);
        auto dc = m == WM_PAINT ? GetDC(h) : HDC(wp);
        if (dc)
        {
            auto saved = SaveDC(dc);
            SelectObject(dc, font);
            auto c = palette(app.cfg);
            SetBkMode(dc, TRANSPARENT);
            SetTextColor(dc, rgb(blend(c.fg, c.bg, 28)));
            auto r = client(h);
            r.left += 4;
            auto prompt = page == Resume   ? L"Workspace name, for example Coding"
                          : page == Pocket ? L"Filter items or type a new note"
                          : files.empty()  ? L"Type text, paste a link or drag files onto this window"
                                           : L"PDF pages, for example 2-5";
            DrawTextW(dc, prompt, -1, &r, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
            RestoreDC(dc, saved);
            if (m == WM_PAINT)
                ReleaseDC(h, dc);
        }
        return rc;
    }
    if (m == WM_KEYDOWN && (wp == VK_UP || wp == VK_DOWN || wp == VK_ESCAPE || wp == VK_RETURN ||
                            wp == VK_NEXT || wp == VK_PRIOR))
        return SendMessageW(window, m, wp, lp);
    if (m == WM_CHAR && (wp == 13 || wp == 27))
        return 0;
    return DefSubclassProc(h, m, wp, lp);
}
LRESULT CALLBACK proc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    switch (m)
    {
    case WM_PAINT:
        paint(h);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_CTLCOLOREDIT:
        SetTextColor(HDC(wp), rgb(palette(app.cfg).fg));
        SetBkColor(HDC(wp), rgb(palette(app.cfg).bg));
        return LRESULT(brush);
    case WM_COMMAND:
        if (HIWORD(wp) == EN_CHANGE && !changing)
        {
            if (page == Drop && files.empty())
            {
                text = input();
            }
            if (page != Resume)
                rebuild(true);
        }
        return 0;
    case WM_MOUSEMOVE:
    case WM_MOUSELEAVE:
        map.track(h, lp, m == WM_MOUSELEAVE);
        return 0;
    case WM_MOUSEWHEEL:
        move(selected - GET_WHEEL_DELTA_WPARAM(wp) / 120 * 2);
        return 0;
    case WM_LBUTTONDOWN: {
        POINT p{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        int at = map.hit(p) - 100;
        pressed = at + 100;
        if (page == Pocket && drags.contains(at))
        {
            pressed = -1;
            auto item = drags[at];
            ClientToScreen(h, &p);
            if (DragDetect(h, p))
                dragOut(item.first, item.second);
            else if (window == h)
                invoke(at);
        }
        return 0;
    }
    case WM_LBUTTONUP: {
        int n = map.hit({GET_X_LPARAM(lp), GET_Y_LPARAM(lp)});
        if (pressed != n)
        {
            pressed = -1;
            return 0;
        }
        pressed = -1;
        if (n >= 0 && n <= Options)
            open(n);
        else if (n == 10)
            DestroyWindow(h);
        else if (n == 11 || n == 12)
            move(selected + (n == 11 ? -shown : shown));
        else if (n >= 100)
        {
            move(n - 100);
            invoke(n - 100);
        }
        return 0;
    }
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE)
            DestroyWindow(h);
        else if (wp == VK_RETURN && !(lp & (1 << 30)))
            invoke(selected);
        else if (wp == VK_UP || wp == VK_DOWN)
            move(selected + (wp == VK_DOWN ? 1 : -1));
        else if (wp == VK_NEXT || wp == VK_PRIOR)
            move(selected + (wp == VK_NEXT ? shown : -shown));
        else if (wp == VK_TAB && IsWindowVisible(edit))
            SetFocus(edit);
        else if (wp == 'V' && GetKeyState(VK_CONTROL) < 0 && (page == Drop || page == Pocket))
        {
            ComPtr<IDataObject> data;
            if (SUCCEEDED(OleGetClipboard(&data)))
                consumeData(data.Get(), page == Pocket);
        }
        return 0;
    case WM_TIMER:
        if (wp == 42)
            fade(h);
        else if (wp == 86)
        {
            KillTimer(h, 86);
            if (page == Drop)
                rebuild();
        }
        return 0;
    case WM_DROPFILES:
        dropFiles(HDROP(wp));
        return 0;
    case WM_DESTROY:
        stopHealth();
        registerDrop(h, false);
        glassReleaseTransient(h);
        window = edit = nullptr;
        DeleteObject(font);
        DeleteObject(brush);
        font = nullptr;
        brush = nullptr;
        rows.clear();
        drags.clear();
        map = {};
        files.clear();
        text.clear();
        message.clear();
        return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}
} // namespace
void change(int Settings::* field, int value)
{
    if (app.studio)
    {
        speak(L"Close Studio before saving these preferences.");
        return;
    }
    auto old = app.cfg.*field;
    app.cfg.*field = value;
    if (!app.testing && !saveSettings(config(), app.cfg))
    {
        app.cfg.*field = old;
        speak(L"Could not save changes.");
        return;
    }
    if (app.cfg.privacy)
    {
        stopJob();
        clearSession();
        text.clear();
        files.clear();
        app.history.clear();
        app.launches.clear();
    }
    if (field == &Settings::tools && !app.testing)
    {
        UnregisterHotKey(app.main, 3);
        if (enabled(Pocket))
            RegisterHotKey(app.main, 3, MOD_ALT | MOD_CONTROL | MOD_NOREPEAT, 'P');
    }
    for (auto& b : app.bars)
        b->layout();
    speak(L"Preferences saved");
}
wstring input()
{
    wchar_t buf[4097]{};
    if (edit)
        GetWindowTextW(edit, buf, 4097);
    return buf;
}
void speak(wstring s)
{
    message = std::move(s);
    redraw(window);
}
void copy(const wstring& s)
{
    if (!s.empty())
    {
        openItem(window, Item(s, L"", L"", Kind::Answer));
    }
}
void navigate(wstring name, wstring key)
{
    openItem(window, Item(name, L"ms-settings:" + key, L"Windows", Kind::Setting));
}
void rebuild(bool reset)
{
    if (!window)
        return;
    rows.clear();
    drags.clear();
    map.boxes.clear();
    if (reset)
        selected = offset = 0;
    if (!enabled(page))
        page = Options;
    if (page == Drop)
    {
        bool visible = files.empty() ||
                       (files.size() == 1 && lower(fs::path(files.front()).extension().wstring()) == L".pdf");
        ShowWindow(edit, visible ? SW_SHOW : SW_HIDE);
        redraw(edit);
    }
    switch (page)
    {
    case Drop:
        dropRows();
        break;
    case Undo:
        undoRows();
        break;
    case Resume:
        resumeRows();
        break;
    case Pocket:
        pocketRows();
        break;
    case Shield:
        shieldRows();
        break;
    case Health:
        healthRows();
        break;
    case Actions:
        actionRows();
        break;
    case Options:
        preferences();
        break;
    }
    move(selected);
}
void open(int n)
{
    if (!enabled(n))
        n = Options;
    pressed = -1;
    stopHealth();
    page = n;
    message.clear();
    if (app.panel)
        DestroyWindow(app.panel);
    if (app.fly)
        DestroyWindow(app.fly);
    if (!window)
    {
        target = GetForegroundWindow();
        if (!target)
            target = app.active;
        registerClass(L"AuraHub", proc);
        auto p = cursor();
        auto h = window =
            CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_CONTROLPARENT, L"AuraHub", L"AuraBar Command Center",
                            WS_POPUP | WS_CLIPCHILDREN, p.x, p.y, 2, 2, nullptr, nullptr, module(), nullptr);
        if (!h)
            return;
        auto r = work(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST));
        auto px = [&](int x) { return scale(x, GetDpiForWindow(h)); };
        int w = std::min(px(816), width(r) - 12), ht = std::min(px(588), height(r) - 12);
        SetWindowPos(h, HWND_TOPMOST, r.left + (width(r) - w) / 2, r.top + (height(r) - ht) / 2, w, ht,
                     SWP_NOACTIVATE);
        shape(h, px(20), 100);
        font = CreateFontW(-px(16), 0, 0, 0, 400, 0, 0, 0, DEFAULT_CHARSET, 0, 0, 0, 0, L"Segoe UI");
        brush = CreateSolidBrush(rgb(palette(app.cfg).bg));
        edit = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | ES_AUTOHSCROLL, px(239), px(95), w - px(284),
                               px(24), h, nullptr, module(), nullptr);
        SetWindowSubclass(edit, fieldProc, 1, 0);
        SendMessageW(edit, WM_SETFONT, WPARAM(font), 0);
        SendMessageW(edit, EM_SETLIMITTEXT, 4096, 0);
        registerDrop(h, true);
    }
    changing = true;
    SetWindowTextW(edit, page == Drop ? text.c_str() : L"");
    ShowWindow(edit, (page == Drop || page == Pocket || page == Resume) ? SW_SHOW : SW_HIDE);
    changing = false;
    if (page == Health)
        refreshHealth();
    if (page == Resume && !app.ready)
        submit({}, false, true);
    if (page == Undo || page == Resume || page == Pocket)
        loadShelf();
    rebuild(true);
    reveal(window);
    SetFocus(window);
}
void shutdown()
{
    if (window)
        DestroyWindow(window);
    stopJob();
    clearSession();
}
} // namespace hub
