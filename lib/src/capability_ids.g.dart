// 自动生成（tools/gen_contract.dart ← tools/capabilities.def.json）—— 请勿手改。
//
// 能力 = 调用方发一次请求、等一个结果；广播 = 所有者改了东西、通知关心的人。
// id 是跨边界稳定的约定：字符串值一旦发布不得修改，只能新增或标记废弃。
// ignore_for_file: type=lint, constant_identifier_names

/// 能力阶段（参与方式）：同一条能力上的三段
///
/// 能力 id 表示**一次调用**；参与方式由注册时的阶段表达：
/// - [before]：进入调用之前，串行、正序，只能改输入或 `stop`；
/// - [impl]：实现链，给出结果（多数能力只有这一段）；
/// - [after]：拿到结果之后，串行、逆序，只能改输出或 `drop`。
enum MusicxxCapabilityPhase {
  impl(0),

  before(1),

  after(2);

  const MusicxxCapabilityPhase(this.code);

  /// 阶段编号（与 C 侧 `MUSICXX_CAPABILITY_PHASE_*` 一致）
  final int code;

  /// 位掩码（`1 << code`，与 C 侧 `MUSICXX_CAPABILITY_PHASE_MASK_*` 一致）
  int get mask => 1 << code;

  /// 对外字符串（事件载荷与自省用它）
  String get wireName {
    switch (this) {
      case MusicxxCapabilityPhase.before:
        return "before";
      case MusicxxCapabilityPhase.impl:
        return "impl";
      case MusicxxCapabilityPhase.after:
        return "after";
    }
  }

  /// 按对外字符串反查（未知名字返回 null）
  static MusicxxCapabilityPhase? tryFromName(String name) {
    switch (name) {
      case "impl":
        return MusicxxCapabilityPhase.impl;
      case "before":
        return MusicxxCapabilityPhase.before;
      case "after":
        return MusicxxCapabilityPhase.after;
    }
    return null;
  }
}

/// 合并策略：多个实现都给出结果时怎么合
enum MusicxxCapabilityMerge {
  /// 第一个合法结果生效，后面的实现不再问
  first('first'),

  /// 任一实现能否决（最保守的裁决不被后面的实现覆盖）
  veto('veto');

  const MusicxxCapabilityMerge(this.wireName);

  /// 声明里的写法（`first` / `veto`）
  final String wireName;

  /// 按声明里的写法反查（空串与未知值都返回 null：包装点没有实现链，不需要策略）
  static MusicxxCapabilityMerge? tryFromName(String name) {
    switch (name) {
      case "first":
        return MusicxxCapabilityMerge.first;
      case "veto":
        return MusicxxCapabilityMerge.veto;
    }
    return null;
  }
}

/// 能力 id（调用方发一次请求、等一个结果）
abstract final class MusicxxCapabilityId {
  /// 播放前
  static const String playerBeforePlaySong = 'musicxx.player.beforePlaySong';
  /// 音源解析前
  static const String playerSourceBeforeParse = 'musicxx.player.source.beforeParse';
  /// 音源解析
  static const String playerSourceResolve = 'musicxx.player.source.resolve';
  /// 跳转播放位置
  static const String playerSeek = 'musicxx.player.seek';
  /// 调整音量
  static const String playerVolume = 'musicxx.player.volume';
  /// 调整播放速度
  static const String playerSpeed = 'musicxx.player.speed';
  /// 调整音调
  static const String playerPitch = 'musicxx.player.pitch';
  /// 播放失败
  static const String playerError = 'musicxx.player.error';
  /// 歌词加载
  static const String lyricLoad = 'musicxx.lyric.load';
  /// 歌词加载 · 拟声云歌词
  static const String lyricLoadMusicxxServer = 'musicxx.lyric.load.musicxx_server';
  /// 歌词加载 · 歌词缓存
  static const String lyricLoadCache = 'musicxx.lyric.load.cache';
  /// 歌词加载 · 内置歌词
  static const String lyricLoadBuiltin = 'musicxx.lyric.load.builtin';
  /// 歌词加载 · 外置歌词
  static const String lyricLoadBuiltout = 'musicxx.lyric.load.builtout';
  /// 歌词加载 · 自动匹配
  static const String lyricLoadMatch = 'musicxx.lyric.load.match';
  /// musicxx.media.spectrum.extract
  static const String mediaSpectrumExtract = 'musicxx.media.spectrum.extract';
  /// musicxx.media.chorus.analyse
  static const String mediaChorusAnalyse = 'musicxx.media.chorus.analyse';
  /// musicxx.media.palette.analyse
  static const String mediaPaletteAnalyse = 'musicxx.media.palette.analyse';
  /// 调用功能埋点
  static const String featurePointCall = 'musicxx.feature.point.call';
  /// musicxx.app.foreground
  static const String appForeground = 'musicxx.app.foreground';
  /// musicxx.app.background
  static const String appBackground = 'musicxx.app.background';
  /// 当前用户
  static const String userInfo = 'musicxx.user.info';
  /// musicxx.player.play
  static const String playerPlay = 'musicxx.player.play';
  /// musicxx.player.pause
  static const String playerPause = 'musicxx.player.pause';
  /// musicxx.player.toggle
  static const String playerToggle = 'musicxx.player.toggle';
  /// musicxx.player.stop
  static const String playerStop = 'musicxx.player.stop';
  /// musicxx.player.next
  static const String playerNext = 'musicxx.player.next';
  /// musicxx.player.prev
  static const String playerPrev = 'musicxx.player.prev';
  /// 按来源播放
  static const String playerPlaySrc = 'musicxx.player.playSrc';
  /// 设置应用内音量
  static const String playerSetVolume = 'musicxx.player.setVolume';
  /// 设置播放速度
  static const String playerSetSpeed = 'musicxx.player.setSpeed';
  /// 设置音调
  static const String playerSetPitch = 'musicxx.player.setPitch';
  /// 设置音质
  static const String playerSetQuality = 'musicxx.player.setQuality';
  /// 设置播放模式
  static const String playerSetLoopMode = 'musicxx.player.setLoopMode';
  /// 读 mpv 属性
  static const String playerMpvGet = 'musicxx.player.mpv.get';
  /// 写 mpv 属性
  static const String playerMpvSet = 'musicxx.player.mpv.set';
  /// 执行 mpv 命令
  static const String playerMpvCommand = 'musicxx.player.mpv.command';
  /// 音视频滤镜槽位
  static const String playerMpvFilter = 'musicxx.player.mpv.filter';
  /// musicxx.songlist.list
  static const String songlistList = 'musicxx.songlist.list';
  /// 读歌单歌曲
  static const String songlistListSongs = 'musicxx.songlist.listSongs';
  /// 播放歌单
  static const String songlistPlay = 'musicxx.songlist.play';
  /// musicxx.songlist.addSong
  static const String songlistAddSong = 'musicxx.songlist.addSong';
  /// 从歌单移除歌曲
  static const String songlistRemoveSong = 'musicxx.songlist.removeSong';
  /// 新建歌单
  static const String songlistCreate = 'musicxx.songlist.create';
  /// 改歌单信息
  static const String songlistUpdate = 'musicxx.songlist.update';
  /// musicxx.songlist.updateSong
  static const String songlistUpdateSong = 'musicxx.songlist.updateSong';
  /// 删除歌单
  static const String songlistRemove = 'musicxx.songlist.remove';
  /// 收藏当前歌曲
  static const String songlistFavorite = 'musicxx.songlist.favorite';
  /// 同步歌单音源
  static const String songlistSync = 'musicxx.songlist.sync';
  /// 读播放列表歌曲
  static const String playlistListSongs = 'musicxx.playlist.listSongs';
  /// 播播放列表里的歌
  static const String playlistPlaySong = 'musicxx.playlist.playSong';
  /// musicxx.playlist.addSong
  static const String playlistAddSong = 'musicxx.playlist.addSong';
  /// 从播放列表移除歌曲
  static const String playlistRemoveSong = 'musicxx.playlist.removeSong';
  /// musicxx.playlist.updateSong
  static const String playlistUpdateSong = 'musicxx.playlist.updateSong';
  /// 当前歌词
  static const String lyricCurrentGet = 'musicxx.lyric.current.get';
  /// 换当前歌词
  static const String lyricCurrentUpdate = 'musicxx.lyric.current.update';
  /// 换显示歌词
  static const String lyricCurrentUpdateContent = 'musicxx.lyric.current.updateContent';
  /// 按来源取歌词
  static const String lyricGetBySrc = 'musicxx.lyric.getBySrc';
  /// 搜索歌词
  static const String lyricSearch = 'musicxx.lyric.search';
  /// 轻提示
  static const String uiToast = 'musicxx.ui.toast';
  /// 确认弹窗
  static const String uiDialog = 'musicxx.ui.dialog';
  /// 打开浮层
  static const String uiOverlayShow = 'musicxx.ui.overlay.show';
  /// musicxx.ui.overlay.close
  static const String uiOverlayClose = 'musicxx.ui.overlay.close';
  /// 打开页面
  static const String uiOpenRoute = 'musicxx.ui.openRoute';
  /// 播放页「更多」菜单
  static const String uiPlayingOpenMenu = 'musicxx.ui.playing.openMenu';
  /// musicxx.ui.drive.pickSongs
  static const String uiDrivePickSongs = 'musicxx.ui.drive.pickSongs';
  /// musicxx.ui.drive.pickDir
  static const String uiDrivePickDir = 'musicxx.ui.drive.pickDir';
  /// 浏览插件网盘
  static const String uiDriveBrowse = 'musicxx.ui.drive.browse';
  /// 切换字体
  static const String uiSetFontFamily = 'musicxx.ui.setFontFamily';
  /// musicxx.ui.getFontFamily
  static const String uiGetFontFamily = 'musicxx.ui.getFontFamily';
  /// 设置动画等级
  static const String uiSetAnimatedLevel = 'musicxx.ui.setAnimatedLevel';
  /// 设置粒子动画
  static const String uiSetParticleAnimate = 'musicxx.ui.setParticleAnimate';
  /// 设置歌曲图旋转
  static const String uiSetSongIconRotate = 'musicxx.ui.setSongIconRotate';
  /// 设置歌曲图波浪
  static const String uiSetSongIconWave = 'musicxx.ui.setSongIconWave';
  /// 显示/隐藏列表索引栏
  static const String uiSetIndexBarVisible = 'musicxx.ui.setIndexBarVisible';
  /// 切换当前主题
  static const String themeSetCurrent = 'musicxx.theme.setCurrent';
  /// 设置主题模式
  static const String themeSetMode = 'musicxx.theme.setMode';
  /// 临时切换主题
  static const String themeSetTempMode = 'musicxx.theme.setTempMode';
  /// 加载字体
  static const String uiLoadFont = 'musicxx.ui.loadFont';
  /// 读插件存储
  static const String storageGet = 'musicxx.storage.get';
  /// 写插件存储
  static const String storageSet = 'musicxx.storage.set';
  /// 删插件存储
  static const String storageDelete = 'musicxx.storage.delete';
  /// 列出插件存储
  static const String storageList = 'musicxx.storage.list';
  /// 查看本地路径
  static const String fsStat = 'musicxx.fs.stat';
  /// 列出本地目录
  static const String fsList = 'musicxx.fs.list';
  /// 读本地文件
  static const String fsRead = 'musicxx.fs.read';
  /// musicxx.net.fetch
  static const String netFetch = 'musicxx.net.fetch';
  /// musicxx.net.download
  static const String netDownload = 'musicxx.net.download';
  /// 列出可选槽位
  static const String uiSlotList = 'musicxx.ui.slot.list';
  /// 当前槽位项
  static const String uiSlotCurrent = 'musicxx.ui.slot.current';
  /// 设置槽位项
  static const String uiSlotSet = 'musicxx.ui.slot.set';
  /// 界面槽位与内容
  static const String uiSlotInfo = 'musicxx.ui.slot.info';
  /// 槽位变量值
  static const String uiSlotVars = 'musicxx.ui.slot.vars';
  /// 要求重生成内容
  static const String uiSlotUpdate = 'musicxx.ui.slot.update';
  /// 设置播放页前景
  static const String uiPlayingForegroundSet = 'musicxx.ui.playing.foreground.set';
  /// 列出音效
  static const String playerAudioEffectList = 'musicxx.player.audioEffect.list';
  /// 当前音效
  static const String playerAudioEffectGet = 'musicxx.player.audioEffect.get';
  /// 设置音效
  static const String playerAudioEffectSet = 'musicxx.player.audioEffect.set';
  /// 封面取色
  static const String mediaPaletteGet = 'musicxx.media.palette.get';
  /// musicxx.media.cover
  static const String mediaCover = 'musicxx.media.cover';
  /// 设置当前歌曲图片
  static const String mediaCoverSet = 'musicxx.media.cover.set';
  /// 指定当前歌曲图片
  static const String mediaCoverResolve = 'musicxx.media.cover.resolve';
  /// musicxx.media.palette.set
  static const String mediaPaletteSet = 'musicxx.media.palette.set';
  /// 登记插件图片
  static const String mediaBindImage = 'musicxx.media.bindImage';
  /// 撤销插件图片
  static const String mediaUnbindImage = 'musicxx.media.unbindImage';
  /// musicxx.media.spectrum
  static const String mediaSpectrum = 'musicxx.media.spectrum';
  /// 媒体内核信息
  static const String mediaKernel = 'musicxx.media.kernel';
  /// 功能埋点清单
  static const String featurePointList = 'musicxx.feature.point.list';
  /// 声明功能埋点
  static const String featurePointDefine = 'musicxx.feature.point.define';
  /// 收回功能埋点
  static const String featurePointUndefine = 'musicxx.feature.point.undefine';
  /// 声明音源类型
  static const String sourceDefine = 'musicxx.source.define';
  /// 收回音源类型
  static const String sourceUndefine = 'musicxx.source.undefine';
  /// musicxx.source.list
  static const String sourceList = 'musicxx.source.list';
  /// 声明可浏览来源
  static const String sourceBrowse = 'musicxx.source.browse';
  /// 能力订阅 / 实现行
  static const String capabilitySubscribers = 'musicxx.capability.subscribers';
  /// 打开链接
  static const String hostOpenUrl = 'musicxx.host.openUrl';
  /// 写剪贴板
  static const String hostClipboard = 'musicxx.host.clipboard';
  /// musicxx.host.getPath
  static const String hostGetPath = 'musicxx.host.getPath';
  /// 自报内存占用
  static const String statsReportMemory = 'musicxx.stats.reportMemory';
  /// 自报自定义指标
  static const String statsReportMetric = 'musicxx.stats.reportMetric';

