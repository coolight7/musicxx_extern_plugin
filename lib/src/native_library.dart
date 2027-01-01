import 'dart:ffi';
import 'dart:io';

import 'bindings_generated.dart';
import 'version.dart';

/// 原生库定位/加载失败（诊断信息包含所有尝试过的路径）
class MusicxxPluginLibraryException implements Exception {
  MusicxxPluginLibraryException(
    this.message, {
    this.attempted = const <String>[],
    this.causes = const <String>[],
  });

  final String message;

  /// 依次尝试过的候选路径/库名
  final List<String> attempted;

  /// 每个候选的失败原因（与 [attempted] 一一对应）
  final List<String> causes;

  @override
  String toString() {
    final StringBuffer sb = StringBuffer(message);
    for (int i = 0; i < attempted.length; i++) {
      sb.write('\n  - ${attempted[i]}');
      if (i < causes.length && causes[i].isNotEmpty) {
        sb.write(' → ${causes[i]}');
      }
    }
    return sb.toString();
  }
}

/// Dart 与原生库的 C ABI 版本不匹配（两侧版本必须一致）
class MusicxxPluginApiVersionException implements Exception {
  MusicxxPluginApiVersionException(this.nativeVersion, this.expectedVersion);

  final int nativeVersion;
  final int expectedVersion;

  @override
  String toString() =>
      'musicxx_extern_plugin C ABI version mismatch: native=$nativeVersion, expected=$expectedVersion';
}

/// 已加载的原生插件框架库（`DynamicLibrary` + 生成的绑定）
class MusicxxPluginNativeLibrary {
  MusicxxPluginNativeLibrary._(this.library, this.bindings, this.path);

  final DynamicLibrary library;
  final MusicxxExternPluginBindings bindings;

  /// 实际加载到的路径/库名（诊断用）
  final String path;

  /// 库文件基名（按平台）
  static String get libraryFileName {
    if (Platform.isWindows) {
      return 'musicxx_extern_plugin.dll';
    }
    if (Platform.isMacOS || Platform.isIOS) {
      return 'libmusicxx_extern_plugin.dylib';
    }
    return 'libmusicxx_extern_plugin.so';
  }

  /// 插件框架库是否只能按"库名"加载（`packagedWithApp`：Android）
  ///
  /// Android 7 起动态链接器只允许应用从 APK 的原生库目录（以及系统目录）加载动态库，应用数据
  /// 目录里的 `.so` 会被 `is not accessible for the namespace "classloader-namespace"` 拒绝；
  /// 这类平台拿不到"能被系统接受的绝对路径"，因此只给库名，交给系统的应用命名空间解析。
  ///
  /// iOS 不在这里：它允许按应用包内的绝对路径加载（`<Runner.app>/Frameworks/...`，由主程序
  /// `ios/tool/embed_extern_plugin_dylib.sh` 复制进包），只是不允许加载包外的库，见
  /// [defaultCandidates]。
  static bool get packagedWithApp => Platform.isAndroid;

