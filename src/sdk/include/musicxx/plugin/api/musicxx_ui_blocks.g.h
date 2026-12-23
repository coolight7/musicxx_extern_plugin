// 本文件由 tools/gen_ui.dart 生成，请勿手工修改。
// 定义来源：schema/ui.def.json + 客户端块定义（schema/musicxx-ui-kit.def.json + schema/musicxx-ui-blocks.def.json）

#pragma once

// 客户端专属块与追加的枚举取值：组件名、降级规则、展开字段、纯文本配方。
// 字段解析与回写按下面的字段表完成（见 pluginxx/ui/client.h）。

#include <pluginxx/ui/client.h>

#include <cstddef>
#include <string>
#include <string_view>
#include <utility>

namespace musicxx {
namespace ui {
namespace blocks {

/// 客户端命名空间（能力名 / 变量名 / 块名前缀）
inline constexpr std::string_view kClientNamespace = "musicxx";

/// 字段声明（解析与回写按它来）
inline constexpr pluginxx::ui::ClientFieldMeta kClientFields[] = {
    // musicxx.DirListView
    {"path", "text", "", ""},
    {"items", "listItems", "", ""},
    {"multi", "bool", "", "false"},
    {"showPath", "bool", "", "true"},
    {"pathAction", "action", "", ""},
    {"itemAction", "action", "", ""},
    {"selectAction", "action", "", ""},
    {"refreshAction", "action", "", ""},
    {"loadMoreAction", "action", "", ""},
    {"height", "size", "", ""},
    {"padding", "edges", "", ""},
    {"variant", "enum:listVariant", "listVariant", "card"},
    {"emptyText", "text", "", ""},
    // musicxx.SongListView
    {"items", "listItems", "", ""},
    {"layout", "enum:listLayout", "listLayout", "auto"},
    {"variant", "enum:listVariant", "listVariant", "card"},
    {"height", "size", "", ""},
    {"padding", "edges", "", ""},
    {"emptyText", "text", "", ""},
    {"loading", "bool", "", "false"},
    {"itemMenu", "menuItems", "", ""},
    // musicxx.AdaptLayout
    {"columnBody", "items", "", ""},
    {"rowBody", "items", "", ""},
    {"columnSecondBody", "items", "", ""},
    {"rowSecondBody", "items", "", ""},
    {"rowBodyRatio", "float", "", "0.5"},
    {"columnBodyRatio", "float", "", "0.5"},
    {"enableAnimations", "bool", "", ""},
    // musicxx.Shader
    {"bundle", "string", "", ""},
    {"args", "json", "", ""},
    {"speed", "float", "", "1"},
    {"maxFps", "int", "", ""},
    {"animate", "bool", "", "true"},
    {"resolutionScale", "float", "", "1"},
    // musicxx.LocalVars
    {"id", "string", "", ""},
    {"values", "json", "", ""},
    {"child", "item", "", ""},
    // musicxx.AnimatedBuilder
    {"values", "json", "", ""},
    {"maxFps", "int", "", ""},
    {"child", "item", "", ""},
    // musicxx.SizeTransition
    {"axis", "enum:axis", "axis", "vertical"},
    {"axisAlignment", "float", "", "-1"},
    {"value", "value", "", ""},
    {"curve", "enum:ease", "ease", ""},
    {"child", "item", "", ""},
    // musicxx.FadeTransition
    {"value", "value", "", ""},
    {"curve", "enum:ease", "ease", ""},
    {"child", "item", "", ""},
    // musicxx.SlideTransition
    {"from", "value", "", ""},
    {"to", "value", "", ""},
    {"value", "value", "", ""},
    {"curve", "enum:ease", "ease", ""},
    {"child", "item", "", ""},
    // musicxx.ScaleTransition
    {"from", "value", "", "0"},
    {"to", "value", "", "1"},
    {"value", "value", "", ""},
    {"curve", "enum:ease", "ease", ""},
    {"child", "item", "", ""},
    // musicxx.RotationTransition
    {"from", "value", "", "0"},
    {"to", "value", "", "1"},
    {"value", "value", "", ""},
    {"curve", "enum:ease", "ease", ""},
    {"child", "item", "", ""},
};

/// 客户端专属块（顺序与定义文件一致）
inline constexpr pluginxx::ui::ClientBlockMeta kClientBlocks[] = {
    {"musicxx.DirListView", "musicxx", pluginxx::ui::AdaptRule::PlainTextMono, "", pluginxx::ui::ClientPlainTextKind::Items, "items", "", kClientFields + 0, 13},
    {"musicxx.SongListView", "musicxx", pluginxx::ui::AdaptRule::PlainTextMono, "", pluginxx::ui::ClientPlainTextKind::Items, "items", "", kClientFields + 13, 8},
    {"musicxx.AdaptLayout", "musicxx", pluginxx::ui::AdaptRule::Flatten, "rowBody", pluginxx::ui::ClientPlainTextKind::Blocks, "rowBody", "", kClientFields + 21, 7},
    {"musicxx.Shader", "musicxx", pluginxx::ui::AdaptRule::Skip, "", pluginxx::ui::ClientPlainTextKind::Fallback, "", "args", kClientFields + 28, 6},
    {"musicxx.LocalVars", "musicxx", pluginxx::ui::AdaptRule::Flatten, "child", pluginxx::ui::ClientPlainTextKind::Blocks, "child", "", kClientFields + 34, 3},
    {"musicxx.AnimatedBuilder", "musicxx", pluginxx::ui::AdaptRule::Flatten, "child", pluginxx::ui::ClientPlainTextKind::Blocks, "child", "", kClientFields + 37, 3},
    {"musicxx.SizeTransition", "musicxx", pluginxx::ui::AdaptRule::Flatten, "child", pluginxx::ui::ClientPlainTextKind::Blocks, "child", "", kClientFields + 40, 5},
    {"musicxx.FadeTransition", "musicxx", pluginxx::ui::AdaptRule::Flatten, "child", pluginxx::ui::ClientPlainTextKind::Blocks, "child", "", kClientFields + 45, 3},
    {"musicxx.SlideTransition", "musicxx", pluginxx::ui::AdaptRule::Flatten, "child", pluginxx::ui::ClientPlainTextKind::Blocks, "child", "", kClientFields + 48, 5},
    {"musicxx.ScaleTransition", "musicxx", pluginxx::ui::AdaptRule::Flatten, "child", pluginxx::ui::ClientPlainTextKind::Blocks, "child", "", kClientFields + 53, 5},
    {"musicxx.RotationTransition", "musicxx", pluginxx::ui::AdaptRule::Flatten, "child", pluginxx::ui::ClientPlainTextKind::Blocks, "child", "", kClientFields + 58, 5},
};
inline constexpr std::size_t kClientBlockCount =
    sizeof(kClientBlocks) / sizeof(kClientBlocks[0]);

/// 安装这份定义
///
/// 解析、回写、适配、纯文本都按这张表来；插件进程里用 kit 拼界面时也会走
/// `parseBlock`，所以要在用到之前装好（下面自动装一次）。
inline void installClientBlocks() {
    pluginxx::ui::ClientDefinition definition;
    definition.host.assign(kClientNamespace);
    definition.blocks.assign(kClientBlocks, kClientBlocks + kClientBlockCount);
    pluginxx::ui::installClientDefinition(std::move(definition));
}

namespace detail {

/// 包含本头文件即安装（inline 变量：整个程序里只构造一次）
struct ClientBlocksInstaller {
    ClientBlocksInstaller() {
        installClientBlocks();
    }
};
inline const ClientBlocksInstaller kClientBlocksInstaller;

} // namespace detail

} // namespace blocks
} // namespace ui
} // namespace musicxx
