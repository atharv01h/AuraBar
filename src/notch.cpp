#include "notch.h"
#include "clip.h"
#include "devices.h"
#include "experience.h"
#include "hub.h"
#include "motion.h"
#include "telemetry.h"
#include "ui.h"
#include <shlobj.h>
#include <shellapi.h>
#include <algorithm>
#include <array>
#include <cmath>

namespace
{
constexpr UINT kAnimTimer = 50;
constexpr UINT kAudioTimer = 51;
constexpr UINT kPeekTimer = 52;
constexpr UINT kExpandPollTimer = 53;
constexpr UINT kPrivacyNotifyMsg = WM_APP + 96;

enum NotchTab
{
    TabMedia = 0,
    TabFocus = 1,
    TabVault = 2,
    TabClip = 3,
    TabSystem = 4,
    TabAlerts = 5
};

struct PrivacySnapshot
{
    bool micActive = false;
    bool camActive = false;
    wstring micApp;
    wstring camApp;
};

struct DownloadItem
{
    wstring name;
    ULONGLONG bytes = 0;
};

struct PeekAlert
{
    wstring glyph;
    wstring title;
    wstring subtitle;
    int percent = -1;
    unsigned tint = 0;
    ULONGLONG until = 0;
    bool urgent = false;
};

struct NotchWnd
{
    HWND h = nullptr;
    HMONITOR monitor = nullptr;
    RECT monRect{};
    int dpi = 96;
    HitMap hits;
    POINT pointer{-1, -1};
    bool hovered = false;
    bool suppressed = false;
    bool settled = true;
    motion::Spring wSpr{204.0};
    motion::Spring hSpr{28.0};
    motion::Clock clk;
};

vector<std::unique_ptr<NotchWnd>> notches;
NotchMode currentMode = NotchMode::Compact;
NotchTab activeTab = TabMedia;
PeekAlert peekAlert;
PrivacySnapshot privacyState;
vector<DownloadItem> activeDownloads;
std::array<float, 12> eqBars{};
SystemTelemetry cachedTel;
int cachedCpuPct = 0;
int cachedRamPct = 0;
wstring cachedRamLabel;
int dragVaultIdx = -1;
POINT dragStartPt{};
RECT mediaScrubRectDip{};
bool lowBatteryDismissed = false;
bool lastLowState = false;
ULONGLONG chargeWaveUntil = 0;
GlassShape notchShape()
{
    return (app.cfg.signatureCurve && app.cfg.notchStyle != 1 && !lite()) ? GlassShape::SculptedNotch
                                                                           : GlassShape::Rounded;
}

// Privacy registry event watchers (0% idle CPU)
HKEY hMicKey = nullptr, hCamKey = nullptr;
HANDLE hMicEvt = nullptr, hCamEvt = nullptr;
HANDLE hMicWait = nullptr, hCamWait = nullptr;
HANDLE hDlWait = nullptr;

wstring friendlyProcessLeaf(const wstring& rawKey)
{
    wstring s = rawKey;
    for (auto& ch : s)
        if (ch == L'#')
            ch = L'\\';
    auto pos = s.find_last_of(L'\\');
    if (pos != wstring::npos)
        s = s.substr(pos + 1);
    auto uPos = s.find(L'_');
    if (uPos != wstring::npos && rawKey.find(L'#') == wstring::npos)
        s = s.substr(0, uPos);
    if (lower(s).ends_with(L".exe"))
        s.resize(s.size() - 4);
    if (s.size() > 18)
        s.resize(18);
    if (!s.empty())
        s[0] = towupper(s[0]);
    return s;
}

bool scanCapabilityTree(HKEY root, const wchar_t* sub, wstring& outApp)
{
    HKEY key = nullptr;
    if (RegOpenKeyExW(root, sub, 0, KEY_READ, &key) != ERROR_SUCCESS)
        return false;
    wchar_t name[256]{};
    DWORD idx = 0;
    bool found = false;
    for (DWORD i = 0; i < 48; ++i)
    {
        DWORD len = DWORD(std::size(name));
        if (RegEnumKeyExW(key, idx++, name, &len, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS)
            break;
        if (_wcsicmp(name, L"NonPackaged") == 0)
        {
            wstring nested = wstring(sub) + L"\\NonPackaged";
            if (scanCapabilityTree(root, nested.c_str(), outApp))
            {
                found = true;
                break;
            }
            continue;
        }
        HKEY child = nullptr;
        if (RegOpenKeyExW(key, name, 0, KEY_READ, &child) == ERROR_SUCCESS)
        {
            ULONGLONG start = 0, stop = 1;
            DWORD sz1 = sizeof start, sz2 = sizeof stop;
            if (RegQueryValueExW(child, L"LastUsedTimeStart", nullptr, nullptr, reinterpret_cast<BYTE*>(&start), &sz1) ==
                    ERROR_SUCCESS &&
                RegQueryValueExW(child, L"LastUsedTimeStop", nullptr, nullptr, reinterpret_cast<BYTE*>(&stop), &sz2) ==
                    ERROR_SUCCESS &&
                start > 0 && stop == 0)
            {
                outApp = friendlyProcessLeaf(name);
                found = true;
            }
            RegCloseKey(child);
            if (found)
                break;
        }
    }
    RegCloseKey(key);
    return found;
}

void refreshPrivacy()
{
    if (!(app.cfg.notchFeatures & NotchPrivacy))
    {
        privacyState = {};
        return;
    }
    PrivacySnapshot next;
    next.micActive = scanCapabilityTree(
        HKEY_CURRENT_USER,
        L"Software\\Microsoft\\Windows\\CurrentVersion\\CapabilityAccessManager\\ConsentStore\\microphone",
        next.micApp);
    next.camActive = scanCapabilityTree(
        HKEY_CURRENT_USER,
        L"Software\\Microsoft\\Windows\\CurrentVersion\\CapabilityAccessManager\\ConsentStore\\webcam",
        next.camApp);
    privacyState = std::move(next);
}

VOID CALLBACK onPrivacyRegChange(PVOID, BOOLEAN)
{
    if (hMicKey && hMicEvt)
        RegNotifyChangeKeyValue(hMicKey, TRUE, REG_NOTIFY_CHANGE_LAST_SET | REG_NOTIFY_CHANGE_NAME, hMicEvt, TRUE);
    if (hCamKey && hCamEvt)
        RegNotifyChangeKeyValue(hCamKey, TRUE, REG_NOTIFY_CHANGE_LAST_SET | REG_NOTIFY_CHANGE_NAME, hCamEvt, TRUE);
    if (app.main)
        PostMessageW(app.main, kPrivacyNotifyMsg, 0, 0);
}

void startPrivacyWatchers()
{
    if (app.testing || hMicWait || !(app.cfg.notchFeatures & NotchPrivacy))
        return;
    if (RegOpenKeyExW(
            HKEY_CURRENT_USER,
            L"Software\\Microsoft\\Windows\\CurrentVersion\\CapabilityAccessManager\\ConsentStore\\microphone", 0,
            KEY_NOTIFY, &hMicKey) == ERROR_SUCCESS)
    {
        hMicEvt = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (hMicEvt &&
            RegNotifyChangeKeyValue(hMicKey, TRUE, REG_NOTIFY_CHANGE_LAST_SET | REG_NOTIFY_CHANGE_NAME, hMicEvt,
                                    TRUE) == ERROR_SUCCESS)
        {
            RegisterWaitForSingleObject(&hMicWait, hMicEvt, onPrivacyRegChange, nullptr, INFINITE, WT_EXECUTEDEFAULT);
        }
    }
    if (RegOpenKeyExW(
            HKEY_CURRENT_USER,
            L"Software\\Microsoft\\Windows\\CurrentVersion\\CapabilityAccessManager\\ConsentStore\\webcam", 0,
            KEY_NOTIFY, &hCamKey) == ERROR_SUCCESS)
    {
        hCamEvt = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (hCamEvt &&
            RegNotifyChangeKeyValue(hCamKey, TRUE, REG_NOTIFY_CHANGE_LAST_SET | REG_NOTIFY_CHANGE_NAME, hCamEvt,
                                    TRUE) == ERROR_SUCCESS)
        {
            RegisterWaitForSingleObject(&hCamWait, hCamEvt, onPrivacyRegChange, nullptr, INFINITE, WT_EXECUTEDEFAULT);
        }
    }
    refreshPrivacy();
}

void scanDownloads(bool force = false)
{
    if (!(app.cfg.notchFeatures & NotchDownloads) || app.testing)
    {
        activeDownloads.clear();
        return;
    }
    auto dlPath = known(FOLDERID_Downloads);
    if (!local(dlPath))
        return;
    if (!hDlWait)
    {
        hDlWait = FindFirstChangeNotificationW(dlPath.c_str(), FALSE, FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_SIZE);
        force = true;
    }
    if (!force && hDlWait && WaitForSingleObject(hDlWait, 0) != WAIT_OBJECT_0)
        return;
    if (hDlWait)
        FindNextChangeNotification(hDlWait);

    activeDownloads.clear();
    WIN32_FIND_DATAW fd{};
    HANDLE ff = FindFirstFileW((dlPath + L"\\*").c_str(), &fd);
    if (ff == INVALID_HANDLE_VALUE)
        return;
    int scanned = 0;
    do
    {
        if (scanned++ > 48)
            break;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
            continue;
        wstring fn = lower(fd.cFileName);
        if (fn.ends_with(L".crdownload") || fn.ends_with(L".part") || fn.ends_with(L".tmp") || fn.ends_with(L".opdownload"))
        {
            ULONGLONG sz = (ULONGLONG(fd.nFileSizeHigh) << 32) | fd.nFileSizeLow;
            activeDownloads.push_back({fd.cFileName, sz});
            if (activeDownloads.size() >= 4)
                break;
        }
    } while (FindNextFileW(ff, &fd));
    FindClose(ff);
}

void updateSystemTelemetry(bool heavy = true)
{
    if (!(app.cfg.notchFeatures & NotchTelemetry))
        return;
    cachedTel = readTelemetry(heavy);
    cachedCpuPct = cachedTel.cpuPct;
    cachedRamPct = cachedTel.ramPct;
    wchar_t buf[64]{};
    swprintf_s(buf, L"%.1f/%.0f GB", cachedTel.ramUsedGb, cachedTel.ramTotalGb);
    cachedRamLabel = buf;
}

void targetGeometryDip(NotchWnd& nw, int& outW, int& outH, int& outYOffsetDip, int& outRadiusDip)
{
    (void)nw;
    bool menuDocked = app.cfg.menuBar && app.cfg.notchStyle != 1;
    bool bezelMode = app.cfg.notchStyle == 2;
    outYOffsetDip = (bezelMode || menuDocked || app.cfg.signatureCurve) ? 0 : 7;
    int sz = std::clamp(app.cfg.notchSize, 0, 2);

    if (currentMode == NotchMode::Expanded)
    {
        outW = sz == 0 ? 500 : sz == 2 ? 628 : 564;
        outH = sz == 0 ? 182 : sz == 2 ? 206 : 194;
        outRadiusDip = 22;
        return;
    }
    if (currentMode == NotchMode::Peek)
    {
        outW = 352;
        outH = 56;
        outRadiusDip = 18;
        return;
    }
    auto ds = devices();
    auto act = activitySummary();
    auto bat = queryBattery(false);
    bool hasMusic = ds.playing && (app.cfg.notchFeatures & NotchMedia);
    bool hasTimer = (act.timerRunning || act.watchRunning) && (app.cfg.notchFeatures & NotchTimer);
    bool hasPriv = (privacyState.micActive || privacyState.camActive) && (app.cfg.notchFeatures & NotchPrivacy);
    bool hasLowBat = bat.present && !bat.charging && !bat.acOnline && bat.percent <= 15 && !lowBatteryDismissed;
    int baseW = sz == 0 ? 206 : sz == 2 ? 260 : 232;
    outW = baseW + (hasMusic ? 24 : 0) + (hasTimer ? 22 : 0) + (hasPriv ? 14 : 0) + (hasLowBat ? 20 : 0);
    outW = std::clamp(outW, baseW, baseW + 52);
    outH = app.cfg.signatureCurve ? (menuDocked ? 34 : 36) : (menuDocked ? 27 : 31);
    outRadiusDip = 16;
}

void applyGeometry(NotchWnd& nw, bool animate)
{
    int tw = 204, th = 28, ty = 0, trad = 15;
    targetGeometryDip(nw, tw, th, ty, trad);

    if (!animate || !motionEnabled())
    {
        nw.wSpr.snap(double(tw));
        nw.hSpr.snap(double(th));
        nw.settled = true;
        KillTimer(nw.h, kAnimTimer);
    }
    else
    {
        nw.wSpr.target = double(tw);
        nw.hSpr.target = double(th);
        double kStiff = 280.0, kDamp = 24.0;
        motion::springParams(app.cfg.stiffness, app.cfg.motion, app.cfg.easing, kStiff, kDamp);
        nw.wSpr.stiffness = kStiff;
        nw.wSpr.damping = kDamp;
        nw.hSpr.stiffness = kStiff;
        nw.hSpr.damping = kDamp;
        nw.settled = false;
        nw.clk.reset();
        SetTimer(nw.h, kAnimTimer, frameMs(nw.h), nullptr);
    }

    int curW = scale(int(std::lround(nw.wSpr.value)), nw.dpi);
    int curH = scale(int(std::lround(nw.hSpr.value)), nw.dpi);
    int x = nw.monRect.left + (width(nw.monRect) - curW) / 2;
    int y = nw.monRect.top + scale(ty, nw.dpi);
    SetWindowPos(nw.h, HWND_TOPMOST, x, y, curW, curH, SWP_NOACTIVATE | (nw.suppressed ? 0 : SWP_SHOWWINDOW));
    shape(nw.h, scale(trad, nw.dpi), lite() ? 100 : std::max(88, app.cfg.opacity), notchShape());
    redraw(nw.h);
}

void stepAnimations(NotchWnd& nw)
{
    double dt = nw.clk.tick();
    bool activeW = nw.wSpr.step(dt);
    bool activeH = nw.hSpr.step(dt);
    bool done = (!activeW && !activeH) ||
                (std::abs(nw.wSpr.target - nw.wSpr.value) < 0.35 &&
                 std::abs(nw.hSpr.target - nw.hSpr.value) < 0.35);

    int tw = 204, th = 28, ty = 0, trad = 15;
    targetGeometryDip(nw, tw, th, ty, trad);
    if (done)
    {
        nw.wSpr.snap(nw.wSpr.target);
        nw.hSpr.snap(nw.hSpr.target);
        nw.settled = true;
        KillTimer(nw.h, kAnimTimer);
    }
    int curW = scale(int(std::lround(nw.wSpr.value)), nw.dpi);
    int curH = scale(int(std::lround(nw.hSpr.value)), nw.dpi);
    int x = nw.monRect.left + (width(nw.monRect) - curW) / 2;
    int y = nw.monRect.top + scale(ty, nw.dpi);
    SetWindowPos(nw.h, HWND_TOPMOST, x, y, curW, curH, SWP_NOACTIVATE);
    shape(nw.h, scale(trad, nw.dpi), lite() ? 100 : std::max(88, app.cfg.opacity), notchShape());
    redraw(nw.h);
}

void syncAudioTimer(NotchWnd& nw)
{
    bool gamingPaused = nw.suppressed || (app.cfg.gamingAutoPause && anyBarSuppressed());
    auto ds = devices();
    auto act = activitySummary();
    bool needAudio = (ds.playing && (app.cfg.notchFeatures & NotchMedia)) && !gamingPaused && !app.testing && !lite();
    if (needAudio)
        SetTimer(nw.h, kAudioTimer, currentMode == NotchMode::Compact ? 90 : 48, nullptr);
    else
        KillTimer(nw.h, kAudioTimer);

    bool needTick = (currentMode == NotchMode::Expanded || act.timerRunning || act.watchRunning) && !gamingPaused && !app.testing;
    if (needTick)
        SetTimer(nw.h, kExpandPollTimer, act.watchRunning ? 200 : 1000, nullptr);
    else
        KillTimer(nw.h, kExpandPollTimer);
}

wstring fmtSec(int s)
{
    wchar_t b[24]{};
    swprintf_s(b, L"%02d:%02d", s / 60, s % 60);
    return b;
}

wstring fmtSw(ULONGLONG ms)
{
    int tenths = int((ms / 100) % 10);
    int sec = int((ms / 1000) % 60);
    int min = int(ms / 60000);
    wchar_t b[32]{};
    swprintf_s(b, L"%02d:%02d.%d", min, sec, tenths);
    return b;
}

void paintCompact(NotchWnd& nw, Surface& d)
{
    auto& c = d.c;
    int w = d.w, h = d.ht;
    auto ds = devices();
    auto act = activitySummary();
    auto bat = queryBattery(false);
    ULONGLONG now = GetTickCount64();

    // Bezel aesthetic border
    bool bezel = app.cfg.notchStyle == 2;
    bool sculpted = notchShape() == GlassShape::SculptedNotch;
    if (bezel)
        d.rect(0, 0, w, h, 0x05070c, 15, 0, 225);
    if (!sculpted)
        d.rect(1, 0, w - 2, h - 1, d.line, 15, 1, bezel ? 110 : 150);

    d.hit.add(1, {0, 0, scale(w, nw.dpi), scale(h, nw.dpi)});

    int lx = sculpted ? 20 : 10;
    // Camera / Mic hardware privacy dots
    if (app.cfg.notchFeatures & NotchPrivacy)
    {
        if (privacyState.camActive)
        {
            d.ellipse(lx, h / 2 - 4, 8, 8, 0x34c759, 0, 250);
            lx += 12;
        }
        if (privacyState.micActive)
        {
            d.ellipse(lx, h / 2 - 4, 8, 8, 0xff9f0a, 0, 250);
            lx += 12;
        }
    }

    // Left badge: Mini album art OR Timer OR Download icon OR AuraNotch dot
    if ((app.cfg.notchFeatures & NotchMedia) && (ds.playing || !ds.title.empty()))
    {
        if (auto art = albumArt())
        {
            d.keep.push_back(art);
            d.g.icon(d.r(lx, (h - 18) / 2, 18, 18), art.get());
        }
        else
            d.glyph(lx, (h - 18) / 2, 18, L"\uE8D6", 12, c.accent);
        lx += 22;
    }
    else if ((app.cfg.notchFeatures & NotchTimer) && (act.timerRunning || act.watchRunning))
    {
        d.glyph(lx, (h - 18) / 2, 18, L"\uE916", 12, c.accent);
        lx += 20;
    }
    else if (!activeDownloads.empty())
    {
        d.glyph(lx, (h - 18) / 2, 18, L"\uE896", 12, 0x38bdf8);
        lx += 20;
    }
    else
    {
        d.ellipse(lx + 1, h / 2 - 4, 8, 8, 0x34d399, 0, 235);
        lx += 13;
    }

    // Right status indicator
    int rx = w - (sculpted ? 20 : 10);
    bool chgWave = now < chargeWaveUntil;
    bool lowBat = bat.present && !bat.charging && !bat.acOnline && bat.percent <= 15 && !lowBatteryDismissed;
    if ((app.cfg.notchFeatures & NotchMedia) && ds.playing)
    {
        d.waveform(rx - 32, (h - 14) / 2, 32, 14, eqBars.data(), 6, true);
        rx -= 36;
    }
    else if ((app.cfg.notchFeatures & NotchTimer) && act.timerRunning)
    {
        wstring t = fmtSec(act.timerSecondsLeft);
        d.label(rx - 44, 2, 44, h - 4, t, 11, c.accent, true, true);
        rx -= 48;
    }
    else if ((app.cfg.notchFeatures & NotchPower) && (chgWave || lowBat || bat.charging))
    {
        unsigned col = (chgWave || bat.charging) ? 0x34d399 : 0xff453a;
        wstring s = to_wstring(std::max(0, bat.percent)) + L"%";
        d.label(rx - 46, 2, 32, h - 4, s, 11, col, true, true);
        d.glyph(rx - 16, (h - 16) / 2, 16, L"\uE945", 11, col);
        rx -= 50;
    }

    // Center micro label: lifted cleanly above the bottom Aura Diamond when sculpted
    int midW = rx - lx - 4;
    if (midW > 24)
    {
        wstring mid = (!ds.title.empty() && (app.cfg.notchFeatures & NotchMedia)) ? ds.title
                      : !activeDownloads.empty()                                 ? L"Downloading…"
                      : act.focusActive                                          ? L"Focus"
                      : act.unreadNotes > 0 ? to_wstring(act.unreadNotes) + L" new"
                                            : (clockText(false) + L"  " + dateText());
        int lblH = sculpted ? h - 11 : h - 4;
        d.label(lx + 2, 1, midW, lblH, mid, 11, nw.hovered ? c.accent : c.fg, true, true);
    }
}

void paintPeek(NotchWnd& nw, Surface& d)
{
    auto& c = d.c;
    int w = d.w, h = d.ht;
    d.rect(1, 1, w - 2, h - 2, peekAlert.urgent ? 0xff453a : d.line, 18, 1);
    d.hit.add(1, {0, 0, scale(w - 38, nw.dpi), scale(h, nw.dpi)});

    unsigned ink = peekAlert.tint ? peekAlert.tint : c.accent;
    d.rect(10, 9, 36, 36, blend(c.bg, ink, 24), 12);
    d.glyph(10, 9, 36, peekAlert.glyph.empty() ? L"\uE946" : peekAlert.glyph, 17, ink);

    if (peekAlert.percent >= 0)
    {
        d.label(54, 7, w - 108, 20, peekAlert.title, 13, c.fg, true);
        d.rect(54, 32, w - 134, 6, d.line, 3);
        if (peekAlert.percent > 0)
            d.rect(54, 32, std::max(4, (w - 134) * std::clamp(peekAlert.percent, 0, 100) / 100), 6, ink, 3);
        d.label(w - 74, 24, 38, 20, to_wstring(std::clamp(peekAlert.percent, 0, 100)) + L"%", 11, ink, true, true);
    }
    else
    {
        d.label(54, 7, w - 98, 20, peekAlert.title, 13, c.fg, true);
        d.label(54, 27, w - 98, 18, peekAlert.subtitle, 11, d.muted);
    }

    // Dismiss X button
    d.button(91, w - 34, 13, 24, 28, L"\uE711", false, true, 11);
}

void paintExpanded(NotchWnd& nw, Surface& d)
{
    (void)nw;
    auto& c = d.c;
    int w = d.w, h = d.ht;
    bool sculpted = notchShape() == GlassShape::SculptedNotch;
    if (!sculpted)
        d.rect(1, 1, w - 2, h - 2, d.line, 22, 1);

    // Header Switcher Tabs + Privacy Indicator + Collapse button
    const wchar_t* tabs[] = {L"Media", L"Focus", L"Vault", L"Clips", L"System", L"Alerts"};
    int tx = 18;
    for (int i = 0; i < 6; ++i)
    {
        int tw = i == 4 ? 58 : 50;
        d.button(200 + i, tx, 10, tw, 24, tabs[i], int(activeTab) == i, false, 11);
        tx += tw + 4;
    }

    // Live Hardware Privacy Pill in header
    if ((app.cfg.notchFeatures & NotchPrivacy) && (privacyState.camActive || privacyState.micActive))
    {
        bool cam = privacyState.camActive;
        unsigned pcol = cam ? 0x34d399 : 0xff9f0a;
        int px0 = tx + 2;
        int pw = std::max(0, w - 44 - px0);
        if (pw >= 52)
        {
            pw = std::min(pw, 96);
            d.rect(px0, 12, pw, 20, blend(c.bg, pcol, 22), 10);
            d.ellipse(px0 + 6, 18, 7, 7, pcol, 0, 250);
            wstring who = cam ? privacyState.camApp : privacyState.micApp;
            if (who.empty())
                who = cam ? L"Camera" : L"Mic";
            d.label(px0 + 17, 12, pw - 20, 20, who, 10, pcol, true);
        }
    }
    d.button(90, w - 40, 10, 24, 24, L"\uE70E", false, true, 11);

    // Main Tab Body [y = 42..h-34]
    int bodyH = std::max(96, h - 74);
    if (activeTab == TabMedia)
    {
        auto ds = devices();
        auto bat = queryBattery(false);
        auto act = activitySummary();
        int leftW = w - 180;
        d.card(18, 42, leftW, bodyH, d.tile, 16);
        if (ds.artAccent && !d.mat.darkInk)
            d.g.radialGlow({d.px(54), d.px(82)}, d.px(56), ds.artAccent, 52);

        if (auto art = albumArt())
        {
            d.keep.push_back(art);
            d.g.icon(d.r(28, 52, 54, 54), art.get());
        }
        else
        {
            d.rect(28, 52, 54, 54, blend(c.bg, d.mat.violetGlow, 28), 14, 1);
            d.glyph(28, 52, 54, L"\uE8D6", 24, c.accent);
        }

        d.label(92, 48, leftW - 182, 22, ds.title.empty() ? L"Nothing Playing" : ds.title, 14, c.fg, true);
        d.label(92, 69, leftW - 182, 16,
                ds.artist.empty() ? L"Play audio or open a media app" : ds.artist, 11, d.muted);

        // Transport controls cleanly right of title
        int cx = 18 + leftW - 114;
        d.button(101, cx, 50, 30, 26, L"\uE892", false, true, 12);
        d.button(102, cx + 34, 50, 34, 26, ds.playing ? L"\uE769" : L"\uE768", true, true, 12);
        d.button(103, cx + 72, 50, 30, 26, L"\uE893", false, true, 12);

        // Cyan-to-violet audio-reactive waveform
        d.waveform(92, 92, leftW - 104, 18, eqBars.data(), 12, ds.playing);

        // Seekable timeline scrubber
        int sx = 92, sw = leftW - 104;
        mediaScrubRectDip = {sx, 114, sx + sw, 134};
        d.hit.add(105, d.r(sx, 114, sw, 20));
        double frac = ds.progress >= 0 ? (std::clamp(ds.progress, 0, 100) / 100.0) : 0.0;
        d.gradientSlider(sx, 118, sw, 10, frac);
        if (ds.positionSec >= 0 && ds.durationSec > 0)
        {
            d.label(sx, 129, 46, 14, fmtSec(ds.positionSec), 10, d.muted);
            d.label(sx + sw - 46, 129, 46, 14, fmtSec(ds.durationSec), 10, d.muted, false, false);
        }

        // Right Status Cluster (Battery, CPU/RAM, Bell alerts) matching Image 5
        int rx = 18 + leftW + 8;
        int rw = w - rx - 18;
        d.card(rx, 42, rw, bodyH, d.tile, 16);
        bool chg = bat.charging || bat.acOnline;
        wstring batTxt = bat.present ? (to_wstring(bat.percent) + L"%  " + (chg ? L"Charging" : L"Battery"))
                                     : L"AC Power";
        d.glyph(rx + 8, 50, 18, chg ? L"\uE83E" : L"\uEBA0", 13, chg ? 0x34d399 : c.fg);
        d.label(rx + 30, 50, rw - 38, 18, batTxt, 11, chg ? 0x34d399 : c.fg, true);
        d.label(rx + 10, 74, rw - 20, 16,
                L"CPU " + to_wstring(cachedCpuPct) + L"%  ·  RAM " + to_wstring(cachedRamPct) + L"%", 10, d.muted);
        if (ds.volume >= 0)
            d.button(104, rx + 10, 96, rw - 60, 24, L"Vol " + to_wstring(ds.volume) + L"%", false, false, 10);
        d.button(92, rx + rw - 44, 96, 34, 24,
                 act.unreadNotes > 0 ? L"\uEA8F " + to_wstring(act.unreadNotes) : L"\uEA8F", act.unreadNotes > 0,
                 act.unreadNotes == 0, 10);
    }
    else if (activeTab == TabFocus)
    {
        auto act = activitySummary();
        int hw = (w - 44) / 2;
        // Focus Pomodoro Card
        d.card(18, 42, hw, bodyH, d.tile, 16);
        d.label(28, 48, 130, 16, L"Focus Timer", 11, d.muted, true);
        d.label(28, 66, 130, 30,
                act.timerRunning ? fmtSec(act.timerSecondsLeft) : to_wstring(app.cfg.focusLength) + L":00",
                21, act.focusActive ? d.mat.cyanGlow : c.fg, true);
        d.button(113, 28 + hw - 94, 66, 76, 26, act.timerRunning || act.focusActive ? L"Stop" : L"Start",
                 act.timerRunning || act.focusActive, false, 11);
        const int mins[] = {15, 25, 45, 90};
        int pw = (hw - 32) / 4;
        for (int i = 0; i < 4; ++i)
            d.button(130 + i, 28 + i * (pw + 4), 104, pw, 22, to_wstring(mins[i]) + L"m",
                     app.cfg.focusLength == mins[i], false, 10);

        // Stopwatch Card
        int rx = 26 + hw;
        d.card(rx, 42, hw, bodyH, d.tile, 16);
        d.label(rx + 10, 48, 120, 16, L"Stopwatch", 11, d.muted, true);
        d.label(rx + 10, 66, 150, 30, fmtSw(act.watchMs), 20, act.watchRunning ? c.accent : c.fg, true);
        d.button(111, rx + 10, 102, 82, 26, act.watchRunning ? L"Pause" : L"Start", act.watchRunning, false, 11);
        d.button(112, rx + 98, 102, 82, 26, L"Reset", false, false, 11);
    }
    else if (activeTab == TabVault)
    {
        auto items = hub::shelfSnapshot();
        int leftW = w - 208;
        d.card(18, 42, leftW, bodyH, d.tile, 16);
        d.label(28, 48, leftW - 20, 16, L"AuraVault · File Shelf (drag out or click)", 11, d.muted, true);
        if (items.empty() && activeDownloads.empty())
            d.label(28, 72, leftW - 20, 24, L"Drag files, links, or text here", 12, c.fg);
        else
        {
            int ry = 68;
            for (size_t i = 0; i < std::min<size_t>(2, items.size()); ++i)
            {
                const auto& it = items[i];
                wstring title = it.path ? fs::path(it.data).filename().wstring() : it.data;
                d.button(140 + int(i), 26, ry, leftW - 44, 24, title, false, false, 11);
                d.button(150 + int(i), 26 + leftW - 40, ry, 24, 24, L"\uE711", false, true, 10);
                ry += 28;
            }
            if (!activeDownloads.empty() && ry + 22 <= 42 + bodyH)
            {
                const auto& dl = activeDownloads.front();
                d.label(28, ry + 2, leftW - 20, 18,
                        L"\uE896  " + dl.name + L" · " + to_wstring(dl.bytes / 1024) + L" KB", 10,
                        d.mat.cyanGlow, true);
            }
        }
        int rx = 26 + leftW;
        int rw = w - rx - 18;
        d.card(rx, 42, rw, bodyH, blend(d.tile, d.mat.cyanGlow, 10), 16);
        d.glyph(rx + rw / 2 - 14, 52, 28, L"\uE898", 20, d.mat.cyanGlow);
        d.label(rx + 8, 82, rw - 16, 18, L"Drop files here", 11, c.fg, true, true);
        d.button(120, rx + 12, 106, rw - 24, 24, L"Open Vault", true, false, 10);
    }
    else if (activeTab == TabClip)
    {
        d.card(18, 42, w - 36, bodyH, d.tile, 16);
        if (!app.cfg.clipHistory)
        {
            d.label(30, 56, w - 60, 22, L"Local clipboard history is off (RAM-only opt-in)", 13, c.fg, true);
            d.button(165, 30, 92, 180, 28, L"Enable Clipboard History", true, false, 11);
            d.button(121, 220, 92, 120, 28, L"Search clip:", false, false, 11);
        }
        else
        {
            const auto& entries = clipEntries();
            if (entries.empty())
                d.label(30, 68, w - 60, 22, L"Copy text, links, or images to populate clipboard history.",
                        12, d.muted, false, true);
            for (size_t i = 0; i < std::min<size_t>(3, entries.size()); ++i)
            {
                const auto& ce = entries[i];
                int ry = 50 + int(i) * 28;
                wstring lbl = ce.isImage ? (L"[Image] " + ce.text) : ce.text;
                for (auto& ch : lbl)
                    if (ch == L'\r' || ch == L'\n')
                        ch = L' ';
                if (ce.thumb)
                {
                    d.keep.push_back(ce.thumb);
                    d.g.icon(d.r(28, ry + 2, 20, 20), ce.thumb.get());
                }
                d.button(170 + int(i), ce.thumb ? 52 : 28, ry, w - (ce.thumb ? 148 : 124), 24, lbl, false, false,
                         11);
                d.button(180 + int(i), w - 92, ry, 28, 24, ce.pinned ? L"★" : L"☆", ce.pinned, false, 11);
                d.button(190 + int(i), w - 60, ry, 28, 24, L"\uE711", false, true, 10);
            }
            d.button(166, w - 96, 13, 1, 1, L"", false, false, 1); // unused spacer
            if (!entries.empty())
                d.button(166, w - 140, h - 30, 66, 20, L"Clear", false, false, 10);
        }
    }
    else if (activeTab == TabSystem)
    {
        auto bat = queryBattery(false);
        d.card(28, 42, w - 56, bodyH, d.tile, 16);
        int cw = (w - 88) / 4;
        auto metric = [&](int col, const wchar_t* name, const wstring& val, unsigned ink) {
            int mx = 38 + col * (cw + 4);
            d.rect(mx, 50, cw, 54, blend(c.bg, ink, 14), 12, 1, 120);
            d.label(mx + 8, 55, cw - 16, 16, name, 10, d.muted, true);
            d.label(mx + 8, 72, cw - 16, 24, val, 14, ink, true);
        };
        metric(0, L"CPU", to_wstring(cachedTel.cpuPct) + L"%", d.mat.cyanGlow);
        wstring gpuVal = cachedTel.gpuPct >= 0
                             ? (to_wstring(cachedTel.gpuPct) + L"%" +
                                (cachedTel.gpuTempC > 0 ? L" · " + to_wstring(cachedTel.gpuTempC) + L"°" : L""))
                             : L"—";
        metric(1, L"GPU", gpuVal, d.mat.violetGlow);
        metric(2, L"RAM", to_wstring(cachedTel.ramPct) + L"%", 0x38bdf8);
        wchar_t netBuf[48]{};
        swprintf_s(netBuf, L"↓%.1f ↑%.1f", cachedTel.downMbps, cachedTel.upMbps);
        metric(3, L"NET Mbps", netBuf, 0x34d399);

        wstring micStr = L"Mic: " + wstring(privacyState.micActive ? L"In use" : L"Idle") +
                         (privacyState.micApp.empty() ? L"" : L" (" + privacyState.micApp + L")");
        wstring camStr = L"Cam: " + wstring(privacyState.camActive ? L"In use" : L"Idle");
        d.label(38, 112, 230, 18, micStr + L"   ·   " + camStr, 11,
                (privacyState.micActive || privacyState.camActive) ? 0xff9f0a : d.muted);
        if (cachedTel.diskPct >= 0)
            d.label(38, 128, 140, 16, L"Disk " + to_wstring(cachedTel.diskPct) + L"%  ·  " + cachedRamLabel,
                    10, d.muted);
        (void)bat;
        d.button(123, w - 144, 110, 108, 26, L"Control Center", true, false, 11);
    }
    else
    {
        // TabAlerts: Recent notifications + Quick Actions
        auto alerts = recentAlerts(2);
        d.card(28, 42, w - 56, bodyH, d.tile, 16);
        if (alerts.empty())
            d.label(40, 52, w - 80, 22, L"No recent notifications · All caught up", 12, d.muted);
        for (size_t i = 0; i < alerts.size(); ++i)
        {
            const auto& al = alerts[i];
            int ry = 48 + int(i) * 26;
            d.label(40, ry, w - 170, 20, al.heading + (al.body.empty() ? L"" : L" — " + al.body), 11, c.fg);
            d.label(w - 128, ry, 52, 20, al.stamp, 10, d.muted, false, false);
            d.button(210 + int(i), w - 72, ry, 24, 20, L"\uE711", false, true, 10);
        }
        int qaY = 104;
        int qw = (w - 104) / 5;
        d.button(220, 38, qaY, qw, 26, L"Shot", false, false, 10);
        d.button(221, 44 + qw, qaY, qw, 26, L"Mute Mic", devices().micMuted, false, 10);
        d.button(222, 50 + 2 * qw, qaY, qw, 26, L"Lock", false, false, 10);
        d.button(122, 56 + 3 * qw, qaY, qw, 26, L"Search", false, false, 10);
        d.button(223, 62 + 4 * qw, qaY, qw, 26, app.cfg.quiet ? L"DND On" : L"DND", app.cfg.quiet != 0, false, 10);
    }

    // Bottom Strip cleanly inside sculpted wings and above Signature Aura Diamond
    auto act = activitySummary();
    auto bat = queryBattery(false);
    wstring foot = !act.lastHeading.empty()
                       ? (act.lastHeading + (act.lastBody.empty() ? L"" : L" · " + act.lastBody))
                       : (dateText() + L"  " + clockText(app.cfg.seconds) +
                          (bat.present ? L"  ·  " + to_wstring(bat.percent) + L"%" : L""));
    int fx = sculpted ? 78 : 28;
    int fw = std::max(120, w - (sculpted ? 156 : 180));
    d.label(fx, h - 30, fw, 16, foot, 10, d.muted, false, false);
    if (act.unreadNotes > 0 && activeTab != TabMedia)
        d.button(92, w - (sculpted ? 152 : 116), h - 31, 84, 19, to_wstring(act.unreadNotes) + L" Alerts ↗", false, false, 10);
}

void paintNotch(NotchWnd& nw)
{
    int rad = (app.cfg.notchStyle == 2) ? 18 : 16;
    Surface d(nw.h, nw.hits, rad, nw.pointer, notchShape());
    if (currentMode == NotchMode::Expanded)
        paintExpanded(nw, d);
    else if (currentMode == NotchMode::Peek)
        paintPeek(nw, d);
    else
        paintCompact(nw, d);
}

NotchWnd* findNotch(HWND h)
{
    for (auto& n : notches)
        if (n->h == h)
            return n.get();
    return nullptr;
}

LRESULT CALLBACK notchProc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    auto* nw = findNotch(h);
    POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
    switch (msg)
    {
    case WM_CREATE:
        DragAcceptFiles(h, TRUE);
        return 0;
    case WM_NCDESTROY:
        DragAcceptFiles(h, FALSE);
        glassDetach(h);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_PAINT:
        if (nw)
            paintNotch(*nw);
        return 0;
    case WM_DPICHANGED:
        PostMessageW(app.main, monitorMsg, 0, 0);
        return 0;
    case WM_DROPFILES: {
        HDROP hd = HDROP(wp);
        if (app.cfg.notchFeatures & NotchDrop)
        {
            hub::dropFiles(hd);
            DragFinish(hd);
            notchNotifyEvent(L"Added to AuraDrop", L"Ready in your AuraDrop shelf", 0x38bdf8, false);
        }
        else
            DragFinish(hd);
        return 0;
    }
    case WM_MOUSEMOVE:
        if (nw)
        {
            if (dragVaultIdx >= 0 && (wp & MK_LBUTTON) &&
                (std::abs(pt.x - dragStartPt.x) > 6 || std::abs(pt.y - dragStartPt.y) > 6))
            {
                int di = dragVaultIdx;
                dragVaultIdx = -1;
                ReleaseCapture();
                hub::shelfDragAt(size_t(di));
                redraw(h);
                return 0;
            }
            nw->pointer = pt;
            bool wasHover = nw->hovered;
            nw->hovered = true;
            nw->hits.track(h, lp);
            if (!wasHover)
                redraw(h);
        }
        return 0;
    case WM_LBUTTONDOWN:
        if (nw)
        {
            int id = nw->hits.hit(pt);
            if (currentMode == NotchMode::Expanded && activeTab == TabVault && id >= 140 && id < 150)
            {
                dragVaultIdx = id - 140;
                dragStartPt = pt;
                SetCapture(h);
                return 0;
            }
        }
        break;
    case WM_CAPTURECHANGED:
        dragVaultIdx = -1;
        return 0;
    case WM_MOUSELEAVE:
        if (nw)
        {
            nw->pointer = {-1, -1};
            nw->hovered = false;
            nw->hits.track(h, lp, true);
            redraw(h);
        }
        return 0;
    case WM_TIMER:
        if (!nw)
            return 0;
        if (wp == kAnimTimer)
            stepAnimations(*nw);
        else if (wp == kAudioTimer)
        {
            float peak = audioPeakLevel();
            for (int i = 0; i < 12; ++i)
            {
                float shape = 0.50f + 0.50f * std::sin(float(GetTickCount64()) * 0.014f + i * 0.65f);
                float target = std::clamp(peak * shape * 1.75f, 0.14f, 1.0f);
                eqBars[i] = eqBars[i] * 0.52f + target * 0.48f;
            }
            redraw(h);
        }
        else if (wp == kPeekTimer)
        {
            KillTimer(h, kPeekTimer);
            if (currentMode == NotchMode::Peek && !nw->hovered && GetTickCount64() >= peekAlert.until)
                notchSetMode(NotchMode::Compact);
            else if (currentMode == NotchMode::Peek)
                SetTimer(h, kPeekTimer, 450, nullptr);
        }
        else if (wp == kExpandPollTimer)
        {
            scanDownloads(false);
            if (currentMode == NotchMode::Expanded && (activeTab == TabSystem || activeTab == TabMedia))
                updateSystemTelemetry(activeTab == TabSystem);
            redraw(h);
        }
        return 0;
    case WM_LBUTTONUP:
    case WM_RBUTTONUP: {
        if (!nw)
            return 0;
        if (GetCapture() == h)
            ReleaseCapture();
        dragVaultIdx = -1;
        bool right = (msg == WM_RBUTTONUP);
        int id = nw->hits.hit(pt);
        if (currentMode == NotchMode::Compact)
        {
            if (right)
                notchSetMode(NotchMode::Peek);
            else
                notchSetMode(NotchMode::Expanded);
            return 0;
        }
        if (currentMode == NotchMode::Peek)
        {
            if (id == 91)
            {
                if (peekAlert.urgent)
                    lowBatteryDismissed = true;
                peekAlert = {};
                notchSetMode(NotchMode::Compact);
            }
            else if (id == 1)
                notchSetMode(NotchMode::Expanded);
            return 0;
        }
        if (id == 90 || right)
            notchSetMode(NotchMode::Compact);
        else if (id == 92)
        {
            notchSetMode(NotchMode::Compact);
            openFly(Inbox);
        }
        else if (id >= 200 && id <= 205)
        {
            activeTab = NotchTab(id - 200);
            if (activeTab == TabSystem)
                updateSystemTelemetry(true);
            else if (activeTab == TabMedia)
                updateSystemTelemetry(false);
            if (activeTab == TabVault)
                scanDownloads(true);
            redraw(h);
        }
        else if (id == 101)
            mediaCommand(-1);
        else if (id == 102)
            mediaCommand(0);
        else if (id == 103)
            mediaCommand(1);
        else if (id == 104)
            openFly(Mixer);
        else if (id == 105)
        {
            auto ds = devices();
            if (ds.durationSec > 0 && width(mediaScrubRectDip) > 8)
            {
                int dipX = MulDiv(pt.x, 96, nw->dpi);
                double frac = std::clamp(double(dipX - mediaScrubRectDip.left) / width(mediaScrubRectDip), 0.0, 1.0);
                mediaSeek(int(std::lround(ds.durationSec * frac)));
            }
        }
        else if (id == 110)
            toggleTimerQuick();
        else if (id == 111)
            toggleWatchQuick();
        else if (id == 112)
            resetWatchQuick();
        else if (id == 113)
            activityAction(h, Focus, 450);
        else if (id >= 130 && id <= 133)
        {
            const int mins[] = {15, 25, 45, 90};
            setFocusTimerMinutes(mins[id - 130]);
        }
        else if (id >= 140 && id < 150)
            hub::shelfOpenAt(size_t(id - 140));
        else if (id >= 150 && id < 160)
            hub::shelfRemoveAt(size_t(id - 150));
        else if (id == 165)
        {
            app.cfg.clipHistory = 1;
            saveSettings(config(), app.cfg);
            clipSyncListener(app.main);
        }
        else if (id == 166)
            clipClear();
        else if (id >= 170 && id < 180)
            clipRestore(size_t(id - 170));
        else if (id >= 180 && id < 190)
            clipTogglePin(size_t(id - 180));
        else if (id >= 190 && id < 200)
            clipDelete(size_t(id - 190));
        else if (id >= 210 && id < 220)
        {
            auto alerts = recentAlerts(2);
            if (size_t(id - 210) < alerts.size())
                dismissAlertById(alerts[id - 210].id);
        }
        else if (id == 220)
        {
            notchSetMode(NotchMode::Compact);
            captureDesktopScreenshot(h);
        }
        else if (id == 221)
            setAudio(-1, true);
        else if (id == 222 && !app.testing)
            openItem(app.main, Item(L"Lock", L"lock", L"Power", Kind::Power));
        else if (id == 223)
            activityAction(h, Focus, 456);
        else if (id == 120)
            hub::open(hub::Drop);
        else if (id == 121)
        {
            notchSetMode(NotchMode::Compact);
            showPanel(false);
            if (app.panel && app.cfg.clipHistory)
                if (auto ed = FindWindowExW(app.panel, nullptr, L"Edit", nullptr))
                    SetWindowTextW(ed, L"clip:");
        }
        else if (id == 122)
        {
            notchSetMode(NotchMode::Compact);
            showPanel(false);
        }
        else if (id == 123)
            openFly(Home);
        if (id >= 100)
            syncAudioTimer(*nw);
        redraw(h);
        return 0;
    }
    }
    return DefWindowProcW(h, msg, wp, lp);
}

BOOL CALLBACK enumMonNotch(HMONITOR m, HDC, LPRECT, LPARAM)
{
    MONITORINFO mi{sizeof mi};
    if (!GetMonitorInfoW(m, &mi))
        return TRUE;
    if (!app.cfg.notchMonitors && !(mi.dwFlags & MONITORINFOF_PRIMARY))
        return TRUE;
    auto nw = std::make_unique<NotchWnd>();
    nw->monitor = m;
    nw->monRect = mi.rcMonitor;
    nw->h = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE, L"AuraBar.Notch",
                            L"AuraNotch", WS_POPUP, mi.rcMonitor.left, mi.rcMonitor.top, 1, 1,
                            nullptr, nullptr, module(), nullptr);
    if (!nw->h)
        return TRUE;
    nw->dpi = GetDpiForWindow(nw->h);
    applyGeometry(*nw, false);
    syncAudioTimer(*nw);
    notches.push_back(std::move(nw));
    return TRUE;
}
} // namespace

