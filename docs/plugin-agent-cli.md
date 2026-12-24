# 用命令行 / MCP 控制插件（开发期快捷通道）

> 这篇讲**不用点管理页**怎么把插件装上去、刷新、看日志、卸下来：一条命令（或一次 MCP 工具
> 调用）就是一次操作。命令由正在运行的主程序提供，`musicxx-cli` 只是它的客户端 —— 所以这里
> 做的事和管理页做的是同一批实现、同一份状态（装完在管理页也看得到）。
>
> 第一次写插件先看 [plugin-guide.md](plugin-guide.md)；接口本身（做什么 / 参数 / 返回 / 用法）看
> [plugin-api.md](plugin-api.md)，语言写法看 [plugin-js-api.md](plugin-js-api.md) /
> [plugin-native-api.md](plugin-native-api.md)；播放页背景看 [plugin-shader-bundle.md](plugin-shader-bundle.md)。
>
> **musicxx 对外暴露的全部接口**（MCP 工具全表、命令行命令全表、本机 HTTP 与 WebSocket 路由、
> 权限边界）在 [musicxx-interfaces.md](musicxx-interfaces.md) —— 这篇讲的是"怎么用这些接口管插件"。

> **术语约定**：本文档中的**主程序**指的就是 **musicxx**（Flutter/Dart 业务层）；外置插件的 C++ 框架层称为**插件框架**；插件目前分为**动态库插件**与**JS插件**。


## 1. 什么时候用它

| 场景 | 为什么合适 |
|---|---|
| AI agent 写完一个插件 | 打包 → 安装 → 启用 → 看日志 → 改完重载，全程不用人工点界面 |
| 反复调效果（尤其是插件页面与播放页背景） | 改完文件一条 `plugin reload` 就重新执行脚本；背景还能直接切到插件样式看效果 |
| 排障 | `plugin list` 看框架与每个插件的状态，`plugin logs` 看最近的事件与错误；日志不够细时先 `plugin debug on` 再复现 |
| 收尾清理 | 跑完试验 `plugin uninstall` 卸掉，或 `--keep-data` 只删代码、留下配置数据 |
| 用户那边开不了命令行（远程协助、iOS / Android） | 让用户把链接粘进 设置 → 界面 →「调用快捷链接」，用链接替他执行操作（§5.8） |

## 2. 先决条件

| 条件 | 说明 |
|---|---|
| 桌面端 | `musicxx-cli` 这个可执行文件是桌面构建的一部分；但**命令入口 `/cli` 现在所有平台都有**（手机与桌面同一份命令表），手机可以通过另一台设备的 `lan.cli` 或 MCP 被调用 |
| 有 `musicxx-cli` | 正常构建/安装应用时会与主程序**编译到同一目录**（Windows `musicxx-cli.exe`；Linux / macOS `musicxx-cli`，macOS 在 `Musicxx.app/Contents/MacOS/`）。找不到时看应用里「设置 → 共享与控制 → 命令行接口（CLI）」，那里也写着当前路径 |
| 与主程序同一台机器 | 本机回环直接可用（不需要额外配置）；跨机器使用要开「共享与控制 → 允许远程控制本机」 |
| 主程序在运行 | 没在运行时命令以退出码 2 结束；加 `--start` 可以先启动再执行，`musicxx-cli start` 启动并等它就绪 |
| 『拟声++』已开启 | **安装 / 重载 / 重启**要求插件框架正在运行（见 `plugin list` 的 `hostStarted`）；`list` / `enable` / `disable` / `uninstall` / `logs` 没有插件框架也能调用 —— 但**未开启『拟声++』时主程序不会加载插件记录**，它们看到的是"没有插件" |

自检：`musicxx-cli doctor`（接入点文件、连接结果、命令数、插件框架版本、主程序路径），
`musicxx-cli ping`（只看存活与就绪）。

`musicxx --cli …` 与 `musicxx-cli …` 是同一条命令（Windows / Linux / macOS）：主程序的原生入口看到第一个参数是
`--cli` 就把剩下的参数交给同目录的 `musicxx-cli`，输出与退出码一样，不会出现界面。
应用已在跑时两种写法没有区别；脚本里若不确定 PATH 里有没有 `musicxx-cli`，可以用 `musicxx --cli`。

`musicxx-cli version` / `list` / `ping` / `doctor` 都会打印本机插件框架的版本与仓库地址
（`外置插件框架 2026.1031.1（2026-10-31 · commit 8314706）  仓库 https://github.com/coolight7/musicxx_extern_plugin`）——
报问题或确认插件该对着哪一版接口写时，把这个版本号一起给出。

## 3. 30 秒上手

