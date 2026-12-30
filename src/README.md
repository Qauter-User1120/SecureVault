# 源码阅读路线

## 自定义安装入口

`CustomSetup.cs` 使用 .NET Framework 和 Windows 窗体，在启动 Inno Setup 前校验路径。先在当前用户的本地应用数据目录创建独立工作目录，失败时再尝试所选目录已存在的上级目录。仅设置子进程的 TEMP 和 TMP。内层程序由 `Package-Custom.ps1` 使用 Inno Setup 7 和系统 C# 编译器打包，保留应用版本 2.1.2。

## 2.1.2 窗口适配

`layout.hpp` 计算工作区、标题栏与边框占用，主窗口和 `dialog_skin.hpp` 共用尺寸限制。应用使用系统 DPI，启动时以主屏为准。测试程序 `tests/layout.cpp` 以指定工作区和 DPI 创建离屏窗口，检查子控件位置、文字尺寸及绘制结果。

## 2.1 视图与主题

gui.cpp 负责窗口布局、焦点、消息和任务调度。views.hpp 绘制解锁、新建、文件列表和侧栏，painting.hpp 封装画布和矢量插画。actions.hpp 负责弹出菜单、快捷键和批量操作，dialog_skin.hpp 与 app.rc 负责输入框、确认框、详情及检查结果。桌面测试检查分类、排序和主题，独立窗口测试另行覆盖长文件名、搜索及详情。

## 2.0.1 复测

tests/desktop.cpp 与正式程序共用窗口、菜单和资源，独立的用户设置路径用于隔离测试。tests/gui.cpp 驱动独立 EXE 并可选验证旧版迁移。tests/edges.cpp 用子进程中途退出检查临时写入清理。tests/Installer.ps1 覆盖安装和卸载。测试范围与限制见[测试报告](../docs/REPORT.md)。

## 2.0 扩展

gui.cpp 的 Window 包含 actions.hpp 中的菜单、批处理和拖放操作。desktop.hpp 管理输入对话框、分类、主题及偏好。Vault::scan 按对象收集诊断，list 仍严格检查。import_many 预检名称，relocate 逐帧重写，change_password 更新封装后锁定，backup 用经过校验的新目录完成备份和恢复。tests/v2.cpp 测试这些路径。新增格式见 [2.0 说明](../docs/V2.md)。

## 从界面操作追到核心库

| 界面操作 | 核心调用 | 重点 |
|---|---|---|
| 新建、打开、锁定 | `create`、`unlock`、`lock` | 新建和打开先释放旧会话，失败时保持锁定 |
| 搜索、刷新 | `Window::filter`、`Vault::list` | 搜索只筛选内存中的条目，刷新以 scan 遍历磁盘对象 |
| 导入 | `import_file → list → output` | 先检查重名，再向临时文件写入加密元数据、正文和结束帧 |
| 导出 | `export_file → inspect → output` | 校验目标路径，再验证元数据、长度、正文和结束帧，成功后提交 |
| 删除 | `erase → inspect` | 校验元数据和长度，确认后通过同一文件句柄删除，不读取正文 |

正式入口为 [main.cpp](main.cpp)，控制台测试入口为 [console_main.cpp](../tests/console_main.cpp)。两者共用 `vault_core`，构建关系见 [CMakeLists.txt](../CMakeLists.txt)。

## 建议阅读顺序

正式程序是 Windows 桌面应用。先读 [main.cpp](main.cpp) 的 wWinMain，再读 [gui.cpp](gui.cpp) 的 Window。layout 控制页面切换，action 处理按钮，start 和 finish 串行执行后台任务并回到界面线程更新结果。filter 用列表行映射原始 Entry，操作时仍使用稳定 ID。

1. [painting.hpp](painting.hpp) 绘制保险箱插画、按钮和文件列表。[file_dialog.cpp](file_dialog.cpp) 打开原生选择窗口。GUI 不解析控制台输入。[console.cpp](console.cpp) 仅编入 sv_console 供原有测试使用。界面测试见 [tests/gui.cpp](../tests/gui.cpp)。
2. 读 [vault.cpp](vault.cpp) 的 create、unlock、lock。候选 Impl 成功后才交给 unique_ptr。list、export_file、erase 共用 inspect，导入先做完整列表检查。
3. 对照 [format.hpp](../include/sv/format.hpp) 和 [codec.cpp](codec.cpp) 看字节偏移、整数编码、元数据补零与安全名称。
4. 在 [crypto.cpp](crypto.cpp) 区分 envelope 的口令派生和 Stream 的逐帧加解密。[internal.hpp](internal.hpp) 声明私有组件，Secret 在析构时清零，output 统一处理临时文件。
5. [storage.cpp](storage.cpp) 封装 Windows 宽字符句柄、路径检查、精确读写和不覆盖提交。最后看 [scenarios.cpp](../tests/scenarios.cpp) 的 restore、damage，对照成功与失败时的文件变化。
