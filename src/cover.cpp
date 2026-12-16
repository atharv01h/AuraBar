#include "base.h"
#include <wincodec.h>
#include <shcore.h>
Icon decodeCover(IUnknown* input)
{
    ComPtr<IStream> stream;
    ComPtr<IWICImagingFactory> factory;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    ComPtr<IWICBitmapScaler> scaler;
    ComPtr<IWICFormatConverter> convert;
    UINT w = 0, h = 0;
    if (FAILED(CreateStreamOverRandomAccessStream(input, IID_PPV_ARGS(&stream))) ||
        FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(&factory))) ||
        FAILED(factory->CreateDecoderFromStream(stream.Get(), nullptr, WICDecodeMetadataCacheOnDemand,
                                                &decoder)) ||
        FAILED(decoder->GetFrame(0, &frame)) || FAILED(frame->GetSize(&w, &h)) || !w || !h || w > 4096 ||
        h > 4096 || w * h > 12000000 || FAILED(factory->CreateBitmapScaler(&scaler)) ||
        FAILED(scaler->Initialize(frame.Get(), 96, 96, WICBitmapInterpolationModeLinear)) ||
        FAILED(factory->CreateFormatConverter(&convert)) ||
        FAILED(convert->Initialize(scaler.Get(), GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone,
                                   nullptr, 0, WICBitmapPaletteTypeCustom)))
        return {};
    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = 96;
    bi.bmiHeader.biHeight = -96;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    void* bits = nullptr;
    ICONINFO info{};
    info.fIcon = TRUE;
    info.hbmColor = CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    std::array<BYTE, 96 * 12> mask{};
    info.hbmMask = CreateBitmap(96, 96, 1, 1, mask.data());
    Icon result;
    if (bits && info.hbmMask &&
        SUCCEEDED(convert->CopyPixels(nullptr, 384, 384 * 96, static_cast<BYTE*>(bits))))
        result = owned(CreateIconIndirect(&info));
    DeleteObject(info.hbmMask);
    DeleteObject(info.hbmColor);
    return result;
}