```bash
musicxx-cli plugin list                                      # 装了哪些插件、框架在不在跑
musicxx-cli plugin install "D:/out/my_plugin-2026_1010_1.zip"             # 安装（新插件默认启用，路径必须绝对路径）
musicxx-cli plugin install --url https://example.com/my_plugin.zip      # 没有本机包时按链接装
musicxx-cli plugin logs my_plugin --limit 50                 # 最近的插件日志（新的在前）
musicxx-cli plugin reload my_plugin                          # 改完文件重新加载（JS脚本会重新执行）
musicxx-cli plugin uninstall my_plugin                       # 卸载（--keep-data 保留插件私有数据）
musicxx-cli plugin debug on                                  # 打开插件调试模式（多记细节日志，重启后恢复关闭）
```

给脚本 / agent 加 `--json`：stdout 只有那份 JSON（`{ok, cmd, data|error}`，缩进多行），文本提示与
进度都在 stderr。单条命令的帮助用 `musicxx-cli help plugin`（任何命令都行）。

## 4. 命令一览

主命令是 `plugin`，子命令如下（`musicxx-cli help plugin` 会打印同一份用法）：

| 命令 | 作用 | 需要框架在跑 |
|---|---|---|
| `plugin list` | 框架状态 + 插件清单（启用/加载、声明的权限、目录、失败原因）+ 插件框架自己的版本（版本号 / 提交 / GitHub 仓库地址） | 否 |
| `plugin install <zip路径> [--disable]` | 按压缩包安装（同名 = 覆盖安装，失败回滚）；新插件装完**默认启用**，`--disable` 才保持停用 | **是** |
| `plugin install --url <链接> [--sha256 <校验>] [--disable]` | 按链接安装：先下到临时目录再装，装完（无论成败）删临时包；`--sha256` 给了就比对 | **是** |
| `plugin enable <插件id>` / `plugin disable <插件id>` | 启用 / 禁用 | 否（不在跑时只记录状态，下次启动生效） |
| `plugin reload [插件id]` | 给 id 只重载这一个；不给 id = 重扫插件目录 + 重载全部启用中的 | **是** |
| `plugin restart` | 重启插件框架（插件文件与安装记录都保留） | **是**（重启后仍未运行会失败，原因在错误里） |
| `plugin safe-mode [on\|off]` | 安全模式开关（不给参数 = 只看现状）；`off` 同时清掉“自动安全模式”标记 | 否（关安全模式后框架按当前配置重新启动） |
| `plugin framework [on\|off]` | 插件框架总开关（不给参数 = 只看现状）；停用不卸载插件 | 否（开启时按当前配置启动） |
| `plugin uninstall <插件id> [--keep-data]` | 卸载：停实例 → 删插件目录 → 清记录；`--keep-data` 保留插件私有数据 | 否 |
| `plugin logs [插件id] [--limit N] [--offset N] [--level N] [--keyword 子串]` | 最近日志（新的在前，1~500 条，默认 50；`--offset` 翻页，`--level` 最低级别：500 debug / 800 info / 900 warning / 1000 severe） | 否 |
| `plugin clear-logs` | 清空日志缓冲（不影响插件行为） | 否 |
| `plugin debug` | 读取调试模式开关（是否打开、框架在不在跑、框架当前日志级别） | 否 |
| `plugin debug on` / `plugin debug off` | 打开 / 关闭调试模式：框架与插件的 `debug` 级日志开始（或停止）上报，宿主日志门槛跟着变；框架没在跑时只记开关，回 `applied:false`，下次启动生效 | **是**（要立刻生效） |

几个别名：`plugin remove` = `uninstall`，`plugin log` = `logs`，`plugin clearlogs` = `clear-logs`。

调试模式默认关闭，**每次启动都要重新打开**（不写进配置，也不会被插件读到）。打开后：
`plugin logs --level 500` 能看到插件自己 `host.log(1, …)` 的细节日志（`--level 800` 从 info 起；
关着时这些日志被直接丢掉，
不写文件、不推事件）；主程序的 `info.log` 多出插件能力调用、内容生成一类的过程记录。
查完记得 `plugin debug off`，否则日志会一直变多。

「需要框架在跑 = 否」的命令在插件框架没起来时也能用；但**未开启『拟声++』时主程序不会加载插件记录**
（`plugin list` 显示 0 个，按 id 启停/卸载会报「插件未安装」），先开启『拟声++』再操作。

每条子命令背后是一条**服务端命令**，可以用 `musicxx-cli call <命令 id>` 直调（`musicxx-cli list`
能列出全部命令与参数）：

| CLI | 服务端命令 id |
|---|---|
| `plugin list` | `musicxx.plugins.list` |
| `plugin install` | `musicxx.plugins.install` |
| `plugin enable/disable` | `musicxx.plugins.setEnabled` |
| `plugin reload` | `musicxx.plugins.reload` |
| `plugin restart` | `musicxx.plugins.restart` |
| `plugin safe-mode` | `musicxx.plugins.list` |
| `plugin safe-mode on` / `off` | `musicxx.plugins.setSafeMode` |
| `plugin framework` | `musicxx.plugins.list` |
| `plugin framework on` / `off` | `musicxx.plugins.setFrameworkEnabled` |
| `plugin uninstall` | `musicxx.plugins.uninstall` |
| `plugin logs` | `musicxx.log.plugin` |
| `plugin clear-logs` | `musicxx.log.plugin.clear` |
| `plugin debug` | `musicxx.plugins.debug` |
| `plugin debug on` / `off` | `musicxx.plugins.setDebug` |

