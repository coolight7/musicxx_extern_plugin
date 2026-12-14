# example_ftp_source —— FTP 音源示例插件

一个**完整可用**的插件音源示例：用户填 FTP 账号 → 在歌单的「添加歌曲」里浏览目录、多选 → 播放时
由插件把 FTP 文件转成本机 HTTP 地址交给播放器。

它把"插件提供一个自己的音源"需要的每一步都写了一遍，可以直接照抄：

| 能力 | 在这个插件里 |
|---|---|
| 声明自己的音源类型 | `musicxx.source.define`（`plugin.example_ftp_source.audio`） |
| 账号 / 配置存哪 | `musicxx.storage`（插件私有 KV，键 `account`） |
| 主页入口 + 配置页 | UI 项 `home.entry` + 能力 `accounts` 返回声明式视图 |
| 歌单「添加歌曲」里的入口 | `musicxx.source.browse` 声明（每个分类一行，界面由主程序画） |
| 挑歌弹窗的数据 | 能力 `drive.list` 等（主程序内置网盘那套界面） |
| 加进歌单 | 主程序负责（插件只给条目） |
| 播放 | 能力 `musicxx.player.source.resolve` + 本机 HTTP 转流服务 |
| 搜索页 | 槽位 `musicxx.ui.search.type` 上的一个搜索类型（结果用块 `musicxx.SongListView`） |
| 手动实测不用另装服务器 | 插件自带一台只读的测试 FTP 服务端（`testserver.js`，读本地目录） |
| 自检 | 能力 `probe` |

---

## 1. 装与跑

```powershell
# 1) 在插件包目录里构建示例（产物在 .native/output/<平台>-<架构>-<配置>/plugins/）
pwsh -NoProfile -File tools/build_examples.ps1

# 2) 装进应用（也可以用管理页「从压缩包安装」）
musicxx-cli plugin install "<绝对路径>/example_ftp_source-2026_1024_1.zip"

# 3) 看日志 / 自检
musicxx-cli plugin logs example_ftp_source --limit 50
musicxx-cli call probe --plugin example_ftp_source
```

本机起一个测试用 FTP 服务器（两种方式，任选一种）：

- **用插件自带的**（推荐，不用装东西）：主页「FTP 音乐」→ 页面下面「测试用 FTP 服务端」→ 填一个本机
  音乐目录 → 打开「启动测试服务端」→ 点「用这个服务填账号」→ 「只保存」；
- 用外部服务器（需要 `pip install pyftpdlib`）：

```powershell
python -m pyftpdlib -p 2121 -d D:/tmp/ftproot -u test -P 123456
```

然后在应用里：**音乐主页 → FTP 音乐** → 填 `127.0.0.1` / `2121` / `test` / `123456` → 「保存并测试」，
看到"连接成功，根路径下读到 N 项"就通了。

## 2. 账号

单账号（示例只演示一个）。字段与缺省值：

| 字段 | 含义 | 缺省 |
|---|---|---|
| `host` | 服务器地址（IP 或域名） | 空（必填） |
| `port` | 端口 | `21` |
| `user` | 用户名；**留空 = 匿名登录**（`anonymous`） | 空 |
| `password` | 密码；界面上**不回显**，留空表示不修改 | 空 |
| `rootPath` | 浏览起点 | `/` |
| `encoding` | 文件名编码：`utf-8` / `gbk` | `utf-8` |
| `timeoutMs` | 连接与命令应答超时 | `10000` |
| `lastTestAt` / `lastOk` / `lastMessage` | 最近一次「测试连接」的结果 | — |

存在插件私有 KV（`musicxx.storage` 的键 `account`，文件在插件数据目录的 `data/kv.json`），
**不放 `config.json`**：升级安装是整目录替换，会丢。

## 3. 歌曲里的音源

```text
type = plugin.example_ftp_source.audio
src  = <账号指纹>/<FTP 绝对路径去掉开头 />

例：3f9c1d7b/Music/Album/a.flac
账号指纹 = fnv1a(host 小写 + ":" + port + "/" + user) 取 8 位十六进制（不含密码）
```

