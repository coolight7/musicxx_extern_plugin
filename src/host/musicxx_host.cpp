/// musicxx 外部插件原生插件框架: 管理器核心
/// (配置/启停/事件/专用能力/插件框架生命周期接口/插件管理)

#include "musicxx_host.h"

#include "host_inspect.h"
#include "host_json.h"
#include "host_manifest.h"
#include "host_naming.h"
#include "js/js_engine.h"

#include "pluginxx/api/net.h"
#include "pluginxx/host/abi_util.h"
#include "pluginxx/host/manifest.h"
#include "pluginxx/host/manifest_targets.h"
#include "utilxx_base/json.h"
#include "utilxx_base/log.h"

#include <asio/as_tuple.hpp>
#include <asio/co_spawn.hpp>
#include <asio/detached.hpp>
#include <asio/steady_timer.hpp>
#include <asio/thread_pool.hpp>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace musicxx {
namespace extern_plugin {

namespace fs = std::filesystem;

using utilxx_base::Json;

namespace {

int64_t nowWallMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(
             std::chrono::system_clock::now().time_since_epoch())
      .count();
}

/// steady 时钟毫秒 (速率窗口/耗时统计用; 不受系统时间调整影响)
int64_t steadyNowMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(
             std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

/// 当前线程标识文本 (诊断日志用)
std::string currentThreadIdText() {
  std::ostringstream oss;
  oss << std::this_thread::get_id();
  return oss.str();
}

/// 能力 id 列表 → JSON 数组（插件生命周期事件里的 `capabilities` 字段）
///
/// Dart
/// 侧收到生命周期事件后会按这份列表逐个回查插件框架里的处理器数量：能力注册表
/// 靠 `musicxx.capability.changed`
/// 事件维护，事件丢一条就会停在旧值（表现为"插件注册过
/// 的能力不再被派发"），这份随事件带上来的列表是它的对齐依据。
Json capabilityIdsJson(const std::vector<std::string> &ids) {
  Json arr = Json::array();
  for (const std::string &id : ids) {
    arr.push_back(id);
  }
  return arr;
}

/// 字符串列表 → JSON 数组（清单字段 permissions / platforms 等共用）
Json stringArrayJson(const std::vector<std::string> &values) {
  Json arr = Json::array();
  for (const std::string &value : values) {
    arr.push_back(value);
  }
  return arr;
}

/// 多目标包的分支选择结果 → JSON 数组（扫描项与已加载项共用同一套字段）
Json pluginTargetsJson(const pluginxx::PluginxxTargets &targets) {
  Json branches = Json::array();
  for (const auto &branch : targets.all) {
    Json node;
    node["tag"] = branch.tag;
    node["dir"] = branch.dir;
    node["lib"] = branch.lib;
    node["os"] = branch.os;
    node["arch"] = branch.arch;
    node["universal"] = branch.universal;
    /// 与当前环境的匹配等级: 3 系统+架构 / 2 系统 / 1 架构 / 0 通用 / -1 不匹配
    node["match"] = branch.matchLevel;
    node["selected"] = branch.selected;
    branches.push_back(std::move(node));
  }
  return branches;
}

/// 清单字段 → 列表项（扫描项与已加载项共用同一套字段名）
///
/// 管理页在插件加载完成后改用已加载快照，已加载项必须给出与扫描项相同的清单字段
/// （作者 / 权限 / 脚本 / 平台 / 分支等），否则这些信息在启用后消失。
/// `id` / `kind` / `version` / `description` 由调用方写：已加载项优先用实例自己的值。
void applyManifestFields(Json &item, const MusicxxPluginInspect &info) {
  item["dir"] = info.dirName;
  item["entry"] = info.entry;
  item["author"] = info.author;
  item["homepage"] = info.homepage;
  item["apiVersion"] = info.apiVersion;
  item["depends"] = stringArrayJson(info.depends);
  item["optionalDepends"] = stringArrayJson(info.optionalDepends);
  item["permissions"] = stringArrayJson(info.permissions);
  item["platforms"] = stringArrayJson(info.platforms);
  item["arch"] = stringArrayJson(info.arch);
  // JS插件的脚本清单（按顺序执行；空 = 用 entry / plugin.js）——管理页据此展示
  if (info.kind == "js") {
    item["scripts"] = stringArrayJson(info.scripts);
  }
  // 多目标布局信息（管理页展示"用了哪个分支 / 包里有哪些分支"）：
  // target 为空串 = 用插件根目录的库文件；targets 含未匹配当前环境的分支
  if (info.kind == "native") {
    item["target"] = info.targets.selectedTag;
    item["targetEntry"] = info.targets.selectedLib;
    item["targetsDir"] = info.targets.dirName;
    item["targets"] = pluginTargetsJson(info.targets);
  }
}

/* ==================== 开发者日志 sink ==================== */

/// 框架侧日志输出口 (stderr)
///
/// 背景: 插件框架库静态链入 cxx_utilxx_base, 它自带日志分发器**但默认没有任何
/// sink**, 因此原生侧出问题时"完全没有日志可看"(Dart 未接入时尤其明显)。
/// 这里提供最小可用的诊断出口: 环境变量 `MUSICXX_EXTERN_PLUGIN_LOG_STDERR=1`
/// 时把插件框架与插件的日志写到 stderr; 正式写入磁盘/转发由 Dart 侧配置。
class StderrLogSink final : public utilxx_base::ThreadedLogSink {
public:
  /// 必须在最派生类析构里停线程 (基类析构时虚表已切换, 见 ThreadedLogSink 说明)
  ~StderrLogSink() override { shutdownThread(); }

protected:
  void onLog(const utilxx_base::LogEntry &entry) override {
    std::fprintf(stderr, "[musicxx_ext][%s] %s\n", levelName(entry.level),
                 entry.message.c_str());
    std::fflush(stderr);
  }

private:
  static const char *levelName(utilxx_base::LogLevel level) {
    switch (level) {
    case utilxx_base::LogLevel::Trace:
      return "trace";
    case utilxx_base::LogLevel::Debug:
      return "debug";
    case utilxx_base::LogLevel::Info:
      return "info";
    case utilxx_base::LogLevel::Warn:
      return "warn";
    case utilxx_base::LogLevel::Error:
      return "error";
    default:
      return "out";
    }
  }
};

/// 安装 stderr 日志 sink (幂等)
///
/// - 注册方必须持有 shared_ptr (分发器只持 weak_ptr),
/// 因此把强引用放在**故意泄漏**的
///   静态持有者里: 避免进程退出时 sink 与分发器的静态析构顺序问题;
/// - 仅当环境变量显式打开时安装, 默认零开销 (不写任何输出)。
void ensureStderrLogSink() {
  static std::shared_ptr<StderrLogSink> *holder = nullptr;
  if (holder) {
    return;
  }
  const char *env = std::getenv("MUSICXX_EXTERN_PLUGIN_LOG_STDERR");
  if (!env || *env == '\0' || std::string_view{env} == "0") {
    holder =
        new std::shared_ptr<StderrLogSink>{}; ///< 记住"已检查过", 不重复判断
    return;
  }
  holder =
      new std::shared_ptr<StderrLogSink>{std::make_shared<StderrLogSink>()};
  utilxx_base::LogDispatcher::instance().addSink(*holder);
  std::fprintf(
      stderr,
      "[musicxx_ext] stderr logging is on (MUSICXX_EXTERN_PLUGIN_LOG_STDERR)\n");
}

/// 当前插件框架的规范架构名（编译目标）
///
/// 判定与多目标分支选择共用一份实现（`pluginxx::currentTargetArch()`，见
/// `pluginxx/host/manifest_targets.h`）：上报给插件的架构、清单 `arch`
/// 声明、分支目录标签比较的必须是同一个名字。
std::string hostArch() { return pluginxx::currentTargetArch(); }

std::string viewToString(const MusicxxExternPluginStringView &v) {
  if (!v.data || v.size == 0) {
    return {};
  }
  return std::string{v.data, static_cast<size_t>(v.size)};
}

} // namespace

/* ==================== HostContext ==================== */

HostContext::HostContext() : guard(asio::make_work_guard(io)) {}

HostContext::~HostContext() {
  guard.reset();
  io.stop();
  if (thread.joinable()) {
    thread.join();
  }
  if (pluginThread) {
    pluginThread->stop();
    pluginThread->join();
    pluginThread.reset();
  }
  if (workers) {
    workers->stop();
    workers->join();
    workers.reset();
  }
}

/* ==================== 创建 / 配置 ==================== */

MusicxxHostManager::MusicxxHostManager(asio::any_io_executor ex)
    : Base(std::move(ex)) {
  // 事件后端在构造期就绪 (DomainServices 的任何入口都可能被调用)
  // 广播注册表由插件框架创建 (PluginHostCore::broadcasts()); 宿主只负责
  // 按 id 前缀补默认声明, 见 ensureBroadcastChannel()
  // 插件网络能力: 自己的网络线程; 事件发到插件框架事件总线,
  // 异步完成回调投递回框架线程
  netHub_ = PluginNetHub::create(
      [this](const std::string &pluginId, const std::string &payload) {
        // JS插件: 直接投递到 JS 线程 (框架线程可能正在等一个返回 Promise
        // 的能力, 绕框架线程会把"等网络事件"变成互锁)
        if (auto engine = jsEngine()) {
          engine->deliverNetEvent(pluginId, payload);
        }
        // 原生插件: 走事件总线 (主题 `plugin.<id>.net`
        // 属于该插件自己的命名空间)
        broadcastPublishFrom(pluginId, "plugin." + pluginId + ".net", payload);
      },
      [this](std::function<void()> fn) {
        if (!ctx_) {
          return;
        }
        asio::post(ctx_->io, [fn = std::move(fn)]() mutable { fn(); });
      });
}

std::shared_ptr<MusicxxHostManager>
MusicxxHostManager::create(HostContext &ctx,
                           const MusicxxExternPluginHostConfig &cfg,
                           std::string &err) {
  if (cfg.struct_size != 0 &&
      cfg.struct_size < sizeof(MusicxxExternPluginHostConfig)) {
    err = "host_create: config struct_size mismatch (Dart and native library versions differ?)";
    return nullptr;
  }
  ensureStderrLogSink();
  auto mgr = std::shared_ptr<MusicxxHostManager>(
      new MusicxxHostManager(ctx.io.get_executor()));
  mgr->ctx_ = &ctx;
  mgr->setDomainServices(mgr.get());
  // 官方标识前缀 (`musicxx.`): 默认已是构建期注入的应用名, 这里显式写出来,
  // 一眼能看出这个宿主认什么前缀。
  mgr->setOfficialPrefix(pluginxx::appIdPrefix());
  mgr->applyConfig(cfg);
  return mgr;
}

void MusicxxHostManager::applyConfig(const MusicxxExternPluginHostConfig &cfg) {
  auto setIfPresent = [](std::string &dst,
                         const MusicxxExternPluginStringView &v) {
    const auto s = viewToString(v);
    if (!s.empty()) {
      dst = s;
    }
  };
  setIfPresent(appVersion_, cfg.app_version);
  setIfPresent(platform_, cfg.platform);
  setIfPresent(language_, cfg.language);
  setIfPresent(userPluginDir_, cfg.user_plugin_dir);
  setIfPresent(builtinPluginDir_, cfg.builtin_plugin_dir);
  setIfPresent(dataDir_, cfg.data_dir);
  // 网络能力的下载写入磁盘位置跟着数据目录走 (要在 start() 之前给)
  if (netHub_) {
    netHub_->setDataDir(dataDir_);
  }
  setIfPresent(logDir_, cfg.log_dir);
  setUiCapabilities(viewToString(cfg.ui_capabilities));

  logLevel_ = cfg.log_level;
  flags_ = cfg.flags;
  // 调试模式在启动时就由 log_level 决定（1 = debug 及以下即打开）：
  // 主程序用同一个字段表达“这次要不要记详细日志”，运行中改走 set_config。
  debugMode_.store(logLevel_ <= 1, std::memory_order_relaxed);
  // 必须在任何插件加载之前设好：模块日志门槛决定插件 trace/debug 会不会产生日志
  applyLogLevels();
  if (cfg.event_queue_capacity > 0) {
    events_.setCapacity(cfg.event_queue_capacity);
  }
  XX_LOGI(
      "[musicxx_ext] host config: app={} platform={} arch={} lang={} flags={} "
      "debug={} logLevel={}",
      appVersion_, platform_, hostArch(), language_, flags_, debugMode(),
      logLevel_);
}

void MusicxxHostManager::applyLogLevels() {
  // 模块名 = 源文件名（`XX_LOG*` 宏按 `__FILE__` 取），插件日志的模块名是
  // `plugin.<实例名>`（原生插件经 log 接口表，见 cxx_pluginxx 的 tables_impl.h）。
  // 未命中任何条目的模块不设门槛，所以这里把框架自己的模块逐个列出来。
  utilxx_base::LogLevel level = utilxx_base::LogLevel::Info;
  switch (logLevel_) {
  case 0:
    level = utilxx_base::LogLevel::Trace;
    break;
  case 1:
    level = utilxx_base::LogLevel::Debug;
    break;
  case 2:
    level = utilxx_base::LogLevel::Info;
    break;
  case 3:
    level = utilxx_base::LogLevel::Warn;
    break;
  default:
    level = utilxx_base::LogLevel::Error;
    break;
  }
  auto &dispatcher = utilxx_base::LogDispatcher::instance();
  static const char *kModules[] = {
      "musicxx_host", "musicxx_host_ui",     "musicxx_host_tables",
      "musicxx_extern_plugin_api", "js_engine", "host_manifest",
      // 插件日志（原生 / JS 都落在 plugin.<实例名> 下）
      "plugin.",
  };
  for (const char *module : kModules) {
    dispatcher.setModuleLevel(module, level);
  }
}

void MusicxxHostManager::setUiCapabilities(
    const std::string &capabilitiesJson) {
  if (capabilitiesJson.empty()) {
    return;
  }
  bool parseOk = false;
  Json caps = parseJsonSafe(capabilitiesJson, &parseOk);
  if (!parseOk || !caps.is_object()) {
    // 能力段是"给插件看的说明", 结构不对就不发布 (插件框架不解释它的内容)
    XX_LOGW("[musicxx_ext] the client ui capability section is not a JSON object, ignored");
    return;
  }
  uiCapabilitiesJson_ = caps.dump();
}

/* ==================== 启停 ==================== */

int32_t MusicxxHostManager::start(std::string &err) {
  if (running_.load(std::memory_order_acquire)) {
    return PLUGINXX_RESULT_OK;
  }
  if (!ctx_) {
    err = "host_start: host context missing";
    return PLUGINXX_RESULT_ERROR_STATE;
  }

  // 工作线程池 (插件 offload 用) + 框架线程 (唯一动态库插件执行线程)
  if (!ctx_->workers) {
    ctx_->workers = std::make_unique<asio::thread_pool>(2);
  }
  if (!ctx_->thread.joinable()) {
    ctx_->thread = std::thread([this] {
      try {
        ctx_->io.run();
      } catch (const std::exception &e) {
        XX_LOGE("[musicxx_ext] host io thread exited: {}", e.what());
      }
    });
  }
  // 插件代码执行线程: 处理器里可能有同步等待 (JS 应答 / 脚本求值 / 时钟),
  // 放在 IO 线程上会把整个框架卡住 (插件在处理器里调表还要等这条线程)。
  if (!ctx_->pluginThread) {
    ctx_->pluginThread = std::make_unique<asio::thread_pool>(1);
  }
  pluginxx::bindPluginExecutor(runtime(), ctx_->pluginThread->get_executor());
  running_.store(true, std::memory_order_release);
  startTime_ = std::chrono::steady_clock::now();

  // 广播的订阅限频补发: 注册表自己不计时, 由宿主给一个 asio 定时器。
  // 定时器回调投递到框架 IO 线程后执行 (补发回调在那条线程上跑,
  // 与发布同一线程)。
  {
    auto self = shared_from_this();
    broadcasts()->setScheduler(
        [self](int64_t delayMs, std::function<void()> task) {
          auto timer = std::make_shared<asio::steady_timer>(self->ctx_->io);
          timer->expires_after(
              std::chrono::milliseconds(delayMs > 0 ? delayMs : 0));
          timer->async_wait([self, timer, task = std::move(task)](
                                const utilxx_base::AsioErrorCode &ec) {
            if (ec) {
              return; ///< 框架收尾时定时器被取消
            }
            asio::post(self->ctx_->io, [self, task]() {
              if (task) {
                task();
              }
            });
          });
        });
    // 订阅数变化 (订阅 / 退订 / 插件卸载 / 删频道): 发一条只读通知给应用
    broadcasts()->setSubscriberChangeCallback(
        [self](std::string_view id, size_t subscribers) {
          if (!self->running_.load(std::memory_order_acquire)) {
            return;
          }
          Json payload;
          payload["id"] = std::string{id};
          payload["subscribers"] = static_cast<int64_t>(subscribers);
          asio::post(self->ctx_->io, [self, text = payload.dump()]() {
            self->pushEvent("musicxx.broadcast.subscribers", "", text);
          });
        });
  }

  // 应用的能力声明: 生成表 `capability_ids.g.h` 就是应用声明的权威副本。
  // 先声明好, 插件的 `invoke_capability` 才有"这条能力存在"可判 (没有实现行时
  // 交给 onAppCapabilityStart 转给应用)。
  declareAppCapabilities();

  // 网络能力: 独立线程 (与插件框架线程分开, 避免网络 I/O 占住插件执行)
  if (netHub_) {
    netHub_->start();
  }

  // 绑定 IO 线程标识 (关键): 管理器是在**调用方线程**构造的 (host_create),
  // 插件框架 PluginManagerBase 记录的是构造线程; 若不在框架线程上重绑, 各
  // vtable 入口会误判 "当前不在 IO 线程" → 投递回框架线程并同步等待,
  // 而框架线程正卡在该调用栈里 (插件 start/create/处理器都在这条线程上跑) →
  // 单线程执行器自锁。
  if (!bindIoThread()) {
    running_.store(false, std::memory_order_release);
    err = "host_start: the plugin framework IO thread was not ready within the timeout";
    return PLUGINXX_RESULT_ERROR_TIMEOUT;
  }

  // 插件框架内运行时: JS 线程 (全部 JS插件实例共享这 1 条线程)
  // 启动失败不影响动态库插件: 记事件 + 禁用 JS 能力
  if ((flags_ & MUSICXX_EXTERN_PLUGIN_FLAG_NO_JS) == 0 &&
      JsEngine::available()) {
    jsEngine_ = JsEngine::create(this);
    std::string jsErr;
    if (jsEngine_->start(jsErr) != PLUGINXX_RESULT_OK) {
      XX_LOGE("[musicxx_ext] the JS runtime did not start: {}", jsErr);
      pushHostError("js_runtime_unavailable", jsErr);
      jsEngine_.reset();
    } else {
      refreshJsHostInfo();
    }
  } else if ((flags_ & MUSICXX_EXTERN_PLUGIN_FLAG_NO_JS) != 0) {
    XX_LOGI("[musicxx_ext] JS plugins are disabled by the framework config (NO_JS)");
  } else {
    XX_LOGW("[musicxx_ext] this build has no JS runtime, JS plugins will not load");
  }

  {
    Json payload;
    payload["apiVersion"] = MUSICXX_EXTERN_PLUGIN_API_VERSION;
    payload["version"] = MUSICXX_EXTERN_PLUGIN_VERSION;
    payload["platform"] = platform_;
    payload["arch"] = hostArch();
    payload["appVersion"] = appVersion_;
    payload["language"] = language_;
    payload["userPluginDir"] = userPluginDir_;
    payload["builtinPluginDir"] = builtinPluginDir_;
    payload["flags"] = flags_;
    payload["jsRuntime"] = jsEngine_ != nullptr;
    pushEvent("musicxx.host.ready", "", payload.dump());
  }
  XX_LOGI("[musicxx_ext] host started (platform={}, safeMode={}, noNative={}, "
          "noJs={}, jsRuntime={})",
          platform_, (flags_ & MUSICXX_EXTERN_PLUGIN_FLAG_SAFE_MODE) != 0,
          (flags_ & MUSICXX_EXTERN_PLUGIN_FLAG_NO_NATIVE) != 0,
          (flags_ & MUSICXX_EXTERN_PLUGIN_FLAG_NO_JS) != 0,
          jsEngine_ != nullptr);
  return PLUGINXX_RESULT_OK;
}

bool MusicxxHostManager::bindIoThread() {
  if (!ctx_) {
    return false;
  }
  if (ioThreadBound_.load(std::memory_order_acquire)) {
    return true; ///< 本次运行已绑定 (start 幂等)
  }
  // 注意: 这里**不能**用 `isIoThread()` 当快速路径 —— 插件框架记录的是"调用
  // setIoExecutor 的线程", 而管理器是在框架线程之外的线程构造的 (host_create),
  // 因此调用线程上 isIoThread() 恰好为 true (误判)。必须无条件投递一次绑定。
  auto self = shared_from_this();
  auto slot = std::make_shared<WaitSlot<bool>>();
  const asio::any_io_executor ex = ctx_->io.get_executor();
  asio::post(ex, [self, slot, ex] {
    self->setIoExecutor(ex); ///< 记录"当前线程"= 插件框架 IO 线程
    XX_LOGI("[musicxx_ext] plugin framework IO thread bound (thread={}, "
            "native plugin code only runs on that thread)",
            currentThreadIdText());
    slot->set(true);
  });
  bool ok = false;
  if (!slot->wait(5000, ok) || !ok) {
    return false;
  }
  ioThreadBound_.store(true, std::memory_order_release);
  if (isIoThread()) {
    // 绑定成功后调用线程仍被判为 IO 线程: 说明执行器被绑到了调用线程本身
    // (框架线程没跑起来 / 记录被覆盖) —— 这时 vtable 入口会在错误的线程就地执行
    XX_LOGW("[musicxx_ext] unexpected IO thread binding: the calling thread was identified as the IO thread");
  }
  return true;
}

int32_t MusicxxHostManager::stop(uint32_t timeoutMs, std::string &err,
                                   int64_t exceptRequestId) {
  (void)err;
  if (!ctx_ || !running_.load(std::memory_order_acquire)) {
    return PLUGINXX_RESULT_OK;
  }
  auto slot = std::make_shared<WaitSlot<bool>>();
  auto self = shared_from_this();
  const auto budget = std::chrono::milliseconds{
      static_cast<int64_t>((std::max)(timeoutMs, 1000u))};
  asio::co_spawn(
      ctx_->io,
      [self, slot, budget, exceptRequestId]() -> asio::awaitable<void> {
        // 停机收尾**先做**: 还没回来的能力调用按 `host_stopped`
        // 推一条结果事件。 之后的 shutdownAsync 会去终止插件与它们还没结束的
        // op, 那些 op 的失败通知 因为已经没有等待方了 (记账已清) 而被丢弃 ——
        // 不会重复推事件, 调用方也拿到的是"框架停止"这个可读原因,
        // 而不是插件框架收尾时的泛化说法。
        self->finishAllRequests(exceptRequestId);
        const bool ok = co_await self->shutdownAsync(budget);
        slot->set(ok);
      },
      asio::detached);

  bool ok = false;
  if (!slot->wait(timeoutMs == 0 ? 30000 : timeoutMs + 500, ok) || !ok) {
    XX_LOGW("[musicxx_ext] host stop: plugin unload did not finish in time (call again to retry)");
  }

  running_.store(false, std::memory_order_release);
  // 网络能力: 先关掉全部服务与连接 (端口释放), 再释放网络线程
  if (netHub_) {
    netHub_->stop();
  }
  // JS 运行时: 插件已全部卸载 (上面的 shutdownAsync), 这里释放共享 JS 线程
  if (jsEngine_) {
    jsEngine_->stop();
    jsEngine_.reset();
  }
  if (ctx_->workers) {
    ctx_->workers->stop();
    ctx_->workers->join();
    ctx_->workers.reset();
  }
  // 插件执行线程: 插件已全部卸载, 先解绑再收线程 (之后再投递的插件代码直接丢弃)
  if (ctx_->pluginThread) {
    pluginxx::bindPluginExecutor(runtime(), asio::any_io_executor{});
    ctx_->pluginThread->stop();
    ctx_->pluginThread->join();
    ctx_->pluginThread.reset();
  }
  ctx_->guard.reset();
  ctx_->io.stop();
  if (ctx_->thread.joinable()) {
    ctx_->thread.join();
  }
  // v1: 框架为一次性对象 (start 之后 stop 不再重启); 需要重新启动时由 Dart
  // 侧销毁框架并重建
  XX_LOGI("[musicxx_ext] host stopped");
  return PLUGINXX_RESULT_OK;
}

MusicxxHostManager::~MusicxxHostManager() {
  // 成员按**声明逆序**销毁: registryMutex_ 声明在 internalCapabilityRelay_ /
  // jsEngine_ 之后, 因此会先被销毁。而 JS 引擎(同时是那个
  // InternalAppCapabilityRelay)析构时会回调
  // setInternalAppCapabilityRelay(nullptr) 回来加锁 registryMutex_ ——
  // 等到成员销毁阶段才放它, 锁已经没了: Android 的 bionic FORTIFY 会直接 abort
  // (实测 `FORTIFY: pthread_mutex_lock called on a destroyed mutex`),
  // Windows/glibc 下则是 "未定义但通常不发作"。
  //
  // 析构体执行时所有成员都还活着, 因此在这里先把两个引用搬到局部变量再释放:
  // 引擎与接驳口在这时候一起收尾, 回调拿到的 registryMutex_ 仍然有效。
  {
    std::shared_ptr<InternalAppCapabilityRelay> relay =
        std::move(internalCapabilityRelay_);
    std::shared_ptr<JsEngine> engine = std::move(jsEngine_);
    engine.reset(); ///< 先放引擎自身的那份引用 (引擎此时仍由 relay 持有)
    relay.reset(); ///< 最后一个引用消失时真正析构引擎, 这时锁仍然有效
  }
  XX_LOGI("[musicxx_ext] host manager destroyed");
}

/* ==================== 事件队列 ==================== */

/* ==================== 请求表 (提交 + 结果事件) ==================== */

int32_t MusicxxHostManager::acceptRequest(std::string_view op,
                                          int64_t *outRequestId) {
  if (op.empty() || !outRequestId) {
    return PLUGINXX_RESULT_ERROR_ARG;
  }
  /// 结果事件不参与队列裁剪: 队列满了就**拒绝受理**, 而不是把排不下的结果丢掉
  /// (丢掉结果等于让调用方的 Future 永远悬挂)。高频操作由调用方自己降频。
  if (events_.size() >= events_.capacity()) {
    return PLUGINXX_RESULT_ERROR_BUSY;
  }
  *outRequestId = requests_.begin(op);
  return PLUGINXX_RESULT_OK;
}

void MusicxxHostManager::markRequestPlugin(int64_t requestId,
                                           const std::string &pluginId) {
  if (requestId <= 0 || pluginId.empty()) {
    return;
  }
  requests_.setOwner(requestId, pluginId);
}

void MusicxxHostManager::aliasRequest(int64_t innerRequestId,
                                      int64_t outerRequestId) {
  if (innerRequestId <= 0 || outerRequestId <= 0) {
    return;
  }
  requests_.alias(innerRequestId, outerRequestId);
}

void MusicxxHostManager::completeRequest(int64_t requestId,
                                         RequestOutcome outcome) {
  pluginxx::ffi::RequestEntry entry;
  if (!requests_.settle(requestId, &entry)) {
    return; ///< 已经有终局 (停机 / 取消时统一收尾过): 不再补一条
  }
  pushRequestResult(entry.id, entry.op, std::move(outcome));
}

void MusicxxHostManager::cancelRequest(int64_t requestId) {
  pluginxx::ffi::RequestEntry entry;
  if (!requests_.cancel(requestId, &entry)) {
    return; ///< 请求不存在 / 已经收尾: 按幂等处理 (不补结果事件)
  }
  pushRequestResult(entry.id, entry.op,
                    RequestOutcome::fail(PLUGINXX_RESULT_ERROR_CANCELED,
                                         "canceled", "canceled"));
}

void MusicxxHostManager::pushRequestResult(int64_t requestId,
                                           std::string_view op,
                                           RequestOutcome outcome) {
  Json payload;
  payload["requestId"] = requestId;
  payload["op"] = std::string{op};
  payload["ok"] = outcome.code == 0;
  if (outcome.code == 0) {
    /// 没有数据的操作 (发布 / 订阅 / 日志 / 关机) 一律回 `null`,
    /// 让调用方可以放心 `await` 一条确认
    payload["data"] =
        outcome.data.empty() ? Json(nullptr) : parseJsonSafe(outcome.data);
  } else {
    std::string reason = outcome.reason;
    if (reason.empty()) {
      const char *name = pluginxx::result::nameOf(outcome.code);
      reason = name ? std::string{name} : std::string{"internal"};
    }
    Json error;
    error["code"] = outcome.code;
    error["reason"] = reason;
    error["message"] = outcome.data.empty() ? std::string{"request failed"}
                                            : outcome.data;
    payload["error"] = error;
  }
  pushEvent("musicxx.request.result", "", payload.dump());
}

int32_t MusicxxHostManager::submitOnHostThread(
    std::string_view op, std::function<RequestOutcome()> work,
    int64_t *outRequestId) {
  int64_t requestId = 0;
  const int32_t rc = acceptRequest(op, &requestId);
  if (rc != PLUGINXX_RESULT_OK) {
    return rc;
  }
  auto self = shared_from_this();
  asio::post(ctx_->io, [self, requestId, work = std::move(work)]() mutable {
    RequestOutcome outcome;
    try {
      outcome = work ? work()
                     : RequestOutcome::fail(PLUGINXX_RESULT_ERROR_INTERNAL,
                                            "no work body");
    } catch (const std::exception &e) {
      outcome = RequestOutcome::fail(PLUGINXX_RESULT_ERROR_INTERNAL, e.what());
    } catch (...) {
      outcome = RequestOutcome::fail(PLUGINXX_RESULT_ERROR_INTERNAL, "unknown exception");
    }
    self->completeRequest(requestId, std::move(outcome));
  });
  if (outRequestId) {
    *outRequestId = requestId;
  }
  return PLUGINXX_RESULT_OK;
}

int32_t MusicxxHostManager::submitCoroutine(
    std::string_view op, std::function<asio::awaitable<RequestOutcome>()> work,
    int64_t *outRequestId) {
  int64_t requestId = 0;
  const int32_t rc = acceptRequest(op, &requestId);
  if (rc != PLUGINXX_RESULT_OK) {
    return rc;
  }
  auto self = shared_from_this();
  asio::co_spawn(
      ctx_->io,
      [self, requestId, work = std::move(work)]() -> asio::awaitable<void> {
        RequestOutcome outcome;
        try {
          outcome = work ? co_await work()
                         : RequestOutcome::fail(PLUGINXX_RESULT_ERROR_INTERNAL,
                                                "no work body");
        } catch (const std::exception &e) {
          outcome = RequestOutcome::fail(PLUGINXX_RESULT_ERROR_INTERNAL, e.what());
        } catch (...) {
          outcome = RequestOutcome::fail(PLUGINXX_RESULT_ERROR_INTERNAL, "unknown exception");
        }
        self->completeRequest(requestId, std::move(outcome));
      },
      asio::detached);
  if (outRequestId) {
    *outRequestId = requestId;
  }
  return PLUGINXX_RESULT_OK;
}

void MusicxxHostManager::finishRequestsOf(const std::string &pluginId,
                                         int64_t exceptRequestId) {
  const std::string plain = pluginIdOf(pluginId);
  const auto hits = requests_.failAllWhere(
      [&plain](const pluginxx::ffi::RequestEntry &entry) {
        return !entry.owner.empty() && pluginIdOf(entry.owner) == plain;
      },
      exceptRequestId);
  for (const auto &hit : hits) {
    pushRequestResult(hit.id, hit.op,
                      RequestOutcome::fail(PLUGINXX_RESULT_ERROR_STATE,
                                           "plugin unloaded: " + pluginId,
                                           "plugin_unloaded"));
  }
}

void MusicxxHostManager::finishAllRequests(int64_t exceptRequestId) {
  const auto hits = requests_.failAll(exceptRequestId);
  for (const auto &hit : hits) {
    pushRequestResult(hit.id, hit.op,
                      RequestOutcome::fail(PLUGINXX_RESULT_ERROR_STATE,
                                           "plugin host stopped", "host_stopped"));
  }
}

void MusicxxHostManager::setWake(MusicxxExternPluginWakeFn fn, void *userData) {
  if (!fn) {
    events_.setWake(nullptr);
    return;
  }
  events_.setWake([fn, userData]() { fn(userData); });
}

void MusicxxHostManager::pushEvent(const std::string &type,
                                   const std::string &plugin,
                                   const std::string &payloadJson) {
  Json ev;
  ev["ts"] = nowWallMs();
  ev["type"] = type;
  ev["plugin"] = plugin;
  Json payload =
      payloadJson.empty() ? Json::object() : parseJsonSafe(payloadJson);
  ev["payload"] = payload;

  /// 序号只给真正入队的事件：先取一个号序列化并试入队（队列没满就这一个号）。
  /// 队列满时这个号给排在前面补发的溢出提示，本体取下一个号再入队 —— 两条按入队顺序
  /// 连着号，被丢最旧那条留下的缺口正好让主程序按序号间隙数出丢了几条。
  const int64_t seq = nextEventSeq();
  ev["seq"] = seq;
  std::string text = ev.dump();
  if (events_.push(std::move(text))) {
    return;
  }
  // 有界队列：队列满时丢最旧的一条，并补发一条框架错误（不能静默丢）
  Json overflow;
  overflow["seq"] = seq;
  overflow["ts"] = nowWallMs();
  overflow["type"] = "musicxx.host.error";
  overflow["plugin"] = "";
  overflow["payload"] = {{"code", "event_queue_overflow"},
                         {"message", "event queue is full, oldest event dropped"}};
  ev["seq"] = nextEventSeq();
  events_.pushWithOverflow(ev.dump(), overflow.dump());
}

void MusicxxHostManager::pushHostError(const std::string &code,
                                       const std::string &message) {
  Json payload;
  payload["code"] = code;
  payload["message"] = message;
  pushEvent("musicxx.host.error", "", payload.dump());
}

/* ==================== 框架内运行时 (JS 引擎) 接驳 ==================== */

void MusicxxHostManager::setInternalAppCapabilityRelay(
    std::shared_ptr<InternalAppCapabilityRelay> relay) {
  std::lock_guard<std::mutex> lock{registryMutex_};
  internalCapabilityRelay_ = std::move(relay);
}

int64_t MusicxxHostManager::allocateRequestId() {
  return nextRequestId_.fetch_add(1, std::memory_order_relaxed);
}

std::shared_ptr<JsEngine> MusicxxHostManager::jsEngine() const {
  std::lock_guard<std::mutex> lock{registryMutex_};
  return jsEngine_;
}

void MusicxxHostManager::refreshJsHostInfo() {
  auto engine = jsEngine();
  if (!engine) {
    return;
  }
  std::string info;
  hostInfoJson(info);
  engine->setHostInfoCache(info);
}

int32_t MusicxxHostManager::pushAppCapabilityRequestEvent(
    const std::string &pluginId, int64_t requestId, const std::string &action,
    const std::string &argsJson, uint32_t timeoutMs,
    int64_t *outEffectiveTimeoutMs) {
  if (action.empty()) {
    return PLUGINXX_RESULT_ERROR_ARG;
  }
  /// 名字不校验、不拒绝 (与动态库插件的能力调用一致): 由 Dart 侧按注册表
  /// 决定理不理它。命名建议见 `requestAppCapability`。
  ///
  /// 超时与原生插件的调用同一套规则: 调用方给的值与**应用声明**取最小的正数
  /// (0 = 这一处不限制; 都缺省就一直等)。
  const int64_t effectiveTimeoutMs = minPositiveTimeoutMs(
      static_cast<int64_t>(timeoutMs), appCapabilityDeclaredTimeout(action));
  Json payload;
  payload["requestId"] = requestId;
  payload["plugin"] = pluginId;
  payload["capability"] = action;
  payload["timeoutMs"] = effectiveTimeoutMs;
  payload["args"] = parseJsonSafe(argsJson);
  pushEvent("musicxx.capability.app.request", pluginId, payload.dump());
  if (outEffectiveTimeoutMs) {
    *outEffectiveTimeoutMs = effectiveTimeoutMs;
  }
  return PLUGINXX_RESULT_OK;
}

void MusicxxHostManager::cancelAppCapabilitiesOfInstance(
    const std::string &instanceName) {
  std::shared_ptr<InternalAppCapabilityRelay> relay;
  {
    std::lock_guard<std::mutex> lock{registryMutex_};
    relay = internalCapabilityRelay_;
  }
  if (relay) {
    relay->cancelAppCapabilitiesOf(instanceName);
  }
}

int32_t MusicxxHostManager::prepareJsPlugin(
    const std::string &pluginId, const std::string &pluginDir,
    const std::string &entryHint, const std::vector<std::string> &scriptHints,
    const std::string &version, std::string &err) {
  auto engine = jsEngine();
  if (!engine) {
    err = (flags_ & MUSICXX_EXTERN_PLUGIN_FLAG_NO_JS) != 0
              ? "JS plugins are disabled by the framework config"
              : "the JS runtime is unavailable (not built or failed to start)";
    return PLUGINXX_RESULT_ERROR_STATE;
  }
  if ((flags_ & MUSICXX_EXTERN_PLUGIN_FLAG_SAFE_MODE) != 0) {
    err = "safe mode: no external plugin is loaded in this start";
    return PLUGINXX_RESULT_ERROR_STATE;
  }
  const fs::path dir{pluginDir};
  // 脚本清单：清单 `scripts` 为准；没写时退回 `entry`（写成 .js 时）→
  // `plugin.js`
  std::vector<fs::path> scripts;
  for (const std::string &hint : scriptHints) {
    const fs::path candidate = dir / hint;
    if (!fs::is_regular_file(candidate)) {
      err = "JS plugin is missing its scripts: " + candidate.string();
      return PLUGINXX_RESULT_ERROR_NOT_FOUND;
    }
    scripts.push_back(candidate);
  }
  if (scripts.empty()) {
    fs::path script;
    if (!entryHint.empty() && entryHint.size() > 3 &&
        entryHint.compare(entryHint.size() - 3, 3, ".js") == 0) {
      script = dir / entryHint;
    }
    if (script.empty() || !fs::exists(script)) {
      script = dir / "plugin.js";
    }
    std::error_code ec;
    if (!fs::is_regular_file(script, ec)) {
      err = "JS plugin is missing its scripts: " + script.string();
      return PLUGINXX_RESULT_ERROR_NOT_FOUND;
    }
    scripts.push_back(script);
  }
  std::vector<std::string> paths;
  paths.reserve(scripts.size());
  for (const fs::path &script : scripts) {
    paths.push_back(script.string());
  }
  if (!engine->registerBuiltin(pluginId, paths, version, err)) {
    return PLUGINXX_RESULT_ERROR_STATE;
  }
  return PLUGINXX_RESULT_OK;
}

int32_t
MusicxxHostManager::broadcastPublishFrom(const std::string &pluginId,
                                         const std::string &topic,
                                         const std::string &payloadJson) {
  if (!running_.load(std::memory_order_acquire)) {
    return PLUGINXX_RESULT_ERROR_STATE;
  }
  // 归属校验: 插件只能发布自己命名空间下的主题 (官方频道属于应用)
  if (!naming::isTopicOwnedBy(topic, pluginId)) {
    XX_LOGW("[musicxx_ext] publish-broadcast by plugin `{}` rejected: topic `{}` "
            "is not in the plugin namespace",
            pluginId, topic);
    return PLUGINXX_RESULT_ERROR_PERMISSION;
  }
  const std::string payload =
      payloadJson.empty() ? std::string{"{}"} : payloadJson;
  // 频道声明: 插件自己的 declare 已经写过就沿用 (ensureBroadcastChannel
  // 不会再补一份 默认声明); 注册表内部加锁, 所以这里可以直接在调用方线程上发布
  // (JS 线程希望发布完立刻能 read 到当前值)。
  ensureBroadcastChannel(topic);
  std::string broadcastError;
  const int32_t rc =
      publishBroadcast(topic, payload, pluginId, &broadcastError);
  if (rc != PLUGINXX_RESULT_OK) {
    XX_LOGW("[musicxx_ext] publish-broadcast by plugin `{}` of `{}` rejected (code={}): {}",
            pluginId, topic, rc, broadcastError);
    return rc == PLUGINXX_RESULT_ERROR_PERMISSION
               ? PLUGINXX_RESULT_ERROR_PERMISSION
               : PLUGINXX_RESULT_ERROR_NOT_FOUND;
  }
  auto self = shared_from_this();
  // 广播计数 (只统计不限制) 放在框架线程做: 实例计数器只在那条线程上改
  // 插件界面内容里引用了这个值的: 一并通知内容运行时
  asio::post(ctx_->io, [self, topic] {
    self->accountEventForTopic(topic);
    if (self->uiHost_) {
      self->notifyUiVariableChanged(topic);
    }
  });
  // 被主程序 watch 的频道: 推一次值变化 (变量来源靠它刷新)
  notifyBroadcastChanged(topic, payload);
  // 调试回传: 仅在调试开关打开时把这次发布告诉 Dart 侧 (默认关闭零开销)
  if ((flags_ & MUSICXX_EXTERN_PLUGIN_FLAG_DEBUG_OBSERVE_EVENTS) != 0) {
    Json debugEvent;
    debugEvent["topic"] = topic;
    debugEvent["data"] = parseJsonSafe(payload);
    pushEvent("musicxx.event.published", "", debugEvent.dump());
  }
  return PLUGINXX_RESULT_OK;
}

int32_t MusicxxHostManager::broadcastEndFrom(const std::string &pluginId,
                                             const std::string &topic,
                                             const std::string &reasonJson) {
  if (!running_.load(std::memory_order_acquire)) {
    return PLUGINXX_RESULT_ERROR_STATE;
  }
  // 与发布同一条归属规则: 只能结束自己命名空间下的频道
  if (!naming::isTopicOwnedBy(topic, pluginId)) {
    XX_LOGW("[musicxx_ext] end-broadcast by plugin `{}` rejected: topic `{}` "
            "is not in the plugin namespace",
            pluginId, topic);
    return PLUGINXX_RESULT_ERROR_PERMISSION;
  }
  const std::string reason = reasonJson.empty() ? std::string{"{}"} : reasonJson;
  // 注册表内部加锁, 所以与发布一样直接在调用方线程上结束: 订阅方的结束回调就在本次
  // 调用内投递 (JS 订阅只把脚本回调排到 JS 线程), 不需要等框架线程
  std::string broadcastError;
  const int32_t rc = endBroadcast(topic, reason, pluginId, &broadcastError);
  if (rc != PLUGINXX_RESULT_OK) {
    XX_LOGW("[musicxx_ext] end-broadcast by plugin `{}` of `{}` rejected (code={}): {}",
            pluginId, topic, rc, broadcastError);
    return PLUGINXX_RESULT_ERROR_NOT_FOUND;
  }
  return PLUGINXX_RESULT_OK;
}

int32_t MusicxxHostManager::watchBroadcast(std::string_view id, bool watch) {
  if (id.empty()) {
    return PLUGINXX_RESULT_ERROR_ARG;
  }
  const std::string topic = qualifyEventTopic(id);
  if (topic.empty()) {
    return PLUGINXX_RESULT_ERROR_PERMISSION;
  }
  std::lock_guard<std::mutex> lock{watchedBroadcastsMutex_};
  const auto it = watchedBroadcasts_.find(topic);
  if (watch) {
    if (it == watchedBroadcasts_.end()) {
      watchedBroadcasts_.emplace(topic, 1);
    } else {
      ++it->second;
    }
    return PLUGINXX_RESULT_OK;
  }
  if (it == watchedBroadcasts_.end()) {
    return PLUGINXX_RESULT_OK; ///< 没订过: 退订是幂等的
  }
  if (--it->second <= 0) {
    watchedBroadcasts_.erase(it);
  }
  return PLUGINXX_RESULT_OK;
}

void MusicxxHostManager::notifyBroadcastChanged(
    const std::string &topic, const std::string &payloadJson) {
  {
    std::lock_guard<std::mutex> lock{watchedBroadcastsMutex_};
    if (!watchedBroadcasts_.contains(topic)) {
      return; ///< 没人订阅: 零开销返回
    }
  }
  Json payload;
  payload["id"] = topic;
  payload["value"] = parseJsonSafe(payloadJson);
  pushEvent("musicxx.broadcast.changed", "", payload.dump());
}

int32_t MusicxxHostManager::pollEvents(int32_t maxCount, std::string &outJson) {
  const size_t take = maxCount <= 0 ? 0 : static_cast<size_t>(maxCount);
  if (events_.poll(take, outJson) == 0) {
    outJson.clear();
  }
  return PLUGINXX_RESULT_OK;
}

/* ==================== DomainServices ==================== */

bool MusicxxHostManager::postToWorkerThread(std::function<void()> fn) {
  if (!ctx_ || !ctx_->workers) {
    return false;
  }
  asio::post(*ctx_->workers, std::move(fn));
  return true;
}

std::string MusicxxHostManager::configJson() {
  Json j;
  j["appVersion"] = appVersion_;
  j["platform"] = platform_;
  j["arch"] = hostArch();
  j["language"] = language_;
  j["dataDir"] = dataDir_;
  j["logDir"] = logDir_;
  j["pluginDirs"] = Json::array();
  if (!userPluginDir_.empty()) {
    j["pluginDirs"].push_back(userPluginDir_);
  }
  if (!builtinPluginDir_.empty()) {
    j["pluginDirs"].push_back(builtinPluginDir_);
  }
  j["apiVersion"] = MUSICXX_EXTERN_PLUGIN_API_VERSION;
  return j.dump();
}

std::string MusicxxHostManager::language() { return language_; }

void MusicxxHostManager::setLanguage(std::string_view lang) {
  language_ = std::string{lang};
}

std::string MusicxxHostManager::pluginsJson() {
  std::string json = "[";
  bool first = true;
  for (const auto &[name, inst] : loaded_) {
    if (!inst) {
      continue;
    }
    if (!first) {
      json.push_back(',');
    }
    first = false;
    json += pluginInstanceJson(*inst);
  }
  // 运行器插件托管的插件（没有插件框架实例，算一项独立插件给管理页 / 命令行）
  std::vector<HostedKindPlugin> hosted;
  {
    std::lock_guard<std::mutex> lock{registryMutex_};
    hosted.reserve(hostedKindPlugins_.size());
    for (const auto &[id, record] : hostedKindPlugins_) {
      (void)id;
      hosted.push_back(record);
    }
  }
  for (const HostedKindPlugin &record : hosted) {
    if (!first) {
      json.push_back(',');
    }
    first = false;
    Json j;
    j["id"] = record.id;
    j["instance"] = record.kind + ":" + record.id;
    j["kind"] = record.kind;
    j["version"] = record.version;
    j["description"] = record.inspect.description;
    j["path"] = record.path;
    // 清单字段：托管项与扫描项 / 已加载项共用一份写法
    applyManifestFields(j, record.inspect);
    j["provider"] = record.provider;
    j["providerId"] = pluginIdOf(record.provider);
    j["hosted"] = true;
    j["source"] = "loaded";
    j["loaded"] = true;
    j["valid"] = true;
    j["supported"] = true;
    j["enabled"] = record.enabled;
    json += j.dump();
  }
  json.push_back(']');
  return json;
}

std::string MusicxxHostManager::pluginJson(std::string_view name) {
  for (const auto &[instName, inst] : loaded_) {
    if (instName == name && inst) {
      return pluginInstanceJson(*inst);
    }
  }
  return {};
}

std::string
MusicxxHostManager::pluginInstanceJson(const MusicxxHostInstance &inst) const {
  Json j;
  j["id"] = pluginIdOf(inst.name);
  j["instance"] = inst.name;
  j["kind"] = inst.kind;
  j["version"] = inst.version;
  // 描述优先用实例自己的（动态库插件可自报，JS 实例在加载时已换成清单值），
  // 插件没报时退回清单
  std::string description = inst.description;
  if (description.empty() && inst.inspect.valid) {
    description = inst.inspect.description;
  }
  j["description"] = description;
  j["path"] = inst.path;
  // 清单字段（作者 / 权限 / 脚本 / 平台 / 分支等）：与扫描项共用一份写法，
  // 管理页在插件加载完成后改用已加载快照也不会丢字段
  if (inst.inspect.valid) {
    applyManifestFields(j, inst.inspect);
  }
  // 选中的平台/架构分支（空 = 用插件根目录的库文件；见 `pluginxx/host/manifest_targets.h`）
  j["target"] = inst.targetTag;
  j["targetEntry"] = inst.targetEntry;
  j["source"] = "loaded"; ///< 已加载项: 与扫描项的 user/builtin 区分
  j["loaded"] = true;
  j["valid"] = true;
  j["supported"] = true;
  j["enabled"] = inst.enabled;
  j["configPath"] = inst.configPath;
  j["counters"] = {
      {"capabilityCalls", inst.capabilityCalls.load()},
      {"capabilityTimeouts", inst.capabilityTimeouts.load()},
      {"appCapabilityRequests", inst.appCapabilityRequests.load()},
      {"events", inst.eventsPublished.load()},
      {"errors", inst.errors.load()},
  };
  return j.dump();
}

/* ==================== 插件框架生命周期接口实现 ==================== */

std::shared_ptr<pluginxx::PluginHostLifecycle<MusicxxHostInstance>>
MusicxxHostManager::selfRef() {
  return shared_from_this();
}

std::shared_ptr<MusicxxHostInstance>
MusicxxHostManager::createInstance(std::string name) {
  auto inst = std::make_shared<MusicxxHostInstance>(std::move(name));
  inst->manager = shared_from_this();
  return inst;
}

pluginxx::PluginEntrySymbols MusicxxHostManager::entrySymbols() const {
  return {
      MUSICXX_PLUGIN_SYMBOL_GET_INFO,
      MUSICXX_PLUGIN_SYMBOL_CREATE,
      MUSICXX_PLUGIN_SYMBOL_STOP,
      MUSICXX_PLUGIN_SYMBOL_DESTROY,
  };
}

std::string MusicxxHostManager::pluginIdOf(std::string_view instanceName) {
  // JS插件实例名形如 "js:<pluginId>"; 其余即插件 id 本身（规则在
  // host_naming.h）
  return naming::pluginIdOfInstance(instanceName);
}

/* ==================== 网络能力 (musicxx.net 表) ==================== */

int32_t MusicxxHostManager::netCall(const std::string &pluginId,
                                    const std::string &op,
                                    const std::string &argsJson,
                                    std::string &outJson) {
  if (!netHub_) {
    return PLUGINXX_RESULT_ERROR_STATE;
  }
  return netHub_->call(pluginId, op, argsJson, outJson);
}

int32_t MusicxxHostManager::netCallAsync(
    const std::string &pluginId, const std::string &op,
    const std::string &argsJson,
    std::function<void(utilxx::NetDoneStatus, const std::string &)> done,
    std::string &outJson, int64_t *outRequestId) {
  if (!netHub_) {
    outJson =
        R"({"ok":false,"error":"not_running","message":"the plugin network capability is not running"})";
    return PLUGINXX_RESULT_ERROR_STATE;
  }
  return netHub_->callAsync(pluginId, op, argsJson, std::move(done), outJson,
                            outRequestId);
}

int32_t MusicxxHostManager::netCancel(const std::string &pluginId,
                                      int64_t requestId, std::string &outJson) {
  if (!netHub_) {
    return PLUGINXX_RESULT_ERROR_STATE;
  }
  return netHub_->cancel(pluginId, requestId, outJson);
}

std::shared_ptr<MusicxxHostInstance>
MusicxxHostManager::resolveInstance(const std::string &idOrInstance) const {
  if (idOrInstance.empty()) {
    return nullptr;
  }
  // 先按实例名找 (动态库插件: 实例名 = 插件 id; JS插件: "js:<id>")
  if (auto inst = find(idOrInstance)) {
    return inst;
  }
  // 再按插件 id 找 JS 合成实例
  if (idOrInstance.rfind("js:", 0) != 0) {
    if (auto inst = find("js:" + idOrInstance)) {
      return inst;
    }
  }
  return nullptr;
}

void MusicxxHostManager::detachDomainRegistrations(MusicxxHostInstance *inst) {
  if (!inst) {
    return;
  }
  clearPluginRegistrations(inst->name);
}

void MusicxxHostManager::clearDomainRegistrations(MusicxxHostInstance *inst) {
  if (!inst) {
    return;
  }
  clearPluginRegistrations(inst->name);
}

void MusicxxHostManager::onInstanceLoaded(MusicxxHostInstance &inst) {
  loaded_[inst.name] = find(inst.name);
  /// 速率窗口与平均速率的时间基准 (统计只观测不限制)
  inst.loadedAtMs = steadyNowMs();
  inst.eventsWindowStartMs = inst.loadedAtMs;
  inst.eventsWindowCount = 0;
  inst.eventsPerSec = 0;
  Json payload;
  payload["id"] = pluginIdOf(inst.name);
  payload["instance"] = inst.name;
  payload["kind"] = inst.kind;
  payload["version"] = inst.version;
  payload["path"] = inst.path;
  payload["configPath"] = inst.configPath;
  /// 该实例注册的能力 id 列表 (加载已在 start 之后: 列表是完整的)
  payload["capabilities"] =
      capabilityIdsJson(capabilitiesOfInstance(inst.name));
  payload["ok"] = true;
  pushEvent("musicxx.plugin.loaded", pluginIdOf(inst.name), payload.dump());
}

void MusicxxHostManager::onInstanceUnloaded(MusicxxHostInstance &inst) {
  /// 先取能力列表: clearPluginRegistrations 之后就查不到了
  const std::vector<std::string> removedIds = capabilitiesOfInstance(inst.name);
  clearPluginRegistrations(inst.name);
  loaded_.erase(inst.name);
  Json payload;
  payload["id"] = pluginIdOf(inst.name);
  payload["instance"] = inst.name;
  /// 被摘掉的能力 (Dart 侧按它回查"现在这些能力还有没有处理器")
  payload["capabilities"] = capabilityIdsJson(removedIds);
  pushEvent("musicxx.plugin.unloaded", pluginIdOf(inst.name), payload.dump());
}

void MusicxxHostManager::onInstanceEnabledChanged(MusicxxHostInstance &inst,
                                                  bool enabled) {
  std::vector<std::string> capabilityIdList;
  if (false == enabled) {
    /// 先取能力列表: 停用会把这些注册摘掉
    capabilityIdList = capabilitiesOfInstance(inst.name);
    clearPluginRegistrations(inst.name);
  } else {
    /// 启用: create 事务已经跑完 (插件框架在 start 成功之后才回调这里),
    /// 列表是新的
    capabilityIdList = capabilitiesOfInstance(inst.name);
  }
  Json payload;
  payload["id"] = pluginIdOf(inst.name);
  payload["instance"] = inst.name;
  payload["enabled"] = enabled;
  payload["capabilities"] = capabilityIdsJson(capabilityIdList);
  pushEvent(enabled ? "musicxx.plugin.enabled" : "musicxx.plugin.disabled",
            pluginIdOf(inst.name), payload.dump());
}

void MusicxxHostManager::clearPluginRegistrations(
    const std::string &instanceName) {
  // 形态登记跟着插件实例: 停用 / 卸载 / 框架停机时撤销它登记的 kind
  {
    std::lock_guard<std::mutex> lock{registryMutex_};
    kindRegistry_.unregisterAllOf(instanceName);
  }
  // 网络能力跟着插件实例: 服务 / 连接 / 未完成的请求一起收尾
  // (未完成的 HTTP 请求要在这里按"已取消"结算 —— 它们可能在插件 stop
  // 之后才回来)
  if (netHub_) {
    auto pending = netHub_->shutdownOwner(pluginIdOf(instanceName));
    for (auto &done : pending) {
      if (done) {
        done(utilxx::NetDoneStatus::Canceled, {});
      }
    }
  }
  for (auto it = handlers_.begin(); it != handlers_.end();) {
    auto &handlers = it->second;
    handlers.erase(std::remove_if(handlers.begin(), handlers.end(),
                                  [&](const CapabilityHandler &h) {
                                    return h.plugin == instanceName;
                                  }),
                   handlers.end());
    if (handlers.empty()) {
      it = handlers_.erase(it);
    } else {
      ++it;
    }
  }
  for (auto it = pendingAppCapabilities_.begin();
       it != pendingAppCapabilities_.end();) {
    if (it->second.plugin == instanceName) {
      if (it->second.timer) {
        it->second.timer->cancel(); ///< 实例卸载: 撤销超时保护
      }
      if (it->second.notify && it->second.notify->done) {
        it->second.notify->done(it->second.notify->host_ud,
                                PLUGINXX_OPERATOR_CANCELED, nullptr);
      }
      it = pendingAppCapabilities_.erase(it);
    } else {
      ++it;
    }
  }
  // 声明式 UI 项随实例摘除 (卸载后不再渲染该插件的入口/菜单)
  detachUiEntries(instanceName);
  // 广播频道的声明与订阅随实例摘除 (注册表自己会发订阅数变化)
  //
  // 同时去掉"已补过默认声明"的记账: 不同步的话, 插件重装后再次
  // ensureBroadcastChannel 会被记账拦住, 频道德在注册表里不存在
  // (发布变成"未声明"被拒)。
  const std::string pluginId = pluginIdOf(instanceName);
  broadcasts()->removeChannelsOwnedBy(pluginId);
  {
    const std::string prefix = "plugin." + pluginId + ".";
    std::lock_guard<std::mutex> lock{declaredBroadcastsMutex_};
    std::erase_if(declaredBroadcasts_, [&prefix](const std::string &id) {
      return id.rfind(prefix, 0) == 0;
    });
  }
  // JS 引擎登记的能力调用 (由 JS 侧自己保活) 也要一起取消
  cancelAppCapabilitiesOfInstance(instanceName);
}

/* ==================== 插件管理 ==================== */

int32_t MusicxxHostManager::scanPlugins(std::string &outJson,
                                        std::string &err) {
  if (!running_.load(std::memory_order_acquire)) {
    err = "plugin_scan: host not started";
    return PLUGINXX_RESULT_ERROR_STATE;
  }
  std::string json = "[";
  bool first = true;
  auto append = [&](const std::string &item) {
    if (item.empty()) {
      return;
    }
    if (!first) {
      json.push_back(',');
    }
    first = false;
    json += item;
  };

  std::vector<std::pair<std::string, std::string>> dirs;
  if (!userPluginDir_.empty()) {
    dirs.emplace_back(userPluginDir_, "user");
  }
  if (!builtinPluginDir_.empty()) {
    dirs.emplace_back(builtinPluginDir_, "builtin");
  }

  discovered_.clear();
  for (const auto &[dir, source] : dirs) {
    std::error_code ec;
    if (!fs::is_directory(dir, ec)) {
      continue;
    }
    for (const auto &entry : fs::directory_iterator(dir, ec)) {
      if (ec) {
        break;
      }
      if (!entry.is_directory()) {
        continue;
      }
      append(scanDir(entry.path().string(), source));
    }
  }
  json.push_back(']');
  outJson = std::move(json);
  return PLUGINXX_RESULT_OK;
}

std::string MusicxxHostManager::scanDir(const std::string &dir,
                                        const std::string &kindHint) {
  const fs::path dirPath{dir};
  std::error_code ec;
  // 没有 plugin.yaml 的目录不算插件（扫描结果里不出现）
  if (!fs::is_regular_file(dirPath / "plugin.yaml", ec)) {
    return {};
  }

  // 目录静态判定：清单字段 + 多目标分支选择 + 库文件判定（见 host_inspect.h）。
  // 与安装预检（`plugin_inspect`）、原生加载共用同一份实现，扫描结果不会与它们分歧。
  const MusicxxPluginInspect info =
      inspectPluginDir(dirPath, platform_, hostArch(), &kindRegistry_);
  if (!info.valid) {
    Json bad;
    bad["id"] = info.dirName;
    bad["path"] = dir;
    bad["valid"] = false;
    bad["error"] = info.error;
    bad["source"] = kindHint;
    return bad.dump();
  }

  // 摊平成局部变量：下面的 JSON 组装与运行期开关判定沿用原有写法
  const std::string &name = info.id;
  const std::string &kind = info.kind;
  /// 形态声明（内置 native / js + 运行器插件登记的形态）
  const MusicxxPluginKindSpec *kindSpec = kindRegistry_.find(kind);
  const std::string &version = info.version;
  const std::string &description = info.description;

  // 静态判定（平台 / 架构 / API 版本 / 分支与库文件缺失）已由 inspectPluginDir
  // 给出； 这里只叠加**运行期开关**（与"这个包本身对不对"无关）
  bool supported = info.supported;
  std::string reason = info.reason;
  // JS 运行期的两个开关只在 JS 由插件框架自己跑的时候有意义；
  // 被运行器插件接管后（overrideBuiltin）由那个插件负责
  const bool jsOwnedByFramework =
      kindSpec == nullptr || (kindSpec->frameworkOwned() && kind == "js");
  if (supported && jsOwnedByFramework && kind == "js" &&
      (flags_ & MUSICXX_EXTERN_PLUGIN_FLAG_NO_JS) != 0) {
    supported = false;
    reason = "JS plugins are disabled by the framework config";
  }
  if (supported && jsOwnedByFramework && kind == "js" && !jsEngine()) {
    supported = false;
    reason = "the JS runtime is not enabled in this run (QuickJS not built or failed to start)";
  }
  if (supported && kind == "native" &&
      (flags_ & MUSICXX_EXTERN_PLUGIN_FLAG_NO_NATIVE) != 0) {
    supported = false;
    reason = "native plugins are disabled by the framework config";
  }
  // 运行器插件托管的形态：能不能跑取决于提供者是不是加载着
  if (supported && kindSpec && !kindSpec->frameworkOwned() &&
      find(kindSpec->provider) == nullptr) {
    supported = false;
    reason = "plugin kind `" + kind + "` is provided by plugin `" + kindSpec->provider +
             "`, but it is not loaded";
  }
  if ((flags_ & MUSICXX_EXTERN_PLUGIN_FLAG_SAFE_MODE) != 0) {
    supported = false;
    reason = "safe mode: no external plugin is loaded in this start";
  }

  Json item;
  item["id"] = name;
  item["path"] = dir;
  item["kind"] = kind;
  item["version"] = version;
  item["description"] = description;
  // 清单字段（作者 / 权限 / 脚本 / 平台 / 分支等）：与已加载项共用一份写法
  applyManifestFields(item, info);
  const bool hostedLoaded = [&]() {
    std::lock_guard<std::mutex> lock{registryMutex_};
    return hostedKindPlugins_.count(name) > 0;
  }();
  item["kindRequiresPluginAbi"] = kindSpec ? kindSpec->requiresPluginAbi : true;
  // 接口代次对：当前代次（上报给插件）/ 下限（清单 api_version 的判定线）
  item["kindInterfaceVersion"] = info.kindInterfaceVersion;
  item["kindMinInterfaceVersion"] = info.kindMinInterfaceVersion;
  item["kindProvider"] = (kindSpec && !kindSpec->frameworkOwned())
                             ? kindSpec->provider
                             : std::string{};
  item["hosted"] = hostedLoaded;
  item["valid"] = true;
  item["supported"] = supported;
  item["reason"] = reason;
  item["source"] = kindHint;
  /// 已加载判定按**插件 id 或实例名**解析: JS插件实例名是 `js:<id>`,
  /// 直接用 id 查 loaded_ 会一直判定成未加载; 托管插件不在 loaded_ 里
  item["loaded"] = resolveInstance(name) != nullptr || hostedLoaded;

  discovered_[name] = dir;
  return item.dump();
}

int32_t MusicxxHostManager::pluginListJson(std::string &outJson) {
  outJson = pluginsJson();
  return PLUGINXX_RESULT_OK;
}

asio::awaitable<MusicxxHostManager::InstancePtr>
MusicxxHostManager::loadNativeDir(
    const std::string &dirPath, const pluginxx::PluginLoadOptions *options,
    std::string &failReason) {
  const fs::path dir{dirPath};
  std::string name;
  std::string entry;
  std::vector<std::string> depends;
  std::vector<std::string> optionalDepends;
  pluginxx::PluginManifestResources resources;
  pluginxx::PluginManifestInterfaces interfaces;
  if (!pluginxx::parsePluginManifest(dir, name, entry, depends, optionalDepends,
                                     &resources, &interfaces) ||
      name.empty()) {
    // 清单读不出来时交回插件框架路径：报错与回退行为与以前一致
    co_return co_await this->loadPluginAsync(dirPath, options, false);
  }

  // 多目标布局（仿 APK 的 lib/<系统>-<架构>/）：选当前系统/架构要用的分支；
  // 没有匹配分支时回退插件根目录的库文件（旧布局）
  const pluginxx::PluginxxTargets targets =
      pluginxx::resolvePluginTargets(dir, readManifestFields(dir).targetsDir, entry,
                                     name, platform_, hostArch(), true);
  if (targets.selectedLibPath.empty()) {
    const std::string missing =
        describeMissingTargets(targets, platform_, hostArch());
    failReason = missing.empty()
                     ? ("native plugin library is missing (entry=" + entry + ")")
                     : missing;
    XX_LOGE("[musicxx_ext] plugin `{}` failed to load: {}", name, failReason);
    co_return nullptr;
  }
  XX_LOGI("[musicxx_ext] plugin `{}` loads target branch {} (library {})", name,
          targets.selectedTag.empty() ? "plugin root directory" : targets.selectedTag,
          targets.selectedLib);

  // 依赖检查：与插件框架的目录加载路径同一语义（必选依赖未加载 → 拒绝加载；
  // 可选依赖未加载 → 只记日志）。依赖记录写回实例，级联卸载靠它。
  for (const auto &dep : depends) {
    if (!this->find(dep)) {
      failReason = "plugin load failed: required dependency `" + dep + "` is not loaded (load it first)";
      XX_LOGE("[musicxx_ext] {}", failReason);
      co_return nullptr;
    }
  }
  for (const auto &dep : optionalDepends) {
    if (!this->find(dep)) {
      XX_LOGW("[musicxx_ext] plugin `{}` has an unloaded optional dependency `{}`", name, dep);
    }
  }

  auto inst = co_await this->loadNativeAsync(targets.selectedLibPath, options,
                                             false, resources, interfaces);
  if (!inst) {
    failReason =
        "plugin load failed (missing/invalid entry symbol, or the create transaction failed; see the log)";
    co_return nullptr;
  }
  inst->depends = std::move(depends);
  inst->optionalDepends = std::move(optionalDepends);
  inst->targetTag = targets.selectedTag;
  inst->targetEntry = targets.selectedLib;
  co_return inst;
}

int32_t MusicxxHostManager::loadPlugin(const std::string &idOrPath,
                                       const std::string &optionsJson,
                                       int64_t *outRequestId,
                                       std::string &err) {
  if (!running_.load(std::memory_order_acquire)) {
    err = "plugin_load: host not started";
    return PLUGINXX_RESULT_ERROR_STATE;
  }
  if (idOrPath.empty()) {
    err = "plugin_load: empty id/path";
    return PLUGINXX_RESULT_ERROR_ARG;
  }

  auto options = std::make_shared<pluginxx::PluginLoadOptions>();
  if (!optionsJson.empty()) {
    bool parseOk = true;
    Json parsed = parseJsonSafe(optionsJson, &parseOk);
    if (!parseOk) {
      err = "plugin_load: options_json is invalid";
      return PLUGINXX_RESULT_ERROR_JSON;
    }
    if (parsed.is_object() && parsed.contains("args") &&
        parsed["args"].is_object()) {
      options->args = parsed["args"];
    }
  }

  std::string path = idOrPath;
  {
    auto it = discovered_.find(idOrPath);
    if (it != discovered_.end()) {
      path = it->second;
    } else if (!fs::exists(path) && !userPluginDir_.empty()) {
      const fs::path candidate = fs::path{userPluginDir_} / idOrPath;
      if (fs::exists(candidate)) {
        path = candidate.string();
      }
    }
  }
  std::string pluginId;
  {
    std::error_code ec;
    const fs::path p{path};
    // 目录形态: 以清单 name 为准 (目录名只作提示)
    if (fs::is_directory(p, ec)) {
      std::string manifestName;
      std::string manifestEntry;
      std::vector<std::string> depends;
      std::vector<std::string> optionalDepends;
      if (pluginxx::parsePluginManifest(p, manifestName, manifestEntry, depends,
                                        optionalDepends, nullptr, nullptr) &&
          !manifestName.empty()) {
        pluginId = manifestName;
      }
    }
    if (pluginId.empty()) {
      // 库文件路径: 去掉扩展名与 Windows/Unix 的 "lib" 前缀
      fs::path leaf = (fs::is_regular_file(p, ec) ? p.stem() : p.filename());
      pluginId = leaf.string();
      if (pluginId.rfind("lib", 0) == 0 && pluginId.size() > 3) {
        pluginId = pluginId.substr(3);
      }
    }
  }
  if (pluginId.empty()) {
    err = "plugin_load: cannot derive the plugin id from the path";
    return PLUGINXX_RESULT_ERROR_ARG;
  }
  // 插件 id 要当目录名用（下面拼配置路径、运行期拼数据目录），规则只有一处
  if (!naming::isValidPluginId(pluginId)) {
    err = "plugin_load: invalid plugin name `" + pluginId +
          "` (use letters, digits, '_' and '-'; Windows device names are not "
          "allowed)";
    return PLUGINXX_RESULT_ERROR_ARG;
  }
  options->configPath = deriveConfigPath(pluginId, path);

  int64_t requestId = 0;
  const int32_t acceptRc = acceptRequest("plugin.load", &requestId);
  if (acceptRc != PLUGINXX_RESULT_OK) {
    err = "plugin_load: event queue is full, request rejected";
    return acceptRc;
  }
  markRequestPlugin(requestId, pluginId);

  auto self = shared_from_this();
  asio::co_spawn(
      ctx_->io,
      [self, requestId, path, options, pluginId]() -> asio::awaitable<void> {
        RequestOutcome outcome =
            co_await self->loadPluginTransaction(path, options, pluginId);
        self->completeRequest(requestId, std::move(outcome));
      },
      asio::detached);
  if (outRequestId) {
    *outRequestId = requestId;
  }
  return PLUGINXX_RESULT_OK;
}

asio::awaitable<RequestOutcome> MusicxxHostManager::loadPluginTransaction(
    const std::string &path,
    std::shared_ptr<pluginxx::PluginLoadOptions> options,
    const std::string &pluginId) {
  auto self = shared_from_this();
  auto failMsg = std::make_shared<std::string>();
  const auto created = std::chrono::steady_clock::now();
        // JS插件 (清单 kind: js): 登记内置槽位后按合成实例 js:<id> 加载;
        // 脚本与清单都在插件目录里, 插件开发者无需编译任何东西。
        const fs::path pluginPath{path};
        // 清单字段只有一处实现: 插件框架解析 name/entry/depends,
        // 框架读自己的扩展字段
        std::string manifestName;
        std::string manifestEntry;
        std::vector<std::string> manifestDepends;
        std::vector<std::string> manifestOptionalDepends;
        pluginxx::parsePluginManifest(pluginPath, manifestName, manifestEntry,
                                      manifestDepends, manifestOptionalDepends,
                                      nullptr, nullptr);
        const MusicxxManifestFields manifestFields =
            readManifestFields(pluginPath);
        // 清单没写 kind 时按 entry 推导（都拿不到就不当成 JS
        // 插件，走插件框架路径报错）
        const std::string manifestKind =
            !manifestFields.kind.empty()
                ? manifestFields.kind
                : (manifestEntry.empty() ? std::string{}
                                         : std::string{"native"});
        const std::string manifestVersion = manifestFields.version;
        const std::vector<std::string> manifestScripts = manifestFields.scripts;
        // 清单事实（扫描项的字段来源）：已加载项在 `plugin_list` 里要给出一套与
        // 扫描项相同的字段（作者 / 权限 / 脚本 / 平台 / 分支等），所以加载时
        // 按同一份判定（`inspectPluginDir`）留一份；按库文件直传、目录里没有清单
        // 时结果 `valid` 为 false，字段留空
        MusicxxPluginInspect inspectInfo;
        {
          std::error_code inspectEc;
          if (fs::is_directory(pluginPath, inspectEc)) {
            inspectInfo = inspectPluginDir(pluginPath, self->platform_,
                                           hostArch(),
                                           &self->kindRegistry_);
          }
        }

        // 运行环境（kind）查注册表：内置 native / js
        // 由插件框架自己加载，其余交给登记它的 运行器插件（以后接 Python
        // 这类运行器就不用再改这里）。 清单既没写 kind 又没写 entry 时按 native
        // 走（报“入口缺失”比报“形态未知”有用）。
        const std::string kindForRegistry =
            manifestKind.empty() ? std::string{"native"} : manifestKind;
        const MusicxxPluginKindSpec *kindSpec =
            self->kindRegistry_.find(kindForRegistry);
        if (!kindSpec) {
          *failMsg = "no runner declares support for plugin kind `" + manifestKind +
                     "` (install and enable a plugin that provides this runtime)";
          Json payload;
          payload["id"] = pluginId;
          payload["phase"] = "load";
          payload["code"] = "kind_unknown";
          payload["kind"] = manifestKind;
          payload["message"] = *failMsg;
          self->pushEvent("musicxx.plugin.error", pluginId, payload.dump());
          XX_LOGE("[musicxx_ext] {}", *failMsg);
          co_return RequestOutcome::fail(PLUGINXX_RESULT_ERROR_NOT_FOUND, *failMsg);
        }
        // 托管形态：运行器负责跑，插件框架只转发加载 / 卸载，并留一条记录
        if (!kindSpec->frameworkOwned()) {
          for (const auto &dep : manifestDepends) {
            bool depLoaded = self->resolveInstance(dep) != nullptr;
            if (!depLoaded) {
              std::lock_guard<std::mutex> lock{self->registryMutex_};
              depLoaded = self->hostedKindPlugins_.count(dep) > 0;
            }
            if (!depLoaded) {
              *failMsg =
                  "plugin load failed: required dependency `" + dep + "` is not loaded (load it first)";
              Json payload;
              payload["id"] = pluginId;
              payload["phase"] = "load";
              payload["code"] = "dependency_missing";
              payload["message"] = *failMsg;
              self->pushEvent("musicxx.plugin.error", pluginId, payload.dump());
              co_return RequestOutcome::fail(PLUGINXX_RESULT_ERROR_NOT_FOUND, *failMsg);
            }
          }
          std::string hostedFail;
          const bool hostedOk = co_await self->loadHostedKind(
              *kindSpec, pluginId, path, manifestFields, *options, hostedFail);
          if (!hostedOk) {
            *failMsg = hostedFail;
            Json payload;
            payload["id"] = pluginId;
            payload["phase"] = "load";
            payload["code"] = "kind_load_failed";
            payload["kind"] = manifestKind;
            payload["message"] = hostedFail;
            self->pushEvent("musicxx.plugin.error", pluginId, payload.dump());
            co_return RequestOutcome::fail(PLUGINXX_RESULT_ERROR_STATE, *failMsg);
          }
          co_return RequestOutcome::ok();
        }
        if (manifestKind == "js") {
          // 依赖检查 (JS插件专用): 插件框架的按名依赖检查用实例名查表, 而 JS
          // 实例名是 `js:<id>`, 所以 JS插件走不了那条路; 这里按**插件 id**
          // 自己校验一遍, 语义与动态库插件一致 (必选依赖未加载 → 拒绝加载;
          // 可选依赖 → 只记日志)。 记录到实例上的依赖用**实例名** (JS 依赖写成
          // `js:<id>`), 这样插件框架的 "启用依赖 / 级联卸载依赖者"
          // 也能在同一套命名空间里对上。
          const std::vector<std::string> &jsDepends = manifestDepends;
          const std::vector<std::string> &jsOptionalDepends =
              manifestOptionalDepends;
          std::vector<std::string> jsDependsResolved;
          std::vector<std::string> jsOptionalDependsResolved;
          for (const auto &dep : jsDepends) {
            const auto depInst = self->resolveInstance(dep);
            if (!depInst) {
              *failMsg =
                  "JS plugin load failed: required dependency `" + dep + "` is not loaded (load it first)";
              Json payload;
              payload["id"] = pluginId;
              payload["phase"] = "load";
              payload["code"] = "dependency_missing";
              payload["message"] = *failMsg;
              self->pushEvent("musicxx.plugin.error", pluginId, payload.dump());
              XX_LOGE("[musicxx_ext] {}", *failMsg);
              co_return RequestOutcome::fail(PLUGINXX_RESULT_ERROR_NOT_FOUND, *failMsg);
            }
            jsDependsResolved.push_back(depInst->name);
          }
          for (const auto &dep : jsOptionalDepends) {
            const auto depInst = self->resolveInstance(dep);
            if (!depInst) {
              XX_LOGW("[musicxx_ext] JS plugin `{}` has an unloaded optional dependency `{}`",
                      pluginId, dep);
              continue;
            }
            jsOptionalDependsResolved.push_back(depInst->name);
          }
          std::string prepareErr;
          const int32_t prepareRc = self->prepareJsPlugin(
              pluginId, path, manifestEntry, manifestScripts, manifestVersion,
              prepareErr);
          if (prepareRc != PLUGINXX_RESULT_OK) {
            *failMsg = prepareErr;
            Json payload;
            payload["id"] = pluginId;
            payload["phase"] = "load";
            payload["code"] = "js_prepare_failed";
            payload["message"] = prepareErr;
            self->pushEvent("musicxx.plugin.error", pluginId, payload.dump());
            co_return RequestOutcome::fail(prepareRc, *failMsg);
          }
          // depends 只是记录 (插件框架 builtin 加载路径不再做检查):
          // 依赖已在上面校验过
          auto jsInst = co_await self->loadBuiltinAsync(
              "js:" + pluginId, path, jsDependsResolved,
              jsOptionalDependsResolved, options.get());
          if (!jsInst) {
            if (auto engine = self->jsEngine()) {
              engine->unregisterBuiltin(pluginId);
            }
            *failMsg = "JS plugin load failed (script error or the create transaction failed; "
                       "see the log and debug info)";
            Json payload;
            payload["id"] = pluginId;
            payload["phase"] = "load";
            payload["code"] = "js_load_failed";
            payload["message"] = *failMsg;
            self->pushEvent("musicxx.plugin.error", pluginId, payload.dump());
            co_return RequestOutcome::fail(PLUGINXX_RESULT_ERROR_STATE, *failMsg);
          }
          jsInst->kind = "js";
          if (!manifestVersion.empty()) {
            jsInst->version = manifestVersion;
          }
          // 内置 JS 运行时的 get_info 只报运行器自己的元信息（名字 js、
          // 一句固定说明），实例的元信息要换成清单里插件自己的：
          // 否则插件一启用（加载完成后列表改用已加载快照），管理页显示的
          // 就是运行器的说明而不是插件描述
          jsInst->description = manifestFields.description;
          jsInst->inspect = inspectInfo;
          jsInst->configPath = options->configPath;
          jsInst->phaseMs.load =
              std::chrono::duration_cast<std::chrono::milliseconds>(
                  std::chrono::steady_clock::now() - created)
                  .count();
          co_return RequestOutcome::ok();
        }

        std::string loadFailReason;
        std::error_code dirEc;
        const bool isDir = fs::is_directory(pluginPath, dirEc);
        auto inst =
            isDir ? co_await self->loadNativeDir(path, options.get(),
                                                      loadFailReason)
                  : co_await self->loadPluginAsync(path, options.get(), false);
        if (!inst) {
          *failMsg =
              loadFailReason.empty()
                  ? std::string{"plugin load failed (missing/invalid entry symbol, a required dependency "
                                "is not loaded, or the create transaction failed; see the log)"}
                  : loadFailReason;
          Json payload;
          payload["id"] = pluginId;
          payload["phase"] = "load";
          payload["code"] = "load_failed";
          payload["message"] = *failMsg;
          self->pushEvent("musicxx.plugin.error", pluginId, payload.dump());
          co_return RequestOutcome::fail(PLUGINXX_RESULT_ERROR_STATE, *failMsg);
        }
        if (options->args.contains("kind") &&
            options->args["kind"].is_string()) {
          inst->kind = options->args["kind"].get<std::string>();
        }
        inst->configPath = options->configPath;
        inst->inspect = inspectInfo;
        inst->phaseMs.load =
            std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - created)
                .count();
        co_return RequestOutcome::ok();
}

