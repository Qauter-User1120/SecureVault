; 用 Inno Setup 7 编译，安装文件取自已验证的 bin 目录。
#define Version "1.0.1"
[Setup]
AppId=SecureVault.CourseDesktop.x64
AppName=SecureVault 文件保险箱
AppVersion={#Version}
VersionInfoVersion={#Version}.0
VersionInfoDescription=SecureVault 文件保险箱安装程序
DefaultDirName={localappdata}\Programs\SecureVault Desktop
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
DisableProgramGroupPage=yes
DisableWelcomePage=no
WizardStyle=modern
SetupIconFile=src\vault.ico
UninstallDisplayIcon={app}\SecureVault.exe
OutputDir=..
OutputBaseFilename=SecureVault-Setup-{#Version}-x64
Compression=lzma2
SolidCompression=yes
RestartApplications=no

[Languages]
Name: "zh"; MessagesFile: "compiler:Languages\ChineseSimplified.isl"

[Tasks]
Name: "desktopicon"; Description: "创建桌面快捷方式"; GroupDescription: "快捷方式"

[Files]
Source: "bin\SecureVault.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "bin\libsodium.dll"; DestDir: "{app}"; Flags: ignoreversion
Source: "bin\msvcp140.dll"; DestDir: "{app}"; Flags: ignoreversion
Source: "bin\vcruntime140.dll"; DestDir: "{app}"; Flags: ignoreversion
Source: "bin\vcruntime140_1.dll"; DestDir: "{app}"; Flags: ignoreversion
Source: "bin\libsodium-LICENSE.txt"; DestDir: "{app}"; Flags: ignoreversion
Source: "bin\使用说明.txt"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{userprograms}\SecureVault 文件保险箱"; Filename: "{app}\SecureVault.exe"; WorkingDir: "{app}"
Name: "{userdesktop}\SecureVault 文件保险箱"; Filename: "{app}\SecureVault.exe"; WorkingDir: "{app}"; Tasks: desktopicon

[Run]
Filename: "{app}\SecureVault.exe"; Description: "启动 SecureVault 文件保险箱"; WorkingDir: "{app}"; Flags: nowait postinstall skipifsilent
