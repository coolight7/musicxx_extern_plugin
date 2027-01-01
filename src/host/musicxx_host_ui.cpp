/// musicxx 外部插件原生插件框架: 声明式 UI 扩展
///
/// 插件不写 Flutter 代码, 只做**声明**:
/// - **声明项**(entry): 入口 / 菜单项 / 音效 / 可选样式的元信息 (只有数据, 没有界面树);
/// - **内容**(content): 挂在某个槽位上的界面 JSON, 由生成函数在需要时生成;
/// - **槽位**(slot): 插件也可以声明自己的槽位 (`plugin.<自己>.ui.<名字>`), 让别人往里填内容。
///
/// 设计要点:
/// - **注册表归框架线程独占**: 注册/摘除/快照都在框架线程; Dart 线程的读取经 C ABI 投递后执行;
/// - **命名空间校验**: 项 / 内容 id 必须是本插件命名空间, 短名由框架补前缀;
/// - **生成函数同步执行且必须快**: 主程序只在"槽位被激活 / 要求刷新 / 依赖变化"时调用;
/// - **生命周期**: 项 / 内容 / 槽位随插件实例 stop/卸载自动摘除; 变化推事件
///   (`musicxx.ui.changed` / `musicxx.ui.contents` / `musicxx.ui.content` / `musicxx.ui.slots`)。
#include "host_json.h"
#include "host_naming.h"
#include "js/js_engine.h"
#include "musicxx_host.h"

#include "musicxx/plugin/api/capability_ids.g.h"
#include "musicxx/plugin/api/plugin_api.h"
#include "musicxx/plugin/api/ui_variables.g.h"
#include "pluginxx/host/abi_util.h"
#include "pluginxx/host/id_rules.h"
#include "pluginxx/host/ui_generate.h"
#include "utilxx_base/asio_error.h"
#include "utilxx_base/json.h"
#include "utilxx_base/log.h"

