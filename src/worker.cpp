#include "search.h"
#include "hub.h"
#include <thread>
#include <mutex>
#include <condition_variable>
namespace
{
struct Request
{
    wstring text;
    bool files = false, reload = false;
    wstring portable;
    bool content = false;
    Scope scope = Scope::All;
};
struct Response
{
    vector<Item> files;
    bool error = false;
    unsigned gen = 0;
};
struct Worker
{
    std::mutex lock;
    std::condition_variable cv;
    Request query;
    Response response;
    std::optional<vector<Item>> catalog;
    std::atomic_uint generation = 0;
    bool exit = false;
    std::thread thread;
    void run()
    {
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        unsigned done = 0;
        for (;;)
        {
            std::unique_lock l(lock);
            cv.wait(l, [&] { return exit || done != generation; });
            if (exit)
                break;
            auto request = query;
            query.reload = false;
            done = generation;
            l.unlock();
            if (request.reload)
            {
                vector<Item> apps;
                try
                {
                    apps = discover(request.portable);
                }
                catch (...)
                {
                    apps.clear();
                }
                l.lock();
                catalog = std::move(apps);
                l.unlock();
                PostMessageW(app.main, readyMsg, 0, 0);
            }
            if (request.files && done == generation)
            {
                Response r;
                r.gen = done;
                r.files = indexed(request.text, done, generation, r.error, request.content, request.scope);
                l.lock();
                response = std::move(r);
                l.unlock();
                PostMessageW(app.main, readyMsg, 0, 0);
            }
        }
        CoUninitialize();
    }
} worker;
} // namespace
void submit(wstring q, bool files, bool reload, Scope scope)
{
    auto& w = worker;
    std::lock_guard l(w.lock);
    w.query = {std::move(q), files, w.query.reload || reload, app.cfg.portable, app.cfg.contents != 0, scope};
    ++w.generation;
    if (!w.thread.joinable())
        w.thread = std::thread([&w] { w.run(); });
    w.cv.notify_one();
}
void searchStop()
{
    {
        std::lock_guard l(worker.lock);
        worker.exit = true;
        ++worker.generation;
    }
    worker.cv.notify_one();
    if (worker.thread.joinable())
        worker.thread.join();
}
void queryReady()
{
    auto& w = worker;
    std::unique_lock l(w.lock);
    auto cat = std::move(w.catalog);
    w.catalog.reset();
    bool update = w.generation == w.response.gen && w.response.gen;
    auto r = std::move(w.response);
    w.response.gen = 0;
    l.unlock();
    if (cat)
    {
        app.apps = std::move(*cat);
        app.ready = !app.apps.empty();
        app.icons.clear();
        clearIconBitmaps();
        refresh();
        searchRefresh();
        if (hub::window && hub::page == hub::Resume)
            hub::rebuild();
        extern void studioCatalogChanged();
        if (app.ready)
            studioCatalogChanged();
    }
    if (update && app.panel)
        populate(std::move(r.files), r.error);
}
