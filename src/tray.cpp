#include "search.h"
#include "hub.h"
#include <netlistmgr.h>
void keys(WORD a, WORD b)
{
    INPUT in[4]{};
    UINT n = 0;
    auto add = [&](WORD key, bool up) {
        auto& i = in[n++];
        i.type = INPUT_KEYBOARD;
        i.ki.wVk = key;
        i.ki.dwFlags = (up ? KEYEVENTF_KEYUP : 0) |
                       (key >= VK_VOLUME_MUTE || key == VK_LWIN ? KEYEVENTF_EXTENDEDKEY : 0);
    };
    add(a, false);
    if (b)
    {
        add(b, false);
        add(b, true);
    }
    add(a, true);
    if (SendInput(n, in, sizeof(INPUT)) != n)
        warn(app.main, L"Windows could not receive the shortcut.");
}
void aboutMenu(HWND h)
{
    Menu m;
    m.add(8, L"Command Center");
    m.add(1, L"Aura Studio");
    m.add(2, L"Aura Search");
    m.add(3, L"Aura Start");
    m.add(4, L"Refresh applications");
    m.sep();
    if (!app.replacing)
        m.add(5, L"Enable replacement for this session…");
    m.add(6, L"Restore Windows taskbar");
    m.sep();
    m.add(7, L"Exit AuraBar");
    app.menu = true;
    int i = m.show(h);
    app.menu = false;
    switch (i)
    {
    case 8:
        hub::open();
        break;
    case 1:
        showStudio();
        break;
    case 2:
        showPanel();
        break;
    case 3:
        showPanel(true);
        break;
    case 4:
        submit({}, false, true);
        break;
    case 5:
        replace(h);
        break;
    case 6:
        restore();
        break;
    case 7:
        PostMessageW(app.main, WM_CLOSE, 0, 0);
        break;
    }
}
