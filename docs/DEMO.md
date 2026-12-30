# SecureVault 演示指南

## 提交前检查

在工程根目录执行 `./tests/Check-Release.ps1`，核对随附文件、个人路径和常见密钥格式。提交前用 `git diff --cached --check` 检查暂存区，用 `git diff --cached --stat` 核对改动范围。

## 自定义路径复测

在未安装同名程序的测试账户中，用 PowerShell 7.4 或更高版本完成构建，运行以下命令。自定义测试把入口进程的临时目录指向普通文件，检查相对路径拒绝、含中文与空格的路径、安装向导、安装后启动和卸载。卸载测试单独提供可写临时目录。

```powershell
./Package-Custom.ps1 -Compiler (Get-Command ISCC.exe).Source
./tests/Installer.ps1 -Setup ../SecureVault-Custom-Setup-2.1.1-x64.exe -Custom
```

## 2.1 现场演示

用独立演示箱一次导入 demo 中的两个文件。选中文本，按 F2 输入「资料/项目/笔记.txt」。点「全部目录」查看层级，切换到文档分类，再点击左侧「全部文件」。按 Ctrl 多选两行，导出到新的空目录。运行完整性检查，创建备份并锁定。打开备份，恢复到新目录，打开恢复副本，修改主密码并重新登录。最后回到原箱验证原密码仍然有效。详细限制见 [2.1 使用与迁移](V2.md)。

## 一键复现

在工程根目录执行 `.\Build.ps1`。成功后可单独重复下列演示。每次创建随机目录，脚本用随机合成口令从标准输入驱动独立测试程序，结束后不保存口令。

```powershell
.\tests\Run-Demo.ps1 -Runner .\out\windows\Release\sv_scenarios.exe
.\tests\Large.ps1 -App .\out\windows\Release\sv_console.exe
```

图形版的界面回归由 `sv_gui.exe` 在正常 Windows 桌面自动点击按钮完成。运行测试时不要操作弹出的测试窗口。`sv_console.exe` 为原有大文件和控制台测试保留。

六个进程依次执行 seed（建箱、验证空箱、导入）、wrong（错密与锁定操作）、restore（正确重开、逐字节比较、哈希）、damage（损坏独立副本）、extra（冲突、边界和删除）、reopen（重启后核对幸存图片）。查看输出中的 `Synthetic artifacts` 路径。其中 `input` 和 `export` 可比较，`my_vault` 在最后阶段只剩图片，`copy-flip` 保留篡改演示副本。不要把自动演示箱用作手动登录样本。

## 2.1.1 补充复测

执行完整构建后，在工程根目录使用 PowerShell 7。下列三项为独立测试，不包含在 CTest 中。大文件测试要求至少 16 GiB 可用空间。安装测试仅在没有同名安装和快捷方式的账户运行，临时安装并卸载本次副本。旧版兼容测试需要另行解压保留的 1.0.1 发布包，将最后一行路径改为其实际位置。

```powershell
.\tests\Large.ps1 -App .\out\windows\Release\sv_console.exe -Over4GiB
$setup = if (Test-Path .\SecureVault-Setup-2.1.1-x64.exe) {'.\SecureVault-Setup-2.1.1-x64.exe'} else {'..\SecureVault-Setup-2.1.1-x64.exe'}
.\tests\Installer.ps1 -Setup $setup -Wizard
.\out\windows\Release\sv_gui.exe (Resolve-Path ..\legacy\SecureVault\bin\SecureVault.exe).Path --legacy
```

完整构建中的 `vault_layout` 将结果写入 `out/windows/layout-*/matrix.csv`，并为五个代表配置保存深浅色截图。安装向导测试另存六页截图及页面文字到 `out/svwiz*`，其中可能包含本机路径。使用已安装的 Inno Setup 7 编译器执行 `./tests/WizardFonts.ps1 -Compiler (Get-Command ISCC.exe).Source` 可另跑 11、14、18 磅三组安装流程。每组使用独立副本，保持系统分辨率和缩放不变。

## 现场操作

