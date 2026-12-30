import 'dart:async';
import 'dart:collection';
import 'dart:convert';
import 'dart:ffi';
import 'dart:io';

import 'package:ffi/ffi.dart';

import 'app_capabilities.dart';
import 'bindings_generated.dart';
import 'broadcasts.dart';
import 'events.dart';
import 'capabilities.dart';
import 'manager.dart';
import 'native_library.dart';
import 'native_strings.dart';
import 'requests.dart';

/// 插件框架配置（对应 C ABI `MusicxxExternPluginHostConfig`）
class MusicxxPluginRuntimeConfig {
  const MusicxxPluginRuntimeConfig({
    required this.appVersion,
    required this.platform,
    this.language = 'zh-cn',
    this.userPluginDir = '',
    this.builtinPluginDir = '',
    this.dataDir = '',
    this.logDir = '',
    this.uiCapabilities = '',
    this.logLevel = 2,
    this.safeMode = false,
    this.enableNative = true,
    this.enableJs = true,
    this.observeEvents = false,
    this.eventQueueCapacity = 0,
  });

  /// 主程序版本（插件可读；用于 `min_app_version` 过滤的展示）
  final String appVersion;

  /// 平台标识（windows/linux/macos/android/ios/ohos）
  final String platform;

  /// 语言代码
  final String language;

  /// 用户插件目录（绝对路径）
  final String userPluginDir;

  /// 随包插件目录（绝对路径）
  final String builtinPluginDir;

  /// 插件私有数据根目录
  final String dataDir;

  /// 日志目录
  final String logDir;

  /// 客户端界面能力段（JSON 文本；界面描述层库生成）
  ///
  /// 插件框架原样转发：插件在 `musicxx.host.info().ui`（原生插件读 `musicxx.host` 表的 `get_info`）
  /// 里读到它，据此决定该给什么界面内容。空串 = 不发布这个字段。
  final String uiCapabilities;

  /// 日志门槛：0 trace .. 4 error
  ///
  /// `<= 1`（trace / debug）等于**打开调试模式**：插件框架会把框架与插件的日志门槛
  /// 降到 debug，插件写 `trace` / `debug` 才会产生日志；`>= 2` 时这些日志在源头丢弃。
  /// 主程序的调试开关就是不持久化的，每次启动按它给这个值（运行中改走
  /// `MusicxxPluginRuntime.setConfig({"debug": …})`）。
  final int logLevel;

  /// 安全模式：本次运行不加载任何外部插件（崩溃后自检用）
  final bool safeMode;

  /// 允许原生（DSO）插件
  final bool enableNative;

  /// 允许 JS 插件
  final bool enableJs;

  /// 是否向 Dart 回传调试事件（通知型能力的派发过程；默认关，零开销）
  final bool observeEvents;

  /// 事件队列容量（0 = 插件框架默认 16384）
  final int eventQueueCapacity;

  /// 组装 C ABI 的 flags 位
  int get flags {
    int value = 0;
    if (safeMode) {
      value |= _flagSafeMode;
    }
    if (!enableNative) {
      value |= _flagNoNative;
    }
    if (!enableJs) {
      value |= _flagNoJs;
    }
    if (observeEvents) {
      value |= _flagDebugObserveEvents;
    }
    return value;
  }
}

const int _flagSafeMode = 0x0001;
const int _flagNoNative = 0x0002;
const int _flagNoJs = 0x0004;
const int _flagDebugObserveEvents = 0x0008;

/// 插件框架结果码里 **Dart 侧会用到** 的几个
///
/// 完整码表不在这里抄：定义在 C 头 `pluginxx/api/result.h`（通用 / 广播 / 生命周期 / 内部）
/// 与 `utilxx/net_error.h`（网络段），码 → 名称用 `musicxx_extern_plugin_result_name()`。
/// 这里只放 Dart 自己会产生的那几个码，避免在各处写数字。
abstract final class MusicxxPluginResultCode_c {
  /// 找不到（能力没登记、频道不存在）；名称 `not_found`
  static const int notFound = -4;