  /// 全部能力 id（按声明顺序）
  static const List<String> all = <String>[
    playerBeforePlaySong,
    playerSourceBeforeParse,
    playerSourceResolve,
    playerSeek,
    playerVolume,
    playerSpeed,
    playerPitch,
    playerError,
    lyricLoad,
    lyricLoadMusicxxServer,
    lyricLoadCache,
    lyricLoadBuiltin,
    lyricLoadBuiltout,
    lyricLoadMatch,
    mediaSpectrumExtract,
    mediaChorusAnalyse,
    mediaPaletteAnalyse,
    featurePointCall,
    appForeground,
    appBackground,
    userInfo,
    playerPlay,
    playerPause,
    playerToggle,
    playerStop,
    playerNext,
    playerPrev,
    playerPlaySrc,
    playerSetVolume,
    playerSetSpeed,
    playerSetPitch,
    playerSetQuality,
    playerSetLoopMode,
    playerMpvGet,
    playerMpvSet,
    playerMpvCommand,
    playerMpvFilter,
    songlistList,
    songlistListSongs,
    songlistPlay,
    songlistAddSong,
    songlistRemoveSong,
    songlistCreate,
    songlistUpdate,
    songlistUpdateSong,
    songlistRemove,
    songlistFavorite,
    songlistSync,
    playlistListSongs,
    playlistPlaySong,
    playlistAddSong,
    playlistRemoveSong,
    playlistUpdateSong,
    lyricCurrentGet,
    lyricCurrentUpdate,
    lyricCurrentUpdateContent,
    lyricGetBySrc,
    lyricSearch,
    uiToast,
    uiDialog,
    uiOverlayShow,
    uiOverlayClose,
    uiOpenRoute,
    uiPlayingOpenMenu,
    uiDrivePickSongs,
    uiDrivePickDir,
    uiDriveBrowse,
    uiSetFontFamily,
    uiGetFontFamily,
    uiSetAnimatedLevel,
    uiSetParticleAnimate,
    uiSetSongIconRotate,
    uiSetSongIconWave,
    uiSetIndexBarVisible,
    themeSetCurrent,
    themeSetMode,
    themeSetTempMode,
    uiLoadFont,
    storageGet,
    storageSet,
    storageDelete,
    storageList,
    fsStat,
    fsList,
    fsRead,
    netFetch,
    netDownload,
    uiSlotList,
    uiSlotCurrent,
    uiSlotSet,
    uiSlotInfo,
    uiSlotVars,
    uiSlotUpdate,
    uiPlayingForegroundSet,
    playerAudioEffectList,
    playerAudioEffectGet,
    playerAudioEffectSet,
    mediaPaletteGet,
    mediaCover,
    mediaCoverSet,
    mediaCoverResolve,
    mediaPaletteSet,
    mediaBindImage,
    mediaUnbindImage,
    mediaSpectrum,
    mediaKernel,
    featurePointList,
    featurePointDefine,
    featurePointUndefine,
    sourceDefine,
    sourceUndefine,
    sourceList,
    sourceBrowse,
    capabilitySubscribers,
    hostOpenUrl,
    hostClipboard,
    hostGetPath,
    statsReportMemory,
    statsReportMetric,
  ];
}

/// 广播 id（所有者改了东西、通知关心的人）
abstract final class MusicxxBroadcastId {
  /// 应用启动
  static const String appStarted = 'musicxx.app.started';
  /// 应用就绪
  static const String appReady = 'musicxx.app.ready';
  /// 前后台状态
  static const String appLifecycle = 'musicxx.app.lifecycle';
  /// 音源解析完成
  static const String playerSourceResolved = 'musicxx.player.source.resolved';
  /// 播放状态变化
  static const String playerStateChanged = 'musicxx.player.stateChanged';
  /// 播放进度
  static const String playerPosition = 'musicxx.player.position';
  /// 一曲播放完成
  static const String playerCompleted = 'musicxx.player.completed';
  /// 切歌
  static const String songChanged = 'musicxx.song.changed';
  /// 封面变化
  static const String mediaCoverChanged = 'musicxx.media.cover.changed';
  /// 动画等级
  static const String uiAnimatedLevel = 'musicxx.ui.animatedLevel';
  /// 粒子动画
  static const String uiParticleAnimate = 'musicxx.ui.particleAnimate';
  /// 歌曲图旋转
  static const String uiSongIconRotate = 'musicxx.ui.songIconRotate';
  /// 歌曲图波浪
  static const String uiSongIconWave = 'musicxx.ui.songIconWave';
  /// 列表索引栏
  static const String uiIndexBarVisible = 'musicxx.ui.indexBarVisible';
  /// 全局字体
  static const String uiFontFamily = 'musicxx.ui.fontFamily';
  /// 可用主题
  static const String themeAvailable = 'musicxx.theme.available';
  /// 当前主题
  static const String themeCurrent = 'musicxx.theme.current';
  /// 主题切换模式
  static const String themeMode = 'musicxx.theme.mode';
  /// 应用状态
  static const String stateApp = 'musicxx.state.app';
  /// 播放器状态
  static const String statePlayer = 'musicxx.state.player';
  /// 当前歌曲
  static const String stateSong = 'musicxx.state.song';
  /// 当前播放列表
  static const String statePlaylist = 'musicxx.state.playlist';
  /// 当前歌词信息
  static const String stateLyricCurrentInfo = 'musicxx.state.lyric.current.info';
  /// 当前高亮歌词
  static const String stateLyricCurrentHighlight = 'musicxx.state.lyric.current.highlight';
  /// 歌单列表
  static const String stateSonglistList = 'musicxx.state.songlist.list';
  /// 运行环境
  static const String stateEnv = 'musicxx.state.env';
  /// 渲染槽位状态
  static const String stateUiSlots = 'musicxx.state.uiSlots';
  /// 当前频谱
  static const String stateSpectrum = 'musicxx.state.spectrum';
  /// musicxx.value.app.foreground
  static const String valueAppForeground = 'musicxx.value.app.foreground';
  /// musicxx.app.version
  static const String appVersion = 'musicxx.app.version';
  /// musicxx.app.lang
  static const String appLang = 'musicxx.app.lang';
  /// musicxx.app.platform
  static const String appPlatform = 'musicxx.app.platform';
  /// musicxx.theme.night
  static const String themeNight = 'musicxx.theme.night';
  /// musicxx.player.state
  static const String playerState = 'musicxx.player.state';
  /// musicxx.player.playing
  static const String playerPlaying = 'musicxx.player.playing';
  /// musicxx.player.positionMs
  static const String playerPositionMs = 'musicxx.player.positionMs';
  /// musicxx.player.durationMs
  static const String playerDurationMs = 'musicxx.player.durationMs';
  /// musicxx.value.player.volume
  static const String valuePlayerVolume = 'musicxx.value.player.volume';
  /// musicxx.value.player.speed
  static const String valuePlayerSpeed = 'musicxx.value.player.speed';
  /// musicxx.value.player.pitch
  static const String valuePlayerPitch = 'musicxx.value.player.pitch';
  /// musicxx.song.hasSong
  static const String songHasSong = 'musicxx.song.hasSong';
  /// musicxx.song.sid
  static const String songSid = 'musicxx.song.sid';
  /// musicxx.song.name
  static const String songName = 'musicxx.song.name';
  /// musicxx.song.artist
  static const String songArtist = 'musicxx.song.artist';
  /// musicxx.song.album
  static const String songAlbum = 'musicxx.song.album';
  /// musicxx.song.subtitle
  static const String songSubtitle = 'musicxx.song.subtitle';
  /// musicxx.song.durationMs
  static const String songDurationMs = 'musicxx.song.durationMs';
  /// musicxx.song.srcKey
  static const String songSrcKey = 'musicxx.song.srcKey';
  /// musicxx.song.favorite
  static const String songFavorite = 'musicxx.song.favorite';
  /// musicxx.song.hasCover
  static const String songHasCover = 'musicxx.song.hasCover';
  /// musicxx.playlist.length
  static const String playlistLength = 'musicxx.playlist.length';
  /// musicxx.playlist.index
  static const String playlistIndex = 'musicxx.playlist.index';
  /// musicxx.playlist.loopMode
  static const String playlistLoopMode = 'musicxx.playlist.loopMode';
  /// musicxx.playlist.autoPlayMode
  static const String playlistAutoPlayMode = 'musicxx.playlist.autoPlayMode';
  /// musicxx.lyric.hasLyric
  static const String lyricHasLyric = 'musicxx.lyric.hasLyric';
  /// musicxx.lyric.offsetMs
  static const String lyricOffsetMs = 'musicxx.lyric.offsetMs';
  /// musicxx.lyric.line
  static const String lyricLine = 'musicxx.lyric.line';
  /// musicxx.env.windowWidth
  static const String envWindowWidth = 'musicxx.env.windowWidth';
  /// musicxx.env.windowHeight
  static const String envWindowHeight = 'musicxx.env.windowHeight';
  /// musicxx.env.dpi
  static const String envDpi = 'musicxx.env.dpi';
  /// musicxx.env.isDesktop
  static const String envIsDesktop = 'musicxx.env.isDesktop';
  /// musicxx.env.isMobile
  static const String envIsMobile = 'musicxx.env.isMobile';
  /// musicxx.spectrum.available
  static const String spectrumAvailable = 'musicxx.spectrum.available';
  /// musicxx.spectrum.level
  static const String spectrumLevel = 'musicxx.spectrum.level';