int32_t MusicxxHostManager::enablePlugin(const std::string &id,
                                         int64_t *outRequestId,
                                         std::string &err) {
  if (!running_.load(std::memory_order_acquire)) {
    err = "plugin_enable: host not started";
    return PLUGINXX_RESULT_ERROR_STATE;
  }
  int64_t requestId = 0;
  const int32_t acceptRc = acceptRequest("plugin.enable", &requestId);
  if (acceptRc != PLUGINXX_RESULT_OK) {
    err = "plugin_enable: event queue is full, request rejected";
    return acceptRc;
  }
  markRequestPlugin(requestId, id);
  auto self = shared_from_this();
  XX_LOGD("[musicxx_ext] plugin_enable `{}` accepted (request={})", id,
          requestId);
  asio::co_spawn(
      ctx_->io,
      [self, requestId, id]() -> asio::awaitable<void> {
        RequestOutcome outcome = co_await self->enablePluginWork(id);
        self->completeRequest(requestId, std::move(outcome));
      },
      asio::detached);
  if (outRequestId) {
    *outRequestId = requestId;
  }
  return PLUGINXX_RESULT_OK;
}

asio::awaitable<RequestOutcome>
MusicxxHostManager::enablePluginWork(const std::string &id) {
  /// 运行器插件托管的插件: 启用 = 让运行器重新把它跑起来
  HostedKindPlugin hosted;
  bool isHosted = false;
  {
    std::lock_guard<std::mutex> lock{registryMutex_};
    const auto it = hostedKindPlugins_.find(id);
    if (it != hostedKindPlugins_.end()) {
      hosted = it->second;
      isHosted = true;
    }
  }
  if (isHosted) {
    if (hosted.enabled) {
      co_return RequestOutcome::ok();
    }
    std::string failReason;
    const bool ok = co_await startHostedKind(hosted, failReason);
    if (!ok) {
      co_return RequestOutcome::fail(
          PLUGINXX_RESULT_ERROR_STATE,
          failReason.empty() ? ("runner plugin `" + hosted.provider +
                                "` failed to reload `" + id + "`")
                             : failReason);
    }
    {
      std::lock_guard<std::mutex> lock{registryMutex_};
      const auto it = hostedKindPlugins_.find(id);
      if (it != hostedKindPlugins_.end()) {
        it->second.enabled = true;
      }
    }
    pushEvent("musicxx.plugin.enabled", id, R"({"hosted":true})");
    co_return RequestOutcome::ok();
  }
  auto inst = resolveInstance(id);
  if (!inst) {
    co_return RequestOutcome::fail(PLUGINXX_RESULT_ERROR_NOT_FOUND,
                                   "plugin_enable: plugin not loaded: " + id);
  }
  /// 启用 = 等 create 事务真的走完 (依赖插件先启用、注册重新声明)
  bool enabled = false;
  try {
    enabled = co_await enable(inst->name);
  } catch (const std::exception &e) {
    co_return RequestOutcome::fail(PLUGINXX_RESULT_ERROR_STATE,
                                   "`" + id + "` failed to enable: " + e.what());
  } catch (...) {
    enabled = false;
  }
  if (!enabled) {
    co_return RequestOutcome::fail(
        PLUGINXX_RESULT_ERROR_STATE,
        "`" + id + "` enable did not finish (the create transaction failed)");
  }
  co_return RequestOutcome::ok();
}

