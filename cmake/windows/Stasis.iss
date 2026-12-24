; Windows 安装包，由 scripts/package.ps1 用 Inno Setup 生成。
; 只装给当前用户，不需要管理员权限。

[Setup]
; 升级和卸载靠它找到以前安装的，不能改。
AppId=com.stasis.Stasis
AppName=Stasis
AppVersion={#Version}
AppPublisher=lainbo
AppPublisherURL=https://github.com/lainbo/stasis
VersionInfoVersion={#Version}
; Stasis 正在运行时，请用户先退出再安装或卸载，免得正在录的视频丢失。名字和 Relaunch_win.cpp 里的一样。
AppMutex=com.stasis.Stasis
PrivilegesRequired=lowest
DefaultDirName={autopf}\Stasis
DisableProgramGroupPage=yes
; 截图时要隐藏自己的窗口，Windows 10 的 2004 版才开始支持。
MinVersion=10.0.19041
SetupArchitecture=x64
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
SetupIconFile=..\..\resources\Stasis.ico
UninstallDisplayIcon={app}\Stasis.exe
UninstallDisplayName=Stasis
WizardStyle=modern dynamic
Compression=lzma2/max
SolidCompression=yes
OutputDir=..\..\build
OutputBaseFilename=Stasis-{#Version}-Setup

[Languages]
Name: "chinese"; MessagesFile: "compiler:Languages\ChineseSimplified.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; Flags: unchecked

[Files]
Source: "..\..\build\package\Stasis\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs

[Icons]
Name: "{autoprograms}\Stasis"; Filename: "{app}\Stasis.exe"
Name: "{autodesktop}\Stasis"; Filename: "{app}\Stasis.exe"; Tasks: desktopicon

[Registry]
; 在设置里打开过“开机时自动启动”时，卸载后去掉。后一项是系统记住的开关状态。
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; ValueName: "Stasis"; Flags: dontcreatekey uninsdeletevalue
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Explorer\StartupApproved\Run"; ValueName: "Stasis"; Flags: dontcreatekey uninsdeletevalue

[Run]
Filename: "{app}\Stasis.exe"; Description: "{cm:LaunchProgram,Stasis}"; Flags: nowait postinstall skipifsilent

[Code]
// 从 Stasis 里更新时，Relaunch_win.cpp 用这个参数传来 Stasis.exe 的位置。没有装好也要重新打开它。
procedure DeinitializeSetup;
var
  App: String;
  ErrorCode: Integer;
begin
  App := ExpandConstant('{param:relaunch}');
  if App <> '' then
    Exec(App, '', '', SW_SHOWNORMAL, ewNoWait, ErrorCode);
end;
