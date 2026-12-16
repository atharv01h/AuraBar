#include "hub.h"
#include <wrl.h>
void dropped(Bar&, HDROP);
namespace hub
{
namespace
{
FORMATETC format(CLIPFORMAT type)
{
    return {type, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};
}
bool takeFiles(HDROP hd, bool pocket)
{
    UINT count = DragQueryFileW(hd, 0xffffffff, nullptr, 0);
    if (!count || count > 64)
        return false;
    vector<wstring> next;
    for (UINT i = 0; i < count; i++)
    {
        wchar_t path[2049]{};
        if (DragQueryFileW(hd, i, nullptr, 0) > 2048 || !DragQueryFileW(hd, i, path, 2049) || !local(path) ||
            (GetFileAttributesW(path) & (FILE_ATTRIBUTE_OFFLINE | FILE_ATTRIBUTE_REPARSE_POINT)))
            return false;
        next.emplace_back(path);
    }
    if (pocket)
    {
        open(Pocket);
        for (auto& path : next)
            pocketAdd(path, true);
        rebuild(true);
    }
    else if (enabled(Drop))
    {
        text.clear();
        files = std::move(next);
        open(Drop);
    }
    else
        return false;
    return true;
}
class Target
    : public Microsoft::WRL::RuntimeClass<Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>,
                                          IDropTarget>
{
    HWND h;
    bool file = false, plain = false;
    Bar* bar()
    {
        for (auto& b : app.bars)
            if (b->h == h)
                return b.get();
        return nullptr;
    }
    POINT point(POINTL pt)
    {
        POINT p{pt.x, pt.y};
        ScreenToClient(h, &p);
        return p;
    }
    Cell cell(POINTL pt)
    {
        auto b = bar();
        if (!b)
            return Cell::Hub;
        auto i = b->hit(point(pt));
        return i < 0 ? Cell::Overflow : b->slots[i].type;
    }

  public:
    Target(HWND owner) : h(owner) {}
    HRESULT STDMETHODCALLTYPE DragEnter(IDataObject* d, DWORD key, POINTL pt, DWORD* effect) override
    {
        auto f = format(CF_HDROP), t = format(CF_UNICODETEXT);
        file = d->QueryGetData(&f) == S_OK;
        plain = d->QueryGetData(&t) == S_OK;
        return DragOver(key, pt, effect);
    }
    HRESULT STDMETHODCALLTYPE DragOver(DWORD, POINTL pt, DWORD* effect) override
    {
        Cell c = cell(pt);
        bool accept =
            (c == Cell::App && file) || (c == Cell::Hub && (file || plain) &&
                                         enabled(h == window && page == Pocket ? Pocket : hub::Drop));
        *effect = accept ? (*effect & DROPEFFECT_COPY) : DROPEFFECT_NONE;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE DragLeave() override { return S_OK; }
    HRESULT STDMETHODCALLTYPE Drop(IDataObject* d, DWORD key, POINTL pt, DWORD* effect) override
    {
        DragOver(key, pt, effect);
        if (!*effect)
            return S_OK;
        if (cell(pt) == Cell::App)
        {
            auto f = format(CF_HDROP);
            STGMEDIUM medium{};
            if (SUCCEEDED(d->GetData(&f, &medium)))
            {
                auto mem = GlobalSize(medium.hGlobal) <= 262144
                               ? OleDuplicateData(medium.hGlobal, CF_HDROP, 0)
                               : nullptr;
                ReleaseStgMedium(&medium);
                if (mem && GlobalSize(mem) >= sizeof(DROPFILES))
                {
                    auto p = static_cast<DROPFILES*>(GlobalLock(mem));
                    if (p)
                    {
                        p->pt = point(pt);
                        p->fNC = FALSE;
                        GlobalUnlock(mem);
                        if (auto b = bar())
                        {
                            dropped(*b, HDROP(mem));
                            return S_OK;
                        }
                    }
                }
                if (mem)
                    GlobalFree(mem);
            }
            *effect = DROPEFFECT_NONE;
        }
        else
            consumeData(d, h == window && page == Pocket);
        return S_OK;
    }
};
} // namespace
void registerDrop(HWND h, bool add)
{
    if (add)
    {
        auto receiver = Microsoft::WRL::Make<Target>(h);
        if (!receiver || FAILED(RegisterDragDrop(h, receiver.Get())))
            DragAcceptFiles(h, TRUE);
    }
    else
        RevokeDragDrop(h);
}
void dropFiles(HDROP hd)
{
    if (!takeFiles(hd, window && page == Pocket))
        warn(app.main, L"Choose up to 64 available local items.");
    DragFinish(hd);
}
void consumeData(IDataObject* d, bool pocket)
{
    if (!d)
        return;
    auto f = format(CF_HDROP);
    STGMEDIUM m{};
    if (SUCCEEDED(d->GetData(&f, &m)))
    {
        bool ok = m.tymed == TYMED_HGLOBAL && GlobalSize(m.hGlobal) <= 262144 &&
                  takeFiles(HDROP(m.hGlobal), pocket);
        ReleaseStgMedium(&m);
        if (!ok)
            warn(app.main, L"Choose up to 64 available local items.");
        return;
    }
    auto t = format(CF_UNICODETEXT);
    wstring data;
    if (SUCCEEDED(d->GetData(&t, &m)))
    {
        if (m.tymed == TYMED_HGLOBAL)
        {
            auto size = std::min<size_t>(4097, GlobalSize(m.hGlobal) / sizeof(wchar_t));
            if (auto p = static_cast<wchar_t*>(GlobalLock(m.hGlobal)))
            {
                auto n = wcsnlen_s(p, size);
                if (n < size)
                    data.assign(p, n);
                GlobalUnlock(m.hGlobal);
            }
        }
        ReleaseStgMedium(&m);
    }
    if (data.empty())
        return speak(L"Choose local files or text up to 4,096 characters.");
    if (pocket)
    {
        pocketAdd(data, false);
        rebuild(true);
    }
    else
    {
        files.clear();
        text = data;
        open(Drop);
    }
}
void dragOut(const wstring& value, bool path)
{
    ComPtr<IDataObject> data;
    if (path)
    {
        ComPtr<IShellItem> item;
        if (local(value) &&
            SUCCEEDED(SHCreateItemFromParsingName(value.c_str(), nullptr, IID_PPV_ARGS(&item))))
            item->BindToHandler(nullptr, BHID_DataObject, IID_PPV_ARGS(&data));
    }
    else if (SUCCEEDED(SHCreateDataObject(nullptr, 0, nullptr, nullptr, IID_PPV_ARGS(&data))))
    {
        STGMEDIUM m{};
        m.tymed = TYMED_HGLOBAL;
        auto size = (value.size() + 1) * 2;
        m.hGlobal = GlobalAlloc(GMEM_MOVEABLE, size);
        auto p = m.hGlobal ? GlobalLock(m.hGlobal) : nullptr;
        if (!p)
        {
            if (m.hGlobal)
                GlobalFree(m.hGlobal);
            return;
        }
        memcpy(p, value.c_str(), size);
        GlobalUnlock(m.hGlobal);
        auto t = format(CF_UNICODETEXT);
        if (FAILED(data->SetData(&t, &m, TRUE)))
        {
            ReleaseStgMedium(&m);
            return;
        }
    }
    DWORD effect = 0;
    if (!data || FAILED(SHDoDragDrop(window, data.Get(), nullptr, DROPEFFECT_COPY, &effect)))
        speak(L"Drag unavailable.");
}
} // namespace hub
