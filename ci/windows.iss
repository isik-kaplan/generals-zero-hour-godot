; The Windows installer, for the current user only. Made by ci/package-windows.ps1: ISCC /DVersion=0.4.0 /DFiles=<dist\Coldwake> /O<dist> ci\windows.iss
; Tests give another name and link word: /DName=ColdwakeTest /DScheme=coldwake-test
#ifndef Name
  #define Name "Coldwake"
#endif
#ifndef Scheme
  #define Scheme "coldwake"
#endif
[Setup]
AppId={#Name}
AppName={#Name}
AppVersion={#Version}
AppVerName={#Name} {#Version}
AppPublisher=Coldwake
AppPublisherURL=https://github.com/isik-kaplan/generals-zero-hour-godot
PrivilegesRequired=lowest
; Always a folder of its own: updates and the uninstaller replace and delete "game" as a whole.
DefaultDirName={localappdata}\Programs\{#Name}
DisableDirPage=yes
DisableProgramGroupPage=yes
DisableWelcomePage=no
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
InfoBeforeFile=windows-before.txt
UninstallDisplayName={#Name}
UninstallDisplayIcon={app}\game\Coldwake.exe
OutputBaseFilename=Coldwake-setup
SolidCompression=yes
WizardStyle=modern
[Tasks]
Name: desktop; Description: "An icon on the desktop"; Flags: unchecked
[InstallDelete]
Type: filesandordirs; Name: "{app}\game"
Type: filesandordirs; Name: "{app}\Coldwake-update"
[Files]
Source: "{#Files}\*"; DestDir: "{app}\game"; Flags: ignoreversion recursesubdirs
[Icons]
Name: "{userprograms}\{#Name}"; Filename: "{app}\game\Coldwake.exe"; WorkingDir: "{app}\game"
Name: "{userdesktop}\{#Name}"; Filename: "{app}\game\Coldwake.exe"; WorkingDir: "{app}\game"; Tasks: desktop
[Registry]
; The program looks at the link itself and takes only two fixed forms, see godot/link.gd.
Root: HKCU; Subkey: "Software\Classes\{#Scheme}"; ValueType: string; ValueData: "URL:{#Name}"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\{#Scheme}"; ValueType: string; ValueName: "URL Protocol"; ValueData: ""
Root: HKCU; Subkey: "Software\Classes\{#Scheme}\shell\open\command"; ValueType: string; ValueData: """{app}\game\Coldwake.exe"" --headless -- link ""%1"""
[Run]
Filename: "{app}\game\Coldwake.exe"; Description: "Start {#Name}"; Flags: nowait postinstall skipifsilent
[UninstallDelete]
; What updates have put there since.
Type: filesandordirs; Name: "{app}\game"
Type: filesandordirs; Name: "{app}\Coldwake-update"
[Code]
// A folder with a running program in it cannot be renamed.
function InitializeUninstall(): Boolean;
var Game: String;
begin
  Game := ExpandConstant('{app}\game');
  Result := not DirExists(Game) or RenameFile(Game, Game + '-');
  if Result then RenameFile(Game + '-', Game)
  else SuppressibleMsgBox('Coldwake is running. Close it first.', mbError, MB_OK, IDOK);
end;

procedure CurUninstallStepChanged(Step: TUninstallStep);
var Data: String;
begin
  if Step <> usPostUninstall then exit;
  RegDeleteValue(HKCU, 'Software\Microsoft\Windows\CurrentVersion\RunOnce', 'ColdwakeUpdate');
  Data := ExpandConstant('{userappdata}\{#Name}');
  // Without somebody to answer (silent) they stay.
  if DirExists(Data) and (SuppressibleMsgBox('Delete your settings, replays and maps too?' #13#10 + Data, mbConfirmation, MB_YESNO or MB_DEFBUTTON2, IDNO) = IDYES) then DelTree(Data, True, True, True);
end;
