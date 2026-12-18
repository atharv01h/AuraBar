#include "notch.h"
#include "clip.h"
#include "devices.h"
#include "experience.h"
#include "hub.h"
#include "layers.h"
#include "motion.h"
#include "telemetry.h"
#include "ui.h"
#include <shlobj.h>
#include <shellapi.h>
#include <oleidl.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>

namespace
{
constexpr UINT kAnimTimer = 50;
constexpr UINT kAudioTimer = 51;
constexpr UINT kPeekTimer = 52;
constexpr UINT kExpandPollTimer = 53;
constexpr UINT kDragLeaveTimer = 54;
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

enum class NotchActivityState
{
    Idle = 0,
    Hover = 1,
    Peek = 2,
    Expanded = 3,
    FileDrag = 4,
    FullscreenHidden = 5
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
    bool dragOver = false;
    bool dragAutoOpened = false;
    bool suppressed = false;
    bool settled = true;
    bool dropRegistered = false;
    LayerPlacement placement = LayerPlacement::TopmostVisible;
    motion::Spring wSpr{168.0};
    motion::Spring hSpr{28.0};
    motion::Spring ySpr{0.0};
    motion::Spring radSpr{15.0};
    motion::Clock clk;
    RECT hostScreenPx{};
    RECT targetScreenPx{};
    RECT activeClientPx{};
    int curRadPx = 15;
    ComPtr<IDropTarget> dropTarget;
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

void applyGeometry(NotchWnd& nw, bool animate);
NotchWnd* findNotch(HWND h);

bool hasDropPayload(IDataObject* obj)
{
    if (!obj)
        return false;
    FORMATETC fDrop{CF_HDROP, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};
    FORMATETC fText{CF_UNICODETEXT, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};
    return SUCCEEDED(obj->QueryGetData(&fDrop)) || SUCCEEDED(obj->QueryGetData(&fText));
}

class NotchDropTarget final : public IDropTarget
{
  public:
    explicit NotchDropTarget(HWND owner) : owner_(owner) {}

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override
    {
        if (!ppv)
            return E_POINTER;
        if (riid == IID_IUnknown || riid == IID_IDropTarget)
        {
            *ppv = static_cast<IDropTarget*>(this);
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }

    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs_; }
    ULONG STDMETHODCALLTYPE Release() override
    {
        ULONG c = --refs_;
        if (c == 0)
            delete this;
        return c;
    }

