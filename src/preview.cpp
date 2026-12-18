#include "ui.h"
#include "devices.h"
#include "layers.h"
#include "notch.h"
namespace {
struct View{ HWND window; DWORD pid; wstring caption; HTHUMBNAIL live=nullptr; };
vector<View> views;
HitMap hits;
Icon icon;
HWND osdWnd = nullptr;
wstring osdGlyph, osdText;
int osdPercent = -1;
unsigned osdTint = 0;
HitMap osdHits;
ULONGLONG osdUntil = 0;
bool valid(const View& v){
    DWORD pid=0;
    return GetWindowThreadProcessId(v.window,&pid)&&v.pid==pid;
}
LRESULT CALLBACK osdProc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg)
    {
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_NCHITTEST:
        return HTTRANSPARENT;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        Surface d(h, osdHits);
        unsigned ink = osdTint ? osdTint : d.c.accent;
        d.rect(12, 12, 34, 34, blend(d.c.bg, ink, 20), 17, 0, 210);
        d.glyph(12, 12, 34, osdGlyph, 17, ink);
        d.label(56, osdPercent >= 0 ? 9 : 14, d.w - 72, 24, osdText, 13, d.c.fg, true);
        if (osdPercent >= 0)
        {
            d.rect(56, 36, d.w - 112, 6, d.line, 3, 0, 170);
            if (osdPercent > 0)
                d.rect(56, 36, std::max(4, (d.w - 112) * std::clamp(osdPercent, 0, 100) / 100), 6, ink, 3, 0, 240);
            d.label(d.w - 50, 27, 38, 22, to_wstring(std::clamp(osdPercent, 0, 100)) + L"%", 11, d.muted,
                    true, true);
        }
        return 0;
    }
    case WM_TIMER:
        if (wp == 42)
            fade(h);
        else if (wp == 61 && GetTickCount64() >= osdUntil)
            DestroyWindow(h);
        return 0;
    case WM_DESTROY:
        layerUnregister(h);
        osdWnd = nullptr;
        glassReleaseTransient(h);
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}
}
void showOsd(const wchar_t* glyph, const wstring& label, int percent, unsigned tint)
{
    if (app.testing || app.locked || app.quitting || lite())
        return;
    if (app.cfg.notch && (app.cfg.notchFeatures & NotchOsd) && primaryNotchHandle())
    {
        notchNotifyOsd(glyph, label, percent, tint);
        return;
    }
    if (app.bars.empty() ||
        std::any_of(app.bars.begin(), app.bars.end(), [](auto& b) { return b->suppressed; }))
        return;
    osdGlyph = glyph ? glyph : L"\uE946";
    osdText = label;
    osdPercent = percent;
    osdTint = tint;
    osdUntil = GetTickCount64() + 1450;
    if (!osdWnd)
    {
        registerClass(L"AuraOSD", osdProc);
        auto mon = MonitorFromPoint(cursor(), MONITOR_DEFAULTTONEAREST);
        auto a = work(mon);
        int dpi = GetDpiForWindow(app.bars.front()->h);
        int w = scale(252, dpi), ht = scale(58, dpi);
        int gap = scale(app.cfg.barHeight + app.cfg.margin + 18, dpi);
        int x = a.left + (width(a) - w) / 2;
        int y = app.cfg.edge == 1 ? a.top + gap : a.bottom - ht - gap;
        DWORD ex = WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE;
        if (glassShouldUseNoRedirection())
            ex |= WS_EX_NOREDIRECTIONBITMAP;
        osdWnd = CreateWindowExW(ex, L"AuraOSD", L"AuraOSD",
                                 WS_POPUP, x, y, w, ht, nullptr, nullptr, module(), nullptr);
        if (!osdWnd)
            return;
        layerRegister(osdWnd, LayerBand::Overlay, mon);
        layerSetState(osdWnd, true, false);
        shape(osdWnd, scale(18, dpi), 96);
        reveal(osdWnd, 96, true);
    }
    else
        redraw(osdWnd);
    SetTimer(osdWnd, 61, 150, nullptr);
}
LRESULT CALLBACK previewProc(HWND h,UINT msg,WPARAM wp,LPARAM lp){
    switch(msg){
    case WM_MOUSEACTIVATE:return MA_NOACTIVATE;
    case WM_NCHITTEST:return layerHitTest(h, lp, scale(18, GetDpiForWindow(h)), GlassShape::Rounded);
    case WM_PAINT:{
        Surface d(h,hits);
        if(views.empty()) d.label(10,0,d.w-20,d.ht,title(h),13,d.c.fg,true,true);
        else{
            int step=d.w/int(views.size()),i=0;
            for(auto& v:views){
                int x=i*step;
                hits.add(i,d.r(x,0,step,d.ht));
                bool isActive = v.window == app.active;
                bool isMin = IsIconic(v.window) != FALSE;
                d.card(x+6,6,step-12,d.ht-12,hits.hover==i?d.fill:isActive?blend(d.tile,d.c.accent,10):d.tile,16,isActive,hits.hover==i);
                if(icon)d.g.icon(d.r(x+16,16,20,20),icon.get());
                d.label(x+43,10,step-90,31,v.caption,12,d.c.fg,true);
                d.button(100+i,x+step-41,11,29,29,L"\uE711",false,true,11);
                if(isMin)d.label(x+16,42,84,18,L"Minimized",10,d.c.accent,true);
                if(!v.live)d.label(x+10,65,step-20,59,L"Switch to window",13,d.c.accent,true,true);
                ++i;
            }
        }
        return 0;
    }
    case WM_MOUSEMOVE:KillTimer(h,60);hits.track(h,lp);return 0;
    case WM_MOUSELEAVE:SetTimer(h,60,200,nullptr);return 0;
    case WM_TIMER:
        if(wp==42) fade(h);
        if(wp==60&&!inside(bounds(h),cursor()))thumbnail(nullptr,-1);
        return 0;
    case WM_LBUTTONUP:{
        int id=hits.hit({GET_X_LPARAM(lp),GET_Y_LPARAM(lp)});
        if(id>=0&&id%100<int(views.size())){
            auto v=views[id%100];
            thumbnail(nullptr,-1);
            if(valid(v)&&!app.testing){
                if(id>=100)PostMessageW(v.window,WM_CLOSE,0,0);
                else switchTo(v.window,false);
            }
        }
        return 0;
    }
    case WM_DESTROY:
        layerUnregister(h);
        for(auto& v:views) if(v.live) DwmUnregisterThumbnail(v.live);
        views.clear();icon.reset();hits={};app.tip=nullptr;
        glassReleaseTransient(h);
        return 0;
    }
    return DefWindowProcW(h,msg,wp,lp);
}
void thumbnail(Bar* b,int i){
    if(app.tip)DestroyWindow(app.tip);
    if(!b||i<0||i>=int(b->slots.size())||b->hidden||b->suppressed)return;
    auto slot=b->slots[i];
    if(slot.type==Cell::Battery){
        auto bat=queryBattery(false);
        slot.title=bat.present?(to_wstring(bat.percent)+L"%  ·  "+bat.statusLabel+(bat.timeLabel.empty()?L"":L"  ·  "+bat.timeLabel)):bat.statusLabel;
    }
    auto a = work(b->monitor), winR = bounds(b->h), capR = IsRectEmpty(&b->shown) ? winR : b->shown;
    auto px=[&](int v){return scale(v,b->dpi);};
    int step=px(248);
    if(slot.type==Cell::App&&slot.index>=0&&slot.index<int(app.groups.size())&&app.cfg.preview&&!lite()){
        auto& group=app.groups[slot.index]; icon=group.icon;
        for(auto hwnd:group.windows){
            DWORD pid=0;
            if(GetWindowThreadProcessId(hwnd,&pid))views.push_back({hwnd,pid,title(hwnd)});
            if(int(views.size())>=std::clamp((width(a)-12)/step,1,5))break;
        }
    }
    int w = views.empty() ? std::clamp(px(int(slot.title.size()) * 9 + 34), px(92), px(280))
                          : step * std::max(1, int(views.size()));
    int ht = px(views.empty() ? 36 : 184);
    if (views.empty() && slot.type == Cell::Battery)
        w = std::max(w, px(320));
    auto pt = cursor();
    int cx = b->hover >= 0 && b->hover < int(b->slots.size())
                 ? winR.left + (b->slots[b->hover].r.left + b->slots[b->hover].r.right) / 2
                 : pt.x;
    int liftGap = (app.cfg.zoom && !b->vertical && !lite()) ? px(24) : px(8);
    int x = b->vertical ? (app.cfg.edge == 2 ? capR.right + px(8) : capR.left - w - px(8)) : cx - w / 2;
    int y = b->vertical ? pt.y - ht / 2 : (app.cfg.edge == 0 ? capR.top - ht - liftGap : capR.bottom + liftGap);
    auto h=app.tip=CreateWindowExW(WS_EX_TOPMOST|WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW,L"AuraTip",slot.title.c_str(),WS_POPUP,
        std::clamp<int>(x,a.left,std::max(a.left,a.right-w)),std::clamp<int>(y,a.top,std::max(a.top,a.bottom-ht)),w,ht,nullptr,nullptr,module(),nullptr);
    if(!h){views.clear();icon.reset();return;}
    layerRegister(h, LayerBand::Preview, b->monitor);
    layerSetState(h, true, false);
    int offset=0;
    for(auto& v:views){
        SIZE size{};
        if(SUCCEEDED(DwmRegisterThumbnail(h,v.window,&v.live))){
            DWM_THUMBNAIL_PROPERTIES p{};p.dwFlags=DWM_TNP_RECTDESTINATION|DWM_TNP_VISIBLE;p.fVisible=TRUE;
            if(SUCCEEDED(DwmQueryThumbnailSourceSize(v.live,&size))&&size.cx>0&&size.cy>0){
                double f=std::min(double(step-px(32))/size.cx,double(px(120))/size.cy);
                int sw=int(f*size.cx),sh=int(f*size.cy);
                p.rcDestination=box(offset+(step-sw)/2,px(108)-sh/2,sw,sh);
            }
            if(!width(p.rcDestination)||FAILED(DwmUpdateThumbnailProperties(v.live,&p))){
                DwmUnregisterThumbnail(v.live); v.live=nullptr;
            }
        }
        offset+=step;
    }
    shape(h,px(18),100);reveal(h,100,true);
}