  /// 框架内部错误（宿主异常、创建失败）；名称 `internal`
  static const int internal = -999;
}

/// 一次原生调用失败（承载插件框架返回的错误码与可读原因）
class MusicxxPluginApiException implements Exception {
  MusicxxPluginApiException(this.code, this.message, {this.operation = ''});

  /// 结果码（0 成功；其余见 C 头 `pluginxx/api/result.h`，名称查询用
  /// `musicxx_extern_plugin_result_name()`）
  final int code;
  final String message;
  final String operation;

  @override
  String toString() =>
      'musicxx_extern_plugin ${operation.isEmpty ? '' : '$operation '}'
      'failed (code=$code): $message';
}

/// 外部插件框架运行时
///
/// 生命周期：[init] → 用 [plugins]/[capabilities]/[state]/[actions] →
/// [dispose]。Dart 侧只做三件事：加载原生库、泵事件、把能力接到业务上。
///
/// **一次生命周期一个实例**：一个运行时 [dispose] 之后不能再 [init]（事件流、
/// 能力实现链、事件序号都已经收尾）。需要"停掉插件框架再启动"时必须用 [create]
/// 新建一个实例 —— 原生侧 `host_destroy` 之后允许再次 `host_create`，
/// 所以新建实例是安全的；主程序 `ExternPluginStore` 每次启动插件框架都新建一个。
///
/// 线程模型：插件框架内所有插件代码运行在**原生插件框架线程**上，Dart 线程只在
/// 同步 FFI 调用（能力派发、能力调用、状态推送）期间参与，且有等待上界。
class MusicxxPluginRuntime {
  MusicxxPluginRuntime._();

  /// 进程内共享的运行时（包内测试与单例场景用；与 [create] 等价，只是提前建好）
  ///
  /// 注意：它同样遵守"一次生命周期一个实例"，[dispose] 之后不能再次 [init]。
  static final MusicxxPluginRuntime instance = MusicxxPluginRuntime._();

  /// 新建一个运行时实例（每次启动插件框架用一个）
  ///
  /// 用途：插件框架需要停掉再启动时（配置变化、『拟声++』开关切换、用户点"重启插件框架"）
  /// 用新实例重新 [init]，避免复用一个已经 dispose 的运行时。
  static MusicxxPluginRuntime create() => MusicxxPluginRuntime._();

  MusicxxPluginNativeLibrary? _library;
  Pointer<MusicxxExternPluginHost> _host = nullptr;
  MusicxxPluginRuntimeConfig? _config;

  final StreamController<MusicxxPluginEvent> _events =
      StreamController<MusicxxPluginEvent>.broadcast();

  /// 最近若干条事件（调试页用；超过容量从头部丢掉，队列保证丢头部是 O(1)）
  final ListQueue<MusicxxPluginEvent> _eventLog =
      ListQueue<MusicxxPluginEvent>();
  static const int _eventLogLimit = 512;

  late final MusicxxPluginManager plugins = MusicxxPluginManager.internal(this);

  /// 能力派发（Dart 侧实现链 + 原生/JS 实现链）
  late final MusicxxPluginCapabilities capabilities =
      MusicxxPluginCapabilities.internal(this);
  late final MusicxxPluginAppCapabilities appCapabilities =
      MusicxxPluginAppCapabilities.internal(this);

  /// 广播：发布 / 读当前值 / 列频道
  late final MusicxxPluginBroadcasts broadcasts =
      MusicxxPluginBroadcasts.internal(this);

  /// 请求总线：一次提交换一条结果（事件 `musicxx.request.result`）
  late final MusicxxPluginRequests requests = MusicxxPluginRequests.internal(
    this,
  );

  /// 原生 → Dart 唤醒回调
  ///
  /// 说明：`NativeCallable.listener` 只支持 void 返回，而 C ABI 的回调签名是
  /// `int32_t (*)(void*)`。插件框架**忽略**该返回值（只用来触发一次轮询安排），
  /// 因此这里返回 void 是安全的；不要依赖它向原生回传信息。
  NativeCallable<Void Function(Pointer<Void>)>? _wakeCallable;
  Timer? _pollFallback;
  bool _pollScheduled = false;
  bool _running = false;
  bool _disposed = false;
  int _droppedEvents = 0;
  int? _lastSeq;

