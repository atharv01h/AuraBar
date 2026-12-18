#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <ras.h>
#include "experience.h"
#include "devices.h"
#include "telemetry.h"
#include <wlanapi.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Devices.Enumeration.h>
#include <winrt/Windows.Devices.Bluetooth.h>
#include <winrt/Windows.Storage.Streams.h>
#include <winrt/Windows.Networking.Connectivity.h>
#include <winrt/Windows.Networking.NetworkOperators.h>
namespace {
using namespace winrt::Windows::Devices::Enumeration;
using namespace winrt::Windows::Devices::Bluetooth;
struct Entry{
    wstring name,desc;
    bool connected=false,saved=false;
    WLAN_AVAILABLE_NETWORK wifi{};
    DeviceInformation device{nullptr};
    wstring glyph=L"\uE701";
};
vector<Entry> rows;
vector<DeviceInformation> btCache;
DeviceWatcher btWatch{nullptr}, bleWatch{nullptr};
DeviceWatcher::Added_revoker btAdd, bleAdd;
DeviceWatcher::Updated_revoker btUpd, bleUpd;
DeviceWatcher::Removed_revoker btRem, bleRem;
DeviceWatcher::EnumerationCompleted_revoker btDone, bleDone;
int watchPending = 0;
int rowOffset=0;
unsigned generation=0;
GUID adapter{};
bool nearby=false,busy=false,automatic=false;
wstring scanState;
void stopWatchers(){
    btAdd.revoke();btUpd.revoke();btRem.revoke();btDone.revoke();
    bleAdd.revoke();bleUpd.revoke();bleRem.revoke();bleDone.revoke();
    try{if(btWatch&&(btWatch.Status()==DeviceWatcherStatus::Started||btWatch.Status()==DeviceWatcherStatus::EnumerationCompleted))btWatch.Stop();}catch(...){}
    try{if(bleWatch&&(bleWatch.Status()==DeviceWatcherStatus::Started||bleWatch.Status()==DeviceWatcherStatus::EnumerationCompleted))bleWatch.Stop();}catch(...){}
    btWatch=nullptr;bleWatch=nullptr;btCache.clear();watchPending=0;
}
struct Client {
    HANDLE h=nullptr;
    Client(){DWORD version=0;WlanOpenHandle(2,nullptr,&version,&h);}
    ~Client(){if(h)WlanCloseHandle(h,nullptr);}
};
wstring ssid(const DOT11_SSID& s){
    wchar_t v[40]{};
    int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,reinterpret_cast<const char*>(s.ucSSID),int(s.uSSIDLength),v,39);
    wstring name(v,std::max(0,n));
    if(name.empty())return L"Hidden or non-UTF8 network";
    for(auto& c:name)if(c<32||(c>=0x202a&&c<=0x202e))c=0xfffd;
    return name;
}
DWORD availableNetworks(vector<Entry>& list,GUID& target,bool scan){
    Client client;
    if(!client.h)return ERROR_SERVICE_NOT_ACTIVE;
    WLAN_INTERFACE_INFO_LIST* interfaces=nullptr;
    auto rc=WlanEnumInterfaces(client.h,nullptr,&interfaces);
    if(rc)return rc;
    if(!interfaces->dwNumberOfItems){WlanFreeMemory(interfaces);return ERROR_NOT_FOUND;}
    target=interfaces->InterfaceInfo[0].InterfaceGuid;
    for(unsigned i=0;i<interfaces->dwNumberOfItems;i++)if(interfaces->InterfaceInfo[i].isState==wlan_interface_state_connected)
        target=interfaces->InterfaceInfo[i].InterfaceGuid;
    WlanFreeMemory(interfaces);
    if(scan){
        rc=WlanScan(client.h,&target,nullptr,nullptr,nullptr);
        if(rc)return rc;
        Sleep(3400);
    }
    WLAN_AVAILABLE_NETWORK_LIST* data=nullptr;
    rc=WlanGetAvailableNetworkList(client.h,&target,0,nullptr,&data);
    if(rc)return rc;
    for(DWORD i=0;i<data->dwNumberOfItems&&list.size()<100;i++){
        auto& n=data->Network[i];
        if(n.dot11Ssid.uSSIDLength>32||n.dot11BssType!=dot11_BSS_type_infrastructure)continue;
        Entry a;
        a.name=ssid(n.dot11Ssid);
        a.wifi=n;
        a.saved=(n.dwFlags&WLAN_AVAILABLE_NETWORK_HAS_PROFILE)&&*n.strProfileName;
        a.connected=(n.dwFlags&WLAN_AVAILABLE_NETWORK_CONNECTED)!=0;
        a.desc=to_wstring(n.wlanSignalQuality)+L"%   ·   "+(n.bSecurityEnabled?L"Secured":L"Open");
        if(a.connected)a.desc+=L"   ·   Connected";
        else if(a.saved)a.desc+=L"   ·   Saved";
        a.glyph=n.wlanSignalQuality>=75?L"\uE874":n.wlanSignalQuality>=50?L"\uE873":n.wlanSignalQuality>=25?L"\uE872":L"\uE871";
        list.push_back(a);
    }
    WlanFreeMemory(data);
    std::stable_sort(list.begin(),list.end(),[](auto& a,auto& b){return a.connected!=b.connected?a.connected:a.wifi.wlanSignalQuality>b.wifi.wlanSignalQuality;});
    return 0;
}
winrt::fire_and_forget scanWifi(HWND h,bool refresh=false,wstring joining={}){
    auto token=++generation;
    busy=true;rowOffset=0;
    scanState=joining.empty()?(refresh?L"Scanning nearby networks…":L"Reading networks…"):L"Connecting to "+joining+L"…";
    redraw(h);
    try{
        winrt::apartment_context ui;
        vector<Entry> list;
        GUID id{};
        co_await winrt::resume_background();
        DWORD rc=0;
        bool match=false;
        try{
            for(int tries=0;tries<(joining.empty()?1:8);tries++){
                if(!joining.empty())Sleep(1400);
                list.clear();
                rc=availableNetworks(list,id,refresh);
                match=std::any_of(list.begin(),list.end(),[&](auto& a){return a.connected&&a.name==joining;});
                if(rc||match)break;
            }
        }catch(...){rc=ERROR_GEN_FAILURE;}
        co_await ui;
        if(generation!=token)co_return;
        adapter=id;rows=std::move(list);
        scanState=rc==ERROR_ACCESS_DENIED?L"Windows denied access. Check location permission.":
            rc?L"Wi-Fi unavailable · Windows error "+to_wstring(rc):
            !joining.empty()?(match?L"Connected":L"Connection not confirmed. Check key or signal."):
            rows.empty()?L"No visible networks":devices().link;
    }catch(...){if(generation!=token)co_return;scanState=L"Could not read Wi-Fi.";}
    busy=false;redraw(h);
}
struct Pass {
    wstring label,xml;
    wchar_t key[65]{};
    ~Pass(){SecureZeroMemory(key,sizeof key);if(!xml.empty())SecureZeroMemory(xml.data(),xml.size()*sizeof(wchar_t));}
};
INT_PTR CALLBACK prompt(HWND h,UINT msg,WPARAM wp,LPARAM lp){
    if(msg==WM_INITDIALOG){
        SetWindowLongPtrW(h,DWLP_USER,lp);
        SetDlgItemTextW(h,301,reinterpret_cast<Pass*>(lp)->label.c_str());
        SendDlgItemMessageW(h,302,EM_SETLIMITTEXT,63,0);
        return TRUE;
    }
    if(msg==WM_COMMAND&&(LOWORD(wp)==IDOK||LOWORD(wp)==IDCANCEL)){
        if(LOWORD(wp)==IDOK){
            auto& p=*reinterpret_cast<Pass*>(GetWindowLongPtrW(h,DWLP_USER));
            int n=GetDlgItemTextW(h,302,p.key,65);
            if(n<8||n>63||std::any_of(p.key,p.key+n,[](auto c){return c<32||c>126;})){
                warn(h,L"Enter an 8–63 character ASCII passphrase. For other key types, use Windows.");return TRUE;
            }
        }
        SetDlgItemTextW(h,302,L"");EndDialog(h,LOWORD(wp));return TRUE;
    }
    return FALSE;
}
void connect(HWND h,const Entry& a,bool forget){
    if(app.testing)return;
    auto n=a.wifi;
    Client client;
    if(!client.h)return warn(h,L"Wi-Fi service unavailable.");
    DWORD rc=0;
    if(forget&&a.saved){
        if(!confirm(h,L"Forget the Windows profile for "+a.name+L"? You may need its password again."))return;
        rc=WlanDeleteProfile(client.h,&adapter,n.strProfileName,nullptr);
    }else if(a.connected){
        if(!confirm(h,L"Disconnect from "+a.name+L"?"))return;
        rc=WlanDisconnect(client.h,&adapter,nullptr);
    }else{
        if(!n.bNetworkConnectable)return warn(h,L"Windows marked this network unavailable.");
        WLAN_CONNECTION_PARAMETERS p{};p.dot11BssType=dot11_BSS_type_infrastructure;
        Pass pass;
        wstring profile=n.strProfileName;
        if(!a.saved){
            bool wpa2=n.dot11DefaultAuthAlgorithm==DOT11_AUTH_ALGO_RSNA_PSK&&n.dot11DefaultCipherAlgorithm==DOT11_CIPHER_ALGO_CCMP;
            bool wpa3=n.dot11DefaultAuthAlgorithm==DOT11_AUTH_ALGO_WPA3_SAE&&n.dot11DefaultCipherAlgorithm==DOT11_CIPHER_ALGO_CCMP;
            bool secure=wpa2||wpa3;
            bool open=n.dot11DefaultAuthAlgorithm==DOT11_AUTH_ALGO_80211_OPEN&&!n.bSecurityEnabled&&n.dot11DefaultCipherAlgorithm==DOT11_CIPHER_ALGO_NONE;
            if((!secure&&!open)||!n.dot11Ssid.uSSIDLength)return warn(h,L"Use Windows for this network's enterprise or legacy security type.");
            if(!confirm(h,L"Join "+a.name+(open?L" (unencrypted)":wpa3?L" (WPA3 Personal)":L" (WPA2 Personal)")+
                (automatic?L" and save a new Windows profile for automatic connection?":L" for this session?")))return;
            if(secure){
                pass.label=a.name;
                if(DialogBoxParamW(module(),MAKEINTRESOURCEW(201),h,prompt,LPARAM(&pass))!=IDOK)return;
            }
            wstring hex;
            for(unsigned i=0;i<n.dot11Ssid.uSSIDLength;i++){
                wchar_t v[4]{};swprintf_s(v,L"%02X",n.dot11Ssid.ucSSID[i]);hex+=v;
            }
            profile=L"AuraBar-"+hex;
            auto& xml=pass.xml;
            xml.reserve(2048);
            xml+=L"<WLANProfile xmlns=\"http://www.microsoft.com/networking/WLAN/profile/v1\"><name>"+profile+L"</name><SSIDConfig><SSID><hex>"+hex+L"</hex></SSID></SSIDConfig><connectionType>ESS</connectionType><connectionMode>";
            xml+=automatic?L"auto":L"manual";
            xml+=L"</connectionMode><MSM><security><authEncryption><authentication>";
            xml+=wpa3?L"WPA3SAE</authentication><encryption>AES":wpa2?L"WPA2PSK</authentication><encryption>AES":L"open</authentication><encryption>none";
            xml+=L"</encryption><useOneX>false</useOneX></authEncryption>";
            if(secure){
                xml+=L"<sharedKey><keyType>passPhrase</keyType><protected>false</protected><keyMaterial>";
                for(auto c:pass.key){
                    if(!c)break;
                    if(c==L'&')xml+=L"&amp;";else if(c==L'<')xml+=L"&lt;";else if(c==L'>')xml+=L"&gt;";else xml+=c;
                }
                xml+=L"</keyMaterial></sharedKey>";
            }
            xml+=L"</security></MSM></WLANProfile>";
            if(automatic){
                DWORD reason=0;
                rc=WlanSetProfile(client.h,&adapter,WLAN_PROFILE_USER,xml.c_str(),nullptr,FALSE,nullptr,&reason);
            }
        }
        bool saved=a.saved||automatic;
        p.wlanConnectionMode=saved?wlan_connection_mode_profile:wlan_connection_mode_temporary_profile;
        p.strProfile=saved?profile.c_str():pass.xml.c_str();
        if(!rc)rc=WlanConnect(client.h,&adapter,&p,nullptr);
        if(!rc){scanWifi(h,false,a.name);return;}
    }
    if(rc)return warn(h,L"Windows could not complete this request. Error "+to_wstring(rc));
    scanWifi(h);
}
auto btProps(){
    return winrt::single_threaded_vector<winrt::hstring>({L"System.Devices.Aep.IsConnected",L"{104EA319-6EE2-4701-BD47-8DDBF425BBE5} 2",L"System.Devices.Aep.Category"});
}
int readBtBattery(const DeviceInformation& item){
    auto val=item.Properties().TryLookup(L"{104EA319-6EE2-4701-BD47-8DDBF425BBE5} 2");
    if(!val)return -1;
    int p=winrt::unbox_value_or<uint8_t>(val,255);
    if(p>100)p=int(winrt::unbox_value_or<uint16_t>(val,255));
    if(p>100)p=int(winrt::unbox_value_or<uint32_t>(val,255));
    if(p>100)p=winrt::unbox_value_or<int32_t>(val,-1);
    return(p>=0&&p<=100)?p:-1;
}
wstring btGlyph(const wstring& name,const DeviceInformation& item){
    auto text=lower(name);
    if(auto cat=winrt::unbox_value_or<winrt::hstring>(item.Properties().TryLookup(L"System.Devices.Aep.Category"),L"");!cat.empty())
        text+=L" "+lower(wstring(cat));
    return text.find(L"mouse")!=wstring::npos?L"\uE962"
        :text.find(L"keyboard")!=wstring::npos?L"\uE765"
        :(text.find(L"head")!=wstring::npos||text.find(L"bud")!=wstring::npos||text.find(L"pod")!=wstring::npos||
          text.find(L"speaker")!=wstring::npos||text.find(L"audio")!=wstring::npos)?L"\uE7F6"
        :text.find(L"phone")!=wstring::npos?L"\uE8EA"
        :(text.find(L"controller")!=wstring::npos||text.find(L"xbox")!=wstring::npos||text.find(L"gamepad")!=wstring::npos)?L"\uE7FC"
        :L"\uE702";
}
Entry makeBtEntry(const DeviceInformation& item,const std::optional<bool>& liveConn={}){
    Entry a;a.device=item;a.name=wstring(item.Name()).substr(0,96);a.saved=item.Pairing().IsPaired();
    a.connected=liveConn.value_or(winrt::unbox_value_or<bool>(item.Properties().TryLookup(L"System.Devices.Aep.IsConnected"),false));
    a.desc=a.connected?L"Connected":a.saved?L"Paired":L"Nearby";
    if(int bat=readBtBattery(item);bat>=0)a.desc+=L"   ·   "+to_wstring(bat)+L"%";
    a.glyph=btGlyph(a.name,item);
    return a;
}
void rebuildBtRows(HWND h){
    vector<Entry> list;
    for(auto& item:btCache){
        if(item.Name().empty())continue;
        list.push_back(makeBtEntry(item));
        if(list.size()>=64)break;
    }
    std::stable_sort(list.begin(),list.end(),[](auto& a,auto& b){
        if(a.connected!=b.connected)return a.connected;
        return lower(a.name)<lower(b.name);
    });
    rows=std::move(list);
    rowOffset=std::clamp(rowOffset,0,std::max(0,int(rows.size())-5));
    if(watchPending>0)
        scanState=rows.empty()?L"Searching for nearby devices…":L"Searching nearby · "+to_wstring(rows.size())+L" found";
    else
        scanState=rows.empty()?(devices().bluetooth==L"Off"?L"Bluetooth is turned off":L"No nearby devices found")
            :to_wstring(rows.size())+(rows.size()==1?L" nearby device":L" nearby devices");
    redraw(h);
}
winrt::fire_and_forget scanBt(HWND h){
    stopWatchers();
    auto token=++generation;
    rowOffset=0;rows.clear();
    winrt::apartment_context ui;
    if(!nearby){
        busy=true;scanState=L"Reading paired devices…";redraw(h);
        try{
            auto props=btProps();
            co_await winrt::resume_background();
            vector<Entry> list;
            bool btOff=false;
            try{
                auto addFrom=[&](const winrt::hstring& selector,bool le){
                    auto found=DeviceInformation::FindAllAsync(selector,props,DeviceInformationKind::AssociationEndpoint).get();
                    for(auto item:found){
                        if(list.size()>=64||item.Name().empty())continue;
                        if(std::any_of(list.begin(),list.end(),[&](auto& e){return e.device.Id()==item.Id();}))continue;
                        bool conn=winrt::unbox_value_or<bool>(item.Properties().TryLookup(L"System.Devices.Aep.IsConnected"),false);
                        if(!conn){
                            try{
                                if(le){
                                    if(auto d=BluetoothLEDevice::FromIdAsync(item.Id()).get()){
                                        conn=d.ConnectionStatus()==BluetoothConnectionStatus::Connected;d.Close();
                                    }
                                }else{
                                    if(auto d=BluetoothDevice::FromIdAsync(item.Id()).get()){
                                        conn=d.ConnectionStatus()==BluetoothConnectionStatus::Connected;d.Close();
                                    }
                                }
                            }catch(...){}
                        }
                        list.push_back(makeBtEntry(item,conn));
                    }
                };
                addFrom(BluetoothDevice::GetDeviceSelectorFromPairingState(true),false);
                addFrom(BluetoothLEDevice::GetDeviceSelectorFromPairingState(true),true);
            }catch(...){}
            co_await ui;
            if(token!=generation||!IsWindow(h))co_return;
            btOff=devices().bluetooth==L"Off";
            std::stable_sort(list.begin(),list.end(),[](auto& a,auto& b){
                if(a.connected!=b.connected)return a.connected;
                return lower(a.name)<lower(b.name);
            });
            rows=std::move(list);
            scanState=rows.empty()?(btOff?L"Bluetooth is turned off":L"No paired devices")
                :(btOff?L"Bluetooth off · ":L"")+to_wstring(rows.size())+(rows.size()==1?L" paired device":L" paired devices");
        }catch(...){if(token!=generation||!IsWindow(h))co_return;scanState=L"Discovery unavailable. Check Bluetooth access.";}
        busy=false;redraw(h);co_return;
    }
    busy=false;
    scanState=devices().bluetooth==L"Off"?L"Bluetooth is turned off":L"Searching for nearby devices…";
    redraw(h);
    if(devices().bluetooth==L"Off")co_return;
    try{
        auto props=btProps();
        btWatch=DeviceInformation::CreateWatcher(BluetoothDevice::GetDeviceSelectorFromPairingState(false),props,DeviceInformationKind::AssociationEndpoint);
        bleWatch=DeviceInformation::CreateWatcher(BluetoothLEDevice::GetDeviceSelectorFromPairingState(false),props,DeviceInformationKind::AssociationEndpoint);
        watchPending=2;
        auto wire=[&](DeviceWatcher& w,auto& addR,auto& updR,auto& remR,auto& doneR){
            addR=w.Added(winrt::auto_revoke,[ui,h,token](DeviceWatcher const&,DeviceInformation item) -> winrt::fire_and_forget {
                co_await ui;
                if(token!=generation||!IsWindow(h))co_return;
                for(auto& e:btCache)if(e.Id()==item.Id())co_return;
                if(btCache.size()<128){btCache.push_back(item);if(!item.Name().empty())rebuildBtRows(h);}
            });
            updR=w.Updated(winrt::auto_revoke,[ui,h,token](DeviceWatcher const&,DeviceInformationUpdate upd) -> winrt::fire_and_forget {
                co_await ui;
                if(token!=generation||!IsWindow(h))co_return;
                for(auto& e:btCache)if(e.Id()==upd.Id()){e.Update(upd);rebuildBtRows(h);break;}
            });
            remR=w.Removed(winrt::auto_revoke,[ui,h,token](DeviceWatcher const&,DeviceInformationUpdate upd) -> winrt::fire_and_forget {
                co_await ui;
                if(token!=generation||!IsWindow(h))co_return;
                for(size_t i=0;i<btCache.size();++i)if(btCache[i].Id()==upd.Id()){btCache.erase(btCache.begin()+i);rebuildBtRows(h);break;}
            });
            doneR=w.EnumerationCompleted(winrt::auto_revoke,[ui,h,token](DeviceWatcher const&,auto&&) -> winrt::fire_and_forget {
                co_await ui;
                if(token!=generation||!IsWindow(h))co_return;
                if(watchPending>0)--watchPending;
                rebuildBtRows(h);
            });
            w.Start();
        };
        wire(btWatch,btAdd,btUpd,btRem,btDone);
        wire(bleWatch,bleAdd,bleUpd,bleRem,bleDone);
    }catch(...){
        stopWatchers();
        scanState=L"Discovery unavailable. Check Bluetooth access.";redraw(h);
    }
}
winrt::fire_and_forget pairDevice(HWND h,Entry a){
    if(app.testing||(a.saved&&!confirm(h,L"Unpair "+a.name+L"?")))co_return;
    stopWatchers();
    auto token=++generation;busy=true;scanState=a.saved?L"Unpairing…":L"Waiting for Windows pairing…";redraw(h);
    try{
        bool ok=false;
        if(a.saved){auto r=co_await a.device.Pairing().UnpairAsync();ok=r.Status()==DeviceUnpairingResultStatus::Unpaired;}
        else {auto r=co_await a.device.Pairing().PairAsync();ok=r.Status()==DevicePairingResultStatus::Paired;}
        if(token!=generation)co_return;
        if(ok){nearby=false;scanBt(h);co_return;}
    }catch(...){if(token!=generation)co_return;}
    busy=false;scanState=L"Pairing request declined or unavailable.";redraw(h);
}
}
void wirelessClose(){stopWatchers();++generation;busy=nearby=automatic=false;rowOffset=0;rows.clear();scanState.clear();}
void wirelessOpen(HWND h,int mode){
    wirelessClose();
    if(app.testing){scanState=L"Discovery disabled during automated checks";return;}
    if(mode==Wifi)scanWifi(h);
    else scanBt(h);
}
void wirelessScroll(int delta){rowOffset=std::clamp(rowOffset+delta,0,std::max(0,int(rows.size())-5));redraw(app.fly);}
void wirelessAction(HWND h,int mode,int id){
    if(app.testing)return;
    if(id==1100){
        auto s=devices();auto state=mode==Wifi?s.radio:s.bluetooth;
        if(state==L"On"&&!confirm(h,L"Turn this radio off? Connected devices or networks may disconnect."))return;
        toggleRadio(h,mode==Wifi);return;
    }
    if(id==1101){if(mode==Wifi)scanWifi(h,true);else scanBt(h);return;}
    if(id==1102){
        if(mode==Wifi){automatic=!automatic;redraw(h);}
        else{nearby=!nearby;scanBt(h);}
        return;
    }
    if(busy)return;
    if(id==1103||id==1104){wirelessScroll(id==1103?-1:1);return;}
    if(id==1105&&!app.testing){DestroyWindow(h);keys(VK_LWIN,'K');return;}
    if(id>=1400&&id<1500&&!app.testing){DestroyWindow(h);keys(VK_LWIN,'K');return;}
    if(id==1110){toggleHotspot(h);return;}
    if (id == 1112 && !app.testing)
    {
        auto vpns = listVpnConnections();
        if (vpns.empty())
            openItem(app.main, Item(L"VPN", L"ms-settings:network-vpn", L"Settings", Kind::Setting));
        else if (vpns.size() == 1)
            connectVpn(h, vpns[0].name, vpns[0].connected);
        else
        {
            Menu m;
            for (size_t vi = 0; vi < vpns.size(); ++vi)
                m.add(UINT(vi + 1), safeMenu(vpns[vi].name), vpns[vi].connected);
            app.menu = true;
            int pick = m.show(h);
            app.menu = false;
            if (pick > 0 && size_t(pick) <= vpns.size())
                connectVpn(h, vpns[pick - 1].name, vpns[pick - 1].connected);
        }
        return;
    }
    if(id>=1200&&id<1400&&id%100<int(rows.size())){
        auto a=rows[id%100];
        if(mode==Wifi)connect(h,a,id>=1300);
        else pairDevice(h,a);
    }
}
void wirelessPaint(Surface& d,int mode){
    int w=d.w;
    bool wifi=mode==Wifi;
    auto s=devices();auto state=wifi?s.radio:s.bluetooth;
    if(state==L"On"||state==L"Off")d.button(1100,20,76,76,36,state,state==L"On");
    else d.label(20,76,80,36,L"No radio",12,d.muted);
    d.button(1102,104,76,w-232,36,wifi?L"Auto-join new networks":nearby?L"Nearby devices":L"Paired devices",wifi?automatic:nearby,false,12);
    d.button(1101,w-120,76,100,36,(busy||(!wifi&&nearby&&watchPending>0))?L"Scanning…":L"Refresh");
    d.label(23,118,w-46,31,scanState,13,d.muted);
    if (!busy && rows.empty())
    {
        d.card(20, 162, w - 40, 136, d.tile, 16);
        d.glyph(w / 2 - 22, 180, 44, wifi ? L"\uE701" : L"\uE702", 26, d.c.accent);
        d.label(32, 226, w - 64, 24,
                wifi ? L"No wireless networks listed" : (nearby ? L"No nearby Bluetooth devices found" : L"No paired Bluetooth devices"),
                14, d.c.fg, true, true);
        d.label(32, 252, w - 64, 20,
                wifi ? L"Check Wi-Fi radio above or open Windows Network settings."
                     : L"Switch to Nearby devices above or open Windows Bluetooth settings.",
                11, d.muted, false, true);
        if (!wifi)
            d.button(40, w / 2 - 96, 312, 192, 34, L"Bluetooth settings  ↗", false, false, 12);
    }
    if (!busy)
        for (int i = rowOffset; i < std::min(int(rows.size()), rowOffset + 5); i++)
        {
            auto& a = rows[i];
            int y = 155 + (i - rowOffset) * 62;
            d.card(20, y, w - 40, 56, a.connected ? blend(d.tile, d.mat.violetGlow, 22) : d.tile, 15,
                   a.connected);
            d.glyph(24, y + 10, 36, a.glyph.c_str(), 18, a.connected ? 0x34d399 : d.muted);
            d.label(64, y + 5, w - (wifi && a.saved ? 236 : 195), 24, a.name, 14, d.c.fg, true);
            d.label(64, y + 29, w - 175, 20, a.desc, 11, a.connected ? 0x34d399 : d.muted);
            d.button(1200 + i, w - (wifi && a.saved ? 164 : 121), y + 11, 93, 34,
                     wifi ? (a.connected ? L"Disconnect" : L"Connect") : (a.saved ? L"Unpair" : L"Pair"),
                     !a.connected && wifi, false, 12);
            if (wifi && a.saved)
                d.button(1300 + i, w - 65, y + 11, 34, 34, L"\uE74D", false, true);
            if (!wifi && a.saved && !a.connected)
                d.button(1400 + i, w - 162, y + 11, 36, 34, L"\uE7F6", false, true, 13);
        }
    if (wifi)
    {
        auto details = activeWifiDetails();
        auto tel = readTelemetry(false);
        auto hs = queryHotspot();
        auto vpns = listVpnConnections();
        wchar_t netLine[160]{};
        swprintf_s(netLine, L"%s  ·  ↓%.1f ↑%.1f Mbps",
                   details.empty() ? L"Network ready" : details.c_str(), tel.downMbps, tel.upMbps);
        d.label(23, 466, w - 46, 20, netLine, 11, d.muted);
        int bw = (w - 56 - 94) / 3;
        d.button(1110, 20, 494, bw, 39, hs.active ? L"Hotspot: On" : L"Hotspot", hs.active, false, 11);
        d.button(1112, 26 + bw, 494, bw, 39,
                 vpns.empty() ? L"VPN  ↗" : (vpns[0].connected ? L"VPN: On" : L"VPN"),
                 !vpns.empty() && vpns[0].connected, false, 11);
        d.button(40, 32 + 2 * bw, 494, bw, 39, L"Properties  ↗", false, false, 11);
        if (rowOffset)
            d.button(1103, w - 108, 494, 40, 39, L"\uE70E", false, true);
        if (rowOffset + 5 < int(rows.size()))
            d.button(1104, w - 62, 494, 40, 39, L"\uE70D", false, true);
    }
    else
    {
        d.button(41, 20, 494, (w - 165) / 2, 39, L"Bluetooth  ↗", false, false, 12);
        d.button(1105, 20 + (w - 165) / 2 + 8, 494, (w - 165) / 2, 39, L"Audio / Cast (Win+K)", false, false, 12);
        if (rowOffset)
            d.button(1103, w - 119, 494, 43, 39, L"\uE70E", false, true);
        if (rowOffset + 5 < int(rows.size()))
            d.button(1104, w - 66, 494, 43, 39, L"\uE70D", false, true);
    }
}

