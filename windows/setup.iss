[Setup]
AppId=XBeliteSignalRGBPreview
AppName=XBelite SignalRGB (Windows Preview)
AppVersion=0.1.0
DefaultDirName={localappdata}\Programs\XBelite SignalRGB
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
OutputDir=dist
OutputBaseFilename=setup-payload
Compression=lzma2
SolidCompression=yes

[Files]
Source: "xbelite-bridge.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "signalrgb-restart.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "network-plugin.js"; DestDir: "{code:PluginsFolder}"; DestName: "XBOX Elite Wireless Controller Series 2.js"; Flags: ignoreversion

[Registry]
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; ValueType: string; ValueName: "XBeliteSignalRGB"; ValueData: """{app}\xbelite-bridge.exe"""; Flags: uninsdeletevalue

[Icons]
Name: "{userprograms}\Uninstall XBelite SignalRGB"; Filename: "{uninstallexe}"

[Run]
Filename: "{app}\xbelite-bridge.exe"; Flags: nowait

[UninstallRun]
Filename: "{app}\xbelite-bridge.exe"; Parameters: "--stop"; Flags: runhidden; RunOnceId: "StopXBeliteBridge"

[Code]
var
  PluginPage: TInputDirWizardPage;

procedure InitializeWizard;
begin
  PluginPage := CreateInputDirPage(wpSelectDir, 'SignalRGB plugins folder',
    'Choose the custom plugins folder used by SignalRGB.',
    'Setup will install the Xbox Elite Series 2 plugin in this folder.',
    False, '');
  PluginPage.Add('');
  PluginPage.Values[0] := ExpandConstant('{userdocs}\WhirlwindFX\Plugins');
end;

function PluginsFolder(Param: String): String;
begin
  Result := PluginPage.Values[0];
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
var
  BridgePath: String;
  ExitCode: Integer;
begin
  Result := '';
  BridgePath := ExpandConstant('{app}\xbelite-bridge.exe');
  if FileExists(BridgePath) then
    if not Exec(BridgePath, '--stop', '', SW_HIDE, ewWaitUntilTerminated, ExitCode) or (ExitCode <> 0) then
      Result := 'Setup could not stop the existing Xbox lighting bridge.';
end;

var
  RestartPrompt: String;

function InitializeUninstall: Boolean;
begin
  Result := True;
  if not UninstallSilent then begin
    RestartPrompt := ExpandConstant('{tmp}\signalrgb-restart.exe');
    if not CopyFile(ExpandConstant('{app}\signalrgb-restart.exe'), RestartPrompt, False) then
      RestartPrompt := '';
  end;
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
var
  ExitCode: Integer;
begin
  if (CurUninstallStep = usPostUninstall) and not UninstallSilent then begin
    if (RestartPrompt = '') or not Exec(RestartPrompt, '', '', SW_SHOW,
      ewWaitUntilTerminated, ExitCode) then
      MsgBox('Uninstallation complete. Restart SignalRGB to unload the plugin.',
        mbInformation, MB_OK);
  end;
end;
