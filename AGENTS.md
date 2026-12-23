# SecureVault 开发说明

当用户要求完成本工程时，按根目录 PROMPT.md 执行完整任务。docs/Design.md 说明 v1 字段、错误码和验收约定。请保持公共接口与已经提供的测试场景兼容，允许为了可编译性修复工程文件和测试缺陷，避免削弱验收条件。

- 生产代码放在 src/ 和 include/sv/，测试逻辑放在 tests/。核心库不依赖交互菜单。构建目录为 out/，依赖使用 vcpkg。
- 正式模式使用 Windows、MSVC、C++17、libsodium。文档、关键注释和菜单用简体中文。测试输出可用 ASCII。
- 在独立临时目录制作演示保险箱。只篡改合成副本。不得接触用户真实保险箱、覆盖导出目标、记录密码或提交明文密钥。
- 启动检查可运行 .\Build.ps1 -ContractOnly，最终务必运行 .\Build.ps1 及新补的测试。不得将框架检查等同于完整业务测试。
- 工作结束更新 README.md 和 src/README.md 的状态描述，补齐 docs/DEMO.md 与 docs/REPORT.md，准确区分已测和未测内容。
