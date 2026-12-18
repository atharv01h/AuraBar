#pragma once
#include "app.h"
struct DeviceState
{
    int micVolume=-1, progress=-1, positionSec = -1, durationSec = -1;
    unsigned artAccent = 0;
    int volume = -1, brightness = -1, signal = -1;
    bool muted = false, micAvailable = false, micMuted = false;
    wstring input,output, link, radio, bluetooth, title, artist;
    bool playing = false;
};
struct BatteryInfo
{
    bool present = false, acOnline = false, charging = false, discharging = false;
    bool full = false, critical = false, low = false, saver = false;
    bool overlaySupported = false, balancedPlanActive = false;
    int percent = -1, remainingSeconds = -1, chargeSeconds = -1, rateMw = 0;
    int designedMwh = 0, fullMwh = 0, remainingMwh = 0, healthPercent = -1, cycleCount = 0;
    int powerMode = 1; // 0=efficiency, 1=balanced, 2=performance
    wstring chemistry, planName, statusLabel, timeLabel;
};
BatteryInfo classifyBattery(bool present, int percent, bool acOnline, bool charging, bool discharging,
                            bool criticalFlag, bool lowFlag, bool saverFlag, int remainingSec, int chargeSec,
                            int rateMw, int fullMwh, int remMwh);
BatteryInfo queryBattery(bool includeHardware = false);
bool refreshBatteryState(bool notify, bool* chargingPulse = nullptr);
double batteryPulseProgress();
bool setPowerOverlayMode(int mode);
bool setBatterySaver(bool enable);
void startPowerNotifications(HWND);
void stopPowerNotifications();
DeviceState devices();
bool deviceNotice(HWND, WPARAM, LPARAM);
void startAmbientDevices(HWND);
void readDevices(HWND, bool media);
void closeDevices(bool force = false);
Icon albumArt();
float audioPeakLevel();
void pollAudio();
bool setAudio(int level, bool microphone = false);
bool setLight(int percent);
struct HotspotStatus
{
    bool supported = false, active = false;
    int clients = 0;
    wstring detail;
};
HotspotStatus queryHotspot();
void toggleHotspot(HWND h);
wstring activeWifiDetails();
struct DisplayScreen
{
    wstring name, deviceName;
    int brightness = -1;
    DWORD width = 0, height = 0, hz = 0, orient = 0;
    bool isWmi = false, primary = false, hdrSupported = false, hdrEnabled = false;
    vector<DWORD> refreshRates;
    HMONITOR mon = nullptr;
};
vector<DisplayScreen> enumerateDisplays();
bool setMonitorBrightness(int idx, int percent);
bool setHdrEnabled(int idx, bool enable);
bool setRefreshRate(HWND h, int idx, DWORD hz);
float micPeakLevel();
struct VpnEntry
{
    wstring name;
    bool connected = false;
};
vector<VpnEntry> listVpnConnections();
void connectVpn(HWND h, const wstring& name, bool disconnect);
bool toggleHighContrast(HWND h);
int warmFilterLevel();
bool setWarmFilter(int percent);
void restoreGammaRamp();
bool rotateDisplay90(HWND h, int idx);
void toggleRadio(HWND, bool wifi);
bool mediaCommand(int op); // -1 prev, 0 play/pause, 1 next
bool mediaSeek(int seconds);
bool isWindowsLight();
void setWindowsLight(bool light);
std::optional<bool> nightLightState();
bool airplaneModeActive();
void toggleAirplane(HWND);
wstring batteryText();
wstring clockText(bool seconds = false);
wstring dateText();
void openFly(int mode);
void islandNotice(const wchar_t* title);
void calendarPaint(struct Surface&, int offset);
const wchar_t* networkIcon();
void watchNetwork(HWND);
void captureDesktopScreenshot(HWND);
void systemShortcut(WORD key);