  /// 默认候选路径（按优先级）：
  ///
  /// **Android（库随应用包分发到 `lib/<abi>/`）**：环境变量
  /// `MUSICXX_EXTERN_PLUGIN_LIBRARY`（显式路径，便于调试）→ 库名（由系统在应用的原生库目录
  /// 解析）。桌面端那套 `.native/` 与"可执行文件旁"的候选在这里没有意义（Android 的
  /// `Platform.resolvedExecutable` 是 `/system/bin/app_process*`），只会给出误导性的失败原因。
  ///
  /// **iOS（库随 `.app` 分发到 `Frameworks/`）**：环境变量 → `<包目录>/.native/output/ios-*`
  /// （开发期产物；模拟器能看到开发机的文件系统，设备上看不到这些路径会自然跳过）→
  /// `<可执行文件目录>/../Frameworks/<库名>`（应用包内，正式分发时的位置）→ 库名。
  /// iOS 只允许加载应用包内、与主程序同签名身份的动态库，所以包内那条是正式路径。
  ///
  /// **桌面端**：
  /// 1. 环境变量 `MUSICXX_EXTERN_PLUGIN_LIBRARY`（显式路径，便于打包/调试）；
  /// 2. `<包目录>/.native/output/*/bin/<库名>`（本包构建脚本的稳定输出目录）；
  /// 3. `<包目录>/.native/build/*/musicxx-extern-plugin-install/bin/<库名>`（安装前缀）；
  /// 4. 可执行文件旁边与其 `lib/` 子目录（随主程序分发的插件框架库，见 `windows|linux/CMakeLists.txt`；
  ///    Linux 桌面应用的打包结果是 `<bundle>/musicxx` + `<bundle>/lib/*.so`，因此要一并覆盖）；
  /// 5. macOS 应用包的 `Contents/Frameworks/<库名>`（dylib 随 `.app` 分发时在这里，由主程序
  ///    `macos/Runner` 的 `musicxx-extern-plugin` 构建阶段复制进去）；
  /// 6. 纯库名（交给系统搜索路径，如随应用包分发时）。
  ///
  /// 说明：开发机的 `.native/` 产物排在"可执行文件旁边"之前，因为它每次构建都会刷新，
  /// 而随应用分发的那一份要等下一次 Flutter 构建才会更新（避免"改了原生代码却还是老行为"）。
  ///
  /// [packagedWithApp]、[executableDir] 与 [operatingSystem] 只用于测试注入：第一个不传时按
  /// 当前平台判断，第二个不传时用 `Platform.resolvedExecutable` 所在目录，第三个不传时用
  /// `Platform.operatingSystem`。
  static List<String> defaultCandidates({
    String? packageRoot,
    bool? packagedWithApp,
    String? executableDir,
    String? operatingSystem,
  }) {
    final String os = (operatingSystem ?? Platform.operatingSystem)
        .toLowerCase();
    final bool isIOS = os == 'ios';
    final String? env = Platform.environment['MUSICXX_EXTERN_PLUGIN_LIBRARY'];
    final List<String> candidates = <String>[
      if (env != null && env.isNotEmpty) env,
    ];
    if (packagedWithApp ?? MusicxxPluginNativeLibrary.packagedWithApp) {
      candidates.add(libraryFileName);
      return candidates;
    }
    final String root = packageRoot ?? Directory.current.path;
    // 同一台开发机上会同时存在多个平台的产物目录（例如 macOS 上编了 macOS 与 iOS 两份）:
    // 目录名前缀按当前平台过滤，否则"最新修改时间优先"会把别的平台的库挑出来
    // （在 macOS 上加载 iOS 产物会直接 dlopen 失败）。
    final String? outputPrefix =
        (os == 'windows' || os == 'linux' || os == 'macos' || isIOS)
        ? os
        : null;
    candidates.addAll(
      _globLibraryFiles(
        '$root/.native/output',
        libraryFileName,
        'bin',
        // iOS 的产物目录是 ios-<架构>（只构建设备，arm64）
        dirPrefix: outputPrefix,
      ),
    );
    candidates.addAll(
      _globLibraryFiles(
        '$root/.native/build',
        libraryFileName,
        'musicxx-extern-plugin-install/bin',
        dirPrefix: outputPrefix,
      ),
    );
    try {
      final String exeDir =
          executableDir ?? File(Platform.resolvedExecutable).parent.path;
      candidates.add('$exeDir/$libraryFileName');
      candidates.add('$exeDir/lib/$libraryFileName');
      if (isIOS) {
        // iOS 应用包：可执行文件就在 <Runner.app>/ 下，Frameworks 与它同级
        // （主程序 ios/tool/embed_extern_plugin_dylib.sh 复制到这里）
        candidates.add('$exeDir/Frameworks/$libraryFileName');
      } else if (os == 'macos') {
        // macOS 应用包：可执行文件在 Contents/MacOS 下，库在 Contents/Frameworks
        // （主程序 macos/Runner 的 musicxx-extern-plugin 构建阶段复制到这里）
        candidates.add('$exeDir/../Frameworks/$libraryFileName');
      }
    } catch (_) {
      // 某些平台上 `resolvedExecutable` 可能不可用：忽略这些候选即可
    }
    candidates.add(libraryFileName);
    return candidates;
  }