#include <algorithm>
#include <cmath>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace musicxx {
namespace extern_plugin {

using utilxx_base::Json;

/// 校验一个动作描述 (声明项的 data.action; 与界面描述层的写法一致)
bool validateAction(const Json &action, std::string_view pluginId,
                    std::string &err) {
  if (action.is_null()) {
    return true; ///< 没有动作 = 纯展示项
  }
  if (action.is_string()) {
    if (action.get<std::string>().empty()) {
      err = "the short form must give a non-empty capability name";
      return false;
    }
    return true;
  }
  if (!action.is_object()) {
    err = "action must be an object or a capability short name";
    return false;
  }
  const std::string kind =
      (action.contains("kind") && action["kind"].is_string())
          ? action["kind"].get<std::string>()
          : "none";
  if (kind == MUSICXX_PLUGIN_UI_ACTION_NONE) {
    return true;
  }
  if (kind == MUSICXX_PLUGIN_UI_ACTION_ROUTE) {
    if (!action.contains("route") || !action["route"].is_string()) {
      err = "the route action has no route field";
      return false;
    }
    const std::string route = action["route"].get<std::string>();
    constexpr const char *kPrefix = "ext://";
    constexpr size_t kPrefixLen = 6; ///< sizeof("ext://") - 1
    const std::string hint =
        "ext://<pluginId>/<contentId> (any plugin; for this plugin ext://" +
        std::string{pluginId} + "/<contentId>)";
    if (route.rfind(kPrefix, 0) != 0) {
      err = "route must start with ext:// (" + hint + ")";
      return false;
    }
    const std::string rest = route.substr(kPrefixLen);
    const size_t slash = rest.find('/');
    if (slash == std::string::npos || slash == 0 || slash + 1 >= rest.size()) {
      err = "route address is incomplete (" + hint + ")";
      return false;
    }
    return true;
  }
  if (kind == MUSICXX_PLUGIN_UI_ACTION_CALL) {
    if (!action.contains("name") || !action["name"].is_string() ||
        action["name"].get<std::string>().empty()) {
      err = "the call action has no name field";
      return false;
    }
    const std::string name = action["name"].get<std::string>();
    if (name.find('.') != std::string::npos &&
        name.rfind("plugin.", 0) != 0 && !naming::isOfficial(name)) {
      err = "a call name is either a short name, plugin.<pluginId>.<name> or musicxx.<domain>.<name>";
      return false;
    }
    return true;
  }
  err = "unknown action.kind: " + kind + " (must be call / route / none)";
  return false;
}

namespace {

/// 槽位与变量目录：由生成表建一次（声明源 tools/ui_slots.def.json）
///
/// 共享目录（`pluginxx/host/ui_slots.h`）只认"前缀 + 全名 + kind 文本"，不认识 musicxx
/// 的槽位；表本身由这里注入，别的项目换成自己的表即可。
const pluginxx::host::UiSlotCatalog &catalogOf() {
  static const pluginxx::host::UiSlotCatalog catalog = [] {
    std::vector<pluginxx::host::UiSlotDecl> slots;
    const size_t slotCount = sizeof(kKnownUiSlots) / sizeof(kKnownUiSlots[0]);
    slots.reserve(slotCount);
    for (size_t i = 0; i < slotCount; ++i) {
      slots.push_back(pluginxx::host::UiSlotDecl{kKnownUiSlots[i].id,
                                                 kKnownUiSlots[i].kind});
    }
    std::vector<std::string> variables;
    const size_t variableCount =
        sizeof(kKnownUiVariables) / sizeof(kKnownUiVariables[0]);
    variables.reserve(variableCount);
    for (size_t i = 0; i < variableCount; ++i) {
      variables.emplace_back(kKnownUiVariables[i].id);
    }
    return pluginxx::host::UiSlotCatalog{"musicxx.ui.", std::move(slots),
                                         std::move(variables)};
  }();
  return catalog;
}

/// 已知槽位 / 声明项（目录里的一项）
const pluginxx::host::UiSlotDecl *knownSlotById(std::string_view id) {
  return catalogOf().find(id);
}

/// 简称 → 全名（`musicxx.ui.` 前缀）；表里没有的 id 原样返回
std::string slotFullName(std::string_view raw) {
  return catalogOf().fullName(raw);
}

bool isKnownVariable(std::string_view id) {
  return catalogOf().isKnownVariable(id);
}

/// 变量 id 形状校验: 生成表里的 / `plugin.<插件id>.<名字>`
bool validDependency(std::string_view id, std::string &err) {
  if (isKnownVariable(id)) {
    return true;
  }
  if (id.rfind("plugin.", 0) == 0) {
    const size_t first = id.find('.', 7);
    if (first != std::string_view::npos && first + 1 < id.size()) {
      return true;
    }
    err = "a plugin.* variable must be written plugin.<pluginId>.<name>";
    return false;
  }
  err = "unknown variable `" + std::string{id} + "` (not in the generated table; plugin.* is accepted too)";
  return false;
}

/// 是否要求 `title` (要出现在用户能看到的列表里)
bool requiresTitle(std::string_view kind) {
  return kind == "item" || kind == "selectable" || kind == "pageBackground";
}

/// 校验并规范化一条声明项的内容
///
/// - 入口/菜单/样式候选要有 `title`;
/// - 音效的 `pitch` / `cpuCost` 越界时**夹到边界** (存进去的就是夹过的值);
/// - 页面背景的 `routes` 必须是非空字符串数组。
bool validateEntryData(std::string_view kind, std::string &dataJson,
                       std::string_view pluginId, std::string &err) {
  bool parseOk = false;
  Json data = parseJsonSafe(dataJson, &parseOk);
  if (!parseOk || !data.is_object()) {
    err = "data must be a JSON object";
    return false;
  }
  if (requiresTitle(kind)) {
    if (!data.contains("title") || !data["title"].is_string() ||
        data["title"].get<std::string>().empty()) {
      err = "the title field is missing (non-empty string)";
      return false;
    }
  }
  if (kind == "pageBackground" && data.contains("routes")) {
    const Json &routes = data["routes"];
    if (!routes.is_array()) {
      err = "page background routes must be an array of page route ids (missing = every ordinary page)";
      return false;
    }
    for (const Json &item : routes) {
      if (!item.is_string() || item.get<std::string>().empty()) {
        err = "page background routes must be non-empty page route ids";
        return false;
      }
    }
  }
  if (data.contains("filter") && !data["filter"].is_string()) {
    err = "an audio effect filter must be a string (a complete af fragment)";
    return false;
  }
  bool changed = false;
  if (data.contains("pitch") && data["pitch"].is_number()) {
    const double pitch = data["pitch"].get<double>();
    const double clamped = std::clamp(pitch, 0.25, 2.0);
    if (clamped != pitch) {
      data["pitch"] = clamped;
      changed = true;
    }
  }
  if (data.contains("cpuCost") && data["cpuCost"].is_number()) {
    const double raw = data["cpuCost"].get<double>();
    const double clamped = std::clamp(std::round(raw), 1.0, 5.0);
    if (clamped != raw) {
      data["cpuCost"] = clamped;
      changed = true;
    }
  }
  if (changed) {
    dataJson = data.dump();
  }
  if (data.contains("action")) {
    return validateAction(data["action"], pluginId, err);
  }
  return true;
}

/// 短名补成全名 `plugin.<插件 id>.<短名>`
///
/// - 已带自己的命名空间前缀：原样，`ok = true`；
/// - 带别人的前缀：原样返回，`ok = false`（由调用方拒掉）；
/// - 没前缀：补上前缀，`ok = true`（短名里带点也可以）。
///
/// 规则用共享库的同一套（`pluginxx::isPluginScopedId` / `isIdOfPlugin` /
/// `qualifyOwnedId`）。
std::string normalizeItemId(std::string_view raw, std::string_view pluginId,
                            bool &ok) {
  ok = false;
  if (raw.empty()) {
    return {};
  }
  if (pluginxx::isPluginScopedId(raw)) {
    if (!pluginxx::isIdOfPlugin(raw, pluginId)) {
      return std::string{raw};
    }
    ok = true;
    return std::string{raw};
  }
  ok = true;
  return pluginxx::qualifyOwnedId(pluginId, raw);
}

} // namespace

/* ==================== 声明项 ==================== */

int32_t MusicxxHostManager::registerUiEntry(MusicxxHostInstance *inst,
                                            const MusicxxPluginUIEntrySpec &spec) {
  if (!inst) {
    return PLUGINXX_RESULT_ERROR_ARG;
  }
  if (spec.struct_size != 0 &&
      spec.struct_size < sizeof(MusicxxPluginUIEntrySpec)) {
    return PLUGINXX_RESULT_ERROR_ARG;
  }
  if (spec.flags != 0) {
    XX_LOGW("[musicxx_ext] entry registration by plugin `{}`: flags must be 0", inst->name);
    return PLUGINXX_RESULT_ERROR_ARG;
  }
  if (inst->unloadRequested || !inst->enabled) {
    return PLUGINXX_RESULT_ERROR_STATE;
  }
  if (!spec.item_id.data || spec.item_id.size == 0 || !spec.type.data ||
      spec.type.size == 0) {
    return PLUGINXX_RESULT_ERROR_ARG;
  }
  const std::string pluginId = pluginIdOf(inst->name);
  const std::string type{spec.type.data, static_cast<size_t>(spec.type.size)};
  const std::string typeId = slotFullName(type);
  const pluginxx::host::UiSlotDecl *known = knownSlotById(typeId);
  if (nullptr == known) {
    XX_LOGW("[musicxx_ext] entry registration by plugin `{}` rejected: unknown slot/entry `{}`", inst->name,
            type);
    return PLUGINXX_RESULT_ERROR_NOT_FOUND;
  }
  const std::string_view kindOf = known->kind;
  if (kindOf != "item" && kindOf != "selectable" && kindOf != "pageBackground") {
    XX_LOGW("[musicxx_ext] plugin `{}` registered slot `{}` through register_entry"
            " (that slot is for content)", inst->name, typeId);
    return PLUGINXX_RESULT_ERROR_ARG;
  }

  bool idOk = false;
  const std::string itemId = normalizeItemId(
      std::string_view{spec.item_id.data, static_cast<size_t>(spec.item_id.size)},
      pluginId, idOk);
  if (!idOk) {
    XX_LOGW("[musicxx_ext] entry registration by plugin `{}` of `{}` rejected: invalid namespace",
            inst->name, itemId);
    return PLUGINXX_RESULT_ERROR_PERMISSION;
  }

  std::string dataJson =
      spec.data_json.data
          ? std::string{spec.data_json.data,
                        static_cast<size_t>(spec.data_json.size)}
          : std::string{"{}"};
  std::string err;
  if (!validateEntryData(kindOf, dataJson, pluginId, err)) {
    XX_LOGW("[musicxx_ext] entry registration by plugin `{}` of `{}` rejected: {}", inst->name,
            itemId, err);
    return PLUGINXX_RESULT_ERROR_ARG;
  }

  const auto existing = uiRegistry_.entries().find(itemId);
  if (existing != uiRegistry_.entries().end() && existing->second.pluginId != pluginId) {
    return PLUGINXX_RESULT_ERROR_PERMISSION;
  }

  UiEntry entry;
  entry.plugin = inst->name;
  entry.pluginId = pluginId;
  entry.id = itemId;
  entry.type = typeId;
  entry.dataJson = dataJson;
  entry.order = spec.order;
  entry.seq = uiRegistry_.nextEntrySeq();
  if (existing != uiRegistry_.entries().end()) {
    entry.seq = existing->second.seq;
    entry.rev = existing->second.rev;
  }
  uiRegistry_.entries()[itemId] = std::move(entry);

  Json changed;
  changed["action"] = "register";
  changed["id"] = pluginId;
  changed["items"] = parseJsonSafe(uiItemsJson(pluginId));
  pushEvent("musicxx.ui.changed", pluginId, changed.dump());
  return PLUGINXX_RESULT_OK;
}

int32_t MusicxxHostManager::unregisterUiEntry(MusicxxHostInstance *inst,
                                              std::string_view itemId) {
  if (itemId.empty()) {
    return PLUGINXX_RESULT_ERROR_ARG;
  }
  const std::string pluginId = inst ? pluginIdOf(inst->name) : std::string{};
  bool idOk = false;
  const std::string fullId = normalizeItemId(itemId, pluginId, idOk);
  if (!idOk) {
    return PLUGINXX_RESULT_ERROR_PERMISSION;
  }
  auto it = uiRegistry_.entries().find(fullId);
  if (it == uiRegistry_.entries().end()) {
    return PLUGINXX_RESULT_ERROR_NOT_FOUND;
  }
  if (inst && it->second.pluginId != pluginId) {
    return PLUGINXX_RESULT_ERROR_PERMISSION;
  }
  const std::string ownerId = it->second.pluginId;
  uiRegistry_.entries().erase(it);

  Json changed;
  changed["action"] = "unregister";
  changed["id"] = ownerId;
  changed["items"] = parseJsonSafe(uiItemsJson(ownerId));
  pushEvent("musicxx.ui.changed", ownerId, changed.dump());
  return PLUGINXX_RESULT_OK;
}

int32_t MusicxxHostManager::listUiEntries(MusicxxHostInstance *inst,
                                          std::string &outJson) {
  const std::string pluginId = inst ? pluginIdOf(inst->name) : std::string{};
  outJson = uiItemsJson(pluginId);
  return PLUGINXX_RESULT_OK;
}

int32_t MusicxxHostManager::notifyUi(MusicxxHostInstance *inst,
                                     std::string_view messageJson) {
  if (!inst) {
    return PLUGINXX_RESULT_ERROR_ARG;
  }
  const std::string message{messageJson};
  bool parseOk = false;
  Json data = parseJsonSafe(message, &parseOk);
  if (!parseOk || !data.is_object()) {
    return PLUGINXX_RESULT_ERROR_JSON;
  }
  const std::string pluginId = pluginIdOf(inst->name);
  int64_t effectiveTimeout = 0;
  return pushAppCapabilityRequestEvent(pluginId, allocateRequestId(),
                                       "musicxx.ui.toast", message, 0,
                                       &effectiveTimeout);
}

/* ==================== 内容 ==================== */

int32_t MusicxxHostManager::registerUiContent(
    MusicxxHostInstance *inst, const MusicxxPluginUIContentSpec &spec,
    bool fromJs) {
  if (!inst) {
    return PLUGINXX_RESULT_ERROR_ARG;
  }
  if (spec.struct_size != 0 &&
      spec.struct_size < sizeof(MusicxxPluginUIContentSpec)) {
    return PLUGINXX_RESULT_ERROR_ARG;
  }
  if (spec.flags != 0 || spec.min_interval_ms < 0 || !spec.generate) {
    XX_LOGW("[musicxx_ext] content registration by plugin `{}`: flags / min_interval_ms / generate "
            "is invalid", inst->name);
    return PLUGINXX_RESULT_ERROR_ARG;
  }
  if (inst->unloadRequested || !inst->enabled) {
    return PLUGINXX_RESULT_ERROR_STATE;
  }
  if (!spec.id.data || spec.id.size == 0 || !spec.slot.data ||
      spec.slot.size == 0) {
    return PLUGINXX_RESULT_ERROR_ARG;
  }
  const std::string pluginId = pluginIdOf(inst->name);
  bool idOk = false;
  const std::string fullId = normalizeItemId(
      std::string_view{spec.id.data, static_cast<size_t>(spec.id.size)}, pluginId,
      idOk);
  if (!idOk) {
    XX_LOGW("[musicxx_ext] content registration by plugin `{}` of `{}` rejected: invalid namespace",
            inst->name, fullId);
    return PLUGINXX_RESULT_ERROR_PERMISSION;
  }
  const std::string shortId = pluginxx::unqualifyOwnedId(pluginId, fullId);

  const std::string slot = slotFullName(
      std::string_view{spec.slot.data, static_cast<size_t>(spec.slot.size)});
  if (slot.empty()) {
    return PLUGINXX_RESULT_ERROR_ARG;
  }
  const pluginxx::host::UiSlotDecl *known = knownSlotById(slot);
  const auto pluginSlot = uiRegistry_.pluginSlots().find(slot);
  const bool declared = pluginSlot != uiRegistry_.pluginSlots().end();
  if (nullptr == known && !declared) {
    XX_LOGW("[musicxx_ext] plugin `{}` registered content on an unknown slot `{}`", inst->name, slot);
    return PLUGINXX_RESULT_ERROR_NOT_FOUND;
  }
  if (nullptr != known && known->kind == "item") {
    XX_LOGW("[musicxx_ext] slot `{}` is an entry slot, content cannot be attached", slot);
    return PLUGINXX_RESULT_ERROR_ARG;
  }

  UiContent content;
  std::string specError;
  if (!pluginxx::host::applyContentSpec(content, spec, &specError)) {
    XX_LOGW("[musicxx_ext] content `{}` from plugin `{}`: {}", fullId,
            inst->name, specError);
    return PLUGINXX_RESULT_ERROR_ARG;
  }
  // 依赖前缀（`scope:` / `musicxx.` / `plugin.` …）是 musicxx 自己的规则：形状已由共享
  // 规则查过，这里逐条查前缀
  for (const std::string &dep : content.inputs()) {
    std::string err;
    if (!validDependency(dep, err)) {
      XX_LOGW("[musicxx_ext] content `{}` from plugin `{}` has an invalid dependency `{}`: {}",
              fullId, inst->name, dep, err);
      return PLUGINXX_RESULT_ERROR_ARG;
    }
  }
  content.plugin = inst->name;
  content.pluginId = pluginId;
  content.id = shortId;
  content.fullId = fullId;
  content.slot = slot;
  content.fromJs = fromJs;
  const auto existing = uiRegistry_.contents().find(fullId);
  if (existing != uiRegistry_.contents().end() &&
      existing->second.pluginId != pluginId) {
    return PLUGINXX_RESULT_ERROR_PERMISSION;
  }
  // 写注册表并交给内容运行时: 覆盖注册沿用上一份结果与注册顺序,
  // 已激活的槽位立刻按当前输入重新生成
  uiHost().registerContent(std::move(content));

  Json changed;
  changed["action"] = "register";
  changed["id"] = pluginId;
  changed["item"] = parseJsonSafe(uiRegistry_.contentJson(fullId));
  pushEvent("musicxx.ui.contents", pluginId, changed.dump());
  return PLUGINXX_RESULT_OK;
}

int32_t MusicxxHostManager::unregisterUiContent(MusicxxHostInstance *inst,
                                                std::string_view contentId) {
  if (contentId.empty()) {
    return PLUGINXX_RESULT_ERROR_ARG;
  }
  const std::string pluginId = inst ? pluginIdOf(inst->name) : std::string{};
  bool idOk = false;
  const std::string fullId = normalizeItemId(contentId, pluginId, idOk);
  if (!idOk) {
    return PLUGINXX_RESULT_ERROR_PERMISSION;
  }
  auto it = uiRegistry_.contents().find(fullId);
  if (it == uiRegistry_.contents().end()) {
    return PLUGINXX_RESULT_ERROR_NOT_FOUND;
  }
  if (inst && it->second.pluginId != pluginId) {
    return PLUGINXX_RESULT_ERROR_PERMISSION;
  }
  const std::string owner = it->second.pluginId;
  // 注册表与内容运行时一起撤掉 (已激活的槽位会推一条去掉这份内容的 `musicxx.ui.slot`)
  uiHost().unregisterContent(fullId);
  uiLastContext_.erase(fullId);

  Json changed;
  changed["action"] = "unregister";
  changed["id"] = owner;
  changed["itemId"] = fullId;
  pushEvent("musicxx.ui.contents", owner, changed.dump());
  return PLUGINXX_RESULT_OK;
}

int32_t MusicxxHostManager::pushUiContent(MusicxxHostInstance *inst,
                                          std::string_view contentId,
                                          std::string_view contentJson) {
  if (contentId.empty()) {
    return PLUGINXX_RESULT_ERROR_ARG;
  }
  const std::string pluginId = inst ? pluginIdOf(inst->name) : std::string{};
  bool idOk = false;
  const std::string fullId = normalizeItemId(contentId, pluginId, idOk);
  if (!idOk) {
    return PLUGINXX_RESULT_ERROR_PERMISSION;
  }
  UiContent *content = findUiContent(fullId);
  if (nullptr == content) {
    return PLUGINXX_RESULT_ERROR_NOT_FOUND;
  }
  bool parseOk = false;
  const std::string text{contentJson};
  Json json = parseJsonSafe(text, &parseOk);
  if (!parseOk || !json.is_object()) {
    return PLUGINXX_RESULT_ERROR_JSON;
  }
  // 只写结果: 不回调插件, 不等结果; 结果同时交给内容运行时 (挂着的槽位跟着重画)
  if (!uiHost().pushContent(fullId, text)) {
    return PLUGINXX_RESULT_ERROR_NOT_FOUND;
  }
  const std::string payload = uiContentPayloadJson(fullId, std::string{});
  if (!payload.empty()) {
    if (const UiContent *stored = findUiContent(fullId)) {
      pushEvent("musicxx.ui.content", stored->pluginId, payload);
    }
  }
  return PLUGINXX_RESULT_OK;
}

int32_t MusicxxHostManager::listUiContents(MusicxxHostInstance *inst,
                                           std::string &outJson) {
  outJson = uiContentsJson(inst ? pluginIdOf(inst->name) : std::string{});
  return PLUGINXX_RESULT_OK;
}

int32_t MusicxxHostManager::updateUiSlot(MusicxxHostInstance *inst,
                                         std::string_view slot,
                                         std::string_view idsJson) {
  if (!inst) {
    return PLUGINXX_RESULT_ERROR_ARG;
  }
  const std::string pluginId = pluginIdOf(inst->name);
  const std::string slotId = slotFullName(slot);
  if (slotId.empty()) {
    return PLUGINXX_RESULT_ERROR_ARG;
  }
  std::vector<std::string> wanted;
  {
    const std::string text{idsJson};
    if (!text.empty()) {
      bool ok = false;
      Json parsed = parseJsonSafe(text, &ok);
      if (!ok || !parsed.is_array()) {
        return PLUGINXX_RESULT_ERROR_ARG;
      }
      for (const Json &item : parsed) {
        if (!item.is_string()) {
          return PLUGINXX_RESULT_ERROR_ARG;
        }
        wanted.push_back(item.get<std::string>());
      }
    }
  }
  int32_t count = 0;
  for (auto &[fullId, content] : uiRegistry_.contents()) {
    if (content.pluginId != pluginId || content.slot != slotId) {
      continue;
    }
    if (!wanted.empty() &&
        std::find(wanted.begin(), wanted.end(), content.id) == wanted.end()) {
      continue;
    }
    // 用主程序最近一次请求这份内容时给的变量重生成: 依赖变量的内容 (搜索词 / 页面参数)
    // 靠这一条刷新, 用空 context 会把界面重置成"还没有变量"的样子。
    // 没被请求过的内容 (没显示在界面上) 才用空 context。
    const auto lastContext = uiLastContext_.find(fullId);
    const std::string context = (lastContext == uiLastContext_.end())
                                    ? std::string{"{}"}
                                    : lastContext->second;
    XX_LOGD("[musicxx_ext] slot `{}` update: regenerate `{}`", slotId,
            fullId);
    // 生成函数跑完会把结果写进注册表与内容运行时 (与挂在槽位上的请求走同一条路)
    const std::string key = fullId;
    runUiGeneration(key, context, UiGenerateDone{});
    ++count;
  }
  return count > 0 ? PLUGINXX_RESULT_OK : PLUGINXX_RESULT_ERROR_NOT_FOUND;
}

/* ==================== 插件声明的槽位 ==================== */

int32_t MusicxxHostManager::defineUiSlot(MusicxxHostInstance *inst,
                                         const MusicxxPluginUISlotSpec &spec) {
  if (!inst) {
    return PLUGINXX_RESULT_ERROR_ARG;
  }
  if (spec.struct_size != 0 &&
      spec.struct_size < sizeof(MusicxxPluginUISlotSpec)) {
    return PLUGINXX_RESULT_ERROR_ARG;
  }
  if (spec.flags != 0 || !spec.id.data || spec.id.size == 0 || !spec.kind.data ||
      spec.kind.size == 0) {
    return PLUGINXX_RESULT_ERROR_ARG;
  }
  const std::string pluginId = pluginIdOf(inst->name);
  const std::string id{spec.id.data, static_cast<size_t>(spec.id.size)};
  const std::string kind{spec.kind.data, static_cast<size_t>(spec.kind.size)};
  if (kind != "insert" && kind != "replace") {
    XX_LOGW("[musicxx_ext] slot `{}` declared by plugin `{}` must be insert / replace",
            id, inst->name);
    return PLUGINXX_RESULT_ERROR_ARG;
  }
  const std::string prefix = "plugin." + pluginId + ".ui.";
  if (id.rfind(prefix, 0) != 0 || id.size() == prefix.size()) {
    XX_LOGW("[musicxx_ext] slot `{}` declared by plugin `{}` must be written plugin.{}.ui.<name>",
            id, inst->name, pluginId);
    return PLUGINXX_RESULT_ERROR_PERMISSION;
  }
  if (nullptr != knownSlotById(id)) {
    return PLUGINXX_RESULT_ERROR_PERMISSION;
  }
  const auto existing = uiRegistry_.pluginSlots().find(id);
  if (existing != uiRegistry_.pluginSlots().end() && existing->second.pluginId != pluginId) {
    return PLUGINXX_RESULT_ERROR_PERMISSION;
  }
  UiPluginSlot slot;
  slot.plugin = inst->name;
  slot.pluginId = pluginId;
  slot.id = id;
  slot.kind = kind;
  slot.seq = existing != uiRegistry_.pluginSlots().end() ? existing->second.seq
                                              : uiRegistry_.nextSlotSeq();
  uiRegistry_.pluginSlots()[id] = std::move(slot);

  Json changed;
  changed["action"] = "define";
  changed["id"] = pluginId;
  changed["slots"] = parseJsonSafe(uiSlotsJson(std::string{}));
  pushEvent("musicxx.ui.slots", pluginId, changed.dump());
  return PLUGINXX_RESULT_OK;
}

int32_t MusicxxHostManager::undefineUiSlot(MusicxxHostInstance *inst,
                                           std::string_view slot) {
  if (!inst || slot.empty()) {
    return PLUGINXX_RESULT_ERROR_ARG;
  }
  const std::string pluginId = pluginIdOf(inst->name);
  auto it = uiRegistry_.pluginSlots().find(std::string{slot});
  if (it == uiRegistry_.pluginSlots().end()) {
    return PLUGINXX_RESULT_ERROR_NOT_FOUND;
  }
  if (it->second.pluginId != pluginId) {
    return PLUGINXX_RESULT_ERROR_PERMISSION;
  }
  const std::string id = it->second.id;
  uiRegistry_.pluginSlots().erase(it);
  // 挂在这个槽位上的内容一起失效: 先记下全名, 再交给内容运行时撤掉
  std::vector<std::string> doomed;
  for (const auto &[fullId, content] : uiRegistry_.contents()) {
    if (content.slot == id) {
      doomed.push_back(fullId);
    }
  }
  for (const std::string &fullId : doomed) {
    uiLastContext_.erase(fullId);
    if (uiHost_) {
      uiHost_->unregisterContent(fullId);
    } else {
      uiRegistry_.contents().erase(fullId);
    }
  }

  Json changed;
  changed["action"] = "undefine";
  changed["id"] = pluginId;
  changed["slot"] = id;
  changed["slots"] = parseJsonSafe(uiSlotsJson(std::string{}));
  pushEvent("musicxx.ui.slots", pluginId, changed.dump());
  return PLUGINXX_RESULT_OK;
}

int32_t MusicxxHostManager::listUiSlots(MusicxxHostInstance *inst,
                                        std::string &outJson) {
  (void)inst;
  outJson = uiSlotsJson(std::string{});
  return PLUGINXX_RESULT_OK;
}

/* ==================== 生成与推送 ==================== */

MusicxxHostManager::UiContent *MusicxxHostManager::findUiContent(
    std::string_view fullId) {
  return uiRegistry_.findContent(fullId);
}

int32_t MusicxxHostManager::requestUiContent(std::string_view contentId,
                                             std::string_view contextJson,
                                             int64_t *outRequestId) {
  const std::string fullId{contentId};
  if (fullId.empty()) {
    return PLUGINXX_RESULT_ERROR_ARG;
  }
  int64_t requestId = 0;
  const int32_t acceptRc = acceptRequest("ui.request", &requestId);
  if (acceptRc != PLUGINXX_RESULT_OK) {
    return acceptRc;
  }
  const std::string ctx{contextJson.empty() ? "{}" : contextJson};
  auto self = shared_from_this();
  /// 注册表归框架线程; 生成函数投到插件执行线程 (原生) / JS 线程 (JS)
  asio::post(ctx_->io, [self, requestId, fullId, ctx]() {
    if (nullptr == self->findUiContent(fullId)) {
      self->completeRequest(
          requestId,
          RequestOutcome::fail(PLUGINXX_RESULT_ERROR_NOT_FOUND,
                               "no such content (" + fullId + ")", "not_found"));
      return;
    }
    self->runUiGeneration(
        fullId, ctx,
        [self, requestId, fullId](std::string jsonText, std::string error) {
          // 写注册表与内容运行时、推 `musicxx.ui.content`, 再用同一条载荷结掉请求
          const std::string payload =
              self->completeUiGeneration(fullId, jsonText, error);
          if (!error.empty()) {
            self->completeRequest(requestId,
                                  RequestOutcome::fail(PLUGINXX_RESULT_ERROR_STATE,
                                                       error, "ui_failed"));
            return;
          }
          if (payload.empty()) {
            self->completeRequest(
                requestId,
                RequestOutcome::fail(
                    PLUGINXX_RESULT_ERROR_NOT_FOUND,
                    "the plugin removed this content (" + fullId + ")",
                    "not_found"));
            return;
          }
          self->completeRequest(requestId, RequestOutcome::ok(payload));
        });
  });
  if (outRequestId) {
    *outRequestId = requestId;
  }
  return PLUGINXX_RESULT_OK;
}


/* ==================== 内容运行时 (共享库 cxx_pluginxx_ui_host) ==================== */

namespace {

/// 内容输入变量的取值：在广播表取值之上多一步变量 id → 频道 id 的换算
///
/// 与能力同名的界面变量（`musicxx.player.volume` / `musicxx.player.speed` /
/// `musicxx.player.pitch` / `musicxx.app.foreground`）不能占频道：派发入口会把这种 id
/// 当成能力。它们的值由主程序发到内部频道 `musicxx.value.<名字>`，生成内容的 `inputs`
/// 里写的仍然是变量 id，所以读 / 订阅都按生成的映射表（`capability_ids.g.h`）换过去。
class UiContentVariables final : public pluginxx::ui::ContentVariableReader {
public:
  explicit UiContentVariables(
      std::shared_ptr<pluginxx::BroadcastRegistry> registry)
      : base_(std::move(registry)) {}