  /// 全部广播 id（按声明顺序）
  static const List<String> all = <String>[
    appStarted,
    appReady,
    appLifecycle,
    playerSourceResolved,
    playerStateChanged,
    playerPosition,
    playerCompleted,
    songChanged,
    mediaCoverChanged,
    uiAnimatedLevel,
    uiParticleAnimate,
    uiSongIconRotate,
    uiSongIconWave,
    uiIndexBarVisible,
    uiFontFamily,
    themeAvailable,
    themeCurrent,
    themeMode,
    stateApp,
    statePlayer,
    stateSong,
    statePlaylist,
    stateLyricCurrentInfo,
    stateLyricCurrentHighlight,
    stateSonglistList,
    stateEnv,
    stateUiSlots,
    stateSpectrum,
    valueAppForeground,
    appVersion,
    appLang,
    appPlatform,
    themeNight,
    playerState,
    playerPlaying,
    playerPositionMs,
    playerDurationMs,
    valuePlayerVolume,
    valuePlayerSpeed,
    valuePlayerPitch,
    songHasSong,
    songSid,
    songName,
    songArtist,
    songAlbum,
    songSubtitle,
    songDurationMs,
    songSrcKey,
    songFavorite,
    songHasCover,
    playlistLength,
    playlistIndex,
    playlistLoopMode,
    playlistAutoPlayMode,
    lyricHasLyric,
    lyricOffsetMs,
    lyricLine,
    envWindowWidth,
    envWindowHeight,
    envDpi,
    envIsDesktop,
    envIsMobile,
    spectrumAvailable,
    spectrumLevel,
  ];
}

/// 一条能力的声明
///
/// 字段含义见 `tools/capabilities.def.json` 与 `docs/plugin-capabilities.md`。
///
/// 按 id 生成默认的 MCP 工具名（`musicxx.player.toggle` → `PlayerToggle`）：
/// 工具名不能带点（MCP 协议不接受），段分隔符各算一个词边界。
String musicxxDefaultMcpNameOf(String id) {
  const String prefix = 'musicxx.';
  final String body = id.startsWith(prefix) ? id.substring(prefix.length) : id;
  final StringBuffer sb = StringBuffer();
  for (final String part in body.split(RegExp(r'[._]'))) {
    if (part.isEmpty) {
      continue;
    }
    sb.write(part[0].toUpperCase());
    sb.write(part.substring(1));
  }
  return sb.toString();
}

final class MusicxxCapabilityParamDecl {
  const MusicxxCapabilityParamDecl({
    required this.name,
    required this.type,
    this.description = '',
    this.required = false,
    this.defaultValue,
    this.minimum,
    this.maximum,
    this.options = const <String>[],
    this.itemType = 'string',
  });

  /// 参数名
  final String name;

  /// 类型：`string` / `number` / `integer` / `boolean` / `enum` / `array` / `object` / `any`
  final String type;

  /// 说明
  final String description;

  /// 必填（与 [defaultValue] 二选一）
  final bool required;

  /// 缺省值（`null` = 没有）
  final Object? defaultValue;

  /// 数值范围（`number` / `integer`）
  final num? minimum;
  final num? maximum;

  /// 枚举候选（`enum`）
  final List<String> options;

  /// 数组元素类型（`array` 用）
  final String itemType;
}

final class MusicxxCapabilityDecl {
  const MusicxxCapabilityDecl({
    required this.id,
    required this.impls,
    required this.merge,
    required this.phases,
    required this.dispatch,
    required this.timeoutMs,
    required this.cache,
    required this.params,
    required this.cli,
    required this.commandTitle,
    required this.consent,
    required this.mcp,
    required this.mcpName,
    required this.mcpFormat,
    required this.mcpTitle,
    required this.mcpDepict,
    required this.plugin,
    required this.title,
    required this.depict,
  });

  final String id;

  /// `one`（后登记覆盖先登记）/ `many`（多实现共存）
  final String impls;

  /// `first` / `veto`；不适用时为空串
  final String merge;

  /// `before` / `impl` / `after` 的子集，按固定次序
  final List<String> phases;

  /// `sync` / `async`
  final String dispatch;

  /// 等实现的上限（毫秒；0 = 不设上限）
  final int timeoutMs;

  /// `none` / `byIdentity`
  final String cache;

  /// 入参声明（按定义顺序；没声明参数的能力是空表）
  final List<MusicxxCapabilityParamDecl> params;

  /// `cli` / `mcp` / `plugin` 三个通道块：有哪一块，谁就能调它
  /// - `cli`：命令面（命令行 / /cli / 链接）；`commandTitle` / `consent` 是它的可选字段
  /// - `mcp`：进 MCP 工具表，工具名 `mcpName`（不写时按 id 生成）
  /// - `plugin`：插件可以在 `musicxx.capability.call` 里调
  final bool cli;

  /// 命令标题（`cli.title`；空串 = 用 [title]）
  final String commandTitle;

  /// 从链接触发时先问用户的原因（`cli.consent`；空串 = 不问）
  final String consent;

  /// 进 MCP 工具表（声明里有 `mcp` 块）
  final bool mcp;

  /// MCP 工具名（`mcp.name`；空串 = 按 id 生成）
  final String mcpName;

  /// `json`（结构化，缺省）/ `text`（排好版的文本）
  final String mcpFormat;

  /// 给模型看的标题（`mcp.title`；空串 = 用 [title]）
  final String mcpTitle;

  /// 给模型看的说明（`mcp.depict`；空串 = 用 [depict]）
  final String mcpDepict;

  /// 允许插件在 `musicxx.capability.call` 里调（声明里有 `plugin` 块）
  final bool plugin;

  /// 实际生效的工具名（`mcp.name` 没写时按 id 生成）
  String get effectiveMcpName => mcpName.isNotEmpty ? mcpName : musicxxDefaultMcpNameOf(id);

  /// 实际生效的工具标题（没写用 [title]）
  String get effectiveMcpTitle => mcpTitle.isNotEmpty ? mcpTitle : title;

  /// 实际生效的工具说明（没写用 [depict]）
  String get effectiveMcpDepict => mcpDepict.isNotEmpty ? mcpDepict : depict;

  /// 实际生效的命令标题（没写用 [title]）
  String get effectiveCommandTitle => commandTitle.isNotEmpty ? commandTitle : title;

  /// 一句话标题（自省与文档用）
  final String title;

  /// 一句话说明（自省与文档用）
  final String depict;

  /// 实现是否开放（`phases` 含 `impl`）；false 时插件只能注册 `before` / `after`
  bool get openForImpl => phases.contains('impl');

  /// 多个实现共存
  bool get many => impls == 'many';

  /// 只给模型用（不进命令表，也不对插件开放）
  bool get mcpOnly => mcp && !cli && !plugin;

  /// 只能应用内部调（三个通道块都没有）
  bool get internalOnly => !cli && !mcp && !plugin;

  /// 按请求身份缓存结果
  bool get cachedByIdentity => cache == 'byIdentity';

  /// 合并策略对象（`merge` 为空 = 不适用，例如包装点没有实现链）
  MusicxxCapabilityMerge? get mergeKind =>
      MusicxxCapabilityMerge.tryFromName(merge);

  /// 这条 id 是不是广播频道（通知型：只通知、不回答）
  bool get isNotification => null != MusicxxCapabilityCatalogue.broadcastOf(id);
}

/// 一条广播的声明
final class MusicxxBroadcastDecl {
  const MusicxxBroadcastDecl({
    required this.id,
    required this.cache,
    required this.publish,
    required this.pushOnSubscribe,
    required this.coalesce,
    required this.scope,
    required this.type,
    required this.options,
    required this.title,
    required this.depict,
  });

  final String id;

  /// `none`（没有当前值）/ `latest`（有当前值，订阅即拿到）
  final String cache;

  /// `owner` / `anyone`：谁能往这个频道发布
  final String publish;

  /// 订阅时是否立刻收到当前缓存值（只有 `cache=latest` 能是 true）
  final bool pushOnSubscribe;

  /// 允许合并（允许丢中间值）
  final bool coalesce;

  /// `app` / `system`
  final String scope;

  /// 值的类型提示（`bool` / `number` / `string` / `json`；空串 = 没写）
  final String type;

  /// 枚举取值域（稳定 id；只用于文档与自省）
  final List<String> options;

  final String title;

  final String depict;

  /// 能同步读当前值
  bool get cached => cache == 'latest';

  /// 任何人都能往它发布
  bool get publishByAnyone => publish == 'anyone';
}

