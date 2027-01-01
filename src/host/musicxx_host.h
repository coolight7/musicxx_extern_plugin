/// musicxx 外部插件原生插件框架 (musicxx_extern_plugin host)
///
/// 结构:
/// - [MusicxxHostInstance]: 继承插件框架 `pluginxx::PluginInstanceBase`, 提供
/// `musicxx_plugin_destroy`;
/// - [MusicxxHostManager]: 继承插件框架 `PluginHostLifecycle`
/// (加载/启停/禁用启用/卸载/级联依赖)
///   与 `DomainServices` (通用表取数), 并实现 musicxx 专用表 (`musicxx.capabilities` /
///   `musicxx.host`);
/// - [HostContext]: 框架线程 (asio::io_context + 1 条线程)
/// 与工作线程池的所有者。
///
/// 线程模型: 全部插件代码在**插件执行线程**上顺序执行 (JS 在 JS 线程);
/// 框架 IO 线程只做注册表、事件与统计, **不调插件的任何回调**。
/// Dart 侧一律"提交返回 requestId + 结果事件", 不同步等任何东西。
#pragma once

#include "musicxx_extern_plugin_api.h"

#include "host_inspect.h"
#include "host_kind.h"
#include "host_manifest.h"
#include "musicxx_capability_spec.h"
#include "musicxx/plugin/api/plugin_api.h"
#include "pluginxx/host/ffi_bridge.h"
#include "pluginxx/host/ui_content.h"
#include "pluginxx/host/ui_slots.h"
#include "pluginxx/ui/host/content_host.h"
#include "pluginxx/api/async_reply.h"
#include "pluginxx/api/entry.h"
#include "pluginxx/api/net.h"
#include "pluginxx/host/lifecycle.h"
#include "pluginxx/host/table_op.h"
#include "pluginxx/host/tables_impl.h"
#include "pluginxx/runtime/runtime.h"
#include "utilxx/net_hub.h"

#include <asio/awaitable.hpp>
#include <asio/executor_work_guard.hpp>
#include <asio/io_context.hpp>
#include <asio/post.hpp>
#include <asio/steady_timer.hpp>
#include <asio/thread_pool.hpp>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace musicxx {
namespace extern_plugin {

/// JS 运行时 (定义在 js/js_engine.h)
class JsEngine;

/// 插件网络能力 (实现在 cxx_utilxx 的 `utilxx/net_hub.h`)
using PluginNetHub = utilxx::NetHub;

/// `musicxx.ui` 表的 C ABI 实现 (定义在 musicxx_host_ui.cpp; 供 query_interface
/// 分发)
const void *uiInterfaceForQuery();

/// `musicxx.net` 表的 C ABI 实现 (定义在 musicxx_host.cpp; 供
/// query_interface 分发)
const void *netInterfaceForQuery();

/// 应用给一条能力声明的超时上限 (`tools/capabilities.def.json` 的 `timeoutMs`)
///
/// 0 = 不限制; 未声明的 id 也返回 0。读内置声明表 (与应用推来的声明同一份数据的两份
/// 生成物)。原生插件的能力调用与 JS 插件的能力调用都用它取这次的有效超时。
int32_t appCapabilityDeclaredTimeout(const std::string &capabilityId);

/// 有效超时: 调用方与声明取"最小的正数" (0 / 负数 = 这一处不限制)
///
/// 两处都给正数时取小的那个; 只有一处给了就用那一处; 都没给 = 一直等。
int64_t minPositiveTimeoutMs(int64_t callerTimeoutMs,
                             int64_t declaredTimeoutMs);

/* ==================== 有界等待槽 ==================== */

/// 框架线程完成工作后唤醒等待方 (调用方线程等待有上界)
template <typename T> struct WaitSlot {
  std::mutex mutex;
  std::condition_variable cv;
  bool done = false;
  T value{};

  void set(T v) {
    {
      std::lock_guard<std::mutex> lock{mutex};
      value = std::move(v);
      done = true;
    }
    cv.notify_all();
  }

  /// 等待完成; 超时返回 false (槽由投递的闭包持有, 超时后仍可安全写入)
  ///
  /// **没有不带超时的重载**：被等待的一侧不返回时，调用线程会一直停在这里，
  /// 同步 FFI 场景下就是整个宿主线程停下。要"一直等"的调用方自己写循环，
  /// 并在循环里检查取消（参见 AGENTS.md §9.1）。
  bool wait(uint32_t timeoutMs, T &out) {
    std::unique_lock<std::mutex> lock{mutex};
    if (!cv.wait_for(lock, std::chrono::milliseconds{timeoutMs},
                     [this] { return done; })) {
      return false;
    }
    out = value;
    return true;
  }

  /// 无上界等待（**只给"进程退出前必须完成"的内部收尾用**）
  ///
  /// 现在只有 JS 引擎用它等自己的 JS 线程（释放上下文 / 脚本执行）：这两个动作没有可用的
  /// 上界，超时后继续往下跑反而会造成悬空引用。**不要用它等插件代码或跨边界请求** ——
  /// 被等待的一侧不返回时调用线程会一直停住（同步 FFI 场景下就是整个宿主线程停下）。
  void waitForever(T &out) {
    std::unique_lock<std::mutex> lock{mutex};
    cv.wait(lock, [this] { return done; });
    out = value;
  }
};

/// 一次请求的产物
///
/// - 成功: [code] == 0, [data] 是要交给调用方的 **JSON 文本** (`null` / 空 = 没有数据);
/// - 失败: [code] < 0, [data] 是给人看的原因, [reason] 非空时用它作细分原因
///   (否则用码表里的名称)。
struct RequestOutcome {
  int32_t code = 0;
  std::string data;
  std::string reason;

  static RequestOutcome ok(std::string json = std::string{}) {
    return RequestOutcome{0, std::move(json), std::string{}};
  }
  static RequestOutcome fail(int32_t code, std::string message,
                             std::string reason = std::string{}) {
    return RequestOutcome{code, std::move(message), std::move(reason)};
  }
};

/* ==================== 插件框架内运行时接驳口 ==================== */

/// 插件框架内运行时 (JS 引擎) 的"任意线程能力调用"接驳口
///
/// 背景 (这样才不会出现互相等待): JS 代码只在共享 JS 线程上执行,
/// 而插件框架 线程派发裁决型能力时会**等待 JS 处理器**。因此 JS
/// 侧发起的调用绝不能"投递到 框架线程再等待" —— 那会和"框架线程正等
/// JS"互锁。JS 引擎自己登记还没回复的请求 (任意线程 可读写的表), 只把事件推给 Dart;
/// Dart 的回复经 [MusicxxHostManager::respondAppCapability] 转交到这里。
class InternalAppCapabilityRelay {
public:
  virtual ~InternalAppCapabilityRelay() = default;

  /// 回复一条本接驳口登记的请求 (**任意线程**)
  /// - 返回 false 表示该 requestId 不属于本接驳口 (调用方继续按"未找到"处理)
  virtual bool respondAppCapability(int64_t requestId, int32_t status,
                             const std::string &resultJson) = 0;

  /// 取消某实例的全部未完成请求 (**任意线程**; 实例卸载/禁用/插件框架关闭时统一取消)
  virtual void cancelAppCapabilitiesOf(const std::string &instanceName) = 0;
};

/* ==================== 插件实例 ==================== */

/// 框架侧插件实例 (元信息/生命周期入口由插件框架框架补齐)
///
/// 前置声明: 实例持有管理器弱引用 (插件框架 vtable 入口据此解析实例 → 管理器)
class MusicxxHostManager;

class MusicxxHostInstance : public pluginxx::PluginInstanceBase {
public:
  explicit MusicxxHostInstance(std::string instanceName)
      : pluginxx::PluginInstanceBase(std::move(instanceName)) {}

  std::string_view logTag() const noexcept override { return "[musicxx_ext] "; }

  /// 插件形态: native | js | builtin
  std::string kind = "native";

  /// 选中的平台/架构分支标签（空 = 用插件根目录的库文件；见 `pluginxx/host/manifest_targets.h`）
  std::string targetTag;

  /// 选中的库文件（相对插件目录的路径；供管理页展示）
  std::string targetEntry;

  /// 加载时按清单读到的事实（`inspectPluginDir` 的结果，与 `plugin_scan` 同一份实现）
  ///
  /// `plugin_list` 的已加载项要给出与扫描项一致的清单字段（作者 / 权限 / 脚本 /
  /// 平台 / 分支等），管理页在插件加载完成后改用已加载快照，不会因此丢字段。
  /// 直接按库文件路径加载、目录里没有清单时 `valid` 为 false，字段都留空。
  MusicxxPluginInspect inspect;

