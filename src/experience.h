#pragma once
#include "ui.h"
enum Detail {Home,Calendar,Island,Wifi,Bluetooth,Mixer,Display,Power,Focus,Inbox,Chimes,Clocks,Rules};
enum Source {Dock,Transfer,Workspace,System,Time};
enum Cue {Opened,Closed,Incoming,Success,ErrorTone,Attached,Detached,PinTone,FileTone,RestoreTone,ShotTone,Alert};
inline constexpr const wchar_t* events[]={L"Open controls",L"Close controls",L"Notification",L"Success",L"Error",L"Device added",L"Device removed",L"Pin changes",L"File operation",L"Workspace",L"Screenshot",L"Important alert"};
inline constexpr const wchar_t* providers[]={L"AuraBar",L"AuraDrop",L"AuraResume",L"Devices",L"Clock"};
inline constexpr const wchar_t* marks[]={L"\uECAA",L"\uE896",L"\uE80A",L"\uE772",L"\uE823"};
inline constexpr int nav=300;
void showDetail(int);
void saveChoice(int Settings::*,int);
void pushEvent(int,wstring,wstring,int=Incoming,bool=false);
struct ActivitySummary
{
    bool timerRunning = false, watchRunning = false, focusActive = false;
    int timerSecondsLeft = 0;
    ULONGLONG watchMs = 0;
    int unreadNotes = 0;
    wstring lastHeading, lastBody, lastStamp;
};
struct AlertBrief
{
    int id = 0;
    wstring heading, body, stamp, app;
    Icon icon;
};
ActivitySummary activitySummary();
vector<AlertBrief> recentAlerts(size_t limit = 4);
void dismissAlertById(int id);
void setFocusTimerMinutes(int mins);
void toggleTimerQuick();
void toggleWatchQuick();
void resetWatchQuick();
void dismissLatestNote();
void checkTimers();
bool focused();
int unread();
bool quietNow(int);
void activityPaint(Surface&,int);
void activityAction(HWND,int,int);
void activityScroll(int);
void clearBanners();
void startNotifications(HWND);
void stopNotifications();
void refreshNotifications(bool requestAccess = false);
void playCue(int,bool=false);
vector<BYTE> synth(int,int,int);
bool loadWave(const wstring&,vector<BYTE>&,int);
void chooseWave(HWND);
void stopCues();
void wirelessPaint(Surface&,int);
void wirelessAction(HWND,int,int);
void wirelessOpen(HWND,int);
void wirelessClose();
void wirelessScroll(int);
void soundPaint(Surface&);
void mixerUpdate(int tab = -1);
void mixerClose();
void mixerScroll(int);
bool sessionLevel(int,int);
int mixerTab();
