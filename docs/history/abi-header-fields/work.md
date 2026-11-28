# 实施记录

## 进度

- [x] `cxx_pluginxx/api/abi.h`：`#pragma pack(push, 8)` 移到 `extern "C"` 之上（`pop` 移到块之后）；
  核心 vtable 加 `struct_size` + `version`（成员顺序不变），加 `PLUGINXX_HOST_VTABLE_VERSION` /
  `_MIN_VERSION` / `_BASELINE_SIZE`、`pluginxx_host_vtable_usable` 与三个访问入口
  （`pluginxx_host_alloc` / `pluginxx_host_free` / `pluginxx_host_query_interface`），
  并加编译期偏移自检（0 / 4 / 8，C++ 用 `static_assert`，C11 用 `_Static_assert`）；
  不透明句柄的规则补在 `PluginxxOperatorHandle` 前向声明上方。
- [x] `api/{kinds,net,tables,ui}.h`、SDK 的 `plugin_api.h`、Dart C ABI 头：pack 位置同上调整（布局不变）。
- [x] `api/iface_meta.h`：补 `PluginxxKindIface` / `PluginxxNetIface` / `PluginxxUiIface` /
  `PluginxxHostVtable` 四张的 `IfaceMeta` 特化（含基线范围 `static_assert`）。
- [x] `kit/kit.h`：9 处 `host->vtable->*` 改成 `pluginxx_host_*`（`from` / `strdup` / `free` /
  三个 `queryInterface` 重载 / `PluginIfaceCore::query` / `logToHost` / `logCreateFailure`）。
- [x] `sdk/plugin_api.h` 的 `plugin_kit.h`：删掉与框架重复的 UI / Kind 特化（同类型重定义会编译失败），
  保留 `static_assert`；`hostStringFree` 改走 `pluginxx_host_free`。
- [x] `src/host/musicxx_host_tables.cpp`：`g_hostVtable` 初始化补表头两字段。
- [x] `src/tests/test_pluginxx.cpp`：`testIfaceMeta` 覆盖 kind / net / ui / 核心表；新增
  `testHostVtableHeader`（偏移、表头不可用时不分配/不查表、可用时原样转发）。
- [x] 文档：`AGENTS.md`「接口表的四件」段、`docs/plugin-native-api.md` §4.1、
  `docs/version-history.md` 未发布行、`cxx_pluginxx/CHANGELOG.md` 新增「未发布」段。

## 与计划不一致的点

- 计划里只写"插件侧改走访问入口"，实际在 `abi.h` 里额外加了**编译期偏移自检**：布局写错时
  在编译阶段就报错，比运行期崩溃好定位，成本是三行 `static_assert`。
- `musicxx_host_ui.cpp` / `js/js_engine.cpp` 里还有 `host->vtable->free` / `->query_interface`：
  那是主程序自己那张表（基线成员恒可用），行为不变，本次不改，避免扩大改动面。

## 验证

- `pwsh -NoProfile -File tools/build_native.ps1 -RunTests`（Windows / Release）：**通过**
  - `musicxx_pluginxx_test`：`checks=381 failed=0`（含新增的接口表元信息与核心表表头用例）；
  - `musicxx_extern_plugin_test`：`checks=548 failed=0`；
  - 示例插件（native / multi / fail / bad_entry / ftp / js 等）全部重编并加载通过；
  - `src/api_abi_check.c`（C17 纯 C 编译校验）重编通过，新增的核心表偏移断言成立。
- 中途一次 `MSB4166`（MSBuild 子节点退出）是上一次构建被取消留下的进程造成的，清掉
  `MSBuild` / `cl` / `link` 后重跑正常；编译错误为 0。
- 行尾与编码：改过的文件 `git ls-files --eol` 均为 `i/lf w/lf`。

## 未验证

- Linux / macOS / iOS / Android 原生库；32 位目标（断言只固定表头偏移 0 / 4 / 8，32 位也成立，但未实机构建）。
- Dart 侧 C ABI 与 `bindings_generated.dart` 无需重生成（布局未变），未跑 ffigen；未跑包内 Dart 测试。
- 复用 `cxx_pluginxx` 的其它主程序：各自那份 `g_hostVtable` 要补同样两个字段，本次未改。