  /// 事件流（插件框架事件按序推送；未知类型同样转发，见 [MusicxxPluginEventType]）
  Stream<MusicxxPluginEvent> get events => _events.stream;

  /// 是否已启动（`host_start` 的结果回来了）
  bool get isRunning => _running;

  /// 是否已创建宿主（`host_create` 成功、还没 `host_destroy`）
  ///
  /// 提交式入口按它判能不能受理：`host.start` / `host.shutdown` 本身就要在
  /// "还没 running / 还在 running" 的时候发出去。
  bool get hasHost => _host != nullptr;

  /// 原生库是否已加载
  bool get isLoaded => _library != null;

  /// 最近若干条事件（调试页/排障用；容量固定，不参与派发）
  List<MusicxxPluginEvent> get recentEvents =>
      List<MusicxxPluginEvent>.unmodifiable(_eventLog);

  /// 插件框架丢事件计数（按事件序号间隙统计：队列满丢最旧事件时序号会留下缺口）
  int get droppedEvents => _droppedEvents;

  /// 原生库诊断信息（路径/库版本）
  String get libraryPath => _library?.path ?? '(not loaded)';

  /// 插件框架能力位图（老插件框架库上没有 `feature_bits` 这个符号时为空）
  int? get featureBits => _library?.featureBits;

  /// 插件框架库缺少的能力（Dart 侧已有这些 API、加载到的老库里还没有）
  ///
  /// 非空表示**加载到的插件框架库是旧构建的产物**：对应的 FFI 调用会以
  /// `undefined symbol` 失败。用 [featureHint] 给出可执行的下一步。
  List<String> get missingFeatures {
    final int? bits = featureBits;
    if (bits == null) {
      return const <String>['feature_bits (native library is too old)'];
    }
    final List<String> missing = <String>[];
    const List<(String, int)> known = <(String, int)>[
      ('capabilities', 0x1),
      ('state', 0x2),
      ('events', 0x4),
      ('ui', 0x8),
      ('broadcasts', 0x16),
    ];
    for (final (String name, int bit) in known) {
      if (bits & bit == 0) {
        missing.add(name);
      }
    }
    return missing;
  }

  /// 插件框架库过旧时的下一步提示（空串 = 能力齐全）
  String get featureHint {
    final List<String> missing = missingFeatures;
    if (missing.isEmpty) {
      return '';
    }
    return 'the native library is missing features: ${missing.join(', ')}; '
        'rebuild it (flutter build does it automatically, or run '
        'tools/build_native.ps1 on Windows / tools/build_native.sh on Linux/macOS)';
  }

