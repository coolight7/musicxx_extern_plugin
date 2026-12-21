// 本文件由 tools/gen_contract.dart 生成，请勿手工修改。
// 定义来源：tools/ui_variables.def.json
// 界面 JSON 里可以绑定 / 插值的变量（主程序的与槽位作用域内的）。

/// 变量的取值类型（只用于文档与自省，运行期按实际值处理）
enum MusicxxUiVariableType { string, number, bool, json }

/// 一个变量的元信息
class MusicxxUiVariableSpec_c {
  const MusicxxUiVariableSpec_c({
    required this.id,
    required this.type,
    required this.depict,
    this.slots = const <String>[],
    this.cache = 'latest',
    this.coalesce = false,
  });

  /// 变量 id（`musicxx.*` 或 `scope:musicxx.*`）
  final String id;
  final MusicxxUiVariableType type;
  /// 中文说明
  final String depict;
  /// 作用域变量只在这些槽位可用；空 = 任何槽位
  final List<String> slots;

  /// 全局变量都来自一条广播频道：`latest` = 订阅即拿到当前值（作用域变量不用这个字段）
  final String cache;

  /// 同值发布是否合并（全局变量是单个值，不合并）
  final bool coalesce;

  bool get isScope => id.startsWith(kMusicxxUiVariableScopePrefix);

  /// 全局变量：值来源是它自己那条广播频道
  bool get isGlobal => !isScope;

  /// 订阅即推当前值（由 `cache` 派生：`latest` 即推，`none` 不推）
  bool get pushOnSubscribe => cache == 'latest';

  @override
  String toString() => 'MusicxxUiVariableSpec_c($id)';
}

/// 作用域变量的前缀
const String kMusicxxUiVariableScopePrefix = 'scope:';

