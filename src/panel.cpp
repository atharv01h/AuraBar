#include "search.h"
#include "ui.h"
namespace
{
constexpr const wchar_t* tabs[] = {L"All",  L"Apps",   L"Files",    L"Folders", L"Settings",
                                   L"Docs", L"Images", L"Commands", L"Web"};
struct Panel
{
    HWND edit = nullptr;
    HFONT font = nullptr;
    HBRUSH bg = nullptr;
    bool start = false, error = false, manual = false, expanded = false, more = false;
    int selected = 0, first = 0, dpi = 96, rows = 8, down = -1, grid = 0, visible = 0;
    Scope filter = Scope::All;
    Query plan{Scope::All, L""};
    HitMap hits;
    vector<Item> results, files, extra;
    wstring previewId;
    Icon previewThumb;
    wstring previewMeta;
    int px(int v) { return scale(v, dpi); }
    bool home() const { return plan.scope == Scope::All && plan.text.empty(); }
    void select(int i, bool user = true)
    {
        manual = user;
        selected = std::clamp(i, 0, std::max(0, int(results.size()) - 1));
        if (selected < first)
            first = selected;
        if (selected == 0)
            first = 0;
        else if (selected >= first + std::max(1, visible))
            first = std::max(0, selected - std::max(1, visible) + 1);
        redraw(app.panel);
    }
    void build()
    {
        auto id = selected < int(results.size()) ? results[selected].id : L"";
        results.clear();
        grid = 0;
        more = false;
        auto push = [&](const Item& item) {
            if (std::none_of(results.begin(), results.end(), [&](auto& v) { return item.id == v.id; }))
                results.push_back(item);
        };
        if (home())
        {
            for (auto& g : app.groups)
                if (pinned(g.item.id))
                    push(g.item);
            if (app.cfg.recent)
                for (auto& x : app.history)
                    if (x.kind != Kind::File)
                        push(x);
            for (auto& x : app.apps)
                if (results.size() < size_t(app.cfg.columns * (start ? 2 : 1)))
                    push(x);
            grid = std::min(int(results.size()), app.cfg.columns * (start ? 2 : 1));
            for (auto& x : extra)
                if (x.kind == Kind::Folder || x.id == L"studio" || x.id == L"ms-settings:")
                    push(x);
            if (app.cfg.recent && app.cfg.files)
                for (auto& x : app.history)
                    if (x.kind == Kind::File)
                        push(x);
            if (!app.cfg.recent || app.cfg.privacy)
                app.recentQueries.clear();
        }
        else if (plan.text.empty() && plan.scope == Scope::Apps)
        {
            results = app.apps;
        }
        else
        {
            results = rankResults(plan, app, extra, files, expanded);
            if (plan.scope == Scope::All && !expanded && results.size() >= size_t(app.cfg.perGroup))
                more = rankResults(plan, app, extra, files, true).size() > results.size();
        }
        select(keepSelection(results, id, manual), manual);
    }
    void change()
    {
        plan = parseQuery(title(edit), filter);
        selected = first = 0;
        files.clear();
        error = manual = expanded = false;
        submit({}, false, false);
        build();
        KillTimer(app.panel, 1);
        if (plan.useIndex(app.cfg))
            SetTimer(app.panel, 1, 135, nullptr);
    }
    void tab(int n)
    {
        filter = Scope(n);
        if (plan.explicitFilter)
            SetWindowTextW(edit, plan.scope == Scope::Commands ? L"" : plan.text.c_str());
        change();
        SetFocus(edit);
    }
    void activate(int i)
    {
        if (i < 0 || i >= int(results.size()))
            return;
        auto item = results[i];
        if (!plan.text.empty() && app.cfg.recent && !app.cfg.privacy && plan.text.size() <= 48)
        {
            std::erase(app.recentQueries, plan.text);
            app.recentQueries.insert(app.recentQueries.begin(), plan.text);
            if (app.recentQueries.size() > 6)
                app.recentQueries.pop_back();
        }
        DestroyWindow(app.panel);
        openItem(app.main, item);
    }
    void action(int id, bool right)
    {
        if (id < 0)
            return;
        if (id < 9)
        {
            tab(id);
            return;
        }
        if (id == 10)
        {
            expanded = true;
            build();
            return;
        }
        if (id == 11)
        {
            Menu m;
            m.add(1, L"Lock");
            m.add(2, L"Sleep");
            m.add(3, L"Sign out");
            m.sep();
            m.add(4, L"Restart");
            m.add(5, L"Shut down");
            app.menu = true;
            auto n = m.show(app.panel);
            app.menu = false;
            if (n > 0 && n <= 5)
            {
                const wchar_t* ids[] = {L"", L"lock", L"sleep", L"logout", L"restart", L"off"};
                const wchar_t* names[] = {L"", L"Lock", L"Sleep", L"Sign out", L"Restart", L"Shut down"};
                DestroyWindow(app.panel);
                openItem(app.main, Item(names[n], ids[n], L"Power", Kind::Action));
            }
            return;
        }
        if (id == 12)
        {
            DestroyWindow(app.panel);
            showStudio();
            return;
        }
        if (id == 13)
        {
            if (!results.empty())
                pin(results[std::clamp(selected, 0, int(results.size()) - 1)]);
            redraw(app.panel);
            return;
        }
        if (id == 15 && selected >= 0 && selected < int(results.size()))
        {
            const auto& x = results[selected];
            wstring p = x.kind == Kind::Exe ? x.id.substr(4) : x.id;
            if (!p.empty() && OpenClipboard(app.panel))
            {
                EmptyClipboard();
                size_t bytes = (p.size() + 1) * sizeof(wchar_t);
                if (HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, bytes))
                {
                    if (void* dst = GlobalLock(mem))
                    {
                        memcpy(dst, p.c_str(), bytes);
                        GlobalUnlock(mem);
                        SetClipboardData(CF_UNICODETEXT, mem);
                    }
                    else
                        GlobalFree(mem);
                }
                CloseClipboard();
            }
            return;
        }
        if (id == 16 && selected >= 0 && selected < int(results.size()))
        {
            const auto& x = results[selected];
            wstring p = x.kind == Kind::Exe ? x.id.substr(4) : x.id;
            wstring dir = fs::path(p).parent_path().wstring();
            if (local(dir))
            {
                DestroyWindow(app.panel);
                openItem(app.main, Item(fs::path(dir).filename().wstring(), dir, L"Folder", Kind::Folder));
            }
            return;
        }
        if (id == 49)
        {
            app.recentQueries.clear();
            build();
            redraw(app.panel);
            return;
        }
        if (id >= 40 && id < 46)
        {
            int idx = id - 40;
            if (idx < int(app.recentQueries.size()))
            {
                SetWindowTextW(edit, app.recentQueries[idx].c_str());
                SendMessageW(edit, EM_SETSEL, app.recentQueries[idx].size(), app.recentQueries[idx].size());
                SetFocus(edit);
            }
            return;
        }
        int i = id == 14 ? 0 : id - 100;
        if (i < 0 || i >= int(results.size()))
            return;
        if (right || id == 14)
        {
            auto x = results[i];
            if (x.kind == Kind::App || x.kind == Kind::Exe || x.kind == Kind::File)
                appMenu(app.panel, x);
            redraw(app.panel);
            return;
        }
        activate(i);
    }
    void paint()
    {
        Surface d(app.panel, hits, app.cfg.searchRadius);
        auto c = d.c;
        int w = d.w, ht = d.ht;
        unsigned fieldBg = blend(c.bg, c.fg, d.mat.darkInk ? 6 : 8);
        d.card(14, 11, w - 28, 50, fieldBg, 17, false, true);
        d.glyph(18, 17, 40, L"\uE721", 22, c.accent);
        d.button(12, w - 65, 20, 43, 33, L"\uE713", false, true, 17);
        if (glassShouldUseNoRedirection() && edit)
        {
            wstring q = title(edit);
            if (q.empty())
            {
                d.label(65, 17, w - 140, 38,
                        start ? L"Search from Start" : L"Find applications, files or settings", 18, d.muted);
            }
            else
            {
                d.label(65, 17, w - 140, 38, q, 18, c.fg, false);
                if (GetFocus() == edit)
                {
                    DWORD selA = 0, selB = 0;
                    SendMessageW(edit, EM_GETSEL, WPARAM(&selA), LPARAM(&selB));
                    int upto = std::clamp<int>(int(selB), 0, int(q.size()));
                    HDC sc = GetDC(app.panel);
                    HGDIOBJ old = SelectObject(sc, font);
                    SIZE sz{};
                    if (upto > 0)
                        GetTextExtentPoint32W(sc, q.c_str(), upto, &sz);
                    SelectObject(sc, old);
                    ReleaseDC(app.panel, sc);
                    int caretX = 66 + std::min(w - 144, MulDiv(sz.cx, 96, dpi));
                    d.rect(caretX, 24, 2, 24, c.accent, 1, 0, 235);
                }
            }
        }
                int x = 18;
        int units[] = {35, 51, 47, 64, 70, 47, 63, 92, 46};
        int total = 515;
        for (int i = 0; i < 9; i++)
        {
            int span = units[i] * (w - 36) / total;
            hits.add(i, d.r(x, 81, span, 31));
            bool active = int(plan.scope) == i;
            if (active || hits.hover == i)
                d.rect(x, 81, span - 3, 31, active ? d.fill : d.tile, 11);
            d.label(x, 81, span - 3, 31, tabs[i], w < 560 ? 11 : 13, active ? c.accent : d.muted, active,
                    true);
            x += span;
        }
        d.rect(20, ht - 48, w - 40, 1, d.line);
        if (start)
        {
            d.button(11, w - 64, ht - 40, 42, 31, L"\uE7E8", false, true, 16);
            d.label(24, ht - 45, w - (more ? 200 : 110), 40, L"Aura Start     /     Ctrl + 2   All apps", 12,
                    d.muted);
            if (more)
                d.button(10, w - 163, ht - 40, 88, 31, L"Show more");
        }
        else
        {
            wstring hint = error ? L"Windows index unavailable"
                           : plan.scope == Scope::Web
                               ? L"Local web pages and internet shortcuts only"
                               : L"↑ ↓   Navigate      Enter   Open      Ctrl + 1–9   Filter";
            d.label(24, ht - 45, w - 126, 40, hint, 12, d.muted);
            if (more)
                d.button(10, w - 108, ht - 40, 88, 31, L"Show more");
            else
                d.label(w - 106, ht - 46, 90, 42,
                        to_wstring(results.empty() ? 0 : selected + 1) + L" / " + to_wstring(results.size()),
                        12, c.accent, true, true);
        }
        int y = 124;
        int i = first;
        bool best = !home() && !plan.text.empty();
        if (results.empty())
        {
            auto msg = !app.ready ? L"Reading installed apps…"
                       : plan.scope == Scope::Commands && !app.cfg.commands
                           ? L"Shell commands are off in Studio"
                       : plan.text.empty() ? L"Type a name to search this category"
                                           : L"No local matches";
            d.glyph(w / 2 - 24, ht / 2 - 28, 48, L"\uE721", 31, c.accent);
            d.label(16, ht / 2 + 24, w - 32, 36, msg, 16, c.fg, true, true);
        }
        bool hasPreview = !home() && !results.empty() && w >= 660;
        int listRight = hasPreview ? (w * 57 / 100) : (w - 18);
        int lw = listRight - 18;
        if (home() && first == 0 && grid > 0 && ht >= 400)
        {
            d.label(25, y, w - 175, 30,
                    app.cfg.pins.empty() ? (app.history.empty() ? L"Applications" : L"Recently used")
                                         : L"Pinned & recent",
                    15, c.fg, true);
            d.button(1, w - 125, y, 102, 29, L"All apps  ›");
            y += 41;
            int cols = app.cfg.columns;
            int span = (w - 36) / cols;
            for (; i < grid && y + 84 <= ht - 50; i++)
            {
                auto& item = results[i];
                int left = 18 + i % cols * span;
                hits.add(100 + i, d.r(left, y, span - 4, 80));
                d.card(left, y, span - 4, 80,
                       i == selected           ? d.fill
                       : hits.hover == 100 + i ? d.line
                                               : d.tile,
                       c.curve);
                d.image(item, left + span / 2 - 18, y + 11, 32);
                d.label(left + 5, y + 46, span - 14, 27, item.name, 12, c.fg, true, true);
                if ((i + 1) % cols == 0 || i + 1 == grid)
                    y += 88;
            }
            if (!start && !app.recentQueries.empty() && y + 38 < ht - 52)
            {
                d.label(25, y, 65, 26, L"Recent", 12, d.muted, true);
                int rx = 95;
                for (int ri = 0; ri < int(app.recentQueries.size()) && rx + 130 < w - 24; ++ri)
                {
                    int rw = std::clamp(int(app.recentQueries[ri].size()) * 8 + 24, 58, 138);
                    if (rx + rw > w - 82)
                        break;
                    d.button(40 + ri, rx, y, rw, 26, app.recentQueries[ri], false, false, 11);
                    rx += rw + 6;
                }
                d.button(49, w - 76, y, 54, 24, L"Clear", false, false, 10);
                y += 34;
            }
            if (y + 75 < ht - 48)
            {
                d.label(25, y, w - 50, 35, L"Quick access", 14, c.fg, true);
                y += 34;
            }
        }
        else if (best && i == 0 && !results.empty())
        {
            auto& a = results[0];
            bool pinable = a.kind == Kind::App || a.kind == Kind::Exe;
            d.label(25, y, 155, 26, L"Best match", 14, c.fg, true);
            y += 32;
            hits.add(100, d.r(18, y, lw, 83));
            d.card(18, y, lw, 83, selected == 0 ? blend(d.fill, d.tone(0), 8) : d.tile, 19);
            d.rect(19, y + 27, 4, 29, d.tone(0), 2);
            d.image(a, 32, y + 15, 52);
            int area = hasPreview ? 82 : (pinable ? 183 : a.kind == Kind::File ? 140 : 98);
            d.label(94, y + 13, std::max(60, lw - 94 - area), 30, a.name, 17, c.fg, true);
            d.label(94, y + 43, std::max(60, lw - 94 - area), 23, a.category, 12, d.muted);
            if (!hasPreview)
            {
                d.button(100, w - area, y + 24, 60, 34, a.kind == Kind::Answer ? L"Copy" : L"Open", true);
                if (pinable)
                    d.button(13, w - 115, y + 24, 35, 34, pinned(a.id) ? L"\uE77A" : L"\uE718", false, true, 16);
                if (pinable || a.kind == Kind::File)
                    d.button(14, w - 72, y + 24, 36, 34, L"\uE712", false, true, 16);
            }
            i++;
            y += 94;
        }
        int row = app.cfg.compact ? 41 : 50;
        Scope previous = Scope::All;
        for (; i < int(results.size()) && y + row <= ht - 51; i++)
        {
            auto& a = results[i];
            auto group = categoryOf(a);
            if (!home() && group != previous && y + row + 24 <= ht - 51)
            {
                d.label(25, y, lw - 12, 23, tabs[int(group)], 13, d.muted, true);
                y += 24;
                previous = group;
            }
            hits.add(100 + i, d.r(18, y, lw, row - 2));
            if (i == selected || hits.hover == 100 + i)
                d.card(18, y, lw, row - 2, i == selected ? d.fill : d.tile, c.curve);
            d.image(a, 31, y + (row - 26) / 2, 26);
            bool path = (a.kind == Kind::File || a.kind == Kind::Folder) && row >= 48;
            int catReserve = hasPreview ? 96 : 155;
            d.label(73, y + (path ? 2 : 0), std::max(60, lw - 73 - catReserve), path ? 24 : row - 2, a.name,
                    std::min(app.cfg.font, 16), c.fg, true);
            if (path)
                d.label(73, y + 23, std::max(60, lw - 73 - catReserve), 20, fs::path(a.id).parent_path().wstring(),
                        11, d.muted);
            d.label(18 + lw - catReserve + 6, y, catReserve - 14, row - 2, a.category, 11, d.muted, false, true);
            y += row;
        }
        visible = std::max(1, i - first);

        // Spotlight Live Preview Inspector Panel (Right Column)
        if (hasPreview && selected >= 0 && selected < int(results.size()))
        {
            const auto& sel = results[selected];
            int px0 = listRight + 14;
            int pw = w - px0 - 18;
            int py0 = 124;
            int ph = ht - py0 - 58;
            d.card(px0, py0, pw, ph, d.tile, 18);

            if (previewId != sel.id)
            {
                previewId = sel.id;
                previewThumb = itemThumbnail(sel);
                previewMeta.clear();
                wstring fpath = sel.kind == Kind::Exe ? sel.id.substr(4) : sel.id;
                if ((sel.kind == Kind::File || sel.kind == Kind::Folder || sel.kind == Kind::Exe) && local(fpath))
                {
                    WIN32_FILE_ATTRIBUTE_DATA fad{};
                    if (GetFileAttributesExW(fpath.c_str(), GetFileExInfoStandard, &fad))
                    {
                        SYSTEMTIME st{}, lst{};
                        FileTimeToSystemTime(&fad.ftLastWriteTime, &st);
                        SystemTimeToTzSpecificLocalTime(nullptr, &st, &lst);
                        wchar_t dtBuf[48]{};
                        swprintf_s(dtBuf, L"%04d-%02d-%02d %02d:%02d", lst.wYear, lst.wMonth, lst.wDay, lst.wHour,
                                   lst.wMinute);
                        if (sel.kind != Kind::Folder)
                        {
                            ULONGLONG bytes = (ULONGLONG(fad.nFileSizeHigh) << 32) | fad.nFileSizeLow;
                            wstring szStr = bytes >= 1048576
                                                ? to_wstring(bytes / 1048576) + L" MB"
                                                : to_wstring(std::max<ULONGLONG>(1, bytes / 1024)) + L" KB";
                            previewMeta = szStr + L"  ·  Modified " + dtBuf;
                        }
                        else
                            previewMeta = wstring(L"Folder  ·  ") + dtBuf;
                    }
                }
            }

            if (sel.kind == Kind::Answer)
            {
                d.rect(px0 + 18, py0 + 22, pw - 36, 92, blend(c.bg, c.accent, 14), 14);
                d.label(px0 + 26, py0 + 36, pw - 52, 52, sel.name, 26, c.accent, true, true);
                d.label(px0 + 20, py0 + 126, pw - 40, 26, sel.category, 13, d.muted, false, true);
            }
            else
            {
                int thumbSz = previewThumb ? 96 : 64;
                int tx = px0 + (pw - thumbSz) / 2;
                int ty = py0 + 22;
                if (previewThumb)
                    d.g.icon(d.r(tx, ty, thumbSz, thumbSz), previewThumb.get());
                else
                {
                    d.rect(tx - 8, ty - 6, thumbSz + 16, thumbSz + 12, blend(c.bg, c.accent, 12), 16);
                    d.image(sel, tx, ty, thumbSz);
                }
                int textY = ty + thumbSz + 16;
                d.label(px0 + 16, textY, pw - 32, 28, sel.name, 16, c.fg, true, true);
                d.label(px0 + 16, textY + 28, pw - 32, 22, sel.category, 12, c.accent, false, true);
                wstring detailPath = sel.kind == Kind::Exe ? sel.id.substr(4) : sel.id;
                if (!previewMeta.empty())
                    d.label(px0 + 16, textY + 52, pw - 32, 20, previewMeta, 11, d.muted, false, true);
                if (sel.kind == Kind::File || sel.kind == Kind::Folder || sel.kind == Kind::Exe)
                    d.label(px0 + 16, textY + 74, pw - 32, 34, detailPath, 10, d.muted, false, true);
            }

            // Inspector Quick Actions
            bool pinable = sel.kind == Kind::App || sel.kind == Kind::Exe;
            bool hasLoc = sel.kind == Kind::File || sel.kind == Kind::Exe;
            int ay = py0 + ph - 52;
            d.button(100 + selected, px0 + 16, ay, pinable || hasLoc ? (pw - 40) / 2 : (pw - 32), 36,
                     sel.kind == Kind::Answer ? L"Copy result" : L"Open", true);
            if (pinable)
                d.button(13, px0 + 24 + (pw - 40) / 2, ay, (pw - 40) / 2, 36,
                         pinned(sel.id) ? L"Unpin from Dock" : L"Pin to Dock");
            else if (hasLoc)
                d.button(16, px0 + 24 + (pw - 40) / 2, ay, (pw - 40) / 2, 36, L"Open folder");
            if (hasLoc || sel.kind == Kind::Folder)
                d.button(15, px0 + 16, ay - 42, pw - 32, 32, L"Copy full path", false, false, 11);
        }
        if (selected >= i && i > first)
        {
            first = selected;
            redraw(app.panel);
        }
    }
} panel;
LRESULT CALLBACK editProc(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR)
{
    auto& p = panel;
    if (!glassShouldUseNoRedirection() && (msg == WM_PAINT || msg == WM_PRINTCLIENT) &&
        GetWindowTextLengthW(h) == 0)
    {
        auto value = DefSubclassProc(h, msg, wp, lp);
        auto dc = msg == WM_PAINT ? GetDC(h) : HDC(wp);
        if (dc)
        {
            auto old = SelectObject(dc, p.font);
            SetBkMode(dc, TRANSPARENT);
            auto c = palette(app.cfg);
            SetTextColor(dc, rgb(blend(c.fg, c.bg, 32)));
            auto r = client(h);
            r.left += p.px(3);
            DrawTextW(dc, p.start ? L"Search from Start" : L"Find applications, files or settings", -1, &r,
                      DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
            SelectObject(dc, old);
            if (msg == WM_PAINT)
                ReleaseDC(h, dc);
        }
        return value;
    }
    if (glassShouldUseNoRedirection() &&
        (msg == WM_CHAR || msg == WM_KEYUP || msg == WM_SETFOCUS || msg == WM_KILLFOCUS || msg == EM_SETSEL))
    {
        redraw(app.panel);
    }
    if (msg == WM_KEYDOWN)
    {
        if (GetKeyState(VK_CONTROL) < 0 && wp >= '1' && wp <= '9')
        {
            p.tab(int(wp - '1'));
            return 0;
        }
        switch (wp)
        {
        case VK_ESCAPE:
            DestroyWindow(app.panel);
            return 0;
        case VK_RETURN:
            if (!(lp & (1 << 30)))
                p.activate(p.selected);
            return 0;
        case VK_LEFT:
        case VK_RIGHT:
            if (p.home() && p.selected < p.grid)
            {
                p.select(p.selected + (wp == VK_LEFT ? -1 : 1));
                return 0;
            }
            break;
        case VK_UP:
        case VK_DOWN:
            p.select(p.selected + (wp == VK_UP ? -1 : 1));
            return 0;
        case VK_NEXT:
        case VK_PRIOR:
            p.select(p.selected + (wp == VK_NEXT ? 1 : -1) * p.visible);
            return 0;
        case VK_TAB:
            if (!p.start && !(GetKeyState(VK_CONTROL) < 0))
            {
                int next = (int(p.filter) + (GetKeyState(VK_SHIFT) < 0 ? 8 : 1)) % 9;
                p.tab(next);
                return 0;
            }
            break;
        case VK_APPS:
            p.action(100 + p.selected, true);
            return 0;
        case 'A':
            if (GetKeyState(VK_CONTROL) < 0)
            {
                SendMessageW(h, EM_SETSEL, 0, -1);
                return 0;
            }
            break;
        }
    }
    if (msg == WM_CHAR && (wp == 9 || wp == 13 || wp == 27))
        return 0;
    return DefSubclassProc(h, msg, wp, lp);
}
LRESULT CALLBACK panelProc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    auto& p = panel;
    POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
    switch (msg)
    {
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
        p.paint();
        return 0;
    case WM_CTLCOLOREDIT: {
        auto dc = HDC(wp);
        auto mat = resolveGlass(app.cfg, MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), bounds(h));
        unsigned fieldBg = blend(mat.bg, mat.fg, mat.darkInk ? 8 : 7);
        SetTextColor(dc, rgb(mat.fg));
        SetBkColor(dc, rgb(fieldBg));
        return LRESULT(p.bg);
    }
    case WM_COMMAND:
        if (HIWORD(wp) == EN_CHANGE)
            p.change();
        return 0;
    case WM_TIMER:
        if (wp == 42)
            fade(h);
        else if (wp == 1)
        {
            KillTimer(h, 1);
            submit(p.plan.text, true, false, p.plan.scope);
        }
        return 0;
    case WM_MOUSEMOVE:
    case WM_MOUSELEAVE:
        p.hits.track(h, lp, msg == WM_MOUSELEAVE);
        return 0;
    case WM_MOUSEWHEEL:
        p.select(p.selected - GET_WHEEL_DELTA_WPARAM(wp) / 120 * 3);
        return 0;
    case WM_LBUTTONDOWN:
        p.down = p.hits.hit(pt);
        if (p.edit && pt.x >= p.px(14) && pt.x <= width(client(h)) - p.px(70) && pt.y >= p.px(11) && pt.y <= p.px(61))
            SetFocus(p.edit);
        return 0;
    case WM_RBUTTONUP:
    case WM_LBUTTONUP: {
        int id = p.hits.hit(pt);
        int old = p.down;
        p.down = -1;
        if (msg == WM_RBUTTONUP || id == old)
            p.action(id, msg == WM_RBUTTONUP);
        else if (old >= 100 && id >= 100 && p.home() && id < 100 + p.grid && old < 100 + p.grid &&
                 app.cfg.pinned)
        {
            movePin(old - 100, id - 100);
            searchRefresh();
        }
        return 0;
    }
    case WM_ACTIVATE:
        if (LOWORD(wp) == WA_INACTIVE && !app.menu && !app.testing)
            PostMessageW(h, WM_CLOSE, 0, 0);
        return 0;
    case WM_DESTROY:
        layerUnregister(h);
        submit({}, false, false);
        DeleteObject(p.font);
        DeleteObject(p.bg);
        p = Panel{};
        app.panel = nullptr;
        glassReleaseTransient(h);
        return 0;
    case WM_NCHITTEST:
        return layerHitTest(h, lp, scale(app.cfg.searchRadius, GetDpiForWindow(h)), GlassShape::Rounded);
    }
    return DefWindowProcW(h, msg, wp, lp);
}
} // namespace
void populate(vector<Item> files, bool error)
{
    panel.files = std::move(files);
    panel.error = error;
    panel.build();
}
void searchRefresh()
{
    if (app.panel)
        panel.build();
}
void showPanel(bool start)
{
    if (app.panel)
    {
        bool same = panel.start == start;
        DestroyWindow(app.panel);
        if (same)
            return;
    }
    if (app.fly)
        DestroyWindow(app.fly);
    registerClass(L"AuraPanel", panelProc);
    auto r = work(MonitorFromPoint(cursor(), MONITOR_DEFAULTTONEAREST));
    auto& p = panel;
    p.start = start;
    p.filter = start ? Scope::All : Scope(app.cfg.category);
    p.plan.scope = p.filter;
    DWORD ex = WS_EX_TOPMOST | WS_EX_TOOLWINDOW;
    if (glassShouldUseNoRedirection())
        ex |= WS_EX_NOREDIRECTIONBITMAP;
    HWND h = app.panel = CreateWindowExW(ex, L"AuraPanel",
                                         start ? L"Aura Start" : L"Aura Search", WS_POPUP | WS_CLIPCHILDREN,
                                         r.left, r.top, 1, 1, nullptr, nullptr, module(), nullptr);
    if (!h)
        return;
    p.dpi = GetDpiForWindow(h);
    auto px = [&](int n) { return p.px(n); };
    int w = std::min(width(r) - 16, px(app.cfg.searchWidth)),
        ht = std::min(height(r) - 16, px(app.cfg.compact ? 388 : 200 + app.cfg.rows * 46));
    int y = r.top + (height(r) - ht) / 2;
    if (app.cfg.placement == 1)
        y = r.top + px(10);
    if (app.cfg.placement == 2 || start)
        y = std::max<int>(r.top + 8, r.bottom - ht - px(app.cfg.barHeight + app.cfg.margin + 12));
    SetWindowPos(h, nullptr, r.left + (width(r) - w) / 2, y, w, ht, SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_NOACTIVATE);
    HMONITOR mon = MonitorFromPoint(cursor(), MONITOR_DEFAULTTONEAREST);
    layerRegister(h, LayerBand::Panel, mon);
    layerSetState(h, true, false);
    shape(h, px(app.cfg.searchRadius), lite() ? 100 : app.cfg.searchOpacity);
    auto baseMat = resolveGlass(app.cfg, mon, bounds(h));
    unsigned fieldBg = blend(baseMat.bg, baseMat.fg, baseMat.darkInk ? 8 : 7);
    p.bg = CreateSolidBrush(rgb(fieldBg));
    p.font =
        CreateFontW(-px(18), 0, 0, 0, 400, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0,
                    face(app.cfg.fontFamily));
    p.edit = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, px(65), px(22),
                             w - px(155), px(31), h, nullptr, module(), nullptr);
    if (glassShouldUseNoRedirection())
        if (HRGN rgn = CreateRectRgn(0, 0, 0, 0); rgn && !SetWindowRgn(p.edit, rgn, FALSE))
            DeleteObject(rgn);
    SendMessageW(p.edit, WM_SETFONT, WPARAM(p.font), 0);
    SendMessageW(p.edit, EM_SETLIMITTEXT, 256, 0);
    SetWindowSubclass(p.edit, editProc, 1, 0);
    auto folder = [&](const wchar_t* name, REFKNOWNFOLDERID key) {
        auto path = known(key);
        if (local(path))
            p.extra.emplace_back(name, path, L"Folder", Kind::Folder);
    };
    auto action = [&](wstring name, wstring key) {
        p.extra.emplace_back(name, key, L"System", Kind::Action);
    };
    auto setting = [&](wstring name, wstring key) {
        p.extra.emplace_back(name, L"ms-settings:" + key, L"Settings", Kind::Setting);
    };
    action(L"Aura Studio", L"studio");
    setting(L"Windows Settings", L"");
    folder(L"File Explorer · Home", FOLDERID_Profile);
    folder(L"Documents", FOLDERID_Documents);
    folder(L"Downloads", FOLDERID_Downloads);
    folder(L"Pictures", FOLDERID_Pictures);
    if (start)
    {
        action(L"Lock computer", L"lock");
        action(L"Sleep", L"sleep");
        action(L"Sign out", L"logout");
        action(L"Restart", L"restart");
        action(L"Shut down", L"off");
    }
    setting(L"Display", L"display");
    setting(L"Sound", L"sound");
    setting(L"Personalization", L"personalization");
    setting(L"Bluetooth", L"bluetooth");
    setting(L"Wi-Fi", L"network-wifi");
    setting(L"Network & Internet", L"network-status");
    setting(L"Privacy & Security", L"privacy");
    setting(L"Apps & Features", L"appsfeatures");
    setting(L"Storage", L"storagesense");
    setting(L"Power & Battery", L"powersleep");
    setting(L"Focus & Notifications", L"notifications");
    setting(L"Accessibility", L"easeofaccess-display");
    setting(L"Time & Language", L"dateandtime");
    setting(L"Windows Update", L"windowsupdate");
    for (auto name : {L"control.exe", L"taskmgr.exe", L"notepad.exe", L"calc.exe"})
    {
        wchar_t sys[MAX_PATH]{};
        GetSystemDirectoryW(sys, MAX_PATH);
        p.extra.emplace_back(name == wstring(L"control.exe") ? L"Control Panel" : name,
                             L"exe:" + wstring(sys) + L"\\" + name, L"Utility", Kind::Exe);
    }
    if (app.cfg.recent)
        folder(L"Recent files", FOLDERID_Recent);
    p.build();
    if (!app.ready)
        submit({}, false, true);
    reveal(h, lite() ? 100 : app.cfg.searchOpacity);
    SetFocus(p.edit);
}