- 指纹只是"这首歌是哪个账号加的"的标记：换账号后旧歌仍然认得出来，播放时会给出可读原因；
- 文件名由主程序按 `src` 最后一段取，歌名 / 歌手由主程序按文件名识别（与本地扫描、B 站列表同一套规则）；
- 歌单里的音源标签由插件给名字：本插件声明 `musicxx.source.define` 时写了 `tag: "FTP"`，
  主程序只包一层方括号，显示成 **`[FTP]`**（不写 `tag` 就用 `title`，再没有就用类型名）；
- 播放时插件返回 `{"patch":{"src":{"path":"http://127.0.0.1:<port>/s/<token>","kind":"url"}}}`，
  `kind` 必须是 `url`：主程序只对网络地址套 HTTP 缓存流。

## 4. 歌单「添加歌曲」

### 4.1 `musicxx.source.browse` + `drive.list`（插件不用画界面）

插件声明一个可浏览来源，主程序就在「添加歌曲」菜单里自动多一行，点开是**与内置网盘完全一样**的
弹窗（路径栏 / 排序 / 搜索 / 勾选 / 整目录递归 / 加歌单），数据由下面几个能力提供：

```js
// 一个类型可以声明多个分类（view）：界面上是可切换的一排 tab。
// 本示例： 「文件夹」（完整能力）+ 「按名称」（自己换一个能力名，数据形状也不同）
// view 只能小写字母 / 数字 / _ / -；能力名（capabilities 的值）随便取。
musicxx.capability.call("musicxx.source.browse", {
    id: TYPE_ID, view: "dir", title: "文件夹", order: 10, root: "/",
    icon: "resource/svg/ftp.svg", search: true, write: true,
    capabilities: { list: "drive.list", search: "drive.search" }
});
musicxx.capability.call("musicxx.source.browse", {
    id: TYPE_ID, view: "byname", title: "按名称", order: 20, root: "/",
    sort: ["name", "size"], download: false,
    capabilities: { list: "drive.list.byName" }   // 每个分类的能力名可以不同
});

musicxx.capability.register("drive.list", function (args) {
    // args: {type, view, path, offset, limit, sort, reverse}；next 空串 = 没有下一页
    return FtpSource.list(account, args.path).then(function (r) { /* → {ok, entries, next} */ });
});
```

条目里的文件要带 `song: {type, src, fileName, size}`（`src` 是账号指纹 + 路径，与 §3 一致），
主程序就按内置歌曲行画、选中后直接加进歌单。协议完整字段见包内 `docs/plugin-api.md` §3.3。

**只有音视频文件才给 `song`**（后缀表在 `media.js`，与主程序扫描规则同一套）：带了 `song`
主程序就当这一条能播，点行会去解析并播放。lrc / txt / 封面 / nfo 这类文件**不给** `song`，
它们只显示成普通文件行（没有加歌按钮，整目录加歌也不会收进去）。「按名称」那个分类更是只摊平
音视频文件，不把字幕、封面摊成一屏文件行。

**分类不进音源身份**：两边的 `song.src` 一样，播的、缓存目录、播放记录都是同一份；歌曲里存的
类型也仍是 `TYPE_ID`（不是 `TYPE_ID + view`）。每个分类自己记住用户选的排序方式。

想要**整页浏览**（与内置网盘页一样，带下载 / 重命名 / 删除 / 条目信息）时不用自己注册页面，
放一个主页入口指过来就行（示例插件的「FTP 文件」入口就是这么写的）：

```jsonc
{ "name": "browseDrive", "type": "home.entry", "order": 131,
  "data": { "title": "FTP 文件", "subtitle": "整页浏览与下载",
            "icon": "resource/svg/ftp.svg",
            "action": { "kind": "command", "name": "musicxx.ui.browseDrive",
                        "args": { "type": "plugin.example_ftp_source.audio",
                                  "view": "dir" } } } }
```

`musicxx.ui.browseDrive` 只允许打开**自己声明的**来源，`view` / `path` 可选（起始分类 / 起始目录），
**立即返回** `{ok, reason:"opened", type, view}`，不等用户关页面。