> 另有一条 `musicxx-cli open "<musicxx://…>"`：按**链接形态**请求主程序（与手机点开链接、
> 启动参数 `--uri` 是同一条解析路径）。它不转发命令，用来验证链接写法（例如
> `musicxx-cli open "musicxx://play/?url=…"`）。
>
> 链接里**也能**调插件管理命令，但会**先弹窗问用户**：`musicxx.plugins.*`、`musicxx.net.file.*`
> 这类命令在声明里带 `consent`（装插件等于执行任意代码，`file.*` 能写任意路径或把本机文件开放出去），从 applink 或应用内粘贴
> 的链接进来时先列出命令与关键参数，用户点「允许」才执行，关掉窗口算拒绝。本机通道
> （`musicxx-cli` / MCP / `/cli`）不问。写远程协助链接时把“装的是什么”说清楚，别只说“点一下就好”。

插件之外的两条排障命令（同样可以用 `call` 直调）：

| CLI | 服务端命令 id | 作用 |
|---|---|---|
| `logs [error\|info] [--limit N] [--offset N] [--level 级别] [--keyword 子串] [--exclude 子串]` | `musicxx.log.app` | musicxx 自己的日志（`error.log` / `info.log`，新的在前，最多 500 条，`--offset` 翻页） |
| `musicxx-cli call musicxx.capability.list [--args '{"provided":true}']` | `musicxx.capability.list` | 功能埋点清单：应用留出了哪些扩展点、现在谁在提供（外置插件 / 内置插件 / 应用自身）、谁把它关掉了、**能不能被调用（`callable`）、怎么调（`callDoc`）**、被调过几次（`callStat`）；`broadcasts` 是主程序自己注册的广播订阅（只收通知，不参与实现，插件不能注册） |
| `musicxx-cli capability.call <功能埋点 id> --args JSON [--refresh]` | `musicxx.capability.call` | **调一个功能埋点并拿到结果**（应用留出的频谱提取 / 副歌分析 / 封面取色，或插件自己声明的点），见 §5.7 |
| `musicxx-cli capability.subscribers <能力id> [--phase before\|impl\|after]` | `musicxx.capability.subscribers` | 这条能力现在谁在实现、在哪个阶段、排第几（每项带 `phase`）；插件里用能力 `musicxx.capability.subscribers` |

## 5. 常用做法

### 5.1 安装（打包 → 装 → 启用）

```bash
# 1) 打包：压缩包顶层就是插件目录的内容（plugin.yaml 在根）；包名 = <插件id>-<清单 version 里的 . 换成 _>.zip
pwsh -NoProfile -File tools/pack_plugin.ps1 -PluginDir D:/work/my_plugin

# 2) 安装：新插件装完默认启用，不用再加参数；只有想装成停用状态时才加 --disable
musicxx-cli plugin install "D:/work/my_plugin-2026_1010_1.zip"
```

- **路径必须是绝对路径**：agent/命令行的工作目录与应用不同，相对路径会被直接拒绝；
- **非交互**：不弹文件选择器、也不弹确认框。清单声明的权限、选中的平台分支、装到哪个目录
  都在结果里（`--json` 时是 `data` 的字段），调用方自己展示；
- 已存在同名插件时是**覆盖安装**：先备份旧目录，写入失败会回滚；结果里 `isUpgrade: true`；
- 装失败的常见原因（原因文本直接给在输出里）：
  - 「插件框架未启动，无法安装插件」——『拟声++』没开、处于安全模式或插件框架库不可用；
  - 「安装包路径必须是绝对路径…」；
  - 压缩包不合格（没有 `plugin.yaml`、条目过多/过大、含非法路径或符号链接）；
  - 清单 `platforms` / `arch` 与当前系统不符（文案形如「当前平台不在清单声明内
    (当前 windows，清单声明: linux)」），或多目标包缺当前平台/架构的分支、库文件缺失。

### 5.2 改完代码怎么刷新

| 改了什么 | 怎么做 |
|---|---|
| JS插件 / 页面 / 随插件分发的文件 | 直接改插件目录里的文件，然后 `plugin reload <插件id>`（脚本会重新执行） |
| 动态库插件 | 重新构建 → 把新的库文件（与清单）覆盖进插件目录 → `plugin reload <插件id>` |
| 已打好的 .zip | 再 `plugin install` 一次（覆盖安装），或解开覆盖目录后重载 |
| 只有启动时才读取的框架设置 | `plugin restart`（插件与安装记录都保留） |

