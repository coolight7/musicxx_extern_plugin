// 本文件由 tools/gen_ui.dart 生成，请勿手工修改。
// 定义来源：schema/ui.def.json / schema/kit.def.json；扩展 kit 定义：schema/musicxx-ui-kit.def.json + schema/musicxx-ui-blocks.def.json
#pragma once

// kit：共享便捷组件。只加载、不含逻辑；客户端专属块的模板在展开时会解析成块。
// 参数用 utilxx_base::Json 传（对象），键即组件参数名：
//   musicxx::ui::kit::listRow({{"title", "切歌次数"}, {"trailing", "3"}})
// 传 env（客户端能力摘要）时按目标选择更合适的变体；不传 env 时产出中立描述，
// 由客户端的 adapt() 决定最终形态。

#include <pluginxx/ui/item.h>
#include <pluginxx/ui/kit_runtime.h>

#include <utilxx_base/json.h>

#include <cstddef>
#include <map>
#include <string>
#include <string_view>

// 客户端专属块的定义与安装（本文件里的模板要用到它们）
#include "musicxx_ui_blocks.g.h"

namespace musicxx {
namespace ui {
namespace kit {

/// kit 版本
inline constexpr int kKitVersion = 3;

/// 组件模板（键 = 组件名，值是 {variants, params} 的 JSON 文本）
inline pluginxx::ui::Json kitTemplate(const std::string_view name) {
    static const std::map<std::string_view, std::string_view> kTable = {
        {"title",
         R"KIT({"variants":[{"template":{"kind":"Block","variant":"plain","padding":{"vertical":15},"child":{"kind":"Text","text":"$text","type":"title"}}}],"params":{"text":null}})KIT"},
        {"hint",
         R"KIT({"variants":[{"template":{"kind":"Block","variant":"plain","padding":{"vertical":15},"child":{"kind":"Text","text":"$text","type":"caption","color":"hint"}}}],"params":{"text":null}})KIT"},
        {"text",
         R"KIT({"variants":[{"template":{"kind":"Block","variant":"plain","padding":{"vertical":15},"child":{"kind":"Text","text":"$text","color":"$color","mono":"$mono"}}}],"params":{"text":null,"color":"normal","mono":false}})KIT"},
        {"badge",
         R"KIT({"variants":[{"template":{"kind":"Badge","text":"$text","color":"$color"}}],"params":{"text":null,"color":"accent"}})KIT"},
        {"icon",
         R"KIT({"variants":[{"requires":["Icon"],"template":{"kind":"Icon","name":"$name","glyph":"$glyph","size":"$size","color":"$color"}},{"template":{"kind":"Text","text":"$glyph","mono":true,"color":"$color"}}],"params":{"name":null,"glyph":null,"size":null,"color":"normal"}})KIT"},
        {"gap",
         R"KIT({"variants":[{"template":{"kind":"Gap","size":"$size"}}],"params":{"size":null}})KIT"},
        {"divider",
         R"KIT({"variants":[{"template":{"kind":"Block","variant":"plain","padding":{"vertical":15},"child":{"kind":"Divider"}}}],"params":{}})KIT"},
        {"button",
         R"KIT({"variants":[{"template":{"kind":"Block","variant":"plain","padding":{"vertical":15},"child":{"kind":"Button","label":"$label","variant":"$variant","highlight":"$highlight","icon":"$icon","glyph":"$glyph","color":"$color","size":"$size","disabled":"$disabled","action":"$action"}}}],"params":{"label":null,"variant":"normal","highlight":false,"icon":null,"glyph":null,"color":null,"size":null,"disabled":false,"action":null}})KIT"},
        {"themeScope",
         R"KIT({"variants":[{"requires":["ThemeScope"],"template":{"kind":"ThemeScope","data":"$data","child":"$child"}},{"template":"$child"}],"params":{"child":null,"data":null}})KIT"},
        {"actionsRow",
         R"KIT({"variants":[{"template":{"kind":"Row","gap":12,"children":{"$map":"buttons","wrap":{"kind":"Expanded","child":"$item"}}}}],"params":{"buttons":null}})KIT"},
        {"card",
         R"KIT({"variants":[{"template":{"kind":"Block","title":"$title","variant":"$variant","padding":"$padding","margin":"$margin","child":"$child"}}],"params":{"title":null,"variant":"card","padding":{"horizontal":50,"vertical":50},"margin":{"vertical":50},"child":null}})KIT"},
        {"listRow",
         R"KIT({"variants":[{"template":{"kind":"Block","variant":"plain","padding":{"horizontal":10,"vertical":6},"action":"$action","child":{"kind":"Row","gap":10,"cross":"center","children":[{"kind":"Expanded","child":{"kind":"Column","gap":2,"children":[{"kind":"Text","text":"$title"},{"$require":"subtitle","kind":"Text","text":"$subtitle","type":"caption","color":"hint"}]}},{"$require":"trailing","kind":"Text","text":"$trailing","type":"caption","color":"hint"}]}}}],"params":{"title":null,"subtitle":null,"trailing":null,"action":null}})KIT"},
        {"section",
         R"KIT({"variants":[{"template":{"kind":"Column","gap":8,"children":[{"kind":"Text","text":"$title","type":"title"},{"kind":"Column","children":"$rows"}]}}],"params":{"title":null,"rows":null}})KIT"},
        {"kv",
         R"KIT({"variants":[{"template":{"kind":"KV","pairs":"$pairs","sep":"$sep","keyWidth":"auto"}}],"params":{"pairs":null,"sep":null}})KIT"},
        {"table",
         R"KIT({"variants":[{"template":{"kind":"Table","header":"$header","columns":"$columns","rows":"$rows"}}],"params":{"columns":null,"rows":null,"header":true}})KIT"},
        {"tree",
         R"KIT({"variants":[{"template":{"kind":"Tree","connector":"$connector","nodes":"$nodes"}}],"params":{"nodes":null,"connector":true}})KIT"},
        {"listItem",
         R"KIT({"variants":[{"template":{"id":"$id","title":"$title","subtitle":"$subtitle","trailing":"$trailing","image":"$image","icon":"$icon","color":"$color","selected":"$selected","action":"$action"}}],"params":{"id":null,"title":null,"subtitle":null,"trailing":null,"image":null,"icon":null,"color":"normal","selected":false,"action":null}})KIT"},
        {"menuItem",
         R"KIT({"variants":[{"template":{"title":"$title","icon":"$icon","action":"$action"}}],"params":{"title":null,"icon":null,"action":null}})KIT"},
        {"sparkline",
         R"KIT({"variants":[{"template":{"kind":"Sparkline","data":"$data","height":"$height","glyphStyle":"$glyphStyle","showLast":"$showLast","color":"$color"}}],"params":{"data":null,"height":1,"glyphStyle":"block","showLast":true,"color":"accent"}})KIT"},
        {"progressRow",
         R"KIT({"variants":[{"template":{"kind":"Row","gap":12,"cross":"center","children":[{"$require":"label","kind":"Text","text":"$label"},{"kind":"Expanded","child":{"kind":"Progress","value":"$value","total":"$total","unit":"$unit"}}]}}],"params":{"label":null,"value":null,"total":100,"unit":"%"}})KIT"},
        {"slot",
         R"KIT({"variants":[{"template":{"kind":"UISlot","slot":"$slot","args":"$args","fallback":"$fallback"}}],"params":{"slot":null,"args":null,"fallback":null}})KIT"},
        {"textVar",
         R"KIT({"variants":[{"template":{"kind":"Text","text":"$text","color":"$color"}}],"params":{"text":null,"color":"normal"}})KIT"},
        {"varValue",
         R"KIT({"variants":[{"template":{"var":"$name","default":"$fallback","unit":"$unit"}}],"params":{"name":null,"fallback":null,"unit":null}})KIT"},
        {"dirListView",
         R"KIT({"variants":[{"requires":["musicxx.DirListView"],"template":{"kind":"musicxx.DirListView","path":"$path","items":"$items","multi":"$multi","showPath":"$showPath","pathAction":"$pathAction","itemAction":"$itemAction","selectAction":"$selectAction","refreshAction":"$refreshAction","loadMoreAction":"$loadMoreAction","height":"$height","emptyText":"$emptyText"}},{"template":{"kind":"ListViewBase","id":"dirList","items":"$items","itemAction":"$itemAction","emptyText":"$emptyText"}}],"params":{"path":null,"items":null,"multi":false,"showPath":true,"pathAction":null,"itemAction":null,"selectAction":null,"refreshAction":null,"loadMoreAction":null,"height":null,"emptyText":null}})KIT"},
        {"adaptLayout",
         R"KIT({"variants":[{"requires":["musicxx.AdaptLayout"],"template":{"kind":"musicxx.AdaptLayout","columnBody":"$columnBody","rowBody":"$rowBody","columnSecondBody":"$columnSecondBody","rowSecondBody":"$rowSecondBody","rowBodyRatio":"$rowBodyRatio","columnBodyRatio":"$columnBodyRatio","enableAnimations":"$enableAnimations"}},{"template":{"kind":"Column","children":"$rowBody"}}],"params":{"columnBody":null,"rowBody":null,"columnSecondBody":null,"rowSecondBody":null,"rowBodyRatio":0.5,"columnBodyRatio":0.5,"enableAnimations":false}})KIT"},
        {"settingRow",
         R"KIT({"variants":[{"template":{"kind":"Block","variant":"plain","padding":{"horizontal":10,"vertical":6},"action":"$action","child":{"kind":"Row","gap":12,"cross":"center","children":[{"kind":"Expanded","child":{"kind":"Column","gap":2,"children":[{"kind":"Text","text":"$title"},{"$require":"subtitle","kind":"Text","text":"$subtitle","type":"caption","color":"hint"}]}},{"$require":"value","kind":"Text","text":"$value","type":"caption","color":"hint"}]}}}],"params":{"title":null,"subtitle":null,"value":null,"action":null}})KIT"},
        {"switchRow",
         R"KIT({"variants":[{"template":{"kind":"Block","variant":"plain","padding":{"horizontal":10,"vertical":6},"child":{"kind":"Row","gap":12,"cross":"center","children":[{"kind":"Expanded","child":{"kind":"Column","gap":2,"children":[{"kind":"Text","text":"$title"},{"$require":"subtitle","kind":"Text","text":"$subtitle","type":"caption","color":"hint"}]}},{"kind":"Control","control":"switch","id":"$id","value":"$value","action":"$action"}]}}}],"params":{"id":null,"title":null,"subtitle":null,"value":null,"action":null}})KIT"},
        {"inputRow",
         R"KIT({"variants":[{"template":{"kind":"Block","variant":"plain","padding":{"horizontal":10,"vertical":6},"child":{"kind":"Column","gap":6,"children":[{"kind":"Text","text":"$title"},{"$require":"subtitle","kind":"Text","text":"$subtitle","type":"caption","color":"hint"},{"kind":"Control","control":"text","id":"$id","value":"$value","multiline":"$multiline","action":"$action"}]}}}],"params":{"id":null,"title":null,"subtitle":null,"value":null,"multiline":false,"action":null}})KIT"},
        {"passwordRow",
         R"KIT({"variants":[{"template":{"kind":"Block","variant":"plain","padding":{"horizontal":10,"vertical":6},"child":{"kind":"Column","gap":6,"children":[{"kind":"Text","text":"$title"},{"$require":"subtitle","kind":"Text","text":"$subtitle","type":"caption","color":"hint"},{"kind":"Control","control":"password","id":"$id","value":"$value","action":"$action"}]}}}],"params":{"id":null,"title":null,"subtitle":null,"value":null,"action":null}})KIT"},
        {"selectRow",
         R"KIT({"variants":[{"template":{"kind":"Block","variant":"plain","padding":{"horizontal":10,"vertical":6},"child":{"kind":"Column","gap":6,"children":[{"kind":"Text","text":"$title"},{"$require":"subtitle","kind":"Text","text":"$subtitle","type":"caption","color":"hint"},{"kind":"Control","control":"select","id":"$id","value":"$value","options":"$options","action":"$action"}]}}}],"params":{"id":null,"title":null,"subtitle":null,"value":null,"options":null,"action":null}})KIT"},
        {"overlayRow",
         R"KIT({"variants":[{"template":{"kind":"Block","variant":"inset","padding":{"horizontal":12,"vertical":8},"action":{"kind":"call","name":"musicxx.ui.overlay.show","args":{"title":"$title","subtitle":"$subtitle","depict":"$subtitle","blocks":"$blocks","textConfirm":"$textConfirm"}},"child":{"kind":"Row","gap":12,"cross":"center","children":[{"kind":"Expanded","child":{"kind":"Column","children":[{"kind":"Text","text":"$label"},{"$require":"value","kind":"Text","text":"$value","type":"caption","color":"hint"}]}}]}}}],"params":{"label":null,"value":null,"title":null,"subtitle":null,"blocks":null,"textConfirm":null}})KIT"},
        {"shaderBlock",
         R"KIT({"variants":[{"requires":["musicxx.Shader"],"template":{"kind":"musicxx.Shader","bundle":"$bundle","args":"$args","speed":"$speed","maxFps":"$maxFps","animate":"$animate","resolutionScale":"$resolutionScale"}},{"template":{"kind":"Text","text":"（这个客户端不支持插件着色器）","type":"caption","color":"hint"}}],"params":{"bundle":null,"args":null,"speed":1,"maxFps":null,"animate":true,"resolutionScale":1}})KIT"},
        {"coverRow",
         R"KIT({"variants":[{"requires":["Image"],"template":{"kind":"Block","variant":"plain","padding":{"horizontal":10,"vertical":6},"action":"$action","child":{"kind":"Row","gap":10,"cross":"center","children":[{"kind":"Image","source":"file","src":"$cover","width":"$size","height":"$size","radius":4,"alt":"$title"},{"kind":"Expanded","child":{"kind":"Column","gap":2,"children":[{"kind":"Text","text":"$title"},{"$require":"subtitle","kind":"Text","text":"$subtitle","type":"caption","color":"hint"}]}},{"$require":"trailing","kind":"Text","text":"$trailing","type":"caption","color":"hint"}]}}},{"template":{"kind":"Block","variant":"plain","padding":{"horizontal":10,"vertical":6},"action":"$action","child":{"kind":"Row","gap":10,"cross":"center","children":[{"kind":"Expanded","child":{"kind":"Column","gap":2,"children":[{"kind":"Text","text":"$title"},{"$require":"subtitle","kind":"Text","text":"$subtitle","type":"caption","color":"hint"}]}},{"$require":"trailing","kind":"Text","text":"$trailing","type":"caption","color":"hint"}]}}}],"params":{"cover":null,"title":null,"subtitle":null,"trailing":null,"size":40,"action":null}})KIT"},
        {"animScope",
         R"KIT({"variants":[{"template":{"kind":"musicxx.AnimatedBuilder","values":"$values","child":"$child"}},{"template":{"kind":"musicxx.AnimatedBuilder","values":"$values","$require":"maxFps","maxFps":"$maxFps","child":"$child"}}],"params":{"values":null,"maxFps":null,"child":null}})KIT"},
        {"fadeTransition",
         R"KIT({"variants":[{"template":{"kind":"musicxx.FadeTransition","value":"$value","child":"$child"}},{"template":{"kind":"musicxx.FadeTransition","value":"$value","$require":"curve","curve":"$curve","child":"$child"}}],"params":{"value":null,"curve":null,"child":null}})KIT"},
        {"sizeTransition",
         R"KIT({"variants":[{"template":{"kind":"musicxx.SizeTransition","value":"$value","child":"$child"}},{"template":{"kind":"musicxx.SizeTransition","value":"$value","$require":"curve","curve":"$curve","child":"$child"}},{"template":{"kind":"musicxx.SizeTransition","value":"$value","$require":"curve","axis":"$axis","curve":"$curve","child":"$child"}}],"params":{"value":null,"axis":null,"curve":null,"child":null}})KIT"},
        {"scaleTransition",
         R"KIT({"variants":[{"template":{"kind":"musicxx.ScaleTransition","value":"$value","child":"$child"}},{"template":{"kind":"musicxx.ScaleTransition","value":"$value","$require":"curve","curve":"$curve","child":"$child"}},{"template":{"kind":"musicxx.ScaleTransition","value":"$value","$require":"curve","from":"$from","to":"$to","curve":"$curve","child":"$child"}}],"params":{"value":null,"from":null,"to":null,"curve":null,"child":null}})KIT"},
        {"rotationTransition",
         R"KIT({"variants":[{"template":{"kind":"musicxx.RotationTransition","value":"$value","child":"$child"}},{"template":{"kind":"musicxx.RotationTransition","value":"$value","$require":"curve","from":"$from","to":"$to","curve":"$curve","child":"$child"}}],"params":{"value":null,"from":null,"to":null,"curve":null,"child":null}})KIT"},
        {"slideTransition",
         R"KIT({"variants":[{"template":{"kind":"musicxx.SlideTransition","value":"$value","child":"$child"}},{"template":{"kind":"musicxx.SlideTransition","value":"$value","$require":"curve","from":"$from","to":"$to","curve":"$curve","child":"$child"}}],"params":{"value":null,"from":null,"to":null,"curve":null,"child":null}})KIT"},
    };
    const auto it = kTable.find(name);
    if (it == kTable.end()) {
        return pluginxx::ui::Json::object();
    }
    return pluginxx::ui::Json::parse(it->second);
}

/// 按格换算成 u（count 列），env 为空时用库默认格大小
inline double cols(const int count, const pluginxx::ui::Capabilities* env = nullptr) {
    return static_cast<double>(count) *
           (env != nullptr ? env->cell.width : pluginxx::ui::gen::kDefaultCellWidth);
}
/// 按格换算成 u（count 行），env 为空时用库默认格大小
inline double rows(const int count, const pluginxx::ui::Capabilities* env = nullptr) {
    return static_cast<double>(count) *
           (env != nullptr ? env->cell.height : pluginxx::ui::gen::kDefaultCellHeight);
}

/// kit 组件（参数说明见生成的 docs/kit.md）

/// 标题行（覆盖基础 kit：自带上下留白，框架不再给隐含边距）
/// 参数：text(text, 必填)
inline pluginxx::ui::Item title(
    const pluginxx::ui::Json& params = pluginxx::ui::Json::object(),
    const pluginxx::ui::Capabilities* env = nullptr
) {
    return pluginxx::ui::detail::expandKit("title", params, env, &kitTemplate);
}

/// 次要说明行（覆盖基础 kit：自带上下留白，框架不再给隐含边距）
/// 参数：text(text, 必填)
inline pluginxx::ui::Item hint(
    const pluginxx::ui::Json& params = pluginxx::ui::Json::object(),
    const pluginxx::ui::Capabilities* env = nullptr
) {
    return pluginxx::ui::detail::expandKit("hint", params, env, &kitTemplate);
}

/// 正文行（覆盖基础 kit：自带上下留白，框架不再给隐含边距）
/// 参数：text(text, 必填)、color(color, 默认 normal)、mono(bool, 默认 false)
inline pluginxx::ui::Item text(
    const pluginxx::ui::Json& params = pluginxx::ui::Json::object(),
    const pluginxx::ui::Capabilities* env = nullptr
) {
    return pluginxx::ui::detail::expandKit("text", params, env, &kitTemplate);
}

/// 状态小标签
/// 参数：text(text, 必填)、color(color, 默认 accent)
inline pluginxx::ui::Item badge(
    const pluginxx::ui::Json& params = pluginxx::ui::Json::object(),
    const pluginxx::ui::Capabilities* env = nullptr
) {
    return pluginxx::ui::detail::expandKit("badge", params, env, &kitTemplate);
}

/// 图标（目标不支持 Icon 时退化成 glyph 文本）
/// 参数：name(string)、glyph(string)、size(size)、color(color, 默认 normal)
inline pluginxx::ui::Item icon(
    const pluginxx::ui::Json& params = pluginxx::ui::Json::object(),
    const pluginxx::ui::Capabilities* env = nullptr
) {
    return pluginxx::ui::detail::expandKit("icon", params, env, &kitTemplate);
}

/// 竖直留白（缺省用客户端默认行距）
/// 参数：size(size, 默认 gap)
inline pluginxx::ui::Item gap(
    const pluginxx::ui::Json& params = pluginxx::ui::Json::object(),
    const pluginxx::ui::Capabilities* env = nullptr
) {
    return pluginxx::ui::detail::expandKit("gap", params, env, &kitTemplate);
}

/// 分隔线（覆盖基础 kit：自带上下留白）
/// 参数：
inline pluginxx::ui::Item divider(
    const pluginxx::ui::Json& params = pluginxx::ui::Json::object(),
    const pluginxx::ui::Capabilities* env = nullptr
) {
    return pluginxx::ui::detail::expandKit("divider", params, env, &kitTemplate);
}

/// 按钮（覆盖基础 kit：自带上下留白）
/// 参数：label(text)、variant(enum:buttonVariant, 默认 normal)、highlight(bool, 默认 false)、icon(string)、glyph(string)、color(color)、size(size)、disabled(bool, 默认 false)、action(action)
inline pluginxx::ui::Item button(
    const pluginxx::ui::Json& params = pluginxx::ui::Json::object(),
    const pluginxx::ui::Capabilities* env = nullptr
) {
    return pluginxx::ui::detail::expandKit("button", params, env, &kitTemplate);
}

/// 子树样式作用域：包住一块内容，data 由客户端定义（例如本客户端自己的配色规格：文本 / 背景 / 按钮 / 蒙版 / 占位五组颜色）；客户端不支持时只给内容，样式不生效
/// 参数：child(item, 必填)、data(json, 必填)
inline pluginxx::ui::Item themeScope(
    const pluginxx::ui::Json& params = pluginxx::ui::Json::object(),
    const pluginxx::ui::Capabilities* env = nullptr
) {
    return pluginxx::ui::detail::expandKit("themeScope", params, env, &kitTemplate);
}

/// 一排等宽按钮（按钮列表里的每一项占一等份）
/// 参数：buttons(items, 必填)
inline pluginxx::ui::Item actionsRow(
    const pluginxx::ui::Json& params = pluginxx::ui::Json::object(),
    const pluginxx::ui::Capabilities* env = nullptr
) {
    return pluginxx::ui::detail::expandKit("actionsRow", params, env, &kitTemplate);
}

/// 内容块（卡片，覆盖基础 kit：留白在这里声明，框架不再给隐含边距）
/// 参数：title(text)、variant(enum:blockVariant, 默认 card)、padding(edges, 默认 {horizontal: 50, vertical: 50})、margin(edges, 默认 {vertical: 50})、child(item)
inline pluginxx::ui::Item card(
    const pluginxx::ui::Json& params = pluginxx::ui::Json::object(),
    const pluginxx::ui::Capabilities* env = nullptr
) {
    return pluginxx::ui::detail::expandKit("card", params, env, &kitTemplate);
}

/// 卡片里的一行（不带底色：卡片里直接按列表排列；右侧状态用说明字号）
/// 参数：title(text, 必填)、subtitle(text)、trailing(text)、action(action)
inline pluginxx::ui::Item listRow(
    const pluginxx::ui::Json& params = pluginxx::ui::Json::object(),
    const pluginxx::ui::Capabilities* env = nullptr
) {
    return pluginxx::ui::detail::expandKit("listRow", params, env, &kitTemplate);
}

/// 小节标题 + 若干行
/// 参数：title(text, 必填)、rows(items, 必填)
inline pluginxx::ui::Item section(
    const pluginxx::ui::Json& params = pluginxx::ui::Json::object(),
    const pluginxx::ui::Capabilities* env = nullptr
) {
    return pluginxx::ui::detail::expandKit("section", params, env, &kitTemplate);
}

/// 键值块（键列按最长键自适应）
/// 参数：pairs(pairs, 必填)、sep(string)
inline pluginxx::ui::Item kv(
    const pluginxx::ui::Json& params = pluginxx::ui::Json::object(),
    const pluginxx::ui::Capabilities* env = nullptr
) {
    return pluginxx::ui::detail::expandKit("kv", params, env, &kitTemplate);
}

/// 表格（未指定的列宽由客户端自动分配）
/// 参数：columns(columns, 必填)、rows(rows)、header(bool, 默认 true)
inline pluginxx::ui::Item table(
    const pluginxx::ui::Json& params = pluginxx::ui::Json::object(),
    const pluginxx::ui::Capabilities* env = nullptr
) {
    return pluginxx::ui::detail::expandKit("table", params, env, &kitTemplate);
}

/// 层级列表
/// 参数：nodes(nodes, 必填)、connector(bool, 默认 true)
inline pluginxx::ui::Item tree(
    const pluginxx::ui::Json& params = pluginxx::ui::Json::object(),
    const pluginxx::ui::Capabilities* env = nullptr
) {
    return pluginxx::ui::detail::expandKit("tree", params, env, &kitTemplate);
}

/// 列表项（数据对象，给 ListViewBase / ListView 的 items 用）
/// 参数：id(string)、title(text, 必填)、subtitle(text)、trailing(text)、image(string)、icon(string)、color(color, 默认 normal)、selected(bool, 默认 false)、action(action)
inline utilxx_base::Json listItem(
    const pluginxx::ui::Json& params = pluginxx::ui::Json::object(),
    const pluginxx::ui::Capabilities* env = nullptr
) {
    return pluginxx::ui::detail::expandKitJson("listItem", params, env, &kitTemplate);
}

/// 菜单项（数据对象，给 ListView 的 menu / itemMenu 用）
/// 参数：title(text, 必填)、icon(string)、action(action)
inline utilxx_base::Json menuItem(
    const pluginxx::ui::Json& params = pluginxx::ui::Json::object(),
    const pluginxx::ui::Capabilities* env = nullptr
) {
    return pluginxx::ui::detail::expandKitJson("menuItem", params, env, &kitTemplate);
}

/// 迷你趋势图
/// 参数：data(numbers, 必填)、height(int, 默认 1)、glyphStyle(enum:sparkStyle, 默认 block)、showLast(bool, 默认 true)、color(color, 默认 accent)
inline pluginxx::ui::Item sparkline(
    const pluginxx::ui::Json& params = pluginxx::ui::Json::object(),
    const pluginxx::ui::Capabilities* env = nullptr
) {
    return pluginxx::ui::detail::expandKit("sparkline", params, env, &kitTemplate);
}

/// 一行进度（覆盖基础 kit：musicxx 默认按百分比显示数值）
/// 参数：label(text)、value(float, 必填)、total(float, 默认 100)、unit(string, 默认 %)
inline pluginxx::ui::Item progressRow(
    const pluginxx::ui::Json& params = pluginxx::ui::Json::object(),
    const pluginxx::ui::Capabilities* env = nullptr
) {
    return pluginxx::ui::detail::expandKit("progressRow", params, env, &kitTemplate);
}

/// 在这里渲染一个插槽的内容（应用预留的或插件声明的）；没写 fallback 时不占位
/// 参数：slot(string, 必填)、args(json)、fallback(item)
inline pluginxx::ui::Item slot(
    const pluginxx::ui::Json& params = pluginxx::ui::Json::object(),
    const pluginxx::ui::Capabilities* env = nullptr
) {
    return pluginxx::ui::detail::expandKit("slot", params, env, &kitTemplate);
}

/// 一段带变量的文本（字符串里的 {变量 id} 由客户端绑定）
/// 参数：text(text, 必填)、color(color, 默认 normal)
inline pluginxx::ui::Item textVar(
    const pluginxx::ui::Json& params = pluginxx::ui::Json::object(),
    const pluginxx::ui::Capabilities* env = nullptr
) {
    return pluginxx::ui::detail::expandKit("textVar", params, env, &kitTemplate);
}

/// 把某个变量绑定成值（`{"var": …}`），可用在尺寸 / 进度 / 开关等值位置
/// 参数：name(string, 必填)、fallback(json)、unit(string)
inline pluginxx::ui::Item varValue(
    const pluginxx::ui::Json& params = pluginxx::ui::Json::object(),
    const pluginxx::ui::Capabilities* env = nullptr
) {
    return pluginxx::ui::detail::expandKit("varValue", params, env, &kitTemplate);
}

/// 目录列表：一层目录的条目 + 顶部路径栏（栏里的「上一级」按钮）+ 可选的多选勾选框，可以下拉刷新与滚到底加载更多；进入目录与勾选态都由插件自己维护（不认识它的客户端退回普通列表；行样式由客户端定）
/// 参数：path(text)、items(listItems, 必填)、multi(bool, 默认 false)、showPath(bool, 默认 true)、pathAction(action)、itemAction(action)、selectAction(action)、refreshAction(action)、loadMoreAction(action)、height(size)、emptyText(text)
inline pluginxx::ui::Item dirListView(
    const pluginxx::ui::Json& params = pluginxx::ui::Json::object(),
    const pluginxx::ui::Capabilities* env = nullptr
) {
    return pluginxx::ui::detail::expandKit("dirListView", params, env, &kitTemplate);
}

/// 按窗口宽高比切换两套内容：竖屏（宽高比 < 1）用 columnBody、横屏用 rowBody；给了第二套就按比例分两栅；不认识它的客户端用 rowBody
/// 参数：columnBody(items, 必填)、rowBody(items, 必填)、columnSecondBody(items)、rowSecondBody(items)、rowBodyRatio(float, 默认 0.5)、columnBodyRatio(float, 默认 0.5)、enableAnimations(bool, 默认 false)
inline pluginxx::ui::Item adaptLayout(
    const pluginxx::ui::Json& params = pluginxx::ui::Json::object(),
    const pluginxx::ui::Capabilities* env = nullptr
) {
    return pluginxx::ui::detail::expandKit("adaptLayout", params, env, &kitTemplate);
}

/// 设置行：标题 + 说明 + 右侧当前值（整行可点且不带底色，右侧值用说明字号）
/// 参数：title(text, 必填)、subtitle(text)、value(text)、action(action)
inline pluginxx::ui::Item settingRow(
    const pluginxx::ui::Json& params = pluginxx::ui::Json::object(),
    const pluginxx::ui::Capabilities* env = nullptr
) {
    return pluginxx::ui::detail::expandKit("settingRow", params, env, &kitTemplate);
}

/// 开关行：标题 + 说明 + 右侧开关（不带底色，值变化即派发动作、参数带 id 与当前值）
/// 参数：id(string, 必填)、title(text, 必填)、subtitle(text)、value(json)、action(action)
inline pluginxx::ui::Item switchRow(
    const pluginxx::ui::Json& params = pluginxx::ui::Json::object(),
    const pluginxx::ui::Capabilities* env = nullptr
) {
    return pluginxx::ui::detail::expandKit("switchRow", params, env, &kitTemplate);
}

/// 输入行：标题 + 说明 + 输入框（不带底色，输入完成即派发动作）
/// 参数：id(string, 必填)、title(text, 必填)、subtitle(text)、value(json)、multiline(bool, 默认 false)、action(action)
inline pluginxx::ui::Item inputRow(
    const pluginxx::ui::Json& params = pluginxx::ui::Json::object(),
    const pluginxx::ui::Capabilities* env = nullptr
) {
    return pluginxx::ui::detail::expandKit("inputRow", params, env, &kitTemplate);
}

/// 密码输入行：标题 + 说明 + 遮住的输入框（带眼睛按钮，输入完成即派发动作）
/// 参数：id(string, 必填)、title(text, 必填)、subtitle(text)、value(json)、action(action)
inline pluginxx::ui::Item passwordRow(
    const pluginxx::ui::Json& params = pluginxx::ui::Json::object(),
    const pluginxx::ui::Capabilities* env = nullptr
) {
    return pluginxx::ui::detail::expandKit("passwordRow", params, env, &kitTemplate);
}

/// 下拉选择行：标题 + 说明 + 下拉框（选中即派发动作；候选项只有一行标题时用它）
/// 参数：id(string, 必填)、title(text, 必填)、subtitle(text)、value(json)、options(options, 必填)、action(action)
inline pluginxx::ui::Item selectRow(
    const pluginxx::ui::Json& params = pluginxx::ui::Json::object(),
    const pluginxx::ui::Capabilities* env = nullptr
) {
    return pluginxx::ui::detail::expandKit("selectRow", params, env, &kitTemplate);
}

/// 点击打开浮层的行（零代码：动作就是官方能力 musicxx.ui.overlay.show）
/// 参数：label(text, 必填)、value(text)、title(text)、subtitle(text)、blocks(items, 必填)、textConfirm(text)
inline pluginxx::ui::Item overlayRow(
    const pluginxx::ui::Json& params = pluginxx::ui::Json::object(),
    const pluginxx::ui::Capabilities* env = nullptr
) {
    return pluginxx::ui::detail::expandKit("overlayRow", params, env, &kitTemplate);
}

/// 插件着色器块（musicxx 专属组件；终端之类不认识它的客户端会跳过）
/// 参数：bundle(string, 必填)、args(json)、speed(float, 默认 1)、maxFps(int)、animate(bool, 默认 true)、resolutionScale(float, 默认 1)
inline pluginxx::ui::Item shaderBlock(
    const pluginxx::ui::Json& params = pluginxx::ui::Json::object(),
    const pluginxx::ui::Capabilities* env = nullptr
) {
    return pluginxx::ui::detail::expandKit("shaderBlock", params, env, &kitTemplate);
}

/// 带封面的行：封面 + 标题 + 副标题 + 可选右侧状态（不带底色；取不到图片时显示标题）
/// 参数：cover(string, 必填)、title(text, 必填)、subtitle(text)、trailing(text)、size(size, 默认 40)、action(action)
inline pluginxx::ui::Item coverRow(
    const pluginxx::ui::Json& params = pluginxx::ui::Json::object(),
    const pluginxx::ui::Capabilities* env = nullptr
) {
    return pluginxx::ui::detail::expandKit("coverRow", params, env, &kitTemplate);
}

/// 动画作用域：声明通道表（名字 → 同步计算表达式）并逐帧驱动子树（musicxx.AnimatedBuilder）
/// 参数：values(json, 必填)、maxFps(int)、child(item, 必填)
inline pluginxx::ui::Item animScope(
    const pluginxx::ui::Json& params = pluginxx::ui::Json::object(),
    const pluginxx::ui::Capabilities* env = nullptr
) {
    return pluginxx::ui::detail::expandKit("animScope", params, env, &kitTemplate);
}

/// 透明度过渡：按 value（0~1，字面量或同步计算表达式）淡入淡出；curve 是简写缓动
/// 参数：value(value, 必填)、curve(enum:ease)、child(item, 必填)
inline pluginxx::ui::Item fadeTransition(
    const pluginxx::ui::Json& params = pluginxx::ui::Json::object(),
    const pluginxx::ui::Capabilities* env = nullptr
) {
    return pluginxx::ui::detail::expandKit("fadeTransition", params, env, &kitTemplate);
}

/// 尺寸过渡：按 value（0~1）把子块从 0 撑开 / 收拢（axis 缺省竖直）
/// 参数：value(value, 必填)、axis(enum:axis)、curve(enum:ease)、child(item, 必填)
inline pluginxx::ui::Item sizeTransition(
    const pluginxx::ui::Json& params = pluginxx::ui::Json::object(),
    const pluginxx::ui::Capabilities* env = nullptr
) {
    return pluginxx::ui::detail::expandKit("sizeTransition", params, env, &kitTemplate);
}

/// 缩放过渡：按 value（0~1）从 from 缩放到 to（缺省 0 → 1）
/// 参数：value(value, 必填)、from(value)、to(value)、curve(enum:ease)、child(item, 必填)
inline pluginxx::ui::Item scaleTransition(
    const pluginxx::ui::Json& params = pluginxx::ui::Json::object(),
    const pluginxx::ui::Capabilities* env = nullptr
) {
    return pluginxx::ui::detail::expandKit("scaleTransition", params, env, &kitTemplate);
}

/// 旋转过渡：按 value（0~1）从 from 转到 to（单位 = 圈数，缺省 0 → 1）
/// 参数：value(value, 必填)、from(value)、to(value)、curve(enum:ease)、child(item, 必填)
inline pluginxx::ui::Item rotationTransition(
    const pluginxx::ui::Json& params = pluginxx::ui::Json::object(),
    const pluginxx::ui::Capabilities* env = nullptr
) {
    return pluginxx::ui::detail::expandKit("rotationTransition", params, env, &kitTemplate);
}

/// 位移过渡：按 value（0~1）从 from 移到 to（单位 = 自身尺寸的倍数，如 [0, 0.1] → [0, 0]）
/// 参数：value(value, 必填)、from(value)、to(value)、curve(enum:ease)、child(item, 必填)
inline pluginxx::ui::Item slideTransition(
    const pluginxx::ui::Json& params = pluginxx::ui::Json::object(),
    const pluginxx::ui::Capabilities* env = nullptr
) {
    return pluginxx::ui::detail::expandKit("slideTransition", params, env, &kitTemplate);
}

} // namespace kit
} // namespace ui
} // namespace musicxx
