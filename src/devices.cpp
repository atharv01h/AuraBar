#include "devices.h"
#include "notch.h"
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Devices.Radios.h>
#include <winrt/Windows.Networking.Connectivity.h>
#include <winrt/Windows.Media.Control.h>
#include <winrt/Windows.Storage.Streams.h>
Icon decodeCover(IUnknown*);
static Icon art;
Icon albumArt()
{
    return art;
}
namespace
{
unsigned sampleIconAccent(HICON ico)
{
    if (!ico)
        return 0;
    HDC scr = GetDC(nullptr), dc = CreateCompatibleDC(scr);
    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = 16;
    bi.bmiHeader.biHeight = -16;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    void* bits = nullptr;
    HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    unsigned best = 0;
    if (bmp && bits)
    {
        auto old = SelectObject(dc, bmp);
        DrawIconEx(dc, 0, 0, ico, 16, 16, 0, nullptr, DI_NORMAL);
        GdiFlush();
        auto* px = static_cast<const unsigned*>(bits);
        unsigned bestScore = 0;
        for (int i = 0; i < 256; ++i)
        {
            unsigned c = px[i];
            int r = (c >> 16) & 255, g = (c >> 8) & 255, b = c & 255;
            int mx = std::max({r, g, b}), mn = std::min({r, g, b});
            if (mx < 45 || mn > 220)
                continue;
            unsigned score = unsigned((mx - mn) * 2 + mx);
            if (score > bestScore)
            {
                bestScore = score;
                best = (unsigned(r) << 16) | (unsigned(g) << 8) | unsigned(b);
            }
        }
        SelectObject(dc, old);
    }
    if (bmp)
        DeleteObject(bmp);
    DeleteDC(dc);
    ReleaseDC(nullptr, scr);
    return best;
}
} // namespace
void audioOpen(DeviceState&, bool readBrightness);
void audioRead(DeviceState&);
void audioClose();
void audioRebind(HWND);
void audioReleaseBrightness();
int currentLight();
namespace
{
using namespace winrt::Windows::Devices::Radios;
using namespace winrt::Windows::Media::Control;
using namespace winrt::Windows::Networking::Connectivity;
using Manager = GlobalSystemMediaTransportControlsSessionManager;
using Session = GlobalSystemMediaTransportControlsSession;
unsigned generation = 0;
DeviceState state;
Radio wifi{nullptr}, bt{nullptr};
Manager manager{nullptr};
Session session{nullptr};
Manager::CurrentSessionChanged_revoker sessionToken;
Session::MediaPropertiesChanged_revoker titleToken;
Session::PlaybackInfoChanged_revoker playingToken;
Radio::StateChanged_revoker wifiToken, btToken;
constexpr UINT update = WM_APP + 87;
void radioLabels()
{
    auto describe = [](const Radio& r) -> wstring {
        if (!r)
            return L"";
        switch (r.State())
        {
        case RadioState::On:
            return L"On";
        case RadioState::Off:
            return L"Off";
        case RadioState::Disabled:
            return L"Disabled";
        default:
            return L"";
        }
    };
    state.radio = describe(wifi);
    state.bluetooth = describe(bt);
}
winrt::fire_and_forget radios(HWND h, unsigned id)
{
    try
    {
        auto list = co_await Radio::GetRadiosAsync();
        if (id != generation)
            co_return;
        auto changed = [h, id](auto&&, auto&&) { PostMessageW(h, update, id, 0); };
        for (auto r : list)
        {
            if (r.Kind() == RadioKind::WiFi && !wifi)
            {
                wifi = r;
                wifiToken = r.StateChanged(winrt::auto_revoke, changed);
            }
            if (r.Kind() == RadioKind::Bluetooth && !bt)
            {
                bt = r;
                btToken = r.StateChanged(winrt::auto_revoke, changed);
            }
        }
        radioLabels();
        redraw(h);
    }
    catch (...)
    {
    }
}
winrt::fire_and_forget setRadio(HWND h, bool network, unsigned id)
{
    try
    {
        Radio r = network ? wifi : bt;
        if (!r || app.testing)
            co_return;
        auto access = co_await Radio::RequestAccessAsync();
        if (id != generation)
            co_return;
        if (access == RadioAccessStatus::Allowed)
        {
            auto value =
                co_await r.SetStateAsync(r.State() == RadioState::On ? RadioState::Off : RadioState::On);
            if (id != generation)
                co_return;
            if (value == RadioAccessStatus::Allowed)
            {
                radioLabels();
                redraw(h);
                co_return;
            }
        }
    }
    catch (...)
    {
    }
    if (id == generation)
        warn(h, L"Windows did not grant radio control. Use the Windows controls in this panel.");
}
unsigned trackVersion = 0;
winrt::fire_and_forget nowPlaying(HWND h, unsigned id)
{
    auto token = ++trackVersion;
    try
    {
        auto changed = [h, id](auto&&, auto&&) { PostMessageW(h, update, id, 1); };
        if (!manager)
        {
            auto current = co_await Manager::RequestAsync();
            if (id != generation || token != trackVersion)
                co_return;
            manager = current;
            if (!manager)
                co_return;
            sessionToken = manager.CurrentSessionChanged(winrt::auto_revoke, changed);
        }
        titleToken.revoke();
        playingToken.revoke();
        session = manager.GetCurrentSession();
        art.reset();
        state.artAccent = 0;
        state.title.clear();
        state.artist.clear();
        state.playing = false;
        if (session)
        {
            auto item = session;
            titleToken = item.MediaPropertiesChanged(winrt::auto_revoke, changed);
            playingToken = item.PlaybackInfoChanged(winrt::auto_revoke, changed);
            auto info = item.GetPlaybackInfo();
            if (info)
                state.playing =
                    info.PlaybackStatus() == GlobalSystemMediaTransportControlsSessionPlaybackStatus::Playing;
            auto data = co_await item.TryGetMediaPropertiesAsync();
            if (id != generation || token != trackVersion)
                co_return;
            if (data)
            {
                state.title = wstring(data.Title()).substr(0, 160);
                state.artist = wstring(data.Artist()).substr(0, 128);
                redraw(h);
                if (!lite() && data.Thumbnail())
                {
                    auto stream = co_await data.Thumbnail().OpenReadAsync();
                    if (id != generation || token != trackVersion)
                        co_return;
                    if (stream && stream.Size() <= 4 * 1024 * 1024)
                    {
                        art = decodeCover(reinterpret_cast<IUnknown*>(winrt::get_abi(stream)));
                        state.artAccent = sampleIconAccent(art.get());
                    }
                }
            }
        }
        redraw(h);
    }
    catch (...)
    {
    }
}
void linkInfo()
{
    state.link.clear();
    state.signal = -1;
    try
    {
        auto p = NetworkInformation::GetInternetConnectionProfile();
        if (!p)
        {
            state.link = L"No internet profile";
            return;
        }
        if (p.IsWlanConnectionProfile())
        {
            state.link = L"Wi-Fi";
            if (auto level = p.GetSignalBars())
                state.signal = level.Value();
        }
        else if (auto adapter = p.NetworkAdapter(); adapter && adapter.IanaInterfaceType() == 6)
            state.link = L"Ethernet";
        else
            state.link = L"Network";
        state.link += p.GetNetworkConnectivityLevel() == NetworkConnectivityLevel::InternetAccess
                          ? L" connected"
                          : L" · local only";
    }
    catch (...)
    {
    }
}
NetworkInformation::NetworkStatusChanged_revoker networkToken;
    void toggleMedia(int op)
    {
        if (app.testing)
            return;
        if (session)
        {
            try
            {
                if (op < 0)
                    session.TrySkipPreviousAsync();
                else if (op > 0)
                    session.TrySkipNextAsync();
                else
                    session.TryTogglePlayPauseAsync();
                return;
            }
            catch (...)
            {
            }
        }
        keys(op < 0 ? VK_MEDIA_PREV_TRACK : op > 0 ? VK_MEDIA_NEXT_TRACK : VK_MEDIA_PLAY_PAUSE);
    }
} // namespace
bool mediaCommand(int op)
{
    if (app.testing)
        return false;
    toggleMedia(op);
    return true;
}
bool mediaSeek(int seconds)
{
    if (app.testing || !session || seconds < 0)
        return false;
    try
    {
        session.TryChangePlaybackPositionAsync(LONGLONG(seconds) * 10000000LL);
        return true;
    }
    catch (...)
    {
        return false;
    }
}
bool airplaneModeActive()
{
    DWORD val = 0, sz = sizeof val;
    if (RegGetValueW(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\RadioManagement\\SystemRadioState",
                     nullptr, RRF_RT_REG_DWORD, nullptr, &val, &sz) == ERROR_SUCCESS)
        return val != 0;
    return false;
}
void toggleAirplane(HWND h)
{
    if (app.testing)
        return;
    // Standard desktop apps cannot flip the OS SystemRadioState flag directly; toggle accessible radios or open Windows Airplane settings.
    bool turningOff = !airplaneModeActive();
    if (turningOff && !confirm(h, L"Turn off Wi-Fi and Bluetooth radios? System Airplane mode itself is managed in Windows Settings."))
        return;
    if (wifi && (wifi.State() == RadioState::On) == turningOff)
        setRadio(h, true, generation);
    if (bt && (bt.State() == RadioState::On) == turningOff)
        setRadio(h, false, generation);
}
bool deviceNotice(HWND h, WPARAM id, LPARAM data)
{
    if (id != generation)
        return false;
    try
    {
        if (data == 1)
            nowPlaying(h, generation);
        else
        {
            wstring oldBt = state.bluetooth;
            linkInfo();
            radioLabels();
            if (!oldBt.empty() && !state.bluetooth.empty() && oldBt != state.bluetooth)
                notchNotifyDevice(L"Bluetooth",
                                  state.bluetooth == L"On" ? L"Radio turned on" : L"Radio turned off");
            redraw(h);
        }
    }
    catch (...)
    {
    }
    redrawMenuBars();
    redrawNotches();
    return true;
}
DeviceState devices()
{
    state.progress = -1;
    state.positionSec = -1;
    state.durationSec = -1;
    if (session)
        try
        {
            auto t = session.GetTimelineProperties();
            auto length = (t.EndTime() - t.StartTime()).count();
            auto pos = (t.Position() - t.StartTime()).count();
            if (length > 0)
            {
                state.progress = int(std::clamp(100. * pos / length, 0., 100.));
                state.durationSec = int(std::max<LONGLONG>(1, length / 10000000LL));
                state.positionSec = std::clamp(int(pos / 10000000LL), 0, state.durationSec);
            }
        }
        catch (...)
        {
        }
    return state;
}
void closeDevices(bool force)
{
    if (!force && !app.quitting && !app.testing && !lite() && (app.cfg.menuBar || app.cfg.notch) && app.main)
    {
        audioReleaseBrightness();
        audioRebind(app.main);
        return;
    }
    ++generation;
    sessionToken.revoke();
    titleToken.revoke();
    playingToken.revoke();
    wifiToken.revoke();
    btToken.revoke();
    networkToken.revoke();
    session = nullptr;
    manager = nullptr;
    wifi = nullptr;
    bt = nullptr;
    art.reset();
    audioClose();
    state = DeviceState{};
}
void startAmbientDevices(HWND h)
{
    if (!h || app.testing || lite() || !(app.cfg.menuBar || app.cfg.notch))
        return;
    unsigned id = ++generation;
    HWND target = app.main ? app.main : h;
    linkInfo();
    try
    {
        if (!networkToken)
            networkToken = NetworkInformation::NetworkStatusChanged(
                winrt::auto_revoke, [target, id](auto&&) { PostMessageW(target, update, id, 0); });
    }
    catch (...)
    {
    }
    nowPlaying(target, id);
    radios(target, id);
    audioOpen(state, false);
    audioRead(state);
    audioRebind(target);
}
void readDevices(HWND h, bool media)
{
    unsigned id = ++generation;
    HWND target = (!app.testing && !lite() && (app.cfg.menuBar || app.cfg.notch) && app.main) ? app.main : h;
    linkInfo();
    try
    {
        networkToken = NetworkInformation::NetworkStatusChanged(
            winrt::auto_revoke, [target, id](auto&&) { PostMessageW(target, update, id, 0); });
    }
    catch (...)
    {
    }
    nowPlaying(target, id);
    if (!media)
    {
        radios(target, id);
        audioOpen(state, false);
        audioRead(state);
    }
    redraw(h);
}
void pollAudio()
{
    audioRead(state);
}
void checkBrightness()
{
    int b = currentLight();
    if (b >= 0 || state.brightness < 0)
        state.brightness = b;
}
void toggleRadio(HWND h, bool wifiRequest)
{
    setRadio(h, wifiRequest, generation);
}
wstring batteryText()
{
    auto b = queryBattery(false);
    if (!b.present)
        return b.acOnline ? L"AC power" : L"Power settings";
    return to_wstring(b.percent) + L"%" +
           (b.charging     ? L" charging"
            : b.full       ? L" full"
            : b.acOnline   ? L" plugged in"
            : b.saver      ? L" saver"
                           : L" battery");
}