演示时可重点对比第 2 步和第 5 步。原箱文件能正常导出，副本中的文件也能列出，但正文被等长修改后无法导出。刷新列表只检查元数据和对象长度，导出才会逐帧验证正文。最后回到原箱，展示取消删除、确认删除和重启后的区别。

完整解压后，在工程根目录启动 PowerShell。以下命令会创建独立演示目录。请保留当前终端，只使用本次新建的样本。

```powershell
$exe = (Resolve-Path .\bin\SecureVault.exe).Path
New-Item -ItemType Directory -Path .\out -Force | Out-Null
$d = New-Item -ItemType Directory -Path (Join-Path .\out ("show-" + [guid]::NewGuid().ToString('N')))
Copy-Item .\demo\note.txt,.\demo\photo.png -Destination $d.FullName
Push-Location $d.FullName
New-Item -ItemType Directory export,failed | Out-Null
Write-Host "演示文件夹 $($d.FullName)"
& $exe
```

1. 在图形窗口点击“新建保险箱”，点击“选择位置”，选中刚才创建的演示文件夹。名称填 `my_vault`，输入两次临时主密码，点击“创建并解锁”。查看空列表，再点击“导入文件”分别选中演示文件夹里的 `note.txt` 和 `photo.png`。列表应显示 159 和 68 字节。搜索 `photo` 验证筛选，清空搜索框后关窗退出。
2. 再执行 `& $exe`，用“打开保险箱”选择 `my_vault`。先输入错误密码，点击“解锁保险箱”，应停留在锁定页。输入正确口令重试。先单击文件行，再点击“导出”，选择演示文件夹下的 `export`，保留默认名称。对另一文件重复操作。再次尝试同一目标应拒绝。关窗退出。
3. 运行下面的比较命令。每对 SHA-256 相同，`fc.exe /b` 显示没有差异。可另用图片查看器打开导出的 PNG。

```powershell
foreach ($name in 'note.txt','photo.png') {
    Get-FileHash $name,"export\$name" -Algorithm SHA256 | Format-List Path,Hash
    fc.exe /b $name "export\$name"
    if ($LASTEXITCODE -ne 0) { throw 'Mismatch' }
}
```

4. 确认已关箱。在本轮新目录复制保险箱。两个样本都只有一个正文帧，文本对象长 1104 + 159 + 17 = 1280 字节，图片对象长 1189 字节。以下命令按长度定位副本中的文本对象，两个对象通过长度区分。只对演示小文件使用整文件读写。

```powershell
if ((Get-Location).Path -ne $d.FullName -or (Test-Path .\copy)) { throw 'Expected fresh demo directory' }
Copy-Item .\my_vault .\copy -Recurse
$obj = @(Get-ChildItem .\copy\objects -File -Filter *.svf | Where-Object Length -eq 1280)
if ($obj.Count -ne 1) { throw 'Unexpected sample' }
$obj[0].Name
$bytes = [IO.File]::ReadAllBytes($obj[0].FullName)
$bytes[1087] = $bytes[1087] -bxor 1
[IO.File]::WriteAllBytes($obj[0].FullName,$bytes)
& $exe
```

5. 用正确密码打开 `copy`。列表仍能读出名称。尝试导出文本到 `failed\note.txt`，应提示帧损坏或认证失败。退出后执行 `Get-ChildItem .\failed -Force`，应没有目标和临时文件。自动验收还会分别截断、删去 FINAL、追加垃圾、损坏首帧、修改保险箱头。
6. 执行 `& $exe`，打开原演示箱 `my_vault`，将文本导出为 `verified.txt` 验证原箱完好。选中文本后点击“删除”，选择“取消”，列表应仍有两项。点击“锁定保险箱”，重新选择原演示箱并输入正确密码后再选文本，点击“删除”并选择“确认删除”。退出重启，仅图片仍在且可导出到 `second.png`。退出后执行 `Pop-Location`。

建议截图保留导入列表和磁盘随机名、错误口令提示、哈希比对、损坏拒绝与空输出目录、删除取消和重启结果。不要记录密码或拍摄敏感内容。