void clearNotches()
{
    for (auto& n : notches)
    {
        KillTimer(n->h, kAnimTimer);
        KillTimer(n->h, kAudioTimer);
        KillTimer(n->h, kPeekTimer);
        KillTimer(n->h, kExpandPollTimer);
        DestroyWindow(n->h);
    }
    notches.clear();
}

void syncNotches()
{
    clearNotches();
    if (!app.cfg.notch)
        return;
    startPrivacyWatchers();
    refreshPrivacy();
    scanDownloads(true);
    updateSystemTelemetry();
    registerClass(L"AuraBar.Notch", notchProc);
    EnumDisplayMonitors(nullptr, nullptr, enumMonNotch, 0);
}

void redrawNotches()
{
    for (auto& n : notches)
        if (n->h && !n->suppressed)
        {
            syncAudioTimer(*n);
            redraw(n->h);
        }
}

void suppressNotches(HWND fg, bool locked)
{
    DWORD pid = 0;
    if (fg)
        GetWindowThreadProcessId(fg, &pid);
    auto r = bounds(fg);
    for (auto& n : notches)
    {
        auto& m = n->monRect;
        bool full = app.cfg.fullscreen && fg && fg != GetShellWindow() && pid != GetCurrentProcessId() &&
                    !IsIconic(fg) && r.left <= m.left && r.top <= m.top && r.right >= m.right &&
                    r.bottom >= m.bottom && !(GetWindowLongPtrW(fg, GWL_STYLE) & WS_CAPTION);
        bool wantHide = locked || full;
        if (n->suppressed == wantHide)
            continue;
        n->suppressed = wantHide;
        ShowWindow(n->h, wantHide ? SW_HIDE : SW_SHOWNA);
        syncAudioTimer(*n);
    }
}

