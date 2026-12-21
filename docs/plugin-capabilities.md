# 能力总表（插件开发文档）

> 本文件由 `tools/gen_contract.dart` 从 `tools/capabilities.def.json` 生成，请勿手改。

> 两张表：**能力**（前链改输入 / 实现链给结果 / 后链改输出）就是本文里的这些，**广播**（只通知、不回答）在 [plugin-broadcasts.md](plugin-broadcasts.md)。写法（注册、阶段顺序、裁决对象）见 [plugin-api.md](plugin-api.md) 第 8 节。

**能力** = 调用方发一次请求、等一个结果。同一个 id 只有一份声明，声明里写清：

| 字段 | 含义 |
|---|---|
| `impls` | `one` = 一个槽位（后登记的覆盖先登记的，跨插件也覆盖）；`many` = 多实现共存，按 (层, priority, 登记顺序) 组成链 |
| `merge` | 多实现的结果怎么合并：`first` = 第一个合法结果生效；`veto` = 任一实现能否决 |
| `phases` | 能参与哪些阶段：`before`（正序改输入）/ `impl`（给结果）/ `after`（逆序改输出）。**不含 `impl` = 实现固定由应用提供，插件只能注册 `before` / `after`** |
| `dispatch` | 派发方式。**现在全是 `async`**：请求提交后由结果事件回话，处理器在插件自己的线程上跑，不占用调用线程 |
| `timeoutMs` | 等实现的上限，超时按"没给"处理；`0` = 不设上限 |
| `cache` | `byIdentity` = 同一个请求身份不重复算；`none` = 每次都问实现 |
| `cli` | 命令面能调（命令行 / `/cli` / 链接）。块内可写 `title`（命令标题）、`consent`（从链接调时先问用户的原因） |
| `mcp` | 进 MCP 工具表。块内可写 `name`（工具名，PascalCase）、`format`（`text` / `json`） |
| `plugin` | 插件可以在 `musicxx.capability.call(id, args)` 里调 |

有入参的能力在「载荷与回答」里给出参数表（名字 / 类型 / 必填 / 缺省 / 说明），
与定义文件里的 `params` 一致；没写参数的能力不列参数表。

## 怎么读这张表

- **通道**列就是"谁能调它"：`命令` = 命令行 / `/cli` / 链接；`MCP 工具` = 给模型的工具；`插件` = 插件能调；`-` = 只能应用内部调（纯实现 / 干预类，插件只能注册前后链）；
- **可注册阶段**列写清插件能参与哪一步；只写 `before / after` 的能力**不能**注册实现（注册会被拒并说明原因）；
- **MCP 工具**列就是模型看到的工具名（`mcp.name`，不写时按 id 生成）；不做工具的能力写 `-`；
- 注册时写全名：官方 `musicxx.*`；实现 / 声明自己的能力时写名字（宿主补成 `plugin.<本插件 id>.<名字>`，名字可以含点，例如 `drive.list`）。

## 能力清单

| 能力 id | 通道 | 可注册阶段 | 合并 | 派发 | 超时 | 缓存 | MCP 工具 |
|---|---|---|---|---|---|---|---|
| `musicxx.player.beforePlaySong` | - | impl / after | veto | async | - | - | - |
| `musicxx.player.source.beforeParse` | - | impl / after | first | async | - | - | - |
| `musicxx.player.source.resolve` | - | impl | first | async | 5000 ms | 按身份 | - |
| `musicxx.player.seek` | 命令、插件 | 只能 before / after | - | async | 500 ms | - | - |
| `musicxx.player.volume` | - | 只能 before / after | - | async | 500 ms | - | - |
| `musicxx.player.speed` | - | 只能 before / after | - | async | 500 ms | - | - |
| `musicxx.player.pitch` | - | 只能 before / after | - | async | 500 ms | - | - |
| `musicxx.player.error` | - | impl / after | veto | async | - | - | - |
| `musicxx.lyric.load` | - | before / impl / after | first | async | 8000 ms | 按身份 | - |
| `musicxx.lyric.load.musicxx_server` | - | before / impl / after | first | async | 8000 ms | 按身份 | - |
| `musicxx.lyric.load.cache` | - | before / impl / after | first | async | 8000 ms | 按身份 | - |
| `musicxx.lyric.load.builtin` | - | before / impl / after | first | async | 8000 ms | 按身份 | - |
| `musicxx.lyric.load.builtout` | - | before / impl / after | first | async | 8000 ms | 按身份 | - |
| `musicxx.lyric.load.match` | - | before / impl / after | first | async | 8000 ms | 按身份 | - |
| `musicxx.media.spectrum.extract` | MCP 工具 | impl | first | async | 30000 ms | 按身份 | `GetAudioSpectrum` |
| `musicxx.media.chorus.analyse` | MCP 工具 | impl | first | async | 20000 ms | 按身份 | `AnalyseAudioChorus` |
| `musicxx.media.palette.analyse` | MCP 工具 | impl | - | async | 800 ms | 按身份 | `AnalyseImageMainColors` |
| `musicxx.feature.point.call` | 命令、插件 | before / impl / after | first | async | - | - | - |
| `musicxx.app.foreground` | 命令、插件 | impl | - | async | - | - | - |
| `musicxx.app.background` | 命令、插件 | impl | - | async | - | - | - |
| `musicxx.user.info` | 插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.player.play` | 命令、插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.player.pause` | 命令、插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.player.toggle` | 命令、插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.player.stop` | 命令、插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.player.next` | 命令、插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.player.prev` | 命令、插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.player.playSrc` | 命令、插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.player.setVolume` | 命令、插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.player.setSpeed` | 命令、插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.player.setPitch` | 命令、插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.player.setQuality` | 命令、插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.player.setLoopMode` | 命令、插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.player.mpv.get` | 命令、MCP 工具、插件 | impl | - | async | 5000 ms | - | `GetMpvProperty` |
| `musicxx.player.mpv.set` | 命令、MCP 工具、插件 | impl | - | async | 5000 ms | - | `SetMpvProperty` |
| `musicxx.player.mpv.command` | 命令、MCP 工具、插件 | impl | - | async | 5000 ms | - | `RunMpvCommand` |
| `musicxx.player.mpv.filter` | 命令、MCP 工具、插件 | impl | - | async | 5000 ms | - | `SetMpvFilter` |
| `musicxx.songlist.list` | 命令、插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.songlist.listSongs` | 命令、插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.songlist.play` | 命令、插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.songlist.addSong` | 命令、插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.songlist.removeSong` | 命令、插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.songlist.create` | 命令、插件 | 只能 before | - | async | 5000 ms | - | - |
| `musicxx.songlist.update` | 命令、插件 | 只能 before | - | async | 5000 ms | - | - |
| `musicxx.songlist.updateSong` | 命令、插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.songlist.remove` | 命令、插件 | 只能 before | - | async | 5000 ms | - | - |
| `musicxx.songlist.favorite` | 命令、插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.songlist.sync` | 命令、插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.playlist.listSongs` | 命令、插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.playlist.playSong` | 命令、插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.playlist.addSong` | 命令、插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.playlist.removeSong` | 命令、插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.playlist.updateSong` | 命令、插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.lyric.current.get` | 命令、插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.lyric.current.update` | 命令、插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.lyric.current.updateContent` | 命令、插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.lyric.getBySrc` | 命令、插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.lyric.search` | 命令、插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.ui.toast` | 命令、插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.ui.dialog` | 命令、插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.ui.overlay.show` | 插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.ui.overlay.close` | 插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.ui.openRoute` | 命令、插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.ui.playing.openMenu` | 命令、插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.ui.drive.pickSongs` | 插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.ui.drive.pickDir` | 插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.ui.drive.browse` | 插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.ui.setFontFamily` | 命令、插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.ui.getFontFamily` | 命令、插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.ui.setAnimatedLevel` | 命令、插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.ui.setParticleAnimate` | 命令、插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.ui.setSongIconRotate` | 命令、插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.ui.setSongIconWave` | 命令、插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.ui.setIndexBarVisible` | 命令、插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.theme.setCurrent` | 命令、插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.theme.setMode` | 命令、插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.theme.setTempMode` | 命令、插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.ui.loadFont` | 命令、插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.storage.get` | 插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.storage.set` | 插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.storage.delete` | 插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.storage.list` | 插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.fs.stat` | 插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.fs.list` | 插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.fs.read` | 插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.net.fetch` | 命令、插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.net.download` | 命令、插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.ui.slot.list` | 命令、插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.ui.slot.current` | 命令、插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.ui.slot.set` | 命令、插件 | before / impl / after | - | async | 5000 ms | - | - |
| `musicxx.ui.slot.info` | 命令、插件 | impl | - | async | - | - | - |
| `musicxx.ui.slot.vars` | 命令、插件 | impl | - | async | - | - | - |
| `musicxx.ui.slot.update` | 命令 | impl | - | async | 5000 ms | - | - |
| `musicxx.ui.playing.foreground.set` | 命令、插件 | before / impl / after | - | async | 5000 ms | - | - |
| `musicxx.player.audioEffect.list` | 命令、插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.player.audioEffect.get` | 命令、插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.player.audioEffect.set` | 命令、插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.media.palette.get` | 命令、插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.media.cover` | 命令、插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.media.cover.set` | 命令、插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.media.cover.resolve` | - | before / impl / after | first | async | 3000 ms | - | - |
| `musicxx.media.palette.set` | 命令、插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.media.bindImage` | 插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.media.unbindImage` | 插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.media.spectrum` | 命令、插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.media.kernel` | 命令、MCP 工具、插件 | impl | - | async | 5000 ms | - | `GetMediaKernelInfo` |
| `musicxx.feature.point.list` | 命令、插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.feature.point.define` | 插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.feature.point.undefine` | 插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.source.define` | 插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.source.undefine` | 插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.source.list` | 命令、插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.source.browse` | 插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.capability.subscribers` | 插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.host.openUrl` | 命令、插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.host.clipboard` | 命令、插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.host.getPath` | 插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.stats.reportMemory` | 插件 | impl | - | async | 5000 ms | - | - |
| `musicxx.stats.reportMetric` | 插件 | impl | - | async | 5000 ms | - | - |

## 载荷与回答

### `musicxx.player.beforePlaySong` 播放前

载荷 `{sid, song, mode, quality}`：`song` 是只读视图（`sid/name/artist/album/durationMs/year/genre/srcKey/audio[]/video[]`，不含音频直链），`mode` = 播放模式、`quality` = 当前音质。裁决只实现 `{"action":"skip"}` = 跳过本曲（走应用既有的切下一曲流程）；`patch`（换音源/改音质）当前版本未实现，会被记一条日志后忽略。异步派发：切歌不会被插件拖慢；等待期间若又来了新的切歌请求，本次裁决被丢弃（插件可以自己用 `sid` 判断）。

### `musicxx.player.source.beforeParse` 音源解析前

载荷 `{sid, srcKey, src, index, tryLocalOrCache}`：`src` 是音源视图（`type/empty/srcKey/quality/durationMs/hashMd5/size`），`index` = 本轮解析的音源下标。裁决：`{"action":"skip"}` = 本轮不解析该音源（调用方接着试下一个）；`patch.src = {"type":"Local|UrlLink|Bili|...","src":"<新地址>","info":{...}}` = 只替换本轮使用的音源（不改动歌曲实体的音源列表），字段不合法会被忽略。异步派发（不卡住解析），等待期间切歌则本次裁决作废。

### `musicxx.player.source.resolve` 音源解析

载荷 `{srcKey, type, src, crudeType, crudeSrc, fileName, durationMs, quality, isMediaSrc, pluginType, caller}`：主程序要把一个音源解析成**播放器内核能打开的地址与请求头**时派发一次（外置 → 内置插件 → 应用自身，第一个给出合法结果的生效）。`src` = 本轮要解析的音源（插件自己的音源就是它写下的资源 id / 路径；内置来源是已经解析出来的临时直链或本地路径 —— 实现这条能力的插件看得到这些内容，这是它能换地址的前提）；`crudeSrc` = 歌曲实体里保存的原始地址；`type` / `crudeType` = 对应的来源类型（`link` / `bili` / `aliDrive` / `local` 等；插件音源是空串）；`pluginType` = 本轮音源的插件音源类型 id（`plugin.<插件 id>.<类型名>`；不是插件音源则为空串）；`quality` = 用户当前音质偏好（枚举名小写）；`isMediaSrc` = false 表示这次要的是封面（媒体库来源）；`caller` = 谁在问（空串 = 主程序自己或命令行）。处理器返回 `{"src": {"path": "<地址>", "headers": {"Referer": "..."}, "kind": "url", "expireAtMs": 0, "size": 0, "durationMs": 0, "quality": "hq"}}`（`src` 也可以直接给一个地址字符串）：这就是播放器要打开的地址与请求头。`path` 支持网络地址、本地文件路径、`content://`、`asset://`；`kind` 取 `url` / `file` / `content` / `asset`，缺省按地址自己判断（判断错会让本地文件被当成网络流去做缓存）；`headers` 可省；`expireAtMs` 给临时地址的过期时间戳（毫秒，只用于排障）。**回答请用 `patch` 包一层**（写成 `patch.src`）：插件框架的 firstNonNull 只在收到 `patch` 或 `action` 时才停止遍历。给自己的音源给出地址与请求头、给内置来源换地址（加代理、换 CDN、统一请求头）都是这条路。不返回 / 结果不合法 = 这次不提供，主程序接着问内置实现。返回 `{"action":"cancel"}` 是拦下这次调用：不再问别的实现，该音源会解析失败（只在明确知道它不该播时用）。异步派发：主程序最多等 5 s（超时按没给处理，改走内置实现），处理器请尽快返回。主程序只在"这条能力有处理器"时才派发。