  /// 初始化插件框架（幂等：重复调用直接返回）
  ///
  /// 步骤：加载原生库 → 校验 C ABI 版本 → `host_create` → 注册唤醒回调 → 启动事件泵
  /// → 提交 `host.start` 并等它的结果 → 启动 200 ms 定时轮询。
  Future<void> init({
    required MusicxxPluginRuntimeConfig config,
    String? libraryPath,
    String? packageRoot,
  }) async {
    if (_running) {
      return;
    }
    if (_disposed) {
      throw StateError(
        'MusicxxPluginRuntime is disposed; create a new instance before init',
      );
    }
    _library = MusicxxPluginNativeLibrary.open(
      path: libraryPath,
      packageRoot: packageRoot,
    );
    _config = config;
    final MusicxxExternPluginBindings bindings = _library!.bindings;

    final Pointer<MusicxxExternPluginHostConfig> cfg =
        malloc<MusicxxExternPluginHostConfig>();
    try {
      cfg.ref
        ..struct_size = sizeOf<MusicxxExternPluginHostConfig>()
        ..log_level = config.logLevel
        ..flags = config.flags
        ..event_queue_capacity = config.eventQueueCapacity;
      final MusicxxPluginArena arena = MusicxxPluginArena();
      try {
        cfg.ref
          ..app_version = arena.view(config.appVersion).ref
          ..platform = arena.view(config.platform).ref
          ..language = arena.view(config.language).ref
          ..user_plugin_dir = arena.view(config.userPluginDir).ref
          ..builtin_plugin_dir = arena.view(config.builtinPluginDir).ref
          ..data_dir = arena.view(config.dataDir).ref
          ..log_dir = arena.view(config.logDir).ref
          ..ui_capabilities = arena.view(config.uiCapabilities).ref;
        final Pointer<MusicxxExternPluginString> log = arena.outString();
        _host = bindings.musicxx_extern_plugin_host_create(cfg, log);
        if (_host == nullptr) {
          throw MusicxxPluginApiException(
            MusicxxPluginResultCode_c.internal,
            takeOutString(log, bindings),
            operation: 'host_create',
          );
        }
      } finally {
        arena.dispose();
      }
    } finally {
      malloc.free(cfg);
    }

    // 唤醒回调：原生事件入队时立即通知 Dart（失败则退回定时轮询）
    //
    // 注意 ABI 细节：C ABI 的唤醒回调返回 int32_t（插件框架忽略其值，只用来触发安排），
    // 而 `NativeCallable.listener` 只支持 void 返回，因此这里做一次函数指针类型转换。
    try {
      _wakeCallable = NativeCallable<Void Function(Pointer<Void>)>.listener(
        _onWake,
      );
      final int rc = bindings.musicxx_extern_plugin_set_wake_callback(
        _host,
        _wakeCallable!.nativeFunction
            .cast<NativeFunction<MusicxxExternPluginWakeFnFunction>>(),
        nullptr,
      );
      if (rc != 0) {
        _wakeCallable!.close();
        _wakeCallable = null;
      }
    } catch (_) {
      _wakeCallable?.close();
      _wakeCallable = null;
    }
    _pollFallback = Timer.periodic(const Duration(milliseconds: 200), (_) {
      // 唤醒回调可用时事件由原生侧主动推过来，这个定时器只是兜底：只有"有东西在等
      // 结果"（提交后等结果的请求、插件能力的回复）时才需要它；没有未决请求时不排帧、不做 FFI。
      // 唤醒回调没注册成功时必须每轮都取，否则事件永远拿不到。
      if (false == _shouldPollFallback()) {
        return;
      }
      pumpEvents();
    });
    // 先开事件泵：`host.start` 的结果要经事件回来
    pumpEvents();
    final MusicxxPluginRequestResult started = await requests.submit(
      'host.start',
      (
        MusicxxPluginArena arena,
        Pointer<Int64> outId,
        Pointer<MusicxxExternPluginString> log,
      ) => bindings.musicxx_extern_plugin_host_start(_host, outId, log),
    );
    if (!started.ok) {
      _pollFallback?.cancel();
      _pollFallback = null;
      _wakeCallable?.close();
      _wakeCallable = null;
      bindings.musicxx_extern_plugin_host_destroy(_host);
      _host = nullptr;
      throw MusicxxPluginApiException(
        started.error?.code ?? MusicxxPluginResultCode_c.internal,
        started.error?.message ?? 'host_start failed',
        operation: 'host_start',
      );
    }
    _running = true;
    // 首轮事件（host.ready 已在队列里）
    pumpEvents();
  }