  /// 在 [base]/*/[suffix] 下查找库文件（一层通配，够用且无额外依赖）
  ///
  /// 排序（决定优先级）：Release 优先于 Debug，其次按文件修改时间从新到旧。
  /// 原因：同一台开发机上常有多个构建目录（release/debug），若按目录名字母序挑选会
  /// 拿到**过期**或不匹配配置的库（表现为"代码明明改过却还是老行为"，很难排查）。
  ///
  /// [dirPrefix] 只看名字以此开头的子目录（iOS 上用来把 macOS/其它平台的产物排除掉）。
  static List<String> _globLibraryFiles(
    String base,
    String fileName,
    String suffix, {
    String? dirPrefix,
  }) {
    final Directory dir = Directory(base);
    if (!dir.existsSync()) {
      return const <String>[];
    }
    final List<({String path, int score, int mtime})> found =
        <({String path, int score, int mtime})>[];
    try {
      for (final FileSystemEntity entity in dir.listSync()) {
        if (entity is! Directory) {
          continue;
        }
        final String name = entity.uri.pathSegments
            .where((String segment) => segment.isNotEmpty)
            .last
            .toLowerCase();
        if (dirPrefix != null && !name.startsWith(dirPrefix)) {
          continue;
        }
        final String candidate = '${entity.path}/$suffix/$fileName';
        final File file = File(candidate);
        if (!file.existsSync()) {
          continue;
        }
        final String lower = entity.path.toLowerCase();
        final int score = lower.contains('release')
            ? 0
            : (lower.contains('debug') ? 1 : 2);
        found.add((
          path: candidate,
          score: score,
          mtime: file.lastModifiedSync().millisecondsSinceEpoch,
        ));
      }
    } on FileSystemException {
      return const <String>[];
    }
    found.sort((
      ({String path, int score, int mtime}) a,
      ({String path, int score, int mtime}) b,
    ) {
      final int byScore = a.score.compareTo(b.score);
      return byScore != 0 ? byScore : b.mtime.compareTo(a.mtime);
    });
    return found
        .map((({String path, int score, int mtime}) e) => e.path)
        .toList(growable: false);
  }

  /// 加载原生库并校验 C ABI 版本
  ///
  /// - [path] 非空时只尝试该路径（不命中直接抛异常，不做静默回退）；
  /// - 未指定时按 [defaultCandidates] 顺序尝试；
  /// - 加载成功但版本不匹配时抛 [MusicxxPluginApiVersionException]（避免"能加载但行为错乱"）。
  static MusicxxPluginNativeLibrary open({
    String? path,
    int expectedApiVersion = MusicxxPluginVersion.apiVersion,
    String? packageRoot,
  }) {
    final List<String> candidates = path != null
        ? <String>[path]
        : defaultCandidates(packageRoot: packageRoot);
    final List<String> attempted = <String>[];
    final List<String> causes = <String>[];
    for (final String candidate in candidates) {
      attempted.add(candidate);
      try {
        _preloadAsanRuntime(candidate);
        final DynamicLibrary library = DynamicLibrary.open(candidate);
        final MusicxxExternPluginBindings bindings =
            MusicxxExternPluginBindings(library);
        final int nativeVersion = bindings.musicxx_extern_plugin_api_version();
        if (nativeVersion != expectedApiVersion) {
          throw MusicxxPluginApiVersionException(
            nativeVersion,
            expectedApiVersion,
          );
        }
        return MusicxxPluginNativeLibrary._(library, bindings, candidate);
      } on MusicxxPluginApiVersionException {
        rethrow;
      } catch (error) {
        causes.add(error.toString());
      }
    }
    throw MusicxxPluginLibraryException(
      'cannot load the musicxx_extern_plugin native library$hintForPlatform():',
      attempted: attempted,
      causes: causes,
    );
  }

