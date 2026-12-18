#include "devices.h"
#include <mmdeviceapi.h>
#include <wrl.h>
#include <endpointvolume.h>
#include <functiondiscoverykeys_devpkey.h>
#include <wbemidl.h>
#include <comdef.h>
#include <physicalmonitorenumerationapi.h>
#include <highlevelmonitorconfigurationapi.h>
namespace
{
ComPtr<IAudioEndpointVolume> output, microphone;
ComPtr<IAudioMeterInformation> outputMeter, micMeter;
class VolumeListener
    : public Microsoft::WRL::RuntimeClass<Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>,
                                          IAudioEndpointVolumeCallback>
{
  public:
    HWND window = nullptr;
    HRESULT STDMETHODCALLTYPE OnNotify(PAUDIO_VOLUME_NOTIFICATION_DATA) override
    {
        PostMessageW(window, WM_APP + 94, 0, 0);
        return S_OK;
    }
};
ComPtr<VolumeListener> callback;
ComPtr<IWbemServices> service;
wstring monitor;
ComPtr<IWbemClassObject> query(const wchar_t* sql)
{
    ComPtr<IEnumWbemClassObject> rows;
    ComPtr<IWbemClassObject> item;
    if (service && SUCCEEDED(service->ExecQuery(_bstr_t(L"WQL"), _bstr_t(sql),
                                                WBEM_FLAG_FORWARD_ONLY | WBEM_FLAG_RETURN_IMMEDIATELY |
                                                    WBEM_FLAG_ENSURE_LOCATABLE,
                                                nullptr, &rows)))
    {
        ULONG count = 0;
        if (rows->Next(250, 1, &item, &count) != WBEM_S_NO_ERROR || !count)
            item.Reset();
    }
    return item;
}
int readLight()
{
    ComPtr<IWbemLocator> locator;
    if (!service)
    {
        if (FAILED(
                CoCreateInstance(CLSID_WbemLocator, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&locator))) ||
            FAILED(locator->ConnectServer(_bstr_t(L"ROOT\\WMI"), nullptr, nullptr, nullptr, 0, nullptr,
                                          nullptr, &service)))
            return -1;
    }
    // Authenticate only this local WMI COM proxy as the current user.
    if (FAILED(CoSetProxyBlanket(service.Get(), RPC_C_AUTHN_WINNT, RPC_C_AUTHZ_NONE, nullptr,
                                 RPC_C_AUTHN_LEVEL_CALL, RPC_C_IMP_LEVEL_IMPERSONATE, nullptr, EOAC_NONE)))
        return -1;
    auto panel = query(L"SELECT CurrentBrightness,InstanceName FROM WmiMonitorBrightness WHERE Active=TRUE");
    auto control = query(L"SELECT * FROM WmiMonitorBrightnessMethods WHERE Active=TRUE");
    _variant_t value, id, name, other;
    if (panel && control && SUCCEEDED(panel->Get(L"CurrentBrightness", 0, &value, nullptr, nullptr)) &&
        SUCCEEDED(control->Get(L"__RELPATH", 0, &id, nullptr, nullptr)) &&
        SUCCEEDED(panel->Get(L"InstanceName", 0, &name, nullptr, nullptr)) &&
        SUCCEEDED(control->Get(L"InstanceName", 0, &other, nullptr, nullptr)) && id.vt == VT_BSTR &&
        name.vt == VT_BSTR && other.vt == VT_BSTR && !wcscmp(name.bstrVal, other.bstrVal) &&
        value.vt == VT_UI1 && value.bVal <= 100)
    {
        monitor = id.bstrVal;
        return value.bVal;
    }
    return -1;
}
int readDdcci()
{
    HMONITOR mon = MonitorFromPoint(cursor(), MONITOR_DEFAULTTONEAREST);
    DWORD count = 0;
    if (!GetNumberOfPhysicalMonitorsFromHMONITOR(mon, &count) || !count || count > 8)
        return -1;
    vector<PHYSICAL_MONITOR> list(count);
    int pct = -1;
    if (GetPhysicalMonitorsFromHMONITOR(mon, count, list.data()))
    {
        DWORD lo = 0, cur = 0, hi = 0;
        if (GetMonitorBrightness(list[0].hPhysicalMonitor, &lo, &cur, &hi) && hi > lo)
            pct = std::clamp(int(std::round(100.0 * (cur - lo) / (hi - lo))), 0, 100);
        DestroyPhysicalMonitors(count, list.data());
    }
    return pct;
}
bool setDdcci(int percent)
{
    HMONITOR mon = MonitorFromPoint(cursor(), MONITOR_DEFAULTTONEAREST);
    DWORD count = 0;
    if (!GetNumberOfPhysicalMonitorsFromHMONITOR(mon, &count) || !count || count > 8)
        return false;
    vector<PHYSICAL_MONITOR> list(count);
    bool ok = false;
    if (GetPhysicalMonitorsFromHMONITOR(mon, count, list.data()))
    {
        DWORD lo = 0, cur = 0, hi = 0;
        if (GetMonitorBrightness(list[0].hPhysicalMonitor, &lo, &cur, &hi) && hi > lo)
        {
            DWORD target = lo + DWORD(std::round((hi - lo) * std::clamp(percent, 0, 100) / 100.0));
            ok = SetMonitorBrightness(list[0].hPhysicalMonitor, target) != FALSE;
        }
        DestroyPhysicalMonitors(count, list.data());
    }
    return ok;
}
} // namespace
void audioOpen(DeviceState& state, bool readBrightness)
{
    if (!callback)
        callback = Microsoft::WRL::Make<VolumeListener>();
    if (callback)
        callback->window = app.fly ? app.fly : app.main;
    if (!output && !microphone)
    {
        ComPtr<IMMDeviceEnumerator> list;
        if (SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_INPROC_SERVER,
                                       IID_PPV_ARGS(&list))))
        {
            for (auto type : {eRender, eCapture})
            {
                ComPtr<IMMDevice> device;
                if (FAILED(list->GetDefaultAudioEndpoint(type, eConsole, &device)))
                    continue;
                auto& endpoint = type == eRender ? output : microphone;
                if (FAILED(device->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_INPROC_SERVER, nullptr,
                                            reinterpret_cast<void**>(endpoint.ReleaseAndGetAddressOf()))))
                    continue;
                if (callback)
                    endpoint->RegisterControlChangeNotify(callback.Get());
                {
                    ComPtr<IPropertyStore> props;
                    PROPVARIANT v{};
                    if (SUCCEEDED(device->OpenPropertyStore(STGM_READ, &props)) &&
                        SUCCEEDED(props->GetValue(PKEY_Device_FriendlyName, &v)) && v.vt == VT_LPWSTR)
                        (type == eRender ? state.output : state.input) = v.pwszVal;
                    PropVariantClear(&v);
                }
            }
        }
    }
    if (readBrightness)
    {
        try
        {
            int b = readLight();
            if (b < 0)
                b = readDdcci();
            if (b >= 0 || state.brightness < 0)
                state.brightness = b;
        }
        catch (...)
        {
        }
    }
}
void audioRebind(HWND target)
{
    if (callback)
        callback->window = target;
}
void audioReleaseBrightness()
{
    service.Reset();
    monitor.clear();
}
void audioRead(DeviceState& state)
{
    float level = 0;
    BOOL flag = FALSE;
    state.volume = -1;
    if (output && SUCCEEDED(output->GetMasterVolumeLevelScalar(&level)) && SUCCEEDED(output->GetMute(&flag)))
    {
        state.volume = int(std::round(level * 100));
        state.muted = flag != FALSE;
    }
    state.micVolume=microphone&&SUCCEEDED(microphone->GetMasterVolumeLevelScalar(&level))?int(round(level*100)):-1;
    state.micAvailable = microphone && SUCCEEDED(microphone->GetMute(&flag));
    if (state.micAvailable)
        state.micMuted = flag != FALSE;
}
void audioClose()
{
    if (output && callback)
        output->UnregisterControlChangeNotify(callback.Get());
    if (microphone && callback)
        microphone->UnregisterControlChangeNotify(callback.Get());
    callback.Reset();
    outputMeter.Reset();
    micMeter.Reset();
    output.Reset();
    microphone.Reset();
    service.Reset();
    monitor.clear();
}
float audioPeakLevel()
{
    if (app.testing)
        return 0.0f;
    if (!outputMeter)
    {
        ComPtr<IMMDeviceEnumerator> list;
        ComPtr<IMMDevice> dev;
        if (SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_INPROC_SERVER,
                                       IID_PPV_ARGS(&list))) &&
            SUCCEEDED(list->GetDefaultAudioEndpoint(eRender, eConsole, &dev)))
        {
            dev->Activate(__uuidof(IAudioMeterInformation), CLSCTX_INPROC_SERVER, nullptr,
                          reinterpret_cast<void**>(outputMeter.ReleaseAndGetAddressOf()));
        }
    }
    float peak = 0.0f;
    if (outputMeter && SUCCEEDED(outputMeter->GetPeakValue(&peak)))
        return std::clamp(peak, 0.0f, 1.0f);
    return 0.0f;
}
float micPeakLevel()
{
    if (app.testing || lite())
        return 0.0f;
    if (!micMeter)
    {
        ComPtr<IMMDeviceEnumerator> list;
        ComPtr<IMMDevice> dev;
        if (SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_INPROC_SERVER,
                                       IID_PPV_ARGS(&list))) &&
            SUCCEEDED(list->GetDefaultAudioEndpoint(eCapture, eConsole, &dev)))
        {
            dev->Activate(__uuidof(IAudioMeterInformation), CLSCTX_INPROC_SERVER, nullptr,
                          reinterpret_cast<void**>(micMeter.ReleaseAndGetAddressOf()));
        }
    }
    float peak = 0.0f;
    if (micMeter && SUCCEEDED(micMeter->GetPeakValue(&peak)))
        return std::clamp(peak, 0.0f, 1.0f);
    return 0.0f;
}
bool setAudio(int level, bool mic)
{
if(app.testing)return false;
    auto& ep = mic ? microphone : output;
    if (!ep)
        return false;
    BOOL value = 0;
    if (level < 0)
        return SUCCEEDED(ep->GetMute(&value)) && SUCCEEDED(ep->SetMute(!value, nullptr));
    return level <= 100 && SUCCEEDED(ep->SetMasterVolumeLevelScalar(level / 100.f, nullptr));
}
bool setLight(int percent)
{
    if (app.testing || percent < 1 || percent > 100)
        return false;
    if (monitor.empty() || !service)
        return setDdcci(percent);
    try
    {
        ComPtr<IWbemClassObject> method, in, args, result;
        _bstr_t key(L"WmiSetBrightness");
        if (FAILED(
                service->GetObject(_bstr_t(L"WmiMonitorBrightnessMethods"), 0, nullptr, &method, nullptr)) ||
            FAILED(method->GetMethod(key, 0, &in, nullptr)) || !in || FAILED(in->SpawnInstance(0, &args)))
            return false;
        _variant_t timeout(long(0)), level;
        level.vt = VT_UI1;
        level.bVal = BYTE(percent);
        if (FAILED(args->Put(L"Timeout", 0, &timeout, 0)) || FAILED(args->Put(L"Brightness", 0, &level, 0)) ||
            FAILED(service->ExecMethod(_bstr_t(monitor.c_str()), key, 0, nullptr, args.Get(), &result,
                                       nullptr)) ||
            !result)
            return false;
        _variant_t status;
        if (FAILED(result->Get(L"ReturnValue", 0, &status, nullptr, nullptr)) || status.lVal != 0)
            return false;
        return true;
    }
    catch (...)
    {
        return false;
    }
}
int currentLight()
{
    try
    {
        int v = readLight();
        return v >= 0 ? v : readDdcci();
    }
    catch (...)
    {
        return -1;
    }
}
namespace
{
WORD savedGamma[3][256]{};
bool hasSavedGamma = false;
int currentWarmth = 0;

struct MonEnumCtx
{
    vector<DisplayScreen>* out;
    int wmiLevel;
    bool wmiAssigned;
};

BOOL CALLBACK dispEnumProc(HMONITOR m, HDC, LPRECT, LPARAM lp)
{
    auto* ctx = reinterpret_cast<MonEnumCtx*>(lp);
    if (ctx->out->size() >= 8)
        return FALSE;
    MONITORINFOEXW mi{};
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoW(m, &mi))
        return TRUE;