### `musicxx.player.seek` 跳转播放位置

参数：

| 参数 | 类型 | 必填 | 缺省 | 说明 |
|---|---|---|---|---|
| `positionMs` | integer | 否 | - | 目标位置（毫秒） |
| `position` | integer | 否 | - | 目标位置（毫秒；与 positionMs 同义，MCP 用这个名） |
| `percent` | number（0~1） | 否 | - | 目标位置（占总时长的比例，0~1；没给位置时用它） |

载荷 `{sid, from, to, durationMs}`：应用**要把播放位置改到 `to`（毫秒）**时派发一次。拖动进度条、点歌词、快捷键快进快退、局域网控制、命令行 / 能力 / 脚本、恢复播放进度都会走这里。`from` = 改之前的进度，`durationMs` = 总时长（未知为 0），`sid` = 当前歌曲会话 id。**跳转本身由应用执行（实现固定），插件只能插手两头**：`before` 回答 `{"patch":{"to":60000}}` = 换这次的目标位置，`{"action":"cancel"}` = 这次不跳（界面回弹）；`after` 回答 `{"value":{"patch":{"to":60000}}}` = 改最终位置，`{"action":"drop"}` = 这次的值作废（仍按 `before` 之后的目标位置跳：这次改动已经做过了，后链拦不下它）。`impl` 阶段不开放（注册被拒，返回码 -4）：跳不跳不能让插件换掉。目标位置最终会被夹到 0~总时长。**异步派发、最多等 0.5 s**：超时或不回答 = 按原目标跳；等待期间切歌则本次裁决作废（插件不用自己判断 `sid`）。处理器里不要再调 `musicxx.player.seek`（会再派发一次）。

### `musicxx.player.volume` 调整音量

载荷 `{from, to}`：应用**要把音量改成 `to`** 时派发一次（`from` = 当前音量，`to` = 这次要用的音量，都是 0~1，可能略大于 1 表示增益）。音量滑块、快捷键、静音 / 取消静音、局域网控制、命令行 / 能力、启动时恢复设置都会走这里。**改值本身由应用执行（实现固定），插件只能插手两头**：`before` 回答 `{"patch":{"to":0.5}}` = 改这次的目标值，`{"action":"cancel"}` = 这次不改（保持原音量，界面回弹）；`after` 回答 `{"value":{"patch":{"to":0.5}}}` = 改最终值，`{"action":"drop"}` = 这次的值作废（仍按 `before` 之后的目标值改：这次改动已经做过了，后链拦不下它）。`impl` 阶段不开放（注册被拒，返回码 -4）。最终值会被夹到应用的合法范围（0~1）。**异步派发、最多等 0.5 s**：超时或不回答 = 按原值执行。处理器里不要再调 `musicxx.player.setVolume`（会再派发一次）。

### `musicxx.player.speed` 调整播放速度

载荷 `{from, to}`：应用**要把播放速度改成 `to`** 时派发一次（`from` = 当前速度，`to` = 这次要用的速度，单位是倍速）。速度菜单、长按加速 / 减速、命令行 / 能力、定时停止的变速、启动时恢复设置都会走这里。**改值本身由应用执行（实现固定），插件只能插手两头**：`before` 回答 `{"patch":{"to":1.5}}` = 改这次的目标值，`{"action":"cancel"}` = 这次不改（界面回弹）；`after` 回答 `{"value":{"patch":{"to":1.5}}}` = 改最终值，`{"action":"drop"}` = 这次的值作废（仍按 `before` 之后的目标值改）。`impl` 阶段不开放（注册被拒，返回码 -4）。最终值会被夹到应用的合法范围（0.25~8）。**异步派发、最多等 0.5 s**。长按加 / 减速这类连续变化会连派多次，处理器要保持快，处理器里也不要再调 `musicxx.player.setSpeed`。

### `musicxx.player.pitch` 调整音调

载荷 `{from, to}`：应用**要把音调改成 `to`** 时派发一次（`from` = 当前音调，`to` = 这次要用的音调；1 是原调，范围 0.25~2）。播放页的音调菜单、快捷键、音效切换时的复位、启动时恢复设置都会走这里。**改值本身由应用执行（实现固定），插件只能插手两头**：`before` 回答 `{"patch":{"to":1.1}}` = 改这次的目标值，`{"action":"cancel"}` = 这次不改（界面回弹）；`after` 回答 `{"value":{"patch":{"to":1.1}}}` = 改最终值，`{"action":"drop"}` = 这次的值作废（仍按 `before` 之后的目标值改）。`impl` 阶段不开放（注册被拒，返回码 -4）。最终值会被夹到应用的合法范围（0.25~2）。**异步派发、最多等 0.5 s**。要主动改音调就调能力 `musicxx.player.setPitch`；处理器里不要再调它（会再派发一次）。

### `musicxx.player.error` 播放失败

载荷 `{sid, srcKey, isNowUseSrc, errorCount, durationMs, positionMs}`（`errorCount` 已包含本次失败）。裁决：`{"action":"stop"}` = 停止播放；`{"action":"skip"}` = 跳到下一曲；`{"action":"continue","patch":{"tryNextSrc":false}}` = 不再尝试当前源（跳过忽略错误并重试的分支，直接按主程序的换源/下一曲策略走）。异步派发（不占用调用线程，主程序不会被插件拖住）：等待期间切歌则本次裁决作废；处理器请尽快给出裁决，本次失败处理会等它结算。主程序只在"这条能力有处理器"时才派发。

### `musicxx.lyric.load` 歌词加载

