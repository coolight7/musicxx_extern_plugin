// 测试入口：整包用例跑之前先装一次 musicxx 的客户端块定义
//
// 应用启动时会装（`ExternPluginUiParse_c.ensureClientDefinition`），测试不跑应用启动流程，
// 所以在这里装一次；否则 `musicxx.*` 这些块与 `musicxx.` 前缀的变量名都认不出来
// （描述层库本身不认识它们，见 `lib/src/musicxx_ui_blocks.dart`）。
import 'dart:async';

import 'package:musicxx_extern_plugin/pluginxx_ui.dart';

Future<void> testExecutable(FutureOr<void> Function() testMain) async {
  installMusicxxUiBlocks();
  await testMain();
}
