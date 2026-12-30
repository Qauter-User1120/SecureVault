; 用 Inno Setup 7 编译，安装文件取自已验证的 bin 目录。
#define Version "2.1.2"
[Setup]
AppId={code:InstallId}
UsePreviousLanguage=no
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
DisableDirPage=no
#ifdef CustomPath
CreateUninstallRegKey=no
UpdateUninstallLogAppName=no
UsePreviousTasks=no
#endif
WizardStyle=modern
WizardSizePercent=120,105
SetupIconFile=src\vault.ico
UninstallDisplayIcon={app}\SecureVault.exe
OutputDir=..
OutputBaseFilename=SecureVault-Setup-{#Version}-x64
Compression=lzma2
SolidCompression=yes
RestartApplications=no

[Languages]
Name: "zh"; MessagesFile: "compiler:Languages\ChineseSimplified.isl"

[Messages]
WelcomeLabel1=安装 SecureVault {#Version}
WelcomeLabel2=将文件保存在本地保险箱，使用主密码访问。%n%n安装前请关闭正在运行的 SecureVault。已有保险箱可以在安装完成后选择「打开保险箱」继续使用。
SelectDirDesc=选择应用的安装位置
SelectDirLabel3=此处只存放程序文件。请将个人保险箱保存在其他目录。
SelectTasksDesc=选择打开 SecureVault 的方式
SelectTasksLabel2=快捷方式为可选项。若系统限制写入，请取消勾选。
ReadyLabel1=请核对安装位置和快捷方式。
ReadyLabel2a=点击“安装”继续，或点击“上一步”修改设置。
InstallingLabel=正在安装 SecureVault，请稍候。
FinishedHeadingLabel=SecureVault 安装完成
#ifdef CustomPath
FinishedLabel=SecureVault 已安装。请在安装目录中运行 SecureVault.exe，卸载时运行 unins000.exe。
#else
FinishedLabel=SecureVault 已安装。可以直接运行安装目录中的 SecureVault.exe。
#endif
FinishedLabelNoIcons=SecureVault 已安装。请从安装目录启动应用。

[Tasks]
#ifdef CustomPath
Name: "starticon"; Description: "添加到开始菜单"; GroupDescription: "快捷方式"; Flags: unchecked
Name: "desktopicon"; Description: "创建桌面快捷方式"; GroupDescription: "快捷方式"; Flags: unchecked
#else
Name: "starticon"; Description: "添加到开始菜单"; GroupDescription: "快捷方式"
Name: "desktopicon"; Description: "创建桌面快捷方式"; GroupDescription: "快捷方式"
#endif

[Files]
Source: "bin\SecureVault.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "bin\libsodium.dll"; DestDir: "{app}"; Flags: ignoreversion
Source: "bin\msvcp140.dll"; DestDir: "{app}"; Flags: ignoreversion
Source: "bin\vcruntime140.dll"; DestDir: "{app}"; Flags: ignoreversion
Source: "bin\vcruntime140_1.dll"; DestDir: "{app}"; Flags: ignoreversion
Source: "bin\libsodium-LICENSE.txt"; DestDir: "{app}"; Flags: ignoreversion
Source: "bin\使用说明.txt"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{userprograms}\SecureVault 文件保险箱"; Filename: "{app}\SecureVault.exe"; WorkingDir: "{app}"; Tasks: starticon
Name: "{userdesktop}\SecureVault 文件保险箱"; Filename: "{app}\SecureVault.exe"; WorkingDir: "{app}"; Tasks: desktopicon

[Run]
Filename: "{app}\SecureVault.exe"; Description: "启动 SecureVault 文件保险箱"; WorkingDir: "{app}"; Flags: nowait postinstall skipifsilent

[Code]
{ 新安装使用统一标识。升级时沿用同一产品已登记的标识，避免重复卸载项。 }
function InstallId(Param: String): String;
var
  Root, Name, Suffix: String;
  Keys: TArrayOfString;
  I: Integer;
begin
  Result := 'SecureVault.Desktop.x64';
  Root := 'Software\Microsoft\Windows\CurrentVersion\Uninstall';
  if RegKeyExists(HKCU, Root + '\' + Result + '_is1') then Exit;
  Suffix := 'Desktop.x64_is1';
  if RegGetSubkeyNames(HKCU, Root, Keys) then
    for I := 0 to GetArrayLength(Keys) - 1 do
      if (Pos('SecureVault.', Keys[I]) = 1) and
         (Copy(Keys[I], Length(Keys[I]) - Length(Suffix) + 1, Length(Suffix)) = Suffix) and
         RegQueryStringValue(HKCU, Root + '\' + Keys[I], 'DisplayName', Name) and
         (Pos('SecureVault 文件保险箱', Name) = 1) then begin
        Result := Copy(Keys[I], 1, Length(Keys[I]) - 4);
        Exit;
      end;
end;

{ 普通、静默及自定义安装均在最终写入前检查实际目录。 }
function PrepareToInstall(var NeedsRestart: Boolean): String;
var
  Dir, Parent: String;
begin
  Result := '';
  Dir := RemoveBackslashUnlessRoot(ExpandFileName(WizardDirValue));
  while Dir <> '' do begin
    if FileExists(AddBackslash(Dir) + 'vault.meta') then begin
      Result := '安装目录位于保险箱内。请返回并选择独立的程序目录。';
      Exit;
    end;
    Parent := ExtractFileDir(Dir);
    if Parent = Dir then Break;
    Dir := Parent;
  end;
end;

procedure InitializeWizard;
begin
  WizardForm.ReadyMemo.WordWrap := True;
  WizardForm.ReadyMemo.ScrollBars := ssVertical;
end;