载荷 `{sid, song, audio, parsed, path, enable, keyword, artist, lrcid, position, caller}`：主程序要为**一首歌加载歌词**时派发一次（外置 → 内置插件 → 应用自身，第一个给出合法歌词的生效）。`song` 是歌曲只读视图（`sid/name/artist/album/durationMs/srcKey/audio[]/video[]`，不含音频直链）；`audio` = 本轮音源视图（`type/srcKey/quality/durationMs/hashMd5/size`）；`parsed` = 实际播放用的那份音源（缓存文件 / 临时直链，字段同上）；`path` 只有本地、缓存、`content://`、asset 才有值（网络来源是空串 —— 要直链请自己走 `musicxx.net`）；`enable` = 这一轮允许做的事 `{musicxx_server（读拟声云歌词）, cache（读应用的歌词缓存）, builtin（读内置歌词：播放器元数据与媒体文件标签）, builtout（读同名外置歌词）, match（自动匹配）, upload（可自动上传）}`；`keyword` / `artist` = 自动匹配用的搜索串（前链可以改写）；`lrcid` > 0 = 强制用这一条云歌词；`position` 非空 = 强制读这个位置（文件路径，或歌词来源自己的标识）；`caller` = 谁在问（空串 = 主程序自己或命令行）。处理器回答 `{"patch": {"lyric": {"content": "[00:12.34]…", "lrcid": 0, "sourceType": "builtin", "offsetMs": 0}}}`：`content` 是 LRC 文本（主程序自己解析，不认别的格式），`sourceType` 取 `builtin` / `builtout` / `local` / `musicxx_server` / `match`（另有 `builtinCache` / `builtoutCache`；省掉按 `musicxx_server` 算；写 `builtin` / `builtout` 的歌词会像应用自己读到的那样进歌词缓存，并按 `enable.upload` 决定是否自动上传），`offsetMs` = 这首歌的歌词偏移（毫秒，可省）。`content` 为空、解析不出歌词行 = 这次不提供，主程序接着问下一个实现。`{"patch": {"lyric": {"disabled": true}}}` = 这首歌**禁用歌词**（这是合法结果：界面显示『禁用歌词』，后续读取全部不做）。`{"action": "cancel"}` 是拦下这次调用：这次不再问别的实现，也不写缓存。后链回答 `{"value": {"lyric": {…}}}` 换掉这次的结果，`{"action": "drop"}` = 这次按没有歌词处理。**回答请用 `patch` 包一层**：插件框架的 firstNonNull 只在收到 `patch` 或 `action` 时才停止遍历。前链能改写 `keyword` / `artist` / `lrcid` / `position` 与 `enable` 里的各项（回答 `{"patch": {…}}`），`{"action": "cancel"}` = 这次不加载歌词。异步派发：主程序最多等 8 s（超时按没给处理，接着走应用自己的加载）。应用自己的实现会把这一轮拆成五个细分埋点按顺序询问（`musicxx.lyric.load.musicxx_server` → `.cache` → `.builtin` → `.builtout` → `.match`）；**插件在这里接管之后，细分埋点不会再被询问**。

### `musicxx.lyric.load.musicxx_server` 歌词加载 · 拟声云歌词

载荷与回答格式同 `musicxx.lyric.load`。这一阶段读**拟声云歌词**（自建服务 / 歌曲绑定的那个歌词来源）：用户给这首歌指定过的歌词（按音源身份记在应用里的那条），或歌曲自带的歌词来源（`myId` / 链接 / 云盘 / 媒体库 / 本地文件）。应用自己的实现在这里调自建服务的歌词接口、读绑定的本地歌词文件，命中时 `sourceType` 是 `musicxx_server` 或 `local`。`enable.musicxx_server` 为 false 时主程序不会问这个点（`enableCloudLyric: false` 的调用点是『只从文件读歌词』的场景）。回答 `{"patch": {"lyric": {"disabled": true}}}` 表示这首歌禁用歌词，后续阶段不再执行。

### `musicxx.lyric.load.cache` 歌词加载 · 歌词缓存

载荷与回答格式同 `musicxx.lyric.load`。这一阶段读**歌词缓存**：应用自己保存过的歌词内容（按音源身份、md5、sha1、大小与时长命中）。`enable.cache` 为 false 时不会被询问；命中时 `sourceType` 是 `builtinCache` / `builtoutCache`（这份缓存是上一次读到内置 / 外置歌词时写下的）。插件接管后可以换成自己的歌词库（例如本地收藏的歌词文件索引）。

### `musicxx.lyric.load.builtin` 歌词加载 · 内置歌词

载荷与回答格式同 `musicxx.lyric.load`。这一阶段读**内置歌词**，两条路合在一起：播放器当前音源**已经读到的元数据标签**（切歌后它比重新解码文件先到，应用最多等 300 ms），以及由媒体解码器**从音频文件 / 缓存流里读出的标签歌词**（`path` 就是那个文件；原来叫 `load_lyric_builtIn`）。会在四种情况下被询问：前链指定了 `position`（只读那个文件）、这一轮允许读缓存且来源类型允许（看播放器元数据）、解析出来的音源是缓存文件 / 链接（不管 `enable.builtin`，原来就是先读一遍它的标签）、或 `enable.builtin` 为 true 且来源类型允许。应用自己的实现还会按来源类型跳过明显没有标签的那些（Bili、asset、缓存 id 等），插件替换实现后不再受这条限制。`sourceType` 缺省 `builtin`（会进歌词缓存），命中后主程序还可能自动上传到自建服务（看 `enable.upload`）。

### `musicxx.lyric.load.builtout` 歌词加载 · 外置歌词

载荷与回答格式同 `musicxx.lyric.load`。这一阶段读**外置歌词**：与音频文件同名的 `.lrc`（本地、链接、WebDAV），以及云盘与媒体库各自的同名歌词查找（阿里云盘、百度网盘、115、Subsonic / Jellyfin / Emby 的歌词接口；最后两种的 `path` 是空串，标识在歌曲视图里）。`enable.builtout` 为 true 且来源类型允许、或前链指定了 `position` 时会被询问；应用自己的实现会跳过明显没有同名文件的来源（Bili、`myId`、`myLink`、缓存、asset 等），插件替换实现后不再受这条限制。`sourceType` 缺省 `builtout`（会进歌词缓存）。

### `musicxx.lyric.load.match` 歌词加载 · 自动匹配

载荷与回答格式同 `musicxx.lyric.load`。这一阶段做**自动匹配**：前面几个阶段都没拿到歌词时，按歌名 / 歌手 / hash / 大小 / 时长向自建服务要推荐歌词。`enable.match` 为 true 时会被询问（调用方决定；设置里的「自动匹配歌词」开关在主程序那边就并进了这个值）。应用自己的实现还会跳过 15 分钟以上、歌名为空或名字里有『纯音乐 / 伴奏 / instrumental』的歌（插件替换后不再受这条限制）。供参考：`keyword` / `artist` 可以在前链里改写（例如换成自己的搜索串）。`sourceType` 缺省 `match`。插件接管后可以换成自己的匹配方式（歌词站搜索、按音频指纹匹配等）；匹配不到就返回空，主程序按『这首歌没有歌词』处理。

### `musicxx.media.spectrum.extract`

载荷 `{srcKey, name, artist, kind, path, durationMs, frames, binCount, frameHz, maxSeconds, caller}`（`caller` = 谁在问：空串 = 主程序自己取值或命令行，非空 = 主动调用它的插件 id）：主程序要提取一首歌的**整曲频谱**时派发一次（`path` 是本地/缓存文件路径，不是网络直链；`kind` = `local` / `cache` / `content` / `other`；`frames` 按时长推算、只作提示）。处理器返回 `{"spectrum": {"spectrums": "<base64>", "waveform": "<base64，可省>", "binCount": 256, "frameHz": 10}}` 就用插件的数据替代内置提取（内置实现是主程序自己用 mediaxx 提取）：`spectrums` 是整曲频点（帧数 × 256 个字节，0~255 表示 -80~0 dB，默认每秒 10 帧），`waveform` 是每帧 1 字节 RMS 响度（0~255 表示 -60~+20 dB；省掉或长度对不上时按每帧频点均值补一份近似响度）。不返回 / 没有 `spectrum` / 数据不合法（不是 base64、长度不是 256 的整数倍、`binCount` 与 `frameHz` 不是 256 与 10）= 这次不提供，主程序接着用已登记的实现（内置『音乐动效』）。**回答请用 `patch` 包一层**（写成 `patch.spectrum`）：插件框架的 firstNonNull 只在收到 `patch` 或 `action` 时才停止遍历，多个实现时裸字段会被后面的处理器覆盖（只有一个实现时两种写法等价）。异步派发：主程序最多等 30 s（超时按没给处理）；等待期间切歌则本次结果会被丢弃（可用 `srcKey` 自行校验）。主程序只在"这条能力有处理器"时才派发。返回 `{"action":"cancel"}` 是拦下这次调用：主程序这次不再询问其它实现（内置『音乐动效』也不跑，播放页频谱与副歌分析都拿不到数据），这次结果不写缓存；拦下只在本次询问有效，处理器被摘除（插件停用 / 卸载 / 关闭『拟声++』）后自动还原。要用它请先确认自己的数据已经算好（例如自己起线程提前算完），否则用户会看到功能凭空消失。**这个功能埋点对外开放调用**（能力 `musicxx.feature.point.call`）：外置插件、命令行与 agent 能主动调它并拿到原始数据，参数与结果见 `capability.list` 里的 `callDoc`。调用同样按这条处理器链问一遍，但**不写主程序的值仓、不改主程序状态**（只读值仓，绝不记录拦下标记），同一个功能埋点 + 同一个调用方的上一次调用没结束时拿到 `busy`。

### `musicxx.media.chorus.analyse`

载荷 `{srcKey, name, artist, kind, path, durationMs, hasWave, frames, binCount, frameHz, spectrums?, waveform?, config, caller}`（`caller` = 谁在问：空串 = 主程序自己取值或命令行，非空 = 主动调用它的插件 id）：主程序要分析一首歌的**副歌（高潮）区段**时派发一次。`hasWave` 为真时附带主程序已经拿到的整曲频谱（`spectrums` / `waveform` 的 base64，4 分钟歌曲约 800 KB —— 用不上的插件请不要注册这条能力）；`config` 是内置算法的参数（`bandCount` / `hopFrames` / `windowFrames` / `minRepeatLagSeconds` / `segmentSimilarity` / `minSegmentSeconds` / `maxSegmentSeconds` / `mergeGapSeconds`）。处理器返回 `{"chorus": {"sections": [{"start": 64000, "end": 100000, "confidence": 0.8, "energy": 0.7, "similarity": 0.9, "repeat": 3}], "totalDuration": 253000, "analyseTimeMs": 120}}`（时间单位毫秒）就用插件的区段替代内置分析；`sections` 是必需项（空数组 = 分析过了、这首歌没有副歌），每段至少要有 `start` 与 `end`，其余字段缺失按 0 处理。不返回 / 缺少 `sections` / 一个区段都解析不出来 = 这次不提供。**回答请用 `patch` 包一层**（写成 `patch.chorus`）：插件框架的 firstNonNull 只在收到 `patch` 或 `action` 时才停止遍历，多个实现时裸字段会被后面的处理器覆盖（只有一个实现时两种写法等价）。异步派发：主程序最多等 20 s；等待期间切歌则本次结果会被丢弃（可用 `srcKey` 自行校验）。主程序只在"这条能力有处理器"时才派发。返回 `{"action":"cancel"}` 可以拦下这次调用：主程序这次不再走内置分析（进度条上的副歌标记就没有了），处理器被摘除后自动还原。**这个功能埋点对外开放调用**（能力 `musicxx.feature.point.call`）：外置插件、命令行与 agent 能主动调它（参数与结果见 `capability.list` 里的 `callDoc`）；调用会先取一次频谱，**这一层同样不写值仓**，也不改主程序状态，同一个功能埋点 + 同一个调用方的上一次调用没结束时拿到 `busy`。

