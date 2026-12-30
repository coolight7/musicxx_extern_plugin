/// musicxx 外部插件框架: 命名空间规则 (单一实现)
///
/// 规则:
/// - 官方标识 (`musicxx.*`): 专用接口表 IID、能力 id、事件 type、广播频道、权限、UI
/// 项类型;
/// - 插件自定义 (`plugin.<pluginId>.*`): 事件 topic、能力名、UI 项 id;
/// 插件框架校验归属,
///   禁止插件冒充他人命名空间 (发布广播 / 注册能力 / 发起能力调用都要过这道校验)。
#pragma once

#include "pluginxx/host/id_rules.h"

#include <string>
#include <string_view>

namespace musicxx {
namespace extern_plugin {
namespace naming {

/// 官方标识判定: `musicxx.<域>.<名>`
inline bool isOfficial(std::string_view id) {
  return id.rfind("musicxx.", 0) == 0;
}

/// 插件 id（清单 `name`）是否合法
///
/// 规则（主程序安装解包处是同一套，见 `ExternPluginArchive.extract`）：
/// - 只允许 ASCII 字母、数字、下划线、中划线。**不允许点**：插件 id 要当目录名用
///   （插件目录、数据目录、配置文件路径），带点就能拼出 `.` / `..` 越出自己的目录；
/// - 不能是 Windows 保留设备名（`CON` / `PRN` / `AUX` / `NUL` / `COM1`-`COM9` /
///   `LPT1`-`LPT9`，不分大小写）：同名的目录在 Windows 上建不出来。
inline bool isValidPluginId(std::string_view id) {
  if (id.empty()) {
    return false;
  }
  for (const char ch : id) {
    const bool allowed = (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
                         (ch >= '0' && ch <= '9') || ch == '_' || ch == '-';
    if (!allowed) {
      return false;
    }
  }
  std::string upper;
  upper.reserve(id.size());
  for (const char ch : id) {
    upper.push_back((ch >= 'a' && ch <= 'z')
                        ? static_cast<char>(ch - 'a' + 'A')
                        : ch);
  }
  static const char *const kReservedNames[] = {
      "CON",  "PRN",  "AUX",  "NUL",  "COM1", "COM2", "COM3", "COM4",
      "COM5", "COM6", "COM7", "COM8", "COM9", "LPT1", "LPT2", "LPT3",
      "LPT4", "LPT5", "LPT6", "LPT7", "LPT8", "LPT9"};
  for (const char *name : kReservedNames) {
    if (upper == name) {
      return false;
    }
  }
  return true;
}

/// 插件自定义标识判定: `plugin.<pluginId>.<名>` 且归属给定插件
///
/// 判定用共享库的同一套（`pluginxx::isIdOfPlugin`）。
inline bool isOwnPlugin(std::string_view id, std::string_view pluginId) {
  return pluginxx::isIdOfPlugin(id, pluginId);
}

/// 事件主题归属判定: 官方 `musicxx.*` 放行; 插件自定义主题必须属于本插件
inline bool isTopicOwnedBy(std::string_view topic, std::string_view pluginId) {
  if (topic.rfind("musicxx.", 0) == 0) {
    return true;
  }
  return isOwnPlugin(topic, pluginId);
}

/// 从实例名取出插件 id (`js:<id>` → `<id>`; 其余原样返回)
///
/// 托管插件（运行器插件提供的形态）也记在实例名上，所以“实例名 → 插件 id”与
/// “主题 → 插件 id”分开写。
inline std::string pluginIdOfInstance(std::string_view instanceName) {
  constexpr std::string_view kPrefix{"js:"};
  if (instanceName.size() > kPrefix.size() &&
      instanceName.substr(0, kPrefix.size()) == kPrefix) {
    return std::string{instanceName.substr(kPrefix.size())};
  }
  return std::string{instanceName};
}

/// 从主题里取出插件 id (`plugin.<id>.<名>` → `<id>`;
/// 官方主题或非法形状返回空串)
///
/// 用途: 事件计数按主题归属到插件 (统计只观测不限制)。只认第一段, 因此
/// `plugin.a.b.c` 归属插件 `a`。
inline std::string pluginIdOfTopic(std::string_view topic) {
  constexpr std::string_view kPrefix{"plugin."};
  if (topic.size() <= kPrefix.size() ||
      topic.substr(0, kPrefix.size()) != kPrefix) {
    return {};
  }
  const size_t begin = kPrefix.size();
  const size_t end = topic.find('.', begin);
  if (end == std::string_view::npos || end == begin) {
    return {};
  }
  return std::string{topic.substr(begin, end - begin)};
}

} // namespace naming
} // namespace extern_plugin
} // namespace musicxx