    DisplayScreen ds;
    ds.mon = m;
    ds.deviceName = mi.szDevice;
    ds.primary = (mi.dwFlags & MONITORINFOF_PRIMARY) != 0;
    ds.name = ds.primary ? L"Primary Display" : (L"Display " + to_wstring(ctx->out->size() + 1));

    DISPLAY_DEVICEW dd{};
    dd.cb = sizeof(dd);
    if (EnumDisplayDevicesW(mi.szDevice, 0, &dd, 0) && dd.DeviceString[0])
        ds.name = dd.DeviceString;

    DEVMODEW dm{};
    dm.dmSize = sizeof(dm);
    if (EnumDisplaySettingsExW(mi.szDevice, ENUM_CURRENT_SETTINGS, &dm, 0))
    {
        ds.width = dm.dmPelsWidth;
        ds.height = dm.dmPelsHeight;
        ds.hz = dm.dmDisplayFrequency;
        ds.orient = dm.dmDisplayOrientation;
        for (DWORD mIdx = 0; mIdx < 256; ++mIdx)
        {
            DEVMODEW cand{};
            cand.dmSize = sizeof cand;
            if (!EnumDisplaySettingsExW(mi.szDevice, mIdx, &cand, 0))
                break;
            if (cand.dmPelsWidth == ds.width && cand.dmPelsHeight == ds.height &&
                cand.dmDisplayFrequency >= 40 &&
                std::find(ds.refreshRates.begin(), ds.refreshRates.end(), cand.dmDisplayFrequency) ==
                    ds.refreshRates.end())
                ds.refreshRates.push_back(cand.dmDisplayFrequency);
        }
        std::sort(ds.refreshRates.begin(), ds.refreshRates.end());
    }

