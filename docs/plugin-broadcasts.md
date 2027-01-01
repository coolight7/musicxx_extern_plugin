# 广播总表（插件开发文档）

> 本文件由 `tools/gen_contract.dart` 从 `tools/capabilities.def.json` 生成，请勿手改。

> 两张表：**广播频道**（只通知、不回答、不参与合并）就是本文里的这些，**能力**（能改输入、给结果、改输出）在 [plugin-capabilities.md](plugin-capabilities.md)。订阅 / 发布的写法见 [plugin-api.md](plugin-api.md) 第 8 节。

**广播** = 所有者改了东西、通知所有关心的人。它没有返回值、不等待、允许丢中间值；
要不要"当前值"由声明决定：`cache: latest` 的频道订阅时就能拿到当前值，也能同步读；
`cache: none` 没有当前值，只能等下一次通知。

广播只做这几件事：**声明自己的频道 / 发布 / 读当前值 / 订阅 / 结束自己的流**。
它**不提供写入**（没有"给别人的频道写值"这个操作，也没有回执）：
要改应用状态一律调能力（见 [plugin-capabilities.md](plugin-capabilities.md)），
结果的校验与拒绝原因由能力告诉你。

| 字段 | 含义 |
|---|---|
| `cache` | `latest` = 有当前值（只保留最后一份）；`none` = 没有当前值，只能等下一次通知 |
| `publish` | `owner` = 只有所有者能发布；`anyone` = 任何人都能发布（共享频道） |
| `pushOnSubscribe` | 订阅时立刻收到当前缓存值（仅 `cache: latest`） |
| `coalesce` | 允许合并（允许丢中间值）；带当前值的频道一般写 `false`，每次发布都通知 |
| `scope` | `app` = 业务频道；`system` = 调试与自省频道（插件不能发布） |
| `type` | 值的类型提示（`bool` / `number` / `string` / `json`，可选；只用于文档与自省） |
| `options` | 枚举取值域（稳定 id，不用本地化文案；可选，只用于文档与自省） |

## 频道清单

