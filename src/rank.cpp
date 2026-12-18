#include "search.h"
#include "clip.h"
#include <set>
#include <sstream>
namespace
{
wstring trim(wstring x)
{
    auto start = x.find_first_not_of(L" \t");
    return start == wstring::npos ? L"" : x.substr(start, x.find_last_not_of(L" \t") - start + 1);
}
wstring compact(wstring x)
{
    std::erase_if(x, [](wchar_t c) { return c == ' ' || c == '-' || c == '_'; });
    return x;
}
bool alias(const wstring& name, const wstring& q, const Settings& cfg, const Item& x)
{
    static const std::pair<const wchar_t*, const wchar_t*> builtins[] = {
        {L"google chrome", L"chrome"},          {L"visual studio code", L"vscode"},
        {L"visual studio code", L"code"},       {L"microsoft edge", L"edge"},
        {L"windows calculator", L"calculator"}, {L"calculator", L"calc"},
        {L"windows notepad", L"notepad"},       {L"spotify music", L"spotify"},
        {L"windows terminal", L"terminal"},     {L"file explorer", L"explorer"},
        {L"microsoft store", L"store"}};
    if (auto it = cfg.aliases.find(x.id); it != cfg.aliases.end() && lower(it->second) == q)
        return true;
    for (auto [n, a] : builtins)
        if (name == n && compact(q) == a)
            return true;
    return false;
}
bool accepted(Scope chosen, Scope actual)
{
    return chosen == Scope::All || chosen == actual ||
           (chosen == Scope::Files &&
            (actual == Scope::Documents || actual == Scope::Images || actual == Scope::Web));
}
wstring canonical(const Item& x)
{
    if (x.kind == Kind::App && !x.key.empty())
        return L"target:" + lower(x.key);
    if (x.kind == Kind::Exe)
        return L"target:" + lower(x.id.substr(4));
    return lower(x.id);
}
int confidence(const Item& x, const Query& plan, const wstring& q, const Settings& s)
{
    if (q.empty())
        return 1;
    auto n = lower(x.name);
    bool appResult = x.kind == Kind::App || x.kind == Kind::Exe;
    // Separate confidence bands leave headroom for bounded personalisation.
    if (appResult)
    {
        if (n == q)
            // Some installed product titles contain a dot or a version suffix.
            // Exact registered titles beat even a suffix match. file: bypasses apps.
            return x.kind == Kind::App ? 4500 : 2880;
        if (alias(n, q, s, x))
            return 2780;
        int offset = s.priority && !plan.extension ? 1000 : 0;
        if (n.starts_with(q))
            return 1500 + offset;
        std::wistringstream stream(n);
        wstring token, acronym;
        bool word = false;
        while (stream >> token)
        {
            acronym += token.front();
            if (token == q)
                word = true;
        }
        if (q.size() > 1 && q == acronym)
            return 1400 + offset;
        if (word)
            return 1300 + offset;
        if (n.find(L" " + q) != wstring::npos)
            return 1200 + offset;
        int value = score(n, q);
        if (value >= 400)
            return value + offset;
        return value;
    }
    if (x.kind == Kind::Setting)
    {
        if (n == q)
            return 2050;
        auto v = score(n, q);
        return v >= 650 ? v + 480 : v;
    }
    if (x.kind == Kind::Action)
        return score(n, q);
    if (x.key == L"content")
        return 60;
    int v = score(n, q);
    if (!v)
        return 0;
    if (x.kind == Kind::Folder)
        return v + 360;
    if (plan.extension && n.ends_with(q.substr(q.rfind(L'.'))))
        return 3100 + v;
    return v + (n == q ? 300 : 0);
}
} // namespace
Scope categoryOf(const Item& x)
{
    switch (x.kind)
    {
    case Kind::App:
    case Kind::Exe:
        return Scope::Apps;
    case Kind::Folder:
        return Scope::Folders;
    case Kind::Setting:
    case Kind::Action:
        return Scope::Settings;
    case Kind::File: {
        auto ext = lower(fs::path(x.name).extension().wstring());
        for (auto t : {L".png", L".jpg", L".jpeg", L".bmp", L".webp", L".tif", L".gif", L".heic", L".svg"})
            if (ext == t)
                return Scope::Images;
        for (auto t : {L".pdf", L".doc", L".docx", L".xls", L".xlsx", L".ppt", L".pptx", L".csv", L".txt",
                       L".rtf", L".md", L".odt"})
            if (ext == t)
                return Scope::Documents;
        for (auto t : {L".htm", L".html", L".url"})
            if (ext == t)
                return Scope::Web;
        return Scope::Files;
    }
    default:
        return Scope::Commands;
    }
}
Query parseQuery(wstring raw, Scope filter)
{
    raw = trim(raw);
    auto q = lower(raw);
    Query r{filter, raw};
    static const std::pair<const wchar_t*, Scope> keys[] = {
        {L"app:", Scope::Apps},       {L"apps:", Scope::Apps},         {L"file:", Scope::Files},
        {L"folder:", Scope::Folders}, {L"settings:", Scope::Settings}, {L"doc:", Scope::Documents},
        {L"image:", Scope::Images},   {L"web:", Scope::Web},           {L"cmd:", Scope::Commands},
        {L"ps:", Scope::Commands},    {L"cmd ", Scope::Commands},      {L"ps ", Scope::Commands}};
    if (q.starts_with(L"clip:"))
    {
        r.scope = Scope::All;
        r.explicitFilter = true;
        r.clipOnly = true;
        r.text = trim(raw.substr(5));
        return r;
    }
    for (auto [p, s] : keys)
        if (q.starts_with(p))
        {
            r.scope = s;
            r.explicitFilter = true;
            r.text = trim(raw.substr(wcslen(p)));
            if (s == Scope::Commands && !r.text.empty())
                r.text = (q.starts_with(L"ps") ? L"ps " : L"cmd ") + r.text;
            break;
        }
    auto at = r.text.rfind(L'.');
    r.extension = at != wstring::npos && r.text.size() > at + 1 && r.text.size() - at <= 9 &&
                  r.text.find(L' ', at) == wstring::npos;
    return r;
}
bool Query::useIndex(const Settings& s) const
{
    if (text.size() < 2 || text.size() > 80)
        return false;
    if (scope == Scope::All)
        return s.files || s.folders;
    if (scope == Scope::Folders)
        return s.folders;
    return s.files && accepted(Scope::Files, scope);
}
int keepSelection(const vector<Item>& items, const wstring& id, bool manual)
{
    if (manual && !id.empty())
        for (int i = 0; i < int(items.size()); i++)
            if (items[i].id == id)
                return i;
    return 0;
}
vector<Item> rankResults(const Query& plan, const State& state, const vector<Item>& extra,
                         const vector<Item>& files, bool expand)
{
    auto& s = state.cfg;
    auto q = lower(plan.text);
    vector<Item> out;
    if (plan.clipOnly)
    {
        if (!s.clipHistory)
        {
            out.emplace_back(L"Enable local clipboard history", L"clip_enable", L"Control Center · Privacy",
                             Kind::Action);
            return out;
        }
        for (const auto& ce : clipEntries())
        {
            if (!q.empty() && score(lower(ce.text), q) == 0 && lower(ce.text).find(q) == wstring::npos)
                continue;
            wstring label = ce.text;
            for (auto& ch : label)
                if (ch == L'\r' || ch == L'\n')
                    ch = L' ';
            if (label.size() > 72)
                label = label.substr(0, 72) + L"…";
            out.emplace_back(label, ce.text, L"Clipboard · " + ce.stamp, Kind::Answer);
            if (out.size() >= 16)
                break;
        }
        return out;
    }
    if (!q.empty() && (plan.scope == Scope::All || plan.scope == Scope::Commands))
        out = suggestions(plan.text, s);
    if (plan.scope == Scope::Commands)
        return out;
    if (plan.scope == Scope::All && q.starts_with(L"open ") && q.size() > 5 && out.empty())
    {
        bool exact =
            std::any_of(state.apps.begin(), state.apps.end(), [&](auto& a) { return lower(a.name) == q; });
        if (!exact)
        {
            auto inner = plan;
            inner.text = plan.text.substr(5);
            inner.scope = Scope::Apps;
            auto hits = rankResults(inner, state, extra, {}, expand);
            if (!hits.empty())
                return hits;
        }
    }
    struct Match
    {
        int value;
        const Item* item;
        Scope group;
    };
    vector<Match> ranked;
    auto add = [&](const vector<Item>& source) {
        for (auto& x : source)
        {
            if (x.kind == Kind::File && !s.files)
                continue;
            if (x.kind == Kind::Folder && !s.folders)
                continue;
            auto group = categoryOf(x);
            if (!accepted(plan.scope, group))
                continue;
            auto value = confidence(x, plan, q, s);
            if (!value)
                continue;
            if (std::find(s.pins.begin(), s.pins.end(), x.id) != s.pins.end())
                value += 24;
            if (s.recent)
            {
                auto it = std::find_if(state.history.begin(), state.history.end(),
                                       [&](auto& a) { return a.id == x.id; });
                if (it != state.history.end())
                    value += int(state.history.end() - it);
                if (auto n = state.launches.find(x.id); n != state.launches.end())
                    value += std::min((x.kind == Kind::App || x.kind == Kind::Exe) ? 45 : 20, n->second * 3);
            }
            ranked.push_back({value, &x, group});
        }
    };
    add(state.apps);
    add(extra);
    add(files);
    if (s.recent)
        add(state.history);
    std::stable_sort(ranked.begin(), ranked.end(), [](auto& a, auto& b) { return a.value > b.value; });
    std::set<wstring> seen;
    vector<Match> unique;
    for (auto m : ranked)
    {
        if (!seen.insert(canonical(*m.item)).second)
            continue;
        if (m.item->kind == Kind::Exe)
        {
            auto stem = lower(fs::path(m.item->name).stem().wstring());
            if (stem == L"calc")
                stem = L"calculator";
            if (std::any_of(unique.begin(), unique.end(), [&](auto& other) {
                    return other.item->kind == Kind::App && lower(other.item->name) == stem;
                }))
                continue;
        }
        unique.push_back(m);
    }
    if (unique.empty())
        return out;
    if (!out.empty() && unique.front().value >= 2780 && unique.front().group == Scope::Apps)
        out.clear();
    // Freeze Best Match before ordering the remaining provider sections.
    if (plan.scope == Scope::All)
    {
        auto order = [&](Scope a) {
            if (s.ordering == 1 && a == Scope::Settings)
                return 0;
            if (s.ordering == 2 && accepted(Scope::Files, a))
                return 0;
            return a == Scope::Apps       ? 1
                   : a == Scope::Settings ? 2
                   : a == Scope::Web      ? 4
                                          : 3;
        };
        std::stable_sort(unique.begin() + 1, unique.end(),
                         [&](auto a, auto b) { return order(a.group) < order(b.group); });
    }
    int counts[9]{};
    for (auto& x : unique)
    {
        int group = int(accepted(Scope::Files, x.group) ? Scope::Files : x.group);
        if (!expand && plan.scope == Scope::All && counts[group]++ >= s.perGroup)
            continue;
        out.push_back(*x.item);
        if (out.size() >= ((q.empty() && plan.scope == Scope::Apps) ? 4608u : 128u))
            break;
    }
    if (plan.scope == Scope::All && s.clipHistory && !q.empty() && out.size() < 64u)
    {
        int addedClip = 0;
        for (const auto& ce : clipEntries())
        {
            if (lower(ce.text).find(q) == wstring::npos)
                continue;
            wstring label = ce.text;
            for (auto& ch : label)
                if (ch == L'\r' || ch == L'\n')
                    ch = L' ';
            if (label.size() > 72)
                label = label.substr(0, 72) + L"…";
            out.emplace_back(label, ce.text, L"Clipboard · " + ce.stamp, Kind::Answer);
            if (++addedClip >= 2)
                break;
        }
    }
    return out;
}