- **插件目录在哪**：`plugin list` 里每个插件的 `path` 字段就是它 —— 装完的插件就在这个目录里，
  改文件直接改这里，不用重新打包；
- 重载会**重新执行脚本顶层**，注册要写成幂等的（见 [plugin-js-api.md](plugin-js-api.md) §2）；
- 禁用中的插件不会被重载（`plugin reload <id>` 会明确告诉你"已被禁用，先启用"）；
- 重载只重读代码与清单，**不会动插件的私有数据**（`config.json` 与存储）。

### 5.3 看状态与日志

```bash
musicxx-cli plugin list                # 给人看：框架状态 + 逐条插件（启用/加载、形态、版本、权限、目录，错了带原因）
musicxx-cli plugin list --json         # 给 agent：data 里是完整状态，字段见下
musicxx-cli plugin logs --limit 20     # 全部插件的最近日志
musicxx-cli plugin logs my_plugin      # 只看一个插件
musicxx-cli plugin logs --level 1000 --keyword 失败   # 只看错误级别（1000 = severe）
musicxx-cli plugin logs --offset 50    # 翻到更早的一页（新的在前，--offset 从最新往回跳过）
musicxx-cli logs --level severe --limit 20            # musicxx 自己的日志（error.log / info.log）
musicxx-cli logs error --keyword 插件 --offset 20      # 只看 error.log，接着翻下一页
```

`plugin list` 的 `data` 里（重载 / 重启 / 启停 / 卸载的结果里也是同一份字段；安装结果里它在
`data.status` 下）：

| 字段 | 含义 |
|---|---|
| `hostStarted` | 插件框架是否在运行 |
| `supportPlus` / `enabled` / `frameworkEnabled` / `safeMode` / `autoSafeMode` / `lastError` | 『拟声++』开关、框架生效（含平台与安全模式）、用户总开关、安全模式、自动安全模式、最近一次失败 |
| `safeModeLimit` / `unfinishedStarts` / `startFinished` / `safeModeUpdatedAt` | 启动自检：连续未完成几次、阈值（达到即自动进入安全模式）、上次启动是否走到收尾、记录时间 |
| `platform` | `current`（平台名）、`hostSupported`、`libraryFound`、`libraryPath`（加载到的库路径）、`nativeLimitNote`（系统的加载限制说明） |
| `framework` | 框架版本 / 提交 / 日期 / 仓库与提交地址，以及 `libraryVersion` / `libraryMatches`（加载到的库是否本次构建产物） |
| `debugObserve` / `enabledCapabilityGroups` | “回传观测事件”开关与按域关闭能力调用的白名单（排障用） |
| `pluginDir` / `pluginDataDir` / `builtinPluginDir` | 用户插件目录 / 插件数据目录 / 随包插件目录 |
| `pluginCount` / `loadedCount` | 已登记插件数 / 已加载数 |
| `plugins[]` | 每个插件：`id`、`version`、`kind`、`enabled`、`loaded`、`supported`、`reason`（不可用原因）、`target`（动态库插件选中的分支）、`path`（插件目录）、`permissions`（声明的权限）、`error`（最近一次失败原因） |

- 日志是**内存里的环形缓冲**（最多 500 条，新的在前，不写入磁盘、重启主程序就没了）：框架事件、
  插件日志（`console.*` / `musicxx.host.log`）与错误都在里面，和管理页「调试」页签看的是同一份；
  结果里 `total` 是**过滤后**的条数、`hasMore` 说明还有没有更早的（翻页用 `--offset`）；
- **加载失败不会让安装失败**：安装结果只说明"文件装好了"；是否真的跑起来要看该插件的
  `loaded` 与 `error`，再去 `plugin logs <id>` 看明细；
- 应用自己的日志（`error.log` / `info.log`）用 `musicxx-cli logs` 看：从文件尾往前读（不整个读进
  内存），结果里带 `fileSize`、`parseErrors`（跳过的坏行数）与 `flushedHint`（最后几行可能还在写入
  缓冲里，稍后再读就能看到）。

### 5.4 停用与卸载

```bash
musicxx-cli plugin disable my_plugin            # 不加载了，文件与记录都还在
musicxx-cli plugin enable my_plugin             # 再启用（框架在跑时立刻加载）
musicxx-cli plugin uninstall my_plugin          # 删插件目录 + 清记录（私有数据一起删）
musicxx-cli plugin uninstall my_plugin --keep-data   # 保留 config.json 与存储，方便重装后继续用
```

### 5.5 让播放页用上插件背景（ui-slot）

插件注册的 `playing.background` 样式**默认不生效**，要显式选中（与设置页「播放页面背景」同一份状态）：

```bash
musicxx-cli ui-slot list                          # 谁能画：内置样式 + 各插件样式（含可用性）
musicxx-cli ui-slot current                       # 现在是谁在画
musicxx-cli ui-slot set plugin.my_plugin.bg    # 切到插件样式
musicxx-cli ui-slot set musicxx.auto           # 切回内置样式
```