/// 声明清单（与 `tools/capabilities.def.json` 一一对应）
abstract final class MusicxxCapabilityCatalogue {
  /// 全部能力声明（按声明顺序）
  static const List<MusicxxCapabilityDecl> capabilities = <MusicxxCapabilityDecl>[
    MusicxxCapabilityDecl(
      id: 'musicxx.player.beforePlaySong',
      impls: 'many',
      merge: 'veto',
      phases: <String>['impl', 'after'],
      dispatch: 'async',
      timeoutMs: 0,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: false,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: false,
      title: '播放前',
      depict: '播放某一曲之前：可以跳过本曲（skip）；换音源/改音质当前版本未实现',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.player.source.beforeParse',
      impls: 'many',
      merge: 'first',
      phases: <String>['impl', 'after'],
      dispatch: 'async',
      timeoutMs: 0,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: false,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: false,
      title: '音源解析前',
      depict: '解析某个音源之前：可以跳过它（skip）或替换本轮使用的音源（patch.src）',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.player.source.resolve',
      impls: 'many',
      merge: 'first',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'byIdentity',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: false,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: false,
      title: '音源解析',
      depict: '把一个音源解析成播放器内核能打开的地址与请求头（本地还是网络写在结果里）',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.player.seek',
      impls: 'one',
      merge: '',
      phases: <String>['before', 'after'],
      dispatch: 'async',
      timeoutMs: 500,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[
        MusicxxCapabilityParamDecl(
          name: 'positionMs',
          type: 'integer',
          description: '目标位置（毫秒）',
        ),
        MusicxxCapabilityParamDecl(
          name: 'position',
          type: 'integer',
          description: '目标位置（毫秒；与 positionMs 同义，MCP 用这个名）',
        ),
        MusicxxCapabilityParamDecl(
          name: 'percent',
          type: 'number',
          description: '目标位置（占总时长的比例，0~1；没给位置时用它）',
          minimum: 0,
          maximum: 1,
        ),
      ],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '跳转播放位置',
      depict: '要把播放位置改到新目标之前：可以在前链改目标位置（patch.to）或拦下这次跳转（cancel），在后链改最终位置或作废这次的值（drop）',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.player.volume',
      impls: 'one',
      merge: '',
      phases: <String>['before', 'after'],
      dispatch: 'async',
      timeoutMs: 500,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: false,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: false,
      title: '调整音量',
      depict: '要把音量改成新值之前：可以在前链改新值（patch.to）或这次不改（cancel），在后链改最终值或作废这次的值（drop）',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.player.speed',
      impls: 'one',
      merge: '',
      phases: <String>['before', 'after'],
      dispatch: 'async',
      timeoutMs: 500,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: false,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: false,
      title: '调整播放速度',
      depict: '要把播放速度改成新值之前：可以在前链改新值（patch.to）或这次不改（cancel），在后链改最终值或作废这次的值（drop）',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.player.pitch',
      impls: 'one',
      merge: '',
      phases: <String>['before', 'after'],
      dispatch: 'async',
      timeoutMs: 500,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: false,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: false,
      title: '调整音调',
      depict: '要把音调改成新值之前：可以在前链改新值（patch.to）或这次不改（cancel），在后链改最终值或作废这次的值（drop）',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.player.error',
      impls: 'many',
      merge: 'veto',
      phases: <String>['impl', 'after'],
      dispatch: 'async',
      timeoutMs: 0,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: false,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: false,
      title: '播放失败',
      depict: '播放失败：可以停止播放（stop）、跳过当前曲目（skip）或不再尝试当前源（patch.tryNextSrc）',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.lyric.load',
      impls: 'many',
      merge: 'first',
      phases: <String>['before', 'impl', 'after'],
      dispatch: 'async',
      timeoutMs: 8000,
      cache: 'byIdentity',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: false,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: false,
      title: '歌词加载',
      depict: '为一首歌加载歌词（整条链：拟声云歌词 → 歌词缓存 → 内置 → 外置 → 自动匹配）',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.lyric.load.musicxx_server',
      impls: 'many',
      merge: 'first',
      phases: <String>['before', 'impl', 'after'],
      dispatch: 'async',
      timeoutMs: 8000,
      cache: 'byIdentity',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: false,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: false,
      title: '歌词加载 · 拟声云歌词',
      depict: '读拟声云歌词（用户指定 / 歌曲自带的歌词来源）或绑定的本地歌词',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.lyric.load.cache',
      impls: 'many',
      merge: 'first',
      phases: <String>['before', 'impl', 'after'],
      dispatch: 'async',
      timeoutMs: 8000,
      cache: 'byIdentity',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: false,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: false,
      title: '歌词加载 · 歌词缓存',
      depict: '读歌词缓存（按音源身份、md5、sha1、大小与时长命中）',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.lyric.load.builtin',
      impls: 'many',
      merge: 'first',
      phases: <String>['before', 'impl', 'after'],
      dispatch: 'async',
      timeoutMs: 8000,
      cache: 'byIdentity',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: false,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: false,
      title: '歌词加载 · 内置歌词',
      depict: '读内置歌词：播放器元数据标签，以及媒体解码器从音频文件 / 缓存流里读出的标签歌词',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.lyric.load.builtout',
      impls: 'many',
      merge: 'first',
      phases: <String>['before', 'impl', 'after'],
      dispatch: 'async',
      timeoutMs: 8000,
      cache: 'byIdentity',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: false,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: false,
      title: '歌词加载 · 外置歌词',
      depict: '读外置歌词（同名 .lrc、云盘与媒体库的歌词接口）',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.lyric.load.match',
      impls: 'many',
      merge: 'first',
      phases: <String>['before', 'impl', 'after'],
      dispatch: 'async',
      timeoutMs: 8000,
      cache: 'byIdentity',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: false,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: false,
      title: '歌词加载 · 自动匹配',
      depict: '自动匹配歌词（按歌名 / 歌手 / hash / 大小 / 时长要推荐歌词）',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.media.spectrum.extract',
      impls: 'many',
      merge: 'first',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 30000,
      cache: 'byIdentity',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: false,
      commandTitle: '',
      consent: '',
      mcp: true,
      mcpName: 'GetAudioSpectrum',
      mcpFormat: 'text',
      mcpTitle: '',
      mcpDepict: '',
      plugin: false,
      title: '',
      depict: '',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.media.chorus.analyse',
      impls: 'many',
      merge: 'first',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 20000,
      cache: 'byIdentity',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: false,
      commandTitle: '',
      consent: '',
      mcp: true,
      mcpName: 'AnalyseAudioChorus',
      mcpFormat: 'text',
      mcpTitle: '',
      mcpDepict: '',
      plugin: false,
      title: '',
      depict: '',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.media.palette.analyse',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 800,
      cache: 'byIdentity',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: false,
      commandTitle: '',
      consent: '',
      mcp: true,
      mcpName: 'AnalyseImageMainColors',
      mcpFormat: 'text',
      mcpTitle: '',
      mcpDepict: '',
      plugin: false,
      title: '',
      depict: '',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.feature.point.call',
      impls: 'many',
      merge: 'first',
      phases: <String>['before', 'impl', 'after'],
      dispatch: 'async',
      timeoutMs: 0,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[
        MusicxxCapabilityParamDecl(
          name: 'id',
          type: 'string',
          description: '功能埋点 id（见 `musicxx.feature.point.list`）',
          required: true,
        ),
        MusicxxCapabilityParamDecl(
          name: 'args',
          type: 'object',
          description: '交给实现的参数（键由该功能埋点定义）',
        ),
        MusicxxCapabilityParamDecl(
          name: 'refresh',
          type: 'boolean',
          description: '跳过值缓存重新算',
          defaultValue: false,
        ),
      ],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '调用功能埋点',
      depict: '调用一个功能埋点（应用留出的或插件自己声明的）；只读值缓存，不改应用状态',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.app.foreground',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 0,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '',
      depict: '',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.app.background',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 0,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '',
      depict: '',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.user.info',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: false,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '当前用户',
      depict: '读当前登录用户的用户名、uid 与头像（只读）',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.player.play',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '',
      depict: '',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.player.pause',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '',
      depict: '',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.player.toggle',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '',
      depict: '',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.player.stop',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '',
      depict: '',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.player.next',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '',
      depict: '',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.player.prev',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '',
      depict: '',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.player.playSrc',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '按来源播放',
      depict: '播放一个或多个音源（文件 / 链接 / 音源字符串；多个作为临时歌单）',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.player.setVolume',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[
        MusicxxCapabilityParamDecl(
          name: 'volume',
          type: 'number',
          description: '应用内音量（0~1；大于 1 按百分比处理）',
          required: true,
          minimum: 0,
          maximum: 100,
        ),
      ],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '设置应用内音量',
      depict: '把应用内音量改到 0~1（大于 1 按百分比处理），不影响系统音量',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.player.setSpeed',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[
        MusicxxCapabilityParamDecl(
          name: 'speed',
          type: 'number',
          description: '播放速度（1 = 原速）',
          required: true,
          minimum: 0.25,
          maximum: 8,
        ),
      ],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '设置播放速度',
      depict: '把播放速度改到 0.25~8 倍（1 = 原速）',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.player.setPitch',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[
        MusicxxCapabilityParamDecl(
          name: 'pitch',
          type: 'number',
          description: '音调（1 = 原调）',
          required: true,
          minimum: 0.25,
          maximum: 2,
        ),
      ],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '设置音调',
      depict: '把音调改到 0.25~2 倍（1 = 原调），不影响播放速度',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.player.setQuality',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[
        MusicxxCapabilityParamDecl(
          name: 'quality',
          type: 'string',
          description: '音质（AudioQuality_e 的名字）',
          required: true,
        ),
      ],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '设置音质',
      depict: '选在线音源播放时想要的音质（AudioQuality_e 的名字）',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.player.setLoopMode',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[
        MusicxxCapabilityParamDecl(
          name: 'mode',
          type: 'enum',
          description: '播放模式（PlaylistLoopMode_e 的名字）',
          required: true,
          options: <String>['Order', 'RealRand', 'Only', 'SimulateRand', 'SimulateRandReflush'],
        ),
      ],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '设置播放模式',
      depict: '改播放模式（Order / RealRand / Only / SimulateRand / SimulateRandReflush）',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.player.mpv.get',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[
        MusicxxCapabilityParamDecl(
          name: 'name',
          type: 'string',
          description: 'mpv 属性名（原样交给 mpv，节点型属性用 `track-list/0/codec` 这种路径）',
          required: true,
        ),
      ],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: true,
      mcpName: 'GetMpvProperty',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '读 mpv 属性',
      depict: '按 MPV_FORMAT_STRING 读一条 mpv 属性（不做禁读；节点型属性读不了时带回 mpv 的错误码）',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.player.mpv.set',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[
        MusicxxCapabilityParamDecl(
          name: 'name',
          type: 'string',
          description: 'mpv 属性名',
          required: true,
        ),
        MusicxxCapabilityParamDecl(
          name: 'value',
          type: 'string',
          description: '要写的值（文本；布尔写 yes / no）',
          required: true,
        ),
      ],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: true,
      mcpName: 'SetMpvProperty',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '写 mpv 属性',
      depict: '把一条属性原样写进 mpv（不做检查；写错的后果由调用方承担）',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.player.mpv.command',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[
        MusicxxCapabilityParamDecl(
          name: 'args',
          type: 'array',
          description: 'mpv 命令的参数数组（第一项是命令名，例如 ["frame-step"]）',
          required: true,
        ),
      ],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: true,
      mcpName: 'RunMpvCommand',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '执行 mpv 命令',
      depict: '把一条 mpv 命令（参数数组）原样交给播放内核执行',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.player.mpv.filter',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[
        MusicxxCapabilityParamDecl(
          name: 'action',
          type: 'enum',
          description: '加 / 删槽位，或列当前槽位',
          defaultValue: 'set',
          options: <String>['set', 'remove', 'list'],
        ),
        MusicxxCapabilityParamDecl(
          name: 'target',
          type: 'enum',
          description: '音频滤镜（af）或视频滤镜（vf）',
          defaultValue: 'audio',
          options: <String>['audio', 'video'],
        ),
        MusicxxCapabilityParamDecl(
          name: 'name',
          type: 'string',
          description: '槽位名（1~64 位字母数字与 _ - .；list 时不用）',
        ),
        MusicxxCapabilityParamDecl(
          name: 'value',
          type: 'string',
          description: '滤镜串（set 必填，例如 stereotools=mlev=1:slev=1.8）',
        ),
      ],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: true,
      mcpName: 'SetMpvFilter',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '音视频滤镜槽位',
      depict: '按槽位加 / 删音频（af）或视频（vf）滤镜，与音效 / 均衡器 / 音调共存',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.songlist.list',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '',
      depict: '',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.songlist.listSongs',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[
        MusicxxCapabilityParamDecl(
          name: 'pid',
          type: 'integer',
          description: '歌单 pid',
          required: true,
        ),
        MusicxxCapabilityParamDecl(
          name: 'type',
          type: 'string',
          description: '歌单类型提示（local / 其它）；pid 不在当前歌单表里时用它构造',
        ),
        MusicxxCapabilityParamDecl(
          name: 'limit',
          type: 'integer',
          description: '最多返回几首',
          defaultValue: 200,
          minimum: 1,
        ),
        MusicxxCapabilityParamDecl(
          name: 'offset',
          type: 'integer',
          description: '从第几首开始',
          defaultValue: 0,
          minimum: 0,
        ),
        MusicxxCapabilityParamDecl(
          name: 'detail',
          type: 'boolean',
          description: '给完整字段（改歌信息前先读一遍用）',
          defaultValue: false,
        ),
      ],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '读歌单歌曲',
      depict: '读一张歌单（或当前播放列表）里的歌曲，可截断与要完整字段',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.songlist.play',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[
        MusicxxCapabilityParamDecl(
          name: 'pid',
          type: 'integer',
          description: '歌单 pid',
          required: true,
        ),
        MusicxxCapabilityParamDecl(
          name: 'index',
          type: 'integer',
          description: '从第几首开始（缺省 / 越界都是第一首）',
          minimum: 0,
        ),
      ],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '播放歌单',
      depict: '打开一张歌单并从指定位置开始播',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.songlist.addSong',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[
        MusicxxCapabilityParamDecl(
          name: 'pid',
          type: 'integer',
          description: '目标歌单 pid',
          required: true,
        ),
        MusicxxCapabilityParamDecl(
          name: 'songs',
          type: 'array',
          description: '要加的歌（与 song 二选一）',
          itemType: 'any',
        ),
        MusicxxCapabilityParamDecl(
          name: 'song',
          type: 'any',
          description: '单首写成对象（与 songs 二选一）',
        ),
        MusicxxCapabilityParamDecl(
          name: 'dedup',
          type: 'boolean',
          description: '跳过已经在歌单里的歌',
          defaultValue: true,
        ),
      ],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '',
      depict: '',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.songlist.removeSong',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[
        MusicxxCapabilityParamDecl(
          name: 'pid',
          type: 'integer',
          description: '歌单 pid',
          required: true,
        ),
        MusicxxCapabilityParamDecl(
          name: 'sid',
          type: 'integer',
          description: '要删的一首（与 sids 二选一）',
        ),
        MusicxxCapabilityParamDecl(
          name: 'sids',
          type: 'array',
          description: '要删的多首 sid',
          itemType: 'any',
        ),
      ],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '从歌单移除歌曲',
      depict: '把歌从保存下来的歌单里删掉（sid 或 sids，可多个）',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.songlist.create',
      impls: 'one',
      merge: '',
      phases: <String>['before'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[
        MusicxxCapabilityParamDecl(
          name: 'name',
          type: 'string',
          description: '歌单名称',
          required: true,
        ),
        MusicxxCapabilityParamDecl(
          name: 'type',
          type: 'string',
          description: '`local`（本地）或 `net` / `online`（在线，需要先登录）',
          defaultValue: 'local',
        ),
        MusicxxCapabilityParamDecl(
          name: 'songs',
          type: 'array',
          description: '顺手加进来的歌（与 song 二选一）',
          itemType: 'any',
        ),
        MusicxxCapabilityParamDecl(
          name: 'song',
          type: 'any',
          description: '单首写成对象（与 songs 二选一）',
        ),
        MusicxxCapabilityParamDecl(
          name: 'dedup',
          type: 'boolean',
          description: '跳过已经在歌单里的歌',
          defaultValue: true,
        ),
      ],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '新建歌单',
      depict: '新建一张本地或在线歌单，可以顺手把歌加进去（插件可以在提交前改信息或拦下）',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.songlist.update',
      impls: 'one',
      merge: '',
      phases: <String>['before'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[
        MusicxxCapabilityParamDecl(
          name: 'pid',
          type: 'integer',
          description: '要改的歌单 pid',
          required: true,
        ),
        MusicxxCapabilityParamDecl(
          name: 'name',
          type: 'string',
          description: '新名称（1~50 个字符）',
        ),
        MusicxxCapabilityParamDecl(
          name: 'depict',
          type: 'string',
          description: '简介（空串 = 清空）',
        ),
        MusicxxCapabilityParamDecl(
          name: 'access',
          type: 'enum',
          description: '可见性',
          options: <String>['private', 'protected', 'public'],
        ),
        MusicxxCapabilityParamDecl(
          name: 'passwd',
          type: 'string',
          description: '访问密码（access 为 protected 时 4~10 位数字字母）',
        ),
        MusicxxCapabilityParamDecl(
          name: 'icon',
          type: 'string',
          description: '封面：本地绝对路径或 http(s) 链接，空串 = 清空',
        ),
        MusicxxCapabilityParamDecl(
          name: 'sort',
          type: 'enum',
          description: '歌单自己的排序方式（不是当前播放队列）',
          options: <String>['custom', 'name', 'artist', 'album', 'year', 'size', 'fileName', 'createdTime', 'lastedTime', 'appendTime', 'duration'],
        ),
        MusicxxCapabilityParamDecl(
          name: 'sortReverse',
          type: 'boolean',
          description: '倒序',
        ),
      ],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '改歌单信息',
      depict: '改一张歌单自己的名称 / 简介 / 封面 / 可见性 / 访问密码 / 排序方式（插件可以在提交前改信息或拦下）',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.songlist.updateSong',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '',
      depict: '',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.songlist.remove',
      impls: 'one',
      merge: '',
      phases: <String>['before'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[
        MusicxxCapabilityParamDecl(
          name: 'pid',
          type: 'integer',
          description: '要删的歌单 pid',
          required: true,
        ),
      ],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '删除歌单',
      depict: '删掉一张歌单（本地歌单、自己创建的在线歌单；收藏的别人歌单是取消收藏），插件可以在删除前拦下',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.songlist.favorite',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '收藏当前歌曲',
      depict: '收藏 / 取消收藏当前歌曲（「我喜欢」歌单），返回动作之后的状态',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.songlist.sync',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[
        MusicxxCapabilityParamDecl(
          name: 'pid',
          type: 'integer',
          description: '要同步的歌单 pid',
          required: true,
        ),
      ],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '同步歌单音源',
      depict: '把歌单绑定的音源重读一遍，新增的歌加进歌单',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.playlist.listSongs',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[
        MusicxxCapabilityParamDecl(
          name: 'limit',
          type: 'integer',
          description: '最多返回几首',
          defaultValue: 200,
          minimum: 1,
        ),
        MusicxxCapabilityParamDecl(
          name: 'offset',
          type: 'integer',
          description: '从第几首开始',
          defaultValue: 0,
          minimum: 0,
        ),
        MusicxxCapabilityParamDecl(
          name: 'detail',
          type: 'boolean',
          description: '给完整字段（改歌信息前先读一遍用）',
          defaultValue: false,
        ),
      ],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '读播放列表歌曲',
      depict: '读当前播放列表里的歌曲，可截断与要完整字段',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.playlist.playSong',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[
        MusicxxCapabilityParamDecl(
          name: 'sid',
          type: 'integer',
          description: '当前播放列表里的歌曲 sid',
          required: true,
        ),
      ],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '播播放列表里的歌',
      depict: '按 sid 播放当前播放列表里的某一首',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.playlist.addSong',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[
        MusicxxCapabilityParamDecl(
          name: 'songs',
          type: 'array',
          description: '要加的歌（与 song 二选一）',
          itemType: 'any',
        ),
        MusicxxCapabilityParamDecl(
          name: 'song',
          type: 'any',
          description: '单首写成对象（与 songs 二选一）',
        ),
        MusicxxCapabilityParamDecl(
          name: 'dedup',
          type: 'boolean',
          description: '跳过已经在播放列表里的歌',
          defaultValue: true,
        ),
        MusicxxCapabilityParamDecl(
          name: 'afterSid',
          type: 'integer',
          description: '插到这一首后面（缺省插在最前）',
        ),
      ],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '',
      depict: '',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.playlist.removeSong',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[
        MusicxxCapabilityParamDecl(
          name: 'sid',
          type: 'integer',
          description: '要删的一首（与 sids 二选一）',
        ),
        MusicxxCapabilityParamDecl(
          name: 'sids',
          type: 'array',
          description: '要删的多首 sid',
          itemType: 'any',
        ),
      ],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '从播放列表移除歌曲',
      depict: '只改当前播放队列（sid 或 sids，可多个）',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.playlist.updateSong',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '',
      depict: '',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.lyric.current.get',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[
        MusicxxCapabilityParamDecl(
          name: 'limit',
          type: 'integer',
          description: '最多返回几行（0 = 全部）',
          minimum: 0,
        ),
        MusicxxCapabilityParamDecl(
          name: 'word',
          type: 'boolean',
          description: '带逐字时间',
          defaultValue: false,
        ),
      ],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '当前歌词',
      depict: '读当前歌曲的歌词内容与逐行信息（limit 截断、word 带逐字）',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.lyric.current.update',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[
        MusicxxCapabilityParamDecl(
          name: 'lrcid',
          type: 'integer',
          description: '拟声云歌词 id（只接受云歌词）',
        ),
        MusicxxCapabilityParamDecl(
          name: 'offsetMs',
          type: 'number',
          description: '这首歌的歌词偏移（毫秒，±600000）',
          minimum: -600000,
          maximum: 600000,
        ),
      ],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '换当前歌词',
      depict: '改当前歌曲的拟声云歌词 id 或这首歌的歌词偏移',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.lyric.current.updateContent',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[
        MusicxxCapabilityParamDecl(
          name: 'lrc',
          type: 'string',
          description: '新的歌词文本（与 content 二选一）',
        ),
        MusicxxCapabilityParamDecl(
          name: 'content',
          type: 'string',
          description: '新的歌词文本（与 lrc 同义）',
        ),
      ],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '换显示歌词',
      depict: '直接换显示内容（不写缓存、不改歌曲绑定）',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.lyric.getBySrc',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[
        MusicxxCapabilityParamDecl(
          name: 'src',
          type: 'string',
          description: '歌词来源（与 type 一起给）',
        ),
        MusicxxCapabilityParamDecl(
          name: 'type',
          type: 'string',
          description: '歌词来源类型名',
        ),
        MusicxxCapabilityParamDecl(
          name: 'lrcid',
          type: 'integer',
          description: '拟声云歌词 id（与 type + src 二选一）',
        ),
        MusicxxCapabilityParamDecl(
          name: 'limit',
          type: 'integer',
          description: '最多返回几行（0 = 全部）',
          minimum: 0,
        ),
        MusicxxCapabilityParamDecl(
          name: 'word',
          type: 'boolean',
          description: '带逐字时间',
          defaultValue: false,
        ),
        MusicxxCapabilityParamDecl(
          name: 'refresh',
          type: 'boolean',
          description: '跳过缓存重新读',
          defaultValue: false,
        ),
      ],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '按来源取歌词',
      depict: '按音源或云歌词 id 读歌词，不换当前歌词',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.lyric.search',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[
        MusicxxCapabilityParamDecl(
          name: 'keyword',
          type: 'string',
          description: '搜索词（与 name + artist 二选一）',
        ),
        MusicxxCapabilityParamDecl(
          name: 'q',
          type: 'string',
          description: '搜索词（与 keyword 同义）',
        ),
        MusicxxCapabilityParamDecl(
          name: 'info',
          type: 'string',
          description: '整条搜索串（给了就不再看歌名歌手）',
        ),
        MusicxxCapabilityParamDecl(
          name: 'name',
          type: 'string',
          description: '歌名',
        ),
        MusicxxCapabilityParamDecl(
          name: 'artist',
          type: 'string',
          description: '歌手',
        ),
        MusicxxCapabilityParamDecl(
          name: 'limit',
          type: 'integer',
          description: '最多几条结果',
          defaultValue: 20,
          minimum: 1,
        ),
      ],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '搜索歌词',
      depict: '按关键词或歌名歌手搜拟声云歌词',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.ui.toast',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[
        MusicxxCapabilityParamDecl(
          name: 'text',
          type: 'string',
          description: '提示文字（与 message 同义）',
        ),
        MusicxxCapabilityParamDecl(
          name: 'message',
          type: 'string',
          description: '提示文字（与 text 同义）',
        ),
        MusicxxCapabilityParamDecl(
          name: 'kind',
          type: 'string',
          description: '`error` 时用错误样式，其余是普通轻提示',
        ),
      ],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '轻提示',
      depict: '弹一条轻提示（kind 为 error 时用错误样式）',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.ui.dialog',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[
        MusicxxCapabilityParamDecl(
          name: 'title',
          type: 'string',
          description: '标题',
        ),
        MusicxxCapabilityParamDecl(
          name: 'content',
          type: 'string',
          description: '正文（与 blocks 二选一）',
        ),
        MusicxxCapabilityParamDecl(
          name: 'message',
          type: 'string',
          description: '正文（与 content 同义）',
        ),
        MusicxxCapabilityParamDecl(
          name: 'blocks',
          type: 'array',
          description: '富内容块（与 content 二选一）',
          itemType: 'any',
        ),
        MusicxxCapabilityParamDecl(
          name: 'textConfirm',
          type: 'string',
          description: '确认键文字',
        ),
        MusicxxCapabilityParamDecl(
          name: 'textCancel',
          type: 'string',
          description: '取消键文字',
        ),
      ],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '确认弹窗',
      depict: '弹一个确认框（正文或用 blocks 写富内容），等用户点确定',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.ui.overlay.show',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: false,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '打开浮层',
      depict: '用自己注册在 musicxx.ui.overlay 上的内容打开一层浮层，等用户关掉；参数 {id, args?, title?, depict?, dismissible?, textConfirm?, textCancel?, size?}',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.ui.overlay.close',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: false,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '',
      depict: '关掉自己在显示的浮层（不给 id 时关当前那个）',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.ui.openRoute',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[
        MusicxxCapabilityParamDecl(
          name: 'route',
          type: 'string',
          description: '页面地址（官方路由名，或 `ext://<插件id>/<内容 id>`）',
          required: true,
        ),
        MusicxxCapabilityParamDecl(
          name: 'arguments',
          type: 'object',
          description: '交给页面的参数',
        ),
      ],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '打开页面',
      depict: '跳到官方页面或插件页面（ext://<插件id>/<内容 id>）',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.ui.playing.openMenu',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '播放页「更多」菜单',
      depict: '打开播放页的「更多」菜单（与底部控制栏的菜单按钮、右上角的「更多」快捷功能同一份内容）',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.ui.drive.pickSongs',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: false,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '',
      depict: '',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.ui.drive.pickDir',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: false,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '',
      depict: '',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.ui.drive.browse',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: false,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '浏览插件网盘',
      depict: '打开某个插件音源的浏览器（可指定分类与起始路径）',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.ui.setFontFamily',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[
        MusicxxCapabilityParamDecl(
          name: 'fontFamily',
          type: 'string',
          description: '要用的字体名（空串 = 恢复默认）',
        ),
      ],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '切换字体',
      depict: '把界面字体换成已注册的字体（空串 = 恢复默认）',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.ui.getFontFamily',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '',
      depict: '',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.ui.setAnimatedLevel',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[
        MusicxxCapabilityParamDecl(
          name: 'value',
          type: 'enum',
          description: '动画等级（枚举 id；插件调用也接受整数编码 -1 / 10 / 20 / 30 / 40 / 50）',
          required: true,
          options: <String>['undefined', 'disable', 'low', 'medium', 'high', 'max'],
        ),
      ],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '设置动画等级',
      depict: '把界面动画等级改成指定值（越高动画越多，越低越省电）',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.ui.setParticleAnimate',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[
        MusicxxCapabilityParamDecl(
          name: 'value',
          type: 'boolean',
          description: 'true = 打开粒子动画，false = 关闭',
          required: true,
        ),
      ],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '设置粒子动画',
      depict: '开关点击与拖动时的粒子效果',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.ui.setSongIconRotate',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[
        MusicxxCapabilityParamDecl(
          name: 'value',
          type: 'boolean',
          description: 'true = 打开歌曲图旋转，false = 关闭',
          required: true,
        ),
      ],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '设置歌曲图旋转',
      depict: '开关播放时圆形歌曲图的旋转',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.ui.setSongIconWave',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[
        MusicxxCapabilityParamDecl(
          name: 'value',
          type: 'boolean',
          description: 'true = 打开歌曲图波浪，false = 关闭',
          required: true,
        ),
      ],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '设置歌曲图波浪',
      depict: '开关播放时歌曲图随节拍起伏',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.ui.setIndexBarVisible',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[
        MusicxxCapabilityParamDecl(
          name: 'value',
          type: 'boolean',
          description: 'true = 显示列表索引栏，false = 隐藏',
          required: true,
        ),
      ],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '显示/隐藏列表索引栏',
      depict: '显示或隐藏全局列表右侧的索引栏（字母 / 数字快速定位条）',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.theme.setCurrent',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '切换当前主题',
      depict: '只切显示的主题（不改主题模式、不写用户的模式设置、不暂停跟随）',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.theme.setMode',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '设置主题模式',
      depict: '改主题模式（跟随系统 / 跟随时间 / 跟随屏幕亮度 / 固定白昼 / 固定夜间）并立即生效',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.theme.setTempMode',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '临时切换主题',
      depict: '临时切一次主题（toggle = 明暗互切）；会暂停主题跟随',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.ui.loadFont',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[
        MusicxxCapabilityParamDecl(
          name: 'family',
          type: 'string',
          description: '注册到主程序的字体名',
          required: true,
        ),
        MusicxxCapabilityParamDecl(
          name: 'path',
          type: 'string',
          description: '字体文件路径（与 data 二选一）',
        ),
        MusicxxCapabilityParamDecl(
          name: 'data',
          type: 'string',
          description: '字体字节的 base64（与 path 二选一）',
        ),
        MusicxxCapabilityParamDecl(
          name: 'apply',
          type: 'boolean',
          description: '加载后立即使用（false = 只注册）',
          defaultValue: true,
        ),
      ],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '加载字体',
      depict: '从文件或 base64 注册一个字体（apply = 加载后立即使用）',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.storage.get',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: false,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '读插件存储',
      depict: '读插件私有存储里的一个键（命名空间可省）',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.storage.set',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: false,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '写插件存储',
      depict: '把值写进插件私有存储（值可以是任意 JSON）',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.storage.delete',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: false,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '删插件存储',
      depict: '删掉插件私有存储里的一个键',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.storage.list',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: false,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '列出插件存储',
      depict: '列出插件私有存储里的键（命名空间可省）',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.fs.stat',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: false,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '查看本地路径',
      depict: '看一个本地路径存不存在、是不是目录、多大、什么时候改过',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.fs.list',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: false,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '列出本地目录',
      depict: '列出一个本地目录下的条目（名称 / 是否目录 / 大小 / 修改时间）',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.fs.read',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: false,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '读本地文件',
      depict: '从本地文件读一段字节（base64），给插件做转流 / 预览用',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.net.fetch',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '',
      depict: '',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.net.download',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '',
      depict: '',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.ui.slot.list',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[
        MusicxxCapabilityParamDecl(
          name: 'slot',
          type: 'string',
          description: '只看一个槽位（缺省看全部）',
        ),
      ],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '列出可选槽位',
      depict: '列出多注册者可选的槽位与候选（可以只看一个槽位）',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.ui.slot.current',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[
        MusicxxCapabilityParamDecl(
          name: 'slot',
          type: 'string',
          description: '槽位 id（缺省用默认槽位）',
        ),
      ],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '当前槽位项',
      depict: '读某个槽位当前选中的项（缺省槽位是播放页背景）',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.ui.slot.set',
      impls: 'one',
      merge: '',
      phases: <String>['before', 'impl', 'after'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[
        MusicxxCapabilityParamDecl(
          name: 'slot',
          type: 'string',
          description: '槽位 id（缺省用默认槽位）',
        ),
        MusicxxCapabilityParamDecl(
          name: 'id',
          type: 'string',
          description: '候选 id（见 `musicxx.ui.slot.list`）',
          required: true,
        ),
      ],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '设置槽位项',
      depict: '把某个槽位换成指定候选（插件项与内置项同一份列表）；前后链能改目标或拦下这次切换',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.ui.slot.info',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 0,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '界面槽位与内容',
      depict: '槽位表（应用的 + 插件声明的）+ 内容注册 + 每条内容的 rev / 最近一次失败 / 字节数',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.ui.slot.vars',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 0,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '槽位变量值',
      depict: '某个槽位上每条内容拿到的变量值（含插件广播频道），排障用',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.ui.slot.update',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: false,
      title: '要求重生成内容',
      depict: '让某个槽位上的内容再生成一次（与插件侧 `musicxx.ui.slot.update` 同义）',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.ui.playing.foreground.set',
      impls: 'one',
      merge: '',
      phases: <String>['before', 'impl', 'after'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[
        MusicxxCapabilityParamDecl(
          name: 'style',
          type: 'string',
          description: 'mask（默认）/ neumorphism',
        ),
        MusicxxCapabilityParamDecl(
          name: 'colors',
          type: 'object',
          description: '{main?, cross?, block?}，颜色串 #rrggbb 或 #aarrggbb',
        ),
        MusicxxCapabilityParamDecl(
          name: 'clear',
          type: 'boolean',
          description: 'true = 清空回主题默认',
        ),
      ],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '设置播放页前景',
      depict: '播放页背景插件指定前景样式与三色（只有当前生效的插件项能调）',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.player.audioEffect.list',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '列出音效',
      depict: '列出内置预设与插件注册的音效，以及当前选中的那一项',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.player.audioEffect.get',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '当前音效',
      depict: '读当前选中的音效（没有时 id 为空串）',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.player.audioEffect.set',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[
        MusicxxCapabilityParamDecl(
          name: 'id',
          type: 'string',
          description: '音效 id（`musicxx.<短名>` 或插件 UI 项 id；`musicxx.none` = 取消）',
          required: true,
        ),
      ],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '设置音效',
      depict: '把音效设成指定 id（`musicxx.none` / 空串 = 取消）',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.media.palette.get',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[
        MusicxxCapabilityParamDecl(
          name: 'force',
          type: 'boolean',
          description: '跳过缓存重新取色',
          defaultValue: false,
        ),
      ],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '封面取色',
      depict: '取当前封面的主色调（force 时跳缓存重算）',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.media.cover',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '',
      depict: '',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.media.cover.set',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '设置当前歌曲图片',
      depict: '把给定图片设为当前正在播放歌曲的图；可选再给 96 缩略图，不给时统一用整图',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.media.cover.resolve',
      impls: 'many',
      merge: 'first',
      phases: <String>['before', 'impl', 'after'],
      dispatch: 'async',
      timeoutMs: 3000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: false,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: false,
      title: '指定当前歌曲图片',
      depict: '决定当前歌曲用哪张图片（外置插件 → 歌曲信息 → 图片缓存 → 媒体内嵌图）',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.media.palette.set',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '',
      depict: '',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.media.bindImage',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: false,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '登记插件图片',
      depict: '把一张图片（base64）按 key 登记给主程序的图片槽位',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.media.unbindImage',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: false,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '撤销插件图片',
      depict: '按 key 撤销之前登记的图片',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.media.spectrum',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '',
      depict: '',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.media.kernel',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[
        MusicxxCapabilityParamDecl(
          name: 'part',
          type: 'string',
          description: '要读的段（缺省 all）',
          defaultValue: 'all',
        ),
        MusicxxCapabilityParamDecl(
          name: 'refresh',
          type: 'boolean',
          description: '重新探测（不用上次的结果）',
          defaultValue: false,
        ),
      ],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: true,
      mcpName: 'GetMediaKernelInfo',
      mcpFormat: 'text',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '媒体内核信息',
      depict: '读播放内核与解码信息（part 选段，refresh 重新探测）',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.feature.point.list',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[
        MusicxxCapabilityParamDecl(
          name: 'id',
          type: 'string',
          description: '只看一个功能埋点（缺省看全部）',
        ),
        MusicxxCapabilityParamDecl(
          name: 'provided',
          type: 'boolean',
          description: '只看有人提供实现的',
          defaultValue: false,
        ),
      ],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '功能埋点清单',
      depict: '列出功能埋点与实现行（谁在提供、哪个阶段、排第几、有没有被关掉）',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.feature.point.define',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: false,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '声明功能埋点',
      depict: '声明一个自己的功能埋点（`plugin.<自己的插件 id>.<名字>`），实现是那条通用通道的处理器',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.feature.point.undefine',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: false,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '收回功能埋点',
      depict: '收回自己声明的功能埋点（停用 / 卸载会自动撤）',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.source.define',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: false,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '声明音源类型',
      depict: '声明一个自己的音源类型（`plugin.<自己的插件 id>.<类型名>`），播放地址由音源解析给出',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.source.undefine',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: false,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '收回音源类型',
      depict: '收回自己声明的音源类型；给了 `view` 时只撤那一个浏览分类',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.source.list',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '',
      depict: '',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.source.browse',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: false,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '声明可浏览来源',
      depict: '声明这个音源类型可以浏览挑歌（一个类型可以有多个分类，界面复用内置网盘那一套）',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.capability.subscribers',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: false,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '能力订阅 / 实现行',
      depict: '读某条能力当前的实现行（谁提供、什么形态、在哪个阶段、排第几）',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.host.openUrl',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[
        MusicxxCapabilityParamDecl(
          name: 'url',
          type: 'string',
          description: '交给系统打开的地址（协议不限）',
          required: true,
        ),
      ],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '打开链接',
      depict: '把地址交给系统打开（协议不限）',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.host.clipboard',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[
        MusicxxCapabilityParamDecl(
          name: 'text',
          type: 'string',
          description: '要写入剪贴板的文本',
          required: true,
        ),
      ],
      cli: true,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '写剪贴板',
      depict: '把文本写进系统剪贴板',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.host.getPath',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: false,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '',
      depict: '',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.stats.reportMemory',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: false,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '自报内存占用',
      depict: '插件自报内存占用（字节；只观测不限制）',
    ),
    MusicxxCapabilityDecl(
      id: 'musicxx.stats.reportMetric',
      impls: 'one',
      merge: '',
      phases: <String>['impl'],
      dispatch: 'async',
      timeoutMs: 5000,
      cache: 'none',
      params: const <MusicxxCapabilityParamDecl>[],
      cli: false,
      commandTitle: '',
      consent: '',
      mcp: false,
      mcpName: '',
      mcpFormat: 'json',
      mcpTitle: '',
      mcpDepict: '',
      plugin: true,
      title: '自报自定义指标',
      depict: '插件自报一个自定义指标（名字 + 任意 JSON 值；只观测）',
    ),
  ];

  /// 全部广播声明（按声明顺序）
  static const List<MusicxxBroadcastDecl> broadcasts = <MusicxxBroadcastDecl>[
    MusicxxBroadcastDecl(
      id: 'musicxx.app.started',
      cache: 'none',
      publish: 'owner',
      pushOnSubscribe: false,
      coalesce: true,
      scope: 'app',
      type: '',
      options: <String>[],
      title: '应用启动',
      depict: '主程序启动阶段（业务 Store 与插件框架都就绪之后）派发一次',
    ),
    MusicxxBroadcastDecl(
      id: 'musicxx.app.ready',
      cache: 'none',
      publish: 'owner',
      pushOnSubscribe: false,
      coalesce: true,
      scope: 'app',
      type: '',
      options: <String>[],
      title: '应用就绪',
      depict: '应用初始化收尾（首屏与数据都就绪）派发一次，比应用启动晚',
    ),
    MusicxxBroadcastDecl(
      id: 'musicxx.app.lifecycle',
      cache: 'latest',
      publish: 'owner',
      pushOnSubscribe: true,
      coalesce: false,
      scope: 'app',
      type: 'string',
      options: <String>['foreground', 'background'],
      title: '前后台状态',
      depict: '应用现在在前台还是后台（变化时发布，订阅即拿到当前值）',
    ),
    MusicxxBroadcastDecl(
      id: 'musicxx.player.source.resolved',
      cache: 'none',
      publish: 'owner',
      pushOnSubscribe: false,
      coalesce: true,
      scope: 'app',
      type: '',
      options: <String>[],
      title: '音源解析完成',
      depict: '某个音源解析完成（拿到真正播放用的路径与请求头）；载荷里没有直链与 token',
    ),
    MusicxxBroadcastDecl(
      id: 'musicxx.player.stateChanged',
      cache: 'none',
      publish: 'owner',
      pushOnSubscribe: false,
      coalesce: true,
      scope: 'app',
      type: '',
      options: <String>[],
      title: '播放状态变化',
      depict: '播放状态变化（播放 / 暂停 / 停止 / 结束）时发布；播放进度不走这条广播',
    ),
    MusicxxBroadcastDecl(
      id: 'musicxx.player.position',
      cache: 'latest',
      publish: 'owner',
      pushOnSubscribe: true,
      coalesce: false,
      scope: 'app',
      type: 'json',
      options: <String>[],
      title: '播放进度',
      depict: '播放进度（不限频，按播放内核上报的节奏发布）；只读，改位置调用能力 musicxx.player.seek',
    ),
    MusicxxBroadcastDecl(
      id: 'musicxx.player.completed',
      cache: 'none',
      publish: 'owner',
      pushOnSubscribe: false,
      coalesce: true,
      scope: 'app',
      type: '',
      options: <String>[],
      title: '一曲播放完成',
      depict: '一曲播放完成（正常结束或按完成处理）之后发布；不代表已经切歌',
    ),
    MusicxxBroadcastDecl(
      id: 'musicxx.song.changed',
      cache: 'none',
      publish: 'owner',
      pushOnSubscribe: false,
      coalesce: true,
      scope: 'app',
      type: '',
      options: <String>[],
      title: '切歌',
      depict: '切歌时发布（发布前调用方已更新 `musicxx.state.*` 广播与封面）',
    ),
    MusicxxBroadcastDecl(
      id: 'musicxx.media.cover.changed',
      cache: 'none',
      publish: 'owner',
      pushOnSubscribe: false,
      coalesce: true,
      scope: 'app',
      type: '',
      options: <String>[],
      title: '封面变化',
      depict: '当前歌曲的封面发生变化（换歌、换封面图、封面被清空）；载荷里没有直链与图片字节',
    ),
    MusicxxBroadcastDecl(
      id: 'musicxx.ui.animatedLevel',
      cache: 'latest',
      publish: 'owner',
      pushOnSubscribe: true,
      coalesce: false,
      scope: 'app',
      type: 'string',
      options: <String>['undefined', 'disable', 'low', 'medium', 'high', 'max'],
      title: '动画等级',
      depict: '界面动画等级（越高动画越多）；只读，改等级调用能力 musicxx.ui.setAnimatedLevel',
    ),
    MusicxxBroadcastDecl(
      id: 'musicxx.ui.particleAnimate',
      cache: 'latest',
      publish: 'owner',
      pushOnSubscribe: true,
      coalesce: false,
      scope: 'app',
      type: 'bool',
      options: <String>[],
      title: '粒子动画',
      depict: '点击与拖动时的粒子效果开关；只读，改开关调用能力 musicxx.ui.setParticleAnimate',
    ),
    MusicxxBroadcastDecl(
      id: 'musicxx.ui.songIconRotate',
      cache: 'latest',
      publish: 'owner',
      pushOnSubscribe: true,
      coalesce: false,
      scope: 'app',
      type: 'bool',
      options: <String>[],
      title: '歌曲图旋转',
      depict: '播放时圆形歌曲图旋转的开关；只读，改开关调用能力 musicxx.ui.setSongIconRotate',
    ),
    MusicxxBroadcastDecl(
      id: 'musicxx.ui.songIconWave',
      cache: 'latest',
      publish: 'owner',
      pushOnSubscribe: true,
      coalesce: false,
      scope: 'app',
      type: 'bool',
      options: <String>[],
      title: '歌曲图波浪',
      depict: '播放时歌曲图随节拍起伏的开关；只读，改开关调用能力 musicxx.ui.setSongIconWave',
    ),
    MusicxxBroadcastDecl(
      id: 'musicxx.ui.indexBarVisible',
      cache: 'latest',
      publish: 'owner',
      pushOnSubscribe: true,
      coalesce: false,
      scope: 'app',
      type: 'bool',
      options: <String>[],
      title: '列表索引栏',
      depict: '全局列表右侧的索引栏是否显示；只读，改开关调用能力 musicxx.ui.setIndexBarVisible',
    ),
    MusicxxBroadcastDecl(
      id: 'musicxx.ui.fontFamily',
      cache: 'latest',
      publish: 'owner',
      pushOnSubscribe: true,
      coalesce: false,
      scope: 'app',
      type: 'string',
      options: <String>[],
      title: '全局字体',
      depict: '界面现在用的字体名（默认字体时是 default）；只读，切换字体调用能力 musicxx.ui.setFontFamily',
    ),
    MusicxxBroadcastDecl(
      id: 'musicxx.theme.available',
      cache: 'latest',
      publish: 'owner',
      pushOnSubscribe: true,
      coalesce: false,
      scope: 'app',
      type: 'json',
      options: <String>[],
      title: '可用主题',
      depict: '主题目录（静态列表：id / 标题 / 明暗）',
    ),
    MusicxxBroadcastDecl(
      id: 'musicxx.theme.current',
      cache: 'latest',
      publish: 'owner',
      pushOnSubscribe: true,
      coalesce: false,
      scope: 'app',
      type: 'string',
      options: <String>['mimicryLight', 'mimicryNight'],
      title: '当前主题',
      depict: '当前显示的主题 id；只读，切主题调用能力 musicxx.theme.setCurrent / musicxx.theme.setTempMode',
    ),
    MusicxxBroadcastDecl(
      id: 'musicxx.theme.mode',
      cache: 'latest',
      publish: 'owner',
      pushOnSubscribe: true,
      coalesce: false,
      scope: 'app',
      type: 'string',
      options: <String>['light', 'night', 'followSystem', 'followTime', 'followScreenBrightness'],
      title: '主题切换模式',
      depict: '跟随系统 / 跟随时间 / 跟随屏幕亮度，或固定白昼、夜间；只读，改模式调用能力 musicxx.theme.setMode',
    ),
    MusicxxBroadcastDecl(
      id: 'musicxx.state.app',
      cache: 'latest',
      publish: 'owner',
      pushOnSubscribe: true,
      coalesce: true,
      scope: 'app',
      type: '',
      options: <String>[],
      title: '应用状态',
      depict: '`cache: latest` 的广播频道：所有者发布，插件订阅即拿到当前值，也可以同步读',
    ),
    MusicxxBroadcastDecl(
      id: 'musicxx.state.player',
      cache: 'latest',
      publish: 'owner',
      pushOnSubscribe: true,
      coalesce: true,
      scope: 'app',
      type: '',
      options: <String>[],
      title: '播放器状态',
      depict: '`cache: latest` 的广播频道：所有者发布，插件订阅即拿到当前值，也可以同步读',
    ),
    MusicxxBroadcastDecl(
      id: 'musicxx.state.song',
      cache: 'latest',
      publish: 'owner',
      pushOnSubscribe: true,
      coalesce: true,
      scope: 'app',
      type: '',
      options: <String>[],
      title: '当前歌曲',
      depict: '`cache: latest` 的广播频道：所有者发布，插件订阅即拿到当前值，也可以同步读',
    ),
    MusicxxBroadcastDecl(
      id: 'musicxx.state.playlist',
      cache: 'latest',
      publish: 'owner',
      pushOnSubscribe: true,
      coalesce: true,
      scope: 'app',
      type: '',
      options: <String>[],
      title: '当前播放列表',
      depict: '`cache: latest` 的广播频道：所有者发布，插件订阅即拿到当前值，也可以同步读',
    ),
    MusicxxBroadcastDecl(
      id: 'musicxx.state.lyric.current.info',
      cache: 'latest',
      publish: 'owner',
      pushOnSubscribe: true,
      coalesce: true,
      scope: 'app',
      type: 'json',
      options: <String>[],
      title: '当前歌词信息',
      depict: '当前歌词的信息与全量内容（不含高亮行、高亮下标）',
    ),
    MusicxxBroadcastDecl(
      id: 'musicxx.state.lyric.current.highlight',
      cache: 'latest',
      publish: 'owner',
      pushOnSubscribe: true,
      coalesce: true,
      scope: 'app',
      type: 'json',
      options: <String>[],
      title: '当前高亮歌词',
      depict: '当前高亮的那一句歌词（只在行变化时发布，不跟随播放进度）',
    ),
    MusicxxBroadcastDecl(
      id: 'musicxx.state.songlist.list',
      cache: 'latest',
      publish: 'owner',
      pushOnSubscribe: true,
      coalesce: true,
      scope: 'app',
      type: 'json',
      options: <String>[],
      title: '歌单列表',
      depict: '保存下来的歌单列表快照（我的 / 我喜欢 / 本地 + 当前列表）',
    ),
    MusicxxBroadcastDecl(
      id: 'musicxx.state.env',
      cache: 'latest',
      publish: 'owner',
      pushOnSubscribe: true,
      coalesce: true,
      scope: 'app',
      type: '',
      options: <String>[],
      title: '运行环境',
      depict: '`cache: latest` 的广播频道：所有者发布，插件订阅即拿到当前值，也可以同步读',
    ),
    MusicxxBroadcastDecl(
      id: 'musicxx.state.uiSlots',
      cache: 'latest',
      publish: 'owner',
      pushOnSubscribe: true,
      coalesce: true,
      scope: 'app',
      type: '',
      options: <String>[],
      title: '渲染槽位状态',
      depict: '`cache: latest` 的广播频道：所有者发布，插件订阅即拿到当前值，也可以同步读',
    ),
    MusicxxBroadcastDecl(
      id: 'musicxx.state.spectrum',
      cache: 'latest',
      publish: 'owner',
      pushOnSubscribe: true,
      coalesce: true,
      scope: 'app',
      type: '',
      options: <String>[],
      title: '当前频谱',
      depict: '`cache: latest` 的广播频道：所有者发布，插件订阅即拿到当前值，也可以同步读',
    ),
    MusicxxBroadcastDecl(
      id: 'musicxx.value.app.foreground',
      cache: 'latest',
      publish: 'owner',
      pushOnSubscribe: true,
      coalesce: false,
      scope: 'app',
      type: 'bool',
      options: <String>[],
      title: '',
      depict: '应用是否在前台',
    ),
    MusicxxBroadcastDecl(
      id: 'musicxx.app.version',
      cache: 'latest',
      publish: 'owner',
      pushOnSubscribe: true,
      coalesce: false,
      scope: 'app',
      type: 'string',
      options: <String>[],
      title: '',
      depict: '应用版本号',
    ),
    MusicxxBroadcastDecl(
      id: 'musicxx.app.lang',
      cache: 'latest',
      publish: 'owner',
      pushOnSubscribe: true,
      coalesce: false,
      scope: 'app',
      type: 'string',
      options: <String>[],
      title: '',
      depict: '界面语言（zh_Hans / en_US …）',
    ),
    MusicxxBroadcastDecl(
      id: 'musicxx.app.platform',
      cache: 'latest',
      publish: 'owner',
      pushOnSubscribe: true,
      coalesce: false,
      scope: 'app',
      type: 'string',
      options: <String>[],
      title: '',
      depict: '运行平台（windows / android / ios / linux / macos）',
    ),
    MusicxxBroadcastDecl(
      id: 'musicxx.theme.night',
      cache: 'latest',
      publish: 'owner',
      pushOnSubscribe: true,
      coalesce: false,
      scope: 'app',
      type: 'bool',
      options: <String>[],
      title: '',
      depict: '是否夜间主题',
    ),
    MusicxxBroadcastDecl(
      id: 'musicxx.player.state',
      cache: 'latest',
      publish: 'owner',
      pushOnSubscribe: true,
      coalesce: false,
      scope: 'app',
      type: 'string',
      options: <String>[],
      title: '',
      depict: '播放状态（idle / playing / paused / completed …）',
    ),
    MusicxxBroadcastDecl(
      id: 'musicxx.player.playing',
      cache: 'latest',
      publish: 'owner',
      pushOnSubscribe: true,
      coalesce: false,
      scope: 'app',
      type: 'bool',
      options: <String>[],
      title: '',
      depict: '现在是否在播放',
    ),
    MusicxxBroadcastDecl(
      id: 'musicxx.player.positionMs',
      cache: 'latest',
      publish: 'owner',
      pushOnSubscribe: true,
      coalesce: false,
      scope: 'app',
      type: 'number',
      options: <String>[],
      title: '',
      depict: '当前播放位置（毫秒）',
    ),
    MusicxxBroadcastDecl(
      id: 'musicxx.player.durationMs',
      cache: 'latest',
      publish: 'owner',
      pushOnSubscribe: true,
      coalesce: false,
      scope: 'app',
      type: 'number',
      options: <String>[],
      title: '',
      depict: '当前歌曲总时长（毫秒）',
    ),
    MusicxxBroadcastDecl(
      id: 'musicxx.value.player.volume',
      cache: 'latest',
      publish: 'owner',
      pushOnSubscribe: true,
      coalesce: false,
      scope: 'app',
      type: 'number',
      options: <String>[],
      title: '',
      depict: '音量（0~100）',
    ),
    MusicxxBroadcastDecl(
      id: 'musicxx.value.player.speed',
      cache: 'latest',
      publish: 'owner',
      pushOnSubscribe: true,
      coalesce: false,
      scope: 'app',
      type: 'number',
      options: <String>[],
      title: '',
      depict: '播放速度',
    ),
    MusicxxBroadcastDecl(
      id: 'musicxx.value.player.pitch',
      cache: 'latest',
      publish: 'owner',
      pushOnSubscribe: true,
      coalesce: false,
      scope: 'app',
      type: 'number',
      options: <String>[],
      title: '',
      depict: '音调',
    ),
    MusicxxBroadcastDecl(
      id: 'musicxx.song.hasSong',
      cache: 'latest',
      publish: 'owner',
      pushOnSubscribe: true,
      coalesce: false,
      scope: 'app',
      type: 'bool',
      options: <String>[],
      title: '',
      depict: '有没有当前歌曲',
    ),
    MusicxxBroadcastDecl(
      id: 'musicxx.song.sid',
      cache: 'latest',
      publish: 'owner',
      pushOnSubscribe: true,
      coalesce: false,
      scope: 'app',
      type: 'number',
      options: <String>[],
      title: '',
      depict: '当前歌曲的会话 id（每次切歌都会变）',
    ),
    MusicxxBroadcastDecl(
      id: 'musicxx.song.name',
      cache: 'latest',
      publish: 'owner',
      pushOnSubscribe: true,
      coalesce: false,
      scope: 'app',
      type: 'string',
      options: <String>[],
      title: '',
      depict: '当前歌曲名',
    ),
    MusicxxBroadcastDecl(
      id: 'musicxx.song.artist',
      cache: 'latest',
      publish: 'owner',
      pushOnSubscribe: true,
      coalesce: false,
      scope: 'app',
      type: 'string',
      options: <String>[],
      title: '',
      depict: '当前歌曲歌手',
    ),
    MusicxxBroadcastDecl(
      id: 'musicxx.song.album',
      cache: 'latest',
      publish: 'owner',
      pushOnSubscribe: true,
      coalesce: false,
      scope: 'app',
      type: 'string',
      options: <String>[],
      title: '',
      depict: '当前歌曲专辑',
    ),
    MusicxxBroadcastDecl(
      id: 'musicxx.song.subtitle',
      cache: 'latest',
      publish: 'owner',
      pushOnSubscribe: true,
      coalesce: false,
      scope: 'app',
      type: 'string',
      options: <String>[],
      title: '',
      depict: '当前歌曲副标题',
    ),
    MusicxxBroadcastDecl(
      id: 'musicxx.song.durationMs',
      cache: 'latest',
      publish: 'owner',
      pushOnSubscribe: true,
      coalesce: false,
      scope: 'app',
      type: 'number',
      options: <String>[],
      title: '',
      depict: '当前歌曲时长（毫秒）',
    ),
    MusicxxBroadcastDecl(
      id: 'musicxx.song.srcKey',
      cache: 'latest',
      publish: 'owner',
      pushOnSubscribe: true,
      coalesce: false,
      scope: 'app',
      type: 'string',
      options: <String>[],
      title: '',
      depict: '当前歌曲的音源身份',
    ),
    MusicxxBroadcastDecl(
      id: 'musicxx.song.favorite',
      cache: 'latest',
      publish: 'owner',
      pushOnSubscribe: true,
      coalesce: false,
      scope: 'app',
      type: 'bool',
      options: <String>[],
      title: '',
      depict: '当前歌曲是否已收藏',
    ),
    MusicxxBroadcastDecl(
      id: 'musicxx.song.hasCover',
      cache: 'latest',
      publish: 'owner',
      pushOnSubscribe: true,
      coalesce: false,
      scope: 'app',
      type: 'bool',
      options: <String>[],
      title: '',
      depict: '当前歌曲有没有封面',
    ),
    MusicxxBroadcastDecl(
      id: 'musicxx.playlist.length',
      cache: 'latest',
      publish: 'owner',
      pushOnSubscribe: true,
      coalesce: false,
      scope: 'app',
      type: 'number',
      options: <String>[],
      title: '',
      depict: '当前播放队列的长度',
    ),
    MusicxxBroadcastDecl(
      id: 'musicxx.playlist.index',
      cache: 'latest',
      publish: 'owner',
      pushOnSubscribe: true,
      coalesce: false,
      scope: 'app',
      type: 'number',
      options: <String>[],
      title: '',
      depict: '当前歌曲在播放队列里的位置（从 0 起）',
    ),
    MusicxxBroadcastDecl(
      id: 'musicxx.playlist.loopMode',
      cache: 'latest',
      publish: 'owner',
      pushOnSubscribe: true,
      coalesce: false,
      scope: 'app',
      type: 'string',
      options: <String>[],
      title: '',
      depict: '循环模式',
    ),
    MusicxxBroadcastDecl(
      id: 'musicxx.playlist.autoPlayMode',
      cache: 'latest',
      publish: 'owner',
      pushOnSubscribe: true,
      coalesce: false,
      scope: 'app',
      type: 'string',
      options: <String>[],
      title: '',
      depict: '自动播放策略',
    ),
    MusicxxBroadcastDecl(
      id: 'musicxx.lyric.hasLyric',
      cache: 'latest',
      publish: 'owner',
      pushOnSubscribe: true,
      coalesce: false,
      scope: 'app',
      type: 'bool',
      options: <String>[],
      title: '',
      depict: '当前歌曲有没有歌词',
    ),
    MusicxxBroadcastDecl(
      id: 'musicxx.lyric.offsetMs',
      cache: 'latest',
      publish: 'owner',
      pushOnSubscribe: true,
      coalesce: false,
      scope: 'app',
      type: 'number',
      options: <String>[],
      title: '',
      depict: '歌词偏移（毫秒）',
    ),
    MusicxxBroadcastDecl(
      id: 'musicxx.lyric.line',
      cache: 'latest',
      publish: 'owner',
      pushOnSubscribe: true,
      coalesce: false,
      scope: 'app',
      type: 'number',
      options: <String>[],
      title: '',
      depict: '当前高亮的歌词行下标（没有歌词时为 -1）',
    ),
    MusicxxBroadcastDecl(
      id: 'musicxx.env.windowWidth',
      cache: 'latest',
      publish: 'owner',
      pushOnSubscribe: true,
      coalesce: false,
      scope: 'app',
      type: 'number',
      options: <String>[],
      title: '',
      depict: '窗口逻辑宽度',
    ),
    MusicxxBroadcastDecl(
      id: 'musicxx.env.windowHeight',
      cache: 'latest',
      publish: 'owner',
      pushOnSubscribe: true,
      coalesce: false,
      scope: 'app',
      type: 'number',
      options: <String>[],
      title: '',
      depict: '窗口逻辑高度',
    ),
    MusicxxBroadcastDecl(
      id: 'musicxx.env.dpi',
      cache: 'latest',
      publish: 'owner',
      pushOnSubscribe: true,
      coalesce: false,
      scope: 'app',
      type: 'number',
      options: <String>[],
      title: '',
      depict: '窗口所在屏幕的像素比',
    ),
    MusicxxBroadcastDecl(
      id: 'musicxx.env.isDesktop',
      cache: 'latest',
      publish: 'owner',
      pushOnSubscribe: true,
      coalesce: false,
      scope: 'app',
      type: 'bool',
      options: <String>[],
      title: '',
      depict: '是不是桌面平台',
    ),
    MusicxxBroadcastDecl(
      id: 'musicxx.env.isMobile',
      cache: 'latest',
      publish: 'owner',
      pushOnSubscribe: true,
      coalesce: false,
      scope: 'app',
      type: 'bool',
      options: <String>[],
      title: '',
      depict: '是不是移动平台',
    ),
    MusicxxBroadcastDecl(
      id: 'musicxx.spectrum.available',
      cache: 'latest',
      publish: 'owner',
      pushOnSubscribe: true,
      coalesce: false,
      scope: 'app',
      type: 'bool',
      options: <String>[],
      title: '',
      depict: '现在有没有频谱数据',
    ),
    MusicxxBroadcastDecl(
      id: 'musicxx.spectrum.level',
      cache: 'latest',
      publish: 'owner',
      pushOnSubscribe: true,
      coalesce: false,
      scope: 'app',
      type: 'number',
      options: <String>[],
      title: '',
      depict: '频谱响度（0~1）',
    ),
  ];

  static final Map<String, MusicxxCapabilityDecl> _capabilityIndex =
      <String, MusicxxCapabilityDecl>{
    for (final MusicxxCapabilityDecl decl in capabilities) decl.id: decl,
  };

  static final Map<String, MusicxxBroadcastDecl> _broadcastIndex =
      <String, MusicxxBroadcastDecl>{
    for (final MusicxxBroadcastDecl decl in broadcasts) decl.id: decl,
  };

  /// 按 id 找能力声明（没有时返回 null）
  static MusicxxCapabilityDecl? capabilityOf(String id) =>
      _capabilityIndex[id];

  /// 按 id 找广播声明（没有时返回 null）
  static MusicxxBroadcastDecl? broadcastOf(String id) =>
      _broadcastIndex[id];

  /// 这个 id 是不是声明过的能力
  static bool declaresCapability(String id) =>
      _capabilityIndex.containsKey(id);

  /// 这个 id 是不是声明过的广播
  static bool declaresBroadcast(String id) =>
      _broadcastIndex.containsKey(id);
}

/// 界面变量 → 内部广播频道 id
///
/// 与能力同名的变量（`musicxx.player.speed` 这类）不能占频道：派发入口会把它当广播。
/// 它们的值发到内部频道，读、订阅与发布都按这张表换。
const Map<String, String> kMusicxxUiValueChannels = <String, String>{
  'musicxx.app.foreground': 'musicxx.value.app.foreground',
  'musicxx.player.volume': 'musicxx.value.player.volume',
  'musicxx.player.speed': 'musicxx.value.player.speed',
  'musicxx.player.pitch': 'musicxx.value.player.pitch',
};

/// 界面变量的广播频道 id（没有映射时就是它自己）
String uiValueChannelOf(String variableId) =>
    kMusicxxUiValueChannels[variableId] ?? variableId;

/// 内部广播频道对应的界面变量 id（不是内部频道返回空串）
String uiValueVariableOf(String channelId) {
  for (final MapEntry<String, String> entry
      in kMusicxxUiValueChannels.entries) {
    if (entry.value == channelId) {
      return entry.key;
    }
  }
  return "";
}