### `musicxx.media.palette.analyse`

载荷 `{srcKey, name, artist, hasCover, night, caller, cover}`：主程序要为一张封面取色（内置实现是封面颜色分析）时派发一次。`caller` = 谁在问（空串 = 主程序自己取值或命令行，非空 = 主动调用它的插件 id）；`cover` = 这次算哪一张图：`{kind: current | file | url | data, path?, url?, bytes?, imageBase64?, coverKey}`（`current` = 当前歌曲的封面，`file` / `url` / `data` 是调用方指定的那一张；`path` / `url` 是对应的地址，`data` 给 `bytes` 与 `imageBase64` —— 图太大时只有 `bytes`；`coverKey` 是这次的身份，插件可以按它自己缓存）。老插件不认 `cover` 也能跑：它们只看 `srcKey` / `name` / `artist` / `night`，对 `current` 这一种用法的结果是对的；别的来源它们给不出（返回空），主程序接着走自己的分析 —— 不会给错数据。处理器返回 `{"colors": {"main": "#rrggbb", ...}}`（键可取 `main` / `light` / `lightMuted` / `dark` / `darkMuted`，写法 `#rrggbb` 或 `#aarrggbb`）就用插件提供的这套颜色替代内置分析：它写进与内置分析同一批字段（**只在主程序自己问当前封面时**；外置通过 `musicxx.feature.point.call` 调它时只拿数据、不写字段），内置背景、插件背景与 `musicxx.icon.*` 来源都会拿到；不返回 / 没有 `colors` / 颜色一个都解析不出来 = 这次不提供，主程序照旧走内置分析。**回答请用 `patch` 包一层**（写成 `patch.colors`）：插件框架的 firstNonNull 只在收到 `patch` 或 `action` 时才停止遍历，多个实现时裸字段会被后面的处理器覆盖（只有一个实现时两种写法等价）。异步派发：不会卡住渲染准备；等待期间切歌时本次结果会被丢弃（可用 `srcKey` 自行校验）。返回 `{"action":"cancel"}` 可以拦下这次调用：主程序这次不再走内置取色（保持上一次的颜色），处理器被摘除后自动还原。**这个功能埋点对外开放调用**（能力 `musicxx.feature.point.call`）：外置插件、命令行与 agent 能主动调它并拿到 5 个原始色槽位，参数与结果见 `capability.list` 里的 `callDoc`。**调用没有副作用**：不写封面取色字段、不改内置背景（要改观感请用 `musicxx.media.palette.set`），同一个功能埋点 + 同一个调用方的上一次调用没结束时拿到 `busy`。

### `musicxx.feature.point.call` 调用功能埋点

参数：

| 参数 | 类型 | 必填 | 缺省 | 说明 |
|---|---|---|---|---|
| `id` | string | 是 | - | 功能埋点 id（见 `musicxx.feature.point.list`） |
| `args` | object | 否 | - | 交给实现的参数（键由该功能埋点定义） |
| `refresh` | boolean | 否 | `false` | 跳过值缓存重新算 |

三个阶段都在同一条通道上（`before` / `impl` / `after`），载荷都带 `phase` 以便同一个处理器分辨自己被叫的阶段：`before` 是 `{point, phase, args, caller}`（回答 `{"patch": {"args": {...}}}` 改这次调用的参数、`{"action": "cancel"}` 这次不执行实现）、`impl` 是 `{point, phase, args, caller}`（回答见下）、`after` 是 `{point, phase, args, value, caller}`（回答 `{"value": ...}` 改最终结果、`{"action": "drop"}` 这次没有结果）。以下是实现链（`impl`）的规则：有人要算一个**外置插件声明的功能埋点**时派发一次（`point` = 功能埋点 id，`args` = 调用方给的参数，`caller` = 调用方插件 id，空串 = 应用自己或命令行）。这是**一条通用的实现通道**：插件声明的功能埋点共用它，而不是每个点各占一条能力 id（插件框架只认固定的能力表，见 docs/plugin-guide.md）。处理器只实现自己负责的点：不是自己的点直接返回空（空 = 不回答）；是自己的点就返回 `{"patch": {"value": <任意 JSON>}}` —— **必须用 `patch` 包一层**，插件框架的 firstNonNull 只在收到 `patch` 或 `action` 时才停止遍历，否则后面的处理器会覆盖你的结果。`value` 键就是“实现方给出了结果”的判据（值可以是 null，例如“算过了、结果是空”）。返回 `{"action":"cancel"}` 是拦下这次调用：这次不再问别的实现。**同一条通道上所有实现都会收到同一次调用**，请按 `point` 过滤，不要假设只有自己收到。不要回答自己发起的调用（`caller` 等于自己的插件 id 时返回空；SDK 糖会自动做）。主程序不设超时，最多等到调用方自己的动作超时；同一个功能埋点 + 同一个调用方的上一次调用没结束时，调用方拿到 `busy`。功能埋点由插件用动作 `musicxx.feature.point.define` 声明、`musicxx.feature.point.undefine` 收回，声明跟着插件生命周期走。

### `musicxx.user.info` 当前用户

读当前登录用户：`{ok, login, uid, name, avatar}`。`login` = 是否已登录（未登录时 `uid` 为 -1、`name` 为空串、`avatar.hasAvatar` 为 false）；`avatar` = `{hasAvatar, kind, src}`，`kind` 与封面同一套说法（`local` / `cache` / `content` / `asset` / `network`），`src` 是头像来源本身（网络地址或本地路径；要图片字节就按 `kind` 自己读，本地用 `musicxx.fs.read`、网络用 `musicxx.net.fetch`）。只读：没有修改用户资料的入口。

### `musicxx.player.setVolume` 设置应用内音量

参数：

| 参数 | 类型 | 必填 | 缺省 | 说明 |
|---|---|---|---|---|
| `volume` | number（0~100） | 是 | - | 应用内音量（0~1；大于 1 按百分比处理） |

### `musicxx.player.setSpeed` 设置播放速度

参数：

| 参数 | 类型 | 必填 | 缺省 | 说明 |
|---|---|---|---|---|
| `speed` | number（0.25~8） | 是 | - | 播放速度（1 = 原速） |

### `musicxx.player.setPitch` 设置音调

参数：

| 参数 | 类型 | 必填 | 缺省 | 说明 |
|---|---|---|---|---|
| `pitch` | number（0.25~2） | 是 | - | 音调（1 = 原调） |

### `musicxx.player.setQuality` 设置音质

参数：

| 参数 | 类型 | 必填 | 缺省 | 说明 |
|---|---|---|---|---|
| `quality` | string | 是 | - | 音质（AudioQuality_e 的名字） |

### `musicxx.player.setLoopMode` 设置播放模式

参数：

| 参数 | 类型 | 必填 | 缺省 | 说明 |
|---|---|---|---|---|
| `mode` | enum：Order / RealRand / Only / SimulateRand / SimulateRandReflush | 是 | - | 播放模式（PlaylistLoopMode_e 的名字） |

### `musicxx.player.mpv.get` 读 mpv 属性

参数：

| 参数 | 类型 | 必填 | 缺省 | 说明 |
|---|---|---|---|---|
| `name` | string | 是 | - | mpv 属性名（原样交给 mpv，节点型属性用 `track-list/0/codec` 这种路径） |

参数 `name`（mpv 属性名，原样交给 mpv）。返回 `{ok, name, value}`，`value` 是 mpv 的文本形态（布尔是 yes / no）。**不做禁读**：`http-header-fields`（当前音源的请求头）、`path`（解析后的播放地址）也能读，里面可能有 token / cookie。节点型属性（`track-list` / `chapter-list`）要读子属性路径（`track-list/0/codec`），读不了时 `error` 是 `invalid_argument`。**高危接口**：直接操作播放内核，写错、执行错命令的后果由调用方承担（见 `docs/plugin-api.md` 的「mpv 控制接口」）。要观察属性变化就订阅广播 `musicxx.player.mpv.<属性名>`，不用调这条能力。

### `musicxx.player.mpv.set` 写 mpv 属性

参数：

| 参数 | 类型 | 必填 | 缺省 | 说明 |
|---|---|---|---|---|
| `name` | string | 是 | - | mpv 属性名 |
| `value` | string | 是 | - | 要写的值（文本；布尔写 yes / no） |

参数 `name` / `value`（都是文本；布尔写 `yes` / `no`）。返回 `{ok, name, value, mpvCode}`，`mpvCode` 是 libmpv 的返回（0 = 成功）。**不判断属性归属**：`volume` / `pause` / `time-pos` / `af` / `demuxer-cache-dir` 这类会和应用抢同一个值、或往磁盘写东西的属性也能写；应用自管的属性写完之后界面与设置里的值不会跟着变（下一次应用设置会覆盖回来）。要长期生效的滤镜用 `musicxx.player.mpv.filter`（按槽位加），直接写 `af` 是整串替换。**高危接口**：后果由调用方承担。

### `musicxx.player.mpv.command` 执行 mpv 命令

参数：

| 参数 | 类型 | 必填 | 缺省 | 说明 |
|---|---|---|---|---|
| `args` | array<string> | 是 | - | mpv 命令的参数数组（第一项是命令名，例如 ["frame-step"]） |

