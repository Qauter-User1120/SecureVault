# 源码阅读路线

## 从界面操作追到核心库

| 界面操作 | 核心调用 | 重点 |
|---|---|---|
| 新建、打开、锁定 | `create`、`unlock`、`lock` | 新建和打开先释放旧会话，失败时保持锁定 |
| 搜索、刷新 | `Window::filter`、`Vault::list` | 搜索只筛选内存中的条目，刷新遍历磁盘对象 |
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


