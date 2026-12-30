# SecureVault

**Windows 本地文件保险箱**，用一个主密码保护文件名和文件内容。解锁后可以像使用文件管理器一样整理目录、搜索文件、批量导入和导出。

**Windows 10 / 11 · x64**　[最新版本 v2.1.1](https://github.com/Qauter-User1120/SecureVault/releases/latest) · [快速上手](#快速上手) · [使用与迁移](docs/V2.md) · [安全说明](SECURITY.md)

## 下载

| 版本 | 适合场景 | 下载 v2.1.1 |
| --- | --- | --- |
| 标准安装版 | 日常使用，可从 Windows 设置中卸载 | [下载安装程序](https://github.com/Qauter-User1120/SecureVault/releases/download/v2.1.1/SecureVault-Setup-2.1.1-x64.exe) |
| 自定义安装版 | 需要先选安装路径，或默认临时目录提示“错误 5：拒绝访问” | [下载自定义安装程序](https://github.com/Qauter-User1120/SecureVault/releases/download/v2.1.1/SecureVault-Custom-Setup-2.1.1-x64.exe) |
| 免安装版 | 完整解压后直接运行 `SecureVault.exe`，保留同目录的 DLL | [下载 ZIP](https://github.com/Qauter-User1120/SecureVault/releases/download/v2.1.1/SecureVault-Portable-2.1.1-x64.zip) |

安装包尚未签名。下载后可用 PowerShell 的 `Get-FileHash` 与 [SHA-256 校验清单](https://github.com/Qauter-User1120/SecureVault/releases/download/v2.1.1/SHA256SUMS.txt) 核对。自定义版默认不创建快捷方式，也不登记到 Windows 的“已安装的应用”，卸载时请运行安装目录中的 `unins000.exe`。

## 界面预览

![文件管理界面，左侧按类型筛选，右侧可搜索目录中的文件并批量导出](docs/screenshots/batch.png)

| 新建保险箱 | 深色模式 |
| :---: | :---: |
| ![选择存放位置、设置名称和主密码](docs/screenshots/new.png) | ![深色主题下的保险箱解锁界面](docs/screenshots/dark-home.png) |

[搜索与筛选](docs/screenshots/filtered.png) · [文件详情](docs/screenshots/detail.png) · [修改主密码](docs/screenshots/password.png) · [更多截图](docs/screenshots)

## 主要功能

- **本地加密**　使用 libsodium 的 Argon2id 派生密钥，分块加密文件内容。锁定后再次访问需要输入主密码，可设置闲置自动锁定。
- **整理与查找**　按目录、文件类型和关键词组合筛选，按名称或大小排序。双击可查看完整路径和精确字节数。
- **批量处理**　拖放导入多个文件，按住 Ctrl 或 Shift 多选后导出或删除。导出不会覆盖已有文件，长任务支持查看进度和取消。
- **完整性检查**　逐个验证加密文件并报告异常，无需先导出明文。仅刷新列表无法确认所有文件内容完好。
- **加密备份与恢复**　创建经过验证的加密副本，恢复到新目录。修改主密码后，旧备份仍需使用原密码打开。

## 快速上手

1. 打开 **新建保险箱**，选择一个可写的父目录，填写保险箱名称并输入两次主密码。请将保险箱与程序安装目录分开。
2. 点击 **创建并解锁**，将文件拖入窗口。首次使用建议先用 [示例文件](demo) 试一次导入和导出。
3. 按 `Ctrl+F` 搜索，按 `F2` 重命名或移动，按 `Ctrl+A` 全选当前结果。导出时选择保险箱以外的目录。
4. 离开前点击 **锁定保险箱**。下次打开时，选择包含 `vault.meta` 和 `objects` 的目录。

> [!IMPORTANT]
> **忘记主密码无法恢复数据。** 导入会保留原文件，锁定不会删除已导出的明文。请保留独立备份。本项目未经独立安全审计，建议仅使用非敏感副本。

**从 1.x 升级**　先退出程序并复制完整保险箱，用新版打开副本，运行 **完整性检查**，再抽查导出结果。使用分层目录后，请勿再用旧版写入该保险箱。详见[升级与恢复指南](docs/V2.md)。

## 开发与测试

使用 C++17、MSVC、CMake 和 vcpkg 构建。已克隆仓库的用户也可以直接运行 [bin/SecureVault.exe](bin/SecureVault.exe)，请保留整个 `bin` 目录。

<details>
<summary>展开查看构建、测试与打包步骤</summary>

安装 Git 和 Visual Studio 2022，选择“使用 C++ 的桌面开发”，包含 MSVC v143、Windows SDK、CMake 工具和 vcpkg。推荐 PowerShell 7 和 CMake 3.24 或更高版本。首次构建需要联网或已有依赖缓存。

在仓库根目录执行以下命令。

```powershell
# 构建 Windows x64 Release 并运行九组 CTest
.\Build.ps1

# 运行刚编译的程序
.\out\windows\Release\SecureVault.exe
```

- **测试环境**　需使用可交互的 Windows 桌面。测试会自动操作窗口，并等待一分钟验证闲置锁定。请勿干预测试窗口。`-ContractOnly` 仅检查格式和接口。
- **本地安装**　可选运行 `.\Install.ps1`，把编译结果安装到当前用户的版本子目录并创建桌面快捷方式。
- **发布校验**　运行 `.\tests\Check-Release.ps1` 核对 [bin 文件清单](docs/bin-sha256.txt) 并检查常见敏感文件。此清单与下载区的安装包校验清单用途不同。
- **打包**　使用 Inno Setup 7 编译 [Setup.iss](Setup.iss)，或运行 [Package-Custom.ps1](Package-Custom.ps1) 制作自定义版。两者均从 `bin/` 取文件，打包前请核对版本。

找不到 vcpkg 时，请将 `VCPKG_ROOT` 指向含 `scripts\buildsystems\vcpkg.cmake` 的目录。构建产物和测试样本位于 `out/`。

</details>

[源码导读](src/README.md) · [公共接口](include/sv) · [文件格式](docs/Design.md) · [测试指南](docs/DEMO.md) · [测试报告](docs/REPORT.md) · [显示适配记录](docs/display-matrix.csv)
