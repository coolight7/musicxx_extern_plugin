# 方案：接口表表头统一（核心 vtable 加表头 + 框架侧 IfaceMeta 补全）

## 背景

插件侧能看到的跨边界表分两类：核心 vtable（`PluginxxHostVtable`，经 `PluginxxHost.vtable`
交给插件）与查询式接口表（`query_interface` 按 IID 返回）。接口表早已是"四件套"
（IID + `X_VERSION` + `X_MIN_VERSION` + `X_BASELINE_SIZE` + `version` / `struct_size` 字段），
核心 vtable 却只有三个裸函数指针：

- 表尾追加成员时，新插件对老主程序会越过表尾读到相邻内存（几乎非 NULL），只判空挡不住；
- 插件侧 `kit.h` 有十来处直接 `host->vtable->alloc / free / query_interface`，没有统一的判定入口。

另外两处不一致：

- `IfaceMeta<>` 特化不全：`PluginxxUiIface` / `PluginxxKindIface` 的特化写在 musicxx 的
  `plugin_kit.h`（app 侧），`PluginxxNetIface` 任何地方都没有。不经 app 头的路径（框架测试、
  别的主程序）判定会退化成默认值（`min_version = 1`、基线 = 整表长度）。
- `#pragma pack(push, 8)` 写在 `extern "C" {` 里面，容易读成"进块才生效"。

## 方案

1. **核心 vtable 加表头**：`uint32_t struct_size; int32_t version;` 放在最前，三个成员顺序不动。
   新增 `PLUGINXX_HOST_VTABLE_VERSION` / `_MIN_VERSION` / `_BASELINE_SIZE`，与其它表同一套规矩。
2. **插件侧统一访问入口**：`abi.h` 提供 C 内联 `pluginxx_host_vtable_usable` /
   `pluginxx_host_alloc` / `pluginxx_host_free` / `pluginxx_host_query_interface`；
   `kit.h` 与 `plugin_kit.h` 里所有 `host->vtable->*` 访问改成走它们。
3. **框架侧补 `IfaceMeta` 特化**：`PluginxxKindIface` / `PluginxxNetIface` / `PluginxxUiIface` /
   `PluginxxHostVtable` 四张的特化移进 `api/iface_meta.h`；app 侧只留 `static_assert`。
4. **`#pragma pack` 移到 `extern "C"` 之上**（include 之后），全部 `api/*.h`、SDK 头与
   Dart C ABI 头统一。
5. **测试**：`testIfaceMeta` 覆盖 kind / net / ui / 核心 vtable；新增核心 vtable 表头用例
   （表头不可用时不分配、不查表；偏移固定为 0 / 4 / 8）。

## 边界

- 不改：接口表 IID、成员签名、`PluginxxHost`（`{vtable, opaque}` 保持冻结）、Dart C ABI（v7）、
  插件 ABI 代次（本次框架刚重构，同代内破坏性修改，不抬 10）。
- 已建二进制插件必须重编（vtable 布局变了）；当前只有本仓库示例插件，随构建脚本一起重编。

## 验证

- 原生测试：`tools/build_native.ps1 -RunTests`（`musicxx_pluginxx_test` 与
  `musicxx_extern_plugin_test` 全绿）。
- 示例插件全部重编通过（`tools/build_examples.ps1`）。
- 文档：`docs/plugin-native-api.md`、包 `AGENTS.md`、`version-history.md`、
  `cxx_pluginxx/CHANGELOG.md`。
