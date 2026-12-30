/// 插件目录的**静态判定**（清单 + 多目标分支选择 + 库文件是否存在）
///
/// 一个入口给三条路径用：
/// - `plugin_scan`（插件框架扫描）：叠加运行期开关后作为扫描结果；
/// - `plugin_inspect`（安装预检）：应用把解包出来的临时目录交给插件框架判定，
///   "这个包在当前系统/架构下能不能用、会用哪个分支"装之前就有答案；
/// - 原生加载：按同一份判定选分支（`loadNativeDirAsync` 复用
/// `resolvePluginTargets`）。
///
/// 三者共用同一套规则（`pluginxx/host/manifest_targets.h` 的分支选择 + `host_manifest.h`
/// 的清单字段 + `host_kind.h`
/// 的形态注册表），因此不会出现"扫描/预检说一套、加载做另一套"。
#pragma once

#include "host_kind.h"

#include "pluginxx/host/manifest_targets.h"

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace musicxx {
namespace extern_plugin {

/// 插件目录的静态判定结果（不加载、不看运行期开关）
struct MusicxxPluginInspect {
  /// 清单是否可解析（能读到插件框架要求的 `name`）
  bool valid = false;

  /// 不可解析时的原因（用户可见）
  std::string error;

  /// 插件目录（绝对路径）与目录名
  std::string dir;
  std::string dirName;

  /// 插件 id（清单 `name`）与形态（native / js）
  std::string id;
  std::string kind;

  /// 清单字段
  std::string version;
  std::string description;
  std::string author;
  std::string homepage;
  std::string entry;
  int32_t apiVersion = 1;
  std::vector<std::string> depends;
  std::vector<std::string> optionalDepends;
  std::vector<std::string> permissions;
  std::vector<std::string> platforms;
  std::vector<std::string> arch;
  std::vector<std::string> scripts;

  /// 多目标打包的分支解析结果（只有动态库插件会填）
  pluginxx::PluginxxTargets targets;

  /// 形态（kind）的事实：注册表里有没有这一项、它是不是按 C ABI
  /// 编译、接口代次对、由谁提供
  ///
  /// 主程序安装预检靠这几项展示“运行环境接口版本”与“要不要请提供者校验”，
  /// **不再自己写死形态名**。`kinds` 传空（旧调用点）时 `kindKnown` 为 true、
  /// `kindRequiresPluginAbi` 为 true、代次对用框架的 C
  /// 接口那一对，与原行为一致。
  bool kindKnown = true;
  bool kindRequiresPluginAbi = true;
  /// 该形态当前上报的接口代次与它能接受的最低代次（清单 `api_version`
  /// 的判定线）
  int32_t kindInterfaceVersion = MUSICXX_EXTERN_PLUGIN_MIN_API_VERSION;
  int32_t kindMinInterfaceVersion = MUSICXX_EXTERN_PLUGIN_MIN_API_VERSION;
  /// 提供者实例名（空 = 插件框架自己跑）与它的插件 id
  std::string kindProvider;
  std::string kindProviderId;
  /// 提供者声明的校验能力全名（空 = 不做加载前校验）
  std::string kindValidateCapability;

  /// 当前系统/架构/API 版本/库文件是否可用（不含运行期开关）
  bool supported = true;

  /// 不可用原因（用户可见；`supported=true` 时为空）
  std::string reason;
};

/// 检查一个插件目录（**只读**）：清单字段 + 多目标分支选择 + 库文件判定
///
/// - `os` / `arch`
/// 为空时用插件框架当前平台/架构（与分支标签同一张别名表：`win32` / `osx` /
///   `amd64` 这类写法都认）；清单 `platforms` / `arch` 里的取值按同样规则比较；
/// - 目录不存在、缺 `plugin.yaml`、YAML 非法、缺 `name` → `valid=false` +
/// `error`；
/// - `name` 不是合法插件 id（只能字母 / 数字 / `_` / `-`，且不能是 Windows 保留设备名，
///   规则见 `host_naming.h` 的 `isValidPluginId`）→ `valid=false` + `error`；
/// - `kinds` 给形态注册表：未登记的 `kind` 判为不支持（原因写清要先装运行器），
///   且只有要求 C ABI 的形态才检查 `api_version`；传空 = 不查形态（旧调用点）；
/// - 不读取运行期开关（JS
/// 运行时是否可用、安全模式、禁用动态库等由调用方叠加）。
MusicxxPluginInspect
inspectPluginDir(const std::filesystem::path &pluginDir,
                 const std::string &os = {}, const std::string &arch = {},
                 const MusicxxPluginKindRegistry *kinds = nullptr);

/// 判定结果 → JSON（`plugin_inspect` 的出参；也是扫描项 JSON 的字段来源）
///
/// 形状：
/// ```json
/// {"valid":true,"error":"","dir":"...","dirName":"...","id":"demo","kind":"native",
///  "version":"1.0.0","description":"","author":"","homepage":"","entry":"demo.so",
///  "apiVersion":1,"depends":[],"optionalDepends":[],"permissions":[],"platforms":[],
///  "arch":[],"scripts":[],"targetsDir":"lib","target":"windows-x64",
///  "targetEntry":"lib/windows-x64/demo.dll","targets":[...],"supported":true,"reason":"",
///  "kindKnown":true,"kindRequiresPluginAbi":true,"kindInterfaceVersion":3,
///  "kindMinInterfaceVersion":3,"kindProvider":"",
///  "kindProviderId":"","kindValidateCapability":""}
/// ```
std::string inspectToJson(const MusicxxPluginInspect &info);

/// 多目标分支没法用时的用户可见原因（应用语言）
///
/// 共享库（`pluginxx/host/manifest_targets.h`）给出的 `note` 是英文的框架级诊断，进日志用；
/// 给用户看的原因在这里按应用语言拼，依据的是同一份结构化结论（分支列表 / 选中项 / 当前
/// 环境），不重复判定规则。
///
/// - 选中的分支里没有库文件 → "分支 `lib/x64` 里没有可加载的库文件"；
/// - 没有匹配当前环境的分支 → "包内没有匹配当前系统/架构的分支 (当前 …，包内分支: …)"；
/// - 其它（包内没有分支）→ 空串，调用方自己说明"库文件缺失"。
std::string describeMissingTargets(const pluginxx::PluginxxTargets &targets,
                                   const std::string &targetOs,
                                   const std::string &targetArch);

} // namespace extern_plugin
} // namespace musicxx