int32_t MusicxxHostManager::disablePlugin(const std::string &id,
                                          int64_t *outRequestId,
                                          std::string &err) {
  if (!running_.load(std::memory_order_acquire)) {
    err = "plugin_disable: host not started";
    return PLUGINXX_RESULT_ERROR_STATE;
  }
  int64_t requestId = 0;
  const int32_t acceptRc = acceptRequest("plugin.disable", &requestId);
  if (acceptRc != PLUGINXX_RESULT_OK) {
    err = "plugin_disable: event queue is full, request rejected";
    return acceptRc;
  }
  markRequestPlugin(requestId, id);
  auto self = shared_from_this();
  XX_LOGD("[musicxx_ext] plugin_disable `{}` accepted (request={})", id,
          requestId);
  asio::co_spawn(
      ctx_->io,
      [self, requestId, id]() -> asio::awaitable<void> {
        RequestOutcome outcome = co_await self->disablePluginWork(id);
        self->completeRequest(requestId, std::move(outcome));
      },
      asio::detached);
  if (outRequestId) {
    *outRequestId = requestId;
  }
  return PLUGINXX_RESULT_OK;
}

asio::awaitable<RequestOutcome>
MusicxxHostManager::disablePluginWork(const std::string &id) {
  /// 运行器插件托管的插件: 停用 = 让运行器把它停掉 (记录保留, 启用时可以再开)
  HostedKindPlugin hosted;
  bool isHosted = false;
  {
    std::lock_guard<std::mutex> lock{registryMutex_};
    const auto it = hostedKindPlugins_.find(id);
    if (it != hostedKindPlugins_.end()) {
      hosted = it->second;
      isHosted = true;
    }
  }
  if (isHosted) {
    co_await stopHostedKind(hosted);
    {
      std::lock_guard<std::mutex> lock{registryMutex_};
      const auto it = hostedKindPlugins_.find(id);
      if (it != hostedKindPlugins_.end()) {
        it->second.enabled = false;
      }
    }
    pushEvent("musicxx.plugin.disabled", id, R"({"hosted":true})");
    co_return RequestOutcome::ok();
  }
  auto inst = resolveInstance(id);
  if (!inst) {
    co_return RequestOutcome::fail(PLUGINXX_RESULT_ERROR_NOT_FOUND,
                                   "plugin_disable: plugin not loaded: " + id);
  }
  /// 停用 = 等 stop 事务真的走完 (注册随之摘除)
  bool disabled = false;
  try {
    disabled = co_await disable(inst->name);
  } catch (const std::exception &e) {
    co_return RequestOutcome::fail(PLUGINXX_RESULT_ERROR_STATE,
                                   "`" + id + "` failed to disable: " + e.what());
  } catch (...) {
    disabled = false;
  }
  if (!disabled) {
    co_return RequestOutcome::fail(
        PLUGINXX_RESULT_ERROR_STATE,
        "`" + id + "` disable did not finish (the stop transaction failed)");
  }
  co_return RequestOutcome::ok();
}