    UINT32 pathCount = 0, modeCount = 0;
    if (GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &pathCount, &modeCount) == ERROR_SUCCESS && pathCount)
    {
        vector<DISPLAYCONFIG_PATH_INFO> paths(pathCount);
        vector<DISPLAYCONFIG_MODE_INFO> modes(modeCount);
        if (QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &pathCount, paths.data(), &modeCount, modes.data(), nullptr) ==
            ERROR_SUCCESS)
        {
            for (const auto& p : paths)
            {
                DISPLAYCONFIG_SOURCE_DEVICE_NAME src{};
                src.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME;
                src.header.size = sizeof src;
                src.header.adapterId = p.sourceInfo.adapterId;
                src.header.id = p.sourceInfo.id;
                if (DisplayConfigGetDeviceInfo(&src.header) == ERROR_SUCCESS &&
                    wcscmp(src.viewGdiDeviceName, mi.szDevice) == 0)
                {
                    DISPLAYCONFIG_GET_ADVANCED_COLOR_INFO clr{};
                    clr.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_ADVANCED_COLOR_INFO;
                    clr.header.size = sizeof clr;
                    clr.header.adapterId = p.targetInfo.adapterId;
                    clr.header.id = p.targetInfo.id;
                    if (DisplayConfigGetDeviceInfo(&clr.header) == ERROR_SUCCESS)
                    {
                        ds.hdrSupported = clr.advancedColorSupported != 0;
                        ds.hdrEnabled = clr.advancedColorEnabled != 0;
                    }
                    break;
                }
            }
        }
    }

    if (ds.primary && ctx->wmiLevel >= 0 && !ctx->wmiAssigned)
    {
        ds.brightness = ctx->wmiLevel;
        ds.isWmi = true;
        ctx->wmiAssigned = true;
    }
    else
    {
        DWORD count = 0;
        if (GetNumberOfPhysicalMonitorsFromHMONITOR(m, &count) && count && count <= 8)
        {
            vector<PHYSICAL_MONITOR> pm(count);
            if (GetPhysicalMonitorsFromHMONITOR(m, count, pm.data()))
            {
                DWORD lo = 0, cur = 0, hi = 0;
                if (GetMonitorBrightness(pm[0].hPhysicalMonitor, &lo, &cur, &hi) && hi > lo)
                    ds.brightness = std::clamp(int(std::round(100.0 * (cur - lo) / (hi - lo))), 0, 100);
                DestroyPhysicalMonitors(count, pm.data());
            }
        }
    }
    ctx->out->push_back(std::move(ds));
    return TRUE;
}
} // namespace

