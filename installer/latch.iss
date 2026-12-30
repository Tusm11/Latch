  ; Latch installer -- builds LatchSetup.exe.
;
; Requires Inno Setup 6+ (https://jrsoftware.org/isdl.php).
; Compile: right-click latch.iss -> "Compile" in Inno Setup, OR:
;   "C:\Program Files (x86)\Inno Setup 6\iscc.exe" latch.iss

#define LatchVersion "0.1.0"

[Setup]
AppId={{B2F1F5E8-7A9D-4E2B-9A1F-7C3E1D4A6B52}
AppName=Latch
AppVersion={#LatchVersion}
AppPublisher=Abhiram Mellacheruvu
AppPublisherURL=https://github.com/Tusm11/Latch
DefaultDirName={autopf}\Latch
DefaultGroupName=Latch
DisableProgramGroupPage=yes
UninstallDisplayIcon={app}\latch-settings.exe
OutputDir=.
OutputBaseFilename=LatchSetup
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "Create a Desktop shortcut"; GroupDescription: "Additional icons:"
; Auto-start is intentionally NOT exposed as a task. The user turns it
; on from the tray-icon menu once they've tried Latch.

[Files]
; Core (windowless -- shows a tray icon).
Source: "..\src\latch.exe";                    DestDir: "{app}"; Flags: ignoreversion
Source: "..\src\latch_map.exe";                DestDir: "{app}"; Flags: ignoreversion skipifsourcedoesntexist

; Settings UI host + built React app.
Source: "..\settings-host\latch-settings.exe"; DestDir: "{app}";                   Flags: ignoreversion
Source: "..\settings-ui\dist\*";               DestDir: "{app}\settings-ui\dist"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{group}\Latch";                   Filename: "{app}\latch.exe"; WorkingDir: "{app}"
Name: "{group}\Latch Settings";          Filename: "{app}\latch-settings.exe"; WorkingDir: "{app}"
Name: "{group}\Uninstall Latch";         Filename: "{uninstallexe}"
Name: "{autodesktop}\Latch";             Filename: "{app}\latch.exe"; WorkingDir: "{app}"; Tasks: desktopicon

[Registry]
; Install path (used by the uninstaller and could be read by helpers).
Root: HKLM; Subkey: "Software\Latch"; ValueType: string; ValueName: "InstallPath"; ValueData: "{app}"; Flags: uninsdeletekeyifempty

[Run]
; Launch latch.exe silently right after install so the tray icon
; appears without the user having to find Start Menu.
Filename: "{app}\latch.exe"; WorkingDir: "{app}"; Description: "Start Latch now"; Flags: postinstall nowait skipifsilent
Filename: "{app}\latch-settings.exe"; WorkingDir: "{app}"; Description: "Open Latch Settings"; Flags: postinstall nowait skipifsilent unchecked

[UninstallRun]
Filename: "taskkill.exe"; Parameters: "/F /IM latch.exe";          Flags: runhidden; RunOnceId: "KillLatch"
Filename: "taskkill.exe"; Parameters: "/F /IM latch-settings.exe"; Flags: runhidden; RunOnceId: "KillLatchSettings"
; Clean up the user's Run key if they enabled auto-start via the tray menu.
Filename: "reg.exe"; Parameters: "delete ""HKCU\Software\Microsoft\Windows\CurrentVersion\Run"" /v Latch /f"; Flags: runhidden; RunOnceId: "RemoveRunKey"

[UninstallDelete]
Type: files; Name: "{app}\latch_layout.cfg"
Type: files; Name: "{app}\latch_calibration.cfg"
Type: files; Name: "{app}\latch_enabled.cfg"
Type: files; Name: "{app}\latch_heartbeat.cfg"
Type: files; Name: "{app}\latch_calib_state.cfg"
Type: files; Name: "{app}\latch_calibrate.trigger"
Type: files; Name: "{app}\latch.log"