int32_t MusicxxHostManager::unloadPlugin(const std::string &id,
                                         int64_t *outRequestId,
                                         std::string &err) {
  if (!running_.load(std::memory_order_acquire)) {
    err = "plugin_unload: host not started";
    return PLUGINXX_RESULT_ERROR_STATE;
  }
  int64_t requestId = 0;
  const int32_t acceptRc = acceptRequest("plugin.unload", &requestId);
  if (acceptRc != PLUGINXX_RESULT_OK) {
    err = "plugin_unload: event queue is full, request rejected";
    return acceptRc;
  }
  markRequestPlugin(requestId, id);
  auto self = shared_from_this();
  XX_LOGD("[musicxx_ext] plugin_unload `{}` accepted (request={})", id,
          requestId);
  asio::co_spawn(
      ctx_->io,
      [self, requestId, id]() -> asio::awaitable<void> {
        RequestOutcome outcome = co_await self->unloadPluginWork(id, requestId);
        self->completeRequest(requestId, std::move(outcome));
      },
      asio::detached);
  if (outRequestId) {
    *outRequestId = requestId;
  }
  return PLUGINXX_RESULT_OK;
}

asio::awaitable<RequestOutcome>
MusicxxHostManager::unloadPluginWork(const std::string &id, int64_t requestId) {
  /// 幂等: 未加载视为"已经是未加载状态"; 插件 id 与实例名都接受 (JS插件实例名为 js:<id>)
  /// 运行器插件托管的插件: 让运行器卸掉它, 然后删掉记录
  {
    bool isHosted = false;
    {
      std::lock_guard<std::mutex> lock{registryMutex_};
      isHosted = hostedKindPlugins_.count(id) > 0;
    }
    if (isHosted) {
      co_await unloadHostedKind(id);
      co_return RequestOutcome::ok();
    }
  }
  auto inst = resolveInstance(id);
  if (!inst) {
    XX_LOGD("[musicxx_ext] plugin_unload: `{}` is not loaded, treated as unloaded", id);
    co_return RequestOutcome::ok();
  }
  /// 卸载前先把目标插件身上还没回来的请求按 `plugin_unloaded` 收尾
  /// (调用方不能一直等; 这里先发更及时)
  finishRequestsOf(id, requestId);
  const bool ok = co_await unloadAsync(
      inst->name, std::chrono::milliseconds{static_cast<int64_t>(30000)});
  if (!ok) {
    co_return RequestOutcome::fail(
        PLUGINXX_RESULT_ERROR_TIMEOUT,
        "plugin_unload: unload did not finish (a long-running task exists or the stop transaction did not return)");
  }
  co_return RequestOutcome::ok();
}

