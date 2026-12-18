#include "experience.h"

#include "ui.h"
#include "hub.h"
#include "devices.h"
namespace
{
constexpr int hoverTimer = 1, tipTimer = 2, hideTimer = 3;
ULONGLONG pulseTime = 0;
wstring pulsing;
vector<Item> recentItems;
int thickness()
{
    auto& s = app.cfg;
    return s.layout == 3 ? std::min(s.barHeight, 44) : s.layout == 4 ? 48 : s.barHeight;
}
wstring dockFolderPath(int idx)
{
    return known(idx == 0 ? FOLDERID_Downloads : FOLDERID_Documents);
}
GlassShape dockShape(const Settings& s, bool vertical, bool hidden)
{
    return (!vertical && s.signatureCurve && s.layout && !hidden && !lite()) ? GlassShape::SculptedDock
                                                                             : GlassShape::Rounded;
}
bool recycleHasItems()
{
    static ULONGLONG lastCheck = 0;
    static bool nonEmpty = false;
    ULONGLONG now = GetTickCount64();
    if (now - lastCheck > 4000)
    {
        lastCheck = now;
        SHQUERYRBINFO rb{sizeof rb};
        nonEmpty = SUCCEEDED(SHQueryRecycleBinW(nullptr, &rb)) && rb.i64NumItems > 0;
    }
    return nonEmpty;
}
bool dockShowSplit()
{
    return app.cfg.splitDesktop && app.cfg.edge == 0 && app.cfg.layout && !app.testing;
}
LRESULT CALLBACK pillCornerProc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    static HitMap leftHits, rightHits;
    bool isRight = GetPropW(h, L"AuraSide") != nullptr;
    HitMap& map = isRight ? rightHits : leftHits;
    switch (msg)
    {
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_ERASEBKGND:
        return 1;
    case WM_MOUSEMOVE:
        map.track(h, lp);
        return 0;
    case WM_MOUSELEAVE:
        map.track(h, lp, true);
        return 0;
    case WM_PAINT: {
        Surface d(h, map, 18);
        auto& c = d.c;
        if (!isRight)
        {
            d.hit.add(1, {0, 0, d.px(d.w), d.px(d.ht)});
            d.glyph(10, 0, d.ht, L"\uE721", 15, map.hover > 0 ? c.accent : c.fg);
            d.label(38, 0, d.w - 46, d.ht, L"Search", 13, map.hover > 0 ? c.fg : d.muted, false, false);
        }
        else
        {
            int rx = 10;
            d.hit.add(1, {0, 0, d.px(d.w), d.px(d.ht)});
            auto ds = devices();
            d.glyph(rx, 0, d.ht, networkIcon(), 13, ds.radio == L"Off" ? d.muted : c.fg);
            rx += 24;
            d.glyph(rx, 0, d.ht, L"\uE702", 13, ds.bluetooth == L"On" ? c.accent : d.muted);
            rx += 24;
            d.glyph(rx, 0, d.ht, ds.muted ? L"\uE74F" : L"\uE995", 13, ds.muted ? d.muted : c.fg);
            rx += 24;
            auto bat = queryBattery(false);
            if (bat.present || bat.acOnline)
            {
                bool plugged = bat.charging || bat.acOnline;
                d.label(rx, 0, 34, d.ht,
                        bat.present ? to_wstring(std::max(0, bat.percent)) + L"%" : L"AC", 11,
                        plugged ? 0x34d399 : c.fg, true, true);
                rx += 34;
            }
            int cw = d.w - rx - 8;
            d.label(rx, 4, cw, 18, clockText(false), 12, c.fg, true, true);
            d.label(rx, 21, cw, 15, dateText(), 10, d.muted, false, true);
        }
        return 0;
    }
    case WM_LBUTTONUP:
        if (!isRight)
            showPanel(false);
        else
            openFly(Home);
        return 0;
    case WM_RBUTTONUP:
        if (isRight)
            openFly(Inbox);
        return 0;
    case WM_NCDESTROY:
        RemovePropW(h, L"AuraSide");
        glassDetach(h);
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}
void syncCornerPills(Bar& b, RECT a)
{
    auto px = [&](int v) { return scale(v, b.dpi); };
    bool want = dockShowSplit() && !b.vertical && !b.hidden && !b.suppressed;
    if (!want)
    {
        if (b.pillLeft)
            ShowWindow(b.pillLeft, SW_HIDE);
        if (b.pillRight)
            ShowWindow(b.pillRight, SW_HIDE);
        return;
    }
    registerClass(L"AuraBar.CornerPill", pillCornerProc);
    int m = px(app.cfg.margin);
    auto place = [&](HWND& pw, bool right, int wDip, int hDip) {
        if (!pw)
        {
            pw = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE, L"AuraBar.CornerPill",
                                 L"AuraPill", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, module(), nullptr);
            if (pw && right)
                SetPropW(pw, L"AuraSide", HANDLE(1));
        }
        if (!pw)
            return;
        int wPx = px(wDip), hPx = px(hDip);
        int x = right ? (a.right - m - wPx) : (a.left + m);
        int y = a.bottom - m - hPx;
        SetWindowPos(pw, HWND_TOPMOST, x, y, wPx, hPx, SWP_NOACTIVATE | SWP_SHOWWINDOW);
        shape(pw, hPx / 2, lite() ? 100 : app.cfg.opacity);
        redraw(pw);
    };
    place(b.pillLeft, false, 128, 38);
    place(b.pillRight, true, 212, 42);
}
} // namespace
bool anyBarSuppressed()
{
    return std::any_of(app.bars.begin(), app.bars.end(), [](const auto& b) { return b->suppressed; });
}
void Bar::layout()
{
    auto& s = app.cfg;
    dpi = GetDpiForWindow(h);
    vertical = s.edge >= 2;
    auto a = available(*this);
    int pad = scale(s.layout == 0 ? 0 : s.margin, dpi);
    int size = scale(thickness(), dpi);
    int stride = scale(std::min(s.icon, thickness() - 10) + s.gap, dpi);
    int maxLen = (vertical ? height(a) : width(a)) - 2 * pad;
    bool wide = !vertical && maxLen >= scale(600, dpi) && s.layout != 3 && s.layout != 6;
    int start = scale(s.signatureCurve && !vertical && s.layout ? 20 : s.layout == 3 ? 5 : 10, dpi), pos = start;
    bool split = dockShowSplit() && !vertical;
    if (wide)
        stride = std::max(stride, scale(46, dpi));
    vector<Slot> out;
    auto add = [&](Cell type, wstring label, int index = -1, int len = 0) {
        if (!len)
            len = stride;
        out.push_back({type, vertical ? box(0, pos, size, len) : box(pos, 0, len, size), index, label});
        pos += len;
    };
    if (s.peek && !vertical && !split)
        add(Cell::Peek, L"Show desktop", -1, scale(14, dpi));
    if (!split)
        add(Cell::Studio, L"Aura Studio");
    if (s.hubButton && !split)
        add(Cell::Hub, L"Command Center · Drop here");
    if (s.layout != 6 && s.clock && !split)
        add(Cell::Clock, L"Calendar", -1,
            vertical ? size
                     : scale(s.format    ? (s.seconds ? 112 : 96)
                             : s.seconds ? 92
                                         : 82,
                             dpi));
    if (s.tray && !split)
    {
        add(Cell::Tray, L"Control Center", -1, wide ? scale(56, dpi) : stride);
        add(Cell::Battery, L"Battery & Power", -1, wide ? scale(42, dpi) : stride);
    }
    if (s.island && !split)
        add(Cell::Island, L"Aura Island", -1, wide ? scale(62, dpi) : stride);
    if (s.desktop && !split)
        add(Cell::Desktop, L"Task View");
    if (s.media && !split)
        add(Cell::Media, L"Play or pause");
    auto status = split ? L"" : stats();
    if (!vertical && s.layout != 6 && !status.empty())
        add(Cell::Status, status, -1, scale(int(status.size()) * 8 + 12, dpi));
    auto tail = std::move(out);
    out.clear();
    int reserve = pos - start;
    pos = start;
    if (s.start)
        add(Cell::Start, L"Start");
    if (s.search && !split)
        add(Cell::Search, L"Aura Search", -1, wide && s.skin ? scale(122, dpi) : stride);
    if (wide)
        pos += scale(9, dpi);
    while (!tail.empty() && tail.size() > 1 && pos + reserve + stride + start > maxLen)
    {
        // Keep the settings and recovery menu reachable even with very little space.
        auto remove = tail.back().type == Cell::Studio ? tail.begin() : tail.end() - 1;
        reserve -= vertical ? height(remove->r) : width(remove->r);
        tail.erase(remove);
    }
    int cap = std::max(0, (maxLen - pos - reserve - start - (wide ? scale(9, dpi) : 0)) / stride);
    int count = int(app.groups.size());
    recentItems.clear();
    if (s.dockRecents && s.recent)
    {
        for (auto& hItem : app.history)
        {
            if (hItem.kind != Kind::App && hItem.kind != Kind::Exe)
                continue;
            bool inGroups = std::any_of(app.groups.begin(), app.groups.end(),
                                        [&](const Group& g) { return g.item.id == hItem.id; });
            bool dup = std::any_of(recentItems.begin(), recentItems.end(),
                                   [&](const Item& r) { return r.id == hItem.id; });
            if (!inGroups && !dup)
            {
                recentItems.push_back(hItem);
                if (recentItems.size() >= 2)
                    break;
            }
        }
    }
    int extrasWanted = int(recentItems.size()) + (s.dockFolders ? 2 : 0) + (s.dockRecycle ? 1 : 0);
    int extraSlots = cap > count ? std::min(extrasWanted, cap - count) : 0;
    int limit = count > cap ? std::max(0, cap - 1) : count;
    for (int i = 0; i < limit; i++)
    {
        auto& g = app.groups[i];
        add(Cell::App, g.titles.empty() ? g.item.name : g.titles[0], i);
    }
    if (count > limit)
        add(Cell::Overflow, L"More apps", limit);
    int addedExtras = 0;
    for (int ri = 0; ri < int(recentItems.size()) && addedExtras < extraSlots; ++ri, ++addedExtras)
        add(Cell::Recent, recentItems[ri].name + L" (Recent)", ri);
    if (s.dockFolders)
    {
        for (int fi = 0; fi < 2 && addedExtras < extraSlots; ++fi, ++addedExtras)
            if (local(dockFolderPath(fi)))
                add(Cell::Folder, fi == 0 ? L"Downloads" : L"Documents", fi);
    }
    if (s.dockRecycle && addedExtras < extraSlots)
    {
        add(Cell::Recycle, L"Recycle Bin");
        ++addedExtras;
    }
    if (wide)
        pos += scale(9, dpi);
    int length = s.layout == 0 ? maxLen : std::max(pos + reserve + start, maxLen * s.length / 100);
    if (s.align && length > pos + reserve + start)
        for (auto& slot : out)
            OffsetRect(&slot.r, vertical ? 0 : (length - pos - reserve) / 2,
                       vertical ? (length - pos - reserve) / 2 : 0);
    pos = length - reserve - start;
    for (auto it = tail.rbegin(); it != tail.rend(); ++it)
        add(it->type, it->title, -1, vertical ? height(it->r) : width(it->r));
    if(slots.size()!=out.size()) springs.clear();
    slots = std::move(out);
    springs.resize(slots.size());
    animSlots.resize(slots.size());
    for (size_t k = 0; k < slots.size(); ++k)
        animSlots[k] = slots[k].r;
    if (previous != app.active)
    {
        previous = app.active;
        if (motionEnabled())
        {
            since = GetTickCount64();
            SetTimer(h, hoverTimer, 16, nullptr);
        }
    }
    if (hover >= int(slots.size()))
        hover = -1;
    int offset = pad + (s.align ? (maxLen - length) / 2 : 0);
    shown = vertical ? box(s.edge == 2 ? a.left + pad : a.right - size - pad, a.top + offset, size, length)
                     : box(a.left + offset, s.edge == 0 ? a.bottom - size - pad : a.top + pad, length, size);
    if (!s.hide)
        hidden = false;
    collapse(hidden);
    syncCornerPills(*this, a);
    if (!hidden && s.hide && hover < 0 && !GetPropW(h, L"Hiding"))
    {
        SetPropW(h, L"Hiding", HANDLE(1));
        SetTimer(h, hideTimer, 1100, nullptr);
    }
    redraw(h);
}
void Bar::collapse(bool shrink)
{
    hidden = shrink;
    auto a = work(monitor), r = shown;
    if (hidden)
    {
        switch (app.cfg.edge)
        {
        case 0:
            r.bottom = a.bottom;
            r.top = a.bottom - 3;
            break;
        case 1:
            r.top = a.top;
            r.bottom = a.top + 3;
            break;
        case 2:
            r.left = a.left;
            r.right = a.left + 3;
            break;
        case 3:
            r.right = a.right;
            r.left = a.right - 3;
            break;
        }
    }
    if (suppressed)
    {
        ShowWindow(h, SW_HIDE);
        if (pillLeft)
            ShowWindow(pillLeft, SW_HIDE);
        if (pillRight)
            ShowWindow(pillRight, SW_HIDE);
        return;
    }
    auto old = bounds(h);
    if(IsWindowVisible(h)&&motionEnabled()&&!EqualRect(&old,&r)&&
        abs(old.left-r.left)<width(a)/2 && abs(old.top-r.top)<height(a)/2){
        if(!travel||!EqualRect(&goal,&r)){
            goal=r;origin=old;travel=GetTickCount64();
            SetTimer(h,hoverTimer,frameMs(h),nullptr);
        }
        return;
    }
    travel=0;
    arrange(r);
}
void Bar::arrange(RECT r){
    auto old=bounds(h);
    if (!EqualRect(&r, &old) || !IsWindowVisible(h))
        SetWindowPos(h, HWND_TOPMOST, r.left, r.top, width(r), height(r), SWP_NOACTIVATE | SWP_SHOWWINDOW);
    auto& s = app.cfg;
    int radius =
        hidden || !s.layout ? 0 : scale(s.layout == 4 || s.layout == 2 ? thickness() / 2 : s.radius, dpi);
    int opacity = lite() ? 100 : s.layout == 7 ? 76 : s.opacity;
    auto attr = MAKELONG(radius, opacity) ^ (LONG_PTR(dockShape(s, vertical, hidden)) << 24);
    if (reinterpret_cast<LONG_PTR>(GetPropW(h, L"shape")) != attr || !EqualRect(&r, &old))
    {
        shape(h, radius, opacity, dockShape(s, vertical, hidden));
        SetPropW(h, L"shape", reinterpret_cast<HANDLE>(LONG_PTR(attr)));
    }
}
void Bar::advance(){
    auto now=GetTickCount64();
    if(travel){
        double t=std::min(1., double(now-travel)/std::max(85,app.cfg.motion));
        auto mix=[&](LONG a,LONG b){return LONG(round(b+(a-b)*pow(1.-t,3)));};
        arrange({mix(origin.left,goal.left),mix(origin.top,goal.top),mix(origin.right,goal.right),mix(origin.bottom,goal.bottom)});
        if(t>=1) travel=0;
    }
    double dt=double(std::min(48ull,now-frame))/1000.;
    frame=now;
    double k=(15.+.25*app.cfg.stiffness)*140/std::max(80,app.cfg.motion);
    bool moving=false;
    int stride = std::max(1, scale(std::min(app.cfg.icon, thickness() - 10) + app.cfg.gap, dpi));
    for(int j=0;j<int(springs.size());j++){
        auto& z=springs[j];
        double target = 0.;
        if (hover >= 0 && j < int(slots.size()))
        {
            auto& sr = slots[j].r;
            if (pointer.x >= 0)
            {
                double center = vertical ? (sr.top + sr.bottom) / 2.0 : (sr.left + sr.right) / 2.0;
                double ptr = vertical ? double(pointer.y) : double(pointer.x);
                double d = std::abs(center - ptr) / double(stride);
                if (d < 2.6)
                    target = std::exp(-(d * d) / 1.45);
            }
            else
            {
                int dist = abs(hover - j);
                target = dist == 0 ? 1. : dist == 1 ? .48 : dist == 2 ? .12 : 0.;
            }
        }
        if(!app.cfg.easing) z.lift=target+(z.lift-target)*exp(-k*dt);
        else for(int step=0;step<8;step++){
            z.speed+=((target-z.lift)*k*k-1.48*k*z.speed)*dt/8;
            z.lift+=z.speed*dt/8;
        }
        if(abs(target-z.lift)<.004&&abs(z.speed)<.15) z={target,0};
        else moving=true;
    }
    // Physics-based neighboring displacement around zoomed items
    animSlots.resize(slots.size());
    if (app.cfg.zoom && !lite() && !hidden && !slots.empty())
    {
        double totalBulge = 0.0;
        vector<double> pad(slots.size(), 0.0);
        for (size_t j = 0; j < slots.size(); ++j)
        {
            pad[j] = double(stride) * (app.cfg.lift * 0.005) * std::max(0.0, springs[j].lift);
            totalBulge += pad[j];
        }
        double pivot = pointer.x >= 0 ? double(vertical ? pointer.y : pointer.x) : double((shown.right - shown.left) / 2);
        double leftAccum = 0.0;
        for (size_t j = 0; j < slots.size(); ++j)
        {
            RECT r = slots[j].r;
            double cPos = vertical ? (r.top + r.bottom) * 0.5 : (r.left + r.right) * 0.5;
            double halfPad = pad[j] * 0.5;
            double shift = 0.0;
            if (totalBulge > 0.5)
                shift = (cPos < pivot ? -0.45 : 0.45) * pad[j] * 0.5 + (leftAccum - totalBulge * 0.5) * 0.16;
            leftAccum += pad[j];
            LONG ds = LONG(std::lround(std::clamp(shift, -double(stride) * 0.25, double(stride) * 0.25)));
            if (vertical)
                OffsetRect(&r, 0, ds);
            else
                OffsetRect(&r, ds, 0);
            (void)halfPad;
            animSlots[j] = r;
        }
    }
    else
    {
        for (size_t j = 0; j < slots.size(); ++j)
            animSlots[j] = slots[j].r;
    }
    if (!moving && !travel && batteryPulseProgress() <= 0 && now - since >= ULONGLONG(app.cfg.motion) &&
        now - pulseTime >= 850)
        KillTimer(h, hoverTimer);
    redraw(h);
}
void Bar::paint()
{
    auto& s = app.cfg;
    auto mat = resolveGlass(s, monitor, shown);
    auto c = palette(s);
    c.bg = mat.bg;
    c.end = mat.end;
    c.fg = mat.fg;
    c.accent = mat.accent;
    int pxRad = scale(s.layout == 4 || s.layout == 2 ? thickness() / 2 : s.radius, dpi);
    Canvas draw(h, c, s.profile, hidden || !s.layout ? 0 : pxRad, pointer,
                dockShape(s, vertical, hidden));
    auto px = [&](int v) { return scale(v, dpi); };
    auto r = client(h);
    if (hidden && !travel)
    {
        draw.rect(r, c.accent);
        return;
    }
    int radius = px(s.layout == 4 || s.layout == 2 ? thickness() / 2 : s.radius);
    if (s.border && s.layout && (!glassAvailable() || !mat.liveHostBackdrop))
        draw.rect(r, blend(c.bg, c.fg, 26), radius, 2, 160);
    auto muted = blend(c.fg, c.end, 23);
    if (s.layout && s.border && (!glassAvailable() || !mat.liveHostBackdrop))
        draw.rect(box(2, 1, width(r) - 4, height(r) - 3), blend(c.bg, c.fg, 10), radius, 1, 120);
    double progress = lite() || !s.motion ? 1. : std::min(1., double(GetTickCount64() - since) / s.motion);
    progress = 1. - pow(1. - progress, 3);
    int i = 0;
    for (auto& slot : slots)
    {
        bool over = i++ == hover;
        double f = springs[i-1].lift;
        auto b = (i - 1 < int(animSlots.size())) ? animSlots[i - 1] : slot.r;
        auto inner = b;
        InflateRect(&inner, -px(vertical ? c.inset : 1), -px(vertical ? 1 : c.inset));
        if (s.layout == 5 || over)
            draw.rect(inner, blend(c.bg, c.fg, 6 + int(14 * f)), px(c.curve), 0,
                      over ? (120 + int(65 * f)) : 95);
        if (!vertical && i > 1 &&
            ((slot.type == Cell::App && slots[i - 2].type == Cell::Search) ||
             (slot.type == Cell::Recent && slots[i - 2].type != Cell::Recent) ||
             (slot.type == Cell::Folder && slots[i - 2].type != Cell::Folder) ||
             ((slots[i - 2].type == Cell::App || slots[i - 2].type == Cell::Recent ||
               slots[i - 2].type == Cell::Folder) &&
              slot.type != Cell::App && slot.type != Cell::Recent && slot.type != Cell::Folder &&
              slot.type != Cell::Overflow)))
            draw.rect(box(b.left - px(5), px(14), px(1), height(b) - px(28)), blend(c.end, c.fg, 22));
        int icon = std::min(px(s.icon), std::min(width(b), height(b)) - px(10));
        if (s.zoom && !lite())
            icon = std::min(std::min(width(b), height(b)) - px(8), icon + int(icon * s.lift * .011 * f));
        int x = (b.left + b.right) / 2, y = (b.top + b.bottom) / 2;
        auto image = box(x - icon / 2, y - icon / 2, icon, icon);
        if (!vertical && s.zoom)
            OffsetRect(&image, 0, -std::min(int(px(5) * f), std::max(0, int(image.top) - px(3))));
        if(over&&down>=0&&down!=hover&&slot.type==Cell::App)
            draw.rect(box(b.left+px(1),b.top+px(7),px(3),height(b)-px(14)),c.accent,px(2));
        wstring glyph;
        switch (slot.type)
        {
        case Cell::Start:
            if (app.cfg.start == 1 && app.cfg.signatureCurve && !lite())
            {
                draw.rect(inner, blend(c.bg, mat.violetGlow, over ? 36 : 22), px(c.curve), 1, 200);
                draw.diamond({x, y}, std::max(px(9), icon / 2), 0xeef6ff, mat.violetGlow);
            }
            else
                draw.icon(image, LoadIconW(module(), MAKEINTRESOURCEW(1)));
            break;
        case Cell::Search:
            if (width(b) > px(100))
            {
                draw.rect(box(b.left + px(3), y - px(17), width(b) - px(7), px(34)),
                          blend(c.bg, c.fg, over ? 18 : 9), px(c.curve));
                draw.label(box(b.left + px(10), y - px(15), px(25), px(30)), L"\uE721", px(16), c.accent,
                           true, true);
                draw.label(box(b.left + px(41), y - px(15), px(72), px(30)), L"Search", px(14), c.fg, false,
                           false, true);
            }
            else
                glyph = L"\uE721";
            break;
        case Cell::Tray:
            if (width(b) >= px(50))
            {
                auto mark = [&](int pos, const wchar_t* s1) {
                    draw.label(box(x + px(pos) - px(11), y - px(11), px(22), px(22)), s1, px(16), c.fg, true,
                               true);
                };
                mark(-12, lite() ? L"\uE713" : networkIcon());
                auto ds = devices();
                mark(12, ds.muted ? L"\uE74F" : L"\uE995");
            }
            else
                glyph = L"\uE995";
            break;
        case Cell::Battery: {
            auto bat = queryBattery(false);
            bool light = c.fg < 0x808080;
            unsigned chgCol = light ? 0x1ea34a : 0x34c759;
            unsigned critCol = light ? 0xd93025 : 0xff453a;
            unsigned warnCol = light ? 0xd97706 : 0xff9f0a;
            double pulse = batteryPulseProgress();
            if (pulse > 0 && !lite())
            {
                int grow = px(int(4 * (1.0 - pulse)));
                draw.rect(box(x - px(14) - grow, y - px(8) - grow, px(28) + 2 * grow, px(16) + 2 * grow),
                          chgCol, px(5), px(1), int(180 * pulse));
            }
            if (!bat.present)
            {
                draw.label(box(x - px(11), y - px(11), px(22), px(22)), L"\uE83E", px(16),
                           over ? c.accent : muted, true, true);
                break;
            }
            unsigned fillCol = bat.charging    ? chgCol
                               : bat.critical  ? critCol
                               : (bat.low || bat.saver) ? warnCol
                               : bat.acOnline  ? blend(c.accent, c.fg, 25)
                                               : c.fg;
            unsigned rimCol = bat.charging ? blend(chgCol, c.fg, 35)
                              : bat.critical ? critCol
                                             : (over ? c.fg : muted);
            RECT body = box(x - px(11), y - px(6), px(21), px(12));
            if (bat.charging)
                draw.rect(box(x - px(10), y - px(5), px(19), px(10)), blend(c.bg, chgCol, 24), px(2));
            draw.rect(body, rimCol, px(3), px(1));
            draw.rect(box(x + px(11), y - px(2), px(2), px(4)), rimCol, 1);
            if (bat.percent > 0)
            {
                int maxW = px(17);
                int wFill = std::max(px(2), maxW * bat.percent / 100);
                draw.rect(box(x - px(9), y - px(4), wFill, px(8)), fillCol, px(1));
            }
            if (bat.charging)
            {
                int cx = x - px(1);
                POINT halo[6] = {{cx + px(1), y - px(7)}, {cx - px(5), y + px(1)}, {cx - px(1), y + px(1)},
                                 {cx - px(2), y + px(7)}, {cx + px(4), y - px(1)}, {cx, y - px(1)}};
                POINT bolt[6] = {{cx + px(1), y - px(6)}, {cx - px(4), y + px(1)}, {cx, y + px(1)},
                                 {cx - px(1), y + px(6)}, {cx + px(3), y - px(1)}, {cx, y - px(1)}};
                draw.polygon(halo, 6, c.bg, 220);
                draw.polygon(bolt, 6, light ? 0x052e16 : 0xffffff);
            }
            else if (bat.acOnline)
            {
                // Small AC badge separated from the battery cap by a 1px ring: plugged in, not actively charging.
                draw.rect(box(x + px(11), y - px(7), px(6), px(6)), c.bg, px(3));
                draw.rect(box(x + px(12), y - px(6), px(4), px(4)), chgCol, px(2));
            }
            break;
        }
        case Cell::Island:
            draw.rect(inner, blend(c.bg, 0, 22), px(22));
            for (int k = -2; k <= 2; ++k)
            {
                int h0 = px(k == 0 ? 17 : abs(k) == 1 ? 11 : 6);
                draw.rect(box(x + px(k * 5) - px(1), y - h0 / 2, px(3), h0), c.accent, px(2));
            }
            break;
        case Cell::Peek:
            draw.rect(box(x, y - px(11), px(2), px(22)), over ? c.accent : blend(c.fg, c.end, 62), 1);
            break;
        case Cell::Desktop:
            glyph = L"\uE7C4";
            break;
        case Cell::Media:
            glyph = L"\uE768";
            break;
        case Cell::Hub:
            glyph = L"\uECAA";
            break;
        case Cell::Studio:
            glyph = L"\uE713";
            break;
        case Cell::Overflow:
            glyph = L"\uE712";
            break;
        case Cell::Status:
            draw.label(b, slot.title, px(12), c.fg, true);
            break;
        case Cell::Clock:
            if(unread()&&!vertical)draw.rect(box(b.right-px(9),b.top+px(7),px(7),px(7)),c.accent,px(4));
            if (s.showDate && !vertical && height(b) >= px(44))
            {
                draw.label(box(b.left, y - px(20), width(b), px(21)), clockText(s.seconds != 0),
                           px(std::min(16, s.font + 1)), c.fg, true, false, true);
                draw.label(box(b.left, y, width(b), px(18)), dateText(), px(11), muted, true);
            }
            else
                draw.label(b, clockText(!vertical && s.seconds), px(vertical ? 10 : s.font), c.fg, true,
                           false, true);
            break;
        case Cell::App: {
            if (slot.index >= int(app.groups.size()))
                break;
            auto& g = app.groups[slot.index];
            bool focused = std::find(g.windows.begin(), g.windows.end(), app.active) != g.windows.end();
            if (focused)
            {
                draw.radialGlow({x, y}, px(24), mat.violetGlow, 72);
                draw.rect(inner, blend(c.bg, mat.violetGlow, 24 + int(progress * 8)), px(c.curve), 1, 215);
            }
            if (g.item.id == pulsing && GetTickCount64() - pulseTime < 850)
            {
                double pt = double(GetTickCount64() - pulseTime) / 850.0;
                double hop = std::abs(sin(pt * 2.0 * 3.14159265)) * (1.0 - 0.45 * pt);
                OffsetRect(&image, 0, -int(std::max(0, std::min(px(8), int(image.top))) * hop));
            }
            if (c.fg < 0x808080 && g.icon)
            {
                auto matte = image;
                InflateRect(&matte, px(3), px(3));
                draw.rect(matte, blend(c.bg, 0x142038, 41), px(9));
            }
            if (g.icon)
                draw.icon(image, g.icon.get());
            else
                glyph = L"\uECAA";
            if (!g.windows.empty())
            {
                bool active = std::find(g.windows.begin(), g.windows.end(), app.active) != g.windows.end();
                int len = px(s.indicator == 1   ? 4
                             : s.indicator == 2 ? 22
                             : active           ? 8 + int(12 * progress)
                                                : 6);
                draw.rect(vertical ? box(b.left + px(3), y - len / 2, px(3), len)
                                   : box(x - len / 2, b.bottom - px(6), len, px(3)),
                          active ? c.accent : blend(c.fg, c.end, 30), px(2));
                if (g.windows.size() > 1)
                {
                    int pips = std::min<int>(3, int(g.windows.size()));
                    for (int pi = 0; pi < pips; ++pi)
                        draw.rect(box(b.right - px(10) + pi * px(3), b.top + px(5), px(2), px(4)), c.accent, px(1));
                }
            }
            break;
        }
        case Cell::Recent: {
            if (slot.index >= 0 && slot.index < int(recentItems.size()))
            {
                auto& ri = recentItems[slot.index];
                if (auto ico = itemIcon(ri))
                    draw.icon(image, ico.get());
                else
                    glyph = L"\uE823";
                draw.rect(box(x - px(2), b.bottom - px(6), px(4), px(2)), blend(c.fg, c.end, 55), 1);
            }
            break;
        }
        case Cell::Folder: {
            draw.rect(inner, blend(c.bg, c.accent, over ? 26 : 14), px(c.curve), 1);
            draw.label(b, slot.index == 0 ? L"\uE896" : L"\uE8B7", px(std::min(20, s.icon)),
                       over ? c.accent : c.fg, true, true);
            break;
        }
        case Cell::Recycle: {
            bool hasTrash = recycleHasItems();
            draw.rect(inner, blend(c.bg, hasTrash ? mat.cyanGlow : c.accent, over ? 26 : 12), px(c.curve), 1);
            draw.label(b, L"\uE74D", px(std::min(20, s.icon)), over ? mat.cyanGlow : c.fg, true, true);
            if (hasTrash)
                draw.rect(box(x - px(2), b.bottom - px(6), px(4), px(2)), mat.cyanGlow, 1);
            break;
        }
        }
        if (!glyph.empty())
            draw.label(b, glyph, px(std::min(21, s.icon)), over ? c.accent : c.fg, true, true);
    }
}
int Bar::hit(POINT p)
{
    for (int i = 0; i < int(slots.size()); ++i)
        if (inside(i < int(animSlots.size()) ? animSlots[i] : slots[i].r, p))
            return i;
    return -1;
}
void Bar::activate(int i, bool right)
{
    thumbnail(nullptr, -1);
    if (i < 0 || i >= int(slots.size()))
        return aboutMenu(h);
    auto slot = slots[i];
    if (right && slot.type != Cell::App && slot.type != Cell::Folder && slot.type != Cell::Recycle)
        return aboutMenu(h);
    switch (slot.type)
    {
    case Cell::Hub:
        hub::open();
        break;
    case Cell::Studio:
        showStudio();
        break;
    case Cell::Search:
        showPanel();
        break;
    case Cell::Start:
        if (app.cfg.start == 2)
            keys(VK_CONTROL, VK_ESCAPE);
        else
            showPanel(true);
        break;
    case Cell::Tray:
    case Cell::Status:
    case Cell::Clock:
        quick(h, slot.type == Cell::Clock);
        break;
    case Cell::Battery:
        openFly(Power);
        break;
    case Cell::Desktop:
        keys(VK_LWIN, VK_TAB);
        break;
    case Cell::Peek:
        keys(VK_LWIN, 'D');
        break;
    case Cell::Island:
        openFly(2);
        break;
    case Cell::Media:
        keys(VK_MEDIA_PLAY_PAUSE);
        break;
    case Cell::Overflow: {
        Menu m;
        for (int j = slot.index; j < int(app.groups.size()); j++)
            m.add(j + 1, safeMenu(app.groups[j].item.name));
        app.menu = true;
        int n = m.show(h);
        app.menu = false;
        if (n)
        {
            auto& g = app.groups[n - 1];
            appMenu(h, g.item, &g);
        }
        break;
    }
    case Cell::App: {
        if (slot.index >= int(app.groups.size()))
            break;
        auto& g = app.groups[slot.index];
        if (right || g.windows.size() > 1)
            appMenu(h, g.item, &g);
        else if (g.windows.empty())
        {
            if (motionEnabled())
            {
                pulsing = g.item.id;
                pulseTime = GetTickCount64();
                SetTimer(h, hoverTimer, frameMs(h), nullptr);
            }
            openItem(h, g.item);
        }
        else
            switchTo(g.windows[0], true);
        break;
    }
    case Cell::Recent:
        if (slot.index >= 0 && slot.index < int(recentItems.size()))
        {
            auto item = recentItems[slot.index];
            if (motionEnabled())
            {
                pulsing = item.id;
                pulseTime = GetTickCount64();
                SetTimer(h, hoverTimer, frameMs(h), nullptr);
            }
            openItem(h, item);
        }
        break;
    case Cell::Folder: {
        wstring fp = dockFolderPath(slot.index);
        if (!local(fp))
            break;
        if (!right)
        {
            openItem(h, Item(slot.index == 0 ? L"Downloads" : L"Documents", fp, L"Folder", Kind::Folder));
            break;
        }
        Menu m;
        m.add(1, L"Open in File Explorer");
        m.sep();
        vector<wstring> files;
        WIN32_FIND_DATAW fd{};
        HANDLE ff = FindFirstFileW((fp + L"\\*").c_str(), &fd);
        if (ff != INVALID_HANDLE_VALUE)
        {
            int scanned = 0;
            do
            {
                if (scanned++ > 24)
                    break;
                if (fd.dwFileAttributes & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM))
                    continue;
                if (!wcscmp(fd.cFileName, L".") || !wcscmp(fd.cFileName, L".."))
                    continue;
                files.push_back(fp + L"\\" + fd.cFileName);
                m.add(10 + int(files.size()), safeMenu(fd.cFileName));
                if (files.size() >= 8)
                    break;
            } while (FindNextFileW(ff, &fd));
            FindClose(ff);
        }
        app.menu = true;
        int cmd = m.show(h);
        app.menu = false;
        if (cmd == 1)
            openItem(h, Item(slot.index == 0 ? L"Downloads" : L"Documents", fp, L"Folder", Kind::Folder));
        else if (cmd >= 11 && cmd - 11 < int(files.size()))
            openItem(h, Item(fs::path(files[cmd - 11]).filename().wstring(), files[cmd - 11], L"File", Kind::File));
        break;
    }
    case Cell::Recycle: {
        if (!right)
        {
            if (!app.testing)
                ShellExecuteW(h, L"open", L"explorer.exe", L"shell:RecycleBinFolder", nullptr, SW_SHOWNORMAL);
            break;
        }
        Menu m;
        m.add(1, L"Open Recycle Bin");
        m.add(2, L"Empty Recycle Bin...");
        app.menu = true;
        int cmd = m.show(h);
        app.menu = false;
        if (cmd == 1 && !app.testing)
            ShellExecuteW(h, L"open", L"explorer.exe", L"shell:RecycleBinFolder", nullptr, SW_SHOWNORMAL);
        else if (cmd == 2 && !app.testing && confirm(h, L"Permanently empty the Windows Recycle Bin?"))
            SHEmptyRecycleBinW(h, nullptr, 0);
        break;
    }
    }
}
void dropped(Bar&, HDROP);
LRESULT CALLBACK barProc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_NCCREATE)
    {
        auto b = static_cast<Bar*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
        b->h = h;
        SetWindowLongPtrW(h, GWLP_USERDATA, LONG_PTR(b));
    }
    auto b = reinterpret_cast<Bar*>(GetWindowLongPtrW(h, GWLP_USERDATA));
    if (!b)
        return DefWindowProcW(h, msg, wp, lp);
    POINT p{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
    switch (msg)
    {
    case WM_CREATE:
        hub::registerDrop(h, true);
        return 0;
    case WM_NCDESTROY:
        if (b->pillLeft)
            DestroyWindow(b->pillLeft);
        if (b->pillRight)
            DestroyWindow(b->pillRight);
        b->pillLeft = b->pillRight = nullptr;
        hub::registerDrop(h, false);
        glassDetach(h);
        break;
    case WM_DROPFILES: {
        POINT pt{};
        DragQueryPoint(HDROP(wp), &pt);
        int at = b->hit(pt);
        if (at >= 0 && b->slots[at].type == Cell::Hub)
            hub::dropFiles(HDROP(wp));
        else
            dropped(*b, HDROP(wp));
    }
        return 0;
    case WM_APP + 117:
        if (wp == ABN_POSCHANGED)
            SetTimer(h, 81, 200, nullptr);
        return 0;
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_ERASEBKGND:
        return 1;
    case WM_CLOSE:
        PostMessageW(app.main, WM_CLOSE, 0, 0);
        return 0;
    case WM_PAINT:
        b->paint();
        return 0;
    case WM_DPICHANGED:
        PostMessageW(app.main, monitorMsg, 0, 0);
        return 0;
    case WM_MOUSEMOVE: {
        if (b->hidden)
        {
            b->collapse(false);
            SetTimer(h, hideTimer, 1100, nullptr);
        }
        if (inside(bounds(h), cursor()))
        {
            KillTimer(h, hideTimer);
            TRACKMOUSEEVENT t{sizeof t, TME_LEAVE, h, 0};
            TrackMouseEvent(&t);
        }
        b->pointer = p;
        int i = b->hit(p);
        if (i != b->hover)
        {
            thumbnail(nullptr, -1);
            b->hover = i;
            b->since = GetTickCount64();
            b->frame = b->since;
            redraw(h);
            if (i >= 0)
            {
                SetTimer(h, tipTimer, 260, nullptr);
                if (motionEnabled())
                    SetTimer(h, hoverTimer, frameMs(h), nullptr);
            }
        }
        else if (i >= 0 && app.cfg.zoom && motionEnabled())
            SetTimer(h, hoverTimer, frameMs(h), nullptr);
        return 0;
    }
    case WM_MOUSELEAVE:
        if(app.tip) SetTimer(app.tip,60,350,nullptr);
        if(motionEnabled())SetTimer(h,hoverTimer,frameMs(h),nullptr);
        KillTimer(h, tipTimer);
        b->hover = -1;
        b->pointer = {-1, -1};
        redraw(h);
        if (app.cfg.hide)
            SetTimer(h, hideTimer, 640, nullptr);
        return 0;
    case WM_TIMER:
        if (wp == 81)
        {
            KillTimer(h, 81);
            updateEdge(*b);
            b->layout();
            return 0;
        }
        if (wp == hoverTimer)
        {
            b->advance();
        }
        else if (wp == tipTimer)
        {
            KillTimer(h, wp);
            if (b->down < 0)
                thumbnail(b, b->hover);
        }
        else if (wp == hideTimer)
        {
            KillTimer(h, wp);
            RemovePropW(h, L"Hiding");
            if(app.tip) SetTimer(h,hideTimer,640,nullptr);
            else if (app.cfg.hide && !inside(bounds(h), cursor()))
                b->collapse(true);
        }
        return 0;
    case WM_LBUTTONDOWN:
        b->down = b->hit(p);
        SetCapture(h);
        return 0;
    case WM_CAPTURECHANGED:
        b->down = -1;redraw(h);
        return 0;
    case WM_LBUTTONUP: {
        int i = b->hit(p), d = b->down;
        ReleaseCapture();
        if (i == d && i >= 0)
            b->activate(i, false);
        else if (app.cfg.pinned && d >= 0 && i >= 0 && d < int(b->slots.size()) &&
                 b->slots[d].type == Cell::App && b->slots[i].type == Cell::App)
            movePin(b->slots[d].index, b->slots[i].index);
        return 0;
    }
    case WM_RBUTTONUP:
        b->activate(b->hit(p), true);
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}