/// 全部变量（顺序与定义文件一致）
const List<MusicxxUiVariableSpec_c> kMusicxxUiVariables = <MusicxxUiVariableSpec_c>[
  MusicxxUiVariableSpec_c(
    id: 'musicxx.app.foreground',
    type: MusicxxUiVariableType.bool,
    depict: '应用是否在前台',
    cache: 'latest',
    coalesce: false,
    slots: <String>[],
  ),
  MusicxxUiVariableSpec_c(
    id: 'musicxx.app.lifecycle',
    type: MusicxxUiVariableType.string,
    depict: '前台 / 后台（foreground / background，订阅即拿当前值）',
    cache: 'latest',
    coalesce: false,
    slots: <String>[],
  ),
  MusicxxUiVariableSpec_c(
    id: 'musicxx.app.version',
    type: MusicxxUiVariableType.string,
    depict: '应用版本号',
    cache: 'latest',
    coalesce: false,
    slots: <String>[],
  ),
  MusicxxUiVariableSpec_c(
    id: 'musicxx.app.lang',
    type: MusicxxUiVariableType.string,
    depict: '界面语言（zh_Hans / en_US …）',
    cache: 'latest',
    coalesce: false,
    slots: <String>[],
  ),
  MusicxxUiVariableSpec_c(
    id: 'musicxx.app.platform',
    type: MusicxxUiVariableType.string,
    depict: '运行平台（windows / android / ios / linux / macos）',
    cache: 'latest',
    coalesce: false,
    slots: <String>[],
  ),
  MusicxxUiVariableSpec_c(
    id: 'musicxx.theme.night',
    type: MusicxxUiVariableType.bool,
    depict: '是否夜间主题',
    cache: 'latest',
    coalesce: false,
    slots: <String>[],
  ),
  MusicxxUiVariableSpec_c(
    id: 'musicxx.theme.mode',
    type: MusicxxUiVariableType.string,
    depict: '主题模式（跟随系统 / 亮 / 暗）',
    cache: 'latest',
    coalesce: false,
    slots: <String>[],
  ),
  MusicxxUiVariableSpec_c(
    id: 'musicxx.theme.current',
    type: MusicxxUiVariableType.string,
    depict: '当前主题名',
    cache: 'latest',
    coalesce: false,
    slots: <String>[],
  ),
  MusicxxUiVariableSpec_c(
    id: 'musicxx.ui.animatedLevel',
    type: MusicxxUiVariableType.string,
    depict: '界面动画等级',
    cache: 'latest',
    coalesce: false,
    slots: <String>[],
  ),
  MusicxxUiVariableSpec_c(
    id: 'musicxx.ui.particleAnimate',
    type: MusicxxUiVariableType.bool,
    depict: '粒子动画是否打开',
    cache: 'latest',
    coalesce: false,
    slots: <String>[],
  ),
  MusicxxUiVariableSpec_c(
    id: 'musicxx.ui.songIconRotate',
    type: MusicxxUiVariableType.bool,
    depict: '歌曲图是否旋转',
    cache: 'latest',
    coalesce: false,
    slots: <String>[],
  ),
  MusicxxUiVariableSpec_c(
    id: 'musicxx.ui.songIconWave',
    type: MusicxxUiVariableType.bool,
    depict: '歌曲图是否随音频起伏',
    cache: 'latest',
    coalesce: false,
    slots: <String>[],
  ),
  MusicxxUiVariableSpec_c(
    id: 'musicxx.ui.indexBarVisible',
    type: MusicxxUiVariableType.bool,
    depict: '全局列表右侧的索引栏是否显示',
    cache: 'latest',
    coalesce: false,
    slots: <String>[],
  ),
  MusicxxUiVariableSpec_c(
    id: 'musicxx.ui.fontFamily',
    type: MusicxxUiVariableType.string,
    depict: '界面字体',
    cache: 'latest',
    coalesce: false,
    slots: <String>[],
  ),
  MusicxxUiVariableSpec_c(
    id: 'musicxx.player.state',
    type: MusicxxUiVariableType.string,
    depict: '播放状态（idle / playing / paused / completed …）',
    cache: 'latest',
    coalesce: false,
    slots: <String>[],
  ),
  MusicxxUiVariableSpec_c(
    id: 'musicxx.player.playing',
    type: MusicxxUiVariableType.bool,
    depict: '现在是否在播放',
    cache: 'latest',
    coalesce: false,
    slots: <String>[],
  ),
  MusicxxUiVariableSpec_c(
    id: 'musicxx.player.positionMs',
    type: MusicxxUiVariableType.number,
    depict: '当前播放位置（毫秒）',
    cache: 'latest',
    coalesce: false,
    slots: <String>[],
  ),
  MusicxxUiVariableSpec_c(
    id: 'musicxx.player.durationMs',
    type: MusicxxUiVariableType.number,
    depict: '当前歌曲总时长（毫秒）',
    cache: 'latest',
    coalesce: false,
    slots: <String>[],
  ),
  MusicxxUiVariableSpec_c(
    id: 'musicxx.player.volume',
    type: MusicxxUiVariableType.number,
    depict: '音量（0~100）',
    cache: 'latest',
    coalesce: false,
    slots: <String>[],
  ),
  MusicxxUiVariableSpec_c(
    id: 'musicxx.player.speed',
    type: MusicxxUiVariableType.number,
    depict: '播放速度',
    cache: 'latest',
    coalesce: false,
    slots: <String>[],
  ),
  MusicxxUiVariableSpec_c(
    id: 'musicxx.player.pitch',
    type: MusicxxUiVariableType.number,
    depict: '音调',
    cache: 'latest',
    coalesce: false,
    slots: <String>[],
  ),
  MusicxxUiVariableSpec_c(
    id: 'musicxx.song.hasSong',
    type: MusicxxUiVariableType.bool,
    depict: '有没有当前歌曲',
    cache: 'latest',
    coalesce: false,
    slots: <String>[],
  ),
  MusicxxUiVariableSpec_c(
    id: 'musicxx.song.sid',
    type: MusicxxUiVariableType.number,
    depict: '当前歌曲的会话 id（每次切歌都会变）',
    cache: 'latest',
    coalesce: false,
    slots: <String>[],
  ),
  MusicxxUiVariableSpec_c(
    id: 'musicxx.song.name',
    type: MusicxxUiVariableType.string,
    depict: '当前歌曲名',
    cache: 'latest',
    coalesce: false,
    slots: <String>[],
  ),
  MusicxxUiVariableSpec_c(
    id: 'musicxx.song.artist',
    type: MusicxxUiVariableType.string,
    depict: '当前歌曲歌手',
    cache: 'latest',
    coalesce: false,
    slots: <String>[],
  ),
  MusicxxUiVariableSpec_c(
    id: 'musicxx.song.album',
    type: MusicxxUiVariableType.string,
    depict: '当前歌曲专辑',
    cache: 'latest',
    coalesce: false,
    slots: <String>[],
  ),
  MusicxxUiVariableSpec_c(
    id: 'musicxx.song.subtitle',
    type: MusicxxUiVariableType.string,
    depict: '当前歌曲副标题',
    cache: 'latest',
    coalesce: false,
    slots: <String>[],
  ),
  MusicxxUiVariableSpec_c(
    id: 'musicxx.song.durationMs',
    type: MusicxxUiVariableType.number,
    depict: '当前歌曲时长（毫秒）',
    cache: 'latest',
    coalesce: false,
    slots: <String>[],
  ),
  MusicxxUiVariableSpec_c(
    id: 'musicxx.song.srcKey',
    type: MusicxxUiVariableType.string,
    depict: '当前歌曲的音源身份',
    cache: 'latest',
    coalesce: false,
    slots: <String>[],
  ),
  MusicxxUiVariableSpec_c(
    id: 'musicxx.song.favorite',
    type: MusicxxUiVariableType.bool,
    depict: '当前歌曲是否已收藏',
    cache: 'latest',
    coalesce: false,
    slots: <String>[],
  ),
  MusicxxUiVariableSpec_c(
    id: 'musicxx.song.hasCover',
    type: MusicxxUiVariableType.bool,
    depict: '当前歌曲有没有封面',
    cache: 'latest',
    coalesce: false,
    slots: <String>[],
  ),
  MusicxxUiVariableSpec_c(
    id: 'musicxx.playlist.length',
    type: MusicxxUiVariableType.number,
    depict: '当前播放队列的长度',
    cache: 'latest',
    coalesce: false,
    slots: <String>[],
  ),
  MusicxxUiVariableSpec_c(
    id: 'musicxx.playlist.index',
    type: MusicxxUiVariableType.number,
    depict: '当前歌曲在播放队列里的位置（从 0 起）',
    cache: 'latest',
    coalesce: false,
    slots: <String>[],
  ),
  MusicxxUiVariableSpec_c(
    id: 'musicxx.playlist.loopMode',
    type: MusicxxUiVariableType.string,
    depict: '循环模式',
    cache: 'latest',
    coalesce: false,
    slots: <String>[],
  ),
  MusicxxUiVariableSpec_c(
    id: 'musicxx.playlist.autoPlayMode',
    type: MusicxxUiVariableType.string,
    depict: '自动播放策略',
    cache: 'latest',
    coalesce: false,
    slots: <String>[],
  ),
  MusicxxUiVariableSpec_c(
    id: 'musicxx.lyric.hasLyric',
    type: MusicxxUiVariableType.bool,
    depict: '当前歌曲有没有歌词',
    cache: 'latest',
    coalesce: false,
    slots: <String>[],
  ),
  MusicxxUiVariableSpec_c(
    id: 'musicxx.lyric.offsetMs',
    type: MusicxxUiVariableType.number,
    depict: '歌词偏移（毫秒）',
    cache: 'latest',
    coalesce: false,
    slots: <String>[],
  ),
  MusicxxUiVariableSpec_c(
    id: 'musicxx.lyric.line',
    type: MusicxxUiVariableType.number,
    depict: '当前高亮的歌词行下标（没有歌词时为 -1）',
    cache: 'latest',
    coalesce: false,
    slots: <String>[],
  ),
  MusicxxUiVariableSpec_c(
    id: 'musicxx.env.windowWidth',
    type: MusicxxUiVariableType.number,
    depict: '窗口逻辑宽度',
    cache: 'latest',
    coalesce: false,
    slots: <String>[],
  ),
  MusicxxUiVariableSpec_c(
    id: 'musicxx.env.windowHeight',
    type: MusicxxUiVariableType.number,
    depict: '窗口逻辑高度',
    cache: 'latest',
    coalesce: false,
    slots: <String>[],
  ),
  MusicxxUiVariableSpec_c(
    id: 'musicxx.env.dpi',
    type: MusicxxUiVariableType.number,
    depict: '窗口所在屏幕的像素比',
    cache: 'latest',
    coalesce: false,
    slots: <String>[],
  ),
  MusicxxUiVariableSpec_c(
    id: 'musicxx.env.isDesktop',
    type: MusicxxUiVariableType.bool,
    depict: '是不是桌面平台',
    cache: 'latest',
    coalesce: false,
    slots: <String>[],
  ),
  MusicxxUiVariableSpec_c(
    id: 'musicxx.env.isMobile',
    type: MusicxxUiVariableType.bool,
    depict: '是不是移动平台',
    cache: 'latest',
    coalesce: false,
    slots: <String>[],
  ),
  MusicxxUiVariableSpec_c(
    id: 'musicxx.spectrum.available',
    type: MusicxxUiVariableType.bool,
    depict: '现在有没有频谱数据',
    cache: 'latest',
    coalesce: false,
    slots: <String>[],
  ),
  MusicxxUiVariableSpec_c(
    id: 'musicxx.spectrum.level',
    type: MusicxxUiVariableType.number,
    depict: '频谱响度（0~1）',
    cache: 'latest',
    coalesce: false,
    slots: <String>[],
  ),
  MusicxxUiVariableSpec_c(
    id: 'scope:musicxx.page.route',
    type: MusicxxUiVariableType.string,
    depict: '当前插件页面的地址（ext://<插件id>/<内容 id>）',
    slots: <String>[
      'musicxx.ui.page',
      'musicxx.ui.page.background',
    ],
  ),
  MusicxxUiVariableSpec_c(
    id: 'scope:musicxx.page.args',
    type: MusicxxUiVariableType.json,
    depict: '打开插件页面时带的参数',
    slots: <String>[
      'musicxx.ui.page',
    ],
  ),
  MusicxxUiVariableSpec_c(
    id: 'scope:musicxx.overlay.id',
    type: MusicxxUiVariableType.string,
    depict: '浮层的内容 id',
    slots: <String>[
      'musicxx.ui.overlay',
    ],
  ),
  MusicxxUiVariableSpec_c(
    id: 'scope:musicxx.overlay.args',
    type: MusicxxUiVariableType.json,
    depict: '打开浮层时带的参数',
    slots: <String>[
      'musicxx.ui.overlay',
    ],
  ),
  MusicxxUiVariableSpec_c(
    id: 'scope:musicxx.search.keyword',
    type: MusicxxUiVariableType.string,
    depict: '搜索页里已提交的搜索词（没搜过是空串；用户在输入框打字不会改它）',
    slots: <String>[
      'musicxx.ui.search.type',
    ],
  ),
  MusicxxUiVariableSpec_c(
    id: 'scope:musicxx.search.request',
    type: MusicxxUiVariableType.number,
    depict: '搜索请求序号，每次点搜索 +1（同一个搜索词再点一次也会变）',
    slots: <String>[
      'musicxx.ui.search.type',
    ],
  ),
  MusicxxUiVariableSpec_c(
    id: 'scope:musicxx.search.type',
    type: MusicxxUiVariableType.string,
    depict: '当前搜索类型的内容短 id（一个插件注册多个搜索类型时用来分辨）',
    slots: <String>[
      'musicxx.ui.search.type',
    ],
  ),
  MusicxxUiVariableSpec_c(
    id: 'scope:musicxx.songlist.pid',
    type: MusicxxUiVariableType.string,
    depict: '歌单内容页打开的歌单 id',
    slots: <String>[
      'musicxx.ui.page.background',
    ],
  ),
  MusicxxUiVariableSpec_c(
    id: 'scope:musicxx.songlist.name',
    type: MusicxxUiVariableType.string,
    depict: '歌单内容页打开的歌单名',
    slots: <String>[
      'musicxx.ui.page.background',
    ],
  ),
  MusicxxUiVariableSpec_c(
    id: 'scope:musicxx.songlist.songNum',
    type: MusicxxUiVariableType.number,
    depict: '歌单的歌曲数',
    slots: <String>[
      'musicxx.ui.page.background',
    ],
  ),
  MusicxxUiVariableSpec_c(
    id: 'scope:musicxx.songlist.sort',
    type: MusicxxUiVariableType.string,
    depict: '歌单的排序方式',
    slots: <String>[
      'musicxx.ui.page.background',
    ],
  ),
  MusicxxUiVariableSpec_c(
    id: 'scope:musicxx.songlist.isLocal',
    type: MusicxxUiVariableType.bool,
    depict: '歌单是不是本地歌单',
    slots: <String>[
      'musicxx.ui.page.background',
    ],
  ),
  MusicxxUiVariableSpec_c(
    id: 'scope:musicxx.songlist.cover',
    type: MusicxxUiVariableType.string,
    depict: '歌单封面路径（没有封面时为空串）',
    slots: <String>[
      'musicxx.ui.page.background',
    ],
  ),
  MusicxxUiVariableSpec_c(
    id: 'scope:musicxx.songlist.loading',
    type: MusicxxUiVariableType.bool,
    depict: '歌单是否还在加载',
    slots: <String>[
      'musicxx.ui.page.background',
    ],
  ),
  MusicxxUiVariableSpec_c(
    id: 'scope:musicxx.slot.colorMain',
    type: MusicxxUiVariableType.string,
    depict: '播放页前景普通色（#aarrggbb）',
    slots: <String>[
      'musicxx.ui.playing.controlBar',
      'musicxx.ui.playing.controlBar.menu',
      'musicxx.ui.playing.controlBar.previous',
      'musicxx.ui.playing.controlBar.playOrPause',
      'musicxx.ui.playing.controlBar.next',
      'musicxx.ui.playing.controlBar.favorite',
    ],
  ),
  MusicxxUiVariableSpec_c(
    id: 'scope:musicxx.slot.colorCross',
    type: MusicxxUiVariableType.string,
    depict: '播放页前景减淡色（#aarrggbb）',
    slots: <String>[
      'musicxx.ui.playing.controlBar',
      'musicxx.ui.playing.controlBar.menu',
      'musicxx.ui.playing.controlBar.previous',
      'musicxx.ui.playing.controlBar.playOrPause',
      'musicxx.ui.playing.controlBar.next',
      'musicxx.ui.playing.controlBar.favorite',
    ],
  ),
  MusicxxUiVariableSpec_c(
    id: 'scope:musicxx.slot.colorBlock',
    type: MusicxxUiVariableType.string,
    depict: '播放页前景的块底色（#aarrggbb）',
    slots: <String>[
      'musicxx.ui.playing.controlBar',
      'musicxx.ui.playing.controlBar.menu',
      'musicxx.ui.playing.controlBar.previous',
      'musicxx.ui.playing.controlBar.playOrPause',
      'musicxx.ui.playing.controlBar.next',
      'musicxx.ui.playing.controlBar.favorite',
    ],
  ),
  MusicxxUiVariableSpec_c(
    id: 'scope:musicxx.slot.args',
    type: MusicxxUiVariableType.json,
    depict: '外层内容通过 UISlot.args 传给这个嵌套槽位的参数',
    slots: <String>[],
  ),
];