int32_t MusicxxHostManager::reloadPlugin(const std::string &id,
                                         int64_t *outRequestId,
                                         std::string &err) {
  if (!running_.load(std::memory_order_acquire)) {
    err = "plugin_reload: host not started";
    return PLUGINXX_RESULT_ERROR_STATE;
  }
  int64_t requestId = 0;
  const int32_t acceptRc = acceptRequest("plugin.reload", &requestId);
  if (acceptRc != PLUGINXX_RESULT_OK) {
    err = "plugin_reload: event queue is full, request rejected";
    return acceptRc;
  }
  markRequestPlugin(requestId, id);
  auto self = shared_from_this();
  asio::co_spawn(
      ctx_->io,
      [self, requestId, id]() -> asio::awaitable<void> {
        /// 插件参数保存在实例上, 卸载后实例就没了: 先取出来, 重新加载时带过去
        /// (否则"设置参数 + 重载"会丢参数)
        std::string optionsJson{"{}"};
        if (auto inst = self->resolveInstance(id);
            inst && inst->args.is_object() && !inst->args.empty()) {
          utilxx_base::Json options;
          options["args"] = inst->args;
          optionsJson = options.dump();
        }
        RequestOutcome unloaded = co_await self->unloadPluginWork(id, requestId);
        if (unloaded.code != PLUGINXX_RESULT_OK) {
          self->completeRequest(requestId, std::move(unloaded));
          co_return;
        }
        int64_t loadRequestId = 0;
        std::string loadErr;
        const int32_t rc =
            self->loadPlugin(id, optionsJson, &loadRequestId, loadErr);
        if (rc != PLUGINXX_RESULT_OK) {
          self->completeRequest(requestId, RequestOutcome::fail(rc, loadErr));
          co_return;
        }
        /// 加载那次受理用的是它自己的请求号: 把它的结果交给本次请求
        self->aliasRequest(loadRequestId, requestId);
      },
      asio::detached);
  if (outRequestId) {
    *outRequestId = requestId;
  }
  return PLUGINXX_RESULT_OK;
}