| 广播 id | 缓存 | 谁能发布 | 订阅即推 | 合并 | 作用域 |
|---|---|---|---|---|---|
| `musicxx.app.started` | none | owner | 否 | 允许 | app |
| `musicxx.app.ready` | none | owner | 否 | 允许 | app |
| `musicxx.app.lifecycle` | latest | owner | 是 | 不合并 | app |
| `musicxx.player.source.resolved` | none | owner | 否 | 允许 | app |
| `musicxx.player.stateChanged` | none | owner | 否 | 允许 | app |
| `musicxx.player.position` | latest | owner | 是 | 不合并 | app |
| `musicxx.player.completed` | none | owner | 否 | 允许 | app |
| `musicxx.song.changed` | none | owner | 否 | 允许 | app |
| `musicxx.media.cover.changed` | none | owner | 否 | 允许 | app |
| `musicxx.ui.animatedLevel` | latest | owner | 是 | 不合并 | app |
| `musicxx.ui.particleAnimate` | latest | owner | 是 | 不合并 | app |
| `musicxx.ui.songIconRotate` | latest | owner | 是 | 不合并 | app |
| `musicxx.ui.songIconWave` | latest | owner | 是 | 不合并 | app |
| `musicxx.ui.indexBarVisible` | latest | owner | 是 | 不合并 | app |
| `musicxx.ui.fontFamily` | latest | owner | 是 | 不合并 | app |
| `musicxx.theme.available` | latest | owner | 是 | 不合并 | app |
| `musicxx.theme.current` | latest | owner | 是 | 不合并 | app |
| `musicxx.theme.mode` | latest | owner | 是 | 不合并 | app |
| `musicxx.state.app` | latest | owner | 是 | 允许 | app |
| `musicxx.state.player` | latest | owner | 是 | 允许 | app |
| `musicxx.state.song` | latest | owner | 是 | 允许 | app |
| `musicxx.state.playlist` | latest | owner | 是 | 允许 | app |
| `musicxx.state.lyric.current.info` | latest | owner | 是 | 允许 | app |
| `musicxx.state.lyric.current.highlight` | latest | owner | 是 | 允许 | app |
| `musicxx.state.songlist.list` | latest | owner | 是 | 允许 | app |
| `musicxx.state.env` | latest | owner | 是 | 允许 | app |
| `musicxx.state.uiSlots` | latest | owner | 是 | 允许 | app |
| `musicxx.state.spectrum` | latest | owner | 是 | 允许 | app |
| `musicxx.value.app.foreground` | latest | owner | 是 | 不合并 | app |
| `musicxx.app.version` | latest | owner | 是 | 不合并 | app |
| `musicxx.app.lang` | latest | owner | 是 | 不合并 | app |
| `musicxx.app.platform` | latest | owner | 是 | 不合并 | app |
| `musicxx.theme.night` | latest | owner | 是 | 不合并 | app |
| `musicxx.player.state` | latest | owner | 是 | 不合并 | app |
| `musicxx.player.playing` | latest | owner | 是 | 不合并 | app |
| `musicxx.player.positionMs` | latest | owner | 是 | 不合并 | app |
| `musicxx.player.durationMs` | latest | owner | 是 | 不合并 | app |
| `musicxx.value.player.volume` | latest | owner | 是 | 不合并 | app |
| `musicxx.value.player.speed` | latest | owner | 是 | 不合并 | app |
| `musicxx.value.player.pitch` | latest | owner | 是 | 不合并 | app |
| `musicxx.song.hasSong` | latest | owner | 是 | 不合并 | app |
| `musicxx.song.sid` | latest | owner | 是 | 不合并 | app |
| `musicxx.song.name` | latest | owner | 是 | 不合并 | app |
| `musicxx.song.artist` | latest | owner | 是 | 不合并 | app |
| `musicxx.song.album` | latest | owner | 是 | 不合并 | app |
| `musicxx.song.subtitle` | latest | owner | 是 | 不合并 | app |
| `musicxx.song.durationMs` | latest | owner | 是 | 不合并 | app |
| `musicxx.song.srcKey` | latest | owner | 是 | 不合并 | app |
| `musicxx.song.favorite` | latest | owner | 是 | 不合并 | app |
| `musicxx.song.hasCover` | latest | owner | 是 | 不合并 | app |
| `musicxx.playlist.length` | latest | owner | 是 | 不合并 | app |
| `musicxx.playlist.index` | latest | owner | 是 | 不合并 | app |
| `musicxx.playlist.loopMode` | latest | owner | 是 | 不合并 | app |
| `musicxx.playlist.autoPlayMode` | latest | owner | 是 | 不合并 | app |
| `musicxx.lyric.hasLyric` | latest | owner | 是 | 不合并 | app |
| `musicxx.lyric.offsetMs` | latest | owner | 是 | 不合并 | app |
| `musicxx.lyric.line` | latest | owner | 是 | 不合并 | app |
| `musicxx.env.windowWidth` | latest | owner | 是 | 不合并 | app |
| `musicxx.env.windowHeight` | latest | owner | 是 | 不合并 | app |
| `musicxx.env.dpi` | latest | owner | 是 | 不合并 | app |
| `musicxx.env.isDesktop` | latest | owner | 是 | 不合并 | app |
| `musicxx.env.isMobile` | latest | owner | 是 | 不合并 | app |
| `musicxx.spectrum.available` | latest | owner | 是 | 不合并 | app |
| `musicxx.spectrum.level` | latest | owner | 是 | 不合并 | app |

## 官方频道当前值

下面这些频道带当前值（`cache: latest` + 订阅即推），`type` / `options` 说明值长什么样：

