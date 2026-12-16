#include "app.h"
#include <wincodec.h>
std::array<unsigned, 576> backdrop{};
namespace
{
std::optional<unsigned> sample(const wchar_t* path)
{
    if (!local(path))
        return {};
    WIN32_FILE_ATTRIBUTE_DATA attr{};
    if (!GetFileAttributesExW(path, GetFileExInfoStandard, &attr) || attr.nFileSizeHigh ||
        attr.nFileSizeLow > 24 * 1024 * 1024 ||
        (attr.dwFileAttributes & (FILE_ATTRIBUTE_OFFLINE | FILE_ATTRIBUTE_REPARSE_POINT)))
        return {};
    ComPtr<IWICImagingFactory> factory;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    ComPtr<IWICBitmapScaler> scaler;
    ComPtr<IWICFormatConverter> convert;
    UINT width = 0, height = 0;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(&factory))) ||
        FAILED(factory->CreateDecoderFromFilename(path, nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand,
                                                  &decoder)) ||
        FAILED(decoder->GetFrame(0, &frame)) || FAILED(frame->GetSize(&width, &height)) || !height ||
        !width || width > 8192 || height > 8192 || width * height > 20000000 ||
        FAILED(factory->CreateBitmapScaler(&scaler)) ||
        FAILED(scaler->Initialize(frame.Get(), 24, 24, WICBitmapInterpolationModeFant)) ||
        FAILED(factory->CreateFormatConverter(&convert)) ||
        FAILED(convert->Initialize(scaler.Get(), GUID_WICPixelFormat24bppRGB, WICBitmapDitherTypeNone,
                                   nullptr, 0, WICBitmapPaletteTypeCustom)))
        return {};
    BYTE pixels[24 * 24 * 3]{};
    if (FAILED(convert->CopyPixels(nullptr, 24 * 3, sizeof pixels, pixels)))
        return {};
    unsigned r = 0, g = 0, b = 0;
    for (unsigned i = 0; i < sizeof pixels; i += 3)
    {
        backdrop[i / 3] = 0xff000000 | (pixels[i] << 16) | (pixels[i + 1] << 8) | pixels[i + 2];
        r += pixels[i];
        g += pixels[i + 1];
        b += pixels[i + 2];
    }
    int passes = std::max(1, app.cfg.blur * 3);
    for (int pass = 0; pass < passes; pass++)
    {
        auto copy = backdrop;
        for (int y = 0; y < 24; y++)
            for (int x = 0; x < 24; x++)
            {
                auto at = [&](int i, int j) {
                    return copy[std::clamp(j, 0, 23) * 24 + std::clamp(i, 0, 23)];
                };
                backdrop[y * 24 + x] =
                    0xff000000 |
                    blend(at(x, y), blend(blend(at(x - 1, y), at(x + 1, y), 50), blend(at(x, y - 1), at(x, y + 1), 50), 50),
                          68);
            }
    }
    return (r / 576 << 16) | (g / 576 << 8) | (b / 576);
}
} // namespace
std::optional<unsigned> wallpaper()
{
    static wstring previous;
    static int amount = -1;
    static std::optional<unsigned> color;
    static FILETIME stamp{};
    wchar_t path[MAX_PATH]{};
    if (!SystemParametersInfoW(SPI_GETDESKWALLPAPER, MAX_PATH, path, 0) || !local(path))
        return {};
    WIN32_FILE_ATTRIBUTE_DATA attr{};
    if (!GetFileAttributesExW(path, GetFileExInfoStandard, &attr))
        return {};
    if (amount != app.cfg.blur || previous != path || CompareFileTime(&stamp, &attr.ftLastWriteTime))
    {
        amount = app.cfg.blur;
        previous = path;
        stamp = attr.ftLastWriteTime;
        color = sample(path);
    }
    return color;
}