  /// 清单声明的接口段 (插件框架生命周期框架会写入; 本框架 v1 不做接口协商)
  pluginxx::PluginManifestInterfaces interfaces;

  /// 管理器弱引用 (插件框架 vtable 入口据此解析"实例 → 管理器"; 由 createInstance
  /// 设置)
  std::weak_ptr<MusicxxHostManager> manager;

  /// 配置文件路径 (config.json; 框架推导)
  std::string configPath;

  /// 资源与阶段耗时统计 (只观测不限制)
  struct PhaseMs {
    int64_t load = 0;
    int64_t create = 0;
    int64_t start = 0;
    int64_t stop = 0;
    int64_t destroy = 0;
  } phaseMs;

  std::atomic<int64_t> capabilityCalls{0};
  std::atomic<int64_t> capabilityTimeouts{0};
  std::atomic<int64_t> appCapabilityRequests{0};
  std::atomic<int64_t> eventsPublished{0};
  std::atomic<int64_t> errors{0};
  std::atomic<int64_t> selfReportedBytes{0};

  /* ---------- 事件发布速率 (框架线程维护; 统计只观测不限制) ---------- */

  /// 加载完成的 steady 毫秒 (平均速率用)
  int64_t loadedAtMs = 0;
  /// 当前速率窗口起点 (steady 毫秒)
  int64_t eventsWindowStartMs = 0;
  /// 当前窗口内发布的事件数
  int64_t eventsWindowCount = 0;
  /// 最近一个完整窗口 (≥1 秒) 的速率 (空闲时为 0)
  int64_t eventsPerSec = 0;
};

class MusicxxHostManager;

/* ==================== 插件框架上下文 (线程与线程池的所有者) ====================
 */

/// 插件框架上下文: 保证 io_context 先于管理器存在 (管理器构造函数需要它的 executor)
struct HostContext {
  asio::io_context io;
  asio::executor_work_guard<asio::io_context::executor_type> guard;
  std::unique_ptr<asio::thread_pool> workers;
  /// 插件代码执行线程 (单线程): 处理器 / 生命周期事务 / 协程驱动都在这里跑
  std::unique_ptr<asio::thread_pool> pluginThread;
  std::thread thread;
  std::shared_ptr<MusicxxHostManager> manager;

