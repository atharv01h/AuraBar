#include "experience.h"
#include "devices.h"
#include <mmdeviceapi.h>
#include <audiopolicy.h>
#include <endpointvolume.h>
#include <functiondiscoverykeys_devpkey.h>
namespace
{
struct Track
{
    wstring name, detail;
    ComPtr<ISimpleAudioVolume> appVol;
    ComPtr<IAudioEndpointVolume> devVol;
    bool active = false;
};
vector<Track> tracks;
int first = 0, tab = 0; // 0=Sessions, 1=Outputs, 2=Inputs
void loadEndpoints(IMMDeviceEnumerator* list, EDataFlow flow)
{
    ComPtr<IMMDevice> defDev;
    LPWSTR defId = nullptr;
    if (SUCCEEDED(list->GetDefaultAudioEndpoint(flow, eConsole, &defDev)) && defDev)
        defDev->GetId(&defId);
    ComPtr<IMMDeviceCollection> col;
    UINT count = 0;
    if (SUCCEEDED(list->EnumAudioEndpoints(flow, DEVICE_STATE_ACTIVE, &col)) &&
        SUCCEEDED(col->GetCount(&count)))
    {
        for (UINT i = 0; i < std::min<UINT>(count, 32); ++i)
        {
            ComPtr<IMMDevice> dev;
            if (FAILED(col->Item(i, &dev)))
                continue;
            LPWSTR id = nullptr;
            dev->GetId(&id);
            bool isDef = defId && id && wcscmp(defId, id) == 0;
            ComPtr<IPropertyStore> props;
            PROPVARIANT v{};
            wstring name = flow == eRender ? L"Output device" : L"Input device";
            if (SUCCEEDED(dev->OpenPropertyStore(STGM_READ, &props)) &&
                SUCCEEDED(props->GetValue(PKEY_Device_FriendlyName, &v)) && v.vt == VT_LPWSTR && v.pwszVal)
                name = v.pwszVal;
            PropVariantClear(&v);
            ComPtr<IAudioEndpointVolume> ep;
            if (SUCCEEDED(dev->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_INPROC_SERVER, nullptr,
                                        reinterpret_cast<void**>(ep.GetAddressOf()))))
                tracks.push_back({name, isDef ? L"Default device" : L"Connected", nullptr, ep, isDef});
            if (id)
                CoTaskMemFree(id);
        }
    }
    if (defId)
        CoTaskMemFree(defId);
}
} // namespace
int mixerTab()
{
    return tab;
}
void mixerClose()
{
    tracks.clear();
    first = 0;
    tab = 0;
}
void mixerScroll(int delta)
{
    first = std::clamp(first + delta, 0, std::max(0, int(tracks.size()) - 4));
    redraw(app.fly);
}
void mixerUpdate(int nextTab)
{
    if (nextTab >= 0 && nextTab <= 2)
    {
        tab = nextTab;
        first = 0;
    }
    ComPtr<IMMDeviceEnumerator> list;
    tracks.clear();
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(&list))))
        return;
    if (tab == 1 || tab == 2)
    {
        loadEndpoints(list.Get(), tab == 1 ? eRender : eCapture);
        mixerScroll(0);
        return;
    }
    ComPtr<IMMDevice> dev;
    ComPtr<IAudioSessionManager2> mgr;
    ComPtr<IAudioSessionEnumerator> rows;
    int count = 0;
    if (FAILED(list->GetDefaultAudioEndpoint(eRender, eConsole, &dev)) ||
        FAILED(dev->Activate(__uuidof(IAudioSessionManager2), CLSCTX_INPROC_SERVER, nullptr,
                               reinterpret_cast<void**>(mgr.GetAddressOf()))) ||
        FAILED(mgr->GetSessionEnumerator(&rows)) || FAILED(rows->GetCount(&count)))
        return;
    for (int i = 0; i < std::min(count, 64); i++)
    {
        ComPtr<IAudioSessionControl> session;
        ComPtr<IAudioSessionControl2> detail;
        ComPtr<ISimpleAudioVolume> level;
        AudioSessionState state{};
        DWORD pid = 0;
        if (FAILED(rows->GetSession(i, &session)) || FAILED(session.As(&detail)) ||
            FAILED(session.As(&level)) || FAILED(session->GetState(&state)) ||
            state == AudioSessionStateExpired || FAILED(detail->GetProcessId(&pid)))
            continue;
        wstring name = pid ? L"Session " + to_wstring(pid) : L"System sounds";
        if (auto p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid))
        {
            wchar_t path[2048];
            DWORD len = 2048;
            if (QueryFullProcessImageNameW(p, 0, path, &len))
                name = fs::path(path).stem().wstring();
            CloseHandle(p);
        }
        tracks.push_back({name, L"App audio", level, nullptr, false});
    }
    mixerScroll(0);
}
bool sessionLevel(int i, int value)
{
    if (app.testing || i < 0 || i >= int(tracks.size()) || value > 100)
        return false;
    auto& t = tracks[i];
    BOOL mute = 0;
    if (t.appVol)
    {
        if (value < 0)
            return SUCCEEDED(t.appVol->GetMute(&mute)) && SUCCEEDED(t.appVol->SetMute(!mute, nullptr));
        return SUCCEEDED(t.appVol->SetMasterVolume(value / 100.f, nullptr));
    }
    if (t.devVol)
    {
        if (value < 0)
            return SUCCEEDED(t.devVol->GetMute(&mute)) && SUCCEEDED(t.devVol->SetMute(!mute, nullptr));
        return SUCCEEDED(t.devVol->SetMasterVolumeLevelScalar(value / 100.f, nullptr));
    }
    return false;
}
void soundPaint(Surface& d)
{
    auto s = devices();
    auto level = [&](int id, int y, int value, bool muted, wstring label, bool activeMark = false) {
        int w = d.w;
        d.button(id == 20 ? 30 : id == 22 ? 6 : id + 100, 20, y, 35, 35,
                 muted ? L"\uE74F" : id == 22 || tab == 2 ? L"\uE720" : L"\uE995", muted || activeMark, true,
                 15);
        d.label(63, y, 121, 35, label, 12, activeMark ? d.c.accent : d.c.fg, true);
        if (value < 0)
        {
            d.label(189, y, 160, 35, L"Unavailable", 13, d.muted);
            return;
        }
        int len = w - 260;
        d.hit.add(id, d.r(185, y, len + 12, 35));
        if (muted)
        {
            int pos = MulDiv(len, value, 100);
            d.rect(191, y + 14, len, 7, d.line, 4);
            d.rect(191, y + 14, pos, 7, d.muted, 4);
            d.rect(184 + pos, y + 10, 15, 15, d.c.fg, 8);
        }
        else
            d.g.gradientSlider(d.r(191, y + 9, len, 17), value / 100.0, d.mat.violetGlow,
                               activeMark ? d.c.accent : d.mat.cyanGlow, 0x34d399, 0xffffff);
        d.label(w - 61, y, 46, 35, to_wstring(value) + L"%", 12, d.muted, true, true);
    };
    d.label(23, 72, d.w - 46, 24, L"Output  ·  " + (s.output.empty() ? L"Unavailable" : s.output), 13,
            d.muted, true);
    level(20, 99, s.volume, s.muted, L"Master");
    d.label(23, 142, d.w - 46, 24, L"Input  ·  " + (s.input.empty() ? L"Unavailable" : s.input), 13, d.muted,
            true);
    level(22, 169, s.micVolume, s.micMuted, L"Microphone");
    if (s.micAvailable && !s.micMuted)
    {
        float mp = micPeakLevel();
        d.label(23, 204, 80, 14, L"Input level", 10, d.muted);
        int barW = std::max(8, (d.w - 130) / 16 - 3);
        for (int bi = 0; bi < 16; ++bi)
        {
            bool lit = float(bi + 1) / 16.0f <= mp * 1.45f;
            unsigned bc = bi < 10 ? d.mat.cyanGlow : bi < 13 ? d.mat.violetGlow : 0xf43f5e;
            d.rect(108 + bi * (barW + 3), 206, barW, 8, lit ? bc : d.line, 2, 0, lit ? 235 : 95);
        }
    }
    d.button(23, 20, 222, (d.w - 48) / 2, 35, L"Switch output (Win+Ctrl+V)", false, false, 12);
    d.button(46, (d.w + 8) / 2, 222, (d.w - 48) / 2, 35, L"Sound settings  ↗", false, false, 12);

    const wchar_t* tabs[] = {L"Apps", L"Outputs", L"Inputs"};
    int span = (d.w - 134) / 3;
    for (int i = 0; i < 3; ++i)
        d.button(85 + i, 20 + i * span, 272, span - 6, 33, tabs[i], tab == i, false, 12);
    d.button(47, d.w - 106, 272, 32, 33, L"\uE72C", false, true, 14);
    if (first)
        d.button(48, d.w - 70, 272, 24, 33, L"\uE70E", false, true, 12);
    if (first + 4 < int(tracks.size()))
        d.button(49, d.w - 44, 272, 24, 33, L"\uE70D", false, true, 12);

    if (tracks.empty())
        d.label(24, 360, d.w - 48, 44,
                tab == 0 ? L"No active application audio sessions" : L"No active devices found", 14, d.muted,
                false, true);
    for (int i = first; i < std::min(first + 4, int(tracks.size())); i++)
    {
        float v = 0;
        BOOL mute = 0;
        auto& t = tracks[i];
        bool ok = t.appVol ? (SUCCEEDED(t.appVol->GetMasterVolume(&v)) && SUCCEEDED(t.appVol->GetMute(&mute)))
                           : (t.devVol && SUCCEEDED(t.devVol->GetMasterVolumeLevelScalar(&v)) &&
                              SUCCEEDED(t.devVol->GetMute(&mute)));
        if (ok)
            level(900 + i, 326 + (i - first) * 48, int(round(v * 100)), mute != FALSE,
                  t.active ? L"● " + t.name : t.name, t.active);
    }
    if (tab > 0)
        d.label(22, d.ht - 36, d.w - 44, 24,
                L"Active devices support live volume & mute. Windows routes defaults.", 11, d.muted, false,
                true);
}
