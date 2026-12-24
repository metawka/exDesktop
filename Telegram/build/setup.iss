#define MyAppShortName "exDesktop"
#define MyAppName "exDesktop"
#define MyAppPublisher "exDesktop"
#define MyAppURL "https://exdesktop.xyz"
#define MyAppExeName "Telegram.exe"
#define MyAppId "7D324782-E0D8-4A3C-BCF8-ECABD916542F"
#define CurrentYear GetDateTimeString('yyyy','','')

[Setup]
; NOTE: The value of AppId uniquely identifies this application.
; Do not use the same AppId value in installers for other applications.
; (To generate a new GUID, click Tools | Generate GUID inside the IDE.)
AppId={{{#MyAppId}}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppCopyright={#MyAppPublisher} 2014-{#CurrentYear}
AppPublisher={#MyAppPublisher}
AppPublisherURL={#MyAppURL}
AppSupportURL={#MyAppURL}
AppUpdatesURL={#MyAppURL}
DefaultDirName={userappdata}\{#MyAppName}
DefaultGroupName={#MyAppName}
AllowNoIcons=yes
OutputDir={#ReleasePath}
SetupIconFile={#SourcePath}..\Resources\art\icon256.ico
UninstallDisplayName={#MyAppName}
UninstallDisplayIcon={app}\Telegram.exe
Compression=lzma
SolidCompression=yes
DisableStartupPrompt=yes
PrivilegesRequired=lowest
VersionInfoVersion={#MyAppVersion}.0
CloseApplications=force
DisableDirPage=no
DisableProgramGroupPage=no
WizardStyle=modern
#ifndef SkipSign
SignTool=sha256
#endif

#ifndef MyOutputBaseFilename
  #if MyBuildTarget == "winarm"
    #define MyOutputBaseFilename "tsetup-arm64." + MyAppVersionFull
  #elif MyBuildTarget == "win64"
    #define MyOutputBaseFilename "tsetup-x64." + MyAppVersionFull
  #else
    #define MyOutputBaseFilename "tsetup." + MyAppVersionFull
  #endif
#endif
OutputBaseFilename={#MyOutputBaseFilename}

#if MyBuildTarget == "winarm"
  ArchitecturesAllowed="arm64"
  #define ArchModulesFolder "arm64"
  AppVerName={#MyAppName} {#MyAppVersion} arm64
#elif MyBuildTarget == "win64"
  ArchitecturesAllowed="x64compatible"
  ArchitecturesInstallIn64BitMode="x64compatible"
  #define ArchModulesFolder "x64"
  AppVerName={#MyAppName} {#MyAppVersion} 64bit
#else
  #define ArchModulesFolder "x86"
  AppVerName={#MyAppName} {#MyAppVersion} 32bit
#endif

#define ModulesFolder "modules\" + ArchModulesFolder

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"
Name: "it";      MessagesFile: "compiler:Languages\Italian.isl"
Name: "es";      MessagesFile: "compiler:Languages\Spanish.isl"
Name: "de";      MessagesFile: "compiler:Languages\German.isl"
Name: "nl";      MessagesFile: "compiler:Languages\Dutch.isl"
Name: "pt_BR";   MessagesFile: "compiler:Languages\BrazilianPortuguese.isl"
Name: "ru";      MessagesFile: "compiler:Languages\Russian.isl"
Name: "fr";      MessagesFile: "compiler:Languages\French.isl"
Name: "ua";      MessagesFile: "compiler:Languages\Ukrainian.isl"

[CustomMessages]
TgWsProxy=tg-ws-proxy (connection via WebSocket)
AyuFeatures=AyuGram features (ghost mode, deleted messages)
Components=Components:
ru.TgWsProxy=tg-ws-proxy (подключение через WebSocket)
ru.AyuFeatures=Функции AyuGram (режим призрака, удалённые сообщения)
ru.Components=Компоненты:

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"
Name: "tgws"; Description: "{cm:TgWsProxy}"; GroupDescription: "{cm:Components}"
Name: "ayu"; Description: "{cm:AyuFeatures}"; GroupDescription: "{cm:Components}"

[InstallDelete]
Type: filesandordirs; Name: "{app}\python\tgws"; Tasks: not tgws
Type: files; Name: "{app}\python\*.py"
Type: filesandordirs; Name: "{app}\python\extera"

[Files]
Source: "{#ReleasePath}\Telegram.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#ReleasePath}\exd.map"; DestDir: "{app}"; Flags: ignoreversion skipifsourcedoesntexist
Source: "{#ReleasePath}\exd.sig"; DestDir: "{app}"; Flags: ignoreversion skipifsourcedoesntexist
#if FileExists(ReleasePath + "\\Updater.exe")
Source: "{#ReleasePath}\Updater.exe"; DestDir: "{app}"; Flags: ignoreversion
#endif
Source: "{#ReleasePath}\python\*"; DestDir: "{app}\python"; Excludes: "tgws"; Flags: recursesubdirs createallsubdirs ignoreversion
Source: "{#ReleasePath}\python\tgws\*"; DestDir: "{app}\python\tgws"; Tasks: tgws; Flags: recursesubdirs createallsubdirs ignoreversion
Source: "{#ReleasePath}\{#ModulesFolder}\TelegramWidgetHelper.exe"; DestDir: "{app}\{#ModulesFolder}"; Flags: ignoreversion
#if MyBuildTarget != "winarm"
Source: "{#ReleasePath}\{#ModulesFolder}\d3d\d3dcompiler_47.dll"; DestDir: "{app}\{#ModulesFolder}\d3d"; Flags: ignoreversion
#endif
; NOTE: Don't use "Flags: ignoreversion" on any shared system files

[Icons]
Name: "{group}\{#MyAppShortName}"; Filename: "{app}\{#MyAppExeName}"
Name: "{group}\{cm:UninstallProgram,{#MyAppShortName}}"; Filename: "{uninstallexe}"
Name: "{userdesktop}\{#MyAppShortName}"; Filename: "{app}\{#MyAppExeName}"; Tasks: desktopicon

[Run]
Filename: "{app}\{#MyAppExeName}"; Description: "{cm:LaunchProgram,{#StringChange(MyAppShortName, '&', '&&')}}"; Flags: nowait postinstall skipifsilent
Filename: "{app}\{#MyAppExeName}"; Flags: nowait skipifnotsilent; Check: UpdatedFromClient

[UninstallDelete]
Type: files; Name: "{app}\data"
Type: files; Name: "{app}\exd_install.conf"
Type: files; Name: "{app}\data_config"
Type: files; Name: "{app}\log.txt"
Type: files; Name: "{app}\log_start0.txt"
Type: files; Name: "{app}\log_start1.txt"
Type: files; Name: "{app}\log_start2.txt"
Type: files; Name: "{app}\log_start3.txt"
Type: files; Name: "{app}\log_start4.txt"
Type: files; Name: "{app}\log_start5.txt"
Type: files; Name: "{app}\log_start6.txt"
Type: files; Name: "{app}\log_start7.txt"
Type: files; Name: "{app}\log_start8.txt"
Type: files; Name: "{app}\log_start9.txt"
Type: filesandordirs; Name: "{app}\DebugLogs"
Type: filesandordirs; Name: "{app}\tupdates"
Type: filesandordirs; Name: "{app}\tdata"
Type: filesandordirs; Name: "{app}\tcache"
Type: filesandordirs; Name: "{app}\tdumps"
Type: filesandordirs; Name: "{app}\modules"
Type: dirifempty; Name: "{app}"

[Code]
const TelegramAppKey = 'Software\Microsoft\Windows\CurrentVersion\Uninstall\{53F49750-6209-4FBF-9CA8-7A333C87D1ED}_is1';

function UpdatedFromClient(): Boolean;
var
  I: Integer;
begin
  Result := False;
  for I := 1 to ParamCount do
    if CompareText(ParamStr(I), '/SILENT') = 0 then
      Result := True;
end;

function ExdParam(Name: String): String;
begin
  Result := ExpandConstant('{param:' + Name + '|}');
end;

procedure CurInstallProgressChanged(CurProgress, MaxProgress: Integer);
var
  Window: Integer;
begin
  Window := StrToIntDef(ExdParam('EXDWND'), 0);
  if (Window <> 0) and (MaxProgress > 0) then
    PostMessage(Window, $8001, Round(CurProgress * 1000.0 / MaxProgress), 0);
end;

function SamePath(A, B: String): Boolean;
begin
  Result := (A <> '') and (B <> '') and (CompareText(RemoveBackslash(A), RemoveBackslash(B)) = 0);
end;

function TelegramLocation(Root: Integer): String;
begin
  Result := '';
  if not RegQueryStringValue(Root, TelegramAppKey, 'InstallLocation', Result) then
    Result := '';
end;

function IsTelegramDir(Dir: String): Boolean;
begin
  Result := SamePath(Dir, TelegramLocation(HKEY_CURRENT_USER))
    or SamePath(Dir, TelegramLocation(HKEY_LOCAL_MACHINE))
    or SamePath(Dir, ExpandConstant('{userappdata}\Telegram Desktop'))
    or (CompareText(ExtractFileName(RemoveBackslash(Dir)), 'Telegram Desktop') = 0);
end;

function TelegramDirMessage(): String;
begin
  if ActiveLanguage = 'ru' then
    Result := 'В этой папке установлен Telegram Desktop. Выберите другую папку для {#MyAppName}.'
  else
    Result := 'Telegram Desktop is installed in this folder. Choose another folder for {#MyAppName}.';
end;

function NextButtonClick(CurPageID: Integer): Boolean;
begin
  Result := True;
  if (CurPageID = wpSelectDir) and IsTelegramDir(WizardDirValue) then
  begin
    MsgBox(TelegramDirMessage, mbError, MB_OK);
    Result := False;
  end;
end;

function ExdFileLocked(Path: String): Boolean;
var Stream: TFileStream;
begin
  Result := False;
  if not FileExists(Path) then
    Exit;
  try
    Stream := TFileStream.Create(Path, $12);
    Stream.Free;
  except
    Result := True;
  end;
end;

procedure ExdCloseRunning();
var ResultCode, Attempt: Integer;
    Exe: String;
begin
  Exe := ExpandConstant('{app}\{#MyAppExeName}');
  if not ExdFileLocked(Exe) then
    Exit;
  Exec(Exe, '-quit', '', SW_HIDE, ewWaitUntilTerminated, ResultCode);
  for Attempt := 1 to 75 do
  begin
    if not ExdFileLocked(Exe) then
      Exit;
    Sleep(200);
  end;
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
begin
  Result := '';
  if IsTelegramDir(ExpandConstant('{app}')) then
    Result := TelegramDirMessage
  else
    ExdCloseRunning();
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
var ResultCode: Integer;
begin
  if CurUninstallStep = usUninstall then
  begin
    Exec(ExpandConstant('{app}\{#MyAppExeName}'), '-cleanup', '', SW_HIDE, ewWaitUntilTerminated, ResultCode);
  end;
end;

const CSIDL_DESKTOPDIRECTORY = $0010;
      CSIDL_COMMON_DESKTOPDIRECTORY = $0019;

procedure CurStepChanged(CurStep: TSetupStep);
var ResultCode: Integer;
    HasOldKey: Boolean;
    HasNewKey: Boolean;
    HasOldLnk: Boolean;
    HasNewLnk: Boolean;
    UserDesktopLnk: String;
    CommonDesktopLnk: String;
begin
  if CurStep = ssPostInstall then
  begin
    if ExdParam('EXDAYU') <> '' then
      SaveStringToFile(ExpandConstant('{app}\exd_install.conf'), 'ayu=' + ExdParam('EXDAYU') + #13#10, False)
    else if not (WizardSilent and FileExists(ExpandConstant('{app}\exd_install.conf'))) then
    begin
      if WizardIsTaskSelected('ayu') then
        SaveStringToFile(ExpandConstant('{app}\exd_install.conf'), 'ayu=1' + #13#10, False)
      else
        SaveStringToFile(ExpandConstant('{app}\exd_install.conf'), 'ayu=0' + #13#10, False);
    end;
    HasNewKey := RegKeyExists(HKEY_CURRENT_USER, 'Software\Wow6432Node\Microsoft\Windows\CurrentVersion\Uninstall\{{#MyAppId}}_is1') or RegKeyExists(HKEY_CURRENT_USER, 'Software\Microsoft\Windows\CurrentVersion\Uninstall\{{#MyAppId}}_is1');
    HasOldKey := RegKeyExists(HKEY_LOCAL_MACHINE, 'SOFTWARE\Wow6432Node\Microsoft\Windows\CurrentVersion\Uninstall\{{#MyAppId}}_is1') or RegKeyExists(HKEY_LOCAL_MACHINE, 'SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\{{#MyAppId}}_is1');
    UserDesktopLnk := ExpandFileName(GetShellFolderByCSIDL(CSIDL_DESKTOPDIRECTORY, False) + '\{#MyAppShortName}.lnk');
    CommonDesktopLnk := ExpandFileName(GetShellFolderByCSIDL(CSIDL_COMMON_DESKTOPDIRECTORY, False) + '\{#MyAppShortName}.lnk');
    HasNewLnk := FileExists(UserDesktopLnk);
    HasOldLnk := FileExists(CommonDesktopLnk) and (UserDesktopLnk <> CommonDesktopLnk);
    if (HasOldKey and HasNewKey) or (HasOldLnk and HasNewLnk) then
    begin
      if (GetWindowsVersion >= $06000000) then // Vista or later
        ShellExec('runas', ExpandConstant('{app}\{#MyAppExeName}'), '-fixprevious', '', SW_SHOW, ewWaitUntilTerminated, ResultCode)
      else
        ShellExec('', ExpandConstant('{app}\{#MyAppExeName}'), '-fixprevious', '', SW_SHOW, ewWaitUntilTerminated, ResultCode);
    end;
  end;
end;