vector<VpnEntry> listVpnConnections()
{
    vector<VpnEntry> out;
    if (app.testing)
        return out;
    auto ras = LoadLibraryExW(L"rasapi32.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!ras)
        return out;
    using EnumEntriesFn = DWORD(WINAPI*)(LPCWSTR, LPCWSTR, LPRASENTRYNAMEW, LPDWORD, LPDWORD);
    using EnumConnsFn = DWORD(WINAPI*)(LPRASCONNW, LPDWORD, LPDWORD);
    auto enumEntries = reinterpret_cast<EnumEntriesFn>(GetProcAddress(ras, "RasEnumEntriesW"));
    auto enumConns = reinterpret_cast<EnumConnsFn>(GetProcAddress(ras, "RasEnumConnectionsW"));
    vector<wstring> activeNames;
    if (enumConns)
    {
        DWORD cb = sizeof(RASCONNW) * 16, cnt = 0;
        vector<RASCONNW> conns(16);
        conns[0].dwSize = sizeof(RASCONNW);
        if (enumConns(conns.data(), &cb, &cnt) == 0)
            for (DWORD i = 0; i < cnt && i < 16; ++i)
                activeNames.push_back(conns[i].szEntryName);
    }
    if (enumEntries)
    {
        DWORD cb = sizeof(RASENTRYNAMEW) * 32, cnt = 0;
        vector<RASENTRYNAMEW> entries(32);
        entries[0].dwSize = sizeof(RASENTRYNAMEW);
        if (enumEntries(nullptr, nullptr, entries.data(), &cb, &cnt) == 0)
        {
            for (DWORD i = 0; i < cnt && i < 32; ++i)
            {
                bool on = std::find(activeNames.begin(), activeNames.end(), entries[i].szEntryName) !=
                          activeNames.end();
                out.push_back({entries[i].szEntryName, on});
            }
        }
    }
    FreeLibrary(ras);
    return out;
}

void connectVpn(HWND h, const wstring& name, bool disconnect)
{
    if (app.testing || name.empty())
        return;
    if (!confirm(h, (disconnect ? L"Disconnect VPN \"" : L"Connect VPN \"") + name + L"\"?"))
        return;
    wstring args = (disconnect ? L"-h \"" : L"-d \"") + name + L"\"";
    ShellExecuteW(h, L"open", L"rasphone.exe", args.c_str(), nullptr, SW_SHOWNORMAL);
}

HotspotStatus queryHotspot()
{
    HotspotStatus hs;
    try
    {
        using namespace winrt::Windows::Networking::Connectivity;
        using namespace winrt::Windows::Networking::NetworkOperators;
        auto profile = NetworkInformation::GetInternetConnectionProfile();
        if (!profile)
        {
            hs.detail = L"No internet profile";
            return hs;
        }
        auto mgr = NetworkOperatorTetheringManager::CreateFromConnectionProfile(profile);
        if (!mgr)
        {
            hs.detail = L"Unsupported adapter";
            return hs;
        }
        hs.supported = true;
        auto op = mgr.TetheringOperationalState();
        hs.active = (op == TetheringOperationalState::On);
        hs.clients = int(mgr.ClientCount());
        hs.detail = hs.active ? (hs.clients > 0 ? to_wstring(hs.clients) + L" connected" : L"Sharing active")
                              : L"Off";
    }
    catch (...)
    {
        hs.detail = L"Windows Settings ↗";
    }
    return hs;
}

namespace
{
winrt::fire_and_forget toggleHotspotAsync(HWND h)
{
    try
    {
        using namespace winrt::Windows::Networking::Connectivity;
        using namespace winrt::Windows::Networking::NetworkOperators;
        winrt::apartment_context ui;
        auto profile = NetworkInformation::GetInternetConnectionProfile();
        if (!profile)
        {
            warn(h, L"Mobile Hotspot requires an active Internet connection.");
            co_return;
        }
        auto mgr = NetworkOperatorTetheringManager::CreateFromConnectionProfile(profile);
        if (!mgr)
        {
            warn(h, L"Mobile Hotspot is unavailable on this network adapter.");
            co_return;
        }
        bool on = mgr.TetheringOperationalState() == TetheringOperationalState::On;
        auto res = on ? co_await mgr.StopTetheringAsync() : co_await mgr.StartTetheringAsync();
        co_await ui;
        if (res.Status() != TetheringOperationStatus::Success)
        {
            warn(h, L"Windows could not toggle Mobile Hotspot directly. Opening Mobile Hotspot settings.");
            openItem(app.main, Item(L"Mobile Hotspot", L"ms-settings:network-mobilehotspot", L"Settings", Kind::Setting));
        }
        redraw(app.fly);
    }
    catch (...)
    {
        openItem(app.main, Item(L"Mobile Hotspot", L"ms-settings:network-mobilehotspot", L"Settings", Kind::Setting));
    }
}
} // namespace

void toggleHotspot(HWND h)
{
    if (app.testing)
        return;
    toggleHotspotAsync(h);
}

wstring activeWifiDetails()
{
    ULONG sz = 16384;
    vector<BYTE> buf(sz);
    auto* addrs = reinterpret_cast<PIP_ADAPTER_ADDRESSES>(buf.data());
    if (GetAdaptersAddresses(AF_INET, GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER,
                             nullptr, addrs, &sz) == ERROR_BUFFER_OVERFLOW)
    {
        buf.resize(sz);
        addrs = reinterpret_cast<PIP_ADAPTER_ADDRESSES>(buf.data());
    }
    if (GetAdaptersAddresses(AF_INET, GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER,
                             nullptr, addrs, &sz) != NO_ERROR)
        return {};
    for (auto* a = addrs; a; a = a->Next)
    {
        if (a->OperStatus != IfOperStatusUp || (a->IfType != IF_TYPE_IEEE80211 && a->IfType != IF_TYPE_ETHERNET_CSMACD))
            continue;
        for (auto* u = a->FirstUnicastAddress; u; u = u->Next)
        {
            if (u->Address.lpSockaddr && u->Address.lpSockaddr->sa_family == AF_INET)
            {
                wchar_t ip[64]{};
                auto* sin = reinterpret_cast<sockaddr_in*>(u->Address.lpSockaddr);
                if (InetNtopW(AF_INET, &sin->sin_addr, ip, 64))
                    return wstring(a->IfType == IF_TYPE_IEEE80211 ? L"Wi-Fi IP: " : L"IP: ") + ip;
            }
        }
    }
    return {};
}