动词 `command` 是 mpv 自己的说法（`mpv_command`）：这条能力就是「执行一条 mpv 命令」，不另起语义动词。参数 `args`（字符串数组，第一项是命令名，后面是参数，至少 1 项），原样交给 `mpv_command_async`。**没有白名单**：`run` / `subprocess`（执行本机程序）、`loadfile`（换片源）、`screenshot-to-file` / `dump-cache`（写任意路径）、`script-*`、`quit`、`playlist-*` 都会真的执行。返回 `{ok, command, mpvCode}`。不支持「一整行文本」的写法（libmpv 只有同步的 `mpv_command_string`，本接口只用异步接口）。**高危接口**：后果由调用方承担。

### `musicxx.player.mpv.filter` 音视频滤镜槽位

参数：

| 参数 | 类型 | 必填 | 缺省 | 说明 |
|---|---|---|---|---|
| `action` | enum：set / remove / list | 否 | `set` | 加 / 删槽位，或列当前槽位 |
| `target` | enum：audio / video | 否 | `audio` | 音频滤镜（af）或视频滤镜（vf） |
| `name` | string | 否 | - | 槽位名（1~64 位字母数字与 _ - .；list 时不用） |
| `value` | string | 否 | - | 滤镜串（set 必填，例如 stereotools=mlev=1:slev=1.8） |

动词 `filter` 是 mpv 自己的说法（`af` / `vf` 的滤镜链）：这条能力管的就是滤镜槽位。参数 `action`（`set` / `remove` / `list`，缺省 `set`）、`target`（`audio` / `video`，缺省 `audio`）、`name`（槽位名，1~64 位字母数字与 `_ - .`）、`value`（滤镜串，`set` 必填）。插件调用时槽位键自动加 `plugin:<插件 id>:` 前缀，两个插件不会撞名、卸载时按前缀摘掉；应用自己的三段（均衡器 / 音效 / 音调）排在插件槽位前面。写入被 mpv 拒绝时先把槽位还原再写一次，应用原本的音效仍然生效。返回 `{ok, target, name, slot, value, chain}`；`list` 返回 `{ok, audio:{槽位:滤镜串}, video:{...}}`。**高危接口**：滤镜串写错的后果由调用方承担。

### `musicxx.songlist.listSongs` 读歌单歌曲

参数：

| 参数 | 类型 | 必填 | 缺省 | 说明 |
|---|---|---|---|---|
| `pid` | integer | 是 | - | 歌单 pid |
| `type` | string | 否 | - | 歌单类型提示（local / 其它）；pid 不在当前歌单表里时用它构造 |
| `limit` | integer（≥ 1） | 否 | `200` | 最多返回几首 |
| `offset` | integer（≥ 0） | 否 | `0` | 从第几首开始 |
| `detail` | boolean | 否 | `false` | 给完整字段（改歌信息前先读一遍用） |

### `musicxx.songlist.play` 播放歌单

参数：

| 参数 | 类型 | 必填 | 缺省 | 说明 |
|---|---|---|---|---|
| `pid` | integer | 是 | - | 歌单 pid |
| `index` | integer（≥ 0） | 否 | - | 从第几首开始（缺省 / 越界都是第一首） |

### `musicxx.songlist.addSong`

参数：

| 参数 | 类型 | 必填 | 缺省 | 说明 |
|---|---|---|---|---|
| `pid` | integer | 是 | - | 目标歌单 pid |
| `songs` | array<any> | 否 | - | 要加的歌（与 song 二选一） |
| `song` | any | 否 | - | 单首写成对象（与 songs 二选一） |
| `dedup` | boolean | 否 | `true` | 跳过已经在歌单里的歌 |

### `musicxx.songlist.removeSong` 从歌单移除歌曲

参数：

| 参数 | 类型 | 必填 | 缺省 | 说明 |
|---|---|---|---|---|
| `pid` | integer | 是 | - | 歌单 pid |
| `sid` | integer | 否 | - | 要删的一首（与 sids 二选一） |
| `sids` | array<any> | 否 | - | 要删的多首 sid |

### `musicxx.songlist.create` 新建歌单

参数：

| 参数 | 类型 | 必填 | 缺省 | 说明 |
|---|---|---|---|---|
| `name` | string | 是 | - | 歌单名称 |
| `type` | string | 否 | `local` | `local`（本地）或 `net` / `online`（在线，需要先登录） |
| `songs` | array<any> | 否 | - | 顺手加进来的歌（与 song 二选一） |
| `song` | any | 否 | - | 单首写成对象（与 songs 二选一） |
| `dedup` | boolean | 否 | `true` | 跳过已经在歌单里的歌 |

新建一张本地（`type: local`，缺省）或在线（`type: net`，需要先登录）歌单；`songs` 的写法与 `musicxx.songlist.addSong` 完全一样（建完顺手加进去）。

**提交前的拦截**（能力阶段只有 `before`：实现固定由应用提供，`impl` 不对插件开放）：主程序**即将新建一张歌单**时派发一次，插件可以改这次提交的信息或拦下。载荷 `{pid, type, name, depict, access, accessName, hasPasswd, icon, sort, sortType, sortReverse, songCount, caller}`：`pid` 是 0（还没有 pid），`type` 是 `local` / `net`，`access` 是 `0` / `100` / `200`（对应 `accessName` 的 `private` / `protected` / `public`），`hasPasswd` = 有没有设访问密码（**密码正文不交给插件**，要改就在 `patch.passwd` 里给新值），`icon` = 封面来源（本地路径或 http(s) 链接，空串 = 没有封面），`sort` / `sortType` / `sortReverse` = 歌单自己的排序方式，`songCount` = 曲目数，`caller` = 谁发起（空串 = 界面或应用自己，非空 = 触发这次新建的插件 id）。回答 `{"patch":{"name":"…","depict":"…","access":"public","passwd":"…","icon":"…","sort":"name","sortReverse":true}}` 改这次提交的信息（按界面同一套规则校验：名称 1~50 字符、密码 4~10 位数字字母、封面本地路径要存在；不合法的字段保持原值），`{"action":"cancel","reason":"…"}` = 这次不新建（界面把 `reason` 提示给用户，外部调用拿到 `error: canceled`）。异步派发、最多等 5 s：超时或不回答 = 按原信息提交。范围：新建歌单页（在线 / 本地）、按文件夹批量导入新歌单、本能力（命令行 / MCP / 链接 / 插件调用都会经过）。注意：**新建本地歌单时可见性会被固定成「公开」**，插件改 `access` 对本地歌单没有效果。

### `musicxx.songlist.update` 改歌单信息

参数：

| 参数 | 类型 | 必填 | 缺省 | 说明 |
|---|---|---|---|---|
| `pid` | integer | 是 | - | 要改的歌单 pid |
| `name` | string | 否 | - | 新名称（1~50 个字符） |
| `depict` | string | 否 | - | 简介（空串 = 清空） |
| `access` | enum：private / protected / public | 否 | - | 可见性 |
| `passwd` | string | 否 | - | 访问密码（access 为 protected 时 4~10 位数字字母） |
| `icon` | string | 否 | - | 封面：本地绝对路径或 http(s) 链接，空串 = 清空 |
| `sort` | enum：custom / name / artist / album / year / size / fileName / createdTime / lastedTime / appendTime / duration | 否 | - | 歌单自己的排序方式（不是当前播放队列） |
| `sortReverse` | boolean | 否 | - | 倒序 |

参数 `{pid, name?, depict?, access?, passwd?, icon?, sort?, sortReverse?}`：`pid` 必填，其余只写要改的字段。`name` 与 `passwd` 用界面同一套规则校验（`PlaylistStore.reg_playlist_name` / `reg_playlist_passwd`）；`access` 收 `private` / `protected` / `public`，`protected` 时校验密码；`icon` 给本地绝对路径或 http(s) 链接，空串 = 清空封面（只写来源，不复制、不上传）；`sort` 收 `custom` / `name` / `artist` / `album` / `year` / `size` / `fileName` / `createdTime` / `lastedTime` / `appendTime` / `duration`，`sortReverse` 为真表示倒序。改的是歌单自己的排序方式（不是当前播放队列，队列请用局域网控制指令 `SetPlaylistSort` 或界面）。可改 = 本地歌单、自己创建的在线歌单（「我喜欢」也算自己的）；收藏的别人的在线歌单不可改。保存本地写库、在线提交服务端（`post_setListInfo`）。回答 `{ok, pid, name, type: local|net, access, sortType, sortReverse, total, changed:[字段名…]}`；失败回答 `{ok: false, error: …}`，`error` 取 `invalid_argument`（参数不合法）/ `not_found`（没有这张歌单）/ `not_allowed`（不是自己的歌单）/ `failed`（保存失败）。

**提交前的拦截**（能力阶段只有 `before`：实现固定由应用提供，`impl` 不对插件开放）：主程序**即将提交这张歌单的信息**时派发一次，插件可以改这次提交的信息或拦下。载荷与回答格式同 `musicxx.songlist.create` 的拦截段落（`pid` > 0，`type` 是这张歌单的类型，其余字段是**即将提交的整份信息**，不是只给改动的字段）。范围：歌单编辑页（名称 / 简介 / 可见性 / 访问密码 / 封面）、歌曲列表页的排序方式与音源绑定保存、歌单脚本绑定、本能力。**保存歌曲内容（加歌 / 删歌 / 同步原音源合并）不派发这个阶段**。`{"action":"cancel"}` = 这次不保存（界面提示 `reason`，改了的东西留在界面上不回滚）。

### `musicxx.songlist.remove` 删除歌单

参数：

| 参数 | 类型 | 必填 | 缺省 | 说明 |
|---|---|---|---|---|
| `pid` | integer | 是 | - | 要删的歌单 pid |

参数 `{pid}`（必填）。本地歌单删库记录与它的歌曲列表；自己创建的在线歌单删服务端记录；收藏的别人的在线歌单是**取消收藏**（`unstarred: true`，歌单在服务器上仍然存在）——两者与界面列表里的删除/移除是同一套语义。不能删的：「我喜欢」（`invalid_state`）、历史 / 临时 / 排行榜这类内置列表（`not_allowed`）、正在同步音源的歌单（`busy`）、找不到的 pid（`not_found`）。删掉的正好是当前播放队列对应的歌单时返回 `current: true`，正在播的歌不受影响。回答 `{ok, pid, name, type: local|net, removed: true, unstarred, current}`；失败回答 `{ok: false, error: …}`（错误名同上，另加 `busy` / `invalid_state`）。

