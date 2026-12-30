/// musicxx 外部插件原生插件框架: JS插件运行时 (QuickJS)
///
/// 设计要点:
/// - **零编译**: 一个 JS插件 = 一个目录 (`plugin.yaml` + `plugin.js`),
/// 插件框架把它注册成
///   内置插件 (合并编译) 的一个**合成实例** (`name = "js:<pluginId>"`),
///   生命周期 (create/start/stop/destroy) 全部由本引擎实现,
///   因此仍然走插件框架的完整事务语义;
/// - **共享 1 条 JS 线程**: 全部 JS插件实例的脚本都在该线程顺序执行;
///   每个实例持有独立 `JSRuntime`/`JSContext` (全局隔离), 只是时间片共享;
/// - **不阻塞框架线程**: 脚本顶层与处理器里调用插件框架能力时, 只做"投递不等待"
///   (能力调用走 [InternalAppCapabilityRelay], 状态读取直接读互斥保护的副本);
/// - **顶层注册 + 回放**: 脚本顶层调用 `musicxx.capability.implement`
/// 等注册接口时先在 JS 侧
///   先记下来; 脚本执行结束、引擎回到框架线程后再回放注册 —— 避免"框架线程等 JS、JS
///   等框架线程" 的互锁 (无死锁不变式);
/// - **规则与动态库插件一致**:
/// 命名空间校验、未知能力拒绝、禁用/卸载摘除注册都沿用同一套约定
///   (调用只做命名空间校验: 权限声明由 Dart 侧展示, 不做运行时校验)。
///
/// 线程约定:
/// - `JSRuntime`/`JSContext`/`JSValue` 只在共享 JS 线程上访问;
/// - 插件框架生命周期入口 (builtin*) 与能力处理器由框架线程调用;
/// - `requestAppCapability` / `respondAppCapability` / `cancelAppCapabilitiesOf` 允许任意线程。
#pragma once

#include "musicxx_host.h"

#include "musicxx/plugin/api/plugin_api.h"
#include "pluginxx/api/abi.h"

