#include "app.h"
#include "glass.h"
#include <wincodec.h>
#include <shobjidl.h>
#include <vector>

std::array<unsigned, 576> backdrop{};
std::optional<unsigned> wallpaperColor;

namespace
{
std::map<HMONITOR, WallpaperRegion> monitorRegions;
std::map<HMONITOR, ULONGLONG> lastChecked;
std::optional<unsigned> legacyColor;
int legacyBlur = -1;

struct MonPair
{
    HMONITOR mon;
    RECT rc;
    wstring devicePath;
};

BOOL CALLBACK enumMonProc(HMONITOR m, HDC, LPRECT rc, LPARAM lp)
{
    auto* out = reinterpret_cast<vector<MonPair>*>(lp);
    MONITORINFOEXW mi{};
    mi.cbSize = sizeof(mi);
    if (GetMonitorInfoW(m, &mi))
        out->push_back({m, rc ? *rc : mi.rcMonitor, mi.szDevice});
    return TRUE;
}

bool decodeWallpaper(const wchar_t* path, WallpaperRegion& reg, std::array<unsigned, 576>* out24)
{
    if (!local(path))
        return false;
    WIN32_FILE_ATTRIBUTE_DATA attr{};
    if (!GetFileAttributesExW(path, GetFileExInfoStandard, &attr) || attr.nFileSizeHigh ||
        attr.nFileSizeLow > 28 * 1024 * 1024 ||
        (attr.dwFileAttributes & (FILE_ATTRIBUTE_OFFLINE | FILE_ATTRIBUTE_REPARSE_POINT)))
        return false;
    ComPtr<IWICImagingFactory> factory;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    ComPtr<IWICBitmapScaler> scaler;
    ComPtr<IWICFormatConverter> convert;
    UINT w = 0, h = 0;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(&factory))) ||
        FAILED(factory->CreateDecoderFromFilename(path, nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand,
                                                  &decoder)) ||
        FAILED(decoder->GetFrame(0, &frame)) || FAILED(frame->GetSize(&w, &h)) || !w || !h ||
        w > 12288 || h > 12288 || ULONGLONG(w) * h > 48000000ull ||
        FAILED(factory->CreateBitmapScaler(&scaler)) ||
        FAILED(scaler->Initialize(frame.Get(), 192, 108, WICBitmapInterpolationModeFant)) ||
        FAILED(factory->CreateFormatConverter(&convert)) ||
        FAILED(convert->Initialize(scaler.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone,
                                   nullptr, 0, WICBitmapPaletteTypeCustom)))
        return false;

    std::array<BYTE, 192 * 108 * 4> bytes{};
    if (FAILED(convert->CopyPixels(nullptr, 192 * 4, DWORD(bytes.size()), bytes.data())))
        return false;

    unsigned long long sumR = 0, sumG = 0, sumB = 0;
    double sumLum = 0.0;
    for (int i = 0; i < 192 * 108; ++i)
    {
        unsigned b = bytes[i * 4 + 0];
        unsigned g = bytes[i * 4 + 1];
        unsigned r = bytes[i * 4 + 2];
        reg.pixels[i] = 0xff000000u | (r << 16) | (g << 8) | b;
        sumR += r;
        sumG += g;
        sumB += b;
        sumLum += (0.2126 * r + 0.7152 * g + 0.0722 * b) / 255.0;
    }
    reg.dominantColor = (unsigned(sumR / (192 * 108)) << 16) | (unsigned(sumG / (192 * 108)) << 8) |
                        unsigned(sumB / (192 * 108));
    reg.avgLuminance = sumLum / double(192 * 108);
    reg.stamp = attr.ftLastWriteTime;
    reg.path = path;
    reg.valid = true;

    if (out24)
    {
        for (int y = 0; y < 24; ++y)
            for (int x = 0; x < 24; ++x)
            {
                unsigned sx = x * 8 + 4, sy = y * 4 + 2;
                (*out24)[y * 24 + x] = reg.pixels[std::min(107u, sy) * 192 + std::min(191u, sx)];
            }
        int passes = std::max(1, app.cfg.blur * 2);
        for (int pass = 0; pass < passes; ++pass)
        {
            auto copy = *out24;
            for (int y = 0; y < 24; ++y)
                for (int x = 0; x < 24; ++x)
                {
                    auto at = [&](int i, int j) {
                        return copy[std::clamp(j, 0, 23) * 24 + std::clamp(i, 0, 23)];
                    };
                    (*out24)[y * 24 + x] =
                        0xff000000u |
                        blend(at(x, y),
                              blend(blend(at(x - 1, y), at(x + 1, y), 50),
                                    blend(at(x, y - 1), at(x, y + 1), 50), 50),
                              68);
                }
        }
    }
    return true;
}

