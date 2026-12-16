#include <format>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.Storage.Streams.h>
#include <winrt/Windows.Data.Pdf.h>
#include <winrt/Windows.Graphics.Imaging.h>
#include "files.h"
#include <d3d11.h>
#include <d2d1_1.h>
#include <windows.data.pdf.interop.h>
namespace jobs
{
namespace
{
using namespace winrt::Windows::Storage;
using namespace winrt::Windows::Data::Pdf;
struct Renderer
{
    ComPtr<ID3D11Device> d;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<IPdfRendererNative> renderer;
    Renderer()
    {
        check(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr,
                                          D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION, &d,
                                          nullptr, &context)));
        ComPtr<IDXGIDevice> dxgi;
        check(SUCCEEDED(d.As(&dxgi)));
        check(SUCCEEDED(PdfCreateRenderer(dxgi.Get(), &renderer)));
    }
    void draw(PdfPage page, unsigned w, unsigned h, Streams::InMemoryRandomAccessStream ms)
    {
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = w;
        desc.Height = h;
        desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
        desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        ComPtr<ID3D11Texture2D> target, staging;
        check(SUCCEEDED(d->CreateTexture2D(&desc, nullptr, &target)));
        ComPtr<IDXGISurface> surface;
        check(SUCCEEDED(target.As(&surface)));
        auto params = PdfRenderParams(sc_PdfRenderParamsDefaultSrcRect, w, h);
        check(SUCCEEDED(renderer->RenderPageToSurface(reinterpret_cast<IUnknown*>(winrt::get_abi(page)),
                                                      surface.Get(), {}, &params)));
        desc.Usage = D3D11_USAGE_STAGING;
        desc.BindFlags = 0;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        check(SUCCEEDED(d->CreateTexture2D(&desc, nullptr, &staging)));
        context->CopyResource(staging.Get(), target.Get());
        D3D11_MAPPED_SUBRESOURCE mapped{};
        vector<uint8_t> pixels(w * h * 4);
        check(SUCCEEDED(context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped)));
        for (unsigned y = 0; y < h; y++)
            memcpy(pixels.data() + y * w * 4, static_cast<BYTE*>(mapped.pData) + y * mapped.RowPitch, w * 4);
        context->Unmap(staging.Get(), 0);
        using namespace winrt::Windows::Graphics::Imaging;
        auto enc = BitmapEncoder::CreateAsync(BitmapEncoder::JpegEncoderId(), ms).get();
        enc.SetPixelData(BitmapPixelFormat::Bgra8, BitmapAlphaMode::Ignore, w, h, 96, 96, pixels);
        enc.FlushAsync().get();
    }
};
struct Document
{
    File file;
    DWORD pos = 0;
    vector<DWORD> offsets{0};
    int pages = 0;
    void write(std::string_view s)
    {
        check(pos + s.size() <= 256 * 1024 * 1024);
        file.write(s.data(), DWORD(s.size()));
        pos += DWORD(s.size());
    }
    void object(int id)
    {
        offsets.resize(std::max(offsets.size(), size_t(id + 1)));
        offsets[id] = pos;
        write(std::format("{} 0 obj\n", id));
    }
    Document(const fs::path& dest) : file(dest, true)
    {
        write("%PDF-1.4\n%\xE2\xE3\xCF\xD3\n");
        object(1);
        write("<< /Type /Catalog /Pages 2 0 R >>\nendobj\n");
    }
    void add(Renderer& renderer, PdfPage page, bool compactCopy)
    {
        auto size = page.Size();
        check(size.Width >= 1 && size.Height >= 1 && size.Width <= 30000 && size.Height <= 30000);
        auto ratio = std::min(compactCopy ? 1. : 2.,
                              (compactCopy ? 1400. : 3000.) / std::max(size.Width, size.Height));
        unsigned w = std::max(1u, unsigned(size.Width * ratio)),
                 h = std::max(1u, unsigned(size.Height * ratio));
        Streams::InMemoryRandomAccessStream ms;
        renderer.draw(page, w, h, ms);
        checkpoint();
        auto n = ms.Size();
        check(n >= 4 && n < 32 * 1024 * 1024);
        Streams::DataReader reader(ms.GetInputStreamAt(0));
        check(reader.LoadAsync(unsigned(n)).get() == n);
        vector<uint8_t> bytes(static_cast<size_t>(n));
        reader.ReadBytes(bytes);
        check(bytes[0] == 255 && bytes[1] == 216 && bytes[n - 2] == 255 && bytes[n - 1] == 217);
        int id = 3 + pages++ * 3;
        auto x = size.Width * .75, y = size.Height * .75;
        object(id);
        write(std::format("<< /Type /Page /Parent 2 0 R /MediaBox [0 0 {:.3f} {:.3f}] /Resources << /XObject "
                          "<< /Im {} 0 R >> >> /Contents {} 0 R >>\nendobj\n",
                          x, y, id + 2, id + 1));
        auto draw = std::format("q {:.3f} 0 0 {:.3f} 0 0 cm /Im Do Q\n", x, y);
        object(id + 1);
        write(std::format("<< /Length {} >>\nstream\n{}endstream\nendobj\n", draw.size(), draw));
        object(id + 2);
        write(std::format("<< /Type /XObject /Subtype /Image /Width {} /Height {} /ColorSpace /DeviceRGB "
                          "/BitsPerComponent 8 /Filter /DCTDecode /Length {} >>\nstream\n",
                          w, h, n));
        write({reinterpret_cast<const char*>(bytes.data()), size_t(n)});
        write("\nendstream\nendobj\n");
        reader.Close();
        ms.Close();
        page.Close();
    }
    void finish()
    {
        check(pages > 0);
        object(2);
        write(std::format("<< /Type /Pages /Count {} /Kids [", pages));
        for (int i = 0; i < pages; i++)
            write(std::format("{} 0 R ", 3 + i * 3));
        write("] >>\nendobj\n");
        auto start = pos;
        write(std::format("xref\n0 {}\n0000000000 65535 f \n", offsets.size()));
        for (size_t i = 1; i < offsets.size(); i++)
            write(std::format("{:010} 00000 n \n", offsets[i]));
        write(std::format("trailer\n<< /Size {} /Root 1 0 R >>\nstartxref\n{}\n%%EOF\n", offsets.size(),
                          start));
        file.finish();
    }
};
PdfDocument readPdf(const fs::path& path)
{
    check(lower(path.extension().wstring()) == L".pdf");
    File in(path);
    check(in.size() <= 64 * 1024 * 1024);
    auto file = StorageFile::GetFileFromPathAsync(path.wstring()).get();
    auto doc = PdfDocument::LoadFromFileAsync(file).get();
    check(doc.PageCount() > 0 && doc.PageCount() <= 1000 && !doc.IsPasswordProtected());
    return doc;
}
} // namespace
unsigned pdfCount(const fs::path& src)
{
    return readPdf(src).PageCount();
}
void pdf(const vector<wstring>& paths, const fs::path& dest, bool compactCopy, bool split, unsigned first,
         unsigned last)
{
    check(!paths.empty() && paths.size() <= 16 && first >= 1);
    Renderer renderer;
    std::unique_ptr<Document> out;
    if (split)
    {
        check(safePath(dest, false) && CreateDirectoryW(dest.c_str(), nullptr));
    }
    unsigned done = 0;
    for (auto& path : paths)
    {
        auto doc = readPdf(path);
        unsigned end = last ? last : doc.PageCount();
        check(end <= doc.PageCount() && end >= first && done + end - first + 1 <= 200);
        for (unsigned n = first; n <= end; n++)
        {
            checkpoint();
            if (!out)
                out = std::make_unique<Document>(split ? dest / (L"Page-" + to_wstring(done + 1) + L".pdf")
                                                       : dest);
            out->add(renderer, doc.GetPage(n - 1), compactCopy);
            ++done;
            if (split)
            {
                out->finish();
                out.reset();
            }
            progress = int(100 * done / (done + end - n + paths.size() - 1));
        }
    }
    if (out)
        out->finish();
}
} // namespace jobs