| 广播 id | 类型 | 取值 | 要改它请调能力 |
|---|---|---|---|
| `musicxx.app.lifecycle` | string | foreground / background | （只读，由应用自己决定） |
| `musicxx.player.position` | json | - | `musicxx.player.seek` |
| `musicxx.ui.animatedLevel` | string | undefined / disable / low / medium / high / max | `musicxx.ui.setAnimatedLevel` |
| `musicxx.ui.particleAnimate` | bool | - | `musicxx.ui.setParticleAnimate` |
| `musicxx.ui.songIconRotate` | bool | - | `musicxx.ui.setSongIconRotate` |
| `musicxx.ui.songIconWave` | bool | - | `musicxx.ui.setSongIconWave` |
| `musicxx.ui.indexBarVisible` | bool | - | `musicxx.ui.setIndexBarVisible` |
| `musicxx.ui.fontFamily` | string | - | `musicxx.ui.setFontFamily` |
| `musicxx.theme.available` | json | - | （只读，由应用自己决定） |
| `musicxx.theme.current` | string | mimicryLight / mimicryNight | `musicxx.theme.setCurrent` / `musicxx.theme.setTempMode` |
| `musicxx.theme.mode` | string | light / night / followSystem / followTime / followScreenBrightness | `musicxx.theme.setMode` |

## 订阅频率限制

高频频道（典型是 `musicxx.player.position`）不必让应用降频：**每个订阅方自己声明通知频率**，
互不影响。订阅时多传一个 `options`：

```json
{ "intervalMs": 200, "mode": "delay" }
```

| 字段 | 含义 |
|---|---|
| `intervalMs` | 通知间隔（毫秒）；`0` / 缺省 = 不限频，每次发布都通知 |
| `mode` | `delay`（默认）= 间隔内只保留**最新一条**，间隔到点补发一次；`drop` = 间隔内的通知直接丢掉，只有距上次通知已满 `intervalMs` 的才通知 |

几条约定：

- **订阅后的第一条通知立即到达**；`pushOnSubscribe` 补的当前值算第一条，也是限频窗口的起点；
- 计时用单调时钟，改系统时间不影响；`intervalMs` 传负数按 0 处理，`mode` 不认识按 `delay`；
- 退订 / 插件停用：等着的补发一并丢弃，不会再回调；
- 例：`intervalMs = 200`，广播时刻 `0 / 50 / 100 / 250 / 300` 时，
  不限频收到 `0 50 100 250 300`，`delay` 收到 `0`（值=0）、`200`（值=100）、`400`（值=300），
  `drop` 收到 `0`、`250`。

只看候选值范围、临时把 `intervalMs` 调大都不需要重新订阅；换频率就退订后重新订阅。

## 结束一条流

频道可以表示一段有限的东西（一次任务的结果流、一次会话的通知流）。所有者可以把它**结束**：结束之后发布返回 `-5`（`PLUGINXX_RESULT_ERROR_ENDED`）、读不到当前值、全部订阅先用 reason JSON 回调一次再摘掉；再次声明同一个 id = 开一条新流（清掉结束标记与缓存）。

- 只有所有者能结束；结束别人的频道（含应用频道）会被拒绝；
- `reason` 是给订阅方看的 JSON（可空，默认 `{}`），原样交给结束回调；
- 重复结束是幂等成功；频道不存在 / 不归自己时返回非 0（原因在日志里）；
- 订阅：动态库插件用 `subscribeBroadcastWithEnd(id, fn, onEnd, options)`，JS 用 `musicxx.broadcast.subscribe(id, fn, options, onEnd)`；
- 结束：动态库插件用 `endBroadcast(id, reason)`，JS 用 `musicxx.broadcast.end(id, reason)`；
- `-5` 是广播表的结果码，与插件框架自己的错误码（那里的 `-5` 是超时）不是一套，不要混用。

## 表外的频道（id 自己造）

这张表只是**预设**：应用与插件都可以用表里没有的 id 发布 / 订阅，不需要事先登记。表外 id 的默认属性是「没有当前值（`cache: none`）、只有所有者能发布、允许合并、作用域 `app`」；所有者按 id 前缀判：`plugin.<插件 id>.*` 归那个插件，其它归应用。

- 插件自定义频道：`plugin.<你的插件 id>.<名字>`（网络请求的进度 / 完成建议叫 `.net`），只有你能发，别的插件能订阅；
- 应用自己的运行期频道（例如埋点广播 `musicxx.point.<埋点 id>.<种类>`）同理，不需要在定义文件里占一行。

要当前值（订阅时就能拿到）/ 允许别人发布这类属性时，才需要在定义文件的 `broadcasts` 里占一行。

## 载荷