wstring queryMonitorWallpaperPath(HMONITOR mon, const vector<MonPair>& list)
{
    static bool querying = false;
    if (list.size() > 1 && !querying)
    {
        querying = true;
        ComPtr<IDesktopWallpaper> dw;
        if (SUCCEEDED(CoCreateInstance(CLSID_DesktopWallpaper, nullptr, CLSCTX_LOCAL_SERVER, IID_PPV_ARGS(&dw))))
        {
            UINT count = 0;
            if (SUCCEEDED(dw->GetMonitorDevicePathCount(&count)))
            {
                for (UINT i = 0; i < count; ++i)
                {
                    PWSTR id = nullptr;
                    if (FAILED(dw->GetMonitorDevicePathAt(i, &id)) || !id)
                        continue;
                    RECT mrc{};
                    bool matches = !mon;
                    if (mon && SUCCEEDED(dw->GetMonitorRECT(id, &mrc)))
                    {
                        for (auto& mp : list)
                            if (mp.mon == mon && EqualRect(&mp.rc, &mrc))
                                matches = true;
                    }
                    if (matches)
                    {
                        PWSTR wp = nullptr;
                        HRESULT hr = dw->GetWallpaper(id, &wp);
                        CoTaskMemFree(id);
                        if (SUCCEEDED(hr) && wp)
                        {
                            wstring p = wp;
                            CoTaskMemFree(wp);
                            if (local(p))
                            {
                                querying = false;
                                return p;
                            }
                        }
                        continue;
                    }
                    CoTaskMemFree(id);
                }
            }
        }
        querying = false;
    }
    wchar_t fallback[MAX_PATH]{};
    if (SystemParametersInfoW(SPI_GETDESKWALLPAPER, MAX_PATH, fallback, 0) && local(fallback))
        return fallback;
    return {};
}
} // namespace

void invalidateWallpapers()
{
    monitorRegions.clear();
    lastChecked.clear();
    legacyColor.reset();
    legacyBlur = -1;
}

const WallpaperRegion* wallpaperForMonitor(HMONITOR mon)
{
    if (!mon)
        mon = MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY);

    // Event-driven cache: only re-query on SPI_SETDESKWALLPAPER / WM_DISPLAYCHANGE (invalidateWallpapers()).
    if (auto it = monitorRegions.find(mon); it != monitorRegions.end() && it->second.valid)
        return &it->second;
    if (lastChecked.count(mon))
        return nullptr;

    lastChecked[mon] = GetTickCount64();
    vector<MonPair> list;
    EnumDisplayMonitors(nullptr, nullptr, enumMonProc, reinterpret_cast<LPARAM>(&list));
    RECT monRect{};
    for (auto& mp : list)
        if (mp.mon == mon)
            monRect = mp.rc;
    if (IsRectEmpty(&monRect))
        monRect = work(mon, true);

    auto path = queryMonitorWallpaperPath(mon, list);
    if (path.empty())
        return nullptr;
    WIN32_FILE_ATTRIBUTE_DATA attr{};
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &attr))
        return nullptr;

    auto& reg = monitorRegions[mon];
    if (reg.valid && reg.path == path && !CompareFileTime(&reg.stamp, &attr.ftLastWriteTime) &&
        EqualRect(&reg.monRect, &monRect))
        return &reg;

    reg.mon = mon;
    reg.monRect = monRect;
    bool primary = !list.empty() && list.front().mon == mon;
    if (!decodeWallpaper(path.c_str(), reg, primary ? &backdrop : nullptr))
    {
        reg.valid = false;
        return nullptr;
    }
    return &reg;
}

double wallpaperLuminanceAt(HMONITOR mon, RECT screenRect, unsigned* outAvgColor)
{
    auto* reg = wallpaperForMonitor(mon);
    if (!reg || !reg->valid)
    {
        if (outAvgColor)
            *outAvgColor = 0x182234;
        return 0.22;
    }
    if (IsRectEmpty(&screenRect) || width(reg->monRect) <= 0 || height(reg->monRect) <= 0)
    {
        if (outAvgColor)
            *outAvgColor = reg->dominantColor;
        return reg->avgLuminance;
    }
    int x0 = std::clamp(int((screenRect.left - reg->monRect.left) * 192LL / width(reg->monRect)), 0, 191);
    int x1 = std::clamp(int((screenRect.right - reg->monRect.left) * 192LL / width(reg->monRect)), x0 + 1, 192);
    int y0 = std::clamp(int((screenRect.top - reg->monRect.top) * 108LL / height(reg->monRect)), 0, 107);
    int y1 = std::clamp(int((screenRect.bottom - reg->monRect.top) * 108LL / height(reg->monRect)), y0 + 1, 108);

    unsigned long long sr = 0, sg = 0, sb = 0, count = 0;
    double lum = 0.0;
    for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x)
        {
            unsigned px = reg->pixels[y * 192 + x];
            unsigned r = (px >> 16) & 255, g = (px >> 8) & 255, b = px & 255;
            sr += r;
            sg += g;
            sb += b;
            lum += colorLuminance(px);
            ++count;
        }
    if (!count)
    {
        if (outAvgColor)
            *outAvgColor = reg->dominantColor;
        return reg->avgLuminance;
    }
    if (outAvgColor)
        *outAvgColor = (unsigned(sr / count) << 16) | (unsigned(sg / count) << 8) | unsigned(sb / count);
    return lum / double(count);
}

std::optional<unsigned> wallpaper()
{
    if (legacyBlur != app.cfg.blur || !legacyColor)
    {
        legacyBlur = app.cfg.blur;
        if (auto* reg = wallpaperForMonitor(nullptr))
            legacyColor = reg->dominantColor;
        else
            legacyColor.reset();
    }
    return legacyColor;
}