  /// 停止插件框架并释放原生资源（幂等）
  ///
  /// 先等 `host.shutdown` 的结果（它要等框架线程与插件线程都停好），再释放句柄；
  /// 收尾后本实例**不能再次 [init]**（见类注释）：要重新启动请 `create()` 一个新实例。
  Future<void> dispose() async {
    if (_disposed) {
      return;
    }
    _disposed = true;
    final MusicxxPluginNativeLibrary? library = _library;
    if (library != null && _host != nullptr) {
      // 结果事件还在路上：先等它（有上限），再放句柄
      await requests.submit(
        'host.shutdown',
        (
          MusicxxPluginArena arena,
          Pointer<Int64> outId,
          Pointer<MusicxxExternPluginString> log,
        ) => library.bindings.musicxx_extern_plugin_host_shutdown(
          _host,
          outId,
          log,
        ),
        timeout: const Duration(seconds: 12),
      );
      // 结果的载荷不关心，剩下的请求由 shutdown 统一按 host_stopped 收尾
      requests.handleDisposed();
      pumpEvents();
      // 释放原生句柄（不需要 arena：没有字符串出参）
      library.bindings.musicxx_extern_plugin_host_destroy(_host);
      _host = nullptr;
    }
    _pollFallback?.cancel();
    _pollFallback = null;
    _running = false;
    _wakeCallable?.close();
    _wakeCallable = null;
    requests.handleDisposed();
    if (!_events.isClosed) {
      _events.close();
    }
    plugins.handleDisposed();
    capabilities.handleDisposed();
    appCapabilities.handleDisposed();
    broadcasts.dispose();
  }

  // ==================== 内部：绑定/插件框架访问 ====================

  MusicxxExternPluginBindings get bindings {
    final MusicxxPluginNativeLibrary? library = _library;
    if (library == null) {
      throw StateError('MusicxxPluginRuntime is not initialized');
    }
    return library.bindings;
  }

  Pointer<MusicxxExternPluginHost> get host {
    if (_host == nullptr) {
      throw StateError(
        'MusicxxPluginRuntime is not initialized or already disposed',
      );
    }
    return _host;
  }

  MusicxxPluginRuntimeConfig? get config => _config;

  /// 原生库自报的插件框架版本（`musicxx_extern_plugin_version`，无宿主也能读）
  ///
  /// 与 Dart 侧声明 `MusicxxPluginVersion.version` 应当一致：不一致说明加载到的插件框架库
  /// 不是这次构建的产物（或 Dart 包比库新）—— 主程序管理页把两个值都显示出来，一眼能看出。
  /// 库没加载、或库上没有这个符号时返回空串。
  String get libraryVersion {
    final MusicxxPluginNativeLibrary? library = _library;
    if (null == library) {
      return '';
    }
    final MusicxxPluginArena arena = MusicxxPluginArena();
    try {
      final Pointer<MusicxxExternPluginString> out = arena.outString();
      final int rc = library.bindings.musicxx_extern_plugin_version(out);
      return rc == 0 ? takeOutString(out, library.bindings) : '';
    } catch (_) {
      // 老库上没有这个符号（理论上不会）：按"读不到版本"处理，不影响启动
      return '';
    } finally {
      arena.dispose();
    }
  }

  /// 校验返回码；失败时读取 `log` 出参作为原因
  void _check(
    int rc,
    Pointer<MusicxxExternPluginString> log,
    String operation,
  ) {
    if (rc == 0) {
      return;
    }
    final String message = takeOutString(log, bindings);
    throw MusicxxPluginApiException(
      rc,
      message.isEmpty ? 'the plugin host gave no reason' : message,
      operation: operation,
    );
  }

  // ==================== 事件泵 ====================

  /// 原生线程 → Dart：只做"安排一次轮询"，不在回调里做耗时工作（否则会死锁）
  void _onWake(Pointer<Void> _) {
    _schedulePump();
  }

  void _schedulePump() {
    if (_pollScheduled || _disposed) {
      return;
    }
    _pollScheduled = true;
    scheduleMicrotask(() {
      _pollScheduled = false;
      pumpEvents();
    });
  }

  /// 现在有没有"等插件框架答复"的东西（提交后等结果的请求、应用能力的回复）
  ///
  /// 只有等结果时才需要兜底轮询：结果就是经事件回传的，没人等的时候事件会由唤醒
  /// 回调即时送达（或等下一次真正的调用再取）。
  bool get hasPendingWork =>
      requests.pendingCount > 0 || appCapabilities.pendingResponses > 0;

