/// Dart 侧自检脚本（纯 Dart VM，不依赖 Flutter；用于定位 FFI 卡住的位置）
///
/// 用法：
/// ```
/// dart run tools/self_check.dart [<原生库路径>]
/// ```
/// 与 `test/host_test.dart` 走同一套流程，但每一步都打印进度，便于排查
/// "某个 FFI 调用不返回"这类问题（此时 Dart isolate 被阻塞，测试框架的计时器也不会触发）。
///
/// 注意：插件框架的启动/装载/卸载/停止都是异步的（`Future`），每一步都要 await；
/// 中途失败也要在 finally 里 dispose，否则宿主没 destroy 干净，进程退出时会在原生侧崩。
library;

import 'dart:io';

import 'package:musicxx_extern_plugin/musicxx_extern_plugin.dart';

void step(String message) {
  stdout.writeln('[self-check] $message');
}

Future<void> main(List<String> args) async {
  final String? library = args.isNotEmpty ? args.first : _detectLibrary();
  if (library == null) {
    stderr.writeln(
      '未找到原生库；先运行 pwsh tools/build_native.ps1（或让 flutter build 自动构建）',
    );
    exitCode = 2;
    return;
  }
  final String pluginRoot = '${File(library).parent.parent.path}/plugins';
  step('库: $library');
  step('插件目录: $pluginRoot (存在=${Directory(pluginRoot).existsSync()})');

  final MusicxxPluginRuntime runtime = MusicxxPluginRuntime.instance;
  try {
    step('1 init…');
    await runtime.init(
      config: MusicxxPluginRuntimeConfig(
        appVersion: '0.0.0-selfcheck',
        platform: MusicxxPluginRuntime.currentPlatform,
        language: 'zh-cn',
        userPluginDir: pluginRoot,
        observeEvents: true,
      ),
      libraryPath: library,
    );
    step('1 init 完成 (running=${runtime.isRunning})');

    step('2 pumpEvents…');
    final int pumped = runtime.pumpEvents();
    step('2 pumpEvents 完成: $pumped 条; recent=${runtime.recentEvents.length}');
    for (final MusicxxPluginEvent event in runtime.recentEvents) {
      step('    事件: ${event.type} ${event.plugin}');
    }

    step('3 scan…');
    final List<MusicxxPluginInfo> found = await runtime.plugins.scan();
    step(
      '3 scan 完成: ${found.length} 项 ${found.map((MusicxxPluginInfo e) => '${e.id}/${e.statusText}').toList()}',
    );

    step('4 load…');
    await runtime.plugins.load('example_native');
    step('4 load 完成: loaded=${runtime.plugins.findLoaded('example_native')}');

    step('5 能力处理器…');
    final int handlerCount =
        (await runtime.capabilities.refreshNativeHandlers(
          MusicxxCapabilityId.playerBeforePlaySong,
        ))?.length ??
        0;
    step('5 能力处理器完成: $handlerCount');

    step('6 snapshot publish…');
    runtime.broadcasts.publish(MusicxxBroadcastId.stateSong, <String, Object?>{
      'sid': 's-selfcheck',
      'name': '自检歌曲',
    });
    step('6 snapshot publish 完成');

    step('7 plugin_call…');
    final Object? probe = await runtime.plugins.call(
      'example_native',
      'plugin.example_native.probe',
      const <String, Object?>{},
    );
    step('7 plugin_call 完成: $probe');

    step('8 decide…');
    final Map<String, Object?>? verdict = await runtime.capabilities.dispatch(
      MusicxxCapabilityId.playerBeforePlaySong,
      <String, Object?>{
        'sid': 's-ad',
        'song': <String, Object?>{'name': '广告插曲 - 测试'},
      },
    );
    step('8 decide 完成: $verdict');

    step('9 disable/enable…');
    await runtime.plugins.disable('example_native');
    final int afterDisable =
        (await runtime.capabilities.refreshNativeHandlers(
          MusicxxCapabilityId.playerBeforePlaySong,
        ))?.length ??
        0;
    step('9.1 disable 完成 (count=$afterDisable)');
    await runtime.plugins.enable('example_native');
    final int afterEnable =
        (await runtime.capabilities.refreshNativeHandlers(
          MusicxxCapabilityId.playerBeforePlaySong,
        ))?.length ??
        0;
    step('9.2 enable 完成 (count=$afterEnable)');

    step('10 unload…');
    await runtime.plugins.unload('example_native');
    step('10 unload 完成');

    step('11 stats…');
    final Map<String, Object?> stats = await runtime.plugins.stats();
    step('11 stats 完成: host=${stats['host'] is Map ? 'ok' : '-'}');
  } finally {
    // 出错也要走到这里：宿主没 destroy 干净时，进程退出会在原生侧崩
    step('12 dispose…');
    await runtime.dispose();
    step('12 dispose 完成');
  }
}

String? _detectLibrary() {
  for (final String candidate
      in MusicxxPluginNativeLibrary.defaultCandidates()) {
    if (File(candidate).existsSync()) {
      return candidate;
    }
  }
  return null;
}