void notchSetMode(NotchMode mode)
{
    if (currentMode == mode && !notches.empty())
    {
        for (auto& n : notches)
            applyGeometry(*n, true);
        return;
    }
    currentMode = mode;
    if (mode == NotchMode::Expanded)
    {
        refreshPrivacy();
        scanDownloads(true);
        updateSystemTelemetry();
    }
    for (auto& n : notches)
    {
        applyGeometry(*n, true);
        syncAudioTimer(*n);
        if (mode == NotchMode::Peek)
            SetTimer(n->h, kPeekTimer, 350, nullptr);
        else
            KillTimer(n->h, kPeekTimer);
    }
}

NotchMode notchMode()
{
    return currentMode;
}

HWND primaryNotchHandle()
{
    return notches.empty() ? nullptr : notches.front()->h;
}

void notchRefreshPrivacy()
{
    refreshPrivacy();
    redrawNotches();
}

void notchNotifyOsd(const wchar_t* glyph, const wstring& label, int percent, unsigned tint)
{
    if (!app.cfg.notch || !(app.cfg.notchFeatures & NotchOsd) || notches.empty() || app.locked || app.quitting)
        return;
    peekAlert = {glyph ? glyph : L"\uE946", label, L"", percent, tint, GetTickCount64() + 2100, false};
    if (currentMode != NotchMode::Expanded)
        notchSetMode(NotchMode::Peek);
    else
        redrawNotches();
}

