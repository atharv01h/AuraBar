#pragma once
#include "base.h"

struct ClipEntry
{
    wstring text;
    wstring stamp;
    Icon thumb;
    bool isImage = false;
    bool isLink = false;
    bool pinned = false;
    int width = 0;
    int height = 0;
};

void clipSyncListener(HWND h);
void clipOnUpdate();
const vector<ClipEntry>& clipEntries();
bool clipRestore(size_t index);
void clipTogglePin(size_t index);
void clipDelete(size_t index);
void clipClear();