  std::optional<utilxx_base::Json>
  read(std::string_view id, const pluginxx::ui::UiScope *scope) const override {
    return base_.read(channelOf(id), scope);
  }

  void watch(std::string_view id) override { base_.watch(channelOf(id)); }

  void unwatch(std::string_view id) override { base_.unwatch(channelOf(id)); }

  void watchMany(const std::vector<std::string> &ids) override {
    base_.watchMany(channelsOf(ids));
  }

  void unwatchMany(const std::vector<std::string> &ids) override {
    base_.unwatchMany(channelsOf(ids));
  }

private:
  /// 变量 id → 广播频道 id（没有映射就是它自己；映射表里的字符串是静态字面量）
  static std::string_view channelOf(std::string_view id) {
    if (id.empty() || id.rfind("musicxx.", 0) != 0) {
      return id; ///< `scope:` 与插件频道不是界面变量
    }
    const std::string text{id};
    const char *channel = musicxxUiValueChannelOf(text.c_str());
    return channel != nullptr ? std::string_view{channel} : id;
  }

  static std::vector<std::string> channelsOf(const std::vector<std::string> &ids) {
    std::vector<std::string> out;
    out.reserve(ids.size());
    for (const std::string &id : ids) {
      const std::string_view channel = channelOf(id);
      out.emplace_back(channel);
    }
    return out;
  }

