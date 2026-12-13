// 界面变量与广播声明一致：全局变量就是它自己那条频道
//
// 这一组用例守住三件事：
// - 每个全局变量都有广播声明（`capabilities.def.json` 的 27 条之外由生成器从
//   `ui_variables.def.json` 补进来），不会出现"变量能写、频道不存在"；
// - 声明是 `cache: latest` + 订阅即推 + 不合并（界面读值要拿到当前值）；
// - 作用域变量不是广播（值由主程序按槽位填）。

import 'package:flutter_test/flutter_test.dart';
import 'package:musicxx_extern_plugin/musicxx_extern_plugin.dart';

void main() {
  test('每个全局变量都有 cache: latest 的广播声明', () {
    final List<String> missing = <String>[];
    int channelBacked = 0;
    for (final MusicxxUiVariableSpec_c spec in kMusicxxUiVariables) {
      if (spec.isScope) {
        continue;
      }
      final MusicxxBroadcastDecl? decl = MusicxxCapabilityCatalogue.broadcastOf(
        spec.id,
      );
      // 与能力同名的变量不占频道（派发入口会把这种 id 当广播拒绝调用），
      // 它的值由主程序当场算
      if (null != MusicxxCapabilityCatalogue.capabilityOf(spec.id)) {
        expect(decl, isNull, reason: spec.id);
        continue;
      }
      if (null == decl) {
        missing.add(spec.id);
        continue;
      }
      channelBacked += 1;
      expect(decl.cache, 'latest', reason: spec.id);
      expect(decl.pushOnSubscribe, isTrue, reason: spec.id);
      expect(decl.coalesce, isFalse, reason: spec.id);
    }
    expect(missing, isEmpty, reason: '这些变量没有广播声明');
    // 大多数全局变量是频道：只剩与能力同名的几个走当场计算
    expect(channelBacked, greaterThan(30));
  });

  test('作用域变量不占广播频道', () {
    for (final MusicxxUiVariableSpec_c spec in kMusicxxUiVariables) {
      if (!spec.isScope) {
        continue;
      }
      expect(
        MusicxxCapabilityCatalogue.broadcastOf(spec.id),
        isNull,
        reason: spec.id,
      );
    }
  });

  test('广播声明表：id 唯一，推值只在 latest 上', () {
    final Set<String> ids = <String>{};
    for (final MusicxxBroadcastDecl decl in MusicxxCapabilityCatalogue.broadcasts) {
      expect(ids.add(decl.id), isTrue, reason: '重复的频道 ${decl.id}');
      if (decl.pushOnSubscribe) {
        expect(decl.cache, 'latest', reason: decl.id);
      }
    }
  });

  test('变量 id 常量与定义文件一致', () {
    expect(MusicxxUiVariableId_c.songName, 'musicxx.song.name');
    expect(MusicxxUiVariableId_c.playerPositionMs, 'musicxx.player.positionMs');
    expect(MusicxxUiVariableId_c.envWindowWidth, 'musicxx.env.windowWidth');
    expect(MusicxxUiVariableId_c.appForeground, 'musicxx.app.foreground');
    // 常量是对照表，不是第二份取值：每个常量都能在变量表里找到
    for (final String id in <String>[
      MusicxxUiVariableId_c.songName,
      MusicxxUiVariableId_c.themeNight,
      MusicxxUiVariableId_c.spectrumLevel,
    ]) {
      expect(musicxxUiVariableOf(id), isNotNull, reason: id);
    }
  });

  test('全局变量的广播声明与变量表同源', () {
    final List<MusicxxUiVariableBroadcast_c> broadcasts =
        kMusicxxUiVariableBroadcasts;
    expect(
      broadcasts.length,
      kMusicxxUiVariables.where((MusicxxUiVariableSpec_c s) => s.isGlobal).length,
    );
    for (final MusicxxUiVariableBroadcast_c item in broadcasts) {
      final MusicxxUiVariableSpec_c? spec = musicxxUiVariableOf(item.id);
      expect(spec, isNotNull, reason: item.id);
      expect(item.cache, spec!.cache, reason: item.id);
      expect(item.coalesce, spec.coalesce, reason: item.id);
      expect(item.pushOnSubscribe, spec.cache == 'latest', reason: item.id);
    }
  });
}