选中的样式失效时（bundle 预检不过、运行期渲染失败、插件被停用/卸载、关闭『拟声++』）会自动
回退内置样式；细节见 [plugin-shader-bundle.md](plugin-shader-bundle.md) §10。

播放页歌曲图 / 音频动效用同一个命令，带 `--slot player.icon` / `--slot player.visualizer`：内置项 id
都是 `musicxx.<名字>`（歌曲图是 `musicxx.circle` / `musicxx.square` / `musicxx.adaptive`，动效是
`musicxx.none` / `musicxx.waveRect` …）；`musicxx.previous` = 交还控制权（恢复 `musicxx.default`
重置掉的值，没有记录时不动），`musicxx.default` = 重置成该设置项的默认值：

```bash
musicxx-cli ui-slot list --slot player.icon
musicxx-cli ui-slot set musicxx.square --slot player.icon
musicxx-cli ui-slot set musicxx.previous --slot player.icon
```

### 5.6 其它顺手命令

| 命令 | 插件开发时用来 |
|---|---|
| `musicxx-cli status` / `play` / `pause` / `next` | 快速把播放状态摆到你要的位置（触发能力、看背景效果） |
| `musicxx-cli watch --events song,playerState` | 看应用事件有没有按预期发生（能力见 [plugin-capabilities.md](plugin-capabilities.md)，广播频道见 [plugin-broadcasts.md](plugin-broadcasts.md)） |
| `musicxx-cli toast <文本>` | 在应用界面上弹一条提示（对照插件的 `musicxx.ui.toast`） |
| `musicxx-cli broadcast list` / `broadcast read <频道id>` | 看广播频道的当前值与订阅数（与插件的 `read` 对照） |
| `musicxx-cli capability call musicxx.media.spectrum.extract --args '{"path":"D:/a.mp3"}'` | 单独取一份频谱/副歌数据，与插件里的读数对照（[plugin-shader-bundle.md](plugin-shader-bundle.md) §10） |
| `musicxx-cli kernel` | 看应用内嵌的 mpv / ffmpeg 版本、**能直接写进 `af` / `vf` 的过滤器**、解码器与认得的音视频后缀（与插件能力 `musicxx.media.kernel` 同一份数据；这份 ffmpeg 是裁剪构建，写音效前先确认名字在不在） |
| `musicxx-cli call musicxx.player.mpv.get --args '{"name":"audio-out-params"}'` | 直接读一条 mpv 属性（应用没包装的值：`audio-out-params` / `audio-delay` / `track-list/0/codec` …） |
| `musicxx-cli call musicxx.player.mpv.set --args '{"name":"audio-delay","value":"-0.05"}'` | 直接写一条 mpv 属性 |
| `musicxx-cli call musicxx.player.mpv.command --args '{"args":["frame-step"]}'` | 执行一条 mpv 命令（参数数组；写成一整行文本不支持） |
| `musicxx-cli call musicxx.player.mpv.filter --args '{"action":"set","name":"wide","value":"stereotools=mlev=1:slev=1.8"}'` | 加一条音频滤镜槽位（`list` / `remove` 同一个命令） |

> 这四行是**高危**接口：属性与命令原样交给 mpv，不设白名单、不做检查。写错的后果由调用方自己承担
> （轻则没声音，重则崩溃 / 写任意文件 / 执行本机程序）。属性观察不在命令里：用插件里的
> `musicxx.broadcast.subscribe("musicxx.player.mpv.<属性名>", …)`，详见
> [musicxx-interfaces.md](musicxx-interfaces.md) §4.8。

### 5.7 取一次应用的功能结果（`capability.call`）

`capability call` 调的是**能力**：应用留出的（频谱提取 / 副歌分析 / 封面取色），或插件自己声明的
（`plugin.<插件id>.<名字>`）。只有这一条通道 —— 没有单独的"导出"命令，
文本结论也走同一条能力。

```bash
# 取一张指定图片的颜色（三种来源三选一：path / url / data；都不给 = 当前歌曲的封面）
musicxx-cli capability call musicxx.media.palette.analyse --args '{"path":"D:/covers/a.jpg"}'

# 分析一首歌的副歌区段（结果很小，适合直接看）
musicxx-cli capability call musicxx.media.chorus.analyse --args '{"path":"D:/a.flac"}'

# 整曲频谱（base64，4 分钟约 820 KB）：重定向到文件，别直接打屏
musicxx-cli capability call musicxx.media.spectrum.extract --args '{"path":"D:/a.flac"}' --json > spectrum.json

# 调插件自己声明的功能埋点（参数与结果格式看它声明的 args / result）
musicxx-cli capability call plugin.my_plugin.beat --args '{"path":"D:/a.flac"}'
```