void notchNotifyBattery(int percent, bool charging, bool acOnline, bool low, bool critical)
{
    if (!app.cfg.notch || !(app.cfg.notchFeatures & NotchPower) || notches.empty())
        return;
    if (charging || acOnline)
    {
        lowBatteryDismissed = false;
        lastLowState = false;
        chargeWaveUntil = GetTickCount64() + 2800;
        peekAlert = {L"\uE945", charging ? L"Charging" : L"Plugged in",
                     percent >= 0 ? to_wstring(percent) + L"% power" : L"AC adapter attached",
                     percent, 0x34c759, GetTickCount64() + 2800, false};
        if (currentMode == NotchMode::Compact)
            notchSetMode(NotchMode::Peek);
    }
    else if ((low || critical) && !lastLowState)
    {
        lastLowState = true;
        lowBatteryDismissed = false;
        peekAlert = {L"\uEBA0", critical ? L"Critical Battery" : L"Low Battery",
                     L"Connect your charger (" + to_wstring(std::max(0, percent)) + L"%)",
                     percent, 0xff453a, GetTickCount64() + 4500, true};
        if (currentMode == NotchMode::Compact)
            notchSetMode(NotchMode::Peek);
    }
    else if (!low && !critical)
        lastLowState = false;
    redrawNotches();
}