**删除之前的拦截**（能力阶段只有 `before`：实现固定由应用提供，`impl` 不对插件开放）：载荷 `{pid, type, name, songCount, unstarred, current, caller}`：`unstarred` 为真表示收藏的别人的在线歌单这次是**取消收藏**（歌单在服务器上还在），`current` 为真表示它正好是当前播放队列，`caller` = 谁发起（空串 = 界面或应用自己，非空 = 触发这次删除的插件 id）。只认 `{"action":"cancel","reason":"…"}` = 这次不删除（界面把 `reason` 提示给用户）；别的回答都不影响删除。范围：歌单列表页的勾选删除、本能力。

### `musicxx.songlist.favorite` 收藏当前歌曲

参数 `{favorite?}`：不写 = 按当前状态取反；写 `true` / `false` = 设成那个状态（已经是目标状态时不再发请求）。

返回 `{ok, favorite, srcKey}`：`favorite` = 动作之后当前歌曲在「我喜欢」里的状态，`srcKey` = 当前歌曲的音源身份（完整 md5 串，没有音源身份时为空串）。当前没有歌曲 / 歌曲没有音源身份 → `{ok:false, error:"当前没有可收藏的歌曲"}`。

行为与播放页的收藏按钮一致：未登录时不会收藏（应用自己提示登录），当前播放列表就是「我喜欢」时同步增删播放队列。

### `musicxx.songlist.sync` 同步歌单音源

参数：

| 参数 | 类型 | 必填 | 缺省 | 说明 |
|---|---|---|---|---|
| `pid` | integer | 是 | - | 要同步的歌单 pid |

### `musicxx.playlist.listSongs` 读播放列表歌曲

参数：

| 参数 | 类型 | 必填 | 缺省 | 说明 |
|---|---|---|---|---|
| `limit` | integer（≥ 1） | 否 | `200` | 最多返回几首 |
| `offset` | integer（≥ 0） | 否 | `0` | 从第几首开始 |
| `detail` | boolean | 否 | `false` | 给完整字段（改歌信息前先读一遍用） |

### `musicxx.playlist.playSong` 播播放列表里的歌

参数：

| 参数 | 类型 | 必填 | 缺省 | 说明 |
|---|---|---|---|---|
| `sid` | integer | 是 | - | 当前播放列表里的歌曲 sid |

### `musicxx.playlist.addSong`

参数：

| 参数 | 类型 | 必填 | 缺省 | 说明 |
|---|---|---|---|---|
| `songs` | array<any> | 否 | - | 要加的歌（与 song 二选一） |
| `song` | any | 否 | - | 单首写成对象（与 songs 二选一） |
| `dedup` | boolean | 否 | `true` | 跳过已经在播放列表里的歌 |
| `afterSid` | integer | 否 | - | 插到这一首后面（缺省插在最前） |

### `musicxx.playlist.removeSong` 从播放列表移除歌曲

参数：

| 参数 | 类型 | 必填 | 缺省 | 说明 |
|---|---|---|---|---|
| `sid` | integer | 否 | - | 要删的一首（与 sids 二选一） |
| `sids` | array<any> | 否 | - | 要删的多首 sid |

### `musicxx.lyric.current.get` 当前歌词

参数：

| 参数 | 类型 | 必填 | 缺省 | 说明 |
|---|---|---|---|---|
| `limit` | integer（≥ 0） | 否 | - | 最多返回几行（0 = 全部） |
| `word` | boolean | 否 | `false` | 带逐字时间 |

### `musicxx.lyric.current.update` 换当前歌词

参数：

| 参数 | 类型 | 必填 | 缺省 | 说明 |
|---|---|---|---|---|
| `lrcid` | integer | 否 | - | 拟声云歌词 id（只接受云歌词） |
| `offsetMs` | number（-600000~600000） | 否 | - | 这首歌的歌词偏移（毫秒，±600000） |

### `musicxx.lyric.current.updateContent` 换显示歌词

参数：

| 参数 | 类型 | 必填 | 缺省 | 说明 |
|---|---|---|---|---|
| `lrc` | string | 否 | - | 新的歌词文本（与 content 二选一） |
| `content` | string | 否 | - | 新的歌词文本（与 lrc 同义） |

### `musicxx.lyric.getBySrc` 按来源取歌词

参数：

| 参数 | 类型 | 必填 | 缺省 | 说明 |
|---|---|---|---|---|
| `src` | string | 否 | - | 歌词来源（与 type 一起给） |
| `type` | string | 否 | - | 歌词来源类型名 |
| `lrcid` | integer | 否 | - | 拟声云歌词 id（与 type + src 二选一） |
| `limit` | integer（≥ 0） | 否 | - | 最多返回几行（0 = 全部） |
| `word` | boolean | 否 | `false` | 带逐字时间 |
| `refresh` | boolean | 否 | `false` | 跳过缓存重新读 |

### `musicxx.lyric.search` 搜索歌词

参数：

| 参数 | 类型 | 必填 | 缺省 | 说明 |
|---|---|---|---|---|
| `keyword` | string | 否 | - | 搜索词（与 name + artist 二选一） |
| `q` | string | 否 | - | 搜索词（与 keyword 同义） |
| `info` | string | 否 | - | 整条搜索串（给了就不再看歌名歌手） |
| `name` | string | 否 | - | 歌名 |
| `artist` | string | 否 | - | 歌手 |
| `limit` | integer（≥ 1） | 否 | `20` | 最多几条结果 |

### `musicxx.ui.toast` 轻提示

参数：

| 参数 | 类型 | 必填 | 缺省 | 说明 |
|---|---|---|---|---|
| `text` | string | 否 | - | 提示文字（与 message 同义） |
| `message` | string | 否 | - | 提示文字（与 text 同义） |
| `kind` | string | 否 | - | `error` 时用错误样式，其余是普通轻提示 |

### `musicxx.ui.dialog` 确认弹窗

参数：

| 参数 | 类型 | 必填 | 缺省 | 说明 |
|---|---|---|---|---|
| `title` | string | 否 | - | 标题 |
| `content` | string | 否 | - | 正文（与 blocks 二选一） |
| `message` | string | 否 | - | 正文（与 content 同义） |
| `blocks` | array<any> | 否 | - | 富内容块（与 content 二选一） |
| `textConfirm` | string | 否 | - | 确认键文字 |
| `textCancel` | string | 否 | - | 取消键文字 |

### `musicxx.ui.openRoute` 打开页面

参数：

| 参数 | 类型 | 必填 | 缺省 | 说明 |
|---|---|---|---|---|
| `route` | string | 是 | - | 页面地址（官方路由名，或 `ext://<插件id>/<内容 id>`） |
| `arguments` | object | 否 | - | 交给页面的参数 |

### `musicxx.ui.playing.openMenu` 播放页「更多」菜单

无参数，打开菜单后**立即**返回 `{ok:true}`（不等用户关掉菜单）。

菜单内容与内置的完全一样：歌词来源 / 选择歌词 / 刷新歌词 / 局域网投送 / 加入歌单 / 移除当前歌曲 / 快捷功能 / 视频开关 / 播放模式 / 时长显示 / 沉浸模式。插件替换了整块控制按钮栏（`musicxx.ui.playing.controlBar`）又想保留这个入口时用它。

### `musicxx.ui.setFontFamily` 切换字体

参数：

| 参数 | 类型 | 必填 | 缺省 | 说明 |
|---|---|---|---|---|
| `fontFamily` | string | 否 | - | 要用的字体名（空串 = 恢复默认） |

### `musicxx.ui.setAnimatedLevel` 设置动画等级

参数：

| 参数 | 类型 | 必填 | 缺省 | 说明 |
|---|---|---|---|---|
| `value` | enum：undefined / disable / low / medium / high / max | 是 | - | 动画等级（枚举 id；插件调用也接受整数编码 -1 / 10 / 20 / 30 / 40 / 50） |

参数 `{value}`：取 `undefined` / `disable` / `low` / `medium` / `high` / `max`（枚举 id，插件调用也接受整数编码 -1/10/20/30/40/50）。走与设置页**完全相同**的写入路径（`theme_s.setEnableAnimatedLevel`），改完发布广播 `musicxx.ui.animatedLevel`。

回答 `{ok: true, value}`；取值非法时返回失败并说明原因（`value` 不能识别）。值没变时也算成功（不会重复写库）。

### `musicxx.ui.setParticleAnimate` 设置粒子动画

参数：

| 参数 | 类型 | 必填 | 缺省 | 说明 |
|---|---|---|---|---|
| `value` | boolean | 是 | - | true = 打开粒子动画，false = 关闭 |

参数 `{value}`：布尔开关（也接受 `1` / `0` / `true` / `false` 文本）。走设置页同一条写入路径（`setting_s.enableSnappableAnimate.setValue`），改完发布广播 `musicxx.ui.particleAnimate`。

回答 `{ok: true, value}`；值解析不出布尔时返回失败并说明原因。

### `musicxx.ui.setSongIconRotate` 设置歌曲图旋转

参数：

| 参数 | 类型 | 必填 | 缺省 | 说明 |
|---|---|---|---|---|
| `value` | boolean | 是 | - | true = 打开歌曲图旋转，false = 关闭 |

参数 `{value}`：布尔开关（也接受 `1` / `0` / `true` / `false` 文本）。走设置页同一条写入路径（`setting_s.enableIconRotate.setValue`），改完发布广播 `musicxx.ui.songIconRotate`。

回答 `{ok: true, value}`；值解析不出布尔时返回失败并说明原因。

### `musicxx.ui.setSongIconWave` 设置歌曲图波浪

参数：

| 参数 | 类型 | 必填 | 缺省 | 说明 |
|---|---|---|---|---|
| `value` | boolean | 是 | - | true = 打开歌曲图波浪，false = 关闭 |