- **参数与结果格式**一律看 `capability list` 的 `callDoc`（每条能力一段），不要凭猜；
- 结果格式：`{ok, id, value, by, identity, fromCache, ms}`。`by` 是这次是谁给的
  （`extern:<插件id>` / `builtin:<插件key>:<实现>` / `core:<域>:<实现>`），
  `identity` 是资源身份（音源 md5 / 文件路径），调用方可以据此自己缓存；
- 失败：`{ok:false, error, message}`，`error` 取 `not_callable`（这条能力没对外开放调用）/
  `invalid_argument`（参数不对）/ `not_allowed`（声明里没有 `plugin` 块）/ `no_impl`（现在没有实现）/
  `canceled`（被前链或实现拦下）/ `dropped`（后链把结果丢了）/
  `busy`（同一条能力 + 同一调用方的上一次还没结束）/ `failed`；
- **调用零副作用**：只读值仓、不写值仓、不改应用状态 —— 调一次封面取色**不会**换掉用户看到的
  背景色（要改观感请用能力 `musicxx.media.palette.set`）；
- 默认超时 60 秒，频谱要解码整曲、慢的话用 `--timeout` 加长；`--refresh` 跳过值仓重新算一遍；
- 结果不进值仓、不写入磁盘：要长期留着就自己重定向到文件。

### 5.8 用户那边开不了命令行：让他粘贴链接（远程协助）

命令行只对本机开放，MCP 要连端口，iOS / Android 上的普通用户更是两样都没有。这时候让用户自己
执行一条链接就行：**设置 → 界面 →「调用快捷链接」→ 粘贴链接 → 确定**。它和系统点开 applink 走
同一份解析与执行（`MusicxxEntries_c.handleUri`，通道记成 `manual`），所以
[musicxx-interfaces.md](musicxx-interfaces.md) §1.1 的链接写法全都认。

```text
# 你要发出去的是一条链接，不是命令：
# 装插件（插件包要先到用户机器上，path 是那台机器上的绝对路径，args 必须 UrlEncode）
musicxx://call/?cmd=musicxx.plugins.install&args=%7B%22path%22%3A%22C%3A%2FUsers%2Fme%2Fmy_plugin.zip%22%2C%22enable%22%3Atrue%7D
# 启用 / 停用
musicxx://call/?cmd=musicxx.plugins.setEnabled&args=%7B%22id%22%3A%22my_plugin%22%2C%22enabled%22%3Atrue%7D
# 改完 JS 脚本重新加载
musicxx://call/?cmd=musicxx.plugins.reload&args=%7B%22id%22%3A%22my_plugin%22%7D
# 插件把应用搞崩了：开安全模式（本次启动不加载插件，下次启动也是开）
musicxx://call/?cmd=musicxx.plugins.setSafeMode&args=%7B%22enabled%22%3Atrue%7D
# 恢复：关安全模式（同时清掉“自动安全模式”标记）
musicxx://call/?cmd=musicxx.plugins.setSafeMode&args=%7B%22enabled%22%3Afalse%7D
# 停 / 开整个插件框架（插件文件与安装记录保留）
musicxx://call/?cmd=musicxx.plugins.setFrameworkEnabled&args=%7B%22enabled%22%3Afalse%7D
# 跳搜索页 / 播放
musicxx://search/?keyword=%E6%99%B4%E5%A4%A9
musicxx://play/?search=%E6%99%B4%E5%A4%A9
```

- **`args` 用 `Uri.encodeComponent` 生成**：手写容易漏引号与空格，漏了在用户那侧会直接报
  “参数 args 不是合法 JSON”；
- **管理类链接（`musicxx.plugins.*`）在用户那边会再弹一次确认**（列出命令与 `path` / `pid`），点「允许」
  才执行，关掉算拒绝 —— 所以要把“装的是什么、为什么要装”讲清楚，别只说“点一下就好”；
- **只有界面提示，没有返回值**：成功是「已执行：<入口 id>」，失败是原因。要结构化结果还是得用
  命令行 / MCP；失败时应用会往日志里写一行 `Failed to run shortcut link`（`musicxx.log.app` 读得到，带链接与服务端给的原因），
  用户复述不清楚时看那一行；
- **链接里引用的文件必须在用户机器上**：跨机器时先让用户下载插件包（或你托管一个直链，
  让他下载后按绝对路径安装）；
- 用户拒绝或关掉确认框时什么都不会发生，不会留下装了一半的状态；
- 这条通道是给“用户自己动手”的那一侧用的：粘贴就是执行，所以告诉用户只粘你发的链接，
  而你也不要把别人的链接转发给他。

## 6. 给 agent 与脚本的约定

- **`--json`**：stdout 只放那份 JSON（缩进多行；格式 `{ok, cmd, data}` 或 `{ok:false, error}`），
  人类可读的提示与诊断信息一律走 stderr —— 解析 stdout 不会被污染；