int32_t MusicxxHostManager::setPluginArgs(const std::string &id,
                                          const std::string &argsJson,
                                          std::string &err) {
  bool parseOk = false;
  Json args = parseJsonSafe(argsJson, &parseOk);
  if (!parseOk || !args.is_object()) {
    err = "plugin_set_args: args_json must be a JSON object";
    return PLUGINXX_RESULT_ERROR_JSON;
  }
  auto slot = std::make_shared<WaitSlot<bool>>();
  MusicxxHostManager *self = this;
  pluginxx::ioCallSyncVoid(self, [self, id, args, slot]() {
    auto inst = self->resolveInstance(id);
    if (!inst) {
      slot->set(false);
      return;
    }
    inst->args = args;
    slot->set(true);
  });
  bool ok = false;
  if (!slot->wait(3000, ok) || !ok) {
    err = "plugin_set_args: plugin not loaded: " + id;
    return PLUGINXX_RESULT_ERROR_NOT_FOUND;
  }
  return PLUGINXX_RESULT_OK;
}

std::string
MusicxxHostManager::deriveConfigPath(const std::string &pluginId,
                                     const std::string &pluginDir) const {
  std::error_code ec;
  if (!pluginDir.empty() && fs::is_directory(pluginDir, ec)) {
    return (fs::path{pluginDir} / "config.json").string();
  }
  if (!userPluginDir_.empty()) {
    return (fs::path{userPluginDir_} / pluginId / "config.json").string();
  }
  return {};
}

int32_t MusicxxHostManager::pluginConfigPath(const std::string &id,
                                             std::string &out,
                                             std::string &err) {
  auto inst = resolveInstance(id);
  if (inst && !inst->configPath.empty()) {
    out = inst->configPath;
    return PLUGINXX_RESULT_OK;
  }
  auto dirIt = discovered_.find(id);
  out = (dirIt != discovered_.end()) ? deriveConfigPath(id, dirIt->second)
                                     : deriveConfigPath(id, {});
  if (out.empty()) {
    err = "plugin_get_config_path: cannot derive the plugin directory (the user plugin directory is not configured)";
    return PLUGINXX_RESULT_ERROR_NOT_FOUND;
  }
  return PLUGINXX_RESULT_OK;
}

/* ==================== 插件形态 (kind) ==================== */

int32_t MusicxxHostManager::registerPluginKind(const std::string &instanceName,
                                               const std::string &specJson,
                                               std::string &err) {
  auto inst = find(instanceName);
  if (!inst) {
    err = "register plugin kind: the plugin is not loaded";
    return PLUGINXX_RESULT_ERROR_STATE;
  }
  bool parseOk = false;
  Json spec = parseJsonSafe(specJson, &parseOk);
  if (!parseOk || !spec.is_object()) {
    err = "register plugin kind: spec_json must be a JSON object";
    return PLUGINXX_RESULT_ERROR_JSON;
  }
  MusicxxPluginKindSpec entry;
  entry.kind = spec.value("kind", std::string{});
  entry.provider = instanceName;
  entry.builtin = false;
  if (spec.contains("requiresPluginAbi") &&
      spec["requiresPluginAbi"].is_boolean()) {
    entry.requiresPluginAbi = spec["requiresPluginAbi"].get<bool>();
  }
  entry.loadCapability = spec.value("loadCapability", std::string{});
  entry.unloadCapability = spec.value("unloadCapability", std::string{});
  entry.validateCapability = spec.value("validateCapability", std::string{});
  // 解释执行的形态自己声明接口代次对（不声明 = 不判；会调 C
  // 接口表的形态由注册表 强制用框架的 C 接口那一对，写什么都不采信）
  if (spec.contains("interfaceVersion") &&
      spec["interfaceVersion"].is_number_integer()) {
    entry.interfaceVersion = spec["interfaceVersion"].get<int32_t>();
  }
  if (spec.contains("minInterfaceVersion") &&
      spec["minInterfaceVersion"].is_number_integer()) {
    entry.minInterfaceVersion = spec["minInterfaceVersion"].get<int32_t>();
  }
  entry.describe = spec.value("describe", std::string{});
  // "接管内置形态"（例如把 JS 运行器搬进插件）要显式声明
  if (entry.kind.empty()) {
    err = "register plugin kind: kind is missing";
    return PLUGINXX_RESULT_ERROR_ARG;
  }
  // 能力必须落在本插件自己的命名空间: 否则谁都能把自己登记的形态指向别人的能力
  const std::string expected = "plugin." + pluginIdOf(instanceName) + ".";
  if (entry.loadCapability.rfind(expected, 0) != 0) {
    err = "register plugin kind: loadCapability must be under `" + expected + "`";
    return PLUGINXX_RESULT_ERROR_PERMISSION;
  }
  if (!entry.unloadCapability.empty() &&
      entry.unloadCapability.rfind(expected, 0) != 0) {
    err = "register plugin kind: unloadCapability must be under `" + expected + "`";
    return PLUGINXX_RESULT_ERROR_PERMISSION;
  }
  if (!entry.validateCapability.empty() &&
      entry.validateCapability.rfind(expected, 0) != 0) {
    err = "register plugin kind: validateCapability must be under `" + expected + "`";
    return PLUGINXX_RESULT_ERROR_PERMISSION;
  }
  std::string problem;
  bool overrideBuiltin = false;
  if (spec.contains("overrideBuiltin") &&
      spec["overrideBuiltin"].is_boolean()) {
    overrideBuiltin = spec["overrideBuiltin"].get<bool>();
  }
  bool registered = false;
  {
    std::lock_guard<std::mutex> lock{registryMutex_};
    registered = kindRegistry_.registerKind(entry, overrideBuiltin, problem);
  }
  if (!registered) {
    err = "register plugin kind: " + problem;
    return PLUGINXX_RESULT_ERROR_ARG;
  }
  XX_LOGD("[musicxx_ext] plugin `{}` registered plugin kind `{}` (requiresPluginAbi={}, "
          "interface versions {}/{})",
          pluginIdOf(instanceName), entry.kind, entry.requiresPluginAbi,
          entry.minInterfaceVersion, entry.interfaceVersion);
  return PLUGINXX_RESULT_OK;
}

int32_t
MusicxxHostManager::unregisterPluginKind(const std::string &instanceName,
                                         const std::string &kind,
                                         std::string &err) {
  if (!find(instanceName)) {
    err = "unregister plugin kind: the plugin is not loaded";
    return PLUGINXX_RESULT_ERROR_STATE;
  }
  std::string problem;
  bool removed = false;
  {
    std::lock_guard<std::mutex> lock{registryMutex_};
    removed = kindRegistry_.unregisterKind(kind, instanceName, problem);
  }
  if (!removed) {
    err = "unregister plugin kind: " + problem;
    return PLUGINXX_RESULT_ERROR_ARG;
  }
  return PLUGINXX_RESULT_OK;
}

MusicxxPluginKindRegistry MusicxxHostManager::kindRegistrySnapshot() const {
  std::lock_guard<std::mutex> lock{registryMutex_};
  return kindRegistry_;
}

std::string MusicxxHostManager::kindsJson() const {
  Json list = Json::array();
  for (const MusicxxPluginKindSpec &spec : kindRegistry_.all()) {
    Json item;
    item["kind"] = spec.kind;
    item["builtin"] = spec.builtin;
    item["requiresPluginAbi"] = spec.requiresPluginAbi;
    /// 接口代次对：上限是上报给插件的当前代次，下限是清单 api_version 的判定线
    /// （只有破坏性变更才抬下限）
    item["interfaceVersion"] = spec.interfaceVersion;
    item["minInterfaceVersion"] = spec.minInterfaceVersion;
    item["provider"] = spec.provider;
    item["providerId"] =
        spec.provider.empty() ? std::string{} : pluginIdOf(spec.provider);
    item["loadCapability"] = spec.loadCapability;
    item["unloadCapability"] = spec.unloadCapability;
    item["validateCapability"] = spec.validateCapability;
    item["describe"] = spec.describe;
    /// 内置形态被插件接管（例如把 JS 运行器搬进插件）
    item["overridden"] = spec.builtin && !spec.frameworkOwned();
    /// 现在能不能真的跑: 插件框架自己实现的看运行期开关 (native / js),
    /// 插件托管的看提供者是否加载
    item["available"] =
        spec.frameworkOwned()
            ? (spec.kind == "js"
                   ? jsEngine() != nullptr
                   : ((flags_ & MUSICXX_EXTERN_PLUGIN_FLAG_NO_NATIVE) == 0))
            : (find(spec.provider) != nullptr);
    list.push_back(std::move(item));
  }
  return list.dump();
}

namespace {

/// 一次"问运行器插件"的等待状态
///
/// 运行器的回答经能力完成回调回来（框架线程），这里用定时器把等待方唤醒：
/// 回调只写状态 + 取消定时器，所以同一个线程上也不会互相等待。
struct KindProviderCall {
  bool done = false;
  bool ok = false;
  std::string text;
  std::unique_ptr<asio::steady_timer> wake;
};

} // namespace

asio::awaitable<std::pair<bool, std::string>>
MusicxxHostManager::invokeKindProvider(const std::string &provider,
                                            const std::string &capability,
                                            const std::string &argsJson,
                                            uint32_t timeoutMs) {
  auto inst = find(provider);
  if (!inst) {
    co_return std::make_pair(false, "runner plugin `" + provider + "` is not loaded");
  }
  auto state = std::make_shared<KindProviderCall>();
  state->wake = std::make_unique<asio::steady_timer>(ctx_->io);
  startCapabilityCall(inst.get(), capability, argsJson,
                      [state](int32_t rc, const std::string &text) {
                        state->done = true;
                        state->ok = rc == 0;
                        state->text = text;
                        // 唤醒等待方: 还没在等的时候取消也无害 (cancel
                        // 失败只说明没有等待项)
                        try {
                          state->wake->cancel();
                        } catch (...) {
                        }
                      });
  if (!state->done) {
    state->wake->expires_after(std::chrono::milliseconds{timeoutMs});
    co_await state->wake->async_wait(asio::as_tuple(asio::use_awaitable));
  }
  if (!state->done) {
    co_return std::make_pair(false, "runner plugin `" + provider +
                                        "` did not answer within the timeout (" + capability +
                                        ")");
  }
  if (!state->ok) {
    co_return std::make_pair(false, state->text.empty()
                                        ? std::string{"the runner plugin call failed"}
                                        : state->text);
  }
  // 运行器的回答: {"ok":true} / {"ok":false,"error":"..."}
  bool parseOk = false;
  Json answer = parseJsonSafe(state->text, &parseOk);
  if (parseOk && answer.is_object() && answer.contains("ok") &&
      answer["ok"].is_boolean() && !answer["ok"].get<bool>()) {
    co_return std::make_pair(
        false, answer.value("error", std::string{"the runner rejected this operation"}));
  }
  co_return std::make_pair(true, state->text);
}

asio::awaitable<bool>
MusicxxHostManager::startHostedKind(const HostedKindPlugin &record,
                                         std::string &failReason) {
  const MusicxxPluginKindSpec *spec = kindRegistry_.find(record.kind);
  if (!spec || spec->frameworkOwned()) {
    failReason = "plugin kind `" + record.kind + "` has no runner any more";
    co_return false;
  }
  if (spec->provider != record.provider) {
    failReason = "plugin kind `" + record.kind + "` is now provided by plugin `" +
                 spec->provider + "`, which differs from load time";
    co_return false;
  }
  Json payload;
  payload["action"] = "load";
  payload["kind"] = record.kind;
  payload["id"] = record.id;
  payload["path"] = record.path;
  payload["instance"] = record.kind + ":" + record.id;
  payload["version"] = record.version;
  const auto [ok, message] = co_await invokeKindProvider(
      record.provider, spec->loadCapability, payload.dump(), 30000);
  if (!ok) {
    failReason = message.empty() ? ("runner plugin `" + record.provider +
                                    "` failed to load `" + record.id + "`")
                                 : message;
  }
  co_return ok;
}

asio::awaitable<bool>
MusicxxHostManager::stopHostedKind(const HostedKindPlugin &record) {
  const MusicxxPluginKindSpec *spec = kindRegistry_.find(record.kind);
  if (!spec || spec->frameworkOwned() || spec->unloadCapability.empty()) {
    co_return true; ///< 没声明卸载能力: 运行器自己收尾, 框架这里没有可做的
  }
  Json payload;
  payload["action"] = "unload";
  payload["kind"] = record.kind;
  payload["id"] = record.id;
  payload["path"] = record.path;
  payload["instance"] = record.kind + ":" + record.id;
  const auto [ok, message] = co_await invokeKindProvider(
      record.provider, spec->unloadCapability, payload.dump(), 15000);
  if (!ok) {
    XX_LOGW("[musicxx_ext] runner plugin `{}` failed to unload `{}`: {}",
            record.provider, record.id, message);
  }
  co_return ok;
}