  /// 兜底轮询这一轮要不要跑（见 `init` 里对定时器的说明）
  ///
  /// 判据是"宿主在不在"而不是"启动完没有"：`host.start` / `host.shutdown` 的结果
  /// 也要经事件回来。
  bool _shouldPollFallback() {
    if (_host == nullptr) {
      return false;
    }
    if (null == _wakeCallable) {
      return true; // 没有唤醒回调：只能靠定时取
    }
    return hasPendingWork;
  }

  /// 批量取事件并分发（默认每次最多 200 条，避免长时间占用 UI 线程）
  ///
  /// 返回本次取出的事件条数；无事件时返回 0。
  int pumpEvents({int maxCount = 200, int maxRounds = 8}) {
    if (_host == nullptr) {
      return 0;
    }
    int total = 0;
    for (int round = 0; round < maxRounds; round++) {
      final List<MusicxxPluginEvent> batch = _takeBatch(maxCount);
      if (batch.isEmpty) {
        break;
      }
      total += batch.length;
      for (final MusicxxPluginEvent event in batch) {
        _dispatchEvent(event);
      }
      if (batch.length < maxCount) {
        break;
      }
    }
    return total;
  }

  List<MusicxxPluginEvent> _takeBatch(int maxCount) {
    final MusicxxPluginArena arena = MusicxxPluginArena();
    try {
      final Pointer<MusicxxExternPluginString> out = arena.outString();
      final Pointer<MusicxxExternPluginString> log = arena.outString();
      final int rc = bindings.musicxx_extern_plugin_poll_events(
        _host,
        maxCount,
        out,
        log,
      );
      if (rc == -5) {
        return const <MusicxxPluginEvent>[]; // 无事件：正常路径
      }
      if (rc != 0) {
        final String message = takeOutString(log, bindings);
        throw MusicxxPluginApiException(rc, message, operation: 'poll_events');
      }
      final String json = takeOutString(out, bindings);
      return decodeJsonArray(
        json,
      ).map(MusicxxPluginEvent.fromJson).toList(growable: false);
    } finally {
      arena.dispose();
    }
  }

  void _dispatchEvent(MusicxxPluginEvent event) {
    // 序号连续性：插件框架给每条入队事件取一个递增号，被队列丢掉的旧事件留下缺口，
    // 差出来的数量就是丢的事件数。多线程入队时序号与到达顺序可能不一致（大号先到），
    // 所以只统计“变大超过 1”的间隙，序号没变大就不动 _lastSeq。
    final int? lastSeq = _lastSeq;
    if (null != lastSeq && event.seq > lastSeq + 1) {
      _droppedEvents += event.seq - lastSeq - 1;
    }
    if (null == lastSeq || event.seq > lastSeq) {
      _lastSeq = event.seq;
    }

    _eventLog.add(event);
    while (_eventLog.length > _eventLogLimit) {
      _eventLog.removeFirst();
    }

    // 内部订阅者（插件框架维护的位图 / 请求结果）先处理，异常隔离后继续广播
    try {
      switch (event.type) {
        case MusicxxPluginEventType.requestResult:
          requests.handleResultEvent(event);
        case MusicxxPluginEventType.capabilityChanged:
          capabilities.handleCapabilityChangedEvent(event);
        case MusicxxPluginEventType.pluginLoaded:
        case MusicxxPluginEventType.pluginEnabled:
        case MusicxxPluginEventType.pluginDisabled:
        case MusicxxPluginEventType.pluginUnloaded:
        case MusicxxPluginEventType.pluginError:
          plugins.handleLifecycleEvent(event);
          capabilities.handlePluginLifecycleEvent(event);
        case MusicxxPluginEventType.appCapabilityRequest:
          appCapabilities.handleAppCapabilityRequest(event);
        case MusicxxPluginEventType.appCapabilityCancel:
          appCapabilities.handleAppCapabilityCancel(event);
        case MusicxxPluginEventType.hostError:
          // 溢出提示本身不计数：被丢的事件已经由上面的序号间隙计过，
          // 再按提示里的字段加一次就重复了
          break;
      }
    } catch (_) {
      // 内部处理失败不能影响事件广播与插件框架泵
    }

    if (!_events.isClosed) {
      _events.add(event);
    }
  }