#include <array>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace musicxx {
namespace extern_plugin {

/// JS插件运行时 (共享 1 条 JS 线程; 进程内单例, 与插件框架同生命周期)
class JsEngine final : public InternalAppCapabilityRelay,
                       public std::enable_shared_from_this<JsEngine> {
public:
  ~JsEngine() override;

  /// 创建引擎 (不启动线程)
  static std::shared_ptr<JsEngine> create(MusicxxHostManager *mgr);

  /// 本次构建是否包含 JS 运行时 (缺 QuickJS 子模块时为 false)
  static bool available();

  /// 启动共享 JS 线程 (幂等)
  int32_t start(std::string &err);

  /// 停止共享 JS 线程 (幂等; 会先释放全部实例上下文)
  void stop();

  bool running() const { return running_.load(std::memory_order_acquire); }

  /* ---------- 内置插件槽位 (js:<pluginId>) ---------- */

  /// 登记/更新一个 JS插件的内置槽位 (加载前调用; 框架线程)
  ///
  /// `scriptPaths` 按清单 `scripts` 的顺序: 同一个 JS 上下文里依次执行。
  bool registerBuiltin(const std::string &pluginId,
                       const std::vector<std::string> &scriptPaths,
                       const std::string &version, std::string &err);

  /// 注销槽位 (卸载完成/加载失败回滚时调用; 框架线程)
  void unregisterBuiltin(const std::string &pluginId);

  bool hasBuiltin(const std::string &pluginId) const;

  /// 把内置插件提供者交给插件框架 (进程级; 幂等)
  static void installBuiltinProvider();

  /* ---------- JS 桥接 (primitive 用; 线程安全) ---------- */

  std::string bridgeHostInfo() const;
  void bridgeLog(const std::string &pluginId, int32_t level,
                 const std::string &message);
  int32_t bridgePublish(const std::string &pluginId, const std::string &topic,
                        const std::string &payload);
  int64_t bridgeTimerSet(const std::string &instance, int64_t delayMs,
                         bool repeat);
  void bridgeTimerClear(const std::string &instance, int64_t timerId);

  /// 声明项操作 (op = register | unregister; 只在 JS 线程调用)
  ///
  /// 脚本顶层登记阶段 (`liveRegistrations == false`) 只把操作记在实例上, 等
  /// [applyRegistrations] 在框架线程回放 (这样注册错误能即刻上报, 也不会出现
  /// "框架线程等 JS、JS 等框架线程" 的互锁);
  /// 运行期则**投递不等待**地交给框架线程。
  void bridgeUiItemOp(const std::string &instanceName, const std::string &op,
                      const std::string &name, const std::string &type,
                      const std::string &dataJson, int32_t order);

  /// 内容操作 (op = register | unregister | push; 只在 JS 线程调用)
  ///
  /// - `register`: `payloadJson` 是 `{slot, deps, order, minIntervalMs}`;
  /// - `unregister`: `payloadJson` 空;
  /// - `push`: `payloadJson` 是这次要给的内容 (`{json, data}`);
  /// - 与 [bridgeUiItemOp] 同一套"顶层记账 / 运行期投递"规则。
  void bridgeUiContentOp(const std::string &instanceName, const std::string &op,
                         const std::string &id,
                         const std::string &payloadJson);

  /// 槽位操作 (op = define | undefine | update; 只在 JS 线程调用)
  ///
  /// - `define`: `payloadJson` 是 `{kind}`;
  /// - `undefine`: `payloadJson` 空;
  /// - `update`: `id` 是槽位, `payloadJson` 是 `{"ids":[…]}` (空数组 = 该槽位全部);
  /// - 同一套"顶层记账 / 运行期投递"规则。
  void bridgeUiSlotOp(const std::string &instanceName, const std::string &op,
                      const std::string &id, const std::string &payloadJson);

  /// 让 JS 插件生成一次内容 (**任意线程**; 异步)
  ///
  /// 生成函数必须在 JS 线程执行, 而 JS 线程此刻可能正等一个应用能力的结果
  /// (框架线程在等它就是互锁), 所以这里只投递, 结果交给 `done`:
  /// `done(json, error)` 在 JS 线程上调用, 调用方自己投递回框架线程。
  void requestUiContent(const std::string &instanceName,
                        const std::string &fullId,
                        const std::string &contextJson,
                        std::function<void(std::string, std::string)> done);

  /// 能力操作 (op = register | unregister; 只在 JS 线程调用)
  ///
  /// 与 [bridgeUiOp] 同一套规则: 顶层登记阶段只记下来 (由
  /// [applyRegistrations] 回放), 运行期投递到框架线程执行 —— 否则
  /// `musicxx.capability.implement/unregister` 只改了 JS 侧的表, 插件框架注册没变
  /// (表现为"注销了但每次派发仍然跨线程调用", 或"新注册的能力永远不触发")。
  void bridgeImplementationOp(const std::string &instanceName, const std::string &op,
                              const std::string &capabilityId, int32_t priority,
                              const std::string &ownerTag,
                              const std::string &phase);

  /// 运行期动态订阅 (投递到框架线程建立订阅; 顶层声明由回放处理)
  ///
  /// `optionsJson` 是这个订阅方自己的通知频率 (`{"intervalMs":200,"mode":"delay"}`,
  /// 空串 = 不限频)。
  void bridgeSubscribeHost(const std::string &instanceName,
                           const std::string &topic,
                           const std::string &optionsJson);

  /// 运行期声明自己的一个广播频道 (顶层声明由回放处理)
  void bridgeDeclareBroadcast(const std::string &instanceName,
                              const std::string &declJson);

  /// 同步读一个频道的当前值 (内部加锁, 不投递; 没有当前值返回空串)
  std::string bridgeBroadcastRead(const std::string &key);

  /// 同步读一个频道的声明与状态 (未声明返回空串)
  std::string bridgeBroadcastInfo(const std::string &key);

  /// 同步列频道 (返回 JSON 数组文本)
  std::string bridgeBroadcastList(const std::string &prefix);

  /// 结束本插件的一条流 (任意线程; 只有频道所有者能结束)
  ///
  /// 返回插件框架的结果码: `0` = 已结束（重复结束也是 0）；`-2` = 插件登记还没回放完
  /// （顶层的声明还没交给框架）；`-4` = 频道不存在 / 不是所有者；`-6` = 不是自己
  /// 命名空间下的频道。
  ///
  /// 在调用方线程直接调注册表 (与发布同一套做法): 投递到框架线程再等,
  /// 会和"框架线程等 JS 处理器返回"互锁。
  int32_t bridgeEndBroadcast(const std::string &pluginId,
                             const std::string &topic,
                             const std::string &reasonJson);

  /// 裁决型能力的异步结算 (只在 JS 线程调用)
  ///
  /// 裁决处理器返回 Promise 时, 宿主不会等任何一个线程: JS 侧在那之前已经拿到
  /// 一个等待 id, Promise 结算后调用本接口, 结果直接交给这次派发的完成通知
  /// (`notify->done`)。**找不到等待 id 的结算直接丢弃** (调用已经收尾 / 实例已停),
  /// 因此不会出现"用了过期裁决"的情况。
  void bridgeImplementationWaitResolve(const std::string &waitId,
                             const std::string &json);

  /// 能力处理器的异步结算 (只在 JS 线程调用)
  ///
  /// 能力处理器返回 Promise 时 (`musicxx.capability.register` 的处理器写成
  /// `async`), JS 侧登记等待并在结算后把结果交给对应的等待槽 —— 与裁决型能力的
  /// Promise 同一套做法, 框架线程在此期间一直等 (没有等待超时)。
  void bridgeCapabilityWaitResolve(const std::string &waitId,
                                   const std::string &json);

  /// 本实例统计 JSON (任意线程; 只读原子字段)
  std::string instanceStatsJson(const std::string &instanceName) const;

  /* ---------- 网络能力 (musicxx.net 表; 任意线程) ---------- */

  /// 同步网络操作 (op + 参数 JSON → 结果 JSON)
  ///
  /// 结果和错误都以 JSON 给出 (`{ok:false,error,message}`) —— JS 侧只负责解析。
  std::string bridgeNetCall(const std::string &instanceName,
                            const std::string &op,
                            const std::string &argsJson);

  /// 取消一个进行中的异步请求 (HTTP 客户端)
  std::string bridgeNetCancel(const std::string &instanceName,
                              int64_t requestId);

  /// 把一条插件网络事件直接投递到 JS 线程 (**任意线程**; 投递后立即返回)
  ///
  /// 为什么不走事件总线: 插件框架派发"返回 Promise 的能力"时会**等**着它结算,
  /// 而事件总线在框架线程上派发 —— 两边一起等就是死锁。网络事件直接投递到
  /// JS 线程, 所以"在返回 Promise 的能力里 await 网络事件"是安全的。
  /// (原生插件的网络事件仍走事件总线: 原生处理器本来就不能阻塞框架线程。)
  void deliverNetEvent(const std::string &pluginId,
                       const std::string &payloadJson);

  /// 某实例的 JS 堆用量 (任意线程; 负数 = 未采样)
  int64_t jsHeapBytesOf(const std::string &instanceName) const;

  /// 跨插件能力调用 (只在 JS 线程调用)
  ///
  /// - 目标是 JS插件: **同一 JS 线程上直接调用**, 结果同步返回 (返回
  /// [kCallCapabilityDone]);
  /// - 目标是原生/内置插件: 投递到框架线程执行 (原生处理器只能在框架线程跑),
  /// 结果稍后经
  ///   `ext.onCapabilityResult(id, json)` 回到 JS 线程 —— JS
  ///   侧**不等待框架线程** (无锁/无死锁不变式: 框架线程可能正等待 JS 处理器)。
  ///
  /// 返回: `kCallCapabilityDone` = outJson 有结果; `kCallCapabilityPending` =
  /// 已受理, *outPendingId 是回执 id; 负数 = 立即失败 (err 说明原因)。
  static constexpr int32_t kCallCapabilityPending = 1;
  static constexpr int32_t kCallCapabilityDone = 0;

  int32_t callCapability(const std::string &callerInstance,
                         const std::string &targetId, const std::string &name,
                         const std::string &argsJson, uint32_t timeoutMs,
                         int64_t *outPendingId, std::string &outJson,
                         std::string &err);

  /// 可选执行上限已移除: 插件框架不限制脚本执行时长 (死循环会占住共享 JS 线程,
  /// 由插件开发者自己避免)。

  /// 刷新框架信息缓存 (框架线程: 语言/配置变化时调用)
  void setHostInfoCache(const std::string &json);

  /* ---------- 内部数据结构 (框架内部使用, 不是对外约定) ---------- */

  /// 一个已注册的能力处理器 (生命周期 = 实例)
  struct Implementation {
    JsEngine *engine = nullptr;
    std::string instance; ///< js:<id>
    std::string pluginId;
    std::string capabilityId;
    std::string ownerTag;
    /// 参与方式 (`MUSICXX_CAPABILITY_PHASE_*`): 同一条能力上可以分别登记前链 /
    /// 实现链 / 后链
    int32_t phase = 0;
  };

  /// 一个已声明的能力 (生命周期 = 实例)
  struct CapabilityHandler {
    JsEngine *engine = nullptr;
    std::string instance;
    std::string pluginId;
    std::string shortName; ///< 脚本里注册的短名
    std::string fullName; ///< `plugin.<pluginId>.<短名>` (注册与撤销用)
  };

  /// 一个事件订阅的持有者 (回调 ud 指向它; 生命周期 = 实例)
  struct SubscriptionHolder {
    JsEngine *engine = nullptr;
    std::string instance;
    std::string topic;
    /// 订阅频率选项 JSON (`{"intervalMs":200,"mode":"delay"}`; 空串 = 不限频)
    std::string options;
    /// 所有者已经结束这条流 (宿主随之摘掉了这条订阅): 记账留着也不当真
    std::atomic<bool> ended{false};
    /// 自己的弱引用: 结束之后记账可能在已经投递的任务跑之前被摘掉,
    /// 投递时先 lock 一下, 拿不到就不跑了 (不再碰到已释放的持有者)
    std::weak_ptr<SubscriptionHolder> weakSelf;
  };

  /// 脚本定时器 (`musicxx.timer.*`)
  struct Timer {
    int64_t id = 0;
    std::string instance;
    int64_t dueMs = 0;
    int64_t intervalMs = 0;
    bool repeat = false;
  };

  /// 未完成的能力调用 (JS 侧登记; 任意线程读写, 由 mutex_ 保护)
  struct PendingAppCapability {
    int64_t requestId = 0;
    std::string instance;
    std::string pluginId;
    std::string capability;
    int64_t deadlineMs = 0;
  };

  /// 一个 JS插件实例 (JSRuntime/JSContext 只在 JS 线程访问)
  struct Instance {
    JsEngine *engine = nullptr;
    std::string id;
    std::string name; ///< js:<id>
    /// 本实例的脚本（按清单 `scripts` 顺序，同一个上下文里依次执行）
    std::vector<std::string> scriptPaths;
    std::string configPath;
    std::string version;
    std::string argsJson;
    void *rt = nullptr;  ///< JSRuntime*
    void *ctx = nullptr; ///< JSContext*

    /// 框架侧实例指针 (create 时从 host 视图解析; 与实例同生命周期)
    MusicxxHostInstance *hostInst = nullptr;

    std::vector<std::shared_ptr<Implementation>> implementations;
    std::vector<std::shared_ptr<CapabilityHandler>> capabilities;
    std::vector<std::shared_ptr<SubscriptionHolder>> subscriptions;    bool registrationsApplied = false;
    bool scriptLoaded = false;

    /// 运行期注册是否已生效 (脚本顶层登记阶段为 false; JS 线程读, 框架线程写)
    std::atomic<bool> liveRegistrations{false};

    /// 脚本顶层登记的 UI 操作 (JS 线程写, 框架线程在回放时取走)
    ///
    /// `kind` 决定投给哪张表: 声明项 / 内容 / 槽位。
    struct PendingUiOp {
      std::string kind; ///< item | content | slot
      std::string op;   ///< register | unregister | push | define | undefine | update
      std::string name; ///< 声明项 id / 内容 id / 槽位 id
      std::string type; ///< 声明项类型 (内容与槽位不用)
      std::string dataJson; ///< 声明项 data / 内容或槽位的参数
      int32_t order = 0;
    };
    std::vector<PendingUiOp> pendingUiOps;

    /// 脚本顶层发布的广播 (声明要到注册回放才落到框架上, 先存着; 回放完再按顺序发)
    ///
    /// - 不存的话, 顶层 `declare` + `publish` 的初始值会发到"还没声明"的频道上被拒；
    /// - JS 线程写, 框架线程在 [applyRegistrations] 里取走 (用 `JsEngine::mutex_` 保护)。
    std::vector<std::pair<std::string, std::string>> pendingPublishes;

    std::atomic<int64_t> jsRuns{0};
    std::atomic<int64_t> errors{0};
    /// JS 堆用量 (字节; 负数 = 还没采样过; 只观测不限制)
    std::atomic<int64_t> jsHeapBytes{-1};

    /// 裁决型能力的 Promise 结算次数 (异步裁决)
    std::atomic<int64_t> asyncDispatchSettled{0};
  };

  /* ---------- 插件框架内置插件入口 (C ABI 形态; 插件框架在框架线程调用) ---------- */

  /// 内置插件入口 (C ABI 形态; 插件框架在框架线程调用)

  /// 元信息 (插件框架先填好 api_version / struct_size, 这里只写其余字段)
  static const PluginxxInfo *builtinInfo();
  static int32_t PLUGINXX_CALL builtinGetInfo(PluginxxInfo *out);
  static void PLUGINXX_CALL builtinCreate(const PluginxxHost *host,
                                         void **outCtx,
                                         const PluginxxOperatorNotify *notify,
                                         PluginxxString *errorOut);
  static void PLUGINXX_CALL builtinStop(void *ctx,
                                        const PluginxxOperatorNotify *notify,
                                        PluginxxString *errorOut);
  static void PLUGINXX_CALL builtinDestroy(void *ctx,
                                           const PluginxxOperatorNotify *notify,
                                           PluginxxString *errorOut);

  /// 内置插件描述数组 (插件框架要求地址稳定; 固定容量槽位表, 见 js_engine.cpp)
  static const PluginxxBuiltinInfo *builtinPlugins(uint64_t *count);
  static const PluginxxBuiltinManifest *builtinManifests(uint64_t *count);

  /* ---------- 能力处理器 (框架线程调用; 见 Implementation) ---------- */

  static void *PLUGINXX_CALL implementationStart(
      void *ctx, const PluginxxHost *callerHost,
      const PluginxxStringView *method, const PluginxxStringView *argsJson,
      const PluginxxOperatorNotify *notify, PluginxxString *errorOut);

  /// 能力处理器 (插件框架在框架线程调用; 内部投递到 JS 线程并等待结果)
  static void *PLUGINXX_CALL capabilityStart(
      void *ctx, const PluginxxHost *callerHost,
      const PluginxxStringView *method, const PluginxxStringView *argsJson,
      const PluginxxOperatorNotify *notify, PluginxxString *errorOut);

  /// 事件订阅回调 (框架线程调用; 只投递到 JS 线程, 不等待)
  static void PLUGINXX_CALL eventTrampoline(const PluginxxStringView *eventJson,
                                            void *userData);

  /// 流结束回调 (框架线程调用; 与 [eventTrampoline] 同一个 `ud`)
  static void PLUGINXX_CALL endTrampoline(const PluginxxStringView *reasonJson,
                                          void *userData);

  /// 变量等待的完成回调 (框架线程调用; 只投递到 JS 线程, 不等待)

  /* ---------- InternalAppCapabilityRelay (任意线程) ---------- */

  bool respondAppCapability(int64_t requestId, int32_t status,
                     const std::string &resultJson) override;
  void cancelAppCapabilitiesOf(const std::string &instanceName) override;

  /// JS 侧发起能力调用 (任意线程; 不阻塞): 校验命名空间 → 登记 → 推事件给 Dart
  int32_t requestAppCapability(MusicxxHostInstance *inst, const std::string &action,
                        const std::string &argsJson, uint32_t timeoutMs,
                        int64_t *outRequestId);

  /// 运行时统计 (管理页/调试页)
  std::string statsJson() const;

  /// 实例数 (测试/统计用)
  int32_t instanceCount() const;

private:
  JsEngine();

  /* ---------- JS 线程 ---------- */

  /// 采样 JS 堆用量 (JS 线程调用; 结果写入实例字段供统计读取)
  void sampleHeap(const std::shared_ptr<Instance> &inst);

  /// 在框架线程上建立一个事件订阅 (幂等; 同一 (实例, 主题, 频率) 只建一次)
  void ensureSubscriptionOnHost(const std::shared_ptr<Instance> &inst,
                                const std::string &topic,
                                const std::string &optionsJson);

  /// 在框架线程上执行一次运行期能力操作 (register / unregister)
  void applyImplementationOpOnHost(const std::shared_ptr<Instance> &inst,
                                   const std::string &op,
                                   const std::string &capabilityId, int32_t priority,
                                   const std::string &ownerTag,
                                   const std::string &phase);

  /// 取回脚本登记的 UI 操作 (框架线程; 回放后清空实例上的缓存)
  std::vector<Instance::PendingUiOp>
  takePendingUiOps(const std::shared_ptr<Instance> &inst);

  /// UI 操作的公共实现: 顶层阶段记账, 运行期投递到框架线程 (JS 线程调用)
  void bridgeUiOp(const std::string &instanceName, const std::string &kind,
                  const std::string &op, const std::string &name,
                  const std::string &type, const std::string &payloadJson,
                  int32_t order);

  /// 界面操作被拒绝时记一条事件与日志 (框架线程)
  void reportUiOpError(const std::string &pluginId, const std::string &kind,
                       const std::string &op, const std::string &name,
                       int32_t code);

  /// 在框架线程上声明一个广播频道 (运行期与注册回放共用)
  int32_t applyBroadcastDeclOnHost(const std::shared_ptr<Instance> &inst,
                                   const std::string &declJson);

  int32_t startThread(std::string &err);
  void runLoop();
  void postTask(std::function<void()> fn);
  int64_t nextWaitMsLocked() const;
  void fireDueTimers();
  void expireActions();

  /* ---------- 实例生命周期 (框架线程调用; 内部经 JS 线程执行脚本) ----------
   */

  static std::shared_ptr<Instance> instanceFromHost(const PluginxxHost *host,
                                                    std::string &err);
  /// 按实例名取实例 (任意线程; 保活返回)
  std::shared_ptr<Instance> lookupInstance(const std::string &name) const;
  int32_t startInstance(const std::shared_ptr<Instance> &inst,
                        std::string &err);
  void stopInstance(const std::shared_ptr<Instance> &inst);
  void destroyInstance(const std::shared_ptr<Instance> &inst);

  /// 在 JS 线程上建 runtime/context, 装好 `musicxx` 全局并执行脚本顶层
  bool runScriptOnJsThread(const std::shared_ptr<Instance> &inst,
                           std::string &err);

  /// 回放脚本顶层登记的注册 (框架线程; 能力/能力/事件订阅)
  void applyRegistrations(const std::shared_ptr<Instance> &inst);
  /// 摘除本实例的全部注册 (框架线程)
  void detachRegistrations(const std::shared_ptr<Instance> &inst);

  /* ---------- JS 调用桥 (只在 JS 线程调用) ---------- */

  /// 调用实例里的全局函数并取字符串结果 (`__ext.<fnName>`); 失败返回 false
  bool callBridgeString(const std::shared_ptr<Instance> &inst,
                        const char *fnName,
                        const std::vector<std::string> &args, std::string &out);

  /// 记录统计 + 日志 (任意线程)
  void logPlugin(const std::string &pluginId, int32_t level,
                 const std::string &message);

  MusicxxHostManager *mgr_ = nullptr;

  /// 框架信息缓存 (start/语言变化时刷新; 供 JS 侧同步读,
  /// 避免跨线程读管理器字段)
  mutable std::mutex hostInfoMutex_;
  std::string hostInfoJson_;

  std::atomic<bool> running_{false};
  std::atomic<bool> stopping_{false};

  /// 上次 JS 堆采样的时刻 (JS 线程使用)
  int64_t heapSampledAtMs_ = 0;

  /// 等待凭据的编号计数器 (任意线程)
  ///
  /// 四处等待共用一个号段: 跨插件调用的回执号 (JS→原生 / JS→JS)、能力处理器的等待凭据、
  /// 裁决型处理器的等待凭据。它们最后都在 JS 侧的 `capabilityWaiters` /
  /// `pendingCapabilityWaits` 或 C++ 侧的等待表里按号查找, 号段分开就会撞号错投。
  std::atomic<int64_t> nextWaitId_{1};

  /// 取下一个等待号 (任意线程; 全局唯一)
  int64_t allocateWaitId() {
    return nextWaitId_.fetch_add(1, std::memory_order_relaxed);
  }

  mutable std::mutex mutex_;
  std::condition_variable cv_;

  /// JS 线程任务 (带入队时刻, 用于"排队等待时长"统计)
  struct Task {
    int64_t enqueuedMs = 0;
    std::function<void()> fn;
  };

  std::deque<Task> tasks_;
  std::vector<Timer> timers_;
  int64_t nextTimerId_ = 1;

  /// 任务排队等待时长 (最近一次 / 历史最大; 只观测不限制)
  std::atomic<int64_t> queueWaitLastMs_{0};
  std::atomic<int64_t> queueWaitMaxMs_{0};

  /// 已加载的实例 (key = js:<id>; 任意线程读写)
  std::map<std::string, std::shared_ptr<Instance>, std::less<>> instances_;

  /// 未完成的能力调用 (任意线程读写)
  std::map<int64_t, PendingAppCapability> pendingAppCapabilities_;
  std::atomic<int64_t> nextRequestId_{1};

  /// 裁决型能力的等待凭据 (key = 等待 id)
  ///
  /// 派发那一侧 (框架线程) 在 [implementationStart] 里登记, 不阻塞任何线程;
  /// JS 侧的 Promise 结算时取走, 结果直接交给 `notify->done`。
  struct ImplementationWait {
    std::string                                   instance; ///< js:<id> (统计归属)
    std::function<void(const std::string &)>      deliver;  ///< 结果该怎么交回去
  };

  std::map<int64_t, ImplementationWait> implementationWaits_;

  /// 登记等待凭据 (任意线程); 返回等待 id
  int64_t beginImplementationWait(const std::string &instance,
                                  std::function<void(const std::string &)> deliver);
  /// 正常完成: 移除等待凭据 (JS 侧若再结算, 找不到条目即丢弃)
  void finishImplementationWait(int64_t waitId);
  /// 取走一条等待凭据并把结果交给它 (找不到 = 已经完成 / 已清理)
  void deliverImplementationWait(int64_t waitId, std::string text);
  /// 实例停止/卸载时收尾它的等待凭据 (按失败交回去, 派发那边不会一直等)
  void clearImplementationWaitsOf(const std::string &instance);

  /// 能力处理器的等待凭据 (与能力同一套做法; 处理器返回 Promise 时用)
  ///
  /// 与 dispatch 的差别: 这里不存等待槽 (不会阻塞任何线程), 只存一份"结果该怎么
  /// 交回"的回调。处理器返回 Promise 时, JS 侧结算后经 `ext.capabilityWaitResolve`
  /// 调它; 同步返回时同样走它 —— 两条路只写一遍收尾。
  struct CapabilityWait {
    std::string                      instance;
    std::function<void(std::string)> deliver;
  };

  std::map<int64_t, CapabilityWait> capabilityWaits_;

  int64_t beginCapabilityWait(const std::string &instance,
                             std::function<void(std::string)> deliver);
  void finishCapabilityWait(int64_t waitId);
  /// 取走一条等待凭据并把结果交给它 (找不到 = 已经完成 / 已清理)
  void deliverCapabilityWait(int64_t waitId, std::string text);
  void clearCapabilityWaitsOf(const std::string &instance);

  /// 一次 JS 能力调用的"已受理"凭据 (交回主程序的句柄就是它的地址)
  struct CapabilityCall {
    std::atomic<bool> completed{false};
  };

  /// 保留一份凭据 (已完成的在下次登记时清掉)
  void keepCapabilityCall(const std::shared_ptr<CapabilityCall> &call);

  /// 把 JS 侧交回的 `{ok, result|error}` 折成主程序结果并完成通知 (恰好一次)
  static void finishCapabilityCall(const std::shared_ptr<CapabilityCall> &call,
                                  const PluginxxOperatorNotify &notify,
                                  std::string text);

  std::vector<std::shared_ptr<CapabilityCall>> capabilityCalls_;

  /// "JS插件 → JS插件"的异步能力调用 (key = pendingId)
  ///
  /// 同一条 JS 线程上就地调用目标插件的处理器: 处理器同步返回时结果当场拿到;
  /// 返回 Promise 时记在这里 (`{调用方实例, 目标实例}`), 等 JS 侧结算后经
  /// `ext.capabilityWaitResolve` 交回来, 再由 [deliverCapabilityResult] 按调用方实例
  /// 回执（`ext.onCapabilityResult(pendingId, json)`）—— 一次性条目, 取走即删。
  std::map<int64_t, std::pair<std::string, std::string>> jsCallWaits_;

  /// 把能力结果回执给调用方插件 (必须在 JS 线程上调用)
  void deliverCapabilityResult(const std::string &callerInstance,
                               int64_t pendingId, const std::string &json);

  std::thread worker_;

  // 说明: 内置槽位表 (`js:<pluginId>` 的合成描述)
  // 与"当前引擎"指针是**进程级静态** (插件框架为进程单例), 定义在 js_engine.cpp
  // 的匿名命名空间里。
};

} // namespace extern_plugin
} // namespace musicxx
