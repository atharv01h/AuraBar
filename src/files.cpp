#include "files.h"
#include <bcrypt.h>
#include <format>
#include <set>
#include "vendor/zlib/zlib.h"
#include "vendor/qrcodegen.hpp"
namespace jobs
{
bool safeName(wstring name)
{
    if (name.empty() || name.size() > 240 || name.back() == L'.' || name.back() == ' ' ||
        name.find_first_of(L"\\/:*?<>\"|") != wstring::npos)
        return false;
    for (auto c : name)
        if (c < 32 || c == 0x202e)
            return false;
    auto stem = lower(name.substr(0, name.find(L'.')));
    while (!stem.empty() && stem.back() == ' ')
        stem.pop_back();
    if (stem.empty() || stem == L"con" || stem == L"prn" || stem == L"aux" || stem == L"nul" ||
        stem == L"conin$" || stem == L"conout$")
        return false;
    return !((stem.starts_with(L"com") || stem.starts_with(L"lpt")) && stem.size() == 4 &&
             wstring(L"0123456789¹²³").find(stem[3]) != wstring::npos);
}
bool safePath(const fs::path& p, bool existing)
{
    if (!local(p.wstring()) || !safeName(p.filename().wstring()))
        return false;
    auto current = p.root_path();
    for (auto& part : p.relative_path())
    {
        if (!safeName(part.wstring()))
            return false;
        current /= part;
        auto attr = GetFileAttributesW(current.c_str());
        if (attr == INVALID_FILE_ATTRIBUTES)
            return !existing && current == p && GetLastError() == ERROR_FILE_NOT_FOUND;
        if (attr & (FILE_ATTRIBUTE_OFFLINE | FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_SYSTEM))
            return false;
    }
    return existing;
}
File::File(const fs::path& p, bool create) : path(p)
{
    check(safePath(p, !create));
    h = CreateFileW(p.c_str(), create ? GENERIC_WRITE : GENERIC_READ, create ? 0 : FILE_SHARE_READ, nullptr,
                    create ? CREATE_NEW : OPEN_EXISTING,
                    FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    check(h != INVALID_HANDLE_VALUE);
    partial = create;
}
wstring hash(const fs::path& path)
{
    File input(path);
    BCRYPT_HASH_HANDLE state = nullptr;
    check(BCryptCreateHash(BCRYPT_SHA256_ALG_HANDLE, &state, nullptr, 0, nullptr, 0, 0) >= 0);
    struct Cleanup
    {
        BCRYPT_HASH_HANDLE h;
        ~Cleanup() { BCryptDestroyHash(h); }
    } cleanup{state};
    vector<BYTE> buf(65536);
    BYTE digest[32]{};
    auto total = input.size();
    ULONGLONG done = 0;
    while (auto got = input.read(buf.data(), DWORD(buf.size())))
    {
        check(BCryptHashData(state, buf.data(), got, 0) >= 0);
        done += got;
        progress = int(100 * done / std::max(1ull, total));
    }
    check(BCryptFinishHash(state, digest, sizeof digest, 0) >= 0);
    wstring out;
    for (auto b : digest)
        out += std::format(L"{:02x}", b);
    return out;
}
namespace
{
std::string utf8(const wstring& s)
{
    auto n = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, s.data(), int(s.size()), nullptr, 0, nullptr,
                                 nullptr);
    check(n > 0 && n <= 16384);
    std::string raw(n, 0);
    check(WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, s.data(), int(s.size()), raw.data(), n, nullptr,
                              nullptr) == n);
    return raw;
}
using Bytes = vector<BYTE>;
void u16(Bytes& b, unsigned v)
{
    b.push_back(BYTE(v));
    b.push_back(BYTE(v >> 8));
}
void u32(Bytes& b, unsigned v)
{
    u16(b, v);
    u16(b, v >> 16);
}
constexpr unsigned cap = 256 * 1024 * 1024;
struct Z
{
    z_stream s{};
    bool pack;
    Z(bool compress) : pack(compress)
    {
        check((pack ? deflateInit2(&s, 6, Z_DEFLATED, -15, 8, Z_DEFAULT_STRATEGY) : inflateInit2(&s, -15)) ==
              Z_OK);
    }
    ~Z()
    {
        if (pack)
            deflateEnd(&s);
        else
            inflateEnd(&s);
    }
};
unsigned crc(BYTE* data, size_t count)
{
    return crc32(0, data, uInt(count));
}
Bytes deflated(Bytes& input)
{
    Z z(true);
    Bytes out(deflateBound(&z.s, uLong(input.size())) + 64);
    z.s.next_in = input.data();
    z.s.avail_in = uInt(input.size());
    z.s.next_out = out.data();
    z.s.avail_out = uInt(out.size());
    check(deflate(&z.s, Z_FINISH) == Z_STREAM_END);
    out.resize(z.s.total_out);
    return out;
}
struct Reader
{
    File file;
    unsigned end;
    Reader(const fs::path& p) : file(p)
    {
        check(file.size() <= cap + 4194304 && file.size() >= 22);
        end = unsigned(file.size());
    }
    Bytes slice(size_t pos, size_t n)
    {
        check(pos <= end && n <= end - pos);
        LARGE_INTEGER at{};
        at.QuadPart = pos;
        check(SetFilePointerEx(file.h, at, nullptr, FILE_BEGIN) != 0);
        Bytes b(n);
        if (n)
            check(file.read(b.data(), DWORD(n)) == n);
        return b;
    }
};
unsigned read(const Bytes& b, size_t i, int n = 2)
{
    check(i + n <= b.size());
    unsigned x = 0;
    while (n)
        x = (x << 8) + b[i + --n];
    return x;
}
wstring relative(const Bytes& raw)
{
    check(!raw.empty() && raw.size() <= 2048);
    auto p = reinterpret_cast<const char*>(raw.data());
    wstring s(raw.size(), 0);
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, p, int(raw.size()), s.data(), int(s.size()));
    check(n > 0);
    s.resize(n);
    check(s.front() != L'/' && s.find_first_of(L"\\:") == wstring::npos && s.find(L"//") == wstring::npos);
    if (s.back() == '/')
        s.pop_back();
    check(!s.empty() && std::count(s.begin(), s.end(), L'/') < 24);
    fs::path result;
    for (auto& part : fs::path(s))
    {
        check(safeName(part.wstring()));
        result /= part;
    }
    return result.wstring();
}
} // namespace
void archive(const vector<wstring>& files, const fs::path& dst)
{
    vector<std::pair<fs::path, wstring>> list;
    auto visit = [&](auto& self, fs::path p, wstring name, int depth) -> void {
        checkpoint();
        check(depth < 24 && list.size() < 2048 && safePath(p) && lower(p.wstring()) != lower(dst.wstring()));
        if (fs::is_directory(p))
        {
            list.emplace_back(p, name + L"/");
            for (auto& x : fs::directory_iterator(p))
                self(self, x.path(), name + L"/" + x.path().filename().wstring(), depth + 1);
        }
        else
            list.emplace_back(p, name);
    };
    for (auto& s : files)
        visit(visit, s, fs::path(s).filename().wstring(), 0);
    check(!list.empty());
    File out(dst, true);
    Bytes cd;
    unsigned pos = 0, count = 0, total = 0;
    std::set<wstring> names;
    for (auto& [p, title] : list)
    {
        checkpoint();
        check(names.insert(lower(title)).second);
        auto name = utf8(title);
        check(name.size() <= 2048);
        bool dir = title.back() == '/';
        Bytes data;
        if (!dir)
        {
            File f(p);
            check(f.size() <= 32 * 1024 * 1024 && f.size() <= cap - total);
            data.resize(size_t(f.size()));
            total += unsigned(data.size());
            if (!data.empty())
                check(f.read(data.data(), DWORD(data.size())) == data.size());
        }
        auto compressed = dir ? Bytes{} : deflated(data);
        Bytes fields;
        u16(fields, 20);
        u16(fields, 2048);
        u16(fields, dir ? 0 : 8);
        u16(fields, 0);
        u16(fields, 33);
        u32(fields, crc(data.data(), data.size()));
        u32(fields, unsigned(compressed.size()));
        u32(fields, unsigned(data.size()));
        u16(fields, unsigned(name.size()));
        u16(fields, 0);
        u32(cd, 0x02014b50);
        u16(cd, 20);
        cd.insert(cd.end(), fields.begin(), fields.end());
        u16(cd, 0);
        u16(cd, 0);
        u16(cd, 0);
        u32(cd, dir ? 16 : 0);
        u32(cd, pos);
        cd.insert(cd.end(), name.begin(), name.end());
        Bytes header;
        u32(header, 0x04034b50);
        header.insert(header.end(), fields.begin(), fields.end());
        header.insert(header.end(), name.begin(), name.end());
        out.write(header.data(), DWORD(header.size()));
        if (!compressed.empty())
            out.write(compressed.data(), DWORD(compressed.size()));
        pos += unsigned(header.size() + compressed.size());
        progress = int(100 * ++count / list.size());
    }
    auto cdSize = unsigned(cd.size());
    u32(cd, 0x06054b50);
    u32(cd, 0);
    u16(cd, count);
    u16(cd, count);
    u32(cd, cdSize);
    u32(cd, pos);
    u16(cd, 0);
    check(pos + cd.size() <= cap + 4194304);
    out.write(cd.data(), DWORD(cd.size()));
    out.finish();
}
void extract(const fs::path& input, const fs::path& dir)
{
    Reader r(input);
    auto end = r.slice(r.end - 22, 22);
    check(read(end, 0, 4) == 0x06054b50 && !read(end, 4, 4) && !read(end, 20));
    auto count = read(end, 10), offset = read(end, 16, 4);
    check(count && count <= 2048 && count == read(end, 8) && size_t(offset) + read(end, 12, 4) == r.end - 22);
    struct Entry
    {
        fs::path path;
        unsigned at, packed, size, crc, mode;
        bool folder;
    };
    vector<Entry> entries;
    std::set<wstring> names;
    unsigned total = 0;
    size_t pos = offset;
    for (unsigned i = 0; i < count; i++)
    {
        auto cd = r.slice(pos, 46);
        auto flags = read(cd, 8), mode = read(cd, 10), len = read(cd, 28), at = read(cd, 42, 4);
        check(read(cd, 0, 4) == 0x02014b50 && !(flags & ~0x0806u) && (mode == 0 || mode == 8) &&
              !read(cd, 34));
        auto raw = r.slice(pos + 46, len);
        auto name = relative(raw);
        check(names.insert(lower(name)).second);
        auto size = read(cd, 24, 4), packed = read(cd, 20, 4);
        check(size <= 32 * 1024 * 1024 && packed <= 34 * 1024 * 1024 && size <= cap - total);
        total += size;
        auto localHeader = r.slice(at, 30);
        check(read(localHeader, 0, 4) == 0x04034b50 && read(localHeader, 26) == len &&
              read(localHeader, 6) == flags && read(localHeader, 8) == mode && r.slice(at + 30, len) == raw);
        auto start = at + 30 + len + read(localHeader, 28);
        check(size_t(start) + packed <= offset);
        check(raw.back() != '/' || size == 0);
        entries.push_back({dir / name, start, packed, size, read(cd, 16, 4), mode, raw.back() == '/'});
        pos += 46 + len + read(cd, 30) + read(cd, 32);
    }
    check(pos == r.end - 22 && safePath(dir, false) && CreateDirectoryW(dir.c_str(), nullptr));
    unsigned done = 0;
    for (auto& e : entries)
    {
        checkpoint();
        auto parent = e.folder ? e.path : e.path.parent_path();
        fs::path base = dir;
        for (auto& part : parent.lexically_relative(dir))
        {
            if (part == L".")
                continue;
            base /= part;
            if (!fs::exists(base))
                check(safePath(base, false) && CreateDirectoryW(base.c_str(), nullptr));
            check(safePath(base) && fs::is_directory(base));
        }
        if (!e.folder)
        {
            auto data = r.slice(e.at, e.packed);
            if (e.mode == 8)
            {
                Z z(false);
                Bytes buffer(e.size + 1);
                z.s.next_in = data.data();
                z.s.avail_in = e.packed;
                z.s.next_out = buffer.data();
                z.s.avail_out = e.size + 1;
                check(inflate(&z.s, Z_FINISH) == Z_STREAM_END && z.s.total_out == e.size &&
                      z.s.total_in == e.packed);
                data = std::move(buffer);
                data.resize(e.size);
            }
            check(data.size() == e.size && crc(data.data(), data.size()) == e.crc);
            File out(e.path, true);
            if (e.size)
                out.write(data.data(), e.size);
            out.finish();
        }
        progress = int(100 * ++done / count);
    }
}
void qr(const wstring& s, const fs::path& dest)
{
    auto raw = utf8(s);
    check(raw.size() <= 1600);
    auto code = qrcodegen::QrCode::encodeText(raw.c_str(), qrcodegen::QrCode::Ecc::MEDIUM);
    int side = (code.getSize() + 8) * 6, step = (side * 3 + 3) & ~3;
    BITMAPFILEHEADER header{};
    header.bfType = 0x4d42;
    header.bfOffBits = sizeof header + sizeof(BITMAPINFOHEADER);
    header.bfSize = header.bfOffBits + side * step;
    BITMAPINFOHEADER info{};
    info.biSize = sizeof info;
    info.biWidth = side;
    info.biHeight = -side;
    info.biPlanes = 1;
    info.biBitCount = 24;
    File out(dest, true);
    out.write(&header, sizeof header);
    out.write(&info, sizeof info);
    Bytes line(step, 255);
    for (int y = 0; y < side; y++)
    {
        for (int x = 0; x < side; ++x)
            memset(line.data() + 3 * x, code.getModule(x / 6 - 4, y / 6 - 4) ? 0 : 255, 3);
        out.write(line.data(), step);
    }
    out.finish();
}
} // namespace jobs