vector<DisplayScreen> enumerateDisplays()
{
    vector<DisplayScreen> out;
    int wmi = -1;
    try
    {
        wmi = readLight();
    }
    catch (...)
    {
    }
    MonEnumCtx ctx{&out, wmi, false};
    EnumDisplayMonitors(nullptr, nullptr, dispEnumProc, reinterpret_cast<LPARAM>(&ctx));
    return out;
}

bool setMonitorBrightness(int idx, int percent)
{
    if (app.testing || percent < 1 || percent > 100)
        return false;
    auto list = enumerateDisplays();
    if (idx < 0 || idx >= int(list.size()))
        return false;
    const auto& d = list[idx];
    if (d.isWmi)
        return setLight(percent);
    DWORD count = 0;
    if (!GetNumberOfPhysicalMonitorsFromHMONITOR(d.mon, &count) || !count || count > 8)
        return false;
    vector<PHYSICAL_MONITOR> pm(count);
    bool ok = false;
    if (GetPhysicalMonitorsFromHMONITOR(d.mon, count, pm.data()))
    {
        DWORD lo = 0, cur = 0, hi = 0;
        if (GetMonitorBrightness(pm[0].hPhysicalMonitor, &lo, &cur, &hi) && hi > lo)
        {
            DWORD target = lo + DWORD(std::round((hi - lo) * std::clamp(percent, 0, 100) / 100.0));
            ok = SetMonitorBrightness(pm[0].hPhysicalMonitor, target) != FALSE;
        }
        DestroyPhysicalMonitors(count, pm.data());
    }
    return ok;
}

