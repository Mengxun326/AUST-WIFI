#define MyAppVersion "5.0.0-rc.3"
#ifndef NativeSource
#define NativeSource "..\build\native\Release"
#endif
[Setup]
AppId={{AB9CD845-287E-4150-A7D6-3CDCBB3E242F}
AppName=AUST WiFi
AppVersion={#MyAppVersion}
AppPublisher=Mengxun
AppPublisherURL=https://meng-xun.top
AppUpdatesURL=https://www.meng-xun.top/aust-wifi/update.json
DefaultDirName={autopf}\AUST_WIFI
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.19041
DisableProgramGroupPage=yes
OutputDir=..\installer\native
OutputBaseFilename=AUST-WIFI-Setup-{#MyAppVersion}
SetupIconFile=..\icons\app.ico
LicenseFile=..\LICENSE.txt
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
CloseApplications=yes
CloseApplicationsFilter=AUST_WIFI.exe
RestartApplications=no
UninstallDisplayIcon={app}\AUST_WIFI.exe
[Tasks]
Name: "desktopicon"; Description: "创建桌面快捷方式"; Flags: unchecked
[InstallDelete]
Type: files; Name: "{autoprograms}\AUST WiFi 自动重连工具.lnk"
Type: files; Name: "{autodesktop}\AUST WiFi 自动重连工具.lnk"
Type: files; Name: "{app}\Qt6*.dll"
Type: files; Name: "{app}\libgcc_s_seh-1.dll"
Type: files; Name: "{app}\libstdc++-6.dll"
Type: files; Name: "{app}\libwinpthread-1.dll"
Type: filesandordirs; Name: "{app}\platforms"
Type: filesandordirs; Name: "{app}\styles"
Type: filesandordirs; Name: "{app}\tls"
Type: filesandordirs; Name: "{app}\networkinformation"
Type: filesandordirs; Name: "{app}\imageformats"
Type: filesandordirs; Name: "{app}\iconengines"
[Files]
Source: "{#NativeSource}\*"; DestDir: "{app}"; Excludes: "*.pdb,*.lib,*.exp,*.ilk,self-test.txt,startup-error.txt,*designer*,*diagnostics*,*debugger*,*profiler*"; Flags: ignoreversion recursesubdirs createallsubdirs
[Icons]
Name: "{autoprograms}\AUST WiFi"; Filename: "{app}\AUST_WIFI.exe"
Name: "{autodesktop}\AUST WiFi"; Filename: "{app}\AUST_WIFI.exe"; Tasks: desktopicon
[Run]
Filename: "{app}\AUST_WIFI.exe"; Parameters: "--show"; Description: "启动 AUST WiFi"; Flags: nowait postinstall skipifsilent
[Code]
procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
begin
  if CurUninstallStep = usPostUninstall then
  begin
    RegDeleteValue(HKCU, 'Software\Microsoft\Windows\CurrentVersion\Run', 'AUST_WIFI');
    if not UninstallSilent then
      if MsgBox('是否同时清除当前 Windows 用户保存的账号和设置？默认保留。', mbConfirmation, MB_YESNO or MB_DEFBUTTON2) = IDYES then
        RegDeleteKeyIncludingSubkeys(HKCU, 'Software\AUST_WIFI\Config');
  end;
end;
