#include "app.h"
// Limit drops to a single local document and Windows-registered Open With handlers.
// Do not synthesize command lines or forward executable/script drops.
void dropped(Bar& bar, HDROP drop)
{
    wchar_t path[2049]{};
    POINT point{};
    bool valid = DragQueryPoint(drop, &point) && DragQueryFileW(drop, 0xffffffff, nullptr, 0) == 1 &&
                 DragQueryFileW(drop, 0, nullptr, 0) < 2049 && DragQueryFileW(drop, 0, path, 2049) > 0;
    DragFinish(drop);
    int index = bar.hit(point);
    if (!valid || index < 0 || bar.slots[index].type != Cell::App || !local(path))
        return;
    auto target = bar.slots[index].index;
    if (target < 0 || target >= int(app.groups.size()))
        return;
    auto item = app.groups[target].item;
    auto key = item.kind == Kind::Exe && item.id.starts_with(L"exe:") ? item.id.substr(4) : item.key;
    auto ext = lower(fs::path(path).extension().wstring());
    auto attr = GetFileAttributesW(path);
    if (attr & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_OFFLINE))
        return;
    static const vector<wstring> safe = {L".txt", L".md",  L".pdf", L".png", L".jpg",  L".jpeg", L".bmp",
                                         L".gif", L".mp3", L".mp4", L".wav", L".docx", L".xlsx", L".pptx"};
    if (std::find(safe.begin(), safe.end(), ext) == safe.end())
        return warn(app.main, L"Drop a single local document, image or media file.");
    ComPtr<IEnumAssocHandlers> list;
    ComPtr<IAssocHandler> handler;
    if (local(key) && SUCCEEDED(SHAssocEnumHandlers(ext.c_str(), ASSOC_FILTER_NONE, &list)))
    {
        for (int n = 0; n < 128 && list->Next(1, handler.ReleaseAndGetAddressOf(), nullptr) == S_OK; n++)
        {
            PWSTR name = nullptr;
            if (FAILED(handler->GetName(&name)) || !name)
                continue;
            bool match = _wcsicmp(name, key.c_str()) == 0;
            CoTaskMemFree(name);
            if (!match)
                continue;
            if (!confirm(app.main, L"Open this file with " + item.name + L"?\n\n" + path))
                return;
            ComPtr<IShellItem> source;
            ComPtr<IDataObject> data;
            if (SUCCEEDED(SHCreateItemFromParsingName(path, nullptr, IID_PPV_ARGS(&source))) &&
                SUCCEEDED(source->BindToHandler(nullptr, BHID_DataObject, IID_PPV_ARGS(&data))) &&
                SUCCEEDED(handler->Invoke(data.Get())))
                return;
            return warn(app.main, L"Windows could not open the file.");
        }
    }
    warn(app.main, L"Windows has no matching Open With handler for this application and file type.");
}