void notchNotifyEvent(const wstring& title, const wstring& subtitle, unsigned accentColor, bool urgent)
{
    if (!app.cfg.notch || notches.empty() || app.locked || app.quitting || focused())
        return;
    peekAlert = {L"\uEA8F", title, subtitle, -1, accentColor, GetTickCount64() + (urgent ? 4200 : 2800), urgent};
    if (currentMode == NotchMode::Compact)
        notchSetMode(NotchMode::Peek);
    else
        redrawNotches();
}

void notchNotifyDevice(const wstring& title, const wstring& detail)
{
    if (!app.cfg.notch || notches.empty() || app.locked || app.quitting)
        return;
    peekAlert = {L"\uE702", title, detail, -1, 0x38bdf8, GetTickCount64() + 2800, false};
    if (currentMode == NotchMode::Compact)
        notchSetMode(NotchMode::Peek);
    else
        redrawNotches();
}

void notchShutdownWatchers()
{
    if (hMicWait)
    {
        UnregisterWaitEx(hMicWait, INVALID_HANDLE_VALUE);
        hMicWait = nullptr;
    }
    if (hCamWait)
    {
        UnregisterWaitEx(hCamWait, INVALID_HANDLE_VALUE);
        hCamWait = nullptr;
    }
    if (hMicEvt)
    {
        CloseHandle(hMicEvt);
        hMicEvt = nullptr;
    }
    if (hCamEvt)
    {
        CloseHandle(hCamEvt);
        hCamEvt = nullptr;
    }
    if (hMicKey)
    {
        RegCloseKey(hMicKey);
        hMicKey = nullptr;
    }
    if (hCamKey)
    {
        RegCloseKey(hCamKey);
        hCamKey = nullptr;
    }
    if (hDlWait)
    {
        FindCloseChangeNotification(hDlWait);
        hDlWait = nullptr;
    }
}