  HostContext();
  ~HostContext();
};

/* ==================== 插件框架管理器 ==================== */

class MusicxxHostManager final
    : public pluginxx::PluginHostLifecycle<MusicxxHostInstance>,
      public pluginxx::DomainServices,
      public std::enable_shared_from_this<MusicxxHostManager> {
public:
  using Base = pluginxx::PluginHostLifecycle<MusicxxHostInstance>;
  using InstancePtr = std::shared_ptr<MusicxxHostInstance>;

  /// 创建管理器 (不启动线程; HostContext 负责 io_context 生命周期)
  static std::shared_ptr<MusicxxHostManager>
  create(HostContext &ctx, const MusicxxExternPluginHostConfig &cfg,
         std::string &err);

  ~MusicxxHostManager() override;

  /// 启动框架线程 + 加载插件 (幂等)
  int32_t start(std::string &err);

  /// 同步停止 (幂等): 卸载全部插件 → 停线程池 → 停 io 线程
  int32_t stop(uint32_t timeoutMs, std::string &err,
               int64_t exceptRequestId = 0);

  bool running() const { return running_.load(std::memory_order_acquire); }

  /* ---------- 事件 (原生 → Dart) ---------- */

  void setWake(MusicxxExternPluginWakeFn fn, void *userData);

  /// 批量取事件 (JSON 数组); 无事件返回 0 且 outJson 为空
  int32_t pollEvents(int32_t maxCount, std::string &outJson);

  /// 入队事件 (任意线程安全; 队列有界, 溢出丢最旧并补发 musicxx.host.error)
  void pushEvent(const std::string &type, const std::string &plugin,
                 const std::string &payloadJson);

  void pushHostError(const std::string &code, const std::string &message);

  /* ---------- 请求表 (提交 + 结果事件; 全部操作共用) ---------- */

  /// 受理一次请求 (**任意线程**; 不做任何等待)
  ///
  /// - 返回 0 = 已受理, `*outRequestId` 有效, 之后**恰好一条**结果事件
  ///   (`musicxx.request.result`);
  /// - 返回负数 = 未受理 (参数错 / 状态错 / 事件队列满), 不会推结果事件。
  int32_t acceptRequest(std::string_view op, int64_t *outRequestId);

  /// 完成一次请求 (**任意线程**): 推 `musicxx.request.result`
  ///
  /// 已经收尾过的请求 (停机已按 `host_stopped` 回过) 直接忽略。
  void completeRequest(int64_t requestId, RequestOutcome outcome);

  /// 把一条已受理的请求标成"属于某个插件" (它卸载时按 `plugin_unloaded` 收尾)
  void markRequestPlugin(int64_t requestId, const std::string &pluginId);

  /// 把内部请求的终局交给外层请求
  ///
  /// 用途: `plugin.reload` 内部的卸载 / 重新加载各占一个请求号, 外层只等一个结果。
  void aliasRequest(int64_t innerRequestId, int64_t outerRequestId);

  /// 取消一条已受理的请求（**任意线程**；幂等）
  ///
  /// 立刻以 `canceled` 收尾并推结果事件；请求不存在 / 已收尾直接忽略（不补第二条）。
  void cancelRequest(int64_t requestId);

  /// 在框架 IO 线程上执行一次请求 (**任意线程**)
  int32_t submitOnHostThread(std::string_view op,
                             std::function<RequestOutcome()> work,
                             int64_t *outRequestId);

  /// 在框架 IO 线程上跑一条协程并把它当一次请求收尾 (**任意线程**)
  int32_t submitCoroutine(
      std::string_view op,
      std::function<asio::awaitable<RequestOutcome>()> work,
      int64_t *outRequestId);

  /// 推一条结果事件 (内部; 任意线程)
  void pushRequestResult(int64_t requestId, std::string_view op,
                         RequestOutcome outcome);

  /* ---------- 插件管理 ---------- */

  int32_t scanPlugins(std::string &outJson, std::string &err);
  int32_t pluginListJson(std::string &outJson);

  /// 加载插件 (**不等待结果**; 结果经请求表交回)
  ///
  /// - `idOrPath` 可为插件 id 或插件目录/库文件路径;
  /// - `optionsJson`: `{"args":{...}}`;
  /// - 受理阶段只做参数检查与目标推导, 加载事务在框架线程上跑。
  int32_t loadPlugin(const std::string &idOrPath,
                     const std::string &optionsJson, int64_t *outRequestId,
                     std::string &err);
  int32_t enablePlugin(const std::string &id, int64_t *outRequestId,
                       std::string &err);
  int32_t disablePlugin(const std::string &id, int64_t *outRequestId,
                        std::string &err);
  int32_t unloadPlugin(const std::string &id, int64_t *outRequestId,
                       std::string &err);
  /// 卸载后按当前配置重新加载 (结果在重新加载结束时交回)
  int32_t reloadPlugin(const std::string &id, int64_t *outRequestId,
                       std::string &err);
  int32_t setPluginArgs(const std::string &id, const std::string &argsJson,
                        std::string &err);
  int32_t pluginConfigPath(const std::string &id, std::string &out,
                           std::string &err);

  /* ---------- 插件形态 (kind) ---------- */

  /// 形态注册表（内置 `native` / `js` + 运行器插件登记的形态）
  ///
  /// **只在框架线程用**：注册 / 撤销发生在那里，其它线程要读请取
  /// [kindRegistrySnapshot] 的快照。
  ///
  /// 非 const 重载供共享的通用表实现（`pluginxx/host/tables_impl.h` 的 `kind` 段）
  /// 登记 / 撤销形态；只读的调用方用 const 重载。
  MusicxxPluginKindRegistry &kindRegistry() { return kindRegistry_; }
  const MusicxxPluginKindRegistry &kindRegistry() const { return kindRegistry_; }

  /// 形态注册表的当前快照（任意线程）
  ///
  /// 安装预检（`plugin_inspect`）在调用线程上跑，而注册 / 撤销在框架线程上发生；
  /// 直接读注册表本体是数据竞争（vector 可能在扩容），所以给它一份拷贝。
  MusicxxPluginKindRegistry kindRegistrySnapshot() const;

  /// 登记一种形态（插件经 `musicxx.kind` 表调用；**框架线程**）
  ///
  /// - 形态名不能覆盖内置形态（`native` / `js`）；同名已由别的插件登记也会被拒；
  /// - 登记的 `loadCapability` / `unloadCapability` / `validateCapability` 必须落在本插件的
  ///   命名空间（`plugin.<插件id>.`）下，否则拒绝；
  /// - 跟着插件生命周期撤销（`clearPluginRegistrations`）。
  int32_t registerPluginKind(const std::string &instanceName,
                             const std::string &specJson, std::string &err);
  int32_t unregisterPluginKind(const std::string &instanceName,
                               const std::string &kind, std::string &err);

  /// 全部形态的 JSON（自省 / 管理页 / 命令行共用）
  std::string kindsJson() const;

  /// 调用插件能力 (**Dart → 插件**; 只受理, 不占调用线程)
  ///
  /// - 受理成功写 `*outRequestId`, 结果经 `musicxx.request.result` (`op =
  ///   "plugin.call"`, `data` 是插件给的 JSON) 交回;
  /// - 受理阶段只做参数检查; 实例表 / 能力表的判定在框架线程上跑, 判定失败也
  ///   按**结果事件**回 (`ok=false` + 原因);
  /// - 受理成功 ⇒ 一定有终局: 正常结果、执行失败、插件卸载 (`plugin_unloaded`)、
  ///   框架停机 (`host_stopped`) 四条路都会推一条。
  int32_t pluginCall(const std::string &id, const std::string &method,
                     const std::string &argsJson, int64_t *outRequestId,
                     std::string &err);

  /// 调用插件能力 (**不等结果**; 任意线程调用, 完成回调在框架线程)
  ///
  /// 给"不能让框架线程停下来等结果"的场景使用 (例如 JS 线程发起的跨插件调用:
  /// 若在那里同步等待框架线程, 而框架线程可能正等 JS 处理器 → 互锁)。
  /// - `done(rc, text)` 在**框架线程**恰好一次; rc == 0 时 text 是结果 JSON,
  ///   否则是错误说明。
  void pluginCall(const std::string &id, const std::string &method,
                  const std::string &argsJson,
                  std::function<void(int32_t, const std::string &)> done);

  /* ---------- 能力派发 ---------- */

  /// 派发一条能力 (实现链)
  ///
  /// 受理只做记账与参数检查 (任意线程, **不碰处理器表**); 快照在框架线程上取,
  /// 处理器链在插件执行线程上跑 (逐个 `co_await`), 结果回
  /// `musicxx.request.result` (`op = "capability.dispatch"`)。
  int32_t dispatchCapability(const std::string &capabilityId,
                             const std::string &inputJson,
                             int64_t *outRequestId, std::string &err);

  /// 按阶段派发（`impl` / `before` / `after`；非法阶段按参数错误拒绝）
  ///
  /// - `impl`：与 [dispatchCapability] 完全一样；
  /// - `before`：串行、**正序**，载荷逐步累积（回执 `result.patch` 是累计结果）；
  /// - `after`：串行、**逆序**，值逐步替换（回执 `result.value` 是最终值）。
  int32_t dispatchCapabilityPhase(const std::string &capabilityId, int32_t phase,
                                  const std::string &inputJson,
                                  int64_t *outRequestId, std::string &err);

  int32_t capabilityStatsJson(std::string &outJson);

  /// 某条 id 当前的处理器列表 (自省用)
  ///
  /// 按调用顺序给出 (priority 升序, 同优先级按注册顺序), 每一项只含
  /// `plugin` / `instance` / `kind` / `phase` / `priority` / `ownerTag` —— 不暴露处理器地址、
  /// 载荷与内部状态。outJson 形如 `{"capability":"...","count":2,"handlers":[...]}`。
  /// `phase < 0` = 全部阶段（与旧行为一致）。
  int32_t capabilityHandlersJson(std::string_view capabilityId, std::string &outJson);
  int32_t capabilityHandlersJsonPhase(std::string_view capabilityId, int32_t phase,
                                std::string &outJson);

  /// 某条 id 当前的处理器列表 (JSON 数组字符串)
  ///
  /// 自省 C ABI 与 `musicxx.capability.changed` 事件共用同一份写法: 两处给出的顺序必须一致,
  /// 否则 Dart 侧看到的"排第几"与真实调用顺序对不上。`phase < 0` = 全部阶段。
  std::string capabilityHandlersArrayJson(std::string_view capabilityId,
                                    int32_t phase = -1) const;

  /// 某实例当前注册的能力 id（去重；生命周期事件带上它，Dart 侧据此对齐
  /// "这条能力有没有处理器"——计数只靠 `musicxx.capability.changed` 维护，丢一条就会停在旧值）
  std::vector<std::string> capabilitiesOfInstance(const std::string &instanceName) const;

  /* ---------- 能力调用 (插件 → Dart) ---------- */

  /// 回答一条插件发起的能力调用 (**任意线程**)
  ///
  /// 先交给 JS 引擎接驳口就地回答 (它自己的表带互斥); 不属于它的才转给 IO 线程
  /// 查动态库插件的登记表。顺序固定: 这条回复可能就是由"IO 线程正在等 JS"的
  /// 能力派发触发的, 先转 IO 线程就会互等。
  int32_t respondAppCapability(int64_t requestId, int32_t status,
                        const std::string &resultJson);

  /// 取消未完成的能力调用 (插件卸载/插件框架关闭时统一取消)
  void cancelAppCapability(int64_t requestId);

  /* ---------- 观测与配置 ---------- */

  int32_t debugInfo(std::string &outJson);
  int32_t statsJson(const std::string *scopeJson, std::string &outJson);
  int32_t statsConfig(const std::string &cfgJson, std::string &err);
  int32_t uiSnapshot(std::string &outJson);
  int32_t setConfig(const std::string &cfgJson, std::string &err);
  void applyLanguage(const std::string &lang);
  void logMessage(int32_t level, const std::string &message);

  /* ---------- 调试模式 ---------- */

  /// 调试模式现在是不是开着（任意线程可读；插件日志过滤靠它）
  ///
  /// 默认关，不持久化：主程序每次启动都要重新打开。打开后用
  /// [utilxx_base::LogDispatcher::setModuleLevel] 把框架与插件的日志门槛降到 debug，
  /// 插件写 trace / debug 才会真的产生日志。
  bool debugMode() const { return debugMode_.load(std::memory_order_relaxed); }

  /// 按当前 [debugMode] / [logLevel] 设置日志门槛（框架线程调）
  void applyLogLevels();

  /// 插件框架 → 广播发布 (主题按命名空间校验; 投递到框架线程执行)
  ///
  /// Dart 侧 (C ABI) 入口: 插件框架自身只能发布官方 `musicxx.*` 主题。
  int32_t broadcastPublish(const std::string &topic,
                           const std::string &payloadJson);

  /// 在框架线程上发布广播 (插件频道的发布路径调用; 调用方保证已在框架线程)
  int32_t publishOnHostThread(const std::string &topic,
                              const std::string &payloadJson);

  /// 事件计数与速率 (框架线程; 只观测不限制): 按主题命名空间归属到插件实例
  void accountEventForTopic(const std::string &topic);

  /* ---------- 专用表实现 (供 tables 调用; 均在框架线程执行) ---------- */

  int32_t registerHandler(MusicxxHostInstance *inst,
                       const MusicxxPluginCapabilitySpec &spec);
  int32_t unimplement(MusicxxHostInstance *inst, std::string_view capabilityId,
                         std::string_view ownerTag);
  /// 用 `musicxx.capabilities` 的登记形态挂一个能力处理器（新入口）
  ///
  /// 只在"id 是本框架认识的能力"时由 [onCapabilityRowAdded] 调用；其余 id 是普通能力，
  /// 由 pluginxx 自己的派发处理。处理器只有一种形态: 结束时调一次 `notify->done`
  /// (可以在返回前调完)。
  int32_t registerCapabilityHandler(MusicxxHostInstance *inst,
                                 const std::string &capabilityId, int32_t phase,
                                 int32_t priority, const std::string &ownerTag,
                                 PluginxxCapabilityStartFunction start,
                                 PluginxxOperatorCancelFunction cancel,
                                 void *ctx, std::string &error);
  int32_t unregisterCapabilityHandler(MusicxxHostInstance *inst,
                                   std::string_view capabilityId,
                                   std::string_view ownerTag);
  int32_t capabilityInfoJson(std::string_view capabilityId, std::string &outJson);
  /// 框架信息 JSON (应用版本/平台/语言/插件目录; 供插件 `host.info()` 读)
  ///
  /// - [instanceName] 非空时额外给出 `pluginId`: 插件要判断"这次调用是不是本插件自己发起的"
  ///   就得知道自己的 id（功能埋点糖用它过滤自己发起的调用）。JS 侧有 `musicxx.pluginId`
  ///   这个独立入口，那份缓存不带 `pluginId`。
  /// - `apiVersion` 报的是**调用方自己形态的接口代次**（动态库插件看 C 接口代次，JS 看 JS 接口
  ///   代次，两套编号独立，见 `host_kind.h`）：[kind] 非空时用它，否则按 [instanceName] 查实例。
  ///   JS 引擎给所有 JS 插件共用一份缓存，所以它显式传 `"js"`。
  int32_t hostInfoJson(
      std::string &outJson,
      std::string_view instanceName = std::string_view{},
      std::string_view kind = std::string_view{});
  /// 声明应用的能力
  ///
  /// 在 `start()` 里跑一次（已绑定 IO 线程）：声明之后插件的 `invoke_capability`
  /// 才认识官方 id；应用实现的能力由 [onAppCapabilityStart] 转给 Dart。
  /// 应用推过声明（[setAppCapabilityDecls]）就用推来的那一份，否则用自带表
  /// （`capability_ids.g.h` 是应用声明的内置副本）。
  void declareAppCapabilities();

  /// 应用下发自己的能力声明（整份替换；框架线程执行）
  ///
  /// 应用是声明表的权威来源：主程序启动时把自己那一份推过来，插件给 `<应用名>.*`
  /// 提供实现、问“这条能力开放哪些阶段”都以它为准。
  ///
  /// - `json` 是数组，每项 `{id, impls, merge?, phases, timeoutMs}`；
  /// - 解析失败返回 `PLUGINXX_RESULT_ERROR_ARG`，原声明不动；
  /// - 已声明的 id 按新内容覆盖（框架对本应用声明总是允许重声明）。
  int32_t setAppCapabilityDecls(const std::string &json, std::string &error);
  int32_t pluginConfigPathFor(MusicxxHostInstance *inst, std::string &out);
  int32_t requestAppCapability(MusicxxHostInstance *inst, std::string_view action,
                        std::string_view argsJson, uint32_t timeoutMs,
                        const PluginxxOperatorNotify *notify,
                        int64_t *outRequestId);

  /// 框架线程执行器 (投递到框架线程执行用; 动态库插件代码都在这条线程上跑)
  ///
  /// 供插件框架内运行时 (JS 引擎) 把"运行期注册/订阅"等操作投递到框架线程执行 ——
  /// 框架线程独占注册表, 因此这些操作不能直接在其他线程改状态。
  asio::any_io_executor hostExecutor() const;

  /// 当前插件 id (由实例名推导; JS 实例名为 "js:<id>")
  static std::string pluginIdOf(std::string_view instanceName);

  /* ---------- UI 声明式扩展 (均在框架线程执行) ---------- */

  /// 注册/覆盖一个 UI 项
  ///
  /// - `spec.item_id` 可以是短名 (插件框架补 `plugin.<pluginId>.` 前缀)
  /// 或本插件的全名;
  /// - 类型必须是生成表 (`ui_slots.g.h`) 里的槽位 / 声明项之一, data 结构按类型校验;
  /// - 项数不设上限。
  int32_t registerUiEntry(MusicxxHostInstance *inst,
                          const MusicxxPluginUIEntrySpec &spec);

  /// 注销一个 UI 项 (不存在返回 `ERR_NOT_FOUND`)
  int32_t unregisterUiEntry(MusicxxHostInstance *inst, std::string_view itemId);

  /// 列出某插件已注册的 UI 项 (JSON 数组; `inst` 为空时列出全部)
  int32_t listUiEntries(MusicxxHostInstance *inst, std::string &outJson);

  /* ---------- 内容 (挂在槽位上的界面 JSON) ---------- */

  /// 注册/覆盖一份内容 (`(槽位, 短 id)` 唯一; 再注册 = 覆盖这一条)
  ///
  /// - `spec.id` 短名会被补成 `plugin.<pluginId>.<id>`; 写全名必须是本插件的;
  /// - `spec.slot` 可以是简称或全名, 也可以是 plugin.<自己>.ui.<名字>(已声明的槽位);
  /// - `spec.deps_json` 里每个变量必须在生成表里(或 `plugin.*` 形状)且对该槽位可用。
  /// - [fromJs] 只用于日志(JS 插件的生成函数走 JS bridge)。
  int32_t registerUiContent(MusicxxHostInstance *inst,
                            const MusicxxPluginUIContentSpec &spec,
                            bool fromJs = false);

  /// 注销一份内容 (不存在返回 `ERR_NOT_FOUND`)
  int32_t unregisterUiContent(MusicxxHostInstance *inst,
                              std::string_view contentId);

  /// 直接给一份内容 (不等主程序来问; 只入队, 不回调插件)
  int32_t pushUiContent(MusicxxHostInstance *inst, std::string_view contentId,
                        std::string_view contentJson);

  /// 列出某插件注册的内容 (JSON 数组; `inst` 为空时列出全部)
  int32_t listUiContents(MusicxxHostInstance *inst, std::string &outJson);

  /// 要求重新生成 (`idsJson` 里的短 id; 空 = 这个槽位上本插件的全部内容)
  ///
  /// 主程序不需要先挂号: 结果直接推给 Dart 侧(由它的内容缓存接住)。
  int32_t updateUiSlot(MusicxxHostInstance *inst, std::string_view slot,
                       std::string_view idsJson);

  /// 插件声明一个槽位 (只允许 insert / replace)
  int32_t defineUiSlot(MusicxxHostInstance *inst,
                       const MusicxxPluginUISlotSpec &spec);

  /// 撤销插件自己声明的槽位 (挂在上面的内容一起失效)
  int32_t undefineUiSlot(MusicxxHostInstance *inst, std::string_view slot);

  /// 列出槽位表: 应用预留的 + 插件声明的 (JSON 数组)
  int32_t listUiSlots(MusicxxHostInstance *inst, std::string &outJson);

  /// 主程序侧: 按内容全名生成一次内容
  ///
  /// 只做受理 (取号); 生成函数投到**插件执行线程**跑 (原生插件) 或 JS 线程
  /// (JS 插件), 结果经 `musicxx.request.result` (`op = "ui.request"`) 交回,
  /// 同时照旧推一条 `musicxx.ui.content`。
  int32_t requestUiContent(std::string_view contentId,
                           std::string_view contextJson,
                           int64_t *outRequestId);

  /// 提示 (fire-and-forget: 调能力 `musicxx.ui.toast`, 结果不回传插件)
  int32_t notifyUi(MusicxxHostInstance *inst, std::string_view messageJson);

  /* ---------- 主程序侧: 槽位激活与内容查询 (op: ui.*; 均在框架线程执行) ---------- */

  /// 激活一个槽位 (`op = "ui.activate"`)
  ///
  /// - 参数 JSON: `{slot, ids?, args?, values?, parent?}`;
  /// - 结果 JSON: `{handle, valid, slot, slotVersion, items:[条目…]}`；条目与版本都按这个句柄
  ///   自己的作用域算（同槽位多个句柄互不影响）；
  /// - 这个句柄的条目变化只推 `musicxx.ui.slot` 事件（带 `handle` 与它自己的 `slotVersion`，
  ///   只带变化的条目与被删的条目）；
  /// - 激活后由内容运行时按当前输入请插件生成一次（没挂载的位置不生成）。
  int32_t activateUiSlot(std::string_view argsJson, std::string &outJson);

  /// 取消激活一个句柄 (`op = "ui.deactivate"`; 重复调用安全)
  int32_t deactivateUiSlot(int64_t handle);

  /// 改一个激活句柄的作用域 (`op = "ui.updateScope"`; 参数 `{args?, values?}`)
  ///
  /// 结果 `{valid}`: 句柄无效时为 false。
  int32_t updateUiScope(int64_t handle, std::string_view argsJson,
                        std::string &outJson);

  /// 设置可选样式槽位当前选中的内容 (`op = "ui.setSelected"`; 空 = 都不选)
  int32_t selectUiContent(std::string_view slot, std::string_view itemId,
                          std::string &outJson);

  /// 设置页面背景槽位当前所在的路由 (`op = "ui.setRoute"`)
  int32_t setUiRoute(std::string_view slot, std::string_view route,
                     std::string &outJson);

  /// 列出一个槽位的注册候选 (`op = "ui.registrations"`; JSON 数组)
  int32_t listUiRegistrations(std::string_view slot, std::string &outJson);

  /// 显式刷新一个槽位上的内容 (`op = "ui.requestUpdate"`; `idsJson` 空 = 全部)
  int32_t requestUiUpdate(std::string_view slot, std::string_view idsJson,
                          std::string &outJson);

  /// UI 项数量不设上限 (早期版本每个插件最多 64 项, 已移除)

  /// 插件网络能力 (`musicxx.net` 表; 插件框架启动时创建)
  std::shared_ptr<PluginNetHub> netHub() const { return netHub_; }

  /// `musicxx.net` 表入口: 同步操作
  int32_t netCall(const std::string &pluginId, const std::string &op,
                  const std::string &argsJson, std::string &outJson);

  /// `musicxx.net` 表入口: 异步操作 (`http.request` / `http.fetch` / `http.download`)
  int32_t netCallAsync(const std::string &pluginId, const std::string &op,
                       const std::string &argsJson,
                       std::function<void(utilxx::NetDoneStatus,
                                          const std::string &)> done,
                       std::string &outJson, int64_t *outRequestId);

  /// `musicxx.net` 表入口: 取消进行中的异步请求
  int32_t netCancel(const std::string &pluginId, int64_t requestId,
                    std::string &outJson);

  /// 按**插件 id 或实例名**解析实例 (JS插件实例名是 `js:<id>`, 与插件 id 不同)
  ///
  /// 插件管理入口 (启停/卸载/能力调用/配置路径) 都接受 Dart 侧传来的插件 id,
  /// 因此统一经这里解析; 动态库插件的实例名恰好等于插件 id。
  std::shared_ptr<MusicxxHostInstance>
  resolveInstance(const std::string &idOrInstance) const;

  /* ---------- 插件框架内运行时 (JS 引擎) ---------- */

  /// 注册插件框架内运行时的能力调用接驳口 (JS 引擎创建时调用)
  void setInternalAppCapabilityRelay(std::shared_ptr<InternalAppCapabilityRelay> relay);

  /// 分配一个请求 id (**任意线程**; 动态库插件与 JS 引擎共用同一计数器,
  /// 避免 id 撞车)
  int64_t allocateRequestId();

  /// 推送"插件 → Dart"的能力调用事件 (**任意线程**; 不做请求登记)
  ///
  /// 供 JS 引擎使用: JS 引擎自己保活 in-flight 状态 (见 [InternalAppCapabilityRelay]),
  /// 插件框架这里只做事件推送 (名字不做校验, 由 Dart 侧按注册表决定理不理它)。
  /// - 返回 0 = 已推送; -1 = 参数非法
  /// - `outEffectiveTimeoutMs` 输出实际生效的超时 (0 = 不设超时, 由调用方/插件自担)
  int32_t pushAppCapabilityRequestEvent(const std::string &pluginId, int64_t requestId,
                                 const std::string &action,
                                 const std::string &argsJson,
                                 uint32_t timeoutMs,
                                 int64_t *outEffectiveTimeoutMs);

  /// 插件发布广播 (**任意线程**; 归属校验后在调用方线程直接发布)
  ///
  /// 广播注册表内部加锁: 缓存与投递都在本次调用内完成, 不投递到框架线程 ——
  /// JS 线程发布完要能立刻读到当前值, 而框架线程此刻可能正等 JS 返回 (等待即互锁)。
  int32_t broadcastPublishFrom(const std::string &pluginId,
                               const std::string &topic,
                               const std::string &payloadJson);

  /// 插件结束自己的一条流 (**任意线程**; 归属校验后在调用方线程直接结束)
  ///
  /// 与 [broadcastPublishFrom] 同一套做法 (注册表内部加锁, 结束与回调投递都在本次
  /// 调用内完成): JS 线程要"结束完立刻看到后续发布被拒", 投递到框架线程再等会和
  /// "框架线程等 JS 返回"互锁。
  int32_t broadcastEndFrom(const std::string &pluginId,
                           const std::string &topic,
                           const std::string &reasonJson);

  /// 订阅 / 退订一个广播频道的值变化 (**任意线程**)
  ///
  /// 有人订阅时, 每次发布都会额外推 `musicxx.broadcast.changed {id, value}`;
  /// 计数归零就停。主程序侧用它把 `plugin.*` 变量接成"有人绑才订阅"的来源,
  /// 不在应用里另存一份订阅状态。
  ///
  /// - 主题形状与发布同一套规则 (`musicxx.*` 或 `plugin.<id>.*`), 不合法返回 `-6`;
  /// - 未声明的频道也可以先订: 声明与值都来自发布方, 这里只记计数。
  int32_t watchBroadcast(std::string_view id, bool watch);

  /// 取消某实例的全部未完成请求 (**任意线程**): 框架侧登记 + JS 引擎侧登记
  void cancelAppCapabilitiesOfInstance(const std::string &instanceName);

  /// JS 引擎实例 (未启用 JS 运行时或未启动时为空)
  std::shared_ptr<JsEngine> jsEngine() const;

  /// 注册 JS插件的内置槽位并把插件目录登记到 discovered_ (加载前调用)
  ///
  /// - `pluginDir` 为插件目录; 脚本取清单 `scripts`（按顺序执行），没写时取
  /// `entryHint` (以 .js 结尾时) 或 `plugin.js`;
  /// - 返回 0 成功; -4 找不到脚本文件; -2 状态错误 (JS 运行时不可用/安全模式)。
  int32_t prepareJsPlugin(const std::string &pluginId,
                          const std::string &pluginDir,
                          const std::string &entryHint,
                          const std::vector<std::string> &scriptHints,
                          const std::string &version, std::string &err);

  /* ---------- DomainServices (主题规则对外可见: 插件 broadcasts 表入口要用)
   * ---------- */

  /// 广播 id 的命名空间规则: 只接受官方 `musicxx.*` 与插件 `plugin.<id>.*`
  std::string qualifyEventTopic(std::string_view topic) override;

  /// 实例名 → 插件 id (`js:<id>` → `<id>`; 其余原样), 能力 / 广播的归属都用它
  std::string pluginId(std::string_view instanceName) override;

  /// 按生成表 `capability_ids.g.h` 补一份频道声明 (应用还没下发时的默认做法)
  ///
  /// - 表里的 id: 用声明里的 `cache` / `publish` / `pushOnSubscribe` / `coalesce` / `scope`;
  /// - 表外的 id: 默认属性 (只有事件、所有者能发布、允许合并、作用域 `app`);
  /// - `plugin.<id>.*` 的所有者是那个插件 (只有它能发布)。
  void ensureBroadcastChannel(const std::string &id);

protected:
  /* ---------- 插件框架生命周期接口实现 ---------- */

  std::shared_ptr<pluginxx::PluginHostLifecycle<MusicxxHostInstance>>
  selfRef() override;
  std::shared_ptr<MusicxxHostInstance>
  createInstance(std::string name) override;
  const PluginxxHostVtable *hostVtable() override;
  pluginxx::PluginEntrySymbols entrySymbols() const override;

  void detachDomainRegistrations(MusicxxHostInstance *inst) override;
  void clearDomainRegistrations(MusicxxHostInstance *inst) override;
  void onInstanceLoaded(MusicxxHostInstance &inst) override;
  void onInstanceUnloaded(MusicxxHostInstance &inst) override;
  void onInstanceEnabledChanged(MusicxxHostInstance &inst,
                                bool enabled) override;

  std::string_view logTag() const noexcept override { return "[musicxx_ext] "; }

  /* ---------- 能力注册路径的挂接（`musicxx.capabilities` 登记落到能力引擎） ---------- */

  /// 一条能力实现行登记好了：是能力 id 就挂进 `handlers_`，其余 id 原样交给 pluginxx 派发
  int onCapabilityRowAdded(MusicxxHostInstance *inst, const std::string &id,
                           const PluginxxCapabilitySpec &spec,
                           std::string *error) override;
  void onCapabilityRowRemoved(MusicxxHostInstance *inst, const std::string &id,
                              std::string_view ownerTag) override;

  /// 官方 id 的声明来源：生成物 `capability_ids.g.h` 就是应用声明的权威副本
  ///
  /// 主程序还没有把声明下发给宿主的通道（阶段 2b 只做到命令面），所以这里按生成表回答，
  /// 让插件可以先用 `musicxx.capabilities` 登记能力；等真的接上下发通道，这个回退就只
  /// 用来兜底。
  bool appCapabilityDecl(std::string_view id,
                         pluginxx::CapabilityDecl *out) override;

  /// 应用实现的能力被调用：转给应用（Dart），结果原样回答
  ///
  /// 应用实现的能力用能力名暴露（`capability_ids.g.h` 里 `runner = app` 那些），它们没有
  /// 插件实现行；`invoke_capability` 因此把调用先交给这里。转发走同一套
  /// `requestAppCapability`（事件 `musicxx.capability.app.request` +
  /// `musicxx_extern_plugin_capability_app_respond`），取消走
  /// `cancelAppCapability`（事件 `musicxx.capability.app.cancel`）。
  void *onAppCapabilityStart(MusicxxHostInstance *inst,
                             const std::string &capability,
                             std::string_view argsJson, int32_t timeoutMs,
                             const PluginxxOperatorNotify *notify,
                             PluginxxString *errorOut) override;
  void onAppCapabilityCancel(MusicxxHostInstance *inst,
                             const std::string &capability,
                             void *handle) override;

  /* ---------- DomainServices ---------- */

  bool postToWorkerThread(std::function<void()> fn) override;
  std::string configJson() override;
  std::string language() override;
  void setLanguage(std::string_view lang) override;
  std::string pluginsJson() override;
  std::string pluginJson(std::string_view name) override;

private:
  MusicxxHostManager(asio::any_io_executor ex);

  /// 应用框架配置 (create() 里调用; 解析路径/开关)
  void applyConfig(const MusicxxExternPluginHostConfig &cfg);

  /// 应用推来的能力声明 (`id` → 声明)
  ///
  /// 只在框架线程读写 ([setAppCapabilityDecls] 就在框架线程上跑)。
  /// 空 = 应用还没推过, 声明与查询走自带的 `capability_ids.g.h`。
  std::map<std::string, pluginxx::CapabilityDecl, std::less<>> appDecls_;

  /// 记录客户端界面能力段 (JSON 文本; 只校验是不是 JSON 对象, 不解释内容)
  void setUiCapabilities(const std::string &capabilitiesJson);

  /// 在框架线程上绑定 IO 线程标识 (start() 里调用; 失败返回 false)
  bool bindIoThread();

  /// 刷新 JS 引擎的框架信息缓存 (语言/配置变化时; 供 JS 侧同步读)
  void refreshJsHostInfo();

  /// 能力处理器登记项
  struct CapabilityHandler {
    std::string plugin;   ///< 实例名
    std::string pluginId; ///< 插件 id (去掉 js: 前缀)
    std::string ownerTag;
    std::string capabilityId;
    MusicxxPluginCapabilitySpec spec{};
    uint64_t seq = 0;

    /// 参与方式 (`MUSICXX_CAPABILITY_PHASE_*`; 与 `spec.phase` 同值, 方便查询与自省)
    int32_t phase = 0;

    /// 走 `musicxx.capabilities` 表登记的处理器 (插件 SDK 的常规入口)
    ///
    /// 非空时派发直接调它；没填时用 `spec.run_start` —— 两条入口的处理器签名与
    /// "同步还是异步"已经没有区别，派发与合并规则共用同一份。
    PluginxxCapabilityStartFunction rowStart = nullptr;
    PluginxxOperatorCancelFunction rowCancel = nullptr;
    void *rowCtx = nullptr;

    /// 只观测不限制的统计 (耗时/失败次数都只写进管理页, 不参与任何判定)
    int64_t calls = 0;
    int64_t failures = 0;
    int64_t totalUs = 0;
    int64_t maxUs = 0;
  };

  /// 同一个 (实例, ownerTag, 阶段) 覆盖式登记: 先摘掉旧的那一条
  ///
  /// 同一个 ownerTag 可以分别登记 before / impl / after —— 三者互不覆盖。
  static void dropHandlerSlot(std::vector<CapabilityHandler> &handlers,
                              const std::string &plugin,
                              const std::string &ownerTag, int32_t phase);

  /// 未完成的能力调用
  struct PendingAppCapability {
    std::string plugin;
    std::string capability;
    const PluginxxOperatorNotify *notify = nullptr;
    /// 完成通知的**持有者**: 有的调用方 (插件框架的 Operation) 给的通知是临时的,
    /// 只在调用当场有效; 这里存一份, 随这次请求一起活到终结
    std::shared_ptr<PluginxxOperatorNotify> notifyOwner;
    std::chrono::steady_clock::time_point deadline{};
    /// 超时定时器 (只在调用方给了超时时创建: Dart 若一直不回复, 到点终结该 op
    /// 并通知 Dart 收尾)
    std::shared_ptr<asio::steady_timer> timer;
  };

  /// 在框架线程发起能力调用 (**必须已在框架线程调用**; 两个 pluginCall 共用)
  void invokeCapabilityOnHostThread(
      const std::string &id, const std::string &method,
      const std::string &argsJson,
      std::function<void(int32_t, const std::string &)> done);

  /// 受理一次能力调用 (**必须已在框架线程调用**)
  ///
  /// 做三件事: 能力全名补齐 (`method` 缺 `plugin.` 前缀时补 `plugin.<id>.`)、
  /// 目标实例查找、能力声明与归属校验。
  /// 受理失败返回负错误码并给出可读原因 (不发起能力、不推结果事件)。
  int32_t acceptCapabilityCall(const std::string &id,
                               const std::string &method, std::string &cap,
                               InstancePtr &outInst, std::string &problem);

  /// 发起一次已受理的能力调用 (**必须已在框架线程调用**)
  void startCapabilityCall(MusicxxHostInstance *inst, const std::string &cap,
                           const std::string &argsJson,
                           std::function<void(int32_t, const std::string &)>
                               done);

  /// 由运行器插件托管一个插件：调它声明的加载 / 卸载能力并等结果（协程）
  ///
  /// - 返回 `{ok, message}`：`ok` = 运行器回答 `{"ok":true}`（或能力返回 0）；
  /// - `timeoutMs` 到点按失败返回（运行器没回答不会把加载卡死）；
  /// - 只做"转发 + 记账"，**不创建插件框架实例**：托管插件的能力 / UI 都归运行器插件。
  asio::awaitable<std::pair<bool, std::string>> invokeKindProvider(
      const std::string &provider, const std::string &capability,
      const std::string &argsJson, uint32_t timeoutMs);

  /// 由运行器插件托管的插件（形态不是内置形态：运行器负责跑，插件框架只记录与转发）
  struct HostedKindPlugin {
    std::string id;
    std::string kind;
    std::string provider; ///< 运行器插件的实例名（= 插件 id）
    std::string path;     ///< 插件目录（重新加载用）
    std::string version;
    bool enabled = true;

    /// 加载时按清单读到的事实（与已加载实例的 [inspect] 同一份来源）
    MusicxxPluginInspect inspect;
  };

  /// 交给运行器加载一个非内置形态的插件（协程；**框架线程**）
  ///
  /// 先调它声明的校验能力（`validateCapability`，没声明就跳过），通过后再交给加载能力；
  /// 成功时在 `hostedKindPlugins_` 里留一条记录，并推 `musicxx.plugin.loaded`。
  asio::awaitable<bool> loadHostedKind(
      const MusicxxPluginKindSpec &spec, const std::string &pluginId,
      const std::string &path, const MusicxxManifestFields &fields,
      const pluginxx::PluginLoadOptions &options, std::string &failReason);

  /// 让运行器启动 / 停止一个已托管的插件（协程；**框架线程**）
  asio::awaitable<bool> startHostedKind(const HostedKindPlugin &record,
                                        std::string &failReason);
  asio::awaitable<bool> stopHostedKind(const HostedKindPlugin &record);

  /// 让运行器卸载一个托管插件，并删掉记录（**框架线程**；协程）
  asio::awaitable<void> unloadHostedKind(const std::string &pluginId);

  /// 一次已受理、还没收尾的请求（= 共享记账里的条目）
  using PendingRequest = pluginxx::ffi::RequestEntry;

  /// 某个插件身上还没回来的请求按 `plugin_unloaded` 收尾
  ///
  /// `exceptRequestId` 是"正在做卸载的那条请求"自己: 它也在插件名下, 不能被自己
  /// 收尾, 否则调用方拿到的是 `plugin_unloaded` 而不是卸载结论。
  void finishRequestsOf(const std::string &pluginId,
                        int64_t exceptRequestId = 0);

  /// 全部还没回来的请求按 `host_stopped` 收尾
  ///
  /// `exceptRequestId` 是正在做停机的那条请求自己 (`host.shutdown`): 它不能被自己
  /// 收尾, 否则调用方拿到的不是停机结论。
  void finishAllRequests(int64_t exceptRequestId = 0);

  /// `musicxx.capability.changed` 的载荷（注册/注销共用一份写法；返回 JSON 文本）
  ///
  /// 含 `count`（全部阶段总数）与 `phaseCount`（逐阶段数量）、`handlers`（全阶段列表）。
  std::string capabilityChangedPayloadJson(const std::string &capabilityId,
                                     std::string_view action,
                                     const std::string &pluginId);

  /// 某条 id 在某个阶段上的处理器数量（只在框架线程读写注册表）
  int32_t countOnPhase(const std::string &capabilityId, int32_t phase) const;
  void clearPluginRegistrations(const std::string &instanceName);
  std::string pluginInstanceJson(const MusicxxHostInstance &inst) const;
  std::string scanDir(const std::string &dir, const std::string &kindHint);
  std::string deriveConfigPath(const std::string &pluginId,
                               const std::string &pluginDir) const;

  /// 加载动态库插件目录：先按多目标布局选出当前系统/架构的分支库文件，再交给插件框架
  /// `loadNativeAsync`（清单读 name/depends/资源声明，依赖检查与目录加载一致）。
  ///
  /// - `failReason` 在失败时给出用户可读原因（分支不匹配 / 库文件缺失 / 依赖未加载）；
  /// - 目录形态之外的路径（直接给库文件）不经过这里，由插件框架按文件加载。
  asio::awaitable<InstancePtr>
  loadNativeDir(const std::string &dirPath,
                const pluginxx::PluginLoadOptions *options,
                std::string &failReason);

  /// 处理器链的入参快照（框架线程取，插件执行线程只用这份副本）
  ///
  /// 派发前**快照**本阶段的处理器列表 (派发期间注册表变化不影响本轮遍历)。
  /// 处理器里调 `musicxx.capabilities` 的注册 / 注销会改动 `handlers_` 里的同一条
  /// vector: 注册会重新分配, 注销最后一个会让整条 vector 失效 —— 直接遍历活表
  /// 会出现迭代器/引用失效。快照只决定"本轮派发谁被调用", 注册表的变化从下一轮
  /// 起生效; 统计写回按 (实例, ownerTag, 阶段) 重新查活表。
  std::vector<CapabilityHandler> handlerSnapshot(const std::string &capabilityId,
                                                 int32_t phase);

  /// 一个处理器这一轮的结果（统计回写用；在框架线程上应用）
  struct HandlerStat {
    std::string plugin;
    std::string ownerTag;
    int32_t phase = 0;
    int64_t us = 0;
    bool failed = false;
  };

  /// 把本轮统计写回活表 (**框架线程**)
  void applyHandlerStats(const std::string &capabilityId,
                         const std::vector<HandlerStat> &stats);

  /// 跑完一个阶段的处理器链 (**插件执行线程**；不碰注册表)
  ///
  /// - `notifyOnly` = 广播型 id: 只通知, 结果里 `handled` 为 false;
  /// - 返回回执 JSON (`{handled, handlers, called, result?}`);
  /// - 统计结果放进 `stats`，由调用方投回框架线程写回。
  asio::awaitable<std::string> runCapabilityHandlers(
      std::vector<CapabilityHandler> handlers, const std::string &capabilityId,
      int32_t phase, std::string inputJson, bool notifyOnly,
      std::vector<HandlerStat> &stats);

  /// 调一个处理器并等它完成 (**插件执行线程**)
  ///
  /// 返回它的回答文本 (空 = 没有意见)；`stat` 里记耗时与成败。
  asio::awaitable<std::string> invokeHandler(const CapabilityHandler &handler,
                                            const std::string &payloadText,
                                            HandlerStat &stat);

  /// 加载事务 (协程; 框架线程; [loadPlugin] 与 [reloadPlugin] 共用)
  asio::awaitable<RequestOutcome> loadPluginTransaction(
      const std::string &path,
      std::shared_ptr<pluginxx::PluginLoadOptions> options,
      const std::string &pluginId);

  /// 启用 / 停用 / 卸载的实际工作 (协程; 框架线程)
  asio::awaitable<RequestOutcome> enablePluginWork(const std::string &id);
  asio::awaitable<RequestOutcome> disablePluginWork(const std::string &id);
  asio::awaitable<RequestOutcome> unloadPluginWork(const std::string &id,
                                                  int64_t requestId);

  HostContext *ctx_ = nullptr;

  /// 插件网络能力 (HTTP / TCP / WebSocket; 自己的网络线程)
  std::shared_ptr<PluginNetHub> netHub_;

  std::atomic<bool> running_{false};
  std::atomic<bool> started_{false};

  /// 插件框架 IO 线程标识是否已在 start() 里绑定 (见 bindIoThread 的说明)
  std::atomic<bool> ioThreadBound_{false};

  // 事件队列 (多生产者: 框架线程/工作线程池/Dart 线程；共享实现见
  // `pluginxx/host/ffi_bridge.h`)
  pluginxx::ffi::EventQueue events_;

  /// 入队事件的序号 (任意线程)
  ///
  /// 每条**真正入队**的事件取一个号 (含队列满时补发的溢出提示)；分配与入队在 pushEvent
  /// 里一次完成。主程序按序号间隙统计丢事件数，所以不能为没入队的事件白白占号。
  std::atomic<int64_t> eventSeq_{0};

  /// 取下一个事件序号 (任意线程)
  int64_t nextEventSeq() {
    return eventSeq_.fetch_add(1, std::memory_order_relaxed) + 1;
  }

  // 状态广播 (Dart 线程写, 框架线程读)
  /// 频道声明簿记 (避免每个事件都去查一遍注册表; 只增不减)
  std::mutex declaredBroadcastsMutex_;
  std::set<std::string, std::less<>> declaredBroadcasts_;

  /// 被主程序订阅值变化的频道 (频道 id → 订阅计数)
  ///
  /// 写入来自框架线程 (C ABI), 读取发生在发布路径上 (框架线程或 JS 线程),
  /// 所以用互斥量而不是线程局部容器。
  std::mutex watchedBroadcastsMutex_;
  std::map<std::string, int32_t, std::less<>> watchedBroadcasts_;

  /// 发布成功后按需推 `musicxx.broadcast.changed` (任意线程)
  void notifyBroadcastChanged(const std::string &topic,
                              const std::string &payloadJson);

  // 能力处理器注册表 (仅框架线程)
  std::map<std::string, std::vector<CapabilityHandler>, std::less<>> handlers_;
  uint64_t handlerSeq_ = 0;

  /// 已受理、还没收尾的请求（requestId → 记账）
  ///
  /// 受理在 Dart 线程、完成在任意线程，所以记账自带锁；规则（受理 ⇒ 恰好一条结果、
  /// 取消幂等、停机 / 卸载批量结算）在共享实现里，见 `pluginxx/host/ffi_bridge.h`。
  pluginxx::ffi::RequestRegistry requests_;

  /// 声明项 / 内容 / 插件槽位的存储与快照在共享实现里（`pluginxx/host/ui_content.h`）
  ///
  /// 这里只留别名：本文件的 UI 方法直接操作注册表；快照（`uiItemsJson` 这类）由
  /// 注册表生成，本类只负责把变化推成事件。
  using UiEntry = pluginxx::host::UiEntry;
  using UiContent = pluginxx::host::UiContent;
  using UiPluginSlot = pluginxx::host::UiSlot;

  pluginxx::host::UiRegistry uiRegistry_;

  /// 主程序最近一次请求每份内容时给的变量 (内容全名 → context JSON)
  ///
  /// `slot.update` 让内容重生成时要用**同一份**变量: 用空 context 生成会让依赖变量的
  /// 内容 (搜索页的搜索词、页面打开参数) 退回"没有变量"的样子, 界面看起来像被重置了。
  /// 只在框架线程读写 (受理请求的投递函数与 `updateUiSlot` 都在框架线程)。
  std::map<std::string, std::string, std::less<>> uiLastContext_;

  /// 内容输入变量的取值与订阅 (读主程序广播表的当前值; `scope:` 走运行时给的作用域)
  ///
  /// 与能力同名的界面变量（`musicxx.player.volume` 这类）没有自己的频道，值在内部频道
  /// `musicxx.value.<名字>` 里: 取值器按生成的映射表换过去（见 musicxx_host_ui.cpp）。
  std::unique_ptr<pluginxx::ui::ContentVariableReader> uiContentVariables_;

  /// 内容运行时 (共享库的主程序衔接层; 第一次用到时创建)
  std::unique_ptr<pluginxx::ui::ContentHost> uiHost_;

  /// 激活句柄 → 槽位 (取消激活时找得到这个槽位; 无效句柄也记)
  std::map<int64_t, std::string, std::less<>> uiHandleSlots_;

  /// 已挂监听的槽位 (槽位 → 监听 id; 每个槽位只挂一次, 最后一个句柄撤下时摘掉)
  std::map<std::string, std::uint64_t, std::less<>> uiSlotListeners_;

  /// 每个经 ui.activate 激活的挂载点上次给出的条目 (一次激活一条, 句柄号作键)
  ///
  /// 同一槽位可以有多个挂载点、作用域各不相同: 条目与版本号都是每个句柄自己的
  /// (同一句内容在不同挂载点上求值得到各自的文档)。句柄取消激活就删掉这一条。
  struct UiHandleFeedState {
    std::string slot;          ///< 槽位全名
    std::uint64_t version = 0; ///< 这个句柄的版本 (激活快照为 1, 每推一次事件 +1)
    /// 内容全名 → 上次给出的条目文本 (比它变了才推)
    std::map<std::string, std::string, std::less<>> items;
  };

  std::map<std::uint64_t, UiHandleFeedState> uiHandleFeeds_;
  /// 槽位 → 经 ui.activate 激活、还在推事件的句柄
  std::map<std::string, std::vector<std::uint64_t>, std::less<>> uiSlotHandles_;

  /// 攒着待推变化的槽位 (同一轮事件循环里的多次变化合并成一次事件)
  std::set<std::string, std::less<>> uiDirtySlots_;
  bool uiSlotFlushPosted_ = false;

  /// 内容运行时 pump 的定时器 (按 `nextDueInMs` 定时)
  std::shared_ptr<asio::steady_timer> uiPumpTimer_;

  /// 槽位 / 变量目录（由生成的 `ui_slots.g.h` 建一次，见 musicxx_host_ui.cpp）
  const pluginxx::host::UiSlotCatalog &uiSlotCatalog() const;

  /// 摘除某实例的全部 UI 项 / 内容 / 槽位 (框架线程)
  void detachUiEntries(const std::string &instanceName);

  /// 序列化 UI 项 (pluginId 为空 = 全部; 按 type/order/seq 排序)
  std::string uiItemsJson(const std::string &pluginId) const;

  /// 序列化内容注册表 (pluginId 为空 = 全部)
  std::string uiContentsJson(const std::string &pluginId) const;

  /// 序列化槽位表 (应用预留的 + 插件声明的)
  std::string uiSlotsJson(const std::string &pluginId) const;

  // ---------- 内容运行时 (共享库 `cxx_pluginxx_ui_host`, 均在框架线程执行) ----------

  /// 一次生成的结束回调 (框架线程; 成功给 jsonText, 失败给 error)
  using UiGenerateDone = std::function<void(std::string jsonText, std::string error)>;

  /// 内容运行时 (共享库的主程序衔接层; 第一次用到时创建)
  pluginxx::ui::ContentHost &uiHost();

  /// 一条广播发布了新值: 通知内容运行时（内部频道同时换算回它代表的界面变量 id）
  void notifyUiVariableChanged(const std::string &topic);

  /// 一个槽位的形态 (内容运行时问 `slotOf` 时回答)
  std::optional<pluginxx::ui::SlotInfo> uiSlotInfoOf(std::string_view slot) const;

  /// 让插件生成一份内容 (框架线程; 结果交回 [done])
  ///
  /// 生成函数在插件执行线程 (原生) 或 JS 线程 (JS) 上跑; 没有可用实例 / 执行器时
  /// 直接给一次失败, 不让这次请求一直留在进行中。
  void runUiGeneration(const std::string &fullId, std::string contextJson,
                       UiGenerateDone done);

  /// 一次生成的收尾 (框架线程)
  ///
  /// 有 [done] 就交给它（它会写结果并结掉自己的请求）；没有就直接写结果并推事件。
  void finishUiGeneration(const std::string &fullId, std::string jsonText,
                          std::string error, UiGenerateDone done);

  /// 一次生成的终点 (框架线程): 写注册表与内容运行时、推 `musicxx.ui.content`
  ///
  /// 返回推出去的载荷文本 (空 = 内容已撤销, 或这次结果没写进去)。
  std::string completeUiGeneration(const std::string &fullId,
                                   std::string_view jsonText,
                                   std::string_view error);

  /// 用注册表当前结果拼 `musicxx.ui.content` 载荷 (不再写结果, 不涨 rev)
  std::string uiContentPayloadJson(std::string_view fullId,
                                   std::string_view error) const;

  /// 一条内容在槽位条目里的形状 (主程序 → 渲染器的字段; 按这个挂载点句柄求值)
  utilxx_base::Json uiSlotItemJson(const pluginxx::ui::ContentEntry &entry,
                                   pluginxx::ui::ContentHost::Handle handle);

  /// 槽位有变化: 合并到下一次推 `musicxx.ui.slot` 事件
  void markUiSlotDirty(const std::string &slot);

  /// 把攒下的槽位变化推出去 (框架线程)
  void flushUiSlotEvents();

  /// 按内容运行时的 `nextDueInMs` 定一次 pump 定时器 (框架线程)
  void armUiPumpTimer(std::int64_t dueMs);

  /// 按全名找内容 (框架线程)
  UiContent *findUiContent(std::string_view fullId);

  // 能力调用 (框架线程)
  std::map<int64_t, PendingAppCapability> pendingAppCapabilities_;
  /// 请求 id 计数器 (动态库插件与 JS 引擎共用; **任意线程**可用)
  std::atomic<int64_t> nextRequestId_{1};

  /// 异步派发的调用 id 计数器已随请求表删除: 结果统一走 `musicxx.request.result`

  /// 插件框架内运行时的请求接驳口 (JS 引擎; 见 InternalAppCapabilityRelay)
  std::shared_ptr<InternalAppCapabilityRelay> internalCapabilityRelay_;

  /// JS 运行时 (启用 JS 时在 start() 里创建, stop() 里释放)
  std::shared_ptr<JsEngine> jsEngine_;

  /// 插件形态注册表（内置 native / js；运行器插件可登记别的形态）
  MusicxxPluginKindRegistry kindRegistry_;

  // 配置
  std::string appVersion_ = "0.0.0";
  std::string platform_ = "unknown";
  std::string language_ = "zh-cn";
  std::string userPluginDir_;
  std::string builtinPluginDir_;
  std::string dataDir_;
  std::string logDir_;
  /// 客户端界面能力段 (JSON 文本; 由 Dart 侧给出, 插件框架原样转发到 host.info().ui)
  std::string uiCapabilitiesJson_;
  int32_t logLevel_ = 2;
  int32_t flags_ = 0;
  bool statsEnabled_ = true;

  /// 调试模式（默认关；不持久化）。任意线程可读，由 [applyLogLevels] 用它设日志门槛。
  std::atomic<bool> debugMode_{false};

  // 已知插件 (框架线程 + Dart 线程都读; 由 registryMutex_ 保护)
  std::map<std::string, InstancePtr, std::less<>> loaded_;

  // 已发现的插件 (id → 目录)
  std::map<std::string, std::string, std::less<>> discovered_;

  /// 由运行器插件托管的插件 (id → 记录; 由 registryMutex_ 保护)
  std::map<std::string, HostedKindPlugin, std::less<>> hostedKindPlugins_;

  /// 保护 loaded_ / discovered_ 的跨线程读写
  mutable std::mutex registryMutex_;

  // 插件广播注册表由插件框架持有 (PluginHostCore::broadcasts())

  std::chrono::steady_clock::time_point startTime_{};
};

} // namespace extern_plugin
} // namespace musicxx
