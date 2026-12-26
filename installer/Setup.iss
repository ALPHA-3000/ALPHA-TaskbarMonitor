; The setup program. package.ps1 compiles it and passes the version.
; Installs for the current user only, so it needs no administrator rights.

#ifndef Version
  #error Compile this with package.ps1, which passes the version.
#endif

#define Product "ALPHA TaskbarMonitor"
#define Program "ALPHA-TaskbarMonitor.exe"
#define Page "https://github.com/ALPHA-3000/ALPHA-TaskbarMonitor"

[Setup]
; Never change the AppId: Windows recognizes an update by it.
AppId={{8E8A0AC5-C9A5-4C0D-BF97-5468555341EC}
AppName={#Product}
AppVersion={#Version}
AppVerName={#Product} {#Version}
AppPublisher=ALPHA Construction GmbH
AppCopyright=Copyright (c) 2026 ALPHA Construction GmbH
AppPublisherURL={#Page}
AppSupportURL={#Page}/issues
AppUpdatesURL={#Page}/releases
DefaultDirName={autopf}\{#Product}
PrivilegesRequired=lowest
DisableProgramGroupPage=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.22000
OutputDir=..\dist
OutputBaseFilename=ALPHA-TaskbarMonitor-{#Version}-Setup
SetupIconFile=..\res\App.ico
UninstallDisplayIcon={app}\{#Program}
UninstallDisplayName={#Product}
VersionInfoVersion={#Version}
WizardStyle=modern
; The program closes itself, see PrepareToInstall.
CloseApplications=no

[Tasks]
Name: startup; Description: "Start with Windows"

[Files]
Source: "..\build\{#Program}"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\LICENSE"; DestDir: "{app}"; DestName: "LICENSE.txt"; Flags: ignoreversion

[Icons]
Name: "{autoprograms}\{#Product}"; Filename: "{app}\{#Program}"

[INI]
; Only the first time: later the menu of the program decides.
Filename: "{localappdata}\ALPHA-TaskbarMonitor\settings.ini"; Section: "Program"; Key: "StartWithWindows"; String: "1"; Flags: createkeyifdoesntexist; Tasks: startup
Filename: "{localappdata}\ALPHA-TaskbarMonitor\settings.ini"; Section: "Program"; Key: "StartWithWindows"; String: "0"; Flags: createkeyifdoesntexist; Tasks: not startup

[Dirs]
Name: "{localappdata}\ALPHA-TaskbarMonitor"

[Registry]
; The program writes these entries itself. Here they are only removed again.
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; ValueType: none; ValueName: "ALPHA-TaskbarMonitor"; Flags: uninsdeletevalue
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Explorer\StartupApproved\Run"; ValueType: none; ValueName: "ALPHA-TaskbarMonitor"; Flags: uninsdeletevalue

[Run]
Filename: "{app}\{#Program}"; Description: "Start {#Product}"; Flags: nowait postinstall skipifsilent

[UninstallRun]
Filename: "{app}\{#Program}"; Parameters: "--exit"; RunOnceId: "Exit"

[UninstallDelete]
Type: filesandordirs; Name: "{localappdata}\ALPHA-TaskbarMonitor"

[Code]
{ Closes a running copy, wherever it was started from. }
function PrepareToInstall(var NeedsRestart: Boolean): String;
var
  ResultCode: Integer;
begin
  Result := '';
  ExtractTemporaryFile('{#Program}');
  if not Exec(ExpandConstant('{tmp}\{#Program}'), '--exit', '', SW_HIDE, ewWaitUntilTerminated, ResultCode) or (ResultCode <> 0) then
    Result := '{#Product} is still running. Please choose Exit in its menu and try again.';
end;