### `musicxx.app.started` 应用启动

载荷 `{version, platform, branch, installId, lang}`。主程序启动阶段（业务 Store 与插件框架都就绪之后）派发一次：适合做初始化自己的状态、登记定时器这类事。它只通知，没有返回值，也不参与裁决。

### `musicxx.app.ready` 应用就绪

载荷 `{firstRun, restoredSong}`：`firstRun` = 是否首次启动，`restoredSong` = 恢复播放的歌曲（可能缺省）。首屏与数据都就绪后发布一次（比 `app.start` 晚）；只通知，没有返回值。

### `musicxx.app.lifecycle` 前后台状态

值：`foreground` / `background`。应用在前台与后台之间切换时发布，订阅即拿到当前值。

要完整状态同步读广播 `musicxx.state.app`（`foreground` 布尔 + `lifecycleState` 原始状态名）。要“在后台待了多久 / 上次待了多久”请自己记下切到 `background` 的时刻：本广播只报当前状态、不带时长（命令行 `musicxx.app.state` 与 MCP 工具 `GetAppLifecycle` 另外给出 `backgroundMs` / `lastBackgroundMs`）。**只读**：应用的前后台状态由系统与应用自己决定，没有写入入口。

注意：早先文档里的广播 `musicxx.app.foreground` / `musicxx.app.background` 已删除（与这条重复）；同名的是切前台 / 切后台的**能力**，不是广播 —— 订阅这两个频道收不到任何东西。

### `musicxx.player.source.resolved` 音源解析完成

载荷 `{sid, srcKey, useSrcKey, parsedType, pathKind, hasHeaders, cacheStream}`：某个音源解析完成（拿到真正播放用的路径与请求头）之后发布。载荷里没有直链与 token，只报来源类型与路径种类（本地 / 缓存 / 远程流 / 带请求头）；只通知，没有返回值。

### `musicxx.player.stateChanged` 播放状态变化

载荷 `{state, sid, positionMs}`。`state` 是播放状态文本：播放 / 暂停 / 停止这三个事件给 `play`、`pause`、`stop`，其它状态变化给枚举名 `Play` / `Pause` / `Stop` / `Completed`；要判断当前是否在播放，请读广播 `musicxx.state.env.isPlaying`（布尔，`cache: latest`）。只在播放状态变化时发布（播放进度不走这条广播）。

### `musicxx.player.position` 播放进度

载荷 `{sid, positionMs, durationMs}`：播放进度，**不限频**（播放内核上报一次就发布一次，暂停与缓冲时不推进；同一位置重复上报由应用按毫秒去重）。`positionMs` = 当前播放位置（毫秒），`durationMs` = 总时长（还不知道时为 0），`sid` = 当前歌曲会话 id（切歌后以新 `sid` 为准）。

**这条广播带当前值**（`cache: latest`）：订阅即推，订阅时先拿到当前值，之后按播放内核节奏收到新值；也能 `read` 读当前值。**订阅频率由订阅方自己声明**：`subscribe(id, fn, {intervalMs, mode})`——`intervalMs` = 通知间隔（0 = 不限），`mode` = `delay`（间隔内只留最新一条，到点补发，默认）/ `drop`（间隔内的通知直接丢掉）。只想要 1 秒一次就是 `{intervalMs: 1000, mode: "delay"}`。

**广播是只读的**：要跳转 / 拖动进度，调用能力 `musicxx.player.seek`（参数 `positionMs` / `percent`），广播侧没有写入入口。它只报进度、不报状态：要判断“是否在播放”读广播 `musicxx.state.env.isPlaying`，要“状态变了”订阅广播 `musicxx.player.state`。

### `musicxx.player.completed` 一曲播放完成

载荷 `{sid, playedMs}`：一曲播放完成（正常结束或按完成处理）之后发布；只通知，没有返回值。它只表示这首歌放完了，不代表已经切歌（切歌另有 `musicxx.song.changed`）。

### `musicxx.song.changed` 切歌

载荷 `{sid, prevSid, song}`：`song` 与 `beforePlaySong` 的同一个只读视图，`prevSid` = 上一首的 sid（没有则为 null）。切歌时发布；发布前插件框架会先更新广播 `musicxx.state.song`，所以订阅回调里同步读到的就是新歌。只通知，没有返回值。

