#pragma once
#include "app.h"
#include <functional>
#include <atomic>
namespace hub
{
enum Page
{
    Drop,
    Undo,
    Resume,
    Pocket,
    Shield,
    Health,
    Actions,
    Options
};
inline constexpr const wchar_t* names[] = {L"AuraDrop",   L"AuraUndo",   L"AuraResume",  L"AuraPocket",
                                           L"AuraShield", L"AuraHealth", L"AuraActions", L"Preferences"};
struct Row
{
    wstring name, detail, verb;
    std::function<void()> click;
};
inline HWND window = nullptr, edit = nullptr, target = nullptr;
inline vector<Row> rows;
inline std::map<int, std::pair<wstring, bool>> drags;
inline int page = Drop, offset = 0, selected = 0;
inline wstring message;
inline vector<wstring> files;
inline wstring text;
inline bool enabled(int n)
{
    return n == Options || (n >= 0 && n < Options && (app.cfg.tools & (1 << n)));
}
void open(int page = Drop);
void rebuild(bool reset = false);
void shutdown();
wstring input();
void speak(wstring);
void copy(const wstring&);
void navigate(wstring, wstring);
void dropRows();
void pocketRows();
void undoRows();
void resumeRows();
void shieldRows();
void healthRows();
void actionRows();
void rememberClosed(const vector<Group>&, const vector<Group>&);
void rememberFolder(const wstring&);
void trackUndo(wstring from, wstring to);
void pocketAdd(const wstring&, bool path);
void dropFiles(HDROP);
void consumeData(IDataObject*, bool);
void dragOut(const wstring&, bool);
void registerDrop(HWND, bool);
void finishJob();
void stopJob();
void restorePending();
void change(int Settings::*, int);
struct ShelfEntry
{
    wstring data;
    bool path = false;
    bool pin = false;
    ULONGLONG when = 0;
};
vector<ShelfEntry> shelfSnapshot();
void shelfOpenAt(size_t index);
void shelfRemoveAt(size_t index);
void shelfDragAt(size_t index);
void loadShelf();
void clearSession();
void stopHealth();
void refreshHealth();
inline void row(wstring name, wstring detail, wstring verb = {}, std::function<void()> fn = {})
{
    rows.push_back({std::move(name), std::move(detail), std::move(verb), std::move(fn)});
}
} // namespace hub
