#include "devices.h"
#include <winioctl.h>
#include <batclass.h>
#include <setupapi.h>
#include <powrprof.h>

namespace
{
constexpr GUID kBatteryDeviceGuid = {0x72631e54, 0x78a4, 0x11d0, {0xbc, 0xf7, 0x00, 0xaa, 0x00, 0xb7, 0xb3, 0x2a}};
BatteryInfo cachedBattery{};
ULONGLONG lastIoctlRead = 0;
ULONGLONG chargePulseUntil = 0;
int prevChargingState = -1;
int prevAcState = -1;
vector<HPOWERNOTIFY> powerNotices;

constexpr GUID kOverlayEfficiency = {0x961cc777, 0x2547, 0x4f9d, {0x81, 0x74, 0x7d, 0x86, 0x18, 0x15, 0x7d, 0x75}};
constexpr GUID kOverlayBalanced = {0, 0, 0, {0, 0, 0, 0, 0, 0, 0, 0}};
constexpr GUID kOverlayPerformance = {0xded574b5, 0x45a0, 0x4f42, {0x87, 0x37, 0x46, 0x34, 0x5c, 0x09, 0xc2, 0x38}};
constexpr GUID kBalancedScheme = {0x381b4222, 0xf694, 0x41f0, {0x96, 0x85, 0xff, 0x5b, 0xb2, 0x60, 0xdf, 0x2e}};
constexpr GUID kSubEnergySaver = {0xde830923, 0xa562, 0x41af, {0xa0, 0x86, 0xe3, 0xa2, 0xc6, 0xba, 0xd2, 0xda}};
constexpr GUID kEsBattThreshold = {0xe69653ca, 0xcf7f, 0x4f05, {0xaa, 0x73, 0xcb, 0x83, 0x3f, 0xa9, 0x0a, 0xd4}};

void queryBatteryHardware(BatteryInfo& out)
{
    HDEVINFO devs = SetupDiGetClassDevsW(&kBatteryDeviceGuid, nullptr, nullptr,
                                         DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (devs == INVALID_HANDLE_VALUE)
        return;

    SP_DEVICE_INTERFACE_DATA did{sizeof(did)};
    DWORD designedSum = 0, fullSum = 0, cyclesMax = 0;
    int estTimeSec = -1;
    wstring chem;
    bool gotInfo = false;

    for (DWORD i = 0; SetupDiEnumDeviceInterfaces(devs, nullptr, &kBatteryDeviceGuid, i, &did); ++i)
    {
        DWORD req = 0;
        SetupDiGetDeviceInterfaceDetailW(devs, &did, nullptr, 0, &req, nullptr);
        if (!req || req > 8192)
            continue;
        vector<BYTE> buf(req);
        auto detail = reinterpret_cast<PSP_DEVICE_INTERFACE_DETAIL_DATA_W>(buf.data());
        detail->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);
        if (!SetupDiGetDeviceInterfaceDetailW(devs, &did, detail, req, &req, nullptr))
            continue;

        HANDLE f = CreateFileW(detail->DevicePath, GENERIC_READ | GENERIC_WRITE,
                               FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                               FILE_ATTRIBUTE_NORMAL, nullptr);
        if (f == INVALID_HANDLE_VALUE)
            continue;

        ULONG wait = 0, tag = 0, ret = 0;
        if (DeviceIoControl(f, IOCTL_BATTERY_QUERY_TAG, &wait, sizeof(wait), &tag, sizeof(tag), &ret, nullptr) &&
            tag != 0)
        {
            BATTERY_QUERY_INFORMATION bqi{};
            bqi.BatteryTag = tag;
            bqi.InformationLevel = BatteryInformation;
            BATTERY_INFORMATION bi{};
            if (DeviceIoControl(f, IOCTL_BATTERY_QUERY_INFORMATION, &bqi, sizeof(bqi), &bi, sizeof(bi), &ret,
                                nullptr))
            {
                gotInfo = true;
                if (bi.DesignedCapacity != BATTERY_UNKNOWN_CAPACITY)
                    designedSum += bi.DesignedCapacity;
                if (bi.FullChargedCapacity != BATTERY_UNKNOWN_CAPACITY)
                    fullSum += bi.FullChargedCapacity;
                if (bi.CycleCount > cyclesMax)
                    cyclesMax = bi.CycleCount;
                if (chem.empty())
                {
                    for (char ch : bi.Chemistry)
                        if (ch > 32 && ch < 127)
                            chem.push_back(wchar_t(ch));
                }
            }

            BATTERY_WAIT_STATUS bws{};
            bws.BatteryTag = tag;
            BATTERY_STATUS bs{};
            if (DeviceIoControl(f, IOCTL_BATTERY_QUERY_STATUS, &bws, sizeof(bws), &bs, sizeof(bs), &ret,
                                nullptr))
            {
                if (bs.PowerState & BATTERY_CHARGING)
                    out.charging = true;
                if (bs.PowerState & BATTERY_DISCHARGING)
                    out.discharging = true;
                if (bs.PowerState & BATTERY_POWER_ON_LINE)
                    out.acOnline = true;
                if (bs.PowerState & BATTERY_CRITICAL)
                    out.critical = true;
                if (bs.Rate != LONG(BATTERY_UNKNOWN_RATE) && out.rateMw == 0)
                    out.rateMw = bs.Rate;

                bqi.InformationLevel = BatteryEstimatedTime;
                bqi.AtRate = (bs.Rate != LONG(BATTERY_UNKNOWN_RATE) && bs.Rate != 0) ? bs.Rate : 0;
                ULONG est = BATTERY_UNKNOWN_TIME;
                if (DeviceIoControl(f, IOCTL_BATTERY_QUERY_INFORMATION, &bqi, sizeof(bqi), &est, sizeof(est),
                                    &ret, nullptr) &&
                    est != BATTERY_UNKNOWN_TIME && est < 360000)
                    estTimeSec = int(est);
            }
        }
        CloseHandle(f);
    }
    SetupDiDestroyDeviceInfoList(devs);

    if (gotInfo)
    {
        out.designedMwh = int(designedSum);
        out.fullMwh = int(fullSum);
        out.cycleCount = int(cyclesMax);
        out.chemistry = chem;
        if (designedSum > 0 && fullSum > 0)
            out.healthPercent = std::clamp(int(std::round(100.0 * fullSum / designedSum)), 1, 100);
    }
    if (estTimeSec >= 0)
    {
        if (out.charging)
            out.chargeSeconds = estTimeSec;
        else if (out.discharging)
            out.remainingSeconds = estTimeSec;
    }
}

void readPowerModes(BatteryInfo& out)
{
    using GetOverlayFn = DWORD(WINAPI*)(GUID*);
    auto mod = GetModuleHandleW(L"powrprof.dll");
    if (!mod)
        mod = LoadLibraryExW(L"powrprof.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (mod)
    {
        auto getActual = reinterpret_cast<GetOverlayFn>(GetProcAddress(mod, "PowerGetActualOverlayScheme"));
        if (!getActual)
            getActual = reinterpret_cast<GetOverlayFn>(GetProcAddress(mod, "PowerGetEffectiveOverlayScheme"));
        GUID ov{};
        if (getActual && getActual(&ov) == ERROR_SUCCESS)
        {
            out.overlaySupported = true;
            if (IsEqualGUID(ov, kOverlayEfficiency))
                out.powerMode = 0;
            else if (IsEqualGUID(ov, kOverlayPerformance))
                out.powerMode = 2;
            else
                out.powerMode = 1;
        }
    }
    GUID* active = nullptr;
    if (PowerGetActiveScheme(nullptr, &active) == ERROR_SUCCESS && active)
    {
        out.balancedPlanActive = IsEqualGUID(*active, kBalancedScheme) != FALSE;
        wchar_t name[256]{};
        DWORD sz = sizeof(name);
        if (PowerReadFriendlyName(nullptr, active, nullptr, nullptr, reinterpret_cast<BYTE*>(name), &sz) ==
            ERROR_SUCCESS)
            out.planName = name;
        LocalFree(active);
    }
}

wstring formatDuration(int seconds)
{
    if (seconds <= 0)
        return L"";
    int mins = (seconds + 30) / 60;
    int hrs = mins / 60;
    int rem = mins % 60;
    if (hrs > 0)
        return to_wstring(hrs) + L" h " + to_wstring(rem) + L" m";
    return to_wstring(std::max(1, mins)) + L" min";
}
} // namespace

BatteryInfo classifyBattery(bool present, int percent, bool acOnline, bool charging, bool discharging,
                            bool criticalFlag, bool lowFlag, bool saverFlag, int remainingSec, int chargeSec,
                            int rateMw, int fullMwh, int remMwh)
{
    BatteryInfo b;
    b.present = present;
    b.percent = present ? std::clamp(percent, 0, 100) : -1;
    b.acOnline = acOnline;
    b.charging = present && charging;
    b.discharging = present && discharging && !b.charging;
    b.saver = saverFlag;
    b.full = present && b.percent >= 100 && acOnline && !b.charging;
    b.critical = present && !b.charging && (criticalFlag || (b.percent >= 0 && b.percent <= 10));
    b.low = present && !b.charging && !b.critical && (lowFlag || (b.percent >= 0 && b.percent <= 20));
    b.remainingSeconds = remainingSec;
    b.chargeSeconds = chargeSec;
    b.rateMw = rateMw;
    b.fullMwh = fullMwh;
    b.remainingMwh = remMwh;

    if (!present)
        b.statusLabel = acOnline ? L"AC power · No battery" : L"No battery detected";
    else if (b.charging)
        b.statusLabel = b.percent >= 100 ? L"Finishing charge" : L"Charging";
    else if (b.full)
        b.statusLabel = L"Fully charged";
    else if (acOnline)
        b.statusLabel = L"Plugged in · Not charging";
    else if (b.saver)
        b.statusLabel = L"On battery · Energy saver";
    else
        b.statusLabel = L"On battery";

    if (b.charging && b.chargeSeconds < 0 && rateMw > 100 && fullMwh > remMwh)
    {
        long long sec = (static_cast<long long>(fullMwh - remMwh) * 3600LL) / rateMw;
        if (sec > 0 && sec < 360000)
            b.chargeSeconds = int(sec);
    }
    if (!b.charging && !acOnline && b.remainingSeconds < 0 && rateMw < -100 && remMwh > 0)
    {
        long long sec = (static_cast<long long>(remMwh) * 3600LL) / (-rateMw);
        if (sec > 0 && sec < 360000)
            b.remainingSeconds = int(sec);
    }

    if (!present)
        b.timeLabel = L"Desktop or external power source";
    else if (b.charging)
        b.timeLabel = b.chargeSeconds > 0 ? formatDuration(b.chargeSeconds) + L" until full"
                                          : L"Calculating time to full";
    else if (b.full)
        b.timeLabel = L"Battery is at 100%";
    else if (acOnline)
        b.timeLabel = L"Connected to AC power";
    else
        b.timeLabel = b.remainingSeconds > 0 ? formatDuration(b.remainingSeconds) + L" remaining"
                                             : L"Estimating battery life";
    return b;
}

BatteryInfo queryBattery(bool includeHardware)
{
    SYSTEM_POWER_STATUS ps{};
    bool okPs = GetSystemPowerStatus(&ps) != FALSE;

    SYSTEM_BATTERY_STATE sbs{};
    bool okNt = CallNtPowerInformation(SystemBatteryState, nullptr, 0, &sbs, sizeof(sbs)) == 0;

    bool present = okNt ? (sbs.BatteryPresent != FALSE)
                        : (okPs && ps.BatteryFlag != 128 && ps.BatteryLifePercent <= 100);
    int pct = okPs && ps.BatteryLifePercent <= 100 ? int(ps.BatteryLifePercent)
              : (okNt && sbs.MaxCapacity > 0)
                  ? std::clamp(int(std::round(100.0 * sbs.RemainingCapacity / sbs.MaxCapacity)), 0, 100)
                  : -1;
    bool ac = okNt ? (sbs.AcOnLine != FALSE) : (okPs && ps.ACLineStatus == 1);
    bool charging = (okNt && sbs.Charging != FALSE) || (okPs && ps.BatteryFlag != 255 && (ps.BatteryFlag & 8));
    bool discharging = (okNt && sbs.Discharging != FALSE) || (!ac && present && !charging);
    bool critical = okPs && ps.BatteryFlag != 255 && (ps.BatteryFlag & 4);
    bool low = okPs && ps.BatteryFlag != 255 && (ps.BatteryFlag & 2);
    bool saver = okPs && (ps.SystemStatusFlag != 0);

    int remSec = (okPs && ps.BatteryLifeTime != DWORD(-1)) ? int(ps.BatteryLifeTime)
                 : (okNt && !charging && sbs.EstimatedTime != DWORD(-1) && sbs.EstimatedTime < 360000)
                     ? int(sbs.EstimatedTime)
                     : -1;
    int chgSec = (okNt && charging && sbs.EstimatedTime != DWORD(-1) && sbs.EstimatedTime < 360000)
                     ? int(sbs.EstimatedTime)
                     : -1;
    int rate = okNt && sbs.Rate != LONG(BATTERY_UNKNOWN_RATE) ? int(sbs.Rate) : 0;
    int fullMwh = okNt ? int(sbs.MaxCapacity) : 0;
    int remMwh = okNt ? int(sbs.RemainingCapacity) : 0;

    BatteryInfo next =
        classifyBattery(present, pct, ac, charging, discharging, critical, low, saver, remSec, chgSec, rate,
                        fullMwh, remMwh);

    ULONGLONG now = GetTickCount64();
    if (includeHardware && present && (lastIoctlRead == 0 || now - lastIoctlRead > 15000))
    {
        lastIoctlRead = now;
        queryBatteryHardware(next);
        // Re-apply time labels if IOCTL refined chargeSeconds / remainingSeconds
        if (next.charging && next.chargeSeconds > 0)
            next.timeLabel = formatDuration(next.chargeSeconds) + L" until full";
        else if (!next.charging && !next.acOnline && next.remainingSeconds > 0)
            next.timeLabel = formatDuration(next.remainingSeconds) + L" remaining";
    }
    else if (cachedBattery.present && cachedBattery.designedMwh > 0)
    {
        next.designedMwh = cachedBattery.designedMwh;
        next.fullMwh = std::max(next.fullMwh, cachedBattery.fullMwh);
        next.cycleCount = cachedBattery.cycleCount;
        next.healthPercent = cachedBattery.healthPercent;
        next.chemistry = cachedBattery.chemistry;
    }
    if (includeHardware)
        readPowerModes(next);
    else
    {
        next.powerMode = cachedBattery.powerMode;
        next.overlaySupported = cachedBattery.overlaySupported;
        next.balancedPlanActive = cachedBattery.balancedPlanActive;
        next.planName = cachedBattery.planName;
    }

    cachedBattery = next;
    return cachedBattery;
}

bool refreshBatteryState(bool notify, bool* chargingPulse)
{
    int oldChg = prevChargingState;
    int oldAc = prevAcState;
    auto b = queryBattery(false);
    int curChg = b.charging ? 1 : 0;
    int curAc = b.acOnline ? 1 : 0;
    bool changed = (oldChg != curChg) || (oldAc != curAc);
    if (notify && oldAc >= 0 && (curAc != oldAc || (curChg && !oldChg)))
    {
        chargePulseUntil = GetTickCount64() + 520;
        if (chargingPulse)
            *chargingPulse = true;
    }
    prevChargingState = curChg;
    prevAcState = curAc;
    return changed;
}

double batteryPulseProgress()
{
    auto now = GetTickCount64();
    if (now >= chargePulseUntil)
        return 0.0;
    return double(chargePulseUntil - now) / 520.0;
}

bool setPowerOverlayMode(int mode)
{
    if (app.testing || mode < 0 || mode > 2)
        return false;
    using SetOverlayFn = DWORD(WINAPI*)(const GUID*);
    auto mod = GetModuleHandleW(L"powrprof.dll");
    if (!mod)
        mod = LoadLibraryExW(L"powrprof.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!mod)
        return false;
    auto setOverlay = reinterpret_cast<SetOverlayFn>(GetProcAddress(mod, "PowerSetActiveOverlayScheme"));
    if (!setOverlay)
        return false;
    const GUID* target = mode == 0 ? &kOverlayEfficiency : mode == 2 ? &kOverlayPerformance : &kOverlayBalanced;
    if (setOverlay(target) != ERROR_SUCCESS)
        return false;
    lastIoctlRead = 0;
    queryBattery(true);
    return true;
}

bool setBatterySaver(bool enable)
{
    if (app.testing)
        return false;
    GUID* active = nullptr;
    if (PowerGetActiveScheme(nullptr, &active) != ERROR_SUCCESS || !active)
        return false;
    DWORD threshold = enable ? 100 : 20;
    DWORD rc = PowerWriteDCValueIndex(nullptr, active, &kSubEnergySaver, &kEsBattThreshold, threshold);
    if (rc == ERROR_SUCCESS)
        rc = PowerSetActiveScheme(nullptr, active);
    LocalFree(active);
    if (rc == ERROR_SUCCESS)
    {
        queryBattery(false);
        return true;
    }
    return false;
}

void startPowerNotifications(HWND h)
{
    stopPowerNotifications();
    if (!h)
        return;
    for (const GUID* g : {&GUID_ACDC_POWER_SOURCE, &GUID_BATTERY_PERCENTAGE_REMAINING,
                          &GUID_POWER_SAVING_STATUS, &GUID_CONSOLE_DISPLAY_STATE})
    {
        if (auto n = RegisterPowerSettingNotification(h, g, DEVICE_NOTIFY_WINDOW_HANDLE))
            powerNotices.push_back(n);
    }
    refreshBatteryState(false, nullptr);
}

void stopPowerNotifications()
{
    for (auto n : powerNotices)
        UnregisterPowerSettingNotification(n);
    powerNotices.clear();
}