参数 `{value}`：布尔开关（也接受 `1` / `0` / `true` / `false` 文本）。走设置页同一条写入路径（`setting_s.enableIconWave.setValue`），改完发布广播 `musicxx.ui.songIconWave`。

回答 `{ok: true, value}`；值解析不出布尔时返回失败并说明原因。

### `musicxx.ui.setIndexBarVisible` 显示/隐藏列表索引栏

参数：

| 参数 | 类型 | 必填 | 缺省 | 说明 |
|---|---|---|---|---|
| `value` | boolean | 是 | - | true = 显示列表索引栏，false = 隐藏 |

参数 `{value}`：布尔开关（也接受 `1` / `0` / `true` / `false` 文本）。控制全应用列表右侧的索引栏（歌曲 / 歌单 / 目录 / 音乐云盘列表）显示还是隐藏；**只存在内存里**，应用重启回到显示（`true`），也没有设置页的开关。改完发布广播 `musicxx.ui.indexBarVisible`。

回答 `{ok: true, value}`；`value` 解析不出布尔时返回失败并说明原因。

### `musicxx.theme.setCurrent` 切换当前主题

参数 `{id}`：主题 id（`mimicryLight` / `mimicryNight`，也认明暗写法 `light` / `night`，即 `musicxx.theme.available` 里的 `kind`）。走 `theme_s.setIndex`：只切显示，**不改主题模式**、不写用户的模式设置、不暂停跟随（下一次跟随判断照样会改回来 —— 要“切了就停在那”用 `musicxx.theme.setTempMode`）。改完发布广播 `musicxx.theme.current`。

回答 `{ok: true, id}`；id 非法时返回失败并说明原因。

### `musicxx.theme.setMode` 设置主题模式

参数 `{mode}`：`light` / `night` / `followSystem` / `followTime` / `followScreenBrightness`（也接受整数编码 1~5）。写进用户的持久设置并立即按新模式切（`theme_s.setUseModel`），改完发布广播 `musicxx.theme.mode`（以及 `musicxx.theme.current`、`musicxx.state.app` 里的 `isNight`）。

回答 `{ok: true, mode}`；取值非法时返回失败并说明原因。

### `musicxx.theme.setTempMode` 临时切换主题

参数 `{target}`：主题 id 或 `toggle`（按当前明暗互切）。与侧边抽屉按钮、局域网控制的临时切主题是同一语义：走 `theme_s.setCustom`，**会暂停主题跟随**（用户下次手动切模式才恢复）。

它表达的是一次操作、没有当前值，所以只有能力、没有对应广播。回答 `{ok: true, id}`；`target` 既不是主题 id 也不是 `toggle` 时返回失败并说明原因。

### `musicxx.ui.loadFont` 加载字体

参数：

| 参数 | 类型 | 必填 | 缺省 | 说明 |
|---|---|---|---|---|
| `family` | string | 是 | - | 注册到主程序的字体名 |
| `path` | string | 否 | - | 字体文件路径（与 data 二选一） |
| `data` | string | 否 | - | 字体字节的 base64（与 path 二选一） |
| `apply` | boolean | 否 | `true` | 加载后立即使用（false = 只注册） |

### `musicxx.fs.stat` 查看本地路径

载荷 `{path}`：`path` 可以是绝对路径、`file://` 地址，也可以是以插件目录为基准的相对路径（与 `musicxx.ui.loadFont` 的 `path` 同一套写法）。回答 `{ok, path, name, exists, isDir, isFile, size, modifiedMs}`：路径不存在时 `ok:true` + `exists:false`（不是错误）；`size` / `modifiedMs` 只对文件有意义。只读能力，不改任何东西。插件可以读出本机文件是插件的固有权限（动态库插件与主程序同进程，本来就能读写整台机器），这条能力只是把 JS 插件也放到同一水平；不需要读文件的插件不要调它。

### `musicxx.fs.list` 列出本地目录

载荷 `{path, dirsOnly?, offset?, limit?}`：只列**这一层**，不递归；`dirsOnly` 为真时只返回子目录；`offset` / `limit` 按名称排序后切片（缺省 0 / 500，最多 5000，超过会截断并在 `hasMore` 里告诉还有）。回答 `{ok, path, entries:[{name, path, isDir, size, modifiedMs}], total, hasMore}`；`total` 是这一层读完以后的条目数（给了 `limit` 也是全量），`hasMore` = 还有没给出来的。路径不存在 / 不是目录返回 `ok:false` + `error`。只读能力；符号链接按它指向的目标算（与系统浏览一致）。

### `musicxx.fs.read` 读本地文件

载荷 `{path, offset?, size?}`：从 `offset`（字节，缺省 0）读 `size` 字节（缺省 256 KiB，最多 4 MiB，超过按上限截断）。回答 `{ok, path, offset, bytes, size, data, eof}`：`size` 是整个文件的大小，`bytes` 是这次读到的字节数，`data` 是这部分的 base64，`eof` 表示已经读到文件末尾。`offset` 超过文件大小时 `ok:true` + `bytes:0` + `eof:true`。只读能力；大文件请分多次读（每次都会过一遍 Dart 与 JS，单次不要超过几百 KB）。

### `musicxx.ui.slot.list` 列出可选槽位

参数：

| 参数 | 类型 | 必填 | 缺省 | 说明 |
|---|---|---|---|---|
| `slot` | string | 否 | - | 只看一个槽位（缺省看全部） |

### `musicxx.ui.slot.current` 当前槽位项

参数：

| 参数 | 类型 | 必填 | 缺省 | 说明 |
|---|---|---|---|---|
| `slot` | string | 否 | - | 槽位 id（缺省用默认槽位） |

### `musicxx.ui.slot.set` 设置槽位项

参数：

| 参数 | 类型 | 必填 | 缺省 | 说明 |
|---|---|---|---|---|
| `slot` | string | 否 | - | 槽位 id（缺省用默认槽位） |
| `id` | string | 是 | - | 候选 id（见 `musicxx.ui.slot.list`） |

参数：`slot`（槽位 id，缺省是播放页背景 `player.background`；还可以是 `player.icon` / `player.visualizer`）；`id`（候选 id：内置项 `musicxx.*`、插件项 `plugin.<插件id>.<名字>`，以及 `musicxx.default` 写回默认值、`musicxx.previous` 交还控制权）。**切换本身由应用执行（`impl` 只有应用一个实现）**：`before` 回答 `{"patch":{"id":"musicxx.auto","slot":"player.icon"}}` 换这次的目标，`{"action":"cancel"}` = 这次不换；`after` 拿到结果（`{ok, slot, id}`）后可以 `value` 改写或 `drop` 作废。**所有入口都走这一条能力**：设置页 / 动效页 / 插件按钮 / 命令行 / MCP 都是同一个调用点，所以插件把样式切走这件事也能在后面改回来。失败码：`unknown_slot` / `invalid_argument` / `failed`（候选不存在或不可用时 `error` 是原因）。

### `musicxx.ui.slot.info` 界面槽位与内容

参数：`slot`（可省：只着这一个槽位）。返回 `{ok, slots, variables}`：`slots` 每一项是 `{slot, kind, owner, label, active, variables, registrations, contents}` —— `kind` 是槽位形态（item / insert / replace / selectable / pageBackground / page / overlay），`owner` 是插件声明的槽位所有者（应用预留的是空串），`active` = 现在有没有挂载点，`registrations` 是插件注册的内容（`itemId / plugin / id / deps / order / minIntervalMs`），`contents` 是缓存里真正渲染的那一份（`rev / documentVersion / hasContent / hasAnimation / lastError / bytes`；`replace` / `selectable` 只给生效的那一份）。`variables` 是变量清单。只读：请求重生成用 `musicxx.ui.slot.update`。

### `musicxx.ui.slot.vars` 槽位变量值

参数：`slot`（必填）、`id`（可省：只看某一条内容的依赖）。返回 `{ok, slot, active, items}`：`items` 每项是 `{itemId, plugin, id, deps, order, values, missing}` —— `values` 是声明的依赖变量 → 当前值（作用域变量给的是当前挂载点填的那一份；没有挂载点时作用域变量为 null），`missing` 是取不到值的变量 id。只读。

### `musicxx.ui.slot.update` 要求重生成内容

参数：`slot`（必填）、`id`（可省：内容全名 `plugin.<插件 id>.<短 id>`，可多次给或给 `ids` 数组；只写短 id 不认）、`plugin`（可省：只看这个插件的内容）。返回 `{ok, slot, ids}`。**总会请求**：不等变量变化、不管上次的上下文是不是一样（与自动刷新区别就在这里）。每条内容最多一个处理中请求，执行期间多次调用只保留最后一次。没有挂载点的槽位也会请求（结果进缓存，下一次挂载直接用）。**只能应用内部 / 命令行调**：插件要自己的内容重生成用自己的 `musicxx.ui.slot.update`，不然任何一个插件都能把别的插件的界面拖进重生成循环。

### `musicxx.ui.playing.foreground.set` 设置播放页前景

参数：

| 参数 | 类型 | 必填 | 缺省 | 说明 |
|---|---|---|---|---|
| `style` | string | 否 | - | mask（默认）/ neumorphism |
| `colors` | object | 否 | - | {main?, cross?, block?}，颜色串 #rrggbb 或 #aarrggbb |
| `clear` | boolean | 否 | - | true = 清空回主题默认 |

参数：style（mask 浅色遮罩样式，默认 / neumorphism 常规轻拟物，未知值按 mask）；colors（对象，main 普通色 / cross 减淡色 / block 块背景色，颜色串 #rrggbb 或 #aarrggbb，缺的用主题默认补齐；给了 colors 就一定用遮罩样式）；clear: true 清空回主题默认。**三色怎么用由应用执行（`impl` 只有应用一个实现）**：`before` 可以 `patch.colors` / `patch.style` 改这次的值或 `cancel`，`after` 拿到结果后可以 `value` 改写或 `drop`。失败码：not_active = 调用方不是当前生效的播放页背景插件；not_selected = 它的背景样式当前没被选中；invalid_argument = 参数非法。生效项换人 / 插件停用 / 卸载时应用会自动清空；同一个插件里切歌、切昼夜不清。

