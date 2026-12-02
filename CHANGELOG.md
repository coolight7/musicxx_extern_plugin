# 变更记录（框架 / SDK / 插件框架库）

这个文件只记**会影响插件开发者与接入方**的改动：协议、ABI、行为约定、破坏性变更。
细节说明在各篇插件开发文档里（`docs/`），这里给"从哪一版开始不一样了"。

版本按插件框架版本号（格式 `<年>.<月日>.<小版本号>`，见 `lib/src/version.dart`、
`src/include/musicxx_extern_plugin_api.h` 与 `docs/version-history.md`）与 git commit 记。

### 重构
- 插件框架和接口都大幅重构，大幅简化概念、文档、开发难度，根据`musicxx_extern_plugin/2f701b7` 及之前版本编写的插件都需要重写