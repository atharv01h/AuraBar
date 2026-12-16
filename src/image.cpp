#include "files.h"
#include <wincodec.h>
namespace jobs
{
void convert(const fs::path& src, const fs::path& dest, bool jpeg, unsigned limit)
{
    auto ok = [](HRESULT hr) { check(SUCCEEDED(hr)); };
    File in(src);
    check(in.size() <= 48 * 1024 * 1024);
    ComPtr<IWICImagingFactory> factory;
    ok(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory)));
    ComPtr<IWICBitmapDecoder> decoder;
    ok(factory->CreateDecoderFromFileHandle(ULONG_PTR(in.h), nullptr, WICDecodeMetadataCacheOnDemand,
                                            &decoder));
    UINT frames = 0;
    ok(decoder->GetFrameCount(&frames));
    check(frames == 1);
    ComPtr<IWICBitmapFrameDecode> frame;
    ok(decoder->GetFrame(0, &frame));
    UINT w = 0, h = 0;
    ok(frame->GetSize(&w, &h));
    check(w && h && ULONGLONG(w) * h <= 24000000 && w <= 32768 && h <= 32768);
    progress = 20;
    checkpoint();
    ComPtr<IWICBitmapSource> image;
    ok(frame.As(&image));
    if (limit && std::max(w, h) > limit)
    {
        auto factor = double(limit) / std::max(w, h);
        w = std::max(1u, UINT(w * factor));
        h = std::max(1u, UINT(h * factor));
        ComPtr<IWICBitmapScaler> scaled;
        ok(factory->CreateBitmapScaler(&scaled));
        ok(scaled->Initialize(image.Get(), w, h, WICBitmapInterpolationModeFant));
        ok(scaled.As(&image));
    }
    ComPtr<IStream> stream;
    ok(CreateStreamOnHGlobal(nullptr, TRUE, &stream));
    ComPtr<IWICBitmapEncoder> encoder;
    ok(factory->CreateEncoder(jpeg ? GUID_ContainerFormatJpeg : GUID_ContainerFormatPng, nullptr, &encoder));
    ok(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache));
    ComPtr<IWICBitmapFrameEncode> target;
    ComPtr<IPropertyBag2> encoderOptions;
    ok(encoder->CreateNewFrame(&target, &encoderOptions));
    if (jpeg)
    {
        PROPBAG2 p{};
        wchar_t name[] = L"ImageQuality";
        p.pstrName = name;
        VARIANT v{};
        v.vt = VT_R4;
        v.fltVal = .86f;
        ok(encoderOptions->Write(1, &p, &v));
    }
    ok(target->Initialize(encoderOptions.Get()));
    ok(target->SetSize(w, h));
    auto format = jpeg ? GUID_WICPixelFormat24bppBGR : GUID_WICPixelFormat32bppBGRA;
    ok(target->SetPixelFormat(&format));
    ComPtr<IWICFormatConverter> converter;
    ok(factory->CreateFormatConverter(&converter));
    ok(converter->Initialize(image.Get(), format, WICBitmapDitherTypeNone, nullptr, 0,
                             WICBitmapPaletteTypeCustom));
    progress = 45;
    checkpoint();
    ok(target->WriteSource(converter.Get(), nullptr));
    ok(target->Commit());
    ok(encoder->Commit());
    progress = 90;
    checkpoint();
    STATSTG state{};
    ok(stream->Stat(&state, STATFLAG_NONAME));
    check(state.cbSize.QuadPart < 128 * 1024 * 1024);
    ok(stream->Seek({}, STREAM_SEEK_SET, nullptr));
    File out(dest, true);
    vector<BYTE> bytes(65536);
    DWORD total = 0;
    for (;;)
    {
        ULONG n = 0;
        ok(stream->Read(bytes.data(), DWORD(bytes.size()), &n));
        if (!n)
            break;
        out.write(bytes.data(), n);
        total += n;
    }
    check(total == state.cbSize.QuadPart);
    out.finish();
}
} // namespace jobs
