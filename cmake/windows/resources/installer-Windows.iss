#ifndef MyAppName
  #define MyAppName "Stream Watchparty"
#endif
#ifndef MyAppVersion
  #define MyAppVersion "1.0.4"
#endif
#ifndef MyAppPublisher
  #define MyAppPublisher "Stream Watchparty"
#endif
#ifndef MyAppURL
  #define MyAppURL "https://streamwatchparty.com"
#endif
#ifndef PluginName
  #define PluginName "stream-watchparty"
#endif

[Setup]
AppId={{7E8B42D1-9C4E-4B6A-A8F1-3D5C92E7F4A1}
AppName={#MyAppName} for OBS Studio
AppVersion={#MyAppVersion}
AppVerName={#MyAppName} {#MyAppVersion} for OBS Studio
AppPublisher={#MyAppPublisher}
AppPublisherURL={#MyAppURL}
AppSupportURL=https://github.com/streamwatchparty/stream-watchparty-obs/issues
AppUpdatesURL=https://github.com/streamwatchparty/stream-watchparty-obs/releases/latest
DefaultDirName={commonappdata}\obs-studio\plugins\{#PluginName}
DisableDirPage=yes
DisableProgramGroupPage=yes
DisableReadyPage=no
PrivilegesRequired=admin
ArchitecturesAllowed=x64
ArchitecturesInstallIn64BitMode=x64
OutputDir={#OutputDir}
OutputBaseFilename={#OutputBaseFilename}
SetupIconFile={#IconFile}
UninstallDisplayIcon={uninstallexe}
UninstallDisplayName={#MyAppName} for OBS Studio
LicenseFile={#LicenseFile}
Compression=lzma2/ultra64
SolidCompression=yes
WizardStyle=modern
CloseApplications=yes
VersionInfoVersion={#MyAppVersion}.0
VersionInfoCompany={#MyAppPublisher}
VersionInfoDescription=Stream Watchparty Plugin Installer for OBS Studio
VersionInfoProductName=Stream Watchparty for OBS Studio

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Files]
; OBS Studio 33+ native flat layout
Source: "{#SourceDir}\bin\64bit\{#PluginName}.dll"; DestDir: "{app}"; Flags: ignoreversion; Check: IsObs33OrNewer
; OBS Studio 28-32 nested layout
Source: "{#SourceDir}\bin\64bit\{#PluginName}.dll"; DestDir: "{app}\bin\64bit"; Flags: ignoreversion; Check: not IsObs33OrNewer
; Locale and plugin data files
Source: "{#SourceDir}\data\*"; DestDir: "{app}\data"; Flags: ignoreversion recursesubdirs createallsubdirs

[UninstallDelete]
Type: filesandordirs; Name: "{app}\bin"
Type: filesandordirs; Name: "{app}\data"
Type: dirifempty; Name: "{app}"

[Code]
var
  Obs33Plus: Boolean;

function TryCheckObsExeAtDir(const BaseDir: String): Boolean;
var
  ObsExe: String;
  MS, LS: Cardinal;
begin
  Result := False;
  if BaseDir = '' then
    Exit;
  ObsExe := AddBackslash(BaseDir) + 'bin\64bit\obs64.exe';
  if FileExists(ObsExe) and GetVersionNumbers(ObsExe, MS, LS) then
  begin
    if (MS shr 16) >= 33 then
      Result := True;
  end;
end;

function DetectObs33OrNewer(): Boolean;
var
  ObsDir: String;
begin
  Result := False;
  if RegQueryStringValue(HKEY_LOCAL_MACHINE, 'SOFTWARE\OBS Studio', '', ObsDir) then
  begin
    if TryCheckObsExeAtDir(ObsDir) then
    begin
      Result := True;
      Exit;
    end;
  end;
  if RegQueryStringValue(HKEY_LOCAL_MACHINE_32, 'SOFTWARE\OBS Studio', '', ObsDir) then
  begin
    if TryCheckObsExeAtDir(ObsDir) then
    begin
      Result := True;
      Exit;
    end;
  end;
  if TryCheckObsExeAtDir(ExpandConstant('{commonpf64}\obs-studio')) then
    Result := True;
end;

function IsObs33OrNewer(): Boolean;
begin
  Result := Obs33Plus;
end;

function IsObsRunning(): Boolean;
var
  ResultCode: Integer;
  SysDir: String;
  CmdArgs: String;
begin
  Result := False;
  SysDir := ExpandConstant('{sys}');
  CmdArgs := '/C ""' + SysDir + '\tasklist.exe" /FI "IMAGENAME eq obs64.exe" 2>NUL | "' + SysDir + '\find.exe" /I "obs64.exe" >NUL"';
  if Exec(
    ExpandConstant('{cmd}'),
    CmdArgs,
    SysDir,
    SW_HIDE,
    ewWaitUntilTerminated,
    ResultCode
  ) then
  begin
    Result := (ResultCode = 0);
  end;
end;

function InitializeSetup(): Boolean;
begin
  Obs33Plus := DetectObs33OrNewer();
  Result := True;
  if not WizardSilent then
  begin
    while IsObsRunning() do
    begin
      if MsgBox(
        'OBS Studio is currently running. Please close OBS Studio and click Retry to continue installing Stream Watchparty.',
        mbConfirmation,
        MB_RETRYCANCEL
      ) = IDCANCEL then
      begin
        Result := False;
        Exit;
      end;
    end;
  end;
end;

procedure CurStepChanged(CurStep: TSetupStep);
var
  LegacyBinDir: String;
  LegacyRootDll: String;
  LegacyPfDll: String;
begin
  if CurStep = ssInstall then
  begin
    if Obs33Plus then
    begin
      DeleteFile(ExpandConstant('{app}\bin\64bit\{#PluginName}.dll'));
      DeleteFile(ExpandConstant('{app}\bin\64bit\{#PluginName}.pdb'));
      LegacyBinDir := ExpandConstant('{app}\bin');
      if DirExists(LegacyBinDir) then
        DelTree(LegacyBinDir, True, True, True);
    end
    else
    begin
      LegacyRootDll := ExpandConstant('{app}\{#PluginName}.dll');
      if FileExists(LegacyRootDll) then
        DeleteFile(LegacyRootDll);
    end;
    LegacyPfDll := ExpandConstant('{commonpf64}\obs-studio\obs-plugins\64bit\{#PluginName}.dll');
    if FileExists(LegacyPfDll) then
      DeleteFile(LegacyPfDll);
  end;
end;