声明里写了 `write: true` 并实现下面四个能力，整页列表里就会多出「新建文件夹 / 重命名 / 删除 /
条目信息」（本示例都实现了，直接拿 FTP 的 `MKD` / `RNFR`+`RNTO` / `DELE`、`RMD` 来完成）：

| 能力 | 入参 | 返回 | 本示例怎么做 |
|---|---|---|---|
| `drive.mkdir` | `{type, view, parent, name}` | `{ok:true, path}` | `MKD <parent>/<name>` |
| `drive.rename` | `{type, view, path, newName}` | `{ok:true, path}` | `RNFR <path>` + `RNTO <同层>/<newName>` |
| `drive.remove` | `{type, view, paths:[…]}` | `{ok:true, removed}` | 先 `DELE`，服务器不认再 `RMD`（目录） |
| `drive.info` | `{type, view, path}` | `{ok:true, title, pairs}` | 列父目录把这一条挑出来 |

删除是**应用先弹确认**再问插件的；一条失败就整次当失败（已删掉的行下次刷新就对了）。

## 5. 播放链路

```text
点歌 → type = plugin.example_ftp_source.audio
  → 能力 musicxx.player.source.resolve（最多 5 秒）
      → 校验指纹 → 第一次启动本机转流服务（127.0.0.1:<随机端口>）
      → 登记 token（同一 <指纹, 路径> 复用同一个地址）
      → 回答 http://127.0.0.1:<port>/s/<token>，kind = url
  → 主程序 HTTP 缓存流（GET / HEAD + 单区间 Range）→ proxy.js
      → FTP 控制连接（TYPE I / EPSV 或 PASV / REST / RETR）→ 数据连接
      → 写响应头 → 把数据片原样写给播放器（发送队列长了就 socket.pause 暂停 FTP 读）
  → 播放器解码
```

转流服务的行为：

| 请求 | 响应 |
|---|---|
| `GET` 无 Range | `200` + `Content-Length`（大小未知时靠关连接结束） |
| `GET` 单区间 `bytes=a-b` / `a-` / `-n` | `206` + `Content-Range` + `Content-Length` |
| 越界 | `416` + `Content-Range: bytes */<size>` |
| 多区间 | 按整段 `200`（主程序的缓存流只发单区间） |
| `HEAD` | 同上但不发正文 |
| 其它方法 | `405` |
| token 不认识 / 账号换过 | `404` |
| 同时转发超过 6 条 | `503` + `Retry-After: 1` |

每条连接只服务一个请求（响应总是 `Connection: close`）。

两个取巧的地方，改动时要知道：

- **区间的结束位置一律做到文件末尾**：FTP 的 `RETR` 没法“只发 100 字节”，要在 JS 里截断数据片就得
  重新编码 base64。所以 `bytes=1024-2047` 回的是 `bytes 1024-<末尾>/<总长>`，播放器按 `Content-Range`
  读自己需要的那一段（主程序的缓存流本来就只发 `bytes=<位置>-`）。
- **服务器不支持 `REST`** 时退回 `200` 从头发（播放不受影响，拖动会回到开头）；
  **服务器不支持 `SIZE`** 时不写 `Content-Length`、直接按整段发（也不能拖动）。

## 6. 内置测试服务端（手动实测用）

插件自带一台**只读**的 FTP 服务端（`testserver.js`）：在主页「FTP 音乐」页面下面直接开关，把本机一个目录
当成 FTP 根，不用再装 pyftpdlib 就能把整条链路（列目录 / 加歌单 / 播放 / 拖动）手动走一遍。

| 设置 | 含义 | 缺省 |
|---|---|---|
| 启动测试服务端 | 打开就启动，关掉就停（端口同时释放） | 关 |
| 挂载的目录 | 本机上真实存在的目录，例如 `D:/Music` | 空（必填） |
| 端口 | 只监听 `127.0.0.1`；`0` = 由系统分配 | `2121` |
| 用户名 / 密码 | 「用这个服务填账号」会把它们填进账号表单 | `test` / `123456` |

几条要点：