- **退出码**：`0` 成功 / `1` 参数错误（CLI 自己发现的）/ `2` 应用没在运行 / `3` 等响应超时 /
  `4` 命令执行失败（原因在 stderr）/ `5` 协议不匹配（CLI 与主程序版本差太多）；
- 命令名是**自描述**的：`musicxx-cli list --json` 里有全部命令与参数，不要硬编码参数表；
- **这几条命令不在插件的能力表里**：声明里只有 `cli` 块（没有 `plugin` 块），插件里
  `musicxx.capability.call("musicxx.plugins.install", …)` 会得到 `not_allowed`。装插件 = 执行任意代码，
  这条通道只留给本机命令行与 MCP（主程序有意如此，不是遗漏）。

## 7. MCP（给只会 stdio 的 AI 客户端）

`musicxx-cli mcp` 把主程序 `/mcp` 的 MCP 工具桥到 **stdio**：客户端不用知道端口、接入点文件或
命令面，配一条命令就能用。

```bash
# Claude Code
claude mcp add musicxx -- "<安装目录>/musicxx-cli" mcp
```

```jsonc
// Claude Desktop / Cursor（Windows 路径里的反斜杠要写两次）
{
  "mcpServers": {
    "musicxx": {
      "command": "D:\\Program Files\\Musicxx\\musicxx-cli.exe",
      "args": ["mcp"]
    }
  }
}
```

插件与排障相关的 15 个工具（名字、参数、说明对外就是契约）：

| MCP 工具 | 参数 | 等价命令 |
|---|---|---|
| `ListPlugins` | 无 | `plugin list` / `musicxx.plugins.list` |
| `InstallPlugin` | `path?`（绝对路径）**或** `url?`（链接）、`enable?`、`sha256?` | `plugin install` / `musicxx.plugins.install` |
| `SetPluginEnabled` | `id`、`enabled` | `plugin enable` / `disable` / `musicxx.plugins.setEnabled` |
| `ReloadPlugins` | `id?` | `plugin reload` / `musicxx.plugins.reload` |
| `RestartPluginHost` | 无 | `plugin restart` / `musicxx.plugins.restart` |
| `SetPluginSafeMode` | `enabled` | `plugin safe-mode on` / `off` / `musicxx.plugins.setSafeMode` |
| `SetPluginFrameworkEnabled` | `enabled` | `plugin framework on` / `off` / `musicxx.plugins.setFrameworkEnabled` |
| `UninstallPlugin` | `id`、`keepData?` | `plugin uninstall` / `musicxx.plugins.uninstall` |
| `GetPluginLogs` | `id?`、`limit?`（1~500，默认 50）、`offset?`、`level?`、`keyword?` | `plugin logs` / `musicxx.log.plugin` |
| `ClearPluginLogs` | 无 | `plugin clear-logs` / `musicxx.log.plugin.clear` |
| `GetPluginDebug` | 无 | `plugin debug` / `musicxx.plugins.debug` |
| `SetPluginDebug` | `enabled` | `plugin debug on` / `off` / `musicxx.plugins.setDebug` |
| `GetAppLogs` | `file?`（error / info / both）、`limit?`（1~500，默认 50）、`offset?`、`level?`、`keyword?`、`exclude?` | `logs` / `musicxx.log.app` |
| `ListCapabilities` | `id?`、`provided?` | `capability list` / `musicxx.capability.list` |
| `CallCapability` | `id`、`args?`、`refresh?` | `capability call` / `musicxx.capability.call` |

- 工具结果里都带一份**现在的插件清单**（装了什么、启用/加载状态、失败原因），一次调用就能确认
  结果，不用再问一次；
- `CallCapability` 的文本形态里**超大字符串字段会被压成摘要**
  （超过 4 KB 的字符串给 `{"omitted":true,"bytes":N,"head":"<前 256 个字符>"}`）：
  频谱一次 820 KB base64，整块塞进模型上下文既没用又挤掉别的东西 —— 只要可读的频谱文本请用
  `GetAudioSpectrum`（同一条能力，输出排成文本表）；
- 拟声没在运行时桥**不会退出**：请求返回可读的 JSON-RPC 错误（`-32000`），默认会自动启动主程序
  （`--no-start` 关掉），应用起来后下一次调用自动可用；
- stdout 只放协议消息，日志都在 stderr；排查用 `musicxx-cli mcp --verbose`。

## 8. 一个完整的开发循环

