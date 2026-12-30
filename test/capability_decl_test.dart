/// 能力声明的固定承诺：等用户操作 / 联网长任务的能力不带声明超时
///
/// 为什么要有这个用例：声明表的 `timeoutMs` 会与调用方给的超时取最小正数（原生插件与
/// JS 插件两条路同一套规则）。`musicxx.ui.dialog` 这类「等用户点」的能力如果带上
/// 5000 ms，用户还在看弹窗，调用已经按超时被取消了；`musicxx.net.fetch/download`
/// 超过 5 秒的下载也会被同一条规则掐断。
///
/// 运行：`flutter test test/capability_decl_test.dart`
library;

import 'package:flutter_test/flutter_test.dart';
import 'package:musicxx_extern_plugin/musicxx_extern_plugin.dart';

void main() {
  MusicxxCapabilityDecl declOf(String id) =>
      MusicxxCapabilityCatalogue.capabilities.firstWhere(
        (MusicxxCapabilityDecl decl) => decl.id == id,
        orElse: () => throw StateError('声明表里没有 $id'),
      );

  test('等用户操作与联网长任务不设声明超时（0 = 不限制）', () {
    const List<String> openEnded = <String>[
      MusicxxCapabilityId.uiDialog,
      MusicxxCapabilityId.uiOverlayShow,
      MusicxxCapabilityId.uiDrivePickSongs,
      MusicxxCapabilityId.uiDrivePickDir,
      MusicxxCapabilityId.uiDriveBrowse,
      MusicxxCapabilityId.netFetch,
      MusicxxCapabilityId.netDownload,
    ];
    for (final String id in openEnded) {
      expect(declOf(id).timeoutMs, 0, reason: '$id 不能带声明超时');
    }
  });

  test('普通能力仍带声明上限（取最小正数的规则没有整体失效）', () {
    expect(declOf(MusicxxCapabilityId.playerPlay).timeoutMs, greaterThan(0));
    expect(declOf(MusicxxCapabilityId.playerSeek).timeoutMs, 500);
  });
}
