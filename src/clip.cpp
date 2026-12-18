#include "clip.h"
#include "app.h"

namespace
{
vector<ClipEntry> history;
bool listening = false;
HWND boundHwnd = nullptr;
constexpr size_t kMaxChars = 4096;

Icon captureBitmapThumb(HBITMAP srcBmp, int& outW, int& outH)
{
    if (!srcBmp)
        return {};
    BITMAP bm{};
    if (!GetObjectW(srcBmp, sizeof bm, &bm) || bm.bmWidth <= 0 || bm.bmHeight <= 0)
        return {};
    outW = bm.bmWidth;
    outH = bm.bmHeight;
    constexpr int kThumb = 64;
    HDC scr = GetDC(nullptr), srcDc = CreateCompatibleDC(scr), dstDc = CreateCompatibleDC(scr);
    auto oldSrc = SelectObject(srcDc, srcBmp);
    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = kThumb;
    bi.bmiHeader.biHeight = -kThumb;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    void* bits = nullptr;
    HBITMAP colBmp = CreateDIBSection(dstDc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    HBITMAP maskBmp = CreateBitmap(kThumb, kThumb, 1, 1, nullptr);
    Icon out;
    if (colBmp && maskBmp)
    {
        auto oldDst = SelectObject(dstDc, colBmp);
        SetStretchBltMode(dstDc, HALFTONE);
        StretchBlt(dstDc, 0, 0, kThumb, kThumb, srcDc, 0, 0, bm.bmWidth, bm.bmHeight, SRCCOPY);
        if (bits)
        {
            auto* px = static_cast<unsigned*>(bits);
            for (int i = 0; i < kThumb * kThumb; ++i)
                px[i] |= 0xff000000u;
        }
        SelectObject(dstDc, oldDst);
        ICONINFO ii{};
        ii.fIcon = TRUE;
        ii.hbmColor = colBmp;
        ii.hbmMask = maskBmp;
        if (HICON ico = CreateIconIndirect(&ii))
            out = Icon(ico, DestroyIcon);
    }
    if (colBmp)
        DeleteObject(colBmp);
    if (maskBmp)
        DeleteObject(maskBmp);
    SelectObject(srcDc, oldSrc);
    DeleteDC(srcDc);
    DeleteDC(dstDc);
    ReleaseDC(nullptr, scr);
    return out;
}

void pruneUnpinned()
{
    size_t cap = size_t(std::clamp(app.cfg.capacity, 8, 64));
    while (history.size() > cap)
    {
        auto it = std::find_if(history.rbegin(), history.rend(), [](const ClipEntry& e) { return !e.pinned; });
        if (it == history.rend())
        {
            history.pop_back();
            continue;
        }
        history.erase(std::next(it).base());
    }
}

void sortPinnedFirst()
{
    std::stable_partition(history.begin(), history.end(), [](const ClipEntry& e) { return e.pinned; });
}

bool clipboardPermitted()
{
    UINT fmtExclude = RegisterClipboardFormatW(L"ExcludeClipboardContentFromMonitorProcessing");
    if (fmtExclude && IsClipboardFormatAvailable(fmtExclude))
        return false;
    UINT fmtHistory = RegisterClipboardFormatW(L"CanIncludeInClipboardHistory");
    if (fmtHistory && IsClipboardFormatAvailable(fmtHistory))
    {
        if (HANDLE hData = GetClipboardData(fmtHistory))
        {
            if (auto* p = static_cast<const DWORD*>(GlobalLock(hData)))
            {
                bool allow = (*p != 0);
                GlobalUnlock(hData);
                if (!allow)
                    return false;
            }
        }
    }
    return true;
}
wstring clipTimestamp()
{
    wchar_t s[64]{};
    GetTimeFormatEx(nullptr, 0, nullptr, app.cfg.format ? L"h:mm tt" : L"HH:mm", s, 64);
    return s;
}
} // namespace

void clipSyncListener(HWND h)
{
    bool want = !app.testing && !app.quitting && app.cfg.clipHistory && !app.cfg.privacy && h && IsWindow(h);
    if (!want)
    {
        if (listening && boundHwnd)
            RemoveClipboardFormatListener(boundHwnd);
        listening = false;
        boundHwnd = nullptr;
        if (app.cfg.privacy || !app.cfg.clipHistory)
            history.clear();
        return;
    }
    if (listening && boundHwnd == h)
        return;
    if (listening && boundHwnd)
        RemoveClipboardFormatListener(boundHwnd);
    if (AddClipboardFormatListener(h))
    {
        listening = true;
        boundHwnd = h;
    }
}

void clipOnUpdate()
{
    if (!app.cfg.clipHistory || app.cfg.privacy || app.testing)
        return;
    bool hasText = IsClipboardFormatAvailable(CF_UNICODETEXT) != FALSE;
    bool hasBmp = !hasText && IsClipboardFormatAvailable(CF_BITMAP) != FALSE;
    if ((!hasText && !hasBmp) || !OpenClipboard(boundHwnd))
        return;
    wstring text;
    Icon thumb;
    int bw = 0, bh = 0;
    if (clipboardPermitted())
    {
        if (hasText)
        {
            if (HANDLE hData = GetClipboardData(CF_UNICODETEXT))
            {
                if (auto* p = static_cast<const wchar_t*>(GlobalLock(hData)))
                {
                    size_t len = wcsnlen(p, kMaxChars + 1);
                    if (len > 0 && len <= kMaxChars)
                        text.assign(p, len);
                    GlobalUnlock(hData);
                }
            }
        }
        else if (hasBmp)
        {
            thumb = captureBitmapThumb(static_cast<HBITMAP>(GetClipboardData(CF_BITMAP)), bw, bh);
        }
    }
    CloseClipboard();

    if (thumb)
    {
        wstring label = L"Image  " + to_wstring(bw) + L" × " + to_wstring(bh);
        history.insert(history.begin(), {std::move(label), clipTimestamp(), std::move(thumb), true, false, false, bw, bh});
        sortPinnedFirst();
        pruneUnpinned();
        return;
    }

    auto first = text.find_first_not_of(L" \t\r\n");
    if (first == wstring::npos)
        return;

    bool isLink = text.starts_with(L"https://") || text.starts_with(L"http://");
    bool wasPinned = false;
    for (const auto& e : history)
        if (!e.isImage && e.text == text && e.pinned)
            wasPinned = true;
    std::erase_if(history, [&](const ClipEntry& e) { return !e.isImage && e.text == text; });
    history.insert(history.begin(), {std::move(text), clipTimestamp(), {}, false, isLink, wasPinned, 0, 0});
    sortPinnedFirst();
    pruneUnpinned();
}

const vector<ClipEntry>& clipEntries()
{
    return history;
}

bool clipRestore(size_t index)
{
    if (index >= history.size() || app.testing)
        return false;
    if (history[index].isImage && history[index].thumb)
    {
        HDC scr = GetDC(nullptr), dst = CreateCompatibleDC(scr);
        HBITMAP outBmp = CreateCompatibleBitmap(scr, 64, 64);
        if (outBmp)
        {
            auto old = SelectObject(dst, outBmp);
            DrawIconEx(dst, 0, 0, history[index].thumb.get(), 64, 64, 0, nullptr, DI_NORMAL);
            SelectObject(dst, old);
        }
        DeleteDC(dst);
        ReleaseDC(nullptr, scr);
        if (!outBmp || !OpenClipboard(app.main))
        {
            if (outBmp)
                DeleteObject(outBmp);
            return false;
        }
        EmptyClipboard();
        bool ok = SetClipboardData(CF_BITMAP, outBmp) != nullptr;
        CloseClipboard();
        if (!ok)
            DeleteObject(outBmp);
        return ok;
    }
    const auto& s = history[index].text;
    size_t bytes = (s.size() + 1) * sizeof(wchar_t);
    HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (!mem)
        return false;
    void* dst = GlobalLock(mem);
    if (!dst)
    {
        GlobalFree(mem);
        return false;
    }
    memcpy(dst, s.c_str(), bytes);
    GlobalUnlock(mem);
    if (!OpenClipboard(app.main))
    {
        GlobalFree(mem);
        return false;
    }
    EmptyClipboard();
    if (!SetClipboardData(CF_UNICODETEXT, mem))
    {
        CloseClipboard();
        GlobalFree(mem);
        return false;
    }
    CloseClipboard();
    return true;
}

void clipTogglePin(size_t index)
{
    if (index >= history.size())
        return;
    history[index].pinned = !history[index].pinned;
    sortPinnedFirst();
}

void clipDelete(size_t index)
{
    if (index < history.size())
        history.erase(history.begin() + index);
}

void clipClear()
{
    history.clear();
}