asio::awaitable<bool> MusicxxHostManager::loadHostedKind(
    const MusicxxPluginKindSpec &spec, const std::string &pluginId,
    const std::string &path, const MusicxxManifestFields &fields,
    const pluginxx::PluginLoadOptions &options, std::string &failReason) {
  if (spec.provider.empty()) {
    failReason = "plugin kind `" + spec.kind + "` has no registered runner";
    co_return false;
  }
  if (!find(spec.provider)) {
    failReason = "plugin kind `" + spec.kind + "` is provided by plugin `" + spec.provider +
                 "`, but it is not loaded (enable that runner plugin first)";
    co_return false;
  }
  HostedKindPlugin record;
  record.id = pluginId;
  record.kind = spec.kind;
  record.provider = spec.provider;
  record.path = path;
  record.version = fields.version;
  record.enabled = true;
  // 清单事实：`plugin_list` 的托管项也要给出与扫描项相同的清单字段
  // （作者 / 权限 / 脚本 / 平台 / 分支等）
  {
    std::error_code inspectEc;
    const fs::path pluginDir{path};
    if (fs::is_directory(pluginDir, inspectEc)) {
      record.inspect =
          inspectPluginDir(pluginDir, platform_, hostArch(), &kindRegistry_);
    }
  }
  // 加载前先让形态提供者看一遍目录（它比框架更清楚“这种插件长什么样”）：
  // 没声明校验能力就跳过，声明了就必须得到 {"ok":true} 才继续。
  if (!spec.validateCapability.empty()) {
    Json payload;
    payload["action"] = "validate";
    payload["kind"] = spec.kind;
    payload["id"] = pluginId;
    payload["path"] = path;
    payload["version"] = fields.version;
    const auto [accepted, why] = co_await invokeKindProvider(
        spec.provider, spec.validateCapability, payload.dump(), 15000);
    if (!accepted) {
      failReason = why.empty() ? ("runner plugin `" + spec.provider +
                                  "` refused to load `" + pluginId + "`")
                               : why;
      co_return false;
    }
  }
  std::string startFail;
  if (!co_await startHostedKind(record, startFail)) {
    failReason = startFail;
    co_return false;
  }
  {
    std::lock_guard<std::mutex> lock{registryMutex_};
    hostedKindPlugins_[pluginId] = record;
    discovered_[pluginId] = path;
  }
  Json payload;
  payload["id"] = pluginId;
  payload["instance"] = spec.kind + ":" + pluginId;
  payload["kind"] = spec.kind;
  payload["provider"] = spec.provider;
  payload["providerId"] = pluginIdOf(spec.provider);
  payload["version"] = fields.version;
  payload["path"] = path;
  payload["hosted"] = true;
  payload["ok"] = true;
  pushEvent("musicxx.plugin.loaded", pluginId, payload.dump());
  co_return true;
}

asio::awaitable<void>
MusicxxHostManager::unloadHostedKind(const std::string &pluginId) {
  HostedKindPlugin record;
  {
    std::lock_guard<std::mutex> lock{registryMutex_};
    const auto it = hostedKindPlugins_.find(pluginId);
    if (it == hostedKindPlugins_.end()) {
      co_return;
    }
    record = it->second;
  }
  co_await stopHostedKind(record);
  {
    std::lock_guard<std::mutex> lock{registryMutex_};
    hostedKindPlugins_.erase(pluginId);
  }
  Json payload;
  payload["id"] = pluginId;
  payload["instance"] = record.kind + ":" + pluginId;
  payload["kind"] = record.kind;
  payload["provider"] = record.provider;
  payload["hosted"] = true;
  pushEvent("musicxx.plugin.unloaded", pluginId, payload.dump());
  co_return;
}

/* ==================== 插件能力调用 (Dart → 插件) ==================== */

namespace {

/// 能力调用完成回调的持有者: 把插件框架回调转发给调用方给的闭包
struct CapabilityCallBridge {
  std::function<void(int32_t, const std::string &)> done;
};

/// 插件框架能力完成回调 (恒在框架线程发布)
void PLUGINXX_CALL capabilityCallTrampoline(
    void *ud, int32_t status, const PluginxxStringView *payload) noexcept {
  std::unique_ptr<CapabilityCallBridge> holder{
      static_cast<CapabilityCallBridge *>(ud)};
  if (!holder) {
    return;
  }
  std::string text;
  if (payload && payload->data) {
    text.assign(payload->data, static_cast<size_t>(payload->size));
  }
  if (holder->done) {
    holder->done(status == PLUGINXX_OPERATOR_OK
                     ? PLUGINXX_RESULT_OK
                     : PLUGINXX_RESULT_ERROR_STATE,
                 text);
  }
}

} // namespace

int32_t MusicxxHostManager::acceptCapabilityCall(const std::string &id,
                                                 const std::string &method,
                                                 std::string &cap,
                                                 InstancePtr &outInst,
                                                 std::string &problem) {
  if (id.empty() || method.empty()) {
    problem = "plugin_call: id and method must not be empty";
    return PLUGINXX_RESULT_ERROR_ARG;
  }
  // 能力全名: 官方前缀 (plugin.<pluginId>.) 缺失时由插件框架补齐
  cap = method.rfind("plugin.", 0) == 0 ? method
                                        : ("plugin." + id + "." + method);
  auto inst = resolveInstance(id);
  if (!inst) {
    problem = "plugin is not loaded: " + id;
    return PLUGINXX_RESULT_ERROR_NOT_FOUND;
  }
  const auto *entry = capabilities()->get(cap);
  if (!entry || !entry->start) {
    problem = "the plugin did not declare this capability (register it in the create transaction): " + cap;
    return PLUGINXX_RESULT_ERROR_NOT_FOUND;
  }
  if (entry->provider != inst->name) {
    problem = "capability ownership check failed (declared by plugin: " + entry->provider + ")";
    return PLUGINXX_RESULT_ERROR_PERMISSION;
  }
  outInst = std::move(inst);
  return PLUGINXX_RESULT_OK;
}

void MusicxxHostManager::startCapabilityCall(
    MusicxxHostInstance *inst, const std::string &cap,
    const std::string &argsJson,
    std::function<void(int32_t, const std::string &)> done) {
  auto *bridge = new CapabilityCallBridge{std::move(done)};
  auto capView = std::string_view{cap};
  auto argsView = std::string_view{argsJson};
  PluginxxString callErr{};
  // caller 传目标实例自身: 插件框架要求"调用方实例"提供执行 lease (Dart 侧没有
  // 插件实例, 用被调用者自己的 lease 覆盖本次调用, 卸载等待因此覆盖它)
  auto *handle = invokeCapabilityAsync(
      inst,
      nullptr, ///< 作用域引用: musicxx 没有作用域, 发起方不在任何作用域上下文
      capView, argsView,
      0, ///< 阶段: 0 = 走完整链 before → impl → after
      -1, ///< 超时: 用声明里的值 (Dart 侧的调用不带本次调用的超时)
      &capabilityCallTrampoline, bridge, &callErr);
  if (!handle) {
    // 受理失败: 完成回调不会被调用, 由这里回收 bridge 并终结本次调用
    std::unique_ptr<CapabilityCallBridge> holder{bridge};
    std::string message =
        callErr.data
            ? std::string{callErr.data, static_cast<size_t>(callErr.size)}
            : std::string{"the plugin capability call was not accepted"};
    if (callErr.data) {
      pluginxx::hostMemoryFree(callErr.data);
    }
    if (holder->done) {
      holder->done(PLUGINXX_RESULT_ERROR_STATE, message);
    }
  }
}

void MusicxxHostManager::invokeCapabilityOnHostThread(
    const std::string &id, const std::string &method,
    const std::string &argsJson,
    std::function<void(int32_t, const std::string &)> done) {
  std::string cap;
  InstancePtr inst;
  std::string problem;
  const int32_t rc = acceptCapabilityCall(id, method, cap, inst, problem);
  if (rc != PLUGINXX_RESULT_OK) {
    if (done) {
      done(rc, problem.empty() ? std::string{"plugin_call failed"} : problem);
    }
    return;
  }
  startCapabilityCall(inst.get(), cap, argsJson, std::move(done));
}

int32_t MusicxxHostManager::pluginCall(const std::string &id,
                                       const std::string &method,
                                       const std::string &argsJson,
                                       int64_t *outRequestId,
                                       std::string &err) {
  if (!running_.load(std::memory_order_acquire)) {
    err = "plugin_call: host not started";
    return PLUGINXX_RESULT_ERROR_STATE;
  }
  if (id.empty() || method.empty()) {
    err = "plugin_call: id and method must not be empty";
    return PLUGINXX_RESULT_ERROR_ARG;
  }

  /// 受理判定要在框架线程上做 (实例表与能力表都归它), 但它只是几次查表:
  /// 这里等它给出结论再返回。未声明能力 / 实例不存在 / 归属不对属于"未受理",
  /// 调用方拿到负码且不会收到结果事件 (与协议一致); 真正执行能力之后才受理。
  struct AcceptedCall {
    std::string cap;
    InstancePtr inst;
    std::string problem;
    int32_t code = PLUGINXX_RESULT_ERROR_TIMEOUT;
  };
  auto accepted = std::make_shared<AcceptedCall>();
  auto self = shared_from_this();
  if (isIoThread()) {
    /// 本来就在框架线程上 (主程序内部发起的跨插件调用): 不能再等投递回来
    accepted->code =
        acceptCapabilityCall(id, method, accepted->cap, accepted->inst,
                             accepted->problem);
  } else {
    auto slot = std::make_shared<WaitSlot<bool>>();
    asio::post(ctx_->io, [self, accepted, slot, id, method]() {
      accepted->code =
          self->acceptCapabilityCall(id, method, accepted->cap, accepted->inst,
                                     accepted->problem);
      slot->set(true);
    });
    bool arrived = false;
    if (!slot->wait(3000, arrived) || !arrived) {
      err = "plugin_call: the plugin framework thread did not respond in time";
      return PLUGINXX_RESULT_ERROR_TIMEOUT;
    }
  }
  if (accepted->code != PLUGINXX_RESULT_OK) {
    err = accepted->problem.empty() ? std::string{"plugin_call was not accepted"}
                                    : accepted->problem;
    return accepted->code;
  }

  int64_t requestId = 0;
  const int32_t acceptRc = acceptRequest("plugin.call", &requestId);
  if (acceptRc != PLUGINXX_RESULT_OK) {
    err = "plugin_call: event queue is full, request rejected";
    return acceptRc;
  }
  markRequestPlugin(requestId, id);

  // 详细日志（只有调试模式才记）：谁调了谁、参数多大、结果码
  XX_LOGD("[musicxx_ext] capability call `{}` of plugin `{}` accepted "
          "(request={}, args={}B)",
          accepted->cap, id, requestId, argsJson.size());

  /// 受理已定: 发起之后立刻返回, 结果经请求表回给调用方
  asio::post(ctx_->io, [self, accepted, requestId, argsJson]() {
    self->startCapabilityCall(
        accepted->inst.get(), accepted->cap, argsJson,
        [self, requestId](int32_t callRc, const std::string &text) {
          XX_LOGD("[musicxx_ext] capability call request={} finished "
                  "(code={}, result={}B)",
                  requestId, callRc, text.size());
          if (callRc == PLUGINXX_RESULT_OK) {
            self->completeRequest(requestId, RequestOutcome::ok(text));
            return;
          }
          self->completeRequest(requestId,
                                RequestOutcome::fail(
                                    PLUGINXX_RESULT_ERROR_STATE,
                                    text.empty() ? std::string{"the plugin capability failed"}
                                                 : text));
        });
  });

  if (outRequestId) {
    *outRequestId = requestId;
  }
  return PLUGINXX_RESULT_OK;
}

void MusicxxHostManager::pluginCall(
    const std::string &id, const std::string &method,
    const std::string &argsJson,
    std::function<void(int32_t, const std::string &)> done) {
  if (!running_.load(std::memory_order_acquire)) {
    if (done) {
      done(PLUGINXX_RESULT_ERROR_STATE, "plugin_call: host not started");
    }
    return;
  }
  auto self = shared_from_this();
  asio::post(ctx_->io, [self, id, method, argsJson,
                        done = std::move(done)]() mutable {
    self->invokeCapabilityOnHostThread(id, method, argsJson, std::move(done));
  });
}

std::string MusicxxHostManager::pluginId(std::string_view instanceName) {
  return naming::pluginIdOfInstance(instanceName);
}

std::string MusicxxHostManager::qualifyEventTopic(std::string_view topic) {
  // 命名空间规则: 官方 musicxx.* 与插件 plugin.<id>.* 之外一律拒绝
  if (topic.rfind("musicxx.", 0) == 0) {
    return std::string{topic};
  }
  if (topic.rfind("plugin.", 0) == 0) {
    const auto rest = topic.substr(7);
    const auto dot = rest.find('.');
    if (dot != std::string_view::npos && dot > 0 && dot + 1 < rest.size()) {
      return std::string{topic};
    }
  }
  XX_LOGW("[musicxx_ext] rejected illegal event topic `{}` (must be musicxx.* or "
          "plugin.<pluginId>.*)",
          topic);
  return {};
}

void MusicxxHostManager::ensureBroadcastChannel(const std::string &id) {
  if (id.empty()) {
    return;
  }
  {
    std::lock_guard<std::mutex> lock{declaredBroadcastsMutex_};
    if (declaredBroadcasts_.contains(id)) {
      return;
    }
  }
  // 已经声明过 (插件自己的 declare 不走这份记账): 不要再补一份默认声明,
  // 否则会用默认属性把它声明的 cache / publish 覆盖掉。
  if (broadcasts()->declares(id)) {
    std::lock_guard<std::mutex> lock{declaredBroadcastsMutex_};
    declaredBroadcasts_.insert(id);
    return;
  }
  pluginxx::BroadcastDecl decl;
  decl.id = id;
  // 频道属性只从生成表来 (与插件开发文档、Dart 声明同一份), 表外 id 用默认属性
  const MusicxxBroadcastDecl *preset = musicxxBroadcastDeclOf(id.c_str());
  if (preset != nullptr) {
    decl.cache = preset->cache == MUSICXX_BROADCAST_CACHE_LATEST
                     ? pluginxx::BroadcastCache_e::Latest
                     : pluginxx::BroadcastCache_e::None;
    decl.publish = preset->publish == MUSICXX_BROADCAST_PUBLISH_ANYONE
                       ? pluginxx::BroadcastPublisher_e::Anyone
                       : pluginxx::BroadcastPublisher_e::Owner;
    decl.pushOnSubscribe = preset->push_on_subscribe != 0;
    decl.coalesce = preset->coalesce != 0;
    decl.scope = preset->scope == MUSICXX_BROADCAST_SCOPE_SYSTEM
                     ? pluginxx::BroadcastScope_e::System
                     : pluginxx::BroadcastScope_e::App;
  }
  if (id.rfind("plugin.", 0) == 0) {
    decl.owner = naming::pluginIdOfTopic(id);
    // 插件频道的默认发布者是"任何人": 几个插件可以共用一条频道。
    // 生成表里显式写 owner 的 (preset != nullptr 且属性为 owner) 保持只所有者可发。
    if (preset == nullptr) {
      decl.publish = pluginxx::BroadcastPublisher_e::Anyone;
    }
  }
  std::string error;
  if (!broadcasts()->declare(decl, &error)) {
    XX_LOGW("[musicxx_ext] failed to declare broadcast channel `{}`: {}", id, error);
    return;
  }
  std::lock_guard<std::mutex> lock{declaredBroadcastsMutex_};
  declaredBroadcasts_.insert(id);
}

int32_t MusicxxHostManager::broadcastPublish(const std::string &topic,
                                             const std::string &payloadJson) {
  if (!running_.load(std::memory_order_acquire)) {
    return PLUGINXX_RESULT_ERROR_STATE;
  }
  // 插件框架自身没有插件命名空间: 只允许发布官方主题
  // (插件自定义主题由插件自己发布)
  if (topic.rfind("musicxx.", 0) != 0) {
    XX_LOGW(
        "[musicxx_ext] framework event publish rejected: topic `{}` must start with musicxx.",
        topic);
    return PLUGINXX_RESULT_ERROR_PERMISSION;
  }
  const std::string payload =
      payloadJson.empty() ? std::string{"{}"} : payloadJson;
  auto self = shared_from_this();
  // 事件总线的订阅/发布约定在框架线程: 投递后立即返回 (调用方通常是 Dart 线程)
  asio::post(ctx_->io, [self, topic, payload] {
    self->publishOnHostThread(topic, payload);
  });
  return PLUGINXX_RESULT_OK;
}

