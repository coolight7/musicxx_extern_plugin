# 生成 musicxx 扩展 kit（界面描述层的 C++ 头与 JS 文件）与客户端专属块表
#
# 用法（在包目录下，需要 Dart SDK）：
#   pwsh -NoProfile -File tools/gen_ui_kit.ps1
#
# 说明：
# - 定义文件是本包的 `schema/musicxx-ui-kit.def.json`（`extends` 的是插件包里子模块
#   `src/third_party/cxx_pluginxx_ui` 的基础 kit：基础组件会被合并进来，同名组件以本包的为准）；
# - 客户端专属块的定义是本包的 `schema/musicxx-ui-blocks.def.json`（`musicxx.*` 这些块只属于本客户端）；
# - 实际生成在子模块的 `tools/gen_ui_kit.ps1`（与 agentxx 共用）：这里只给定义文件、目录、
#   前缀与命名空间；
# - 产物：
#     src/sdk/include/musicxx/plugin/api/musicxx_ui_kit.g.h    插件 SDK 的 C++ kit（命名空间 musicxx::ui::kit）
#     js/musicxx_ui_kit.js                                     随插件分发的 JS kit（全局 pluginxx.ui.kit）
#     docs/musicxx-ui-kit.md                                   生成出来的组件说明
#     src/sdk/include/musicxx/plugin/api/musicxx_ui_blocks.g.h 客户端专属块表（C++）
#     lib/src/gen/musicxx_ui_blocks.g.dart                     客户端专属块表（Dart）
#     docs/musicxx-ui-blocks.md                                生成出来的块与字段说明
#     test/fixtures/musicxx_ui_blocks.samples.json             样例（两端测试共用）
#   生成物要改就重跑本脚本并一起提交。
param(
    [string]$Root = (Split-Path -Parent $PSScriptRoot)
)

$ErrorActionPreference = 'Stop'

$libRoot = Join-Path $Root 'src/third_party/cxx_pluginxx_ui'
$libScript = Join-Path $libRoot 'tools/gen_ui_kit.ps1'
if (-not (Test-Path $libScript)) {
    throw "找不到 $libScript （子模块没初始化？跑一次 git submodule update --init --recursive）"
}

& $libScript `
    -LibRoot $libRoot `
    -KitDef (Join-Path $Root 'schema/musicxx-ui-kit.def.json') `
    -BlocksDef (Join-Path $Root 'schema/musicxx-ui-blocks.def.json') `
    -Prefix 'musicxx' `
    -Namespace 'musicxx::ui::kit' `
    -BlocksNamespace 'musicxx::ui::blocks' `
    -Targets 'cpp,js,dart' `
    -SdkDir (Join-Path $Root 'src/sdk/include/musicxx/plugin/api') `
    -JsDir (Join-Path $Root 'js') `
    -DocsDir (Join-Path $Root 'docs') `
    -DartDir (Join-Path $Root 'lib/src/gen') `
    -FixtureDir (Join-Path $Root 'test/fixtures') `
    -SourceNote 'schema/musicxx-ui-kit.def.json + schema/musicxx-ui-blocks.def.json'

Write-Output ''
Write-Output '提示：把 js/ 下的两个 kit 文件复制进要发布的 JS 插件目录（见 docs/plugin-ui.md）'
Write-Output '      pwsh -NoProfile -File tools/sync_ui_kit.ps1   # 一次同步到 plugins/ 下的示例插件'