- 它只实现这个示例自己用到的子集：`USER` / `PASS` / `SYST` / `FEAT` / `OPTS` / `TYPE` / `PWD` /
  `CWD` / `CDUP` / `PASV` / `EPSV` / `LIST` / `NLST` / `MLSD` / `SIZE` / `MDTM` / `REST` / `RETR` / `QUIT`；
  主动模式（`PORT` / `EPRT`）与写操作一律 `502`（不实现）。
- **只监听回环**，局域网里的设备连不上；目录树被限制在挂载目录里（`..` 在根上就停住）。
- 文件内容不是插件自己读的：JS 插件没有文件接口，它走主程序的只读能力
  `musicxx.fs.stat` / `musicxx.fs.list` / `musicxx.fs.read`（一次 256 KiB，发送队列长了就等）。
- 开关状态与配置存在插件私有 KV 的 `testServer` 键里；插件停止 / 卸载时框架会关掉它所有的 socket。
- 用完关掉就行：关掉后端口释放，已经加进歌单的歌不受影响（它们指向的地址本来就用不了时才报错）。

## 7. 搜索页的搜索类型

搜索页顶部那排标签里会多一个「FTP 音乐」：输入关键词、点搜索，插件按**文件名**在 FTP 账号的
目录里找音视频文件（最多 3 层目录、最多 40 个目录 / 200 首），结果交给主程序的歌曲结果模板块
`musicxx.SongListView` 画（行样式、封面、点击播放、正在播放的选中态都由主程序给）。

- **正在搜时给同一个块加 `loading: true`**：主程序画列表的加载占位（闪光骨架），不显示条目；
  搜完去掉它再给结果，所以界面上不会出现"正在搜索…"这种文字；
- **结果列表开头不写提示**：搜到的就是列表本身；搜不到时用列表自己的 `emptyText`
  （“没有找到文件名带这个词的歌曲”）；
- 点一行：把**这次搜索结果**当播放队列，从点的那一首开始播（主程序自己处理，插件不用接）；
- 行尾不显示文件大小（搜索是挑歌，不是看目录属性）；**第一行是歌名**（`c.ogg` 显示成 `c`，
  去后缀用 `media.js` 的 `FtpMedia.songNameOf`，只去音视频后缀，`07. 夜曲` 这种名字不动），
  **第二行是它在 FTP 上的路径**（同名文件能分清）；
- 行高、字重、封面与内置歌曲列表一致（都由主程序画）；完整文件名放在 `data.song.fileName`，
  播放、缓存、下载按它走，**不要去掉后缀**；
- 注册在槽位 `musicxx.ui.search.type` 上（`search.js`），`inputs` 只用
  `scope:musicxx.search.keyword` / `scope:musicxx.search.request` / `.type`；
- **打字不触发搜索**，点了搜索才搜；同一个词再点一次也会重搜；
- 生成函数不等网络：搜完调 `musicxx.ui.slot.update` 让主程序再问一次
  （重生成用的是主程序上次提交的关键词与序号，插件不用自己存）；
- **主程序给空关键词**（刚进搜索页 / 重新进来）时把上一次的结果清掉，结果区回到“输入歌名里的一个词”；
- 只认音视频后缀（`mp3` / `flac` / `wav` / `m4a` / `ogg` / `opus` / `mp4` / `mkv` …，表在 `media.js`），
  不会把字幕、封面当歌；也不把文件夹当结果（要进目录就用「FTP 音乐」的挑歌浮层）；
- 没配账号时标签仍然在，结果区提示先配置账号。

从外部直接打开这个搜索类型：

```text
musicxx://search/?type=plugin.example_ftp_source.search&keyword=稻香
musicxx-cli call musicxx.ui.openSearch --args '{"type":"plugin.example_ftp_source.search","keyword":"稻香"}'
```

## 8. 限制（都是刻意的）

- **只有明文 FTP**：不做 FTPS / SFTP（插件框架的 socket 能力不做 TLS 客户端以外的协议）；
- **只有一个账号**：示例不演示多账号切换；
- **只读**：不上传（新建 / 重命名 / 删除见下面）；
- **没有封面 / 歌词 / 远端标签**：歌名与歌手来自文件名；
- **拖动依赖服务器的 `REST`**；**缓存与拖动依赖 `SIZE`**（服务器不支持时仍能播，但每次都从头读）；
- **字节会经过一次 JS 线程**：插件框架没有"两端直连"的桥接能力，示例用
  `socket.send` + `queuedBytes` + `socket.pause` 做背压；大文件长时间播放会持续占用 JS 线程的一部分
  时间（每个数据片一次 base64 字符串拷贝）。要更快只能让插件框架提供桥接；