int32_t
MusicxxHostManager::publishOnHostThread(const std::string &topic,
                                        const std::string &payloadJson) {
  const std::string fullTopic = qualifyEventTopic(topic);
  if (fullTopic.empty()) {
    return PLUGINXX_RESULT_ERROR_PERMISSION;
  }
  /// 事件计数与速率 (只统计不限制): 只有插件自定义主题才归属到插件,
  /// 官方 `musicxx.*` 主题 (插件框架/Dart 发布) 不计入任何插件的速率
  accountEventForTopic(fullTopic);
  const std::string payload =
      payloadJson.empty() ? std::string{"{}"} : payloadJson;
  ensureBroadcastChannel(fullTopic);
  std::string broadcastError;
  const int32_t rc =
      publishBroadcast(fullTopic, payload, std::string{}, &broadcastError);
  if (rc != PLUGINXX_RESULT_OK) {
    return PLUGINXX_RESULT_ERROR_STATE;
  }
  // 被主程序 watch 的频道: 推一次值变化 (变量来源靠它刷新)
  notifyBroadcastChanged(fullTopic, payload);
  // 插件界面内容里引用了这个值的: 通知内容运行时 (只重画 / 需要时重新生成)
  if (uiHost_) {
    notifyUiVariableChanged(fullTopic);
  }
  // 调试回传: 仅在调试开关打开时把这次发布告诉 Dart 侧
  // (默认关闭零开销)
  if ((flags_ & MUSICXX_EXTERN_PLUGIN_FLAG_DEBUG_OBSERVE_EVENTS) != 0) {
    Json debugEvent;
    debugEvent["topic"] = fullTopic;
    debugEvent["data"] = parseJsonSafe(payload);
    pushEvent("musicxx.event.published", "", debugEvent.dump());
  }
  return PLUGINXX_RESULT_OK;
}

void MusicxxHostManager::accountEventForTopic(const std::string &topic) {
  const std::string ownerId = naming::pluginIdOfTopic(topic);
  if (ownerId.empty()) {
    return; ///< 官方主题: 不计入任何插件
  }
  auto inst = resolveInstance(ownerId);
  if (!inst) {
    return; ///< 插件已卸载 (事件已经失效); 不统计
  }
  ++inst->eventsPublished;
  const int64_t now = steadyNowMs();
  if (inst->eventsWindowStartMs == 0) {
    inst->eventsWindowStartMs = now;
  }
  ++inst->eventsWindowCount;
  const int64_t elapsed = now - inst->eventsWindowStartMs;
  /// 速率窗口: 1 秒 (不足 1 秒不结算, 避免高频事件把显示刷成瞬时尖峰)
  if (elapsed >= 1000) {
    inst->eventsPerSec = inst->eventsWindowCount * 1000 / elapsed;
    inst->eventsWindowCount = 0;
    inst->eventsWindowStartMs = now;
  }
}

/* ==================== 观测 / 统计 ==================== */

int32_t MusicxxHostManager::debugInfo(std::string &outJson) {
  Json j;
  j["apiVersion"] = MUSICXX_EXTERN_PLUGIN_API_VERSION;
  j["version"] = MUSICXX_EXTERN_PLUGIN_VERSION;
  j["pluginAbiVersion"] = MUSICXX_EXTERN_PLUGIN_MIN_API_VERSION;
  j["platform"] = platform_;
  j["arch"] = hostArch();
  j["appVersion"] = appVersion_;
  j["language"] = language_;
  j["flags"] = flags_;
  // 调试模式与日志门槛：主程序读回去显示开关状态（运行时由 set_config 改）
  j["debug"] = debugMode();
  j["logLevel"] = logLevel_;
  j["userPluginDir"] = userPluginDir_;
  j["builtinPluginDir"] = builtinPluginDir_;
  j["dataDir"] = dataDir_;
  j["logDir"] = logDir_;
  j["running"] = running_.load();
  j["loadedCount"] = static_cast<int32_t>(loaded_.size());
  j["capabilityIds"] = static_cast<int32_t>(handlers_.size());
  {
    j["queue"] = {{"size", static_cast<int64_t>(events_.size())},
                  {"dropped", static_cast<int64_t>(events_.dropped())}};
  }
  // JS 运行时诊断 (是否可用/线程状态/每个 JS插件的注册与错误计数)
  {
    auto engine = jsEngine();
    j["js"] = engine ? parseJsonSafe(engine->statsJson())
                     : parseJsonSafe(R"({"available":false,"running":false})");
  }
  // 变量表诊断 (条数/能力分布/订阅数/未回执的读写请求)
  j["broadcasts"] = parseJsonSafe(broadcasts()->listJson());
  outJson = j.dump();
  return PLUGINXX_RESULT_OK;
}

int32_t MusicxxHostManager::statsJson(const std::string * /*scopeJson*/,
                                      std::string &outJson) {
  Json j;
  Json host;
  host["uptimeMs"] =
      running_.load() ? std::chrono::duration_cast<std::chrono::milliseconds>(
                            std::chrono::steady_clock::now() - startTime_)
                            .count()
                      : 0;
  if (statsEnabled_) {
    {
      host["queue"] = {{"size", static_cast<int64_t>(events_.size())},
                       {"dropped", static_cast<int64_t>(events_.dropped())}};
    }
    Json capabilities = Json::object();
    for (const auto &[capabilityId, handlers] : handlers_) {
      int64_t calls = 0;
      int64_t failures = 0;
      int64_t totalUs = 0;
      int64_t maxUs = 0;
      for (const auto &h : handlers) {
        calls += h.calls;
        failures += h.failures;
        totalUs += h.totalUs;
        maxUs = (std::max)(maxUs, h.maxUs);
      }
      capabilities[capabilityId] = {
          {"calls", calls},
          {"avgUs", calls > 0 ? totalUs / calls : 0},
          {"maxUs", maxUs},
          {"failures", failures},
      };
    }
    host["capabilities"] = capabilities;
  }
  /// 共享 JS 线程的排队情况 (队列深度/排队等待时长/定时器数;
  /// 插件框架不打断脚本, 只用这些数字在管理页提示"某个脚本正在占住 JS 线程")
  if (jsEngine_) {
    host["js"] = parseJsonSafe(jsEngine_->statsJson());
  }
  /// 插件形态（内置 native / js + 运行器插件登记的）：管理页与命令行据此显示
  /// "谁能跑哪种插件"，以及为什么某个 kind 现在跑不了
  host["kinds"] = parseJsonSafe(kindsJson());
  j["host"] = host;

  Json plugins = Json::array();
  for (const auto &[name, inst] : loaded_) {
    if (!inst) {
      continue;
    }
    Json p;
    p["id"] = pluginIdOf(inst->name);
    p["kind"] = inst->kind;
    p["phaseMs"] = {
        {"load", inst->phaseMs.load},       {"create", inst->phaseMs.create},
        {"start", inst->phaseMs.start},     {"stop", inst->phaseMs.stop},
        {"destroy", inst->phaseMs.destroy},
    };
    int32_t handlerCount = 0;
    for (const auto &[capabilityId, handlers] : handlers_) {
      for (const auto &h : handlers) {
        if (h.plugin == inst->name) {
          ++handlerCount;
        }
      }
    }
    p["registrations"] = {{"capabilities", handlerCount}};
    const int64_t uptimeMs =
        inst->loadedAtMs > 0 ? (steadyNowMs() - inst->loadedAtMs) : 0;
    const int64_t events = inst->eventsPublished.load();
    p["counters"] = {
        {"capabilityCalls", inst->capabilityCalls.load()},
        {"capabilityTimeouts", inst->capabilityTimeouts.load()},
        {"appCapabilityRequests", inst->appCapabilityRequests.load()},
        {"events", events},
        /// 事件速率: eventsPerSec = 最近一个完整窗口;
        /// eventsAvgPerSec = 加载以来平均
        {"eventsPerSec", inst->eventsPerSec},
        {"eventsAvgPerSec", uptimeMs > 0 ? events * 1000 / uptimeMs : 0},
        {"errors", inst->errors.load()},
    };
    /// JS插件: 用 JS 运行时的堆用量采样值 (native
    /// 插件无法精确统计, 只能由插件经 musicxx.stats 自报)
    int64_t jsHeap = -1;
    if (jsEngine_ && inst->kind == "js") {
      jsHeap = jsEngine_->jsHeapBytesOf(inst->name);
      if (jsHeap < 0) {
        jsHeap = 0;
      }
    }
    p["memory"] = {
        {"selfReportedBytes", inst->selfReportedBytes.load()},
        {"jsHeapBytes", jsHeap < 0 ? 0 : jsHeap},
        {"jsHeapSampled", jsHeap >= 0},
    };
    /// JS插件附带运行时段的明细 (能力/能力/订阅/定时器/脚本执行次数/堆用量/
    /// 异步裁决结算次数), 供管理页与排障直接读取
    if (jsEngine_ && inst->kind == "js") {
      p["js"] = parseJsonSafe(jsEngine_->instanceStatsJson(inst->name));
    }
    plugins.push_back(p);
  }
  j["plugins"] = plugins;
  outJson = j.dump();
  return PLUGINXX_RESULT_OK;
}

int32_t MusicxxHostManager::statsConfig(const std::string &cfgJson,
                                        std::string &err) {
  bool parseOk = false;
  Json cfg = parseJsonSafe(cfgJson, &parseOk);
  if (!parseOk || !cfg.is_object()) {
    err = "stats_config: a JSON object is required";
    return PLUGINXX_RESULT_ERROR_JSON;
  }
  if (cfg.contains("enable") && cfg["enable"].is_boolean()) {
    statsEnabled_ = cfg["enable"].get<bool>();
  }
  return PLUGINXX_RESULT_OK;
}

asio::any_io_executor MusicxxHostManager::hostExecutor() const {
  if (!ctx_) {
    return asio::any_io_executor{};
  }
  return ctx_->io.get_executor();
}

int32_t MusicxxHostManager::uiSnapshot(std::string &outJson) {
  // 声明式 UI 扩展: 返回全部插件的 UI 项 (按 type/order/seq 排序),
  // Dart 侧据此渲染主页入口 / 菜单项 / 设置页入口 / 附加信息块。
  outJson = uiItemsJson(std::string{});
  return PLUGINXX_RESULT_OK;
}

int32_t MusicxxHostManager::setConfig(const std::string &cfgJson,
                                      std::string &err) {
  bool parseOk = false;
  Json cfg = parseJsonSafe(cfgJson, &parseOk);
  if (!parseOk || !cfg.is_object()) {
    err = "set_config: a JSON object is required";
    return PLUGINXX_RESULT_ERROR_JSON;
  }
  auto readString = [&cfg](const char *key, std::string &dst) {
    if (cfg.contains(key) && cfg[key].is_string()) {
      dst = cfg[key].get<std::string>();
    }
  };
  readString("language", language_);
  readString("userPluginDir", userPluginDir_);
  readString("builtinPluginDir", builtinPluginDir_);
  // 界面能力段: 对象与 JSON 文本都接受 (非对象内容由 setUiCapabilities 忽略)
  if (cfg.contains("uiCapabilities")) {
    const Json &caps = cfg["uiCapabilities"];
    setUiCapabilities(
        caps.is_object()
            ? caps.dump()
            : (caps.is_string() ? caps.get<std::string>() : std::string{}));
  }
  if (cfg.contains("flags") && cfg["flags"].is_number_integer()) {
    flags_ = cfg["flags"].get<int32_t>();
  }
  // 调试模式：`debug` 是开关，`logLevel` 是具体门槛（0 trace .. 4 error）。
  // 只给 `debug` 时按 debug / info 两档换算；两个都给时以 `logLevel` 为准。
  bool logChanged = false;
  if (cfg.contains("debug") && cfg["debug"].is_boolean()) {
    const bool on = cfg["debug"].get<bool>();
    if (on != debugMode()) {
      debugMode_.store(on, std::memory_order_relaxed);
      logLevel_ = on ? 1 : 2;
      logChanged = true;
    }
  }
  if (cfg.contains("logLevel") && cfg["logLevel"].is_number_integer()) {
    const int32_t level = cfg["logLevel"].get<int32_t>();
    const int32_t clamped = level < 0 ? 0 : (level > 4 ? 4 : level);
    if (clamped != logLevel_) {
      logLevel_ = clamped;
      debugMode_.store(clamped <= 1, std::memory_order_relaxed);
      logChanged = true;
    }
  }
  if (logChanged) {
    applyLogLevels();
    XX_LOGI("[musicxx_ext] logging config changed: debug={} logLevel={}",
            debugMode(), logLevel_);
  }
  // JS 侧同步读框架信息: 配置变化后刷新缓存 (避免跨线程读管理器字段)
  refreshJsHostInfo();
  return PLUGINXX_RESULT_OK;
}

void MusicxxHostManager::applyLanguage(const std::string &lang) {
  language_ = lang;
  refreshJsHostInfo();
}

void MusicxxHostManager::logMessage(int32_t level, const std::string &message) {
  switch (level) {
  case 0:
    XX_LOGT("[musicxx_ext][dart] {}", message);
    break;
  case 1:
    XX_LOGD("[musicxx_ext][dart] {}", message);
    break;
  case 2:
    XX_LOGI("[musicxx_ext][dart] {}", message);
    break;
  case 3:
    XX_LOGW("[musicxx_ext][dart] {}", message);
    break;
  default:
    XX_LOGE("[musicxx_ext][dart] {}", message);
    break;
  }
}

/* ==================== `musicxx.net` 表 (网络能力) ==================== */

// 表体只有三个入口: 同步 `call` / 异步 `call_async` / `cancel`, 全部用
// "op + 参数 JSON → 结果 JSON" 的写法 —— 新增操作只加 op 名, 不动 C ABI。
// 实现与线程模型在 cxx_utilxx 的 `utilxx::NetHub` (自有网络线程):
// 这里只做 "宿主 + 实例 → 插件 id" 的解析与有界等待, 不做任何协议处理。

namespace {

std::string netViewToStr(const PluginxxStringView *view) {
  if (!view || !view->data) {
    return {};
  }
  return std::string{view->data, static_cast<size_t>(view->size)};
}

PluginxxOperatorHandle *PLUGINXX_CALL xxNetCall(
    const PluginxxHost *host, const PluginxxStringView *op,
    const PluginxxStringView *argsJson, int64_t *requestIdOut,
    PluginxxOperatorCallback cb, void *cbUd, PluginxxString *errorOut) {
  if (!op || !op->data) {
    pluginxx::detail::setErrorString(errorOut, "net.call: missing op");
    return nullptr;
  }
  auto call =
      pluginxx::enterPluginHost<MusicxxHostInstance, MusicxxHostManager>(host);
  if (!call.ok()) {
    pluginxx::detail::setErrorString(errorOut, "net.call: host is unavailable");
    return nullptr;
  }
  auto mgr = call.manager();
  auto inst = call.instance();
  const std::string pluginId = MusicxxHostManager::pluginIdOf(inst->name);
  const std::string opText = netViewToStr(op);
  const std::string argsText = netViewToStr(argsJson);

  // 网络服务自有线程: 这里只建立一次操作的收尾通道, 真正的工作交给 NetHub。
  // 完成回调可能来自网络线程, 由 OpCore 负责投回插件执行线程。
  std::shared_ptr<pluginxx::OpCore> core;
  try {
    core = pluginxx::OpCore::createDetached(mgr->runtime(),
                                            "musicxx.net." + opText);
    core->setCallback(cb, cbUd);
    core->accept();
  } catch (const std::exception &e) {
    pluginxx::detail::setErrorString(errorOut, e.what());
    return nullptr;
  }
  auto done = [core](utilxx::NetDoneStatus status, const std::string &payload) {
    PluginxxStringView view{};
    if (!payload.empty()) {
      view.data = payload.data();
      view.size = payload.size();
    }
    pluginxx::OpCore::onDoneCore(core.get(), static_cast<int32_t>(status),
                                 payload.empty() ? nullptr : &view);
  };
  std::string accepted;
  int64_t requestId = 0;
  const int32_t rc = mgr->netCallAsync(pluginId, opText, argsText,
                                       std::move(done), accepted, &requestId);
  if (rc != PLUGINXX_RESULT_OK) {
    core->reject();
    pluginxx::detail::setErrorString(
        errorOut, accepted.empty() ? "net.call: rejected" : accepted);
    return nullptr;
  }
  if (requestIdOut) {
    *requestIdOut = requestId;
  }
  return core->handle();
}

int32_t PLUGINXX_CALL xxNetCancel(const PluginxxHost *host, int64_t requestId,
                                  PluginxxString *outJson) {
  return pluginxx::guardVtableCall(PLUGINXX_RESULT_ERROR_INTERNAL, [&]() -> int32_t {
    auto call =
        pluginxx::enterPluginHost<MusicxxHostInstance, MusicxxHostManager>(
            host);
    if (!call.ok()) {
      return PLUGINXX_RESULT_ERROR_ARG;
    }
    auto mgr = call.manager();
    auto inst = call.instance();
    if (!mgr || !inst) {
      return PLUGINXX_RESULT_ERROR_ARG;
    }
    const std::string pluginId = MusicxxHostManager::pluginIdOf(inst->name);
    std::string result;
    const int32_t rc = mgr->netCancel(pluginId, requestId, result);
    if (rc != PLUGINXX_RESULT_OK) {
      return rc;
    }
    if (outJson) {
      pluginxx::hostMemorySetString(outJson, result);
    }
    return PLUGINXX_RESULT_OK;
  });
}

const PluginxxNetInterface g_interfaceNet = {
    /* version */ PLUGINXX_INTERFACE_NET_VERSION,
    /* struct_size */ sizeof(PluginxxNetInterface),
    /* call */ xxNetCall,
    /* cancel */ xxNetCancel,
};

} // namespace

const void *netInterfaceForQuery() { return &g_interfaceNet; }

} // namespace extern_plugin
} // namespace musicxx
