#include "experience.h"

#include "hub.h"
#include "files.h"
#include <commdlg.h>
#include <thread>
#include <sstream>
namespace hub
{
namespace
{
std::thread worker;
wstring outcome, report;
vector<std::pair<wstring, wstring>> moves;
bool busy = false;
fs::path choose(wstring name, bool folder = false)
{
    if (folder)
    {
        ComPtr<IFileOpenDialog> d;
        ComPtr<IShellItem> item;
        PWSTR p = nullptr;
        if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&d))) ||
            FAILED(
                d->SetOptions(FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST | FOS_NOCHANGEDIR)) ||
            FAILED(d->Show(window)) || FAILED(d->GetResult(&item)) ||
            FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &p)))
            return {};
        fs::path path = p;
        CoTaskMemFree(p);
        return path;
    }
    wchar_t path[2049]{};
    wcscpy_s(path, name.c_str());
    OPENFILENAMEW f{sizeof f};
    f.hwndOwner = window;
    f.lpstrFile = path;
    f.nMaxFile = 2049;
    f.lpstrTitle = L"Choose a new name. Existing items will never be replaced.";
    f.lpstrFilter = L"All files\0*.*\0";
    f.Flags = OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST | OFN_EXPLORER;
    if (!GetSaveFileNameW(&f))
        return {};
    if (!jobs::safePath(path, false) ||
        lower(fs::path(path).extension().wstring()) != lower(fs::path(name).extension().wstring()))
    {
        warn(window, L"Choose an unused local name and keep the suggested extension.");
        return {};
    }
    return path;
}
void start(std::function<wstring()> fn)
{
    if (worker.joinable())
        return;
    jobs::progress = 0;
    jobs::cancel = false;
    report.clear();
    outcome.clear();
    moves.clear();
    busy = true;
    try
    {
        worker = std::thread([fn] {
            auto hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            try
            {
                outcome = fn();
            }
            catch (...)
            {
                outcome = jobs::cancel ? L"Cancelled. Completed items remain."
                                       : L"Stopped. Check file type, size, permissions or name collision. "
                                         L"Completed items remain.";
            }
            if (SUCCEEDED(hr))
                CoUninitialize();
            PostMessageW(app.main, WM_APP + 114, 0, 0);
        });
        SetTimer(window, 86, 250, nullptr);
    }
    catch (...)
    {
        busy = false;
        speak(L"Cannot start operation.");
    }
}
void output(wstring label, wstring detail, wstring name, std::function<void(fs::path)> operation)
{
    row(label, detail, L"Save as", [=] {
        auto path = choose(name);
        if (!path.empty())
            start([=] {
                operation(path);
                return L"Saved   " + path.wstring();
            });
    });
}
void textRows()
{
    auto data = text;
    std::wistringstream stream(data);
    wstring part, clean;
    int words = 0;
    while (stream >> part)
    {
        if (words++)
            clean += L" ";
        clean += part;
    }
    row(to_wstring(words) + L" words   ·   " + to_wstring(data.size()) + L" UTF-16 units", data, L"Copy",
        [data] { copy(data); });
    row(L"Normalize whitespace", clean, L"Copy", [clean] { copy(clean); });
    auto url = lower(data);
    if ((url.starts_with(L"https://") || url.starts_with(L"http://")) && data.size() <= 2048 &&
        data.find_first_of(L" \r\n\t<>\"\\@") == wstring::npos)
        row(L"Open link in default browser", data, L"Open ↗", [data] {
            if (confirm(window, L"Open this address in your browser?\n\n" + data) &&
                INT_PTR(ShellExecuteW(window, L"open", data.c_str(), nullptr, nullptr, SW_SHOWNORMAL)) <= 32)
                speak(L"Unable to open this address.");
        });
    if (enabled(Pocket) && !app.cfg.privacy)
        row(L"Add a copy to AuraPocket", L"Temporary until pinned.", L"Store",
            [data] { pocketAdd(data, false); });
    output(L"Generate QR code", L"Local bitmap   ·   up to 1,600 UTF-8 bytes", L"QR.bmp",
           [=](auto p) { jobs::qr(data, p); });
    output(L"Save as text", L"Unicode text file. Links are saved as plain text.", L"Note.txt", [=](auto p) {
        jobs::File out(p, true);
        WORD bom = 0xfeff;
        out.write(&bom, 2);
        out.write(data.data(), DWORD(data.size() * 2));
        out.finish();
    });
}
void relocate(vector<wstring> paths, int kind)
{
    auto first = fs::path(paths.front());
    auto dst = choose(first.filename().wstring(), kind != 2);
    if (dst.empty())
        return;
    vector<std::pair<fs::path, fs::path>> work;
    wstring review;
    for (auto& s : paths)
    {
        auto src = fs::path(s);
        auto to = dst / src.filename();
        if (kind == 2)
            to = paths.size() == 1
                     ? dst
                     : dst.parent_path() / (dst.stem().wstring() + L"-" + to_wstring(work.size() + 1) +
                                            src.extension().wstring());
        if (!jobs::safePath(src) || !jobs::safePath(to, false) ||
            lower(to.extension().wstring()) != lower(src.extension().wstring()) ||
            PathIsDirectoryW(src.c_str()))
            return speak(L"Choose regular files and unused names with the same extension.");
        work.emplace_back(src, to);
        if (work.size() <= 5)
            review += L"\n" + src.filename().wstring() + L" → " + to.wstring();
    }
    if (!confirm(
            window,
            (kind ? L"Move or rename " : L"Copy ") + to_wstring(work.size()) +
                L" files? Existing files are never replaced. Completed changes remain if interrupted.\n" +
                review))
        return;
    start([=] {
        size_t n = 0;
        for (auto& [src, to] : work)
        {
            jobs::checkpoint();
            jobs::check(jobs::safePath(src) && jobs::safePath(to, false));
            if (kind)
            {
                jobs::check(MoveFileExW(src.c_str(), to.c_str(), MOVEFILE_WRITE_THROUGH) != 0);
                moves.emplace_back(src.wstring(), to.wstring());
            }
            else
            {
                jobs::File in(src), out(to, true);
                vector<BYTE> buf(131072);
                while (auto got = in.read(buf.data(), DWORD(buf.size())))
                    out.write(buf.data(), got);
                out.finish();
            }
            jobs::progress = int(100 * ++n / work.size());
        }
        return to_wstring(n) + L" files completed";
    });
}
void browse()
{
    ComPtr<IFileOpenDialog> d;
    ComPtr<IShellItemArray> list;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&d))) ||
        FAILED(d->SetOptions(FOS_ALLOWMULTISELECT | FOS_FILEMUSTEXIST | FOS_FORCEFILESYSTEM |
                             FOS_NOCHANGEDIR)) ||
        FAILED(d->Show(window)) || FAILED(d->GetResults(&list)))
        return;
    DWORD count = 0;
    if (FAILED(list->GetCount(&count)) || count > 64)
        return speak(L"Choose up to 64 items.");
    vector<wstring> picks;
    for (DWORD i = 0; i < count; i++)
    {
        ComPtr<IShellItem> item;
        PWSTR p = nullptr;
        if (FAILED(list->GetItemAt(i, &item)) || FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &p)))
            return;
        wstring path = p;
        CoTaskMemFree(p);
        if (!local(path))
            return speak(L"Choose local items.");
        picks.push_back(path);
    }
    files = std::move(picks);
}
} // namespace
void stopJob()
{
    jobs::cancel = true;
    if (worker.joinable())
        worker.join();
    busy = false;
    report.clear();
    outcome.clear();
    moves.clear();
}
void finishJob()
{
    if (!busy || !worker.joinable())
        return;
    worker.join();
    busy = false;
    if (window)
        KillTimer(window, 86);
    for (auto& [a, b] : moves)
        trackUndo(a, b);
    if (!moves.empty())
        files.clear();
    moves.clear();
    report = std::move(outcome);
    bool stopped=report.starts_with(L"Stopped")||report.starts_with(L"Cancelled");
    pushEvent(Transfer,stopped?L"Operation stopped":L"File operation finished",report,stopped?ErrorTone:FileTone,stopped);
    if (window && page == Drop)
    {
        speak(L"Operation finished");
        rebuild(true);
    }
}
void dropRows()
{
    if (busy)
    {
        row(L"Processing   ·   " + to_wstring(jobs::progress.load()) + L"%",
            L"Cancellation takes effect at the next safe point.", L"Cancel", [] { jobs::cancel = true; });
        if (window)
            SetTimer(window, 86, 250, nullptr);
        return;
    }
    if (!report.empty())
        row(L"Last operation", report, L"Details", [] {
            if (MessageBoxW(window, (report + L"\n\nCopy this result?").c_str(), L"AuraDrop", MB_YESNO) ==
                IDYES)
                copy(report);
        });
    if (files.empty() && text.empty())
    {
        row(L"Choose local files", L"Drop up to 64 files or folders onto the Command Center icon.", L"Browse",
            browse);
        row(L"Paste from clipboard", L"Use copied files, a link or text   ·   Ctrl + V", L"Paste", [] {
            ComPtr<IDataObject> d;
            if (SUCCEEDED(OleGetClipboard(&d)))
                consumeData(d.Get(), false);
        });
        row(L"Images", L"Export clean PNG, resize or compress as JPEG.");
        row(L"Archives & files", L"Create ZIP, unpack supported ZIP files or calculate SHA-256.");
        row(L"Text & links", L"Type above to count words, clean whitespace or generate a QR code.");
        return;
    }
    if (files.empty())
    {
        textRows();
        return;
    }
    auto paths = files;
    auto first = fs::path(paths.front());
    auto ext = lower(first.extension().wstring());
    row(to_wstring(paths.size()) + L" selected   ·   " + first.filename().wstring(),
        first.parent_path().wstring(), L"Copy paths", [paths] {
            wstring s;
            for (auto& a : paths)
                s += a + L"\r\n";
            copy(s);
        });
    if (enabled(Pocket) && !app.cfg.privacy)
        row(L"Keep references in AuraPocket", L"Original items remain in place.", L"Add", [paths] {
            for (auto& path : paths)
                pocketAdd(path, true);
        });
    if (paths.size() <= 16 && std::all_of(paths.begin(), paths.end(), [](auto& path) {
            return lower(fs::path(path).extension().wstring()) == L".pdf";
        }))
    {
        auto exportPDF = [paths](bool compactCopy, bool split, bool range) {
            unsigned firstPage = 1, last = 0;
            if (range)
            {
                std::wistringstream in(input());
                wchar_t dash = 0;
                wstring rest;
                if (!(in >> firstPage >> dash >> last) || dash != '-' || firstPage < 1 || last < firstPage ||
                    last > 1000 || in >> rest)
                    return speak(L"Type a page range above, for example 2-4.");
            }
            auto destination = choose(split ? L"Pages" : L"Flattened.pdf");
            if (destination.empty())
                return;
            if (!confirm(window, L"Create image-only PDF copies in selection order? Text search, forms, "
                                 L"links, accessibility data and digital signatures will be lost. Originals "
                                 L"are preserved. Up to 200 pages."))
                return;
            start([=] {
                jobs::pdf(paths, destination, compactCopy, split, firstPage, last);
                return L"PDF export finished";
            });
        };
        row(paths.size() == 1 ? L"Compact PDF copy" : L"Merge PDFs",
            L"Image-only export. Size reduction varies.", L"Export",
            [=] { exportPDF(paths.size() == 1, false, false); });
        if (paths.size() == 1)
        {
            row(L"Extract PDF pages", L"Type a range such as 2-5 above for an image-only PDF.", L"Export",
                [=] { exportPDF(false, false, true); });
            row(L"Split PDF", L"One image-only PDF per page in a new folder.", L"Split",
                [=] { exportPDF(false, true, false); });
        }
    }
    if (paths.size() == 1)
    {
        if (ext == L".zip")
            output(L"Extract ZIP", L"Stored and Deflate entries only. Choose a new folder name.",
                   L"Extracted", [=](auto p) { jobs::extract(first, p); });
        if (ext == L".jpg" || ext == L".jpeg" || ext == L".png" || ext == L".bmp" || ext == L".tiff")
        {
            output(L"Export clean PNG", L"Re-encode pixels without copying source metadata.", L"Clean.png",
                   [=](auto p) { jobs::convert(first, p, false, 0); });
            output(L"Resize to fit 1280 px", L"Preserve aspect ratio. No enlargement.", L"Resized.png",
                   [=](auto p) { jobs::convert(first, p, false, 1280); });
            output(L"Compress JPEG", L"86% quality   ·   transparency is lost", L"Compressed.jpg",
                   [=](auto p) { jobs::convert(first, p, true, 0); });
        }
        row(L"Windows properties", L"File size, details and associated application", L"View ↗", [first] {
            if (!SHObjectProperties(window, SHOP_FILEPATH, first.c_str(), nullptr))
                speak(L"Properties unavailable.");
        });
    }
    output(L"Create ZIP", L"Up to 32 MiB per file, 256 MiB total and 2,048 entries.", L"Archive.zip",
           [paths](auto p) { jobs::archive(paths, p); });
    row(L"Calculate size", L"Include local folders. Skip system and linked items.", L"Calculate", [paths] {
        start([=] {
            ULONGLONG bytes = 0;
            unsigned count = 0;
            auto visit = [&](auto& self, fs::path p, int level) -> void {
                jobs::checkpoint();
                jobs::check(++count <= 100000 && level < 40);
                if (!jobs::safePath(p))
                    return;
                if (fs::is_directory(p))
                {
                    for (auto& a : fs::directory_iterator(p))
                        self(self, a.path(), level + 1);
                }
                else
                    bytes += fs::file_size(p);
            };
            for (auto& p : paths)
                visit(visit, p, 0);
            return to_wstring(bytes) + L" bytes";
        });
    });
    if (std::none_of(paths.begin(), paths.end(), [](auto& p) { return PathIsDirectoryW(p.c_str()); }))
    {
        row(L"SHA-256 checksums", L"Read in 64 KiB blocks.", L"Calculate", [paths] {
            start([=] {
                wstring s;
                for (auto& p : paths)
                    s += jobs::hash(p) + L"   " + fs::path(p).filename().wstring() + L"\r\n";
                return s;
            });
        });
        row(L"Copy files", L"Choose a destination folder.", L"Copy", [paths] { relocate(paths, 0); });
        row(L"Move files", L"Same drive only. Recovery is session-based.", L"Move",
            [paths] { relocate(paths, 1); });
        row(L"Rename files", L"Choose a new name. Multiple items get numbered suffixes.", L"Rename",
            [paths] { relocate(paths, 2); });
    }
    row(L"Clear selection", L"Keep all original files.", L"Clear", [] {
        files.clear();
        report.clear();
    });
}
} // namespace hub