### `musicxx.media.cover.changed` 封面变化

载荷 `{srcKey, name, artist, hasCover, kind}`（`kind` = `local` / `cache` / `content` / `asset` / `network`，没有封面时为空串）：当前歌曲的封面发生变化（换歌、同一首歌换了封面图、封面被清空）时发布一次。**载荷里没有直链、也没有图片字节** —— 要图片自己调能力 `musicxx.media.cover`（可配 `bind` 绑成纹理），要在着色器里采样就声明渲染项的 `cover` / `image`。只通知、异步：不卡住播放与封面加载；同一个封面源被重复设置不会重复发布。用 `musicxx.broadcast.unsubscribe("musicxx.media.cover.changed")` 移除后就不再收到（插件停用 / 卸载、关闭『拟声++』时插件框架也会自动摘掉订阅）。

### `musicxx.ui.animatedLevel` 动画等级

值：`undefined` / `disable` / `low` / `medium` / `high` / `max`（枚举 id，不是本地化文案）。用户或插件改了动画等级后发布，订阅即拿到当前值。

**只读**：要改等级调用能力 `musicxx.ui.setAnimatedLevel`（参数 `value`），那里会校验取值并说明拒绝原因。

### `musicxx.ui.particleAnimate` 粒子动画

值：`true` / `false`。设置里改了之后发布，订阅即拿到当前值。**只读**：要改调用能力 `musicxx.ui.setParticleAnimate`（参数 `value`）。

### `musicxx.ui.songIconRotate` 歌曲图旋转

值：`true` / `false`（方形歌曲图下不生效）。设置里改了之后发布，订阅即拿到当前值。**只读**：要改调用能力 `musicxx.ui.setSongIconRotate`（参数 `value`）。

### `musicxx.ui.songIconWave` 歌曲图波浪

值：`true` / `false`（方形歌曲图下不生效）。设置里改了之后发布，订阅即拿到当前值。**只读**：要改调用能力 `musicxx.ui.setSongIconWave`（参数 `value`）。

### `musicxx.ui.indexBarVisible` 列表索引栏

值：`true` / `false`（默认 `true` = 显示）。插件调 `musicxx.ui.setIndexBarVisible` 改了之后发布，订阅即拿到当前值。**只读**：要改调用能力 `musicxx.ui.setIndexBarVisible`（参数 `value`）。

只在内存里：应用重启回到 `true`。

### `musicxx.ui.fontFamily` 全局字体

值：字体名，或 `default`（没有自定义字体）。字体换了之后发布，订阅即拿到当前值。

**只读**：切字体调用能力 `musicxx.ui.setFontFamily`（参数 `fontFamily`，空串 / `default` 恢复默认）；要默认字体与字体所有者插件这些额外信息调 `musicxx.ui.getFontFamily`。

### `musicxx.theme.available` 可用主题

值：`[{id, title, kind}]`，`kind` = `light` / `night`。主题目录是静态的，应用启动与主题注册后发布一次，订阅即拿到当前值。要看“现在是哪个主题”订阅 `musicxx.theme.current`。

### `musicxx.theme.current` 当前主题

值：主题 id（`mimicryLight` / `mimicryNight`）。显示的主题变了之后发布，订阅即拿到当前值。

**只读**：切主题调用能力 `musicxx.theme.setCurrent`（参数 `id`，只切显示、不改模式、不暂停跟随）或 `musicxx.theme.setTempMode`（一次操作，会暂停主题跟随）。

### `musicxx.theme.mode` 主题切换模式

值：`light` / `night` / `followSystem` / `followTime` / `followScreenBrightness`（枚举 id，不是本地化文案）。模式改了之后发布，订阅即拿到当前值。

**只读**：要改模式调用能力 `musicxx.theme.setMode`（参数 `mode`），它会写进用户的持久设置并立即按新模式切。

### `musicxx.state.lyric.current.info` 当前歌词信息

当前歌词的**信息与全量内容**（不含“现在高亮到哪一行”）。切歌、换歌词、清空当前歌词、歌词偏移变化时发布；`cache: latest`，订阅即拿到当前值。

