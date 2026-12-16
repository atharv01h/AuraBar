#pragma once
#include "base.h"
#include <atomic>
#include <stdexcept>
namespace jobs
{
inline std::atomic_bool cancel = false;
inline std::atomic_int progress = 0;
inline void check(bool ok)
{
    if (!ok)
        throw std::runtime_error("operation failed");
}
inline void checkpoint()
{
    check(!cancel.load());
}
bool safePath(const fs::path&, bool existing = true);
bool safeName(wstring);
struct File
{
    HANDLE h = INVALID_HANDLE_VALUE;
    fs::path path;
    bool partial = false;
    File(const File&) = delete;
    File(const fs::path& p, bool create = false);
    ~File()
    {
        if (h != INVALID_HANDLE_VALUE)
            CloseHandle(h);
        if (partial)
            DeleteFileW(path.c_str());
    }
    void finish()
    {
        check(FlushFileBuffers(h) != FALSE);
        partial = false;
    }
    DWORD read(void* data, DWORD bytes)
    {
        checkpoint();
        DWORD n = 0;
        check(ReadFile(h, data, bytes, &n, nullptr) != 0);
        return n;
    }
    void write(const void* data, DWORD bytes)
    {
        checkpoint();
        DWORD n = 0;
        check(WriteFile(h, data, bytes, &n, nullptr) && n == bytes);
    }
    ULONGLONG size()
    {
        LARGE_INTEGER n{};
        check(GetFileSizeEx(h, &n) != 0);
        return n.QuadPart;
    }
};
wstring hash(const fs::path&);
void archive(const vector<wstring>&, const fs::path&);
void extract(const fs::path&, const fs::path&);
void convert(const fs::path&, const fs::path&, bool jpeg, unsigned limit);
unsigned pdfCount(const fs::path&);
void pdf(const vector<wstring>&, const fs::path&, bool, bool, unsigned first = 1, unsigned last = 0);
void qr(const wstring&, const fs::path&);
} // namespace jobs