/// 变量 id → 元信息
final Map<String, MusicxxUiVariableSpec_c> kMusicxxUiVariableIndex =
    <String, MusicxxUiVariableSpec_c>{
  for (final MusicxxUiVariableSpec_c item in kMusicxxUiVariables) item.id: item,
};

/// 查一个变量；没有声明过返回 null（插件自定义变量 `plugin.*` 不属于这里）
MusicxxUiVariableSpec_c? musicxxUiVariableOf(String id) => kMusicxxUiVariableIndex[id];

/// 这个变量能不能在这个槽位上用
///
/// 规则：全局变量任何槽位都能用；作用域变量只在自己的槽位（以及嵌在它们里面的
/// 嵌套槽位）能用。找不到声明时按 `false` 处理。
bool musicxxUiVariableAllowedOn(String id, String slot, {bool nested = false}) {
  final MusicxxUiVariableSpec_c? spec = kMusicxxUiVariableIndex[id];
  if (null == spec) {
    return false;
  }
  if (!spec.isScope || spec.slots.isEmpty) {
    return true;
  }
  if (nested) {
    // 嵌套槽位继承外层作用域：外层的槽位变量在里层同样可读
    return true;
  }
  return spec.slots.contains(slot);
}

/// 全局变量的广播声明（一个变量一条频道）
///
/// `pushOnSubscribe` 由 `cache` 派生：`latest` 订阅即推当前值，`none` 不推。
class MusicxxUiVariableBroadcast_c {
  const MusicxxUiVariableBroadcast_c({
    required this.id,
    required this.type,
    required this.cache,
    this.coalesce = false,
  });

