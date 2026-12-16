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
void audioOpen(DeviceState& state)
{
    callback = Microsoft::WRL::Make<VolumeListener>();
    if (callback)
        callback->window = app.fly;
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
                    (type==eRender?state.output:state.input) = v.pwszVal;
                PropVariantClear(&v);
            }
        }
    }
    try
    {
        state.brightness = readLight();
        if (state.brightness < 0)
            state.brightness = readDdcci();
    }
    catch (...)
    {
        state.brightness = -1;
    }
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
    output.Reset();
    microphone.Reset();
    service.Reset();
    monitor.clear();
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