  pluginxx::ui::BroadcastContentVariables base_;
};

} // namespace

void MusicxxHostManager::notifyUiVariableChanged(const std::string &topic) {
  if (!uiHost_) {
    return;
  }
  uiHost_->notifyVariableChanged(topic);
  // 内部频道（`musicxx.value.*`）代表一个界面变量：内容声明的是变量 id，也要通知到
  const char *variable = musicxxUiValueVariableOf(topic.c_str());
  if (variable != nullptr) {
    uiHost_->notifyVariableChanged(variable);
  }
}

pluginxx::ui::ContentHost &MusicxxHostManager::uiHost() {
  if (uiHost_) {
    return *uiHost_;
  }
  if (!uiContentVariables_) {
    // 变量取主程序广播表的当前值（全局变量都发到广播表里）；`scope:` 走运行时给的作用域
    uiContentVariables_ = std::make_unique<UiContentVariables>(broadcasts());
  }
  pluginxx::ui::ContentHost::Options options;
  options.registry = &uiRegistry_;
  options.slotOf = [this](std::string_view slot) { return uiSlotInfoOf(slot); };
  options.variables = uiContentVariables_.get();
  options.log = [](std::string_view message) {
    XX_LOGD("[musicxx_ext] ui runtime: {}", message);
  };
  options.generate = [this](const pluginxx::ui::ContentRequest &request,
                            pluginxx::ui::ContentHost::CompleteFn complete) {
    // 共享层给的 complete 内部就是 `uiHost().completeGeneration(...)`:
    // 这里统一走 completeUiGeneration（它先调同一个入口写结果，再推
    // `musicxx.ui.content` 事件）
    (void)complete;
    const std::string itemId = request.itemId;
    runUiGeneration(itemId, request.context.dump(),
                    [this, itemId](std::string jsonText, std::string error) {
                      (void)completeUiGeneration(itemId, jsonText, error);
                    });
  };
  options.schedulePump = [this](std::int64_t dueMs) { armUiPumpTimer(dueMs); };
  uiHost_ = std::make_unique<pluginxx::ui::ContentHost>(std::move(options));
  return *uiHost_;
}

std::optional<pluginxx::ui::SlotInfo> MusicxxHostManager::uiSlotInfoOf(
    std::string_view slot) const {
  std::string kind;
  if (const pluginxx::host::UiSlotDecl *known = knownSlotById(slot);
      known != nullptr) {
    kind = known->kind;
  } else if (const auto it = uiRegistry_.pluginSlots().find(slot);
             it != uiRegistry_.pluginSlots().end()) {
    kind = it->second.kind;
  }
  if (kind.empty()) {
    return std::nullopt;
  }
  pluginxx::ui::SlotInfo info;
  info.kind = kind;
  // 能不能嵌在别的界面里: 与 Dart 的 SlotSpec.nestable 同一套规则
  info.nestable = kind == "insert" || kind == "replace";
  // 同一时刻是不是只画一份（insert 可以有多个）
  info.single = kind != "insert";
  return info;
}

void MusicxxHostManager::armUiPumpTimer(std::int64_t dueMs) {
  if (!ctx_) {
    return;
  }
  if (dueMs < 0) {
    dueMs = 0;
  }
  if (!uiPumpTimer_) {
    uiPumpTimer_ = std::make_shared<asio::steady_timer>(ctx_->io);
  }
  uiPumpTimer_->expires_after(std::chrono::milliseconds{dueMs});
  // 弱引用: 管理器销毁之后定时器到点不再做事
  std::weak_ptr<MusicxxHostManager> weak = weak_from_this();
  uiPumpTimer_->async_wait([weak](const utilxx_base::AsioErrorCode &ec) {
    if (ec) {
      return; ///< 被新的到期时间顶掉，或框架收尾时取消
    }
    auto self = weak.lock();
    if (!self || !self->uiHost_) {
      return;
    }
    // pump 之后共享层会按"还差多久"再排一次定时器
    self->uiHost_->pump();
  });
}

void MusicxxHostManager::runUiGeneration(const std::string &fullId,
                                         std::string contextJson,
                                         UiGenerateDone done) {
  const std::string ctx =
      contextJson.empty() ? std::string{"{}"} : std::move(contextJson);
  // 记住最近一次给的变量: 插件的 `slot.update` 让这份内容重生成时用同一份
  // (用空 context 生成会让依赖变量的内容退回"没有变量"的样子)
  uiLastContext_[fullId] = ctx;
  const UiContent *content = findUiContent(fullId);
  if (content == nullptr) {
    finishUiGeneration(fullId, std::string{},
                       std::string{"no such content (" + fullId + ")"},
                       std::move(done));
    return;
  }
  // 详细日志（只有调试模式才记）：哪份内容被请求、带了多大的上下文
  XX_LOGD("[musicxx_ext] ui content `{}` requested (fromJs={}, context={}B)",
          fullId, content->fromJs, ctx.size());
  /// JS 插件的生成函数在 JS 线程执行: 框架线程只投递、不等结果
  ///
  /// 为什么不能同步等: JS 线程此刻可能在等一个应用能力的结果 (框架线程又在等它
  /// 就是互锁), 而生成函数是插件作者写的普通函数, 不能在别的线程上直接调它。
  if (content->fromJs) {
    auto engine = jsEngine();
    if (!engine) {
      finishUiGeneration(fullId, std::string{},
                         std::string{"the JS runtime is unavailable"},
                         std::move(done));
      return;
    }
    const std::string instanceName = content->plugin;
    auto self = shared_from_this();
    engine->requestUiContent(
        instanceName, fullId, ctx,
        [self, fullId, done = std::move(done)](std::string json,
                                               std::string error) mutable {
          /// 回到框架线程再写注册表 (推送与 rev 都只在那条线程)
          asio::post(self->ctx_->io,
                     [self, fullId, json = std::move(json),
                      error = std::move(error),
                      done = std::move(done)]() mutable {
                       self->finishUiGeneration(fullId, std::move(json),
                                                std::move(error),
                                                std::move(done));
                     });
        });
    return;
  }
  /// 原生插件的生成函数也是异步操作契约: 参数在这里复制, 插件可以同步完成,
  /// 也可以先返回、稍后再调 notify (协程里 await 别的东西)。完成一律回到框架线程,
  /// 只写注册表, 不碰插件状态。
  ///
  /// 生成函数靠实例的 host 视图干活（取变量 / 记日志 / 回调工具）:
  /// 实例不在或已停用时不能把空 host 交给插件，直接给这次请求一个失败结果。
  auto instance = resolveInstance(content->plugin);
  if (!instance || !instance->enabled) {
    finishUiGeneration(fullId, std::string{},
                       std::string{"the plugin instance is unavailable"},
                       std::move(done));
    return;
  }
  const PluginxxHost *host = instance->hostView();
  auto self = shared_from_this();
  auto context = std::make_shared<std::string>(ctx);
  // 一次生成的共享状态: 同步的 notify、晚到的 notify、异常与非空 error_out
  // 都经它收尾, 只有第一次生效 (共享库 ui_generate.h)
  auto state = std::make_shared<pluginxx::host::UiGenerateState>();
  state->finish = [self, fullId, done = std::move(done)](
                      int32_t status, std::string_view payload) mutable {
    std::string text{payload};
    std::string error;
    if (status != PLUGINXX_OPERATOR_OK) {
      error =
          text.empty() ? std::string{"the generate function reported a failure"}
                       : text;
      text.clear();
    } else {
      bool parseOk = false;
      Json parsed = parseJsonSafe(text, &parseOk);
      if (!parseOk || !parsed.is_object()) {
        error = "the generate function did not return a JSON object";
        text.clear();
      }
    }
    asio::post(self->ctx_->io,
               [self, fullId, text = std::move(text),
                error = std::move(error), done = std::move(done)]() mutable {
                 self->finishUiGeneration(fullId, std::move(text),
                                          std::move(error), std::move(done));
               });
  };
  auto generate = content->spec.generate;
  void *userData = content->spec.user_data;
  /// 生成函数是插件代码: 只在**插件执行线程**上调用, 框架线程投递完就回去处理
  /// 注册表与事件 (慢的生成函数不会挡住别的请求)；经 dispatchToPlugin 带着
  /// 实例 lease 投递，实例正在关闭或执行器不可用时不会调到已卸载的生成函数。
  const bool dispatched = pluginxx::dispatchToPlugin(
      instance, "ui content " + fullId,
      [context, host, generate, userData, state]() {
        pluginxx::host::runUiGenerate(generate, host, userData, *context, state);
      });
  if (!dispatched) {
    // 没投出去就不会有回调：在这里把请求结束掉，不然调用方一直等
    finishUiGeneration(fullId, std::string{},
                       std::string{"the plugin executor is unavailable"},
                       std::move(done));
  }
}

void MusicxxHostManager::finishUiGeneration(const std::string &fullId,
                                            std::string jsonText,
                                            std::string error,
                                            UiGenerateDone done) {
  if (!done) {
    // 只要结果 (插件要求按槽位重生成): 直接写注册表与内容运行时、推事件
    (void)completeUiGeneration(fullId, jsonText, error);
    return;
  }
  done(std::move(jsonText), std::move(error));
}

std::string MusicxxHostManager::completeUiGeneration(const std::string &fullId,
                                                     std::string_view jsonText,
                                                     std::string_view error) {
  std::string message{error};
  if (message.empty() && jsonText.empty()) {
    message = "the generate function answered nothing";
  }
  // 共享层写结果 (成功升 rev; 失败保留上一份内容并记原因) 并交给内容运行时
  uiHost().completeGeneration(fullId, jsonText, message);
  const UiContent *content = findUiContent(fullId);
  if (content == nullptr) {
    return {}; ///< 内容已撤销: 没有可推的结果
  }
  const std::string payload = uiContentPayloadJson(fullId, message);
  if (!payload.empty()) {
    pushEvent("musicxx.ui.content", content->pluginId, payload);
    // 详细日志（只有调试模式才记）：生成结果的版本、大小与错误
    XX_LOGD("[musicxx_ext] ui content `{}` generated (rev={}, json={}B, "
            "error={})",
            fullId, content->rev, jsonText.size(), message);
  }
  return payload;
}

std::string MusicxxHostManager::uiContentPayloadJson(
    std::string_view fullId, std::string_view error) const {
  const auto it = uiRegistry_.contents().find(fullId);
  if (it == uiRegistry_.contents().end()) {
    return {};
  }
  const UiContent &content = it->second;
  Json payload;
  payload["slot"] = content.slot;
  payload["id"] = content.fullId;
  // `short` 是新名字, `shortId` 留给还读旧名的渲染侧
  payload["shortId"] = content.id;
  payload["short"] = content.id;
  payload["plugin"] = content.pluginId;
  payload["rev"] = content.rev;
  if (!error.empty()) {
    payload["error"] = std::string{error};
  } else if (content.hasResult) {
    payload["json"] = parseJsonSafe(content.lastJson);
    if (!content.lastData.empty()) {
      payload["data"] = parseJsonSafe(content.lastData);
    }
  }
  return payload.dump();
}

/* ==================== 主程序侧: 槽位条目与变化推送 ==================== */

utilxx_base::Json MusicxxHostManager::uiSlotItemJson(
    const pluginxx::ui::ContentEntry &entry,
    const pluginxx::ui::ContentHost::Handle handle) {
  auto &host = uiHost();
  // 文档按这个挂载点句柄的作用域求值: 同一槽位多个挂载点各得各自的一份
  const pluginxx::ui::RenderedContent rendered = host.rendered(entry.itemId, handle);
  Json item;
  item["itemId"] = entry.itemId;
  item["plugin"] = entry.plugin;
  item["slot"] = entry.slot;
  if (const UiContent *content = uiRegistry_.findContent(entry.itemId);
      content != nullptr) {
    if (!content->title.empty()) {
      item["title"] = content->title;
    }
    if (!content->depict.empty()) {
      item["subtitle"] = content->depict;
    }
  }
  item["order"] = entry.order;
  item["seq"] = entry.seq;
  item["rev"] = rendered.rev;
  item["documentVersion"] = rendered.documentVersion;
  item["hasResult"] = rendered.hasResult;
  item["hasContent"] = rendered.hasContent;
  item["hasAnimation"] = rendered.hasAnimation;
  if (rendered.hasContent) {
    // 求值后的界面描述文本（`{"var": …}` / `$bind` / 插值都已换好值）
    item["json"] = rendered.json;
  }
  if (!rendered.data.empty()) {
    bool dataOk = false;
    Json data = parseJsonSafe(rendered.data, &dataOk);
    if (dataOk) {
      item["data"] = std::move(data);
    }
  }
  if (rendered.hasError) {
    item["error"] = rendered.error;
  }
  return item;
}

void MusicxxHostManager::markUiSlotDirty(const std::string &slot) {
  if (slot.empty()) {
    return;
  }
  uiDirtySlots_.insert(slot);
  if (uiSlotFlushPosted_) {
    return;
  }
  uiSlotFlushPosted_ = true;
  auto self = shared_from_this();
  // 同一条处理里的多次通知合并到下一次事件循环再推
  asio::post(ctx_->io, [self]() { self->flushUiSlotEvents(); });
}

void MusicxxHostManager::flushUiSlotEvents() {
  uiSlotFlushPosted_ = false;
  if (!uiHost_ || uiDirtySlots_.empty()) {
    uiDirtySlots_.clear();
    return;
  }
  std::set<std::string, std::less<>> dirty;
  dirty.swap(uiDirtySlots_);
  for (const std::string &slot : dirty) {
    if (!uiHost_->isActive(slot)) {
      continue; ///< 没激活的槽位不推（下次激活会给整份快照）
    }
    const auto listIt = uiSlotHandles_.find(slot);
    if (listIt == uiSlotHandles_.end() || listIt->second.empty()) {
      continue;
    }
    // 每个挂载点句柄按自己的作用域各算一份条目: 同一槽位的多个挂载点互不影响
    const std::vector<std::uint64_t> handles = listIt->second;
    for (const std::uint64_t handle : handles) {
      const auto feedIt = uiHandleFeeds_.find(handle);
      if (feedIt == uiHandleFeeds_.end()) {
        continue;
      }
      UiHandleFeedState &feed = feedIt->second;
      std::map<std::string, std::string, std::less<>> next;
      Json items = Json::array();
      for (const pluginxx::ui::ContentEntry &entry : uiHost_->contents(slot)) {
        Json envelope = uiSlotItemJson(entry, handle);
        const std::string text = envelope.dump();
        next.emplace(entry.itemId, text);
        const auto previous = feed.items.find(entry.itemId);
        if (previous == feed.items.end() || previous->second != text) {
          items.push_back(std::move(envelope));
        }
      }
      Json removed = Json::array();
      for (const auto &[itemId, _] : feed.items) {
        if (next.find(itemId) == next.end()) {
          removed.push_back(itemId);
        }
      }
      if (items.empty() && removed.empty()) {
        continue; ///< 值变了但这份文档没变 (例如绑定的值没影响输出): 不推
      }
      ++feed.version;
      feed.items = std::move(next);
      Json event;
      event["handle"] = handle;
      event["slot"] = slot;
      event["slotVersion"] = feed.version;
      event["items"] = std::move(items);
      event["removed"] = std::move(removed);
      pushEvent("musicxx.ui.slot", "", event.dump());
    }
  }
}

/* ==================== 主程序侧: 槽位激活与内容查询 (op: ui.*) ==================== */

int32_t MusicxxHostManager::activateUiSlot(std::string_view argsJson,
                                           std::string &outJson) {
  bool parseOk = false;
  const Json args = parseJsonSafe(std::string{argsJson}, &parseOk);
  if (!parseOk || !args.is_object()) {
    return PLUGINXX_RESULT_ERROR_JSON;
  }
  if (!args.contains("slot") || !args["slot"].is_string()) {
    return PLUGINXX_RESULT_ERROR_ARG;
  }
  const std::string slot = slotFullName(args["slot"].get<std::string>());
  if (slot.empty()) {
    return PLUGINXX_RESULT_ERROR_ARG;
  }
  std::vector<std::string> ids;
  if (args.contains("ids") && args["ids"].is_array()) {
    for (const Json &item : args["ids"]) {
      if (item.is_string()) {
        ids.push_back(item.get<std::string>());
      }
    }
  }
  Json scopeArgs = (args.contains("args") && args["args"].is_object())
                       ? args["args"]
                       : Json::object();
  Json scopeValues = (args.contains("values") && args["values"].is_object())
                         ? args["values"]
                         : Json::object();
  int64_t parent = 0;
  if (args.contains("parent") && args["parent"].is_number_integer()) {
    parent = args["parent"].get<int64_t>();
  }
  auto &host = uiHost();
  const pluginxx::ui::ContentHost::Handle handle = host.activate(
      slot, ids, std::move(scopeArgs), std::move(scopeValues),
      static_cast<pluginxx::ui::ContentHost::Handle>(parent));
  uiHandleSlots_[static_cast<int64_t>(handle)] = slot;

  const bool valid = host.scopeValid(handle);
  Json items = Json::array();
  std::uint64_t version = 0;
  if (valid) {
    // 有效激活才有条目流: 无效句柄 (嵌套超限 / 循环 / 不能嵌) 不会订阅与请求
    UiHandleFeedState &feed = uiHandleFeeds_[handle];
    feed.slot = slot;
    feed.version = 1;
    version = feed.version;
    uiSlotHandles_[slot].push_back(handle);
    // 运行时通知这个槽位有变化 → 合并到下一次推 `musicxx.ui.slot`
    if (uiSlotListeners_.find(slot) == uiSlotListeners_.end()) {
      uiSlotListeners_[slot] = host.addSlotListener(slot, [this, slot]() {
        if (uiHost_ && uiHost_->isActive(slot)) {
          markUiSlotDirty(slot);
        }
      });
    }
    // 这次给这个句柄整份快照并记下来: 之后只推它变了的条目
    feed.items.clear();
    for (const pluginxx::ui::ContentEntry &entry : host.contents(slot)) {
      Json envelope = uiSlotItemJson(entry, handle);
      feed.items.emplace(entry.itemId, envelope.dump());
      items.push_back(std::move(envelope));
    }
  }
  Json out;
  out["handle"] = static_cast<int64_t>(handle);
  out["slot"] = slot;
  out["valid"] = valid;
  out["slotVersion"] = version;
  out["items"] = std::move(items);
  outJson = out.dump();
  return PLUGINXX_RESULT_OK;
}

int32_t MusicxxHostManager::deactivateUiSlot(int64_t handle) {
  if (!uiHost_) {
    return PLUGINXX_RESULT_OK;
  }
  std::string slot;
  const auto it = uiHandleSlots_.find(handle);
  if (it != uiHandleSlots_.end()) {
    slot = it->second;
    uiHandleSlots_.erase(it);
  }
  uiHost_->deactivate(
      static_cast<pluginxx::ui::ContentHost::Handle>(handle));
  if (!slot.empty()) {
    // 这个句柄的条目流没了; 槽位的最后一个句柄撤下时摘监听 (不推事件)
    uiHandleFeeds_.erase(static_cast<std::uint64_t>(handle));
    if (const auto listIt = uiSlotHandles_.find(slot);
        listIt != uiSlotHandles_.end()) {
      auto &handles = listIt->second;
      handles.erase(std::remove(handles.begin(), handles.end(),
                                static_cast<std::uint64_t>(handle)),
                    handles.end());
      if (handles.empty()) {
        uiSlotHandles_.erase(listIt);
        uiDirtySlots_.erase(slot);
        if (const auto listenIt = uiSlotListeners_.find(slot);
            listenIt != uiSlotListeners_.end()) {
          uiHost_->removeSlotListener(slot, listenIt->second);
          uiSlotListeners_.erase(listenIt);
        }
      }
    }
  }
  return PLUGINXX_RESULT_OK;
}

int32_t MusicxxHostManager::updateUiScope(int64_t handle,
                                          std::string_view argsJson,
                                          std::string &outJson) {
  auto &host = uiHost();
  Json parsed;
  if (!argsJson.empty()) {
    bool parseOk = false;
    parsed = parseJsonSafe(std::string{argsJson}, &parseOk);
    if (!parseOk || !parsed.is_object()) {
      return PLUGINXX_RESULT_ERROR_JSON;
    }
  }
  const auto scopeHandle =
      static_cast<pluginxx::ui::ContentHost::Handle>(handle);
  const pluginxx::ui::UiScope *scope = host.scopeOf(scopeHandle);
  Json scopeArgs = scope != nullptr ? scope->args : Json::object();
  Json scopeValues = scope != nullptr ? scope->values : Json::object();
  if (parsed.contains("args")) {
    if (!parsed["args"].is_object()) {
      return PLUGINXX_RESULT_ERROR_ARG;
    }
    scopeArgs = parsed["args"];
  }
  if (parsed.contains("values")) {
    if (!parsed["values"].is_object()) {
      return PLUGINXX_RESULT_ERROR_ARG;
    }
    scopeValues = parsed["values"];
  }
  Json out;
  out["valid"] = host.updateScope(scopeHandle, scopeArgs, scopeValues);
  outJson = out.dump();
  return PLUGINXX_RESULT_OK;
}

int32_t MusicxxHostManager::selectUiContent(std::string_view slot,
                                            std::string_view itemId,
                                            std::string &outJson) {
  const std::string slotId = slotFullName(slot);
  if (slotId.empty()) {
    return PLUGINXX_RESULT_ERROR_ARG;
  }
  std::string selected;
  if (!itemId.empty()) {
    selected = std::string{itemId};
    // 允许传短名: 在这个槽位的候选里找到对应的全名
    if (selected.rfind("plugin.", 0) != 0) {
      const auto regs = uiHost().registrations(slotId);
      for (const auto &reg : regs) {
        if (reg.id == selected || reg.itemId == selected) {
          selected = reg.itemId;
          break;
        }
      }
    }
  }
  uiHost().setSelected(slotId, selected);
  Json out;
  out["slot"] = slotId;
  out["selected"] = selected;
  outJson = out.dump();
  return PLUGINXX_RESULT_OK;
}

int32_t MusicxxHostManager::setUiRoute(std::string_view slot,
                                       std::string_view route,
                                       std::string &outJson) {
  const std::string slotId = slotFullName(slot);
  if (slotId.empty()) {
    return PLUGINXX_RESULT_ERROR_ARG;
  }
  uiHost().setRoute(slotId, route);
  Json out;
  out["slot"] = slotId;
  out["route"] = std::string{route};
  outJson = out.dump();
  return PLUGINXX_RESULT_OK;
}

int32_t MusicxxHostManager::listUiRegistrations(std::string_view slot,
                                                std::string &outJson) {
  const std::string slotId = slotFullName(slot);
  if (slotId.empty()) {
    return PLUGINXX_RESULT_ERROR_ARG;
  }
  const auto regs = uiHost().registrations(slotId);
  Json array = Json::array();
  for (const pluginxx::ui::ContentRegistration &reg : regs) {
    Json item;
    item["itemId"] = reg.itemId;
    item["plugin"] = reg.plugin;
    item["slot"] = reg.slot;
    if (!reg.title.empty()) {
      item["title"] = reg.title;
    }
    if (!reg.subtitle.empty()) {
      item["subtitle"] = reg.subtitle;
    }
    if (!reg.routes.empty()) {
      Json routes = Json::array();
      for (const std::string &route : reg.routes) {
        routes.push_back(route);
      }
      item["routes"] = std::move(routes);
    }
    item["order"] = reg.order;
    item["seq"] = reg.seq;
    item["minIntervalMs"] = reg.minIntervalMs;
    Json inputs = Json::array();
    for (const std::string &input : reg.inputs) {
      inputs.push_back(input);
    }
    item["inputs"] = std::move(inputs);
    const UiContent *content = uiRegistry_.findContent(reg.itemId);
    item["rev"] = content != nullptr ? content->rev : 0;
    array.push_back(std::move(item));
  }
  outJson = array.dump();
  return PLUGINXX_RESULT_OK;
}

int32_t MusicxxHostManager::requestUiUpdate(std::string_view slot,
                                            std::string_view idsJson,
                                            std::string &outJson) {
  const std::string slotId = slotFullName(slot);
  if (slotId.empty()) {
    return PLUGINXX_RESULT_ERROR_ARG;
  }
  std::vector<std::string> ids;
  const std::string text{idsJson};
  if (!text.empty()) {
    bool parseOk = false;
    const Json parsed = parseJsonSafe(text, &parseOk);
    if (!parseOk || !parsed.is_array()) {
      return PLUGINXX_RESULT_ERROR_ARG;
    }
    const auto regs = uiHost().registrations(slotId);
    for (const Json &item : parsed) {
      if (!item.is_string()) {
        return PLUGINXX_RESULT_ERROR_ARG;
      }
      const std::string raw = item.get<std::string>();
      std::string full = raw;
      if (raw.rfind("plugin.", 0) != 0) {
        for (const auto &reg : regs) {
          if (reg.id == raw) {
            full = reg.itemId;
            break;
          }
        }
      }
      ids.push_back(std::move(full));
    }
  }
  uiHost().requestUpdate(slotId, ids);
  outJson.clear();
  return PLUGINXX_RESULT_OK;
}

/* ==================== 序列化与摘除 ==================== */

std::string MusicxxHostManager::uiItemsJson(const std::string &pluginId) const {
  return uiRegistry_.entriesJson(pluginId);
}

std::string MusicxxHostManager::uiContentsJson(
    const std::string &pluginId) const {
  return uiRegistry_.contentsJson(pluginId);
}

std::string MusicxxHostManager::uiSlotsJson(const std::string &pluginId) const {
  return uiRegistry_.slotsJson(catalogOf(), pluginId);
}

const pluginxx::host::UiSlotCatalog &MusicxxHostManager::uiSlotCatalog() const {
  return catalogOf();
}

void MusicxxHostManager::detachUiEntries(const std::string &instanceName) {
  const std::string pluginId = pluginIdOf(instanceName);
  // 摘除前先记下它名下的内容 id: 摘完之后就查不到了, 而事件要给出被删的那几条
  std::vector<std::string> removedContents;
  for (const auto &[fullId, content] : uiRegistry_.contents()) {
    if (content.plugin == instanceName) {
      removedContents.push_back(fullId);
    }
  }
  const pluginxx::host::UiDetachResult removed =
      uiRegistry_.detachOwner(instanceName);
  if (uiHost_) {
    // 运行时里的注册与缓存一起撤掉: 插件停用 / 卸载后不能再请求它的内容
    uiHost_->detachPlugin(pluginId);
  }
  if (removed.entries) {
    Json changed;
    changed["action"] = "detach";
    changed["id"] = pluginId;
    changed["items"] = parseJsonSafe(uiItemsJson(pluginId));
    pushEvent("musicxx.ui.changed", pluginId, changed.dump());
  }
  if (removed.contents) {
    // 这些内容已经没了: 记住的变量一起清掉
    const std::string prefix = "plugin." + pluginId + ".";
    for (auto it = uiLastContext_.begin(); it != uiLastContext_.end();) {
      if (it->first.rfind(prefix, 0) == 0) {
        it = uiLastContext_.erase(it);
      } else {
        ++it;
      }
    }
    Json changed;
    changed["action"] = "detach";
    changed["id"] = pluginId;
    Json ids = Json::array();
    for (const std::string &id : removedContents) {
      ids.push_back(id);
    }
    changed["removed"] = std::move(ids);
    pushEvent("musicxx.ui.contents", pluginId, changed.dump());
  }
  if (removed.slots) {
    Json changed;
    changed["action"] = "detach";
    changed["id"] = pluginId;
    changed["slots"] = parseJsonSafe(uiSlotsJson(std::string{}));
    pushEvent("musicxx.ui.slots", pluginId, changed.dump());
  }
}

/* ==================== C ABI: musicxx.ui 表 ==================== */

/* ==================== `musicxx.ui` 表的 C ABI 入口 ==================== */
//
// 每个成员都是异步操作契约: 参数在这一层复制成自有字符串 (借用视图在排队执行时可能
// 已经失效), 工作体在框架 IO 线程上跑, 结果经完成回调恰好一次交回。

namespace {

std::string uiViewToString(const PluginxxStringView &view) {
  if (!view.data || view.size == 0) {
    return {};
  }
  return std::string{view.data, static_cast<size_t>(view.size)};
}

PluginxxStringView uiViewOf(const std::string &text) {
  return PluginxxStringView{text.data(), static_cast<uint64_t>(text.size())};
}

/// 表成员的业务失败原因 (kit 与脚本看到的就是这段文本)
const char *uiReasonOf(int32_t rc) {
  switch (rc) {
  case PLUGINXX_RESULT_ERROR_ARG:
    return "arg";
  case PLUGINXX_RESULT_ERROR_PERMISSION:
    return "namespace";
  case PLUGINXX_RESULT_ERROR_NOT_DECLARED:
  case PLUGINXX_RESULT_ERROR_NOT_FOUND:
    return "not_found";
  case PLUGINXX_RESULT_ERROR_NO_VALUE:
    return "no_value";
  case PLUGINXX_RESULT_ERROR_ENDED:
    return "ended";
  default:
    return "state";
  }
}

/// 业务失败统一抛 [pluginxx::TableOpError]: 由 startTableOp 转成 FAILED + 原因
[[noreturn]] void throwUiFailure(const char *what, int32_t rc) {
  throw pluginxx::TableOpError(std::string{what} + ": " + uiReasonOf(rc));
}

PluginxxOperatorHandle *PLUGINXX_CALL xx_ui_register_entry(
    const PluginxxHost *host, const MusicxxPluginUIEntrySpec *spec,
    PluginxxOperatorCallback cb, void *cbUd, PluginxxString *errorOut) {
  if (!spec) {
    pluginxx::detail::setErrorString(errorOut, "register_entry: missing spec");
    return nullptr;
  }
  auto call =
      pluginxx::enterPluginHost<MusicxxHostInstance, MusicxxHostManager>(host);
  if (!call.ok()) {
    pluginxx::detail::setErrorString(errorOut,
                                     "register_entry: host is unavailable");
    return nullptr;
  }
  const std::string itemId = uiViewToString(spec->item_id);
  const std::string type = uiViewToString(spec->type);
  const std::string data = uiViewToString(spec->data_json);
  const int32_t order = spec->order;
  const int32_t flags = spec->flags;
  return pluginxx::startTableOp(
      call.manager(), cb, cbUd, errorOut, "musicxx.ui.register_entry",
      [call, itemId, type, data, order, flags]() -> std::string {
        MusicxxPluginUIEntrySpec owned{};
        owned.version = 1;
        owned.struct_size = sizeof(MusicxxPluginUIEntrySpec);
        owned.item_id = uiViewOf(itemId);
        owned.type = uiViewOf(type);
        owned.data_json = uiViewOf(data);
        owned.order = order;
        owned.flags = flags;
        const int32_t rc =
            call.manager()->registerUiEntry(call.instance(), owned);
        if (rc != PLUGINXX_RESULT_OK) {
          throwUiFailure("register_entry", rc);
        }
        return std::string{};
      });
}

PluginxxOperatorHandle *PLUGINXX_CALL xx_ui_unregister_entry(
    const PluginxxHost *host, const PluginxxStringView *itemId,
    PluginxxOperatorCallback cb, void *cbUd, PluginxxString *errorOut) {
  if (!itemId || !itemId->data) {
    pluginxx::detail::setErrorString(errorOut,
                                     "unregister_entry: missing item id");
    return nullptr;
  }
  auto call =
      pluginxx::enterPluginHost<MusicxxHostInstance, MusicxxHostManager>(host);
  if (!call.ok()) {
    pluginxx::detail::setErrorString(errorOut,
                                     "unregister_entry: host is unavailable");
    return nullptr;
  }
  const std::string id = uiViewToString(*itemId);
  return pluginxx::startTableOp(
      call.manager(), cb, cbUd, errorOut, "musicxx.ui.unregister_entry",
      [call, id]() -> std::string {
        const int32_t rc =
            call.manager()->unregisterUiEntry(call.instance(), id);
        if (rc != PLUGINXX_RESULT_OK) {
          throwUiFailure("unregister_entry", rc);
        }
        return std::string{};
      });
}

PluginxxOperatorHandle *PLUGINXX_CALL xx_ui_list_entries(
    const PluginxxHost *host, PluginxxOperatorCallback cb, void *cbUd,
    PluginxxString *errorOut) {
  auto call =
      pluginxx::enterPluginHost<MusicxxHostInstance, MusicxxHostManager>(
          host, /*allowClosing=*/true);
  if (!call.ok()) {
    pluginxx::detail::setErrorString(errorOut,
                                     "list_entries: host is unavailable");
    return nullptr;
  }
  return pluginxx::startTableOp(
      call.manager(), cb, cbUd, errorOut, "musicxx.ui.list_entries",
      [call]() -> std::string {
        std::string json;
        const int32_t rc =
            call.manager()->listUiEntries(call.instance(), json);
        if (rc != PLUGINXX_RESULT_OK) {
          throwUiFailure("list_entries", rc);
        }
        return json;
      });
}

PluginxxOperatorHandle *PLUGINXX_CALL xx_ui_register_content(
    const PluginxxHost *host, const MusicxxPluginUIContentSpec *spec,
    PluginxxOperatorCallback cb, void *cbUd, PluginxxString *errorOut) {
  if (!spec) {
    pluginxx::detail::setErrorString(errorOut,
                                     "register_content: missing spec");
    return nullptr;
  }
  auto call =
      pluginxx::enterPluginHost<MusicxxHostInstance, MusicxxHostManager>(host);
  if (!call.ok()) {
    pluginxx::detail::setErrorString(errorOut,
                                     "register_content: host is unavailable");
    return nullptr;
  }
  const std::string id = uiViewToString(spec->id);
  const std::string slot = uiViewToString(spec->slot);
  const std::string title = uiViewToString(spec->title);
  const std::string depict = uiViewToString(spec->depict);
  const std::string routes = uiViewToString(spec->routes_json);
  const std::string deps = uiViewToString(spec->deps_json);
  const int32_t order = spec->order;
  const int32_t minIntervalMs = spec->min_interval_ms;
  const int32_t flags = spec->flags;
  auto generate = spec->generate;
  void *userData = spec->user_data;
  return pluginxx::startTableOp(
      call.manager(), cb, cbUd, errorOut, "musicxx.ui.register_content",
      [call, id, slot, title, depict, routes, deps, order, minIntervalMs, flags,
       generate, userData]() -> std::string {
        MusicxxPluginUIContentSpec owned{};
        owned.version = 1;
        owned.struct_size = sizeof(MusicxxPluginUIContentSpec);
        owned.id = uiViewOf(id);
        owned.slot = uiViewOf(slot);
        owned.title = uiViewOf(title);
        owned.depict = uiViewOf(depict);
        owned.routes_json = uiViewOf(routes);
        owned.deps_json = uiViewOf(deps);
        owned.order = order;
        owned.min_interval_ms = minIntervalMs;
        owned.flags = flags;
        owned.generate = generate;
        owned.user_data = userData;
        const int32_t rc =
            call.manager()->registerUiContent(call.instance(), owned);
        if (rc != PLUGINXX_RESULT_OK) {
          throwUiFailure("register_content", rc);
        }
        return std::string{};
      });
}

PluginxxOperatorHandle *PLUGINXX_CALL xx_ui_unregister_content(
    const PluginxxHost *host, const PluginxxStringView *contentId,
    PluginxxOperatorCallback cb, void *cbUd, PluginxxString *errorOut) {
  if (!contentId || !contentId->data) {
    pluginxx::detail::setErrorString(errorOut,
                                     "unregister_content: missing content id");
    return nullptr;
  }
  auto call =
      pluginxx::enterPluginHost<MusicxxHostInstance, MusicxxHostManager>(host);
  if (!call.ok()) {
    pluginxx::detail::setErrorString(
        errorOut, "unregister_content: host is unavailable");
    return nullptr;
  }
  const std::string id = uiViewToString(*contentId);
  return pluginxx::startTableOp(
      call.manager(), cb, cbUd, errorOut, "musicxx.ui.unregister_content",
      [call, id]() -> std::string {
        const int32_t rc =
            call.manager()->unregisterUiContent(call.instance(), id);
        if (rc != PLUGINXX_RESULT_OK) {
          throwUiFailure("unregister_content", rc);
        }
        return std::string{};
      });
}

PluginxxOperatorHandle *PLUGINXX_CALL xx_ui_push_content(
    const PluginxxHost *host, const PluginxxStringView *contentId,
    const PluginxxStringView *contentJson, PluginxxOperatorCallback cb,
    void *cbUd, PluginxxString *errorOut) {
  if (!contentId || !contentId->data) {
    pluginxx::detail::setErrorString(errorOut,
                                     "push_content: missing content id");
    return nullptr;
  }
  auto call =
      pluginxx::enterPluginHost<MusicxxHostInstance, MusicxxHostManager>(host);
  if (!call.ok()) {
    pluginxx::detail::setErrorString(errorOut,
                                     "push_content: host is unavailable");
    return nullptr;
  }
  const std::string id = uiViewToString(*contentId);
  const std::string json =
      contentJson ? uiViewToString(*contentJson) : std::string{};
  return pluginxx::startTableOp(
      call.manager(), cb, cbUd, errorOut, "musicxx.ui.push_content",
      [call, id, json]() -> std::string {
        const int32_t rc =
            call.manager()->pushUiContent(call.instance(), id, json);
        if (rc != PLUGINXX_RESULT_OK) {
          throwUiFailure("push_content", rc);
        }
        return std::string{};
      });
}

PluginxxOperatorHandle *PLUGINXX_CALL xx_ui_list_contents(
    const PluginxxHost *host, PluginxxOperatorCallback cb, void *cbUd,
    PluginxxString *errorOut) {
  auto call =
      pluginxx::enterPluginHost<MusicxxHostInstance, MusicxxHostManager>(
          host, /*allowClosing=*/true);
  if (!call.ok()) {
    pluginxx::detail::setErrorString(errorOut,
                                     "list_contents: host is unavailable");
    return nullptr;
  }
  return pluginxx::startTableOp(
      call.manager(), cb, cbUd, errorOut, "musicxx.ui.list_contents",
      [call]() -> std::string {
        std::string json;
        const int32_t rc =
            call.manager()->listUiContents(call.instance(), json);
        if (rc != PLUGINXX_RESULT_OK) {
          throwUiFailure("list_contents", rc);
        }
        return json;
      });
}

PluginxxOperatorHandle *PLUGINXX_CALL xx_ui_update_slot(
    const PluginxxHost *host, const PluginxxStringView *slot,
    const PluginxxStringView *idsJson, PluginxxOperatorCallback cb, void *cbUd,
    PluginxxString *errorOut) {
  if (!slot || !slot->data) {
    pluginxx::detail::setErrorString(errorOut, "update_slot: missing slot");
    return nullptr;
  }
  auto call =
      pluginxx::enterPluginHost<MusicxxHostInstance, MusicxxHostManager>(host);
  if (!call.ok()) {
    pluginxx::detail::setErrorString(errorOut,
                                     "update_slot: host is unavailable");
    return nullptr;
  }
  const std::string slotId = uiViewToString(*slot);
  const std::string ids = idsJson ? uiViewToString(*idsJson) : std::string{};
  return pluginxx::startTableOp(
      call.manager(), cb, cbUd, errorOut, "musicxx.ui.update_slot",
      [call, slotId, ids]() -> std::string {
        const int32_t rc =
            call.manager()->updateUiSlot(call.instance(), slotId, ids);
        if (rc != PLUGINXX_RESULT_OK) {
          throwUiFailure("update_slot", rc);
        }
        return std::string{};
      });
}

PluginxxOperatorHandle *PLUGINXX_CALL xx_ui_define_slot(
    const PluginxxHost *host, const MusicxxPluginUISlotSpec *spec,
    PluginxxOperatorCallback cb, void *cbUd, PluginxxString *errorOut) {
  if (!spec) {
    pluginxx::detail::setErrorString(errorOut, "define_slot: missing spec");
    return nullptr;
  }
  auto call =
      pluginxx::enterPluginHost<MusicxxHostInstance, MusicxxHostManager>(host);
  if (!call.ok()) {
    pluginxx::detail::setErrorString(errorOut,
                                     "define_slot: host is unavailable");
    return nullptr;
  }
  const std::string id = uiViewToString(spec->id);
  const std::string kind = uiViewToString(spec->kind);
  const int32_t flags = spec->flags;
  return pluginxx::startTableOp(
      call.manager(), cb, cbUd, errorOut, "musicxx.ui.define_slot",
      [call, id, kind, flags]() -> std::string {
        MusicxxPluginUISlotSpec owned{};
        owned.version = 1;
        owned.struct_size = sizeof(MusicxxPluginUISlotSpec);
        owned.id = uiViewOf(id);
        owned.kind = uiViewOf(kind);
        owned.flags = flags;
        const int32_t rc =
            call.manager()->defineUiSlot(call.instance(), owned);
        if (rc != PLUGINXX_RESULT_OK) {
          throwUiFailure("define_slot", rc);
        }
        return std::string{};
      });
}

PluginxxOperatorHandle *PLUGINXX_CALL xx_ui_undefine_slot(
    const PluginxxHost *host, const PluginxxStringView *slot,
    PluginxxOperatorCallback cb, void *cbUd, PluginxxString *errorOut) {
  if (!slot || !slot->data) {
    pluginxx::detail::setErrorString(errorOut, "undefine_slot: missing slot");
    return nullptr;
  }
  auto call =
      pluginxx::enterPluginHost<MusicxxHostInstance, MusicxxHostManager>(host);
  if (!call.ok()) {
    pluginxx::detail::setErrorString(errorOut,
                                     "undefine_slot: host is unavailable");
    return nullptr;
  }
  const std::string id = uiViewToString(*slot);
  return pluginxx::startTableOp(
      call.manager(), cb, cbUd, errorOut, "musicxx.ui.undefine_slot",
      [call, id]() -> std::string {
        const int32_t rc =
            call.manager()->undefineUiSlot(call.instance(), id);
        if (rc != PLUGINXX_RESULT_OK) {
          throwUiFailure("undefine_slot", rc);
        }
        return std::string{};
      });
}

PluginxxOperatorHandle *PLUGINXX_CALL xx_ui_list_slots(
    const PluginxxHost *host, PluginxxOperatorCallback cb, void *cbUd,
    PluginxxString *errorOut) {
  auto call =
      pluginxx::enterPluginHost<MusicxxHostInstance, MusicxxHostManager>(
          host, /*allowClosing=*/true);
  if (!call.ok()) {
    pluginxx::detail::setErrorString(errorOut,
                                     "list_slots: host is unavailable");
    return nullptr;
  }
  return pluginxx::startTableOp(
      call.manager(), cb, cbUd, errorOut, "musicxx.ui.list_slots",
      [call]() -> std::string {
        std::string json;
        const int32_t rc = call.manager()->listUiSlots(call.instance(), json);
        if (rc != PLUGINXX_RESULT_OK) {
          throwUiFailure("list_slots", rc);
        }
        return json;
      });
}

PluginxxOperatorHandle *PLUGINXX_CALL xx_ui_notify(
    const PluginxxHost *host, const PluginxxStringView *messageJson,
    PluginxxOperatorCallback cb, void *cbUd, PluginxxString *errorOut) {
  if (!messageJson || !messageJson->data) {
    pluginxx::detail::setErrorString(errorOut, "notify: missing message");
    return nullptr;
  }
  auto call =
      pluginxx::enterPluginHost<MusicxxHostInstance, MusicxxHostManager>(host);
  if (!call.ok()) {
    pluginxx::detail::setErrorString(errorOut,
                                     "notify: host is unavailable");
    return nullptr;
  }
  const std::string message = uiViewToString(*messageJson);
  return pluginxx::startTableOp(
      call.manager(), cb, cbUd, errorOut, "musicxx.ui.notify",
      [call, message]() -> std::string {
        const int32_t rc = call.manager()->notifyUi(call.instance(), message);
        if (rc != PLUGINXX_RESULT_OK) {
          throwUiFailure("notify", rc);
        }
        return std::string{};
      });
}

const MusicxxPluginUIInterface g_interfaceUi = {
    /* version */ MUSICXX_PLUGIN_INTERFACE_UI_VERSION,
    /* struct_size */ sizeof(MusicxxPluginUIInterface),
    /* register_entry */ xx_ui_register_entry,
    /* unregister_entry */ xx_ui_unregister_entry,
    /* list_entries */ xx_ui_list_entries,
    /* register_content */ xx_ui_register_content,
    /* unregister_content */ xx_ui_unregister_content,
    /* push_content */ xx_ui_push_content,
    /* list_contents */ xx_ui_list_contents,
    /* update_slot */ xx_ui_update_slot,
    /* define_slot */ xx_ui_define_slot,
    /* undefine_slot */ xx_ui_undefine_slot,
    /* list_slots */ xx_ui_list_slots,
    /* notify */ xx_ui_notify,
};

} // namespace

const void *uiInterfaceForQuery() { return &g_interfaceUi; }

} // namespace extern_plugin
} // namespace musicxx