  /// 频道 id = 变量 id
  final String id;
  final MusicxxUiVariableType type;
  /// `latest` 或 `none`
  final String cache;
  /// 同值发布是否合并
  final bool coalesce;

  bool get cached => cache == 'latest';

  /// 订阅即推当前值
  bool get pushOnSubscribe => cached;
}

/// 全部全局变量的广播声明（顺序与定义文件一致）
final List<MusicxxUiVariableBroadcast_c> kMusicxxUiVariableBroadcasts = <MusicxxUiVariableBroadcast_c>[
  for (final MusicxxUiVariableSpec_c spec in kMusicxxUiVariables)
    if (spec.isGlobal)
      MusicxxUiVariableBroadcast_c(
        id: spec.id,
        type: spec.type,
        cache: spec.cache,
        coalesce: spec.coalesce,
      ),
];

/// 变量 id 常量（全局变量与它的频道 id 同名）
abstract final class MusicxxUiVariableId_c {
  static const String appForeground = 'musicxx.app.foreground';
  static const String appLifecycle = 'musicxx.app.lifecycle';
  static const String appVersion = 'musicxx.app.version';
  static const String appLang = 'musicxx.app.lang';
  static const String appPlatform = 'musicxx.app.platform';
  static const String themeNight = 'musicxx.theme.night';
  static const String themeMode = 'musicxx.theme.mode';
  static const String themeCurrent = 'musicxx.theme.current';
  static const String uiAnimatedLevel = 'musicxx.ui.animatedLevel';
  static const String uiParticleAnimate = 'musicxx.ui.particleAnimate';
  static const String uiSongIconRotate = 'musicxx.ui.songIconRotate';
  static const String uiSongIconWave = 'musicxx.ui.songIconWave';
  static const String uiIndexBarVisible = 'musicxx.ui.indexBarVisible';
  static const String uiFontFamily = 'musicxx.ui.fontFamily';
  static const String playerState = 'musicxx.player.state';
  static const String playerPlaying = 'musicxx.player.playing';
  static const String playerPositionMs = 'musicxx.player.positionMs';
  static const String playerDurationMs = 'musicxx.player.durationMs';
  static const String playerVolume = 'musicxx.player.volume';
  static const String playerSpeed = 'musicxx.player.speed';
  static const String playerPitch = 'musicxx.player.pitch';
  static const String songHasSong = 'musicxx.song.hasSong';
  static const String songSid = 'musicxx.song.sid';
  static const String songName = 'musicxx.song.name';
  static const String songArtist = 'musicxx.song.artist';
  static const String songAlbum = 'musicxx.song.album';
  static const String songSubtitle = 'musicxx.song.subtitle';
  static const String songDurationMs = 'musicxx.song.durationMs';
  static const String songSrcKey = 'musicxx.song.srcKey';
  static const String songFavorite = 'musicxx.song.favorite';
  static const String songHasCover = 'musicxx.song.hasCover';
  static const String playlistLength = 'musicxx.playlist.length';
  static const String playlistIndex = 'musicxx.playlist.index';
  static const String playlistLoopMode = 'musicxx.playlist.loopMode';
  static const String playlistAutoPlayMode = 'musicxx.playlist.autoPlayMode';
  static const String lyricHasLyric = 'musicxx.lyric.hasLyric';
  static const String lyricOffsetMs = 'musicxx.lyric.offsetMs';
  static const String lyricLine = 'musicxx.lyric.line';
  static const String envWindowWidth = 'musicxx.env.windowWidth';
  static const String envWindowHeight = 'musicxx.env.windowHeight';
  static const String envDpi = 'musicxx.env.dpi';
  static const String envIsDesktop = 'musicxx.env.isDesktop';
  static const String envIsMobile = 'musicxx.env.isMobile';
  static const String spectrumAvailable = 'musicxx.spectrum.available';
  static const String spectrumLevel = 'musicxx.spectrum.level';
}

