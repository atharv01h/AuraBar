#include "devices.h"
#include "experience.h"
#include "hub.h"
#include <powrprof.h>
Icon albumArt();
void checkBrightness();
bool deviceNotice(HWND, WPARAM, LPARAM);
namespace
{
struct Tile
{
    const wchar_t* name;
    const wchar_t* symbol;
    const wchar_t* page;
};
constexpr Tile tiles[] = {{L"Wi-Fi", L"\uE701", L"network-wifi"},
                          {L"Bluetooth", L"\uE702", L"bluetooth"},
                          {L"Night light", L"\uE708", L"nightlight"},
                          {L"Project", L"\uEBC6", L""},
                          {L"Volume mixer", L"\uE9E9", L"apps-volume"},
                          {L"Focus", L"\uE708", L"notifications"},
                          {L"Airplane", L"\uE709", L"network-airplanemode"},
                          {L"Hotspot", L"\uE88A", L"network-mobilehotspot"},
                          {L"VPN", L"\uE705", L"network-vpn"},
                          {L"Ethernet", L"\uE839", L"network-ethernet"},
                          {L"Display", L"\uE7F4", L"display"},
                          {L"Audio devices", L"\uE995", L"sound"},
                          {L"Power mode", L"\uE945", L"powersleep"},
                          {L"Accessibility", L"\uE776", L"easeofaccess-display"},
                          {L"Alerts & DND", L"\uEA8F", L"notifications"},
                          {L"Screenshot", L"\uE722", L""},
                          {L"Record screen", L"\uE714", L""},
                          {L"Cast", L"\uEC15", L""},
                          {L"Nearby share", L"\uE72D", L"crossdevice"},
                          {L"Battery saver", L"\uEBA4", L"batterysaver"},
                          {L"Microphone", L"\uE720", L"privacy-microphone"},
                          {L"System tray", L"\uE74A", L""},
                          {L"Task View", L"\uE7C4", L""},
                          {L"Desktop", L"\uE770", L""},
                          {L"Settings", L"\uE713", L""},
                          {L"Windows panel", L"\uE713", L""},
                          {L"Notifications", L"\uE7F4", L""},
                          {L"Windows Start", L"\uE80F", L""},
                          {L"Device list", L"\uE772", L"connecteddevices"},
                          {L"Battery use", L"\uE945", L"batterysaver-usagedetails"},
{L"Clipboard",L"\uE77F",L""},{L"AuraHealth",L"\uE9D9",L""},{L"AuraShield",L"\uEA18",L""},{L"AuraPocket",L"\uE8B7",L""},{L"AuraResume",L"\uE80A",L""}};
int detailFor(int);
void page(const wchar_t* target)
{
    if (app.fly)
        DestroyWindow(app.fly);
    openItem(app.main, Item(L"Settings", L"ms-settings:" + wstring(target), L"Settings", Kind::Setting));
}
void tileAction(int n)
{
    if (n < 0 || n >= int(std::size(tiles)))
        return;
    if(detailFor(n)>=0)return showDetail(detailFor(n));
    if(n==6){toggleAirplane(app.fly);redraw(app.fly);return;}
    if(n==19){
        auto b=queryBattery(false);
        if(!b.present)return warn(app.fly,L"No battery detected.");
        if(b.acOnline)return showDetail(Power);
        if(!setBatterySaver(!b.saver)&&!app.testing)page(L"batterysaver");
        for(auto& bar:app.bars)redraw(bar->h);
        redraw(app.fly);return;
    }
    if(n==2){return showDetail(Display);}
    if(app.fly)DestroyWindow(app.fly);
    if(app.testing)return;
    if(n>=31){hub::open(n==31?hub::Health:n==32?hub::Shield:n==33?hub::Pocket:hub::Resume);return;}
    if(n==30)return keys(VK_LWIN,'V');
    switch (n)
    {
    case 3:
        keys(VK_LWIN, 'P');
        break;
    case 15:
        playCue(ShotTone);
        systemShortcut('S');
        break;
    case 16:
        systemShortcut('R');
        break;
    case 17:
        keys(VK_LWIN, 'K');
        break;
    case 21:
        keys(VK_LWIN, 'B');
        break;
    case 22:
        keys(VK_LWIN, VK_TAB);
        break;
    case 23:
        keys(VK_LWIN, 'D');
        break;
    case 25:
        keys(VK_LWIN, 'A');
        break;
    case 26:
        keys(VK_LWIN, 'N');
        break;
    case 27:
        keys(VK_CONTROL, VK_ESCAPE);
        break;
    default:
        page(tiles[n].page);
    }
}
int mode = 0, month = 0, press = -1, brightnessDraft = -1;
bool editing = false;
HitMap map;
wstring notice;

void saveOrder(vector<int> next)
{
    auto prev = app.cfg.tiles;
    app.cfg.tiles = std::move(next);
    if (!app.studio && !app.testing && !saveSettings(config(), app.cfg))
    {
        app.cfg.tiles = prev;
        warn(app.fly, L"Unable to save tile order.");
    }
    redraw(app.fly);
}
void choices()
{
    Menu m;
    for (size_t i = 0; i < std::size(tiles); i++)
    {
        bool present = std::find(app.cfg.tiles.begin(), app.cfg.tiles.end(), int(i)) != app.cfg.tiles.end();
        m.add(UINT(i) + 1, safeMenu(tiles[i].name), editing && present);
    }
    vector<Item> shortcuts;
    if (!editing)
    {
        for (auto& group : app.groups)
            if (pinned(group.item.id))
            {
                shortcuts.push_back(group.item);
                if (shortcuts.size() == 1)
                    m.sep();
                m.add(UINT(100 + shortcuts.size()), safeMenu(group.item.name));
            }
    }
    app.menu = true;
    int n = m.show(app.fly) - 1;
    app.menu = false;
    if (n < 0)
        return;
    if (!editing)
    {
        if (n >= 100 && n - 100 < int(shortcuts.size()))
        {
            if (app.fly)
                DestroyWindow(app.fly);
            openItem(app.main, shortcuts[n - 100]);
        }
        else
            tileAction(n);
        return;
    }
    auto next = app.cfg.tiles;
    if (std::find(next.begin(), next.end(), n) != next.end())
    {
        if (next.size() == 1)
            return;
        std::erase(next, n);
    }
    else if (next.size() < 9)
        next.push_back(n);
    else
        return warn(app.fly, L"Remove a tile before adding another. Up to nine tiles fit.");
    saveOrder(std::move(next));
}
int stride(){return app.cfg.dense?66:80;}
int centerHeight(){return 366+stride()*((int(app.cfg.tiles.size())+2)/3);}
int detailFor(int n){
    switch(n){
    case 0:return Wifi;case 1:return Bluetooth;case 4:case 11:case 20:return Mixer;
    case 5:return Focus;case 10:return Display;case 12:return Power;case 14:return Inbox;
    default:return -1;}
}
void levelBar(Surface& d,int id,int y,int value,const wchar_t* icon,unsigned ink){
    int w=d.w;
    if(value<0){
        d.label(37,y,w-74,41,id==20?L"Audio endpoint unavailable":L"Display brightness unavailable",13,d.muted);
        return;
    }
    int len=w-155,n=MulDiv(len,value,100);
    d.hit.add(id+10,d.r(23,y,46,44));
    d.glyph(25,y,44,icon,18,d.hit.hover==id+10?ink:d.c.fg);
    d.hit.add(id,d.r(71,y,len+12,44));
    d.rect(77,y+17,len,10,d.line,5);
    d.rect(77,y+17,n,10,ink,5);
    d.rect(68+n,y+13,18,18,d.c.fg,9);
    d.label(w-72,y,51,44,to_wstring(value)+L"%",12,d.c.fg,true,true);
}
void paintCenter(Surface& d){
    auto c=d.c;
    auto s=devices();
    int w=d.w;
    d.label(22,13,w-181,35,editing?L"Edit controls":L"Control Center",22,c.fg,true);
    d.label(23,46,w-50,21,editing?L"Drag to reorder. Select a tile to remove it.":s.link+(s.signal<0?L"":L"    ·    "+to_wstring(s.signal)+L"/5 signal"),12,d.muted);
    d.button(nav+Inbox,w-150,20,38,34,L"\uEA8F",unread()>0,true,16);
    d.button(1,w-104,20,38,34,L"\uE70F",editing,true,15);
    d.button(nav+Chimes,w-58,20,38,34,L"\uE8D6",false,true,16);
    int span=(w-33)/3,step=stride(),count=int(app.cfg.tiles.size());
    bool air=airplaneModeActive();
    auto bat=queryBattery(false);
    auto nl=nightLightState();
    for(int i=0;i<count;i++){
        int id=app.cfg.tiles[i]; auto t=tiles[id];
        int x=19+i%3*span,y=78+i/3*step,code=100+i;
        auto color=d.tone(id==0?0:id==1?1:id==5?2:id==10?3:id==14?4:id%5);
        bool active=id==0?s.radio==L"On":id==1?s.bluetooth==L"On":id==5?focused():id==14?unread()!=0:id==6?air:id==19?bat.saver:id==2?(nl.value_or(false)):id==4?!s.muted:id==20?!s.micMuted:false;
        auto fill=blend(d.tile,color,(active?22:3)+(d.hit.hover==code?9:0));
        d.hit.add(code,d.r(x,y,span-8,step-9));
        d.card(x,y,span-8,step-9,fill,17);
        int cy=app.cfg.dense?3:8;
        d.rect(x+10,y+cy,30,30,active?color:blend(fill,color,14),15);
        d.glyph(x+10,y+cy,30,t.symbol,16,active?c.bg:color);
        if(!editing&&!app.cfg.dense){
            wstring state=id==0?s.radio:id==1?s.bluetooth:id==5?(active?L"On":L"Off"):id==14?to_wstring(unread()):id==6?(air?L"On":L"Off"):id==19?(bat.saver?L"On":L"Off"):id==2?(nl?(nl.value()?L"On":L"Off"):L""):id==4?(s.volume>=0?to_wstring(s.volume)+L"%":L""):id==20?(s.micAvailable?(s.micMuted?L"Muted":L"Live"):L""):L"";
            d.label(x+46,y+cy,span-89,30,state,11,color,true);
        }
        d.glyph(x+span-40,y+cy+1,26,editing?L"\uE738":(detailFor(id)>=0||id>=31||id==2||id==6||id==19)?L"\uE76C":L"\uE8A7",11,d.muted);
        d.label(x+12,y+step-(app.cfg.dense?35:39),span-26,24,t.name,13,c.fg,true);
    }
    int y=78+((count+2)/3)*step;
    d.button(3,20,y,(w-48)/2,33,editing?L"Add tiles":L"All controls   ›");
    d.button(editing?33:nav+Mixer,(w+8)/2,y,(w-48)/2,33,editing?(app.cfg.dense?L"Roomy tiles":L"Compact tiles"):L"Sound & input   ›");
    y+=44;
    d.card(20,y,w-40,101,d.tile,20);
    levelBar(d,20,y+5,s.volume,s.muted?L"\uE74F":L"\uE995",d.tone(1));
    levelBar(d,21,y+51,brightnessDraft<0?s.brightness:brightnessDraft,L"\uE706",d.tone(3));
    y+=111;
    d.card(20,y,w-40,73,blend(d.tile,d.tone(2),6),18);
    if(auto art=albumArt()){
        d.keep.push_back(art);d.g.icon(d.r(32,y+12,48,48),art.get());
    }else{
        d.rect(33,y+13,46,46,blend(d.tile,d.tone(2),18),15);
        d.glyph(33,y+13,46,L"\uE8D6",21,d.tone(2));
    }
    d.label(91,y+10,w-252,25,s.title.empty()?L"Media":s.title,14,c.fg,true);
    d.label(91,y+34,w-252,22,s.artist.empty()?(s.title.empty()?L"No active track":L"System session"):s.artist,12,d.muted);
    if(s.progress>=0)d.rect(91,y+60,(w-255)*s.progress/100,3,d.tone(2),2);
    d.button(7,w-153,y+18,37,37,L"\uE892",false,true,15);
    d.button(8,w-112,y+17,40,40,s.playing?L"\uE769":L"\uE768",true,true,16);
    d.button(9,w-68,y+18,37,37,L"\uE893",false,true,15);
    y+=86;
    d.button(4,20,y,143,33,batteryText(),false,false,12);
    if(s.micAvailable)d.button(6,171,y,w-287,33,s.micMuted?L"Unmute mic":L"Mute mic",s.micMuted,false,12);
    d.button(2,w-108,y,39,33,L"\uE713",false,true,15);
    d.button(5,w-61,y,41,33,L"\uE7E8",false,true,15);
}
void paintDetail(Surface& d){
    int w=d.w;
    const wchar_t* headings[]={L"",L"",L"",L"Wi-Fi",L"Bluetooth",L"Sound & input",L"Display",L"Power",L"Focus",L"Notifications",L"Sound themes",L"Clock tools",L"Notifications"};
    d.button(nav,20,20,37,37,L"\uE72B",false,true,16);
    d.label(70,15,w-138,46,headings[mode],21,d.c.fg,true);
    d.button(39,w-56,20,36,36,L"\uE711",false,true,13);
    if(mode==Wifi||mode==Bluetooth)wirelessPaint(d,mode);
    else if(mode==Mixer)soundPaint(d);
    else if(mode==Display){
        auto s=devices();
        bool winLight=isWindowsLight();
        auto nl=nightLightState();
        d.card(20,82,w-40,112,d.tile);
        d.label(35,94,w-70,35,L"Display brightness",17,d.c.fg,true);
        levelBar(d,21,134,brightnessDraft<0?s.brightness:brightnessDraft,L"\uE706",d.tone(3));
        d.label(24,210,w-48,28,L"Appearance (Windows & AuraBar)",14,d.muted,true);
        d.button(42,20,244,(w-48)/2,48,L"Light mode",winLight&&app.cfg.syncTheme,false,13);
        d.button(43,(w+8)/2,244,(w-48)/2,48,L"Dark mode",!winLight&&app.cfg.syncTheme,false,13);
        d.button(82,20,302,(w-48)/2,42,L"Frosted Light",app.cfg.theme==12&&!app.cfg.syncTheme,false,12);
        d.button(83,(w+8)/2,302,(w-48)/2,42,L"Moonstone Dark",app.cfg.theme==0&&!app.cfg.syncTheme,false,12);
        d.label(24,358,w-48,28,L"Windows display controls",14,d.muted,true);
        d.button(24,20,394,w-40,52,L"Resolution, orientation & screens   ↗");
        wstring nlText=nl?(nl.value()?L"Night light: On  (Windows  ↗)":L"Night light: Off  (Windows  ↗)"):L"Night light   ↗";
        d.button(44,20,458,w-40,52,nlText,nl.value_or(false));
    }
    else if(mode==Power){
        auto b=queryBattery(false);
        bool light=d.c.fg<0x808080;
        unsigned chgCol=light?0x1ea34a:0x34c759,critCol=light?0xd93025:0xff453a,warnCol=light?0xd97706:0xff9f0a;
        unsigned ink=!b.present?d.c.accent:b.charging?chgCol:b.critical?critCol:(b.low||b.saver)?warnCol:d.tone(0);
        d.card(20,76,w-40,142,d.tile,20);
        // Vector battery hero icon in popover header
        int bx=36,by=98;
        if(b.present){
            d.rect(bx,by,38,20,b.charging?blend(d.c.bg,ink,20):d.line,5);
            d.rect(bx,by,38,20,ink,5,1);
            d.rect(bx+39,by+6,3,8,ink,1);
            if(b.percent>0)d.rect(bx+3,by+3,std::max(3,32*b.percent/100),14,ink,3);
            if(b.charging){
                POINT halo[6]={{bx+20,by+1},{bx+13,by+11},{bx+18,by+11},{bx+17,by+19},{bx+24,by+9},{bx+19,by+9}};
                POINT bolt[6]={{bx+20,by+2},{bx+14,by+11},{bx+19,by+11},{bx+18,by+18},{bx+23,by+9},{bx+18,by+9}};
                d.polygon(halo,6,d.c.bg,220);d.polygon(bolt,6,light?0x052e16:0xffffff);
            }
        }else d.glyph(34,90,42,L"\uE83E",24,ink);
        wstring head=b.present?(to_wstring(b.percent)+L"%  ·  "+b.statusLabel):b.statusLabel;
        d.label(86,91,w-120,30,head,18,d.c.fg,true);
        wstring sub=b.timeLabel;
        if(b.rateMw!=0){
            double watts=abs(b.rateMw)/1000.0;
            wchar_t wb[32]{};swprintf_s(wb,L"  ·  %c%.1f W",b.rateMw>0?L'+':L'-',watts);
            sub+=wb;
        }
        d.label(86,120,w-120,24,sub,13,b.charging?ink:d.muted,b.charging);
        if(b.present){
            d.rect(36,154,w-72,8,d.line,4);
            d.rect(36,154,std::max(4,(w-72)*b.percent/100),8,ink,4);
        }
        wstring health=b.present?(b.healthPercent>0?L"Health "+to_wstring(b.healthPercent)+L"% ("+to_wstring(b.fullMwh/1000)+L"."+to_wstring((b.fullMwh%1000)/100)+L" / "+to_wstring(b.designedMwh/1000)+L"."+to_wstring((b.designedMwh%1000)/100)+L" Wh)"+(b.cycleCount>0?L" · "+to_wstring(b.cycleCount)+L" cycles":L""):L"Battery health not reported by hardware"):L"Powered directly from AC outlet";
        d.label(36,174,w-72,26,health,12,d.muted);

        // Energy Saver + Power Mode section
        d.label(24,228,150,26,L"Power mode",13,d.muted,true);
        if(b.overlaySupported&&b.balancedPlanActive){
            const wchar_t* modes[]={L"Efficiency",L"Balanced",L"Performance"};
            int span=(w-34)/3;
            for(int i=0;i<3;i++)d.button(64+i,20+i*span,256,span-6,36,modes[i],b.powerMode==i,false,12);
        }else{
            d.button(55,20,256,w-40,36,L"Plan: "+(b.planName.empty()?L"Windows default":b.planName)+L"   ›");
        }
        d.button(67,20,304,(w-48)/2,40,b.saver?L"Energy saver: On":L"Energy saver: Off",b.saver,false,12);
        d.button(55,(w+8)/2,304,(w-48)/2,40,L"Power plans   ›",false,false,12);
        d.button(57,20,354,(w-48)/2,38,L"Battery settings   ↗",false,false,12);
        d.button(56,(w+8)/2,354,(w-48)/2,38,L"Usage & details   ↗",false,false,12);
        for(int i=0;i<4;i++)d.button(60+i,20+i%2*(w-32)/2,411+i/2*60,(w-48)/2,50,i==0?L"Lock":i==1?L"Sleep":i==2?L"Restart":L"Shut down");
    }
    else activityPaint(d,mode);
}
void powerPlans(HWND h){
    if(app.testing)return;
    GUID* active=nullptr;
    if(PowerGetActiveScheme(nullptr,&active)!=ERROR_SUCCESS)return warn(h,L"Windows power plans unavailable.");
    Menu m;vector<GUID> plans;
    for(DWORD i=0;i<32;i++){
        GUID id{};DWORD size=sizeof id;
        if(PowerEnumerate(nullptr,nullptr,nullptr,ACCESS_SCHEME,i,reinterpret_cast<BYTE*>(&id),&size))break;
        wchar_t name[256]{};size=sizeof name;
        if(!PowerReadFriendlyName(nullptr,&id,nullptr,nullptr,reinterpret_cast<BYTE*>(name),&size)){
            plans.push_back(id);m.add(UINT(plans.size()),safeMenu(name),IsEqualGUID(*active,id));
        }
    }
    LocalFree(active);
    if(plans.empty())return warn(h,L"No accessible power plans.");
    app.menu=true;int n=m.show(h);app.menu=false;
    if(n>0&&n<=int(plans.size())&&confirm(h,L"Activate the selected Windows power plan?")&&PowerSetActiveScheme(nullptr,&plans[n-1]))
        warn(h,L"Windows declined the power plan change.");
}
void paintIsland(Surface& d)
{
    auto c = d.c;
    auto s = devices();
    d.rect(18, 18, 58, 58, d.fill, c.curve);
    if (auto art = albumArt())
    {
        d.keep.push_back(art);
        d.g.icon(d.r(18, 18, 58, 58), art.get());
    }
    else
        d.glyph(19, 19, 56, L"\uE8D6", 27, c.accent);
    d.label(90, 16, d.w - 112, 32,
            !notice.empty()   ? notice
            : s.title.empty() ? L"Media controls"
                              : s.title,
            18, c.fg, true);
    d.label(90, 46, d.w - 112, 24,
            !notice.empty()    ? (notice == L"Network changed" ? s.link : batteryText())
            : s.artist.empty() ? (s.title.empty() ? L"No track information" : L"System media session")
                               : s.artist,
            13, d.muted);
    d.button(7, 21, 95, 50, 40, L"\uE892", false, true, 17);
    d.button(8, 78, 95, 50, 40, s.playing ? L"\uE769" : L"\uE768", true, true, 17);
    d.button(9, 135, 95, 50, 40, L"\uE893", false, true, 17);
    d.button(4, 204, 95, d.w - 225, 40, batteryText());
    MEMORYSTATUSEX memory{sizeof memory};
    if (GlobalMemoryStatusEx(&memory))
        d.label(24, 143, d.w - 48, 28,
                L"RAM   " + to_wstring(memory.dwMemoryLoad) + L"%      ·      " + s.link, 12, d.muted, true);
}
void resizeCenter(HWND h, int kind, bool initial)
{
    auto r = work(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST));
    int dpi = GetDpiForWindow(h);
    int w = scale(kind == 1 ? 402 : kind == 2 ? 378 : app.cfg.centerWidth, dpi);
    int ht = scale(kind == 1 ? 484 : kind == 2 ? 184 : kind==Home ? centerHeight():558, dpi);
    int gap = scale(app.cfg.barHeight + app.cfg.margin + 10, dpi);
    int x = kind == 2 ? r.left + (width(r) - w) / 2 : r.right - w - scale(16, dpi);
    int y = app.cfg.edge == 1 ? r.top + gap : r.bottom - ht - gap;
    if (app.cfg.edge == 2)
        x = r.left + gap;
    if (app.cfg.edge == 3)
        x = r.right - w - gap;
    SetWindowPos(h, HWND_TOPMOST, std::max<int>(r.left, x), std::max<int>(r.top, y), w, ht, SWP_NOACTIVATE);
    shape(h, scale(kind == 2 ? 32 : 22, dpi),lite()?100:98);
    if (initial)
        reveal(h,lite()?100:98,!notice.empty());
}
void action(HWND h, int id, int old)
{
    if (id < 0)
        return;
    if(id>=1500)return activityAction(h,mode,id);
    if(id>=1100)return wirelessAction(h,mode,id);
    if(id>=1000){
        if(!sessionLevel(id-1000,-1)&&!app.testing)warn(h,L"This audio session is no longer available.");
        redraw(h);return;
    }
    if(id>=900)return;
    if(id>=400)return activityAction(h,mode,id);
    if(id>=nav)return showDetail(id-nav);
    if(id>=60&&id<=63){
        if(app.testing)return;
        DestroyWindow(h);
        const wchar_t* names[]={L"Lock",L"Sleep",L"Restart",L"Shut down"};
        const wchar_t* ops[]={L"lock",L"sleep",L"restart",L"off"};
        return openItem(app.main,Item(names[id-60],ops[id-60],L"Power",Kind::Action));
    }
    if (id >= 100)
    {
        int i = id % 100;
        if (i >= int(app.cfg.tiles.size()))
            return;
        auto next = app.cfg.tiles;
        int n = next[i];
        if (editing)
        {
            if (old < 100 || old >= 100 + int(next.size()))
                return;
            if (old == id)
            {
                if (next.size() > 1)
                    next.erase(next.begin() + i);
            }
            else
                std::swap(next[old - 100], next[i]);
            saveOrder(std::move(next));
            resizeCenter(h, 0, false);
            return;
        }
        tileAction(n);
        return;
    }
    switch (id)
    {
    case 1:
        editing = !editing;
        redraw(h);
        break;
    case 2:
        page(L"");
        break;
    case 3:
        choices();
        if (app.fly&&mode==Home)resizeCenter(h,0,false);
        break;
    case 4:case 5:return showDetail(Power);
    case 33:saveChoice(&Settings::dense,!app.cfg.dense);resizeCenter(h,Home,false);break;
    case 39:DestroyWindow(h);return;
    case 40:return page(L"network-wifi");
    case 41:return page(L"bluetooth");
    case 42:case 43:
        setWindowsLight(id==42);
        redraw(h);
        for(auto& b:app.bars)redraw(b->h);break;
    case 82:case 83:
        saveChoice(&Settings::syncTheme,0);saveChoice(&Settings::theme,id==82?12:0);
        for(auto& b:app.bars)redraw(b->h);break;
    case 85:case 86:case 87:
        mixerUpdate(id-85);redraw(h);break;
    case 44:return page(L"nightlight");
    case 46:return page(L"sound");
    case 47:mixerUpdate();break;
    case 48:case 49:mixerScroll(id==48?-1:1);break;
    case 55:return powerPlans(h);
    case 56:return page(L"batterysaver-usagedetails");
    case 57:return page(L"powersleep");
    case 64:case 65:case 66:
        if(!setPowerOverlayMode(id-64)&&!app.testing)warn(h,L"Windows power mode requires the Balanced power plan.");
        redraw(h);return;
    case 67:{
        auto b=queryBattery(false);
        if(!b.present)return warn(h,L"No battery detected on this system.");
        if(b.acOnline)return warn(h,L"Windows only activates Energy Saver while running on battery. Opening settings if you want to adjust charging limits.");
        if(!setBatterySaver(!b.saver)&&!app.testing)page(L"batterysaver");
        for(auto& bar:app.bars)redraw(bar->h);
        redraw(h);return;
    }
    case 6:
    case 30:
        if (!setAudio(-1, id == 6))
            page(L"sound");
        else
        {
            pollAudio();
            redraw(h);
        }
        break;
    case 7:
    case 8:
    case 9:
        mediaCommand(id == 7 ? -1 : id == 8 ? 0 : 1);
        break;
    case 23:
        if(!app.testing){DestroyWindow(h);INPUT in[6]{};WORD codes[]={VK_LWIN,VK_CONTROL,'V','V',VK_CONTROL,VK_LWIN};for(int n=0;n<6;n++){in[n].type=INPUT_KEYBOARD;in[n].ki.wVk=codes[n];in[n].ki.dwFlags=(n>=3?KEYEVENTF_KEYUP:0)|(codes[n]==VK_LWIN?KEYEVENTF_EXTENDEDKEY:0);}SendInput(6,in,sizeof(INPUT));}
        break;
    case 31:if(mode!=Display)return showDetail(Display);checkBrightness();redraw(h);break;
    case 24:
        page(L"display");
        break;
    case 51:
    case 52:
    case 53:
        if(motionEnabled())reveal(h,98);
        month = id == 53 ? 0 : std::clamp(month + (id == 51 ? -1 : 1), -1200, 1200);
        redraw(h);
        break;
    case 54:
        tileAction(26);
        break;
    }
}
bool isSlider(int p){return p==20||p==21||p==22||(p>=900&&p<964);}
void slider(HWND h, int x, bool commit)
{
    auto w = MulDiv(width(client(h)), 96, GetDpiForWindow(h));
    if(app.testing)return;
    int value=std::clamp(MulDiv(MulDiv(x,96,GetDpiForWindow(h))-(mode==Mixer?191:77),100,w-(mode==Mixer?260:155)),0,100);
    if(press>=900){
        if(!sessionLevel(press-900,value)&&commit)warn(h,L"Session unavailable.");
    }
    else if(press==20||press==22){
        if (!setAudio(value,press==22) && commit)
            warn(h, L"Audio endpoint unavailable.");
        pollAudio();
    }
    else
    {
        brightnessDraft = std::max(1, value);
        if (commit)
        {
            if (!setLight(brightnessDraft))
                warn(h, L"Windows could not change brightness. Use Display settings.");
            brightnessDraft = -1;
            checkBrightness();
        }
    }
    redraw(h);
}
LRESULT CALLBACK flyProc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    POINT p{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
    switch (msg)
    {
    case WM_PAINT: {
        Surface d(h, map);
        if (mode == 1)
            calendarPaint(d, month);
        else if (mode == 2)
            paintIsland(d);
        else if(mode>=Wifi)paintDetail(d);
        else paintCenter(d);
        d.rect(1, 1, d.w - 2, d.ht - 2, d.line, mode == 2 ? 32 : 22, 1);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_APP + 91:
        editing = true;
        redraw(h);
        return 0;
    case WM_APP + 87:
        deviceNotice(h, wp, lp);
        return 0;
    case WM_APP + 88:
        if(mode==Home||mode==Island||mode==Wifi||mode==Bluetooth||mode==Display||mode==Mixer)readDevices(h,mode==Island);

        return 0;
    case WM_APP + 94:
        pollAudio();
        redraw(h);
        return 0;
    case WM_TIMER:
        if (wp == 42)
            fade(h);
        else if(wp==5){
        if(mode==Mixer)pollAudio();
        redraw(h);
        }
        else if (wp == 6 && (!notice.empty() || !inside(bounds(h), cursor())))
            DestroyWindow(h);
        return 0;
    case WM_POWERBROADCAST:
        queryBattery(mode==Power);
        redraw(h);
        return TRUE;
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE)
            DestroyWindow(h);
        else if (mode == 1 && (wp == VK_LEFT || wp == VK_RIGHT))
            action(h, wp == VK_LEFT ? 51 : 52, -1);
        return 0;
    case WM_MOUSEWHEEL:{
        int delta=GET_WHEEL_DELTA_WPARAM(wp)<0?1:-1;
        if(mode==Wifi||mode==Bluetooth)wirelessScroll(delta);
        if(mode==Mixer)mixerScroll(delta);
        if(mode==Inbox)activityScroll(delta);
        return 0;
    }
    case WM_MOUSELEAVE:
    case WM_MOUSEMOVE:
        map.track(h, lp, msg == WM_MOUSELEAVE);
        if (msg == WM_MOUSEMOVE && (wp & MK_LBUTTON) && (isSlider(press)))
            slider(h, p.x, false);
        return 0;
    case WM_LBUTTONDOWN:
        press = map.hit(p);
        SetCapture(h);
        return 0;
    case WM_LBUTTONUP: {
        int id = map.hit(p);
        int old = press;
        if (isSlider(press))
            slider(h, p.x, true);
        ReleaseCapture();
        press = -1;
        if (!isSlider(old)&&(old == id || editing))
            action(h, id, old);
        return 0;
    }
    case WM_CAPTURECHANGED:
        press = -1;
        brightnessDraft = -1;
        return 0;
    case WM_ACTIVATE:
        if (LOWORD(wp) == WA_INACTIVE && !app.menu && !app.testing && IsWindowEnabled(h) && HIWORD(wp) == 0)
            PostMessageW(h, WM_CLOSE, 0, 0);
        return 0;
    case WM_DESTROY:
        if(mode==Home)playCue(Closed);
        wirelessClose();mixerClose();closeDevices();
        notice.clear();
        app.fly = nullptr;
        map = HitMap{};
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}
} // namespace
void saveChoice(int Settings::*field,int value){
    int old=app.cfg.*field;
    app.cfg.*field=value;
    if(!app.testing&&!app.studio&&!saveSettings(config(),app.cfg)){
        app.cfg.*field=old;warn(app.fly,L"Could not save preferences.");
    }
    redraw(app.fly);
}
void showDetail(int kind){
    if(kind<0||kind>Rules)return;
    if(!app.fly){openFly(kind);return;}
    if(mode==kind)return;
    auto h=app.fly;
    wirelessClose();mixerClose();
    if(mode==Island||mode==Calendar||mode>=Power)closeDevices();
    mode=kind;editing=false;press=-1;map={};
    KillTimer(h,5);KillTimer(h,6);
    if(kind==Wifi||kind==Bluetooth)wirelessOpen(h,kind);
    if(kind==Mixer)mixerUpdate();
    if(kind==Power)queryBattery(true);
    if(kind==Inbox){refreshNotifications(true);clearBanners();for(auto& b:app.bars)redraw(b->h);}
    if(kind==Calendar||kind==Focus||kind==Clocks||kind==Mixer)SetTimer(h,5,kind==Calendar&&!app.cfg.seconds?60000:1000,nullptr);
    if(kind==Home||kind==Wifi||kind==Bluetooth||kind==Display||kind==Mixer){
        closeDevices();
        PostMessageW(h,WM_APP+88,0,0);
    }else closeDevices();
    resizeCenter(h,kind,true);redraw(h);
}
void openFly(int kind)
{
    if (app.fly)
    {
        bool same = kind == mode;
        DestroyWindow(app.fly);
        if (same)
            return;
    }
    if (app.panel)
        DestroyWindow(app.panel);
    registerClass(L"AuraFly", flyProc);
    mode = kind;
    month = 0;
    editing = false;
    press = -1;
    auto p = cursor();
    auto h = app.fly = CreateWindowExW(
        WS_EX_TOPMOST | WS_EX_TOOLWINDOW | (notice.empty() ? 0 : WS_EX_NOACTIVATE), L"AuraFly",
        kind == 1   ? L"Calendar"
        : kind == 2 ? L"Aura Island"
                    : L"Aura Control Center",
        WS_POPUP, p.x, p.y, 1, 1, nullptr, nullptr, module(), nullptr);
    if (!h)
        return;
    if(kind>=Wifi){mode=Calendar;showDetail(kind);return;}
    resizeCenter(h,kind,true);
    if(kind==Home)playCue(Opened);
    if (kind != 1)
        PostMessageW(h, WM_APP + 88, 0, 0);
    else
        SetTimer(h, 5, app.cfg.seconds ? 1000 : 60000, nullptr);
    if (kind == 2)
        SetTimer(h, 6, notice.empty() ? 7500 : 3500, nullptr);
}
void islandNotice(const wchar_t* title)
{
    if (!app.cfg.island || app.locked || app.quitting || app.fly || app.studio || app.menu || app.panel ||
        app.bars.empty() ||
        std::any_of(app.bars.begin(), app.bars.end(), [](auto& b) { return b->suppressed; }))
        return;
    notice = title;
    openFly(2);
    if (!app.fly)
        notice.clear();
}
void quick(HWND, bool clock)
{
    openFly(clock ? 1 : 0);
}
void systemShortcut(WORD key)
{
    INPUT in[6]{};
    WORD codes[] = {VK_LWIN, VK_SHIFT, key, key, VK_SHIFT, VK_LWIN};
    for (int n = 0; n < 6; n++)
    {
        in[n].type = INPUT_KEYBOARD;
        in[n].ki.wVk = codes[n];
        in[n].ki.dwFlags = (n >= 3 ? KEYEVENTF_KEYUP : 0) | (codes[n] == VK_LWIN ? KEYEVENTF_EXTENDEDKEY : 0);
    }
    SendInput(6, in, sizeof(INPUT));
}