```bash
# 0) 确认连得上（第一次用可以顺手启动应用）
musicxx-cli doctor

# 1) 打包（JS 与动态库插件同一套；顶层就是插件目录内容；包名带清单 version，例 my_plugin-2026_1010_1.zip）
pwsh -NoProfile -File tools/pack_plugin.ps1 -PluginDir D:/work/my_plugin

# 2) 安装（新插件默认启用，不用再加参数）
musicxx-cli plugin install "D:/work/my_plugin-2026_1010_1.zip"

# 3) 确认真的跑起来了，有问题就看日志
musicxx-cli plugin list
musicxx-cli plugin logs my_plugin --limit 50
musicxx-cli plugin debug on                  # 日志不够细时打开调试模式，再复现一次

# 4) 改完代码刷新（JS：直接改插件目录里的文件；动态库：重新构建后覆盖进插件目录）
musicxx-cli plugin reload my_plugin

# 5) 背景类插件：切上去看效果
musicxx-cli ui-slot set plugin.my_plugin.bg

# 6) 收尾
musicxx-cli plugin uninstall my_plugin
```

## 9. 边界与注意

- **装插件等于执行任意代码**：动态库插件与主程序同进程运行；命令行安装不做权限校验、也不弹
  确认框（声明只在结果里列出）。只装可信来源；agent 应当把声明的权限先展示给用户再装。
- **卸载默认不可逆**：`plugin uninstall` 会删掉插件目录，默认连私有数据（`config.json` 与存储）
  一起删；要留就加 `--keep-data`。
- **需要框架在跑的三条**：`install` / `reload` / `restart`；其余命令在插件框架没起来时也能用
  （启用/禁用只记录状态，下次启动生效），但未开启『拟声++』时应用不加载插件记录 —— 先开启再操作。
- **`musicxx-cli` 可执行文件只随桌面构建**：Android / iOS 上用管理页（或让另一台设备用
  `lan.cli` 转发命令）。注意**服务端的 `/cli` 在所有平台都开**（手机与桌面同一份命令表），
  所以手机上没命令行只意味着“没有本机客户端”，不意味着“没有命令面”。
  Android 的动态链接器命名空间限制与 iOS 的签名校验（都只允许从应用包内加载动态库）与这里无关，
  见 [plugin-native-api.md](plugin-native-api.md) §11 / §13。
- **日志有上限**：最近 500 条、只在内存里（`musicxx-cli logs` 读的是应用自己写入磁盘的 `error.log` /
  `info.log`，那份由应用自己按大小裁剪）；要长期保留就自己写入磁盘。
- **一次只让一个 agent 装/卸同一个插件**：两台同时在装会出现"文件是这次、记录是那次"的竞争。
- **以运行状态为准**：安装/启用命令成功 ≠ 插件跑起来了，最终看 `plugin list` 的 `loaded` 与
  该插件的 `error`，以及 `plugin logs`。

## 10. 排查

| 现象 | 原因 / 处理 |
|---|---|
| 退出码 2（"拟声未在运行"） | 加 `--start`，或先 `musicxx-cli start`；用 `musicxx-cli doctor` 看接入点文件与连接 |
| 安装失败「插件框架未启动，无法安装插件」 | 未开启『拟声++』、处于安全模式，或插件框架库不可用 —— 看 `plugin list` 的 `hostStarted` / `supportPlus` / `safeMode` / `lastError` |
| 安装失败提到"必须绝对路径" | 把路径写成绝对路径（例如 `D:/out/my_plugin.zip`）；相对路径会被直接拒绝 |
| 安装失败提到「当前平台不在清单声明内」/「库文件缺失」 | 清单 `platforms` / `arch` / `entry` 写错，或多目标包少了当前平台/架构的分支（[plugin-native-api.md](plugin-native-api.md) §1.3） |
| 装了但没在跑 | 新插件装完是启用的：`plugin list` 看 `loaded` / `error`；装的时候带了 `--disable` 的，用 `plugin enable <id>` 打开 |
| `loaded: false` 且 `error` 有内容 | 加载失败（脚本顶层报错、缺入口符号、依赖缺失…），`plugin logs <id>` 看明细 |
| 改了文件没变化 | 没重载、重载失败，或插件处于禁用；`plugin reload <id>` 后看结果里的 `failed` |
| 主程序界面卡住 / 某次调用一直不返回 | 插件占住了执行线程或 JS 线程：看主程序日志目录下 `host_call.log` 的最后一行（[plugin-guide.md](plugin-guide.md) §5.2） |
| 找不到 `musicxx-cli` | 看应用里「设置 → 共享与控制 → 命令行接口（CLI）」，那里写着 CLI 文件路径与可复制的命令 |

---

相关文档：[plugin-guide.md](plugin-guide.md)（总入口）、[plugin-api.md](plugin-api.md)（共用接口手册）、
[musicxx-interfaces.md](musicxx-interfaces.md)（musicxx 对外接口全表：MCP 工具 / 命令 / 本机 HTTP）、
[plugin-capabilities.md](plugin-capabilities.md)（能力总表）、
[plugin-js-api.md](plugin-js-api.md) / [plugin-native-api.md](plugin-native-api.md)（语言写法）、
[plugin-ui.md](plugin-ui.md)（界面）、[plugin-shader-bundle.md](plugin-shader-bundle.md)（背景渲染）。