int warmFilterLevel()
{
    return currentWarmth;
}

bool setWarmFilter(int percent)
{
    if (app.testing)
        return false;
    int clamped = std::clamp(percent, 0, 80);
    HDC dc = GetDC(nullptr);
    if (!dc)
        return false;
    if (!hasSavedGamma)
    {
        if (!GetDeviceGammaRamp(dc, savedGamma))
        {
            ReleaseDC(nullptr, dc);
            return false;
        }
        hasSavedGamma = true;
    }
    bool ok = false;
    if (clamped == 0)
    {
        ok = SetDeviceGammaRamp(dc, savedGamma) != FALSE;
    }
    else
    {
        double f = double(clamped) / 100.0;
        WORD ramp[3][256]{};
        for (int i = 0; i < 256; ++i)
        {
            ramp[0][i] = savedGamma[0][i];
            ramp[1][i] = WORD(std::clamp(std::lround(savedGamma[1][i] * (1.0 - 0.16 * f)), 0L, 65535L));
            ramp[2][i] = WORD(std::clamp(std::lround(savedGamma[2][i] * (1.0 - 0.44 * f)), 0L, 65535L));
        }
        ok = SetDeviceGammaRamp(dc, ramp) != FALSE;
    }
    ReleaseDC(nullptr, dc);
    if (ok)
        currentWarmth = clamped;
    return ok;
}

void restoreGammaRamp()
{
    if (!hasSavedGamma || currentWarmth == 0)
        return;
    if (HDC dc = GetDC(nullptr))
    {
        SetDeviceGammaRamp(dc, savedGamma);
        ReleaseDC(nullptr, dc);
    }
    currentWarmth = 0;
}

bool rotateDisplay90(HWND h, int idx)
{
    if (app.testing)
        return false;
    auto list = enumerateDisplays();
    if (idx < 0 || idx >= int(list.size()))
        return false;
    if (!confirm(h, L"Rotate " + list[idx].name + L" by 90°?"))
        return false;
    DEVMODEW dm{};
    dm.dmSize = sizeof(dm);
    if (!EnumDisplaySettingsExW(list[idx].deviceName.c_str(), ENUM_CURRENT_SETTINGS, &dm, 0))
        return false;
    std::swap(dm.dmPelsWidth, dm.dmPelsHeight);
    dm.dmDisplayOrientation = (dm.dmDisplayOrientation + 1) % 4;
    dm.dmFields = DM_DISPLAYORIENTATION | DM_PELSWIDTH | DM_PELSHEIGHT;
    return ChangeDisplaySettingsExW(list[idx].deviceName.c_str(), &dm, nullptr, CDS_UPDATEREGISTRY, nullptr) ==
           DISP_CHANGE_SUCCESSFUL;
}

