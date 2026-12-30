# SecureVault 2.1.1 · 有主密码的文件保险箱

**从 1.x 升级**　先复制一份已锁定的完整保险箱，使用 2.1 打开副本，运行「工具与设置 → 完整性检查」。根目录文件继续使用旧格式，含多层目录的文件需要 2.0 或更高版本。不要用旧程序写入已升级的保险箱。详见 [2.1 使用与迁移](docs/V2.md)。

![文件管理](docs/screenshots/batch.png)

**2.1.1 显示适配**　安装确认页支持长路径换行。主窗口和弹窗按桌面工作区及系统 DPI 调整大小，详见[实测报告](docs/REPORT.md)和[向导逐页记录](docs/wizard-pages.csv)。

**2.1 界面更新**　打开和新建页、分类侧栏、文件表格、操作菜单及弹窗共用主题。右上角切换深浅色。左侧直达完整性检查和加密备份。双击文件查看完整名称、目录和精确字节数，内容不会自动导出。

Windows x64 本地课程项目，使用 C++17、MSVC 和 libsodium。可创建、解锁、列出、导入、导出、确认删除与锁定。文件名和内容都加密，正文按 64 KiB 处理。仅使用非敏感副本练习。忘记密码无法恢复，导入保留原件，锁定不会删除导出明文。

## 使用与安全

从 GitHub 克隆后，可以直接使用 `bin/`，也可以自行构建。安装程序和压缩包是本地打包产物，不随源码提交。仓库中的 [程序文件校验清单](docs/bin-sha256.txt) 记录了七个文件的 SHA-256。核对方法与适用范围见[安全检查](SECURITY.md)。

## 直接运行课程设计

**自定义安装**　如果提示无法创建 Temp 下的目录或拒绝访问，使用 `SecureVault-Custom-Setup-2.1.1-x64.exe`。先输入完整路径或点击“浏览”，核对文本框中的最终目录，再点“继续安装”。建议使用自己可写的专用文件夹。开始菜单和桌面快捷方式默认不勾选。运行安装目录中的 `SecureVault.exe` 打开，退出后运行 `unins000.exe` 卸载。此版本不登记到 Windows 的已安装应用列表。也可以直接解压并使用 bin 目录。

**安装版**　完整解压后，在 Windows 10 或 11 x64 上运行提交包根目录的 `SecureVault-Setup-2.1.1-x64.exe`。安装向导默认安装到当前用户目录，可选桌面快捷方式。退出程序后可通过 Windows 设置中的“已安装的应用”卸载。安装包未签名，可能出现未知发布者提示。请将个人保险箱保存在安装目录和工程目录之外。

**免安装版**

完整解压后，在 Windows x64 上双击 [bin/SecureVault.exe](bin/SecureVault.exe)。请保留同目录的全部 DLL。运行预编译版无需安装开发工具。建议将保险箱建在项目之外的可写目录，使用 [demo](demo) 中的文本和图片演示导入与导出。

查看 [课程报告](docs/REPORT.md)、[界面截图](docs/screenshots) 和 [演示指南](docs/DEMO.md)。如需从源码编译并复测，请按下文操作。

提交包中的 `SHA256SUMS.txt` 列出其余文件的 SHA-256 值。在解压目录中可用 PowerShell 运行 `Get-FileHash .\SecureVault-Setup-2.1.1-x64.exe` 核对安装包。使用 Inno Setup 7 编译 [Setup.iss](Setup.iss) 时，脚本从 `bin/` 取文件并将安装包输出到工程上一级目录。

提交包和 Git 仓库的内容略有区别。仓库保留 `bin/` 和安装脚本，安装 EXE 与校验清单随课程设计压缩包分发。1.0.1 版的 `bin/libsodium.dll` 仅保留调试文件名 `libsodium.pdb`。重新构建时，vcpkg 可能还原带本机路径的依赖，发布前请核对 `bin/` 中的交付文件。

