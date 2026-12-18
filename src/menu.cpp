#include "ui.h"
#include "layers.h"
namespace
{
struct Row
{
    int id;
    wstring text;
    bool checked;
};
struct Popup
{
    vector<Row> list;
    HitMap hits;
    int result = 0;
    void paint(HWND h)
    {
        Surface d(h, hits, 14);
        int y = 8;
        for (int i = 0; i < int(list.size()); ++i)
        {
            auto& row = list[i];
            if (!row.id)
            {
                d.rect(18, y + 4, d.w - 36, 1, d.line, 0, 0, 140);
                y += 10;
                continue;
            }
            d.hit.add(i, d.r(7, y, d.w - 14, 34));
            bool active = i == hits.hover;
            if (active)
                d.rect(7, y, d.w - 14, 34, d.fill, 10, 0, 195);
            if (row.checked || active)
                d.glyph(11, y + 5, 24, row.checked ? L"\uE73E" : L"\uE76C", 12, d.c.accent);
            d.label(40, y, d.w - 53, 34, row.text, 13, active ? d.c.accent : d.c.fg, active);
            y += 34;
        }
    }
};
LRESULT CALLBACK menuProc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_NCCREATE)
        SetWindowLongPtrW(h, GWLP_USERDATA, LONG_PTR(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams));
    auto p = reinterpret_cast<Popup*>(GetWindowLongPtrW(h, GWLP_USERDATA));
    if (!p)
        return DefWindowProcW(h, m, w, l);
    switch (m)
    {
    case WM_TIMER:if(w==42)fade(h);return 0;
    case WM_PAINT:
        p->paint(h);
        return 0;
    case WM_MOUSEMOVE:
        p->hits.track(h, l);
        return 0;
    case WM_ACTIVATE:
        if (LOWORD(w) == WA_INACTIVE)
            PostMessageW(h, WM_CLOSE, 0, 0);
        return 0;
    case WM_LBUTTONUP:
    case WM_RBUTTONUP: {
        int i = p->hits.hit({GET_X_LPARAM(l), GET_Y_LPARAM(l)});
        if (i >= 0)
            p->result = p->list[i].id;
        DestroyWindow(h);
        return 0;
    }
    case WM_KEYDOWN: {
        int& i = p->hits.hover;
        int n = int(p->list.size());
        if (w == VK_ESCAPE)
        {
            DestroyWindow(h);
            return 0;
        }
        if (w == VK_RETURN && i >= 0)
        {
            p->result = p->list[i].id;
            DestroyWindow(h);
            return 0;
        }
        if (w == VK_UP || w == VK_DOWN)
        {
            for (int j = 0; j < n; j++)
            {
                i = i < 0 ? (w == VK_UP ? n - 1 : 0) : (i + n + (w == VK_UP ? -1 : 1)) % n;
                if (p->list[i].id)
                    break;
            }
            redraw(h);
        }
        return 0;
    }
    }
    return DefWindowProcW(h, m, w, l);
}
} // namespace
int Menu::show(HWND owner, POINT* anchor)
{
    auto pos = anchor ? *anchor : cursor();
    int n = GetMenuItemCount(h);
    if (n <= 0 || app.popup)
        return 0;
    auto fallback = [&]() {
        SetForegroundWindow(owner);
        return int(TrackPopupMenu(h, TPM_RETURNCMD | TPM_RIGHTBUTTON, pos.x, pos.y, 0, owner, nullptr));
    };
    if (n > 13 || lite())
        return fallback();
    Popup p;
    int ht = 16;
    for (int i = 0; i < n; i++)
    {
        wchar_t s[520]{};
        GetMenuStringW(h, i, s, 520, MF_BYPOSITION);
        auto state = GetMenuState(h, i, MF_BYPOSITION);
        int id = (state & MF_SEPARATOR) ? 0 : int(GetMenuItemID(h, i));
        wstring str = s;
        auto at = str.find(L"&&");
        if (at != wstring::npos)
            str.erase(at, 1);
        p.list.push_back({id, str, !!(state & MF_CHECKED)});
        ht += id ? 34 : 10;
    }
    auto r = work(MonitorFromPoint(pos, MONITOR_DEFAULTTONEAREST));
    registerClass(L"Aura.Menu", menuProc);
    DWORD ex = WS_EX_TOOLWINDOW | WS_EX_TOPMOST;
    if (glassShouldUseNoRedirection())
        ex |= WS_EX_NOREDIRECTIONBITMAP;
    auto window = CreateWindowExW(ex, L"Aura.Menu", L"AuraBar menu", WS_POPUP,
                                  pos.x, pos.y, 1, 1, owner, nullptr, module(), &p);
    if (!window)
        return fallback();
    auto dpi = GetDpiForWindow(window);
    int w = scale(292, dpi);
    ht = scale(ht, dpi);
    if (ht > height(r) || w > width(r))
    {
        DestroyWindow(window);
        return fallback();
    }
    app.popup = window;
    layerRegister(window, LayerBand::Overlay, MonitorFromPoint(pos, MONITOR_DEFAULTTONEAREST));
    layerSetState(window, true, false);
    int yPos = (anchor || pos.y < r.top + ht + 16) ? std::clamp<int>(pos.y + 4, r.top, r.bottom - ht)
                                                 : std::clamp<int>(pos.y - ht, r.top, r.bottom - ht);
    SetWindowPos(window, nullptr, std::clamp<int>(pos.x - (anchor ? 0 : 12), r.left, r.right - w),
                 yPos, w, ht, SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_NOACTIVATE);
    shape(window, scale(14, dpi), 100);
    reveal(window);
    SetFocus(window);
    MSG msg{};
    while (IsWindow(window))
    {
        auto res = GetMessageW(&msg, nullptr, 0, 0);
        if (res <= 0)
        {
            if (!res)
                PostQuitMessage(int(msg.wParam));
            DestroyWindow(window);
            break;
        }
        if (msg.hwnd != window &&
            (msg.message == WM_LBUTTONDOWN || msg.message == WM_RBUTTONDOWN || msg.message == WM_HOTKEY))
        {
            DestroyWindow(window);
            if (msg.message == WM_HOTKEY)
                PostMessageW(msg.hwnd, msg.message, msg.wParam, msg.lParam);
            break;
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    app.popup = nullptr;
    layerUnregister(window);
    glassReleaseTransient(window);
    if (owner == app.panel && IsWindow(owner))
        SetFocus(FindWindowExW(owner, nullptr, L"Edit", nullptr));
    return p.result;
}