  /// Windows 的调试版插件框架库带 AddressSanitizer（构建脚本 -Config Debug 默认开）
  ///
  /// 它依赖同目录的 `clang_rt.asan_dynamic-<架构>.dll`。系统只在应用目录与 PATH 里找
  /// 库的依赖，不会去库自己所在目录找，于是直接按路径加载会报“找不到指定的模块”（126）。
  /// 先把这份运行时按绝对路径载入本进程，之后系统按“已加载的模块”匹配依赖，库就能打开。
  ///
  /// 只认非调试版的运行时（`clang_rt.asan_dynamic-*`）：同目录里那份带 `_dbg_` 的
  /// 不能一起载入（两份 ASan 运行时在一个进程里会相互冲突）。打不开就跳过，让后面的
  /// 加载给出正常的错误信息。
  static final List<DynamicLibrary> _preloadedAsanRuntimes = <DynamicLibrary>[];
  static final Set<String> _preloadedAsanDirs = <String>{};

  static void _preloadAsanRuntime(String libraryPath) {
    if (!Platform.isWindows) {
      return;
    }
    try {
      final File file = File(libraryPath);
      final String dirPath = file.parent.path;
      if (!_preloadedAsanDirs.add(dirPath)) {
        return;
      }
      if (!file.parent.existsSync()) {
        return;
      }
      for (final FileSystemEntity entity in file.parent.listSync()) {
        final String name = entity.uri.pathSegments.last.toLowerCase();
        if (!name.startsWith('clang_rt.asan_dynamic-') ||
            !name.endsWith('.dll')) {
          continue;
        }
        try {
          _preloadedAsanRuntimes.add(DynamicLibrary.open(entity.path));
        } catch (_) {
          // 这份载入失败就跳过：后面加载插件框架库时的报错会把原因带出来
        }
      }
    } on FileSystemException {
      // 目录读不了就算了（远程/权限受限的目录），不影响后面的候选顺序
    }
  }

  /// 插件框架能力位图（`musicxx_extern_plugin_feature_bits`）
  ///
  /// 老插件框架库上没有这个符号（Dart 侧 `lookup` 会抛），因此这里捕获异常后返回 `null`，
  /// 让调用方给出"重新构建插件框架库"的明确提示，而不是在某个 FFI 调用处抛
  /// 一句难懂的 `undefined symbol`。
  int? get featureBits {
    try {
      return bindings.musicxx_extern_plugin_feature_bits();
    } catch (_) {
      return null;
    }
  }

  /// 加载失败时的下一步提示（按平台给出可执行的命令/原因说明）
  static String hintForPlatform() {
    if (Platform.isAndroid) {
      // Android 不允许从应用数据目录加载动态库，插件框架库必须随 APK 分发到 lib/<abi>/
      return '(Android needs the native library inside the APK: rebuild and reinstall — '
          'android/build.gradle builds the missing ABI automatically; you can also build it '
          'by hand with pwsh -NoProfile -File tools/build_native.ps1 -Android -Abi <abi>, or '
          'point MUSICXX_EXTERN_PLUGIN_LIBRARY at a path)';
    }
    if (Platform.isIOS) {
      // iOS 只允许加载应用包内、与主程序同签名身份的动态库，插件框架库必须随 .app 分发
      return '(iOS needs the native library inside the app bundle: flutter build ios builds it and '
          'copies it into Runner.app/Frameworks (ios/tool/embed_extern_plugin_dylib.sh); you can '
          'also run tools/build_native.sh --ios (device target only) or point '
          'MUSICXX_EXTERN_PLUGIN_LIBRARY at a path)';
    }
    if (Platform.isMacOS || Platform.isLinux) {
      return '(flutter build builds the native library and puts it into the app bundle (auto mode '
          'tools/build_native.sh --auto; on macOS the macos/Runner build phase copies it into '
          'Contents/Frameworks)); you can also run tools/build_native.sh by hand or point '
          'MUSICXX_EXTERN_PLUGIN_LIBRARY at a path)';
    }
    return '(flutter build builds the native library automatically (tools/build_native.ps1 -Auto); '
        'you can also run tools/build_native.ps1 by hand or point MUSICXX_EXTERN_PLUGIN_LIBRARY '
        'at a path)';
  }

  @override
  String toString() => 'MusicxxPluginNativeLibrary($path)';
}