载荷 `{hasLyric, sid, songName, songArtist, lrcid, name, artist, sourceType, timeType, lineCount, offsetMs, songOffsetMs, globalOffsetMs, hasTranslate, lines}`：`sid` / `songName` / `songArtist` = 这份歌词属于哪一首歌（切歌后以新 `sid` 为准）；`lrcid` / `name` / `artist` = 歌词记录自己的 id 与名称（没有时 `lrcid` 为 -1）；`sourceType` = 歌词来源类型（`builtin` / `builtout` / `local` / `musicxx_server` / `match` 等）；`timeType` = `Line`（整行时间）/ `Verbatim`（逐字）/ `Unknown`；`lineCount` = 一句一行的总行数（译文折叠进原文行）；`offsetMs` = 实际生效的偏移（毫秒，正 = 歌词延后），`songOffsetMs` / `globalOffsetMs` 是它的两部分；`hasTranslate` = 这份歌词里有没有译文行；`lines` = **全量歌词**，每项 `{timeMs, text, translate?, word?}`（`timeMs` 毫秒，没有时间戳的行是 `null`；`translate` 是同组译文行；`word` 是逐字时间 `[{timeMs, index}]`，只有真实逐字时间才给，模拟出来的不给）。

**不含当前高亮行与高亮下标**：要“现在唱到哪一句”订阅 `musicxx.state.lyric.current.highlight`；要逐字判断用行里的 `word` 配合广播 `musicxx.player.position` 自己算（本广播不在播放进度上发布）。只读，没有写入入口。

### `musicxx.state.lyric.current.highlight` 当前高亮歌词

当前高亮的歌词行。**只在“高亮行变了”时发布**：换歌、换歌词、拖动进度跨行都会发；播放进度推进但没跨行不发。`cache: latest`，订阅即拿到当前值。

载荷 `{hasLyric, sid, index, rawIndex, lines}`：`sid` = 当前歌曲会话 id；`index` = 折叠后的下标（与 `musicxx.state.lyric.current.info` 的 `lines` 下标一致，没有时 -1）；`rawIndex` = 应用内部原始行号（译文组里可能落在组中间，没有时 -1）；`lines` = 高亮的那一句，格式与 `info.lines` 相同 `{timeMs, text, translate?, word?}`（现在一般只有一项）。

**不做行内逐字高亮**：本广播不跟随播放进度，行内渐变、卡拉 OK 逐字请订阅 `musicxx.player.position`，用 `lines` 里的 `word` 时间自己算。只读。

### `musicxx.state.songlist.list` 歌单列表

歌单列表快照（保存下来的歌单）。歌单被新建、删除、改名、加删歌曲、切换当前播放列表时发布；`cache: latest`，订阅即拿到当前值。

载荷与能力 `musicxx.songlist.list` 完全一致：`{mine, favorite, local, currentPid, currentName}`，每张歌单 `{pid, name, count, songNum, listen, type}`；`favorite` 是“我喜欢”（数组里固定一张），`currentPid` / `currentName` 是当前播放列表。列表里的歌曲不在这里，按 `pid` 调 `musicxx.songlist.listSongs`。只读：改歌单调 `musicxx.songlist.*` 能力。

### `musicxx.state.uiSlots` 渲染槽位状态

值是“槽位 id → 这个槽位的状态”，只有发生过选择或挂载点上报的槽位才有键（`player.background` 播放页背景、
`player.icon` 播放页歌曲图、`player.visualizer` 播放页音频动效；普通页面背景 `page.background` 没有“选中项”，
不在这里）：

| 字段 | 类型 | 含义 |
|---|---|---|
| `itemId` | string | 现在由哪个插件项在画（`plugin.<插件 id>.<项名>`）；内置样式在画时是空串 |
| `plugin` | string | 生效项所属的插件 id；`itemId` 为空时也是空串 |
| `selectedId` | string | 用户选中的是谁（内置项也是 `musicxx.*`）；跟 `itemId` 不一样就说明“选了但没生效” |
| `night` | bool | 当前是不是夜间 |
| `visible` | bool | 挂载点是否可见（播放页没打开 / 被遮住时为假） |
| `width` / `height` | int | 渲染目标的像素尺寸（不可见时为 0） |