### `musicxx.player.audioEffect.list` 列出音效

音效 id 有两种：内置预设 `musicxx.<短名>`（例如 `musicxx.bassUp`），插件注册的音效就是它的 UI 项 id（`plugin.<插件id>.<短名>`）。`enabled` = 『音效』插件当前是否启用（关着时音效不会真的生效）。`selected` 标出当前选中的那一项。

### `musicxx.player.audioEffect.get` 当前音效

没有音效时返回 `{ok: true, enabled, id: "", title: ""}`，不是错误。

### `musicxx.player.audioEffect.set` 设置音效

参数：

| 参数 | 类型 | 必填 | 缺省 | 说明 |
|---|---|---|---|---|
| `id` | string | 是 | - | 音效 id（`musicxx.<短名>` 或插件 UI 项 id；`musicxx.none` = 取消） |

`id` 必须来自 `musicxx.player.audioEffect.list`；未知 id 返回 `unknown_item`。设置会写库并立即应用（写 mpv `af`，与界面里选音效完全同一条路）。音效与均衡器、自定义音调互斥：选用音效会关掉均衡器；带 `pitch` 的音效会先把用户音调复位。`enabled` 为假表示『音效』插件没启用，配置已写入但当前不生效。停用 / 卸载插件后选中的插件音效会回退成「没有音效」。

### `musicxx.media.palette.get` 封面取色

参数：

| 参数 | 类型 | 必填 | 缺省 | 说明 |
|---|---|---|---|---|
| `force` | boolean | 否 | `false` | 跳过缓存重新取色 |

### `musicxx.media.cover.set` 设置当前歌曲图片

把一张图片设为**当前正在播放歌曲的图**：播放页大图、通知栏、锁屏、桌面小组件、封面取色都读这一份，设置后立即生效。参数 `icon` 必给、`icon96` 可选，两者都支持三种写法：`{"data": "<图片字节的 base64>", "format": "png", "width": 0, "height": 0}` / `{"path": "<本地绝对路径>"}` / `{"url": "https://…"}`。`data` 的 `format` 可省（按内容识别）；给原始像素（`format: "rgba"`）时必须一起给 `width` / `height`。`data` 会写进图片缓存（`<音源身份>@cover-<内容键>`，给了 `icon96` 时再写一张 `…_96`），单张上限 16 MiB，解码失败会拒绝；`path` / `url` 原样使用、不复制（文件/地址失效时界面回退默认图）。可选 `sid` = 调用方认为的当前歌曲，与当前不一致返回 `stale`。`{"clear": true}` = 删掉这首歌的插件图并重新取一次封面（同时清掉 `set` 锁，回落应用自己的取值链，这条链仍然可以再问 `musicxx.media.cover.resolve`）。回答 `{ok, sid, srcKey, origin, icon, icon96, bytes, width, height}`：`icon` / `icon96` 是 `{kind, type, src}`（`kind` = `cache` / `local` / `network`；`icon96` 没给时为 null）；`bytes` / `width` / `height` 只在 `data` 形态下有意义（其余为 0）。失败回答 `{ok: false, error: …}`，`error` 取 `no_song`（当前没有正在播放的歌曲或它没有音源身份）/ `stale`（`sid` 与当前歌曲不一致）/ `invalid_argument`（参数格式不对、`path` 不存在 / 不是普通文件、`url` 不是 http(s)）/ `too_large`（单张超过 16 MiB）/ `decode_failed`（字节解不出图片）/ `write_failed`（写缓存失败）。**只对本次播放有效**：不写 `song.icon`、不写入磁盘「下次还用这张」，切歌后按正常取值链重新取（要持久换封面请用 `musicxx.songlist.updateSong` / `musicxx.playlist.updateSong` 的 `cover`）。插件 `set` 过的这首歌本次播放内不再被问 `musicxx.media.cover.resolve`（免得应用自己的提取把刚定的图换掉），直到切歌、`clear` 或这张图本身加载失败。`icon96` 只是省一次解码的缩略图（取色与锁屏在它存在时优先用它），**当前歌曲图一般可以不给**，不给时消费方统一用整图。

### `musicxx.media.cover.resolve` 指定当前歌曲图片

主程序要决定**当前这首歌用哪张图**时派发一次。**每一次这首歌加载都会问一次**：切歌、重播、切走再切回来、换音源 / 切音质导致的重新解析、`musicxx.media.cover.set` 的 `clear` 之后、以及当前没有可用封面时的重试，各算一次。读封面的代码（播放页、通知栏、锁屏、桌面小组件、封面取色、`musicxx.media.cover`、着色器块里的封面纹理声明）只读应用保存的那一张，**不会触发这条能力**。载荷 `{sid, srcKey, name, artist, album, durationMs, audio, parsed, path, icon, icon96, cache, current, reason, force, caller}`：`audio` = 本轮音源视图（`type/src/customType/fileName/size/durationMs/quality`）；`parsed` = 实际播放用的那一份（本地缓存文件或临时直链，字段同上 + `kind`）；`path` 只有本地 / 缓存 / `content://` / asset 才有值（网络来源是空串，要直链请走 `musicxx.net`）；`icon` / `icon96` = 歌曲元数据里的封面（`song.icon` / `icon_96`），只报 `{hasCover, kind}`（`kind` = `local` / `cache` / `content` / `asset` / `network`；本地 / 缓存类要求文件存在，网络地址不探远程）；`cache` = `{exists, exists96}`，应用图片缓存里这首歌的图在不在；`current` = **现在实际显示的那张图** `{origin, by, icon, icon96}`（`origin` = `initial`（切歌时的初值：元数据封面 / 缓存 id）/ `builtin`（应用的三段取值给的）/ `plugin`（插件给的）/ `set`（插件 `set` 定的）/ `none`（已经清空）；`by` = 产出方 owner 或插件名，初值为空串；`icon` / `icon96` 只报 `{kind, type, src}`，不给直链）；`reason` = `load`（切歌 / 重播 / 切回来）/ `reparse`（换音源、切音质导致的重新解析，同一首歌的重新加载都算）/ `reload`（封面加载失败且当前没有可用图）/ `clear`（`set clear` 之后重算）；`force` = 真时内置实现跳过「缓存已存在」这条短路、重新提取；`caller` = 谁在问（空串 = 应用自己或命令行）。**回答**：`{"patch": {"cover": {"icon": {"data": "<base64>", "format": "png"}}}}`（图片写法与 `musicxx.media.cover.set` 完全一样，`icon` 必给、`icon96` 可选；**必须用 `patch` 包一层**：插件框架的 firstNonNull 只在收到 `patch` 或 `action` 时才停止遍历）；`{"action": "cancel"}` = **这次不修改当前图片**（不取图、不刷通知栏与背景色，界面保持现在显示的那张）。`cancel` 同时就是「就用现在这张」的回答：`current` 显示的是缓存图时它等于「别提取了，就用缓存」，显示的是你上次给的图时它等于「继续用它」。空回答 / 格式不对 / 单张超过 16 MiB = 这次不提供，主程序接着问内置实现（歌曲信息 → 图片缓存 → 媒体内嵌图）。**后链**（`after`）拿到 `value`（`{origin, icon, icon96, width, height}` 的只读摘要，不带图片字节），回答 `{"value": {"cover": {…}}}` 换图（可以只换 `icon96`），或 `{"action": "drop"}` 让这次没有封面。**前链**（`before`）只认 `{"patch": {"force": true}}`（要求内置实现跳过缓存、重新提取）与 `{"action": "cancel"}`（这次不修改）。**三种结果**：有 `cover` = 就用它；前链或实现链 `cancel` = 什么都不做，保持当前图；后链 `drop` 或整条链都没有实现给值（最终为 null）= **清空**（界面回到默认图，没有单独的「没有封面」标记）。**记住结果不阻止下次询问**：这条能力每次加载都会被问到，应用只记住「这一次用了哪张」，用于失败重试与 `set clear`，不会因为记过就不再问你；唯一不重问的情况是插件用 `musicxx.media.cover.set` 定了这首歌的图（本次播放内锁住）。异步派发：最多等 3 s（超时按没给处理），不阻塞起播；插件实现**不受**内置实现那 1 秒延迟影响。处理器里不要再调 `musicxx.media.cover.set`（会多刷一次封面）。常见写法：完全接管用 `impl` 直接回答 `cover`；只在应用取不到时补一张时先看 `icon.hasCover` 与 `cache.exists`，两者都为假才回答；要改写应用已有的封面（加水印、换色、统一风格）用 `after`（它只在实现链拿到值时才会跑，应用本来就没有封面时请走 `impl`）。

### `musicxx.media.kernel` 媒体内核信息

参数：

| 参数 | 类型 | 必填 | 缺省 | 说明 |
|---|---|---|---|---|
| `part` | string | 否 | `all` | 要读的段（缺省 all） |
| `refresh` | boolean | 否 | `false` | 重新探测（不用上次的结果） |

### `musicxx.feature.point.list` 功能埋点清单

参数：

| 参数 | 类型 | 必填 | 缺省 | 说明 |
|---|---|---|---|---|
| `id` | string | 否 | - | 只看一个功能埋点（缺省看全部） |
| `provided` | boolean | 否 | `false` | 只看有人提供实现的 |

### `musicxx.capability.subscribers` 能力订阅 / 实现行

参数 `id` = 能力 id（例如 `musicxx.media.spectrum.extract`），可选 `phase`（before / impl / after）。返回 `{capability, count, handlers}`，每项带 `phase`。命令面是 `capability.subscribers`（同一份实现，参数名同样是 `id`）；插件调用时用全名 `musicxx.capability.subscribers`（能力 id 以 musicxx. / plugin. 开头，命令名没有这个前缀）。

### `musicxx.host.openUrl` 打开链接

参数：

| 参数 | 类型 | 必填 | 缺省 | 说明 |
|---|---|---|---|---|
| `url` | string | 是 | - | 交给系统打开的地址（协议不限） |

### `musicxx.host.clipboard` 写剪贴板

参数：

| 参数 | 类型 | 必填 | 缺省 | 说明 |
|---|---|---|---|---|
| `text` | string | 是 | - | 要写入剪贴板的文本 |