    HRESULT STDMETHODCALLTYPE DragEnter(IDataObject* pDataObj, DWORD, POINTL, DWORD* pdwEffect) override
    {
        if (!(app.cfg.notchFeatures & NotchDrop) || !hasDropPayload(pDataObj))
        {
            if (pdwEffect)
                *pdwEffect = DROPEFFECT_NONE;
            return S_OK;
        }
        if (auto* nw = findNotch(owner_))
        {
            KillTimer(owner_, kDragLeaveTimer);
            nw->dragOver = true;
            if (currentMode != NotchMode::Expanded)
            {
                nw->dragAutoOpened = true;
                activeTab = TabVault;
                notchSetMode(NotchMode::Expanded);
            }
            else if (activeTab != TabVault)
            {
                activeTab = TabVault;
                redraw(owner_);
            }
            redraw(owner_);
        }
        if (pdwEffect)
            *pdwEffect = DROPEFFECT_COPY;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE DragOver(DWORD, POINTL, DWORD* pdwEffect) override
    {
        if (!(app.cfg.notchFeatures & NotchDrop))
        {
            if (pdwEffect)
                *pdwEffect = DROPEFFECT_NONE;
            return S_OK;
        }
        if (pdwEffect)
            *pdwEffect = DROPEFFECT_COPY;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE DragLeave() override
    {
        if (auto* nw = findNotch(owner_))
        {
            nw->dragOver = false;
            if (nw->dragAutoOpened)
                SetTimer(owner_, kDragLeaveTimer, 320, nullptr);
            redraw(owner_);
        }
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE Drop(IDataObject* pDataObj, DWORD, POINTL, DWORD* pdwEffect) override
    {
        if (auto* nw = findNotch(owner_))
        {
            KillTimer(owner_, kDragLeaveTimer);
            nw->dragOver = false;
            nw->dragAutoOpened = false;
        }
        if (!pDataObj || !(app.cfg.notchFeatures & NotchDrop))
        {
            if (pdwEffect)
                *pdwEffect = DROPEFFECT_NONE;
            return S_OK;
        }
        FORMATETC fDrop{CF_HDROP, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};
        FORMATETC fText{CF_UNICODETEXT, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};
        STGMEDIUM stg{};
        if (SUCCEEDED(pDataObj->GetData(&fDrop, &stg)) && stg.hGlobal)
        {
            hub::dropFiles(HDROP(stg.hGlobal));
            ReleaseStgMedium(&stg);
        }
        else if (SUCCEEDED(pDataObj->GetData(&fText, &stg)) && stg.hGlobal)
        {
            if (auto* ptr = static_cast<const wchar_t*>(GlobalLock(stg.hGlobal)))
            {
                if (*ptr)
                    hub::pocketAdd(ptr, false);
                GlobalUnlock(stg.hGlobal);
            }
            ReleaseStgMedium(&stg);
        }
        activeTab = TabVault;
        notchNotifyEvent(L"Added to AuraDrop", L"Saved to your AuraDrop shelf", 0x38bdf8, false);
        if (pdwEffect)
            *pdwEffect = DROPEFFECT_COPY;
        redrawNotches();
        return S_OK;
    }

  private:
    HWND owner_ = nullptr;
    std::atomic<ULONG> refs_{1};
};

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

NotchActivityState notchStateFor(const NotchWnd& nw)
{
    if (nw.suppressed)
        return NotchActivityState::FullscreenHidden;
    if (nw.dragOver)
        return NotchActivityState::FileDrag;
    if (currentMode == NotchMode::Expanded)
        return NotchActivityState::Expanded;
    if (currentMode == NotchMode::Peek)
        return NotchActivityState::Peek;
    if (nw.hovered)
        return NotchActivityState::Hover;
    return NotchActivityState::Idle;
}

void compactMetricsDip(const NotchWnd* nw, int& outBaseW, int& outFullW, int& outH)
{
    int sz = std::clamp(app.cfg.notchSize, 0, 2);
    bool menuDocked = app.cfg.menuBar && app.cfg.notchStyle != 1;
    outBaseW = sz == 0 ? 152 : sz == 2 ? 192 : 168;

    auto ds = devices();
    auto act = activitySummary();
    auto bat = queryBattery(false);
    ULONGLONG now = GetTickCount64();
    bool hasMusic = (ds.playing || !ds.title.empty()) && (app.cfg.notchFeatures & NotchMedia);
    bool hasTimer = (act.timerRunning || act.watchRunning) && (app.cfg.notchFeatures & NotchTimer);
    bool hasPriv = (privacyState.micActive || privacyState.camActive) && (app.cfg.notchFeatures & NotchPrivacy);
    bool chgWave = now < chargeWaveUntil;
    bool hasLowBat = bat.present && !bat.charging && !bat.acOnline && bat.percent <= 15 && !lowBatteryDismissed;
    bool hasDl = !activeDownloads.empty();

    outFullW = outBaseW + (hasMusic ? 44 : 0) + (hasTimer ? 28 : 0) + (hasPriv ? 14 : 0) +
               ((hasLowBat || chgWave) ? 22 : 0) + (hasDl ? 18 : 0);
    if (!app.cfg.menuBar && !hasMusic && !hasTimer)
        outFullW = std::max(outFullW, outBaseW + 24);
    outFullW = std::clamp(outFullW, outBaseW, outBaseW + 76);
    if (nw && nw->hovered)
        outFullW += 16;

    outH = menuDocked ? 28 : (app.cfg.notchStyle == 2 ? 32 : 30);
    if (nw && nw->placement == LayerPlacement::TopmostCollapsed && !nw->hovered && !nw->dragOver)
    {
        if (app.cfg.notchVisibility == 3)
        {
            outFullW = 112;
            outH = 5;
        }
        else
        {
            outFullW = std::min(outFullW, 134);
            outH = menuDocked ? 28 : 22;
        }
    }
}

void targetGeometryDip(const NotchWnd& nw, int& outW, int& outH, int& outYOffsetDip, int& outRadiusDip)
{
    bool menuDocked = app.cfg.menuBar && app.cfg.notchStyle != 1;
    bool bezelMode = app.cfg.notchStyle == 2;
    outYOffsetDip = (bezelMode || menuDocked || app.cfg.signatureCurve) ? 0 : 6;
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
        outW = 360;
        outH = 58;
        outRadiusDip = 18;
        return;
    }
    int baseW = 168;
    compactMetricsDip(&nw, baseW, outW, outH);
    outRadiusDip = outH <= 8 ? 3 : 14;
}

RECT screenRectDipToPx(const NotchWnd& nw, double wDip, double hDip, double yDip)
{
    int pw = std::max(8, scale(int(std::lround(wDip)), nw.dpi));
    int ph = std::max(3, scale(int(std::lround(hDip)), nw.dpi));
    int x = nw.monRect.left + (width(nw.monRect) - pw) / 2;
    int y = nw.monRect.top + scale(int(std::lround(yDip)), nw.dpi);
    return {x, y, x + pw, y + ph};
}

void syncActiveClientClip(NotchWnd& nw, const RECT& shapeScreenPx, int radPx)
{
    int cw = width(shapeScreenPx);
    int ch = height(shapeScreenPx);
    int lx = shapeScreenPx.left - nw.hostScreenPx.left;
    int ty = shapeScreenPx.top - nw.hostScreenPx.top;
    nw.activeClientPx = {lx, ty, lx + cw, ty + ch};
    nw.curRadPx = radPx;
    if (glassIsAttached(nw.h))
        glassSetAnimatedClip(nw.h, nw.activeClientPx, radPx, notchShape());
}

void applyGeometry(NotchWnd& nw, bool animate)
{
    int tw = 168, th = 28, ty = 0, trad = 14;
    targetGeometryDip(nw, tw, th, ty, trad);
    nw.targetScreenPx = screenRectDipToPx(nw, double(tw), double(th), double(ty));

    if (!animate || !motionEnabled() || nw.suppressed)
    {
        nw.wSpr.snap(double(tw));
        nw.hSpr.snap(double(th));
        nw.ySpr.snap(double(ty));
        nw.radSpr.snap(double(trad));
        nw.settled = true;
        KillTimer(nw.h, kAnimTimer);
        glassClearAnimatedClip(nw.h);
        nw.hostScreenPx = nw.targetScreenPx;
        nw.activeClientPx = {0, 0, width(nw.targetScreenPx), height(nw.targetScreenPx)};
        nw.curRadPx = scale(trad, nw.dpi);
        SetWindowPos(nw.h, nullptr, nw.hostScreenPx.left, nw.hostScreenPx.top, width(nw.hostScreenPx),
                     height(nw.hostScreenPx),
                     SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_NOACTIVATE |
                         (nw.suppressed ? 0 : SWP_SHOWWINDOW));
        shape(nw.h, nw.curRadPx, lite() ? 100 : std::max(90, app.cfg.opacity), notchShape());
        layerSetState(nw.h, !nw.suppressed, nw.placement == LayerPlacement::Bottom);
        layerRestack(nw.monitor);
        redraw(nw.h);
        return;
    }

    double kStiff = 360.0, kDamp = 32.0;
    motion::springParams(std::max(app.cfg.stiffness, 240), std::min(app.cfg.motion, 220), app.cfg.easing, kStiff, kDamp);
    kStiff = std::max(kStiff, 360.0);
    kDamp = std::max(kDamp, 2.0 * 0.92 * std::sqrt(kStiff));
    for (auto* sp : {&nw.wSpr, &nw.hSpr, &nw.ySpr, &nw.radSpr})
    {
        sp->stiffness = kStiff;
        sp->damping = kDamp;
    }
    nw.wSpr.target = double(tw);
    nw.hSpr.target = double(th);
    nw.ySpr.target = double(ty);
    nw.radSpr.target = double(trad);
    nw.settled = false;
    nw.clk.reset();

    RECT curShapeScreen = screenRectDipToPx(nw, nw.wSpr.value, nw.hSpr.value, nw.ySpr.value);
    RECT neededHost{};
    UnionRect(&neededHost, &curShapeScreen, &nw.targetScreenPx);

    // Grow HWND host ONCE up to union envelope; keep steady during animation to eliminate DXGI resize jank.
    bool hostAlreadyFits = !IsRectEmpty(&nw.hostScreenPx) &&
                           nw.hostScreenPx.left <= neededHost.left && nw.hostScreenPx.top <= neededHost.top &&
                           nw.hostScreenPx.right >= neededHost.right && nw.hostScreenPx.bottom >= neededHost.bottom;
    if (!hostAlreadyFits)
    {
        RECT mergedHost{};
        UnionRect(&mergedHost, &nw.hostScreenPx, &neededHost);
        nw.hostScreenPx = mergedHost;
        SetWindowPos(nw.h, nullptr, nw.hostScreenPx.left, nw.hostScreenPx.top, width(nw.hostScreenPx),
                     height(nw.hostScreenPx), SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_NOACTIVATE | SWP_SHOWWINDOW);
        shape(nw.h, scale(trad, nw.dpi), lite() ? 100 : std::max(90, app.cfg.opacity), notchShape());
    }
    syncActiveClientClip(nw, curShapeScreen, scale(int(std::lround(nw.radSpr.value)), nw.dpi));
    if (!nw.suppressed && !IsWindowVisible(nw.h))
        ShowWindow(nw.h, SW_SHOWNA);
    layerSetState(nw.h, true, nw.placement == LayerPlacement::Bottom);
    layerRestack(nw.monitor);
    SetTimer(nw.h, kAnimTimer, frameMs(nw.h), nullptr);
    redraw(nw.h);
}

void stepAnimations(NotchWnd& nw)
{
    double dt = nw.clk.tick();
    bool aw = nw.wSpr.step(dt);
    bool ah = nw.hSpr.step(dt);
    bool ay = nw.ySpr.step(dt);
    bool ar = nw.radSpr.step(dt);

    int tw = 168, th = 28, ty = 0, trad = 14;
    targetGeometryDip(nw, tw, th, ty, trad);
    nw.wSpr.target = double(tw);
    nw.hSpr.target = double(th);
    nw.ySpr.target = double(ty);
    nw.radSpr.target = double(trad);
    nw.targetScreenPx = screenRectDipToPx(nw, double(tw), double(th), double(ty));

    bool isNear = std::abs(nw.wSpr.target - nw.wSpr.value) < 0.45 &&
                  std::abs(nw.hSpr.target - nw.hSpr.value) < 0.45 &&
                  std::abs(nw.ySpr.target - nw.ySpr.value) < 0.45;
    bool done = (!aw && !ah && !ay && !ar) || isNear;

    if (done)
    {
        nw.wSpr.snap(double(tw));
        nw.hSpr.snap(double(th));
        nw.ySpr.snap(double(ty));
        nw.radSpr.snap(double(trad));
        nw.settled = true;
        KillTimer(nw.h, kAnimTimer);
        glassClearAnimatedClip(nw.h);
        if (!EqualRect(&nw.hostScreenPx, &nw.targetScreenPx))
        {
            nw.hostScreenPx = nw.targetScreenPx;
            SetWindowPos(nw.h, nullptr, nw.hostScreenPx.left, nw.hostScreenPx.top, width(nw.hostScreenPx),
                         height(nw.hostScreenPx), SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_NOACTIVATE);
            shape(nw.h, scale(trad, nw.dpi), lite() ? 100 : std::max(90, app.cfg.opacity), notchShape());
        }
        nw.activeClientPx = {0, 0, width(nw.hostScreenPx), height(nw.hostScreenPx)};
        nw.curRadPx = scale(trad, nw.dpi);
        layerRestack(nw.monitor);
        redraw(nw.h);
        return;
    }

    RECT curShapeScreen = screenRectDipToPx(nw, nw.wSpr.value, nw.hSpr.value, nw.ySpr.value);
    syncActiveClientClip(nw, curShapeScreen, scale(int(std::lround(nw.radSpr.value)), nw.dpi));
    redraw(nw.h);
}

void syncAudioTimer(NotchWnd& nw)
{
    bool gamingPaused = nw.suppressed || (app.cfg.gamingAutoPause && anyBarSuppressed());
    auto ds = devices();
    auto act = activitySummary();
    bool needAudio = (ds.playing && (app.cfg.notchFeatures & NotchMedia)) && !gamingPaused && !app.testing && !lite();
    if (needAudio)
        SetTimer(nw.h, kAudioTimer, currentMode == NotchMode::Compact ? 80 : 40, nullptr);
    else
        KillTimer(nw.h, kAudioTimer);

    bool needTick =
        (currentMode == NotchMode::Expanded || act.timerRunning || act.watchRunning) && !gamingPaused && !app.testing;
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

void paintCompact(NotchWnd& nw, Surface& d, int ox, int oy, int w, int h)
{
    auto& c = d.c;
    if (h <= 8)
    {
        d.hit.add(1, d.r(ox, oy, w, h));
        d.rect(ox + w / 2 - 22, oy + 1, 44, std::max(2, h - 2), d.mat.rimTop, 2, 0,
               nw.hovered ? 190 : 85);
        return;
    }

    auto ds = devices();
    auto act = activitySummary();
    auto bat = queryBattery(false);
    ULONGLONG now = GetTickCount64();

    bool bezel = app.cfg.notchStyle == 2;
    bool sculpted = notchShape() == GlassShape::SculptedNotch;
    if (bezel)
        d.rect(ox, oy, w, h, 0x05070c, 14, 0, 220);

    d.hit.add(1, d.r(ox, oy, w, h));

    int lx = ox + (sculpted ? 18 : 10);
    if (app.cfg.notchFeatures & NotchPrivacy)
    {
        if (privacyState.camActive)
        {
            d.ellipse(lx, oy + h / 2 - 3, 6, 6, 0x34c759, 0, 250);
            lx += 10;
        }
        if (privacyState.micActive)
        {
            d.ellipse(lx, oy + h / 2 - 3, 6, 6, 0xff9f0a, 0, 250);
            lx += 10;
        }
    }

    bool hasMedia = (app.cfg.notchFeatures & NotchMedia) && (ds.playing || !ds.title.empty());
    bool hasTimer = (app.cfg.notchFeatures & NotchTimer) && (act.timerRunning || act.watchRunning);
    bool hasDl = !activeDownloads.empty();
    bool chgWave = now < chargeWaveUntil;
    bool lowBat = bat.present && !bat.charging && !bat.acOnline && bat.percent <= 15 && !lowBatteryDismissed;

    // Left live badge
    if (hasMedia)
    {
        if (auto art = albumArt())
        {
            d.keep.push_back(art);
            d.g.icon(d.r(lx, oy + (h - 16) / 2, 16, 16), art.get());
        }
        else
            d.glyph(lx, oy + (h - 16) / 2, 16, L"\uE8D6", 11, c.accent);
        lx += 20;
    }
    else if (hasTimer)
    {
        d.glyph(lx, oy + (h - 16) / 2, 16, L"\uE916", 11, c.accent);
        lx += 18;
    }
    else if (hasDl)
    {
        d.glyph(lx, oy + (h - 16) / 2, 16, L"\uE896", 11, d.mat.cyanGlow);
        lx += 18;
    }
    else if (act.focusActive)
    {
        d.glyph(lx, oy + (h - 16) / 2, 16, L"\uE708", 11, c.accent);
        lx += 18;
    }
    else
    {
        if (nw.hovered)
        {
            d.ellipse(lx + 1, oy + h / 2 - 3, 6, 6, c.accent, 0, 225);
            lx += 12;
        }
    }

    // Right status activity
    int rx = ox + w - (sculpted ? 18 : 10);
    if (hasMedia && ds.playing)
    {
        d.waveform(rx - 28, oy + (h - 12) / 2, 28, 12, eqBars.data(), 6, true);
        rx -= 32;
    }
    else if (hasTimer && act.timerRunning)
    {
        wstring t = fmtSec(act.timerSecondsLeft);
        d.label(rx - 40, oy + 1, 40, h - 2, t, 11, c.accent, true, true);
        rx -= 44;
    }
    else if ((app.cfg.notchFeatures & NotchPower) && (chgWave || lowBat))
    {
        unsigned col = chgWave ? 0x34d399 : 0xff453a;
        wstring s = to_wstring(std::max(0, bat.percent)) + L"%";
        d.label(rx - 44, oy + 1, 30, h - 2, s, 11, col, true, true);
        d.glyph(rx - 15, oy + (h - 14) / 2, 14, L"\uE945", 10, col);
        rx -= 46;
    }
    else if (act.unreadNotes > 0)
    {
        d.ellipse(rx - 10, oy + h / 2 - 3, 6, 6, c.accent, 0, 235);
        rx -= 14;
    }

    // Center: minimal Aura mark when genuinely idle (never duplicates MenuBar clock), or active title/hint
    int midW = rx - lx - 4;
    if (midW > 18)
    {
        if (hasMedia)
            d.label(lx + 2, oy + 1, midW, h - 2, ds.title, 11, nw.hovered ? c.accent : c.fg, true, true);
        else if (hasDl)
            d.label(lx + 2, oy + 1, midW, h - 2, L"Downloading…", 11, d.mat.cyanGlow, true, true);
        else if (act.focusActive)
            d.label(lx + 2, oy + 1, midW, h - 2, L"Focus", 11, c.accent, true, true);
        else if (!app.cfg.menuBar)
            d.label(lx + 2, oy + 1, midW, h - 2, clockText(false), 11, nw.hovered ? c.accent : c.fg, true, true);
        else if (nw.hovered)
            d.label(lx + 2, oy + 1, midW, h - 2, L"AuraNotch", 11, c.fg, true, true);
        else
            d.diamond(ox + w / 2, oy + h / 2, 6);
    }
}

void paintPeek(NotchWnd& nw, Surface& d, int ox, int oy, int w, int h)
{
    auto& c = d.c;
    if (peekAlert.urgent)
        d.rect(ox + 1, oy + 1, w - 2, h - 2, 0xff453a, 18, 1, 140);
    d.hit.add(1, d.r(ox, oy, w - 38, h));

    unsigned ink = peekAlert.tint ? peekAlert.tint : c.accent;
    d.rect(ox + 12, oy + 11, 36, 36, blend(c.bg, ink, 22), 11, 0, 210);
    d.glyph(ox + 12, oy + 11, 36, peekAlert.glyph.empty() ? L"\uE946" : peekAlert.glyph, 16, ink);

    if (peekAlert.percent >= 0)
    {
        d.label(ox + 56, oy + 9, w - 110, 20, peekAlert.title, 13, c.fg, true);
        d.rect(ox + 56, oy + 34, w - 136, 6, d.line, 3, 0, 175);
        if (peekAlert.percent > 0)
            d.rect(ox + 56, oy + 34, std::max(5, (w - 136) * std::clamp(peekAlert.percent, 0, 100) / 100), 6, ink, 3, 0,
                   240);
        d.label(ox + w - 74, oy + 26, 38, 20, to_wstring(std::clamp(peekAlert.percent, 0, 100)) + L"%", 11, ink, true,
                true);
    }
    else
    {
        d.label(ox + 56, oy + 9, w - 100, 20, peekAlert.title, 13, c.fg, true);
        d.label(ox + 56, oy + 29, w - 100, 18, peekAlert.subtitle, 11, d.muted);
    }

    d.button(91, ox + w - 36, oy + 15, 24, 28, L"\uE711", false, true, 11);
    (void)nw;
}

void paintExpanded(NotchWnd& nw, Surface& d, int ox, int oy, int w, int h)
{
    auto& c = d.c;

    // Header Switcher Tabs: exact aligned geometry (x=18+i*54.., y=10..34)
    const wchar_t* tabs[] = {L"Media", L"Focus", L"Vault", L"Clips", L"System", L"Alerts"};
    int tx = ox + 18;
    for (int i = 0; i < 6; ++i)
    {
        int tw = i == 4 ? 58 : 50;
        d.button(200 + i, tx, oy + 10, tw, 24, tabs[i], int(activeTab) == i, false, 11);
        tx += tw + 4;
    }

    // Live Hardware Privacy Pill in header
    if ((app.cfg.notchFeatures & NotchPrivacy) && (privacyState.camActive || privacyState.micActive))
    {
        bool cam = privacyState.camActive;
        unsigned pcol = cam ? 0x34d399 : 0xff9f0a;
        int px0 = tx + 4;
        int pw = std::max(0, ox + w - 46 - px0);
        if (pw >= 52)
        {
            pw = std::min(pw, 96);
            d.rect(px0, oy + 12, pw, 20, blend(c.bg, pcol, 20), 10, 0, 185);
            d.ellipse(px0 + 6, oy + 19, 6, 6, pcol, 0, 250);
            wstring who = cam ? privacyState.camApp : privacyState.micApp;
            if (who.empty())
                who = cam ? L"Camera" : L"Mic";
            d.label(px0 + 16, oy + 12, pw - 18, 20, who, 10, pcol, true);
        }
    }
    d.button(90, ox + w - 40, oy + 10, 24, 24, L"\uE70E", false, true, 11);

    // Main Tab Body
    int bodyH = std::max(96, h - 76);
    if (activeTab == TabMedia)
    {
        auto ds = devices();
        auto bat = queryBattery(false);
        auto act = activitySummary();
        int leftW = w - 182;
        d.card(ox + 18, oy + 42, leftW, bodyH, d.tile, 16);
        if (ds.artAccent && !d.mat.darkInk)
            d.g.radialGlow({d.px(ox + 54), d.px(oy + 82)}, d.px(52), ds.artAccent, 42);

        if (auto art = albumArt())
        {
            d.keep.push_back(art);
            d.g.icon(d.r(ox + 28, oy + 52, 54, 54), art.get());
        }
        else
        {
            d.rect(ox + 28, oy + 52, 54, 54, blend(c.bg, d.mat.violetGlow, 24), 12, 0, 185);
            d.glyph(ox + 28, oy + 52, 54, L"\uE8D6", 22, c.accent);
        }

        d.label(ox + 92, oy + 48, leftW - 182, 22, ds.title.empty() ? L"Nothing Playing" : ds.title, 14, c.fg, true);
        d.label(ox + 92, oy + 69, leftW - 182, 16,
                ds.artist.empty() ? L"Play audio or open a media app" : ds.artist, 11, d.muted);

        int cx = ox + 18 + leftW - 114;
        d.button(101, cx, oy + 50, 30, 26, L"\uE892", false, true, 12);
        d.button(102, cx + 34, oy + 50, 34, 26, ds.playing ? L"\uE769" : L"\uE768", true, true, 12);
        d.button(103, cx + 72, oy + 50, 30, 26, L"\uE893", false, true, 12);

        if (ds.playing || !ds.title.empty())
            d.waveform(ox + 92, oy + 92, leftW - 104, 18, eqBars.data(), 12, ds.playing);
        else
            d.rect(ox + 92, oy + 100, leftW - 104, 2, d.line, 1, 0, 110);

        int sx = ox + 92, sw = leftW - 104;
        mediaScrubRectDip = {sx - ox, 114, sx - ox + sw, 134};
        d.hit.add(105, d.r(sx, oy + 114, sw, 20));
        double frac = ds.progress >= 0 ? (std::clamp(ds.progress, 0, 100) / 100.0) : 0.0;
        d.gradientSlider(sx, oy + 118, sw, 10, frac);
        if (ds.positionSec >= 0 && ds.durationSec > 0)
        {
            d.label(sx, oy + 129, 46, 14, fmtSec(ds.positionSec), 10, d.muted);
            d.label(sx + sw - 46, oy + 129, 46, 14, fmtSec(ds.durationSec), 10, d.muted, false, false);
        }

        int rx = ox + 18 + leftW + 8;
        int rw = ox + w - rx - 18;
        d.card(rx, oy + 42, rw, bodyH, d.tile, 16);
        bool chg = bat.charging || bat.acOnline;
        wstring batTxt = bat.present ? (to_wstring(bat.percent) + L"%  " + (chg ? L"Charging" : L"Battery"))
                                     : L"AC Power";
        d.glyph(rx + 10, oy + 50, 18, chg ? L"\uE83E" : L"\uEBA0", 13, chg ? 0x34d399 : c.fg);
        d.label(rx + 32, oy + 50, rw - 40, 18, batTxt, 11, chg ? 0x34d399 : c.fg, true);
        d.label(rx + 10, oy + 74, rw - 20, 16,
                L"CPU " + to_wstring(cachedCpuPct) + L"% · RAM " + to_wstring(cachedRamPct) + L"%", 10, d.muted);
        if (ds.volume >= 0)
            d.button(104, rx + 10, oy + 96, rw - 60, 24, L"Vol " + to_wstring(ds.volume) + L"%", false, false, 10);
        d.button(92, rx + rw - 44, oy + 96, 34, 24,
                 act.unreadNotes > 0 ? L"\uEA8F " + to_wstring(act.unreadNotes) : L"\uEA8F", act.unreadNotes > 0,
                 act.unreadNotes == 0, 10);
    }
    else if (activeTab == TabFocus)
    {
        auto act = activitySummary();
        int hw = (w - 44) / 2;
        d.card(ox + 18, oy + 42, hw, bodyH, d.tile, 16);
        d.label(ox + 28, oy + 48, 130, 16, L"Focus Timer", 11, d.muted, true);
        d.label(ox + 28, oy + 66, 130, 30,
                act.timerRunning ? fmtSec(act.timerSecondsLeft) : to_wstring(app.cfg.focusLength) + L":00", 21,
                act.focusActive ? d.mat.cyanGlow : c.fg, true);
        d.button(113, ox + 28 + hw - 94, oy + 66, 76, 26, act.timerRunning || act.focusActive ? L"Stop" : L"Start",
                 act.timerRunning || act.focusActive, false, 11);
        const int mins[] = {15, 25, 45, 90};
        int pw = (hw - 32) / 4;
        for (int i = 0; i < 4; ++i)
            d.button(130 + i, ox + 28 + i * (pw + 4), oy + 104, pw, 22, to_wstring(mins[i]) + L"m",
                     app.cfg.focusLength == mins[i], false, 10);

        int rx = ox + 26 + hw;
        d.card(rx, oy + 42, hw, bodyH, d.tile, 16);
        d.label(rx + 10, oy + 48, 120, 16, L"Stopwatch", 11, d.muted, true);
        d.label(rx + 10, oy + 66, 150, 30, fmtSw(act.watchMs), 20, act.watchRunning ? c.accent : c.fg, true);
        d.button(111, rx + 10, oy + 102, 82, 26, act.watchRunning ? L"Pause" : L"Start", act.watchRunning, false, 11);
        d.button(112, rx + 98, oy + 102, 82, 26, L"Reset", false, false, 11);
    }
    else if (activeTab == TabVault)
    {
        auto items = hub::shelfSnapshot();
        int leftW = w - 208;
        d.card(ox + 18, oy + 42, leftW, bodyH, d.tile, 16);
        d.label(ox + 28, oy + 48, leftW - 20, 16, L"AuraVault · File Shelf (drag out or click)", 11, d.muted, true);
        if (items.empty() && activeDownloads.empty())
            d.label(ox + 28, oy + 72, leftW - 20, 24, L"Drag files, links, or text here", 12, c.fg);
        else
        {
            int ry = oy + 68;
            for (size_t i = 0; i < std::min<size_t>(2, items.size()); ++i)
            {
                const auto& it = items[i];
                wstring title = it.path ? fs::path(it.data).filename().wstring() : it.data;
                d.button(140 + int(i), ox + 26, ry, leftW - 44, 24, title, false, false, 11);
                d.button(150 + int(i), ox + 26 + leftW - 40, ry, 24, 24, L"\uE711", false, true, 10);
                ry += 28;
            }
            if (!activeDownloads.empty() && ry + 22 <= oy + 42 + bodyH)
            {
                const auto& dl = activeDownloads.front();
                d.label(ox + 28, ry + 2, leftW - 20, 18,
                        L"\uE896  " + dl.name + L" · " + to_wstring(dl.bytes / 1024) + L" KB", 10, d.mat.cyanGlow,
                        true);
            }
        }
        int rx = ox + 26 + leftW;
        int rw = ox + w - rx - 18;
        d.card(rx, oy + 42, rw, bodyH, blend(d.tile, d.mat.cyanGlow, nw.dragOver ? 24 : 10), 16, nw.dragOver);
        d.glyph(rx + rw / 2 - 14, oy + 52, 28, L"\uE898", 20, d.mat.cyanGlow);
        d.label(rx + 8, oy + 82, rw - 16, 18, nw.dragOver ? L"Release to drop!" : L"Drop files here", 11, c.fg, true,
                true);
        d.button(120, rx + 12, oy + 106, rw - 24, 24, L"Open Vault", true, false, 10);
    }
    else if (activeTab == TabClip)
    {
        d.card(ox + 18, oy + 42, w - 36, bodyH, d.tile, 16);
        if (!app.cfg.clipHistory)
        {
            d.label(ox + 30, oy + 56, w - 60, 22, L"Local clipboard history is off (RAM-only opt-in)", 13, c.fg, true);
            d.button(165, ox + 30, oy + 92, 180, 28, L"Enable Clipboard History", true, false, 11);
            d.button(121, ox + 220, oy + 92, 120, 28, L"Search clip:", false, false, 11);
        }
        else
        {
            const auto& entries = clipEntries();
            if (entries.empty())
                d.label(ox + 30, oy + 68, w - 60, 22, L"Copy text, links, or images to populate clipboard history.",
                        12, d.muted, false, true);
            for (size_t i = 0; i < std::min<size_t>(3, entries.size()); ++i)
            {
                const auto& ce = entries[i];
                int ry = oy + 50 + int(i) * 28;
                wstring lbl = ce.isImage ? (L"[Image] " + ce.text) : ce.text;
                for (auto& ch : lbl)
                    if (ch == L'\r' || ch == L'\n')
                        ch = L' ';
                if (ce.thumb)
                {
                    d.keep.push_back(ce.thumb);
                    d.g.icon(d.r(ox + 28, ry + 2, 20, 20), ce.thumb.get());
                }
                d.button(170 + int(i), ox + (ce.thumb ? 52 : 28), ry, w - (ce.thumb ? 148 : 124), 24, lbl, false, false,
                         11);
                d.button(180 + int(i), ox + w - 92, ry, 28, 24, ce.pinned ? L"★" : L"☆", ce.pinned, false, 11);
                d.button(190 + int(i), ox + w - 60, ry, 28, 24, L"\uE711", false, true, 10);
            }
            if (!entries.empty())
                d.button(166, ox + w - 140, oy + h - 30, 66, 20, L"Clear", false, false, 10);
        }
    }
    else if (activeTab == TabSystem)
    {
        d.card(ox + 22, oy + 42, w - 44, bodyH, d.tile, 16);
        int cw = (w - 84) / 4;
        auto metric = [&](int col, const wchar_t* name, const wstring& val, unsigned ink) {
            int mx = ox + 32 + col * (cw + 6);
            d.rect(mx, oy + 50, cw, 52, blend(c.bg, ink, 14), 11, 0, 145);
            d.label(mx + 8, oy + 54, cw - 16, 16, name, 10, d.muted, true);
            d.label(mx + 8, oy + 71, cw - 16, 24, val, 14, ink, true);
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
        d.label(ox + 32, oy + 110, 230, 18, micStr + L"  ·  " + camStr, 11,
                (privacyState.micActive || privacyState.camActive) ? 0xff9f0a : d.muted);
        if (cachedTel.diskPct >= 0)
            d.label(ox + 32, oy + 126, 170, 16, L"Disk " + to_wstring(cachedTel.diskPct) + L"% · " + cachedRamLabel,
                    10, d.muted);
        d.button(123, ox + w - 140, oy + 110, 108, 26, L"Control Center", true, false, 11);
    }
    else
    {
        auto alerts = recentAlerts(2);
        d.card(ox + 22, oy + 42, w - 44, bodyH, d.tile, 16);
        if (alerts.empty())
            d.label(ox + 34, oy + 52, w - 68, 22, L"No recent notifications · All caught up", 12, d.muted);
        for (size_t i = 0; i < alerts.size(); ++i)
        {
            const auto& al = alerts[i];
            int ry = oy + 48 + int(i) * 26;
            d.label(ox + 34, ry, w - 160, 20, al.heading + (al.body.empty() ? L"" : L" — " + al.body), 11, c.fg);
            d.label(ox + w - 122, ry, 50, 20, al.stamp, 10, d.muted, false, false);
            d.button(210 + int(i), ox + w - 68, ry, 24, 20, L"\uE711", false, true, 10);
        }
        int qaY = oy + 104;
        int qw = (w - 92) / 5;
        d.button(220, ox + 32, qaY, qw, 26, L"Shot", false, false, 10);
        d.button(221, ox + 38 + qw, qaY, qw, 26, L"Mute Mic", devices().micMuted, false, 10);
        d.button(222, ox + 44 + 2 * qw, qaY, qw, 26, L"Lock", false, false, 10);
        d.button(122, ox + 50 + 3 * qw, qaY, qw, 26, L"Search", false, false, 10);
        d.button(223, ox + 56 + 4 * qw, qaY, qw, 26, app.cfg.quiet ? L"DND On" : L"DND", app.cfg.quiet != 0, false, 10);
    }

    auto act = activitySummary();
    auto bat = queryBattery(false);
    wstring foot = !act.lastHeading.empty()
                       ? (act.lastHeading + (act.lastBody.empty() ? L"" : L" · " + act.lastBody))
                       : (dateText() + L"  " + clockText(app.cfg.seconds) +
                          (bat.present ? L"  ·  " + to_wstring(bat.percent) + L"%" : L""));
    bool sculpted = notchShape() == GlassShape::SculptedNotch;
    int fx = ox + (sculpted ? 30 : 22);
    int fw = std::max(120, w - (sculpted ? 120 : 140));
    d.label(fx, oy + h - 29, fw, 16, foot, 10, d.muted, false, false);
    if (act.unreadNotes > 0 && activeTab != TabMedia)
        d.button(92, ox + w - 112, oy + h - 30, 86, 19, to_wstring(act.unreadNotes) + L" Alerts", false, false, 10);
}

void paintNotch(NotchWnd& nw)
{
    RECT shapePx = IsRectEmpty(&nw.activeClientPx) ? client(nw.h) : nw.activeClientPx;
    int ox = MulDiv(shapePx.left, 96, nw.dpi);
    int oy = MulDiv(shapePx.top, 96, nw.dpi);
    int cw = std::max(8, MulDiv(width(shapePx), 96, nw.dpi));
    int ch = std::max(3, MulDiv(height(shapePx), 96, nw.dpi));
    int radDip = std::max(3, MulDiv(nw.curRadPx, 96, nw.dpi));

    const RECT* clipPtr = nw.settled ? nullptr : &shapePx;
    Surface d(nw.h, nw.hits, radDip, nw.pointer, notchShape(), clipPtr);

    // Paint the target mode UI cleanly within active animated clip bounds
    int tw = 168, th = 28, ty = 0, trad = 14;
    targetGeometryDip(nw, tw, th, ty, trad);
    if (currentMode == NotchMode::Expanded)
        paintExpanded(nw, d, ox + (cw - tw) / 2, oy, tw, th);
    else if (currentMode == NotchMode::Peek)
        paintPeek(nw, d, ox + (cw - tw) / 2, oy, tw, th);
    else
        paintCompact(nw, d, ox, oy, cw, ch);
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
        layerUnregister(h);
        DragAcceptFiles(h, FALSE);
        glassDetach(h);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_NCHITTEST:
        if (nw)
        {
            if (nw->suppressed)
                return HTTRANSPARENT;
            return layerHitTest(h, lp, nw->curRadPx, notchShape(),
                                IsRectEmpty(&nw->activeClientPx) ? nullptr : &nw->activeClientPx);
        }
        return HTCLIENT;
    case WM_PAINT:
        if (nw)
            paintNotch(*nw);
        else
        {
            PAINTSTRUCT ps{};
            BeginPaint(h, &ps);
            EndPaint(h, &ps);
        }
        return 0;
    case WM_DPICHANGED:
        if (nw)
            nw->dpi = GetDpiForWindow(h);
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
            {
                if (currentMode == NotchMode::Compact)
                    applyGeometry(*nw, true);
                else
                    redraw(h);
            }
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
            bool wasHover = nw->hovered;
            nw->hovered = false;
            nw->hits.track(h, lp, true);
            if (wasHover && currentMode == NotchMode::Compact)
                applyGeometry(*nw, true);
            else
                redraw(h);
        }
        return 0;
    case WM_TIMER:
        if (!nw)
            return 0;
        if (wp == kAnimTimer)
            stepAnimations(*nw);
        else if (wp == kDragLeaveTimer)
        {
            KillTimer(h, kDragLeaveTimer);
            if (nw->dragAutoOpened && !nw->dragOver)
            {
                nw->dragAutoOpened = false;
                notchSetMode(NotchMode::Compact);
            }
        }
        else if (wp == kAudioTimer)
        {
            float peak = audioPeakLevel();
            for (int i = 0; i < 12; ++i)
            {
                float wave = 0.50f + 0.50f * std::sin(float(GetTickCount64()) * 0.014f + i * 0.65f);
                float target = std::clamp(peak * wave * 1.75f, 0.14f, 1.0f);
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
    DWORD ex = WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE;
    if (glassShouldUseNoRedirection())
        ex |= WS_EX_NOREDIRECTIONBITMAP;
    nw->h = CreateWindowExW(ex, L"AuraBar.Notch", L"AuraNotch", WS_POPUP, mi.rcMonitor.left, mi.rcMonitor.top,
                            1, 1, nullptr, nullptr, module(), nullptr);
    if (!nw->h)
        return TRUE;
    nw->dpi = GetDpiForWindow(nw->h);
    auto* ptr = nw.get();
    notches.push_back(std::move(nw));

    ptr->dropTarget.Attach(new NotchDropTarget(ptr->h));
    if (SUCCEEDED(RegisterDragDrop(ptr->h, ptr->dropTarget.Get())))
        ptr->dropRegistered = true;
    else
        ptr->dropTarget.Reset();

    layerRegister(ptr->h, LayerBand::Notch, m);
    applyGeometry(*ptr, false);
    syncAudioTimer(*ptr);
    return TRUE;
}
} // namespace

int notchClearanceHalfDip(HMONITOR mon)
{
    if (!app.cfg.notch)
        return 0;
    for (const auto& n : notches)
    {
        if (mon && n->monitor != mon)
            continue;
        if (n->suppressed)
            return 0;
        int baseW = 168, fullW = 168, ch = 28;
        compactMetricsDip(nullptr, baseW, fullW, ch);
        return std::max(baseW, fullW) / 2 + 16;
    }
    if (!notches.empty())
        return 108;
    return 0;
}

void clearNotches()
{
    for (auto& n : notches)
    {
        KillTimer(n->h, kAnimTimer);
        KillTimer(n->h, kAudioTimer);
        KillTimer(n->h, kPeekTimer);
        KillTimer(n->h, kExpandPollTimer);
        KillTimer(n->h, kDragLeaveTimer);
        if (n->dropRegistered && n->h)
        {
            RevokeDragDrop(n->h);
            n->dropRegistered = false;
        }
        n->dropTarget.Reset();
        layerUnregister(n->h);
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
    (void)fg;
    bool secureDesktop = !app.testing && isSecureDesktopActive();
    for (auto& n : notches)
    {
        int baseW = 168, fullW = 168, compactH = 28;
        compactMetricsDip(nullptr, baseW, fullW, compactH);
        bool menuDocked = app.cfg.menuBar && app.cfg.notchStyle != 1;
        int ty = (app.cfg.notchStyle == 2 || menuDocked || app.cfg.signatureCurve) ? 0 : 6;
        RECT compactTarget = screenRectDipToPx(*n, double(fullW), double(compactH), double(ty));
        RECT probeRect = IsRectEmpty(&n->targetScreenPx) ? compactTarget : compactTarget;

        auto snap = captureMonitorSnapshot(
            n->monitor, probeRect, n->hovered || n->dragOver,
            currentMode != NotchMode::Compact || n->hovered || n->dragOver, app.cfg.fullscreen != 0);
        snap.sessionLocked = app.locked || locked;
        snap.secureDesktop = secureDesktop;

        auto placement = evaluateVisibility(VisibilityMode(std::clamp(app.cfg.notchVisibility, 0, 4)), snap);
        bool wantHide = (placement == LayerPlacement::Hidden);
        bool changedState = (n->suppressed != wantHide) || (n->placement != placement);
        n->suppressed = wantHide;
        n->placement = placement;

        if (wantHide)
        {
            KillTimer(n->h, kAnimTimer);
            KillTimer(n->h, kPeekTimer);
            KillTimer(n->h, kDragLeaveTimer);
            ShowWindow(n->h, SW_HIDE);
            layerSetState(n->h, false, false);
            syncAudioTimer(*n);
        }
        else
        {
            layerSetState(n->h, true, placement == LayerPlacement::Bottom);
            if (changedState)
                applyGeometry(*n, true);
            else if (!IsWindowVisible(n->h))
                ShowWindow(n->h, SW_SHOWNA);
            layerRestack(n->monitor);
            syncAudioTimer(*n);
        }
    }
}

void notchSetMode(NotchMode mode)
{
    if (currentMode == mode && !notches.empty())
    {
        for (auto& n : notches)
            if (!n->suppressed)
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
        if (!n->suppressed)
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
    if (notches.front()->suppressed)
        return;
    peekAlert = {glyph ? glyph : L"\uE946", label, L"", percent, tint, GetTickCount64() + 2100, false};
    if (currentMode != NotchMode::Expanded)
        notchSetMode(NotchMode::Peek);
    else
        redrawNotches();
}

void notchNotifyBattery(int percent, bool charging, bool acOnline, bool low, bool critical)
{
    if (!app.cfg.notch || !(app.cfg.notchFeatures & NotchPower) || notches.empty() || notches.front()->suppressed)
        return;
    if (charging || acOnline)
    {
        lowBatteryDismissed = false;
        lastLowState = false;
        chargeWaveUntil = GetTickCount64() + 2800;
        peekAlert = {L"\uE945", charging ? L"Charging" : L"Plugged in",
                     percent >= 0 ? to_wstring(percent) + L"% power" : L"AC adapter attached", percent, 0x34c759,
                     GetTickCount64() + 2800, false};
        if (currentMode == NotchMode::Compact)
            notchSetMode(NotchMode::Peek);
    }
    else if ((low || critical) && !lastLowState)
    {
        lastLowState = true;
        lowBatteryDismissed = false;
        peekAlert = {L"\uEBA0", critical ? L"Critical Battery" : L"Low Battery",
                     L"Connect your charger (" + to_wstring(std::max(0, percent)) + L"%)", percent, 0xff453a,
                     GetTickCount64() + 4500, true};
        if (currentMode == NotchMode::Compact)
            notchSetMode(NotchMode::Peek);
    }
    else if (!low && !critical)
        lastLowState = false;
    redrawNotches();
}

void notchNotifyEvent(const wstring& title, const wstring& subtitle, unsigned accentColor, bool urgent)
{
    if (!app.cfg.notch || notches.empty() || app.locked || app.quitting || focused() || notches.front()->suppressed)
        return;
    peekAlert = {L"\uEA8F", title, subtitle, -1, accentColor, GetTickCount64() + (urgent ? 4200 : 2800), urgent};
    if (currentMode == NotchMode::Compact)
        notchSetMode(NotchMode::Peek);
    else
        redrawNotches();
}

void notchNotifyDevice(const wstring& title, const wstring& detail)
{
    if (!app.cfg.notch || notches.empty() || app.locked || app.quitting || notches.front()->suppressed)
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