什么时候重发：选择变化（含切回内置）、挂载点的可见性与尺寸变化、以及昼夜 / 配色变化
（换主题、换封面取色、插件指定三色都会重算 `night` 再发一次）—— **插件不需要自己轮询**。
没有 `animate` / `maxFps`：它们是每个着色器块自己的字段。

### `musicxx.value.app.foreground`

界面变量 `musicxx.app.foreground` 的内部频道：这个 id 与能力同名不能占频道，值发到这里。

### `musicxx.app.version`

界面变量：生成函数要读就写进内容的 `inputs`；界面里异步计算表达式（`$bind`）/ 变量绑定（`{"var": …}`）引用到的值主程序自己订阅。

### `musicxx.app.lang`

界面变量：生成函数要读就写进内容的 `inputs`；界面里异步计算表达式（`$bind`）/ 变量绑定（`{"var": …}`）引用到的值主程序自己订阅。

### `musicxx.app.platform`

界面变量：生成函数要读就写进内容的 `inputs`；界面里异步计算表达式（`$bind`）/ 变量绑定（`{"var": …}`）引用到的值主程序自己订阅。

### `musicxx.theme.night`

界面变量：生成函数要读就写进内容的 `inputs`；界面里异步计算表达式（`$bind`）/ 变量绑定（`{"var": …}`）引用到的值主程序自己订阅。

### `musicxx.player.state`

界面变量：生成函数要读就写进内容的 `inputs`；界面里异步计算表达式（`$bind`）/ 变量绑定（`{"var": …}`）引用到的值主程序自己订阅。

### `musicxx.player.playing`

界面变量：生成函数要读就写进内容的 `inputs`；界面里异步计算表达式（`$bind`）/ 变量绑定（`{"var": …}`）引用到的值主程序自己订阅。

### `musicxx.player.positionMs`

界面变量：生成函数要读就写进内容的 `inputs`；界面里异步计算表达式（`$bind`）/ 变量绑定（`{"var": …}`）引用到的值主程序自己订阅。

### `musicxx.player.durationMs`

界面变量：生成函数要读就写进内容的 `inputs`；界面里异步计算表达式（`$bind`）/ 变量绑定（`{"var": …}`）引用到的值主程序自己订阅。

### `musicxx.value.player.volume`

界面变量 `musicxx.player.volume` 的内部频道：这个 id 与能力同名不能占频道，值发到这里。

### `musicxx.value.player.speed`

界面变量 `musicxx.player.speed` 的内部频道：这个 id 与能力同名不能占频道，值发到这里。

### `musicxx.value.player.pitch`

界面变量 `musicxx.player.pitch` 的内部频道：这个 id 与能力同名不能占频道，值发到这里。

### `musicxx.song.hasSong`

界面变量：生成函数要读就写进内容的 `inputs`；界面里异步计算表达式（`$bind`）/ 变量绑定（`{"var": …}`）引用到的值主程序自己订阅。

### `musicxx.song.sid`

界面变量：生成函数要读就写进内容的 `inputs`；界面里异步计算表达式（`$bind`）/ 变量绑定（`{"var": …}`）引用到的值主程序自己订阅。

### `musicxx.song.name`

界面变量：生成函数要读就写进内容的 `inputs`；界面里异步计算表达式（`$bind`）/ 变量绑定（`{"var": …}`）引用到的值主程序自己订阅。

### `musicxx.song.artist`

界面变量：生成函数要读就写进内容的 `inputs`；界面里异步计算表达式（`$bind`）/ 变量绑定（`{"var": …}`）引用到的值主程序自己订阅。

### `musicxx.song.album`

界面变量：生成函数要读就写进内容的 `inputs`；界面里异步计算表达式（`$bind`）/ 变量绑定（`{"var": …}`）引用到的值主程序自己订阅。

### `musicxx.song.subtitle`

界面变量：生成函数要读就写进内容的 `inputs`；界面里异步计算表达式（`$bind`）/ 变量绑定（`{"var": …}`）引用到的值主程序自己订阅。