  // ==================== 通用原生调用（供 manager/capabilities/state/actions 使用） ====================

  /// 读取 `log` 出参并在失败时抛异常的通用包装（供子对象复用）
  void checkOrThrow(
    int rc,
    Pointer<MusicxxExternPluginString> log,
    String operation,
  ) => _check(rc, log, operation);

  /// 写 Dart → 原生日志（统一写入磁盘/转发策略由原生侧配置）
  ///
  /// 回一条确认，不关心就 `.ignore()`。
  Future<void> log(int level, String message) async {
    if (_host == nullptr) {
      return;
    }
    await requests.submit(
      'log',
      (
        MusicxxPluginArena arena,
        Pointer<Int64> outId,
        Pointer<MusicxxExternPluginString> logOut,
      ) => bindings.musicxx_extern_plugin_log(
        _host,
        level,
        arena.view(message),
        outId,
        logOut,
      ),
    );
  }

  /// 调试信息（版本/平台/目录/加载计数；支持页复制用）
  Future<Map<String, Object?>> debugInfo() async {
    if (_host == nullptr) {
      return const <String, Object?>{};
    }
    final MusicxxPluginRequestResult result = await requests.submit(
      'debug.info',
      (
        MusicxxPluginArena arena,
        Pointer<Int64> outId,
        Pointer<MusicxxExternPluginString> log,
      ) => bindings.musicxx_extern_plugin_debug_info(_host, outId, log),
    );
    return result.dataObject;
  }

  /// 写一份配置（`op = host.config`）：只给要改的字段，其余保持不变
  ///
  /// 主程序用它热更新插件框架的开关，不需要重启框架：
  /// - `debug`：调试模式（true / false）；打开后框架与插件的 `debug` 日志才会产生；
  /// - `logLevel`：具体日志门槛（0 trace .. 4 error），与 `debug` 同时给时以它为准；
  /// - `language` / `uiCapabilities` / `flags` 等其余字段与 [MusicxxPluginRuntimeConfig] 同名。
  ///
  /// 返回一条确认；框架没启动时抛异常（调用方按“下次启动再生效”处理）。
  Future<void> setConfig(Map<String, Object?> config) async {
    if (_host == nullptr) {
      throw StateError('the plugin host is not created');
    }
    final String json = jsonEncode(config);
    final MusicxxPluginRequestResult result = await requests.submit(
      'host.config',
      (
        MusicxxPluginArena arena,
        Pointer<Int64> outId,
        Pointer<MusicxxExternPluginString> log,
      ) => bindings.musicxx_extern_plugin_set_config(
        _host,
        arena.view(json),
        outId,
        log,
      ),
    );
    if (!result.ok) {
      throw MusicxxPluginApiException(
        result.error?.code ?? MusicxxPluginResultCode_c.internal,
        result.error?.message ?? 'host_config failed',
        operation: 'host_config',
      );
    }
  }

  /// 插件框架当前的调试模式与日志门槛（从 `debug.info` 读；框架没跑时为空）
  ///
  /// 主程序把开关状态读回去展示，不自己记一份“发出去的值”：框架重启后会回到默认。
  Future<Map<String, Object?>> loggingInfo() async {
    final Map<String, Object?> info = await debugInfo();
    if (info.isEmpty) {
      return const <String, Object?>{};
    }
    return <String, Object?>{
      'debug': info['debug'] == true,
      'logLevel': info['logLevel'] is num
          ? (info['logLevel'] as num).toInt()
          : null,
    };
  }

  /// 解析平台标识（与插件框架 `platform` 字段取值一致）
  static String get currentPlatform {
    if (Platform.isWindows) {
      return 'windows';
    }
    if (Platform.isMacOS) {
      return 'macos';
    }
    if (Platform.isLinux) {
      return 'linux';
    }
    if (Platform.isAndroid) {
      return 'android';
    }
    if (Platform.isIOS) {
      return 'ios';
    }
    if (Platform.isFuchsia) {
      return 'fuchsia';
    }
    return Platform.operatingSystem;
  }
}