bool setHdrEnabled(int idx, bool enable)
{
    if (app.testing)
        return false;
    auto list = enumerateDisplays();
    if (idx < 0 || idx >= int(list.size()) || !list[idx].hdrSupported)
        return false;
    UINT32 pathCount = 0, modeCount = 0;
    if (GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &pathCount, &modeCount) != ERROR_SUCCESS || !pathCount)
        return false;
    vector<DISPLAYCONFIG_PATH_INFO> paths(pathCount);
    vector<DISPLAYCONFIG_MODE_INFO> modes(modeCount);
    if (QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &pathCount, paths.data(), &modeCount, modes.data(), nullptr) !=
        ERROR_SUCCESS)
        return false;
    for (const auto& p : paths)
    {
        DISPLAYCONFIG_SOURCE_DEVICE_NAME src{};
        src.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME;
        src.header.size = sizeof src;
        src.header.adapterId = p.sourceInfo.adapterId;
        src.header.id = p.sourceInfo.id;
        if (DisplayConfigGetDeviceInfo(&src.header) == ERROR_SUCCESS &&
            wcscmp(src.viewGdiDeviceName, list[idx].deviceName.c_str()) == 0)
        {
            DISPLAYCONFIG_SET_ADVANCED_COLOR_STATE st{};
            st.header.type = DISPLAYCONFIG_DEVICE_INFO_SET_ADVANCED_COLOR_STATE;
            st.header.size = sizeof st;
            st.header.adapterId = p.targetInfo.adapterId;
            st.header.id = p.targetInfo.id;
            st.enableAdvancedColor = enable ? TRUE : FALSE;
            return DisplayConfigSetDeviceInfo(&st.header) == ERROR_SUCCESS;
        }
    }
    return false;
}

bool setRefreshRate(HWND h, int idx, DWORD hz)
{
    if (app.testing || hz < 40)
        return false;
    auto list = enumerateDisplays();
    if (idx < 0 || idx >= int(list.size()))
        return false;
    DEVMODEW dm{};
    dm.dmSize = sizeof dm;
    if (!EnumDisplaySettingsExW(list[idx].deviceName.c_str(), ENUM_CURRENT_SETTINGS, &dm, 0))
        return false;
    dm.dmDisplayFrequency = hz;
    dm.dmFields = DM_DISPLAYFREQUENCY;
    if (ChangeDisplaySettingsExW(list[idx].deviceName.c_str(), &dm, nullptr, CDS_TEST, nullptr) !=
        DISP_CHANGE_SUCCESSFUL)
        return false;
    if (!confirm(h, L"Switch " + list[idx].name + L" refresh rate to " + to_wstring(hz) + L" Hz?"))
        return false;
    return ChangeDisplaySettingsExW(list[idx].deviceName.c_str(), &dm, nullptr, CDS_UPDATEREGISTRY, nullptr) ==
           DISP_CHANGE_SUCCESSFUL;
}

bool toggleHighContrast(HWND h)
{
    if (app.testing)
        return false;
    HIGHCONTRASTW hc{sizeof hc};
    if (!SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof hc, &hc, 0))
        return false;
    bool cur = (hc.dwFlags & HCF_HIGHCONTRASTON) != 0;
    if (!confirm(h, cur ? L"Turn off Windows High Contrast?" : L"Enable Windows High Contrast?"))
        return false;
    hc.dwFlags = cur ? (hc.dwFlags & ~HCF_HIGHCONTRASTON) : (hc.dwFlags | HCF_HIGHCONTRASTON);
    return SystemParametersInfoW(SPI_SETHIGHCONTRAST, sizeof hc, &hc, SPIF_UPDATEINIFILE | SPIF_SENDCHANGE) != FALSE;
}
