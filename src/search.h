#pragma once
#include "app.h"
#include <atomic>
int score(const wstring&, const wstring&);
std::optional<double> calculate(wstring);
vector<Item> discover(const wstring& portable = {});
enum class Scope
{
    All,
    Apps,
    Files,
    Folders,
    Settings,
    Documents,
    Images,
    Commands,
    Web
};
struct Query
{
    Scope scope;
    wstring text;
    bool explicitFilter = false, extension = false, clipOnly = false;
    bool useIndex(const Settings&) const;
};
Query parseQuery(wstring, Scope);
Scope categoryOf(const Item&);
vector<Item> rankResults(const Query&, const State&, const vector<Item>&, const vector<Item>&,
                         bool expand = false);
int keepSelection(const vector<Item>&, const wstring&, bool);

vector<Item> indexed(const wstring&, unsigned, const std::atomic_uint&, bool&, bool content = false,
                     Scope scope = Scope::All);
vector<Item> suggestions(const wstring&, const Settings&);
void submit(wstring, bool, bool, Scope scope = Scope::All);
void populate(vector<Item>, bool);