### `musicxx.song.durationMs`

界面变量：生成函数要读就写进内容的 `inputs`；界面里异步计算表达式（`$bind`）/ 变量绑定（`{"var": …}`）引用到的值主程序自己订阅。

### `musicxx.song.srcKey`

界面变量：生成函数要读就写进内容的 `inputs`；界面里异步计算表达式（`$bind`）/ 变量绑定（`{"var": …}`）引用到的值主程序自己订阅。

### `musicxx.song.favorite`

界面变量：生成函数要读就写进内容的 `inputs`；界面里异步计算表达式（`$bind`）/ 变量绑定（`{"var": …}`）引用到的值主程序自己订阅。

### `musicxx.song.hasCover`

界面变量：生成函数要读就写进内容的 `inputs`；界面里异步计算表达式（`$bind`）/ 变量绑定（`{"var": …}`）引用到的值主程序自己订阅。

### `musicxx.playlist.length`

界面变量：生成函数要读就写进内容的 `inputs`；界面里异步计算表达式（`$bind`）/ 变量绑定（`{"var": …}`）引用到的值主程序自己订阅。

### `musicxx.playlist.index`

界面变量：生成函数要读就写进内容的 `inputs`；界面里异步计算表达式（`$bind`）/ 变量绑定（`{"var": …}`）引用到的值主程序自己订阅。

### `musicxx.playlist.loopMode`

界面变量：生成函数要读就写进内容的 `inputs`；界面里异步计算表达式（`$bind`）/ 变量绑定（`{"var": …}`）引用到的值主程序自己订阅。

### `musicxx.playlist.autoPlayMode`

界面变量：生成函数要读就写进内容的 `inputs`；界面里异步计算表达式（`$bind`）/ 变量绑定（`{"var": …}`）引用到的值主程序自己订阅。

### `musicxx.lyric.hasLyric`

界面变量：生成函数要读就写进内容的 `inputs`；界面里异步计算表达式（`$bind`）/ 变量绑定（`{"var": …}`）引用到的值主程序自己订阅。

### `musicxx.lyric.offsetMs`

界面变量：生成函数要读就写进内容的 `inputs`；界面里异步计算表达式（`$bind`）/ 变量绑定（`{"var": …}`）引用到的值主程序自己订阅。

### `musicxx.lyric.line`

界面变量：生成函数要读就写进内容的 `inputs`；界面里异步计算表达式（`$bind`）/ 变量绑定（`{"var": …}`）引用到的值主程序自己订阅。

### `musicxx.env.windowWidth`

界面变量：生成函数要读就写进内容的 `inputs`；界面里异步计算表达式（`$bind`）/ 变量绑定（`{"var": …}`）引用到的值主程序自己订阅。

### `musicxx.env.windowHeight`

界面变量：生成函数要读就写进内容的 `inputs`；界面里异步计算表达式（`$bind`）/ 变量绑定（`{"var": …}`）引用到的值主程序自己订阅。

### `musicxx.env.dpi`

界面变量：生成函数要读就写进内容的 `inputs`；界面里异步计算表达式（`$bind`）/ 变量绑定（`{"var": …}`）引用到的值主程序自己订阅。

### `musicxx.env.isDesktop`

界面变量：生成函数要读就写进内容的 `inputs`；界面里异步计算表达式（`$bind`）/ 变量绑定（`{"var": …}`）引用到的值主程序自己订阅。

### `musicxx.env.isMobile`

界面变量：生成函数要读就写进内容的 `inputs`；界面里异步计算表达式（`$bind`）/ 变量绑定（`{"var": …}`）引用到的值主程序自己订阅。

### `musicxx.spectrum.available`

界面变量：生成函数要读就写进内容的 `inputs`；界面里异步计算表达式（`$bind`）/ 变量绑定（`{"var": …}`）引用到的值主程序自己订阅。

### `musicxx.spectrum.level`

界面变量：生成函数要读就写进内容的 `inputs`；界面里异步计算表达式（`$bind`）/ 变量绑定（`{"var": …}`）引用到的值主程序自己订阅。
