#include "search.h"
#include <propkey.h>
#include <cwctype>
#include <format>
int score(const wstring& n, const wstring& q)
{
    if (q.empty())
        return 1;
    if (n == q)
        return 1000;
    auto at = n.find(q);
    if (at == 0)
        return 850;
    if (at != wstring::npos)
        return (n[at - 1] == L' ' ? 750 : 650) - int(std::min<size_t>(at, 100));
    if (q.size() > 64 || n.size() > 512)
        return 0;
    if (q.size() >= 3)
    {
        // Levenshtein against prefixes, with adjacent transpositions
        int a[66]{}, b[66]{}, c[66]{};
        int len = int(q.size()), best = len;
        for (int j = 0; j <= len; j++)
            b[j] = j;
        for (int i = 1; i <= std::min(len + 2, int(n.size())); ++i)
        {
            c[0] = i;
            for (int j = 1; j <= len; ++j)
            {
                c[j] = std::min({c[j - 1] + 1, b[j] + 1, b[j - 1] + (n[i - 1] != q[j - 1])});
                if (i > 1 && j > 1 && n[i - 1] == q[j - 2] && n[i - 2] == q[j - 1])
                    c[j] = std::min(c[j], a[j - 2] + 1);
            }
            best = std::min(best, c[len]);
            std::copy_n(b, len + 1, a);
            std::copy_n(c, len + 1, b);
        }
        if (best <= (len > 6 ? 2 : 1))
            return 520 - 60 * best;
    }
    size_t i = 0;
    for (auto ch : n)
        if (ch == q[i] && ++i == q.size())
            return 250 - int(std::min<size_t>(200, n.size()));
    return 0;
}
namespace
{
struct Parser
{
    const wchar_t* p;
    void ws()
    {
        while (iswspace(*p))
            p++;
    }
    double atom()
    {
        ws();
        if (*p == L'(')
        {
            p++;
            auto a = expr();
            ws();
            if (*p != L')')
                throw 1;
            ++p;
            return a;
        }
        if (*p == L'-')
        {
            p++;
            return -atom();
        }
        wchar_t* end = nullptr;
        double v = wcstod(p, &end);
        if (end == p)
            throw 1;
        p = end;
        return v;
    }
    double term()
    {
        auto a = atom();
        ws();
        while (*p == L'*' || *p == L'/')
        {
            auto op = *p++;
            double b = atom();
            a = op == L'*' ? a * b : a / b;
            ws();
        }
        return a;
    }
    double expr()
    {
        auto a = term();
        ws();
        while (*p == L'+' || *p == L'-')
        {
            auto op = *p++;
            double b = term();
            a = op == L'+' ? a + b : a - b;
            ws();
        }
        return a;
    }
};
wstring display(IShellItem* item, SIGDN type)
{
    PWSTR s = nullptr;
    if (FAILED(item->GetDisplayName(type, &s)))
        return {};
    wstring v = s;
    CoTaskMemFree(s);
    return v;
}
} // namespace
std::optional<double> calculate(wstring q)
{
    if (q.starts_with(L"="))
        q.erase(0, 1);
    if (q.empty() || q.size() > 128 || q.find_first_not_of(L"0123456789 +-*/().") != wstring::npos)
        return {};
    try
    {
        Parser p{q.c_str()};
        double a = p.expr();
        if (!*p.p && std::isfinite(a))
            return a;
    }
    catch (...)
    {
    }
    return {};
}
vector<Item> discover(const wstring& portable)
{
    vector<Item> v;
    ComPtr<IShellItem> folder;
    ComPtr<IEnumShellItems> items;
    if (SUCCEEDED(
            SHGetKnownFolderItem(FOLDERID_AppsFolder, KF_FLAG_DEFAULT, nullptr, IID_PPV_ARGS(&folder))) &&
        SUCCEEDED(folder->BindToHandler(nullptr, BHID_EnumItems, IID_PPV_ARGS(&items))))
    {
        ComPtr<IShellItem> item;
        while (v.size() < 4096 && items->Next(1, item.ReleaseAndGetAddressOf(), nullptr) == S_OK)
        {
            auto name = display(item.Get(), SIGDN_NORMALDISPLAY),
                 id = display(item.Get(), SIGDN_PARENTRELATIVEPARSING);
            if (name.empty() || name.size() > 512 || id.empty() || id.size() > 508)
                continue;
            ComPtr<IShellItem2> ext;
            wstring target;
            PWSTR path = nullptr;
            if (SUCCEEDED(item.As(&ext)) && SUCCEEDED(ext->GetString(PKEY_Link_TargetParsingPath, &path)))
            {
                target = lower(path);
                CoTaskMemFree(path);
            }
            v.emplace_back(name, L"app:" + id, L"Application", Kind::App, target.empty() ? id : target);
        }
    }
    if (local(portable) && !(GetFileAttributesW(portable.c_str()) & FILE_ATTRIBUTE_REPARSE_POINT))
    {
        std::error_code ec;
        int count = 0;
        for (fs::directory_iterator it(portable, ec), end;
             !ec && it != end && count++ < 1024 && v.size() < 4608; it.increment(ec))
        {
            auto path = it->path().wstring();
            if (path.size() > 508 || !lower(path).ends_with(L".exe") || !local(path))
                continue;
            if (GetFileAttributesW(path.c_str()) &
                (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_OFFLINE))
                continue;
            v.emplace_back(it->path().stem().wstring(), L"exe:" + path, L"Portable app", Kind::Exe,
                           lower(path));
        }
    }
    std::sort(v.begin(), v.end(),
              [](auto& a, auto& b) { return _wcsicmp(a.name.c_str(), b.name.c_str()) < 0; });
    return v;
}
vector<Item> suggestions(const wstring& q, const Settings& s)
{
    vector<Item> v;
    extern void intents(const wstring&, vector<Item>&);
    intents(q, v);
    if (auto a = calculate(q))
        v.emplace_back(std::format(L"{:.12g}", *a), L"", L"Calculator · copy", Kind::Answer);
    if (q.size() > 2 && q.front() == L'%' && q.back() == L'%' &&
        q.find_first_not_of(L"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_()%") ==
            wstring::npos)
    {
        wchar_t env[2048];
        auto n = GetEnvironmentVariableW(q.substr(1, q.size() - 2).c_str(), env, 2048);
        if (n && n < 2048)
            v.emplace_back(env, L"", L"Environment · copy", Kind::Answer);
    }
    if (s.commands && q.size() > 4)
    {
        if (q.starts_with(L"cmd "))
            v.emplace_back(q.substr(4), L"", L"Confirm CMD", Kind::Cmd);
        if (q.starts_with(L"ps "))
            v.emplace_back(q.substr(3), L"", L"Confirm PowerShell", Kind::Power);
    }
    return v;
}
