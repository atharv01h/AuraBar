#pragma once
// Opt-in QA captures are restricted to AuraBar's own client surfaces.
void capture(HWND h, const wchar_t* name)
{
    if (!GetEnvironmentVariableW(L"AURABAR_CAPTURE", nullptr, 0) || !h)
        return;
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (pid != GetCurrentProcessId())
        return;
    auto r = client(h);
    HDC dc = GetDCEx(h, nullptr, DCX_CACHE), mem = CreateCompatibleDC(dc);
    BITMAPINFO bi{};
    auto& info = bi.bmiHeader;
    info.biSize = sizeof info;
    info.biWidth = r.right;
    info.biHeight = r.bottom;
    info.biPlanes = 1;
    info.biBitCount = 32;
    void* bits = nullptr;
    auto bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    auto old = SelectObject(mem, bmp);
    if (bits)
    {
        bool printed = PrintWindow(h, mem, PW_CLIENTONLY | PW_RENDERFULLCONTENT) != FALSE;
        if (!printed)
            BitBlt(mem, 0, 0, r.right, r.bottom, dc, 0, 0, SRCCOPY);
        GdiFlush();
        DWORD n = r.right * r.bottom * 4;
        BITMAPFILEHEADER f{};
        f.bfType = 0x4d42;
        f.bfOffBits = sizeof f + sizeof info;
        f.bfSize = f.bfOffBits + n;
        std::ofstream file(binary().parent_path() / name, std::ios::binary);
        file.write((char*)&f, sizeof f);
        file.write((char*)&info, sizeof info);
        file.write((char*)bits, n);
    }
    SelectObject(mem, old);
    DeleteObject(bmp);
    DeleteDC(mem);
    ReleaseDC(h, dc);
}