## 已实现功能与项目结构

图形版支持多选、拖放、虚拟目录、分类、排序、统计、进度与取消。工具菜单提供改密、验证、备份、恢复、深色模式和闲置锁定。

| 操作 | 实际行为 | 相关测试 |
|---|---|---|
| 新建与重开 | 两次输入主密码，新建成功后自动解锁。拒绝空密码、已有目录和重复占用。重启后须重新认证 | `vault_gui`、`vault_restart_and_failures` |
| 导入 | 保留原件，拒绝仅大小写不同的重名文件。支持中文和空格文件名、空文件、图片及其他二进制文件 | `vault_menu`、`vault_large` |
| 浏览与查找 | 显示名称、目录和可读大小。搜索筛选当前列表，刷新重新读取磁盘 | `vault_gui` |
| 导出 | 按选中项的 ID 取回文件，逐块验证后提交。拒绝覆盖已有目标或将明文写入保险箱 | `vault_edges`、`vault_restart_and_failures` |
| 删除与锁定 | 删除默认取消，确认后只移除箱内对象。锁定释放会话，再次访问须解锁 | `vault_gui`、`vault_restart_and_failures` |

**列表可见不代表正文完整。** 刷新会验证元数据和对象长度。若正文发生等长改动，文件仍可能出现在列表中，导出或完整性检查时会报告认证失败。详见[损坏副本演示](docs/DEMO.md#现场操作)。

### 目录导航

| 位置 | 用途 |
|---|---|
| [include/sv](include/sv) | `Vault` 公共接口、错误码和 v1 文件格式常量 |
| [src](src/README.md) | Windows 图形界面、控制台菜单、会话管理、编解码、加密与磁盘读写 |
| [tests](tests) | 格式检查、跨进程场景、边界条件、控制台、大文件和图形界面及 2.0 回归、桌面功能和多分辨率布局共九组测试 |
| [demo](demo) 与 [docs](docs) | 演示文本与图片、操作步骤、设计说明、课程报告和截图 |
| [Build.ps1](Build.ps1) 与 [Install.ps1](Install.ps1) | 前者编译并运行测试，后者安装图形版并创建快捷方式 |
| `out/` | 构建后生成，不随提交包分发。重新编译的程序位于 `out/windows/Release/` |

## 从源码构建、测试与安装

1. 在 Visual Studio Installer 中为 VS 2022 安装“使用 C++ 的桌面开发”、MSVC v143、Windows SDK、C++ CMake 工具和 vcpkg。另装 Git。推荐 PowerShell 7、CMake 3.24 以上，工程最低为 3.21。
2. 用 VS 的“文件 → 打开 → 文件夹”选择含 `CMakeLists.txt` 的 **SecureVault** 文件夹。在“视图 → 终端”打开 PowerShell，确认当前目录能看到 `Build.ps1`。首次安装依赖需联网或已有 vcpkg 缓存。
3. 执行下面的命令。脚本查找 VS、CMake 和 vcpkg，仅临时调整环境，配置 x64 Release、编译并运行 CTest。第一次可能需要几分钟。

```powershell
.\Build.ps1
.\Install.ps1
```

安装脚本将图形版和依赖校验后放在当前用户的 `%LOCALAPPDATA%\Programs\SecureVault` 版本子目录，并创建桌面快捷方式。不需要管理员权限，不改动已有保险箱。重新构建后请再次运行 `Install.ps1` 更新快捷方式。

构建脚本默认将 vcpkg 工具下载目录设为 `%LOCALAPPDATA%\SecureVaultBuild\downloads`，已有 `VCPKG_DOWNLOADS` 配置时沿用原值。测试样本保存在工程的 `out` 目录。

可在 VS 中直接打开生成的 `out\windows\SecureVault.sln`，选择 Release / x64，以 SecureVault 为启动项目，按 Ctrl+F5。运行时保留同目录的 `libsodium.dll`，其他电脑需要 Microsoft Visual C++ 2015–2022 x64 运行库。源码、依赖清单和样例均在工程内，生成物位于 `out`。

`vault_layout` 通过模拟工作区与 DPI 检查主程序深浅色界面，结果见 [布局测试记录](docs/display-matrix.csv)。`vault_desktop` 会按真实时间等待一分钟，等待时请勿操作测试窗口。额外的超大文件、安装和旧版迁移测试见 [复测指南](docs/DEMO.md)。

## 图形界面

[解锁](docs/screenshots/home.png) · [新建](docs/screenshots/new.png) · [深色模式](docs/screenshots/dark.png) · [文件详情](docs/screenshots/detail.png) · [修改主密码](docs/screenshots/password.png)

运行随包提供的 `bin/SecureVault.exe`，或双击安装后生成的桌面快捷方式，无需打开控制台。已有 v1 保险箱可直接使用。

- **新建保险箱**　点击“新建保险箱”标签，点击“选择位置”选父目录。输入新名称和两次主密码，点击“创建并解锁”。请勿提前创建同名文件夹。
- **打开保险箱**　选中包含 `vault.meta` 和 `objects` 的文件夹，输入主密码，点击“解锁保险箱”。
- **导入与查找**　点击“导入文件”可选择多个文件，原件不变。列表显示名称、目录和大小。输入关键词可过滤列表，清空搜索框恢复当前分类和目录下的文件。Ctrl+F 聚焦搜索，在列表中按 Ctrl+A 选择当前结果。刷新会重新读取对象元数据。
- **导出与删除**　用 Ctrl 或 Shift 多选，或单击选中一行，再点“导出”选择明文保存位置，不能覆盖已有文件。点击“删除”需要二次确认，默认选择“否”。删除保险箱中的对象不会删除原始文件。
- **锁定与退出**　点击左下角“锁定保险箱”清空本次会话，关闭窗口即可退出。后台文件操作完成前请等待提示。锁定不会移除已经导出的明文。

原命令行交互保留在独立的 `sv_console.exe` 测试程序中，日常只需启动 `SecureVault.exe`。

## 排查

- 在桌面或其他磁盘创建时提示低完整性或拒绝访问，请关闭工程目录中直接运行的版本，从桌面快捷方式启动安装版。工程目录可能带有低完整性标记，导致程序无法在普通目录写入。若安装版仍报 Windows 错误 5，请选择当前账户有写权限的普通本地文件夹。

- 找不到 vcpkg 时设置 `$env:VCPKG_ROOT` 为包含 `scripts\buildsystems\vcpkg.cmake` 的安装目录，再运行脚本。清单固定版本基线，禁止手动替换为未知 DLL。
- VS 自动配置若先报工具链错误，先运行脚本再打开生成的解决方案。若切换生成器或 CMake 缓存异常，脚本在 3.24+ 使用 `--fresh` 重配。编译时使用独立临时目录，CTest 样本保存在 `out/tmp` 或 `out/windows`。遇到旧工具的路径问题可在短英文路径重新解压源码。
- `vault_edges` 需要允许在测试目录创建 NTFS 目录联接，`vault_gui`、`vault_layout`、`vault_desktop` 和 `vault_menu` 需要本地 Windows 控制台和正常交互桌面。自动测试会短暂弹出文件夹及文件窗口，请等待它们自动关闭。受限沙箱可能拒绝它们。`-ContractOnly` 仅检查格式和接口。
- 提示占用时先关闭另一个实例。口令错误或头损坏时检查输入和备份。不要手工改名或移除对象。不要在保险箱内保存明文。测试保留随机目录和大文件样本，每轮大文件测试约占 192 MiB。

[演示与复测](docs/DEMO.md) · [课程报告](docs/REPORT.md) · [格式规范](docs/Design.md) · [源码阅读路线](src/README.md)
