# 任务：接口表表头统一（核心 vtable 加表头 + 框架侧 IfaceMeta 补全）

## 目标

把"每张跨边界的表都自述版本与长度"这条规则补到核心 vtable，并把散落的判定信息收拢：

- `PluginxxHostVtable` 最前加 `struct_size` + `version`，插件侧统一经 `pluginxx_host_*` 访问；
- `pluginxx::IfaceMeta` 特化跟着表走（通用表在框架头，专用表在主程序 SDK 头）；
- `#pragma pack(push, 8)` 移到 `extern "C"` 之外，作用范围肉眼可见。

## 范围

改：`cxx_pluginxx` 的 `api/abi.h`、`api/iface_meta.h`、`api/{kinds,net,tables,ui}.h`、
`kit/kit.h`；本包 `plugin_api.h`、`plugin_kit.h`、`src/include/musicxx_extern_plugin_api.h`、
`src/host/musicxx_host_tables.cpp`、`src/tests/test_pluginxx.cpp`、文档与 `CHANGELOG`。

不改：接口表 IID / 成员签名、`PluginxxHost` 结构、Dart C ABI（v7）、插件 ABI 代次
（同代内破坏性修改，不抬 10）。

## 状态

已完成（2026-11-28）：代码、生成无关文档、原生测试同步；旧插件二进制需重编。

## 关键决策

- **核心 vtable 只加表头，不新增成员**：新能力仍走 `query_interface` 查新表，vtable 保持"冻结的基线"。
- **不改成 `void*` 句柄**：不完整类型能吃到的编译错误（`sizeof` / 解引用 / 混用）比 `void*` 多。
- **安装规则不拆**（插件 SDK 仍安装整个 `include/`）：留待后续单独处理。
