#define Version "2.2.0"
[Setup]
AppId=AuraBar.AtharvHatwar.Desktop
AppName=AuraBar
MinVersion=10.0.22000
AppVersion={#Version}
AppVerName=AuraBar {#Version} preview
AppPublisher=Atharv Hatwar
AppCopyright=Created by Atharv Hatwar
VersionInfoDescription=AuraBar Setup - Created by Atharv Hatwar
VersionInfoCompany=Atharv Hatwar
VersionInfoVersion={#Version}.0
DefaultDirName={localappdata}\Programs\AuraBar
DefaultGroupName=AuraBar
DisableDirPage=no
DisableProgramGroupPage=yes
UsePreviousAppDir=yes
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
WizardStyle=modern
EnableDirDoesntExistWarning=no
UninstallDisplayIcon={app}\AuraBar.exe
SetupIconFile=..\resources\Aura.ico
Compression=lzma2
SolidCompression=yes
OutputDir=..\dist
OutputBaseFilename=AuraBar-Setup-x64
CloseApplications=no
RestartApplications=no
AppMutex=Local\AuraBar.Desktop.Atharv
InfoBeforeFile=notice.txt

[Tasks]
Name: "menu"; Description: "Create Start menu shortcuts"
Name: "desktop"; Description: "Create a desktop shortcut"; Flags: unchecked
Name: "startup"; Description: "Start AuraBar in Companion mode at sign-in"; Flags: unchecked

[Files]
Source: "{#Stage}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{userprograms}\AuraBar\AuraBar"; Filename: "{app}\AuraBar.exe"; Tasks: menu
Name: "{userprograms}\AuraBar\Restore Windows taskbar"; Filename: "{app}\AuraBar.exe"; Parameters: "--restore"; Tasks: menu
Name: "{userdesktop}\AuraBar"; Filename: "{app}\AuraBar.exe"; Tasks: desktop
Name: "{userstartup}\AuraBar - Atharv Hatwar"; Filename: "{app}\AuraBar.exe"; Parameters: "--startup"; Tasks: startup

[InstallDelete]
Type: files; Name: "{userstartup}\AuraBar - Atharv Hatwar.lnk"; Tasks: not startup

[Run]
Filename: "{app}\AuraBar.exe"; Description: "Open AuraBar in Companion mode"; Flags: postinstall nowait skipifsilent unchecked

[UninstallRun]
Filename: "{app}\AuraBar.exe"; Parameters: "--restore"; Flags: runhidden waituntilterminated skipifdoesntexist; RunOnceId: "AuraBarRestore"
