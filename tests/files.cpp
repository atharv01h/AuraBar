#include "files.h"
#include <iostream>
#include <iomanip>
#include <fstream>
#include <roapi.h>
using namespace jobs;
int main()
{
    auto dir = fs::temp_directory_path() /
               (L"AuraTools-" + to_wstring(GetCurrentProcessId()) + L"-" + to_wstring(GetTickCount64()));
    if (!fs::create_directory(dir))
        return 2;
    RoInitialize(RO_INIT_MULTITHREADED);
    try
    {
        auto source = dir / L"hello.txt";
        std::ofstream(source) << "abc";
        check(jobs::hash(source) == L"ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
        auto reject = [](auto fn) {
            bool error = false;
            try
            {
                fn();
            }
            catch (...)
            {
                error = true;
            }
            check(error);
        };
        reject([&] { File f(source, true); });
        for (auto s : {L"CON.txt", L"../a", L"..", L"a:ads", L"c|x", L"trailing.", L"dir\\file", L"lpt1.txt"})
            check(!safeName(s));
        fs::create_directory(dir / L"src");
        std::ofstream(dir / L"src" / L"東京.txt") << "abc";
        auto zip = dir / L"archive.zip";
        archive({source.wstring(), (dir / L"src").wstring()}, zip);
        extract(zip, dir / L"result");
        check(jobs::hash(dir / L"result" / L"src" / L"東京.txt") == jobs::hash(source));
        reject([&] { extract(zip, dir / L"result"); });
        std::ifstream stream(zip, std::ios::binary);
        std::string bytes((std::istreambuf_iterator<char>(stream)), {});
        for (auto at = bytes.find("hello.txt"); at != std::string::npos; at = bytes.find("hello.txt"))
            bytes.replace(at, 9, "../bad.xx");
        std::ofstream(dir / L"attack.zip", std::ios::binary) << bytes;
        reject([&] { extract(dir / L"attack.zip", dir / L"unsafe"); });
        check(!fs::exists(dir / L"bad.xx") && !fs::exists(dir / L"unsafe"));
        cancel = true;
        reject([&] { archive({source.wstring()}, dir / L"cancel.zip"); });
        cancel = false;
        check(!fs::exists(dir / L"cancel.zip"));
        qr(L"AuraBar", dir / L"test.bmp");
        check(fs::file_size(dir / L"test.bmp") > 1000);
        jobs::convert(dir / L"test.bmp", dir / L"test.png", false, 90);
        jobs::convert(dir / L"test.png", dir / L"test.jpg", true, 0);
        check(fs::file_size(dir / L"test.jpg") > 100);
        reject([&] { jobs::convert(source, dir / L"rejected.png", false, 0); });
        fs::remove(dir / L"test.png");
        fs::remove(dir / L"test.jpg");
        auto doc = dir / L"blank.pdf";
        {
            std::ofstream f(doc, std::ios::binary);
            f << "%PDF-1.4\n";
            vector<long long> offsets;
            for (auto item :
                 {"<< /Type /Catalog /Pages 2 0 R >>", "<< /Type /Pages /Count 1 /Kids [3 0 R] >>",
                  "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 320 240] /Resources << >> >>"})
            {
                offsets.push_back(f.tellp());
                f << offsets.size() << " 0 obj\n" << item << "\nendobj\n";
            }
            auto pos = f.tellp();
            f << "xref\n0 4\n0000000000 65535 f \n";
            for (auto offset : offsets)
                f << std::setfill('0') << std::setw(10) << offset << " 00000 n \n";
            f << "trailer\n<< /Size 4 /Root 1 0 R >>\nstartxref\n" << pos << "\n%%EOF\n";
        }
        jobs::pdf({doc.wstring(), doc.wstring()}, dir / L"merged.pdf", false, false);
        check(jobs::pdfCount(dir / L"merged.pdf") == 2);
        jobs::pdf({(dir / L"merged.pdf").wstring()}, dir / L"pages", true, true);
        check(jobs::pdfCount(dir / L"pages" / L"Page-2.pdf") == 1);
        jobs::pdf({(dir / L"merged.pdf").wstring()}, dir / L"range.pdf", true, false, 2, 2);
        check(jobs::pdfCount(dir / L"range.pdf") == 1);
        reject([&] { jobs::pdf({doc.wstring()}, dir / L"invalid.pdf", false, false, 3, 3); });
        for (auto p : {doc, dir / L"merged.pdf", dir / L"range.pdf", dir / L"pages" / L"Page-1.pdf",
                       dir / L"pages" / L"Page-2.pdf", dir / L"pages"})
            fs::remove(p);
        std::cout << "SHA256, archive, traversal, cancellation, no overwrite, QR, images and PDF passed\n";
    }
    catch (...)
    {
        std::cerr << "File tests failed, progress=" << progress << "\n";
        return 1;
    }
    for (auto p :
         {dir / L"hello.txt", dir / L"test.bmp", dir / L"archive.zip", dir / L"attack.zip",
          dir / L"src" / L"東京.txt", dir / L"result" / L"hello.txt", dir / L"result" / L"src" / L"東京.txt",
          dir / L"result" / L"src", dir / L"result", dir / L"src", dir})
        fs::remove(p);
    RoUninitialize();
}