- 目录一次显示 50 项（滚到底由列表自己请求下一批，还有剩余时才给加载更多），一次最多选 200 首。

## 9. 安全

- 账号只在本机的插件存储里；界面不回显已保存的密码；日志只记主机与端口，**不记密码**；
- 歌曲里只有指纹 + 路径，不含用户名与密码；
- 转流服务只监听 `127.0.0.1`、端口由系统分配，地址里只有 128 位随机 token；服务端按 token 查表，
  **不解析路径**（拿到别的 URL 也读不到别的文件）；
- 只接受本插件自己的音源类型（`ctx.pluginType !== TYPE_ID` 一律不回答），不会替别的插件解析。

## 10. 排障

按这个顺序看：

1. `musicxx-cli plugin logs example_ftp_source --limit 50` —— 插件自己的日志（账号、列目录、解析失败）；
2. `musicxx-cli call probe --plugin example_ftp_source` —— 一次拿到：是否配置、指纹、转流服务端口 /
   token 数 / 请求数、最近错误、各类调用计数；
3. `musicxx-cli call musicxx.source.list`（或 MCP `ListMediaSources`）—— 解析链里有没有本插件；
4. 播放仍然失败：先确认「测试连接」能读到目录；再确认 `probe` 里 `proxy.running` 是 `true`。

常见现象：

| 现象 | 原因 / 处理 |
|---|---|
| 主页没有「FTP 音乐」 | 插件没启用；或插件包版本比插件框架新（看管理页的加载失败原因） |
| 「添加歌曲」里没有「FTP 文件」 | 插件没装载（管理页看状态）/ 没开启『拟声++』；日志里会有声明失败的原因 |
| 账号页提示"没有 TCP socket 能力" | 插件框架太旧，没有 `musicxx.net.socket`；升级插件框架 |
| 中文文件名乱码 | 账号里的「文件名编码」改成 GBK；日志里若提示没有 `textEncode`，说明框架太旧 |
| 能列目录、播放报"没有可用的解析实现" | 账号指纹对不上（换过主机 / 端口 / 用户名），从歌单里重新添加一次 |
| 播放几秒就停 | 服务器限制了并发连接数（转流 + 缓存流会各开一条），看日志里的 FTP 应答码 |

## 11. 目录

| 文件 | 内容 |
|---|---|
| `plugin.yaml` | 清单（`kind: js`，`scripts` 按顺序：两个 kit → `media.js` → `ftp.js` → `testserver.js` → `proxy.js` → `ui.js` → `search.js` → `plugin.js`） |
| `plugin.js` | 注册（UI 项 / 能力 / 音源类型）、账号状态、浏览状态、加歌与播放 |
| `media.js` | 哪些后缀算音视频（后缀表与主程序 `FileFinder` 同一套；列目录与搜索页都用它） |
| `ftp.js` | FTP 客户端：控制连接、登录、被动模式、`MLSD` / `LIST` / `SIZE` / `REST` / `RETR`、编码转换 |
| `proxy.js` | 本机 HTTP 转流服务：请求解析、`Range`、token 表、数据转发与背压 |
| `testserver.js` | 内置的只读 FTP 测试服务端（被动模式 / 列目录 / 下载，文件走 `musicxx.fs.*`） |
| `search.js` | 搜索页的「FTP 音乐」搜索类型（按文件名递归搜音视频，结果用 `musicxx.SongListView`，正在搜时给它 `loading`） |
| `ui.js` | 账号页、测试服务端设置与浏览页的视图拼装（kit） |
| `resource/svg/ftp.svg` | 主页入口与「添加歌曲」项的图标 |
| `pluginxx_ui_kit.js` / `musicxx_ui_kit.js` | 随插件分发的界面 kit（由 `tools/sync_ui_kit.ps1` 复制，不要手改） |
