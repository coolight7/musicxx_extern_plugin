# musicxx 局域网协议规范（设备发现 / 远程控制 / 媒体共享 / 同步播放 / MCP）

> **读者**：需要自行实现**客户端**（控制 musicxx、从 musicxx 获取媒体数据），或自行实现**服务端**（被 musicxx 发现、控制、取流）的开发者。
> **阅读约定**：本文只描述**线协议**（HTTP 路由、字段、取值、时序与注意事项），不涉及任何内部代码。文中 `musicxx` 指参考实现，协议里它声明 `appTypeId=run.bool.musicxx`、`appTypeName=拟声`；int `appType=1` 已弃用，只为兼容旧版本继续声明。
> 只要按本文实现，就能与 musicxx 互通；文中所有字段名、枚举值、ID 编号**就是协议本身**，请勿改名。
>
> 协议总览：一个 HTTP 服务（同一端口上还有 WebSocket 与 MCP）+ mDNS/DNS-SD 设备发现。没有中心服务器，全部是设备之间直连。
>
> 本文讲“线协议怎么交互”；musicxx 对外暴露的全部接口（命令行 / MCP / 链接 / 本机路由总表）见
> [musicxx-interfaces.md](musicxx-interfaces.md)，写插件见 [plugin-guide.md](plugin-guide.md)。

---

## 目录

1. 概述与角色
2. 服务端运行参数
3. 设备发现
4. 通用约定（先读这一节）
5. 路由总表与访问控制
6. `GET /active`
7. `GET /getSrc`：资源服务与代理
8. `GET /parseSrc`：本地命中探测
9. `POST /control`：远程控制指令
10. `WS /connectEvent`：播放状态事件
11. 多人同步播放（Listen Together）
12. `/mcp`：MCP 服务
13. 其它路由
14. 自定义客户端开发指南
15. 自定义服务端开发指南
16. 安全、限制与未实现项
17. 附录 A：常量与超时速查
18. 附录 B：枚举速查
19. 附录 C：ID 速查
20. 附录 D：协议一致性自检清单

---

## 1. 概述与角色

### 1.1 提供的能力

| 能力 | 说明 | 通道 |
| --- | --- | --- |
| 设备发现 | 局域网内互相可见（设备名、账号、能力与权限） | mDNS/DNS-SD（TXT 记录）+ `GET /active` |
| 远程控制 | A 设备控制 B 设备播放（选曲、进度、音量、速度、循环、主题、退出等） | `POST /control` + `WS /connectEvent` |
| 媒体共享 | 某设备没有文件时向附近设备取流播放；也可当"媒体服务器"用 | `GET /parseSrc` + `GET /getSrc` |
| 同步播放（`group`） | 多台设备同步播放同一首歌（歌曲/进度/播放状态/歌单/速度） | `POST /listenTogether` + `WS /ws/listenTogether` |
| AI 接入 | 通过 MCP 让 AI 读取媒体信息并控制播放 | `POST /mcp`（Streamable HTTP） |

### 1.2 角色与拓扑

同一个 `HTTP 端口` 上提供全部能力；每个装好该能力的设备**既是服务端也是客户端**。

```mermaid
flowchart LR
    subgraph A[设备 A：服务端]
        A1["HTTP/WS 服务 :port"]
        A2["mDNS 广播 + 浏览"]
    end
    subgraph B[设备 B：客户端]
        B1["HTTP 客户端"]
        B2["mDNS 浏览"]
    end
    A2 -- "TXT：设备信息" --> B2
    B1 -- "GET /active" --> A1
    B1 -- "POST /control?sign=..." --> A1
    B1 -- "WS /connectEvent?sign=..." --> A1
    B1 -- "GET /parseSrc, /getSrc" --> A1
    B1 -- "POST /listenTogether" --> A1
    B1 -- "WS /ws/listenTogether" --> A1
    B1 -- "POST /mcp" --> A1
```

### 1.3 术语

| 术语 | 含义 |
| --- | --- |
| 服务端 / 被控端 | 监听 HTTP、广播 mDNS、对外提供控制和媒体数据的那一端 |
| 客户端 / 控制端 | 发起控制、获取媒体数据、发邀请的那一端 |
| 设备信息对象 | 描述设备属性的字段集合（见 3.2、6 节），mDNS TXT 与 `/active` 使用同一套字段 |
| 资源描述串 | 用一个字符串描述"资源 + 元信息"的格式（见 4.3），出现在 `crudeSrc`、`parsedSrc`、`src`、`icon` 等位置 |
| 指令 / 事件 / 组内消息 | 三套独立的 ID 空间：`/control` 用指令 ID，`/connectEvent` 用事件 ID，同步播放用组内消息 ID |
| 安装 ID（`cid` / `clientId`） | 每次安装生成、安装期内不变、全局唯一的设备标识，协议里作为设备身份 |
| 账号 ID（`uid`） | 用户登录后的账号编号；未登录为 `-1` |
| 取流 | 从对方获取媒体数据（音频/视频/图片的字节流） |
| 歌单（playlist） | 用户整理的一组歌曲 |
| 副歌（chorus） | 歌曲的高潮段落 |

---

## 2. 服务端运行参数

### 2.1 监听

| 项 | 值 |
| --- | --- |
| 监听地址 | `0.0.0.0`（所有 IPv4 地址，局域网可达） |
| 监听端口 | 用户可配置；**默认 0 = 每次启动随机分配**（因此客户端必须使用发现到的端口） |
| 可用端口范围 | 建议 1025~65534；0 表示自动 |
| 端口复用 | HTTP、WebSocket、MCP 共用一个端口 |

> 修改端口通常需要**重启应用**才生效。

### 2.2 服务参数（用于发现与权限判定）

| 参数 | 取值 | 含义 |
| --- | --- | --- |
| `lanType`（服务模式） | 1=关闭、2=开通、3=仅接收 | 决定 `/getSrc`、`/parseSrc` 是否对外可用（1 与 3 时这两个接口不对局域网提供服务） |
| `ctrlType`（接受跨设备控制） | 2=询问（默认）、3=公开 | 决定陌生设备能不能访问本机接口（判定见 5.2）；旧值 1（原来的「不允许」）读出来归一成 2 |
| `viewName` | 1~30 字 | 本机在局域网中显示的名字 |
| `showNotify` | 本地 UI 行为 | 是否显示"已连接设备"通知（对协议无影响） |

另外还有一个总开关（"是否启用局域网服务"）：关闭时，远程请求（含 `/cli`、`/mcp`）一律被统一鉴权门拒结，只留 `/active`、`/share/<id>` 等不进门的路由（判定顺序见 5.2）。

### 2.3 能力与版本

服务端对外声明一个**整数版本号**（本文对应 **10004**），通过 mDNS TXT `ver` 与 `/active` 的 `version` 暴露。客户端据此决定"要不要显示/发送某个能力"（见 4.8）。

---

## 3. 设备发现

### 3.1 mDNS / DNS-SD

| 项 | 值 |
| --- | --- |
| 服务类型 | `_boolxx-service._udp` |
| 实例名 | 建议 `boolxx musicxx service-<安装ID前8位>`（实例名只需在网络内唯一） |
| SRV 端口 | HTTP 服务端口 |
| TXT 记录 | 设备信息（见 3.2）；**只认带 TXT 记录的同类型服务** |

实现要求（自己实现广播/发现时请保持一致）：

1. **TXT 不可修改**：DNS-SD 服务注册后属性不可变。设备信息变化（登录、昵称、设备名、远程控制权限、服务模式）时必须 **停止服务 → 重新注册**；信息未变化时**不要**重启服务（避免发现抖动）。参考周期：每 30 秒检查一次是否需要重注册。
2. **只接受"有设备信息"的服务**：缺少 `cid` 或 `httpPort`（或值为空/0）的同类服务直接忽略。
3. **多地址选择**：一个服务可能上报多个 IPv4 地址（虚拟网卡、多个网卡）。做法：只取 IPv4，去掉回环地址与 `0.0.0.0`，**优先选择与本机同网段的地址**，否则取第一个。
4. 平台差异：
   - 部分平台（如 Android）发现后需要先 `resolve` 才能拿到地址与端口；
   - 部分平台（如 Windows）会对同一服务**高频重复上报**，必须按"设备信息是否变化"去重，否则列表会不停刷新。
5. 收到的服务就是自己（`cid` 与本机相同）时忽略。

### 3.2 TXT 记录字段

| key | 类型 | 说明 | 示例 |
| --- | --- | --- | --- |
| `cid` | string | 安装 ID（**必需**） | `6f3c9a...` |
| `httpPort` | int（字符串形式） | HTTP 端口（**必需**） | `34567` |
| `appType` | int | **已弃用**：只为兼容旧版本保留，不再改动（旧版本靠它认应用） | `1` |
| `appTypeId` | string | 应用标识（反向包名形式，识别“是不是同一个应用”看它） | `run.bool.musicxx` |
| `appTypeName` | string | 应用显示名（按自己的界面语言声明） | `拟声` |
| `ver` | int | 服务版本号 | `10004` |
| `uid` | int | 登录账号 ID；未登录 `-1` | `10086` |
| `name` | string | 账号昵称 | `小明` |
| `viewName` | string | 设备显示名 | `客厅电视` |
| `plat` | string | 平台 | `windows` / `android` / `ios` / `linux` / `macos` |
| `lanType` | int | 服务模式（1/2/3，见 2.2） | `2` |
| `ctrlType` | int | 接受跨设备控制（2=询问、3=公开，见 2.2） | `2` |

DNS-SD 单条 key=value 上限 255 字节，所以是按字段拆开而不是整段 JSON。

### 3.3 心跳与存活

| 项 | 值 |
| --- | --- |
| 扫描/心跳周期 | 30 秒 |
| 离线判定 | 7 分钟（`notifyTimeOut`）内**没有任何通信** |
| mDNS `lost` 后 | 若 90 秒内仍无任何通信才移除 |
| 清理定时器周期 | 60 秒 |

规则细节：

- 心跳 = 对已发现设备逐个请求 `GET /active`（3 秒超时，失败不记错误日志）。
- 收到 mDNS `lost` **不立即删除**记录（部分平台会误报）；任何一次通信都会清除该标记；对方地址仍被 mDNS 持续上报时视为在线。
- 服务端收到**任何**来自某设备的 HTTP 请求时，按 TCP 来源地址刷新该设备记录的存活时间与"在线"标记。
- 发现到设备后建议**立即校验一次**设备信息（同一设备 30 秒限流）：TXT 记录可能落后（典型：对方启动早于登录，`uid=-1`），校验后能把"同账号"设备及时修正为可用。

### 3.4 客户端判定规则（"可用 / 待确认"）

```
同类型 = 对方有 appTypeId → appTypeId == 本机的 appTypeId
         对方没有 appTypeId（旧版本） → appType == 本机的 appType，或 appType == 0
可用   = 同类型 且 最近通信在 7 分钟内
待确认 = 可用 且 不是同账号 且 对方 ctrlType == 2（询问）
```

- 设备列表上的应用标签显示对方声明的 `appTypeName`；旧版本没有这个字段时按 int `appType` 兜底（例：1→拟声、2→流明）；
- 只有两档以后「无权限」不再存在：`询问` 档下不同账号也能连上（由对方弹窗确认），
  `公开` 档更不用说。设置页的设备列表因此显示「可用 / 待确认 / 不是同一个 APP」；
- `lan.clients` 的对外字段：`canControl` = 能否发起控制（恒为真），`needConfirm` = 对方会不会先弹窗确认。

### 3.5 服务端清单（要"被发现"必须做）

- [ ] 注册 `_boolxx-service._udp`，SRV 端口 = HTTP 端口。
- [ ] TXT 至少提供 `cid` 与 `httpPort`。
- [ ] 实现 `GET /active`（第 6 节）。
- [ ] 设备信息变化时重新注册服务。

---

## 4. 通用约定（先读这一节）

### 4.1 统一响应结构

除 `/getSrc`（文件流）、WebSocket 升级、`/mcp` 之外，**所有** HTTP 接口返回同一个 JSON 响应结构：

```json
{ "code": 2000, "data": <任意类型>, "tip": "" }
```

- `data` 为 `null` 时该字段不出现。
- 成功判定：`code == 2000 || code == 2777`（有的实现也用 `2304` 表示"成功，请用缓存"）。

状态码表：

| code | 名称 | 含义 |
| --- | --- | --- |
| 2000 | OK | 成功 |
| 2304 | OKUseCache | 成功，请使用本地缓存 |
| 2777 | OKCustom | 成功 + 自定义提示 |
| 4000 | LoginStateError | 需要登录 |
| 4001 | PermissionError | **权限错误（远程控制签名不通过）** |
| 4003 | ForbiddenError | 请求被拒绝 |
| 4004 | NotFoundError | **资源/指令不存在（未知指令 ID）** |
| 4010 | ValueHiatusError | 参数缺失 / 指令执行失败 |
| 4011 | ValueError | 参数错误 |
| 4016/4017 | Toofast / TooMany | 访问过于频繁 |
| 4024 | Deprecated | 服务已调整（如对 `/connectEvent` 发非 WebSocket 请求） |
| 5000 | Exception | 服务器错误 |

### 4.2 HTTP 基础

- 允许方法：`GET` / `POST` / `DELETE` / `OPTIONS`。
- `OPTIONS`：按 CORS 预检返回（204 或 200），并回 `Access-Control-Allow-Origin: *`、`Access-Control-Allow-Methods`、`Access-Control-Allow-Headers`、`Access-Control-Max-Age: 86400`。
- 其它方法返回 `405`（注意：`Allow` 头里写着 `GET, PUT, DELETE, OPTIONS`，但 `PUT` 实际也会被 405 拒绝，属于历史遗留）。
- 请求体只按**整段 JSON** 解析；不支持表单编码（`application/x-www-form-urlencoded`）。
- 局域网调用使用短超时：连接 3 秒、发送 3 秒、接收 5 分钟；建议允许自签名证书。

### 4.3 资源描述串（Resource Descriptor，**协议核心**）

凡是名字里带 `src` 的字段（`crudeSrc`、`parsedSrc`、`src`、`icon`、`lyric`…）都是这种字符串：

```text
{"type": "<类型>", ...元信息...}<资源定位串>
```

- 开头是一段 JSON 对象（元信息），紧跟其后的是**资源定位串**；遇到第一个未被转义的 `}` 结束 JSON。
- 没有 `{` 开头、或 JSON 解析失败时：整串都当作资源定位串（类型视为未知）。
- `type` 决定资源来源；不同来源的定位串含义不同：

| `type` | 来源 | 资源定位串含义 |
| --- | --- | --- |
| `bili` | B 站 | BVID/AID 等标识；同级字段 `appInfo1` = 分P 序号 |
| `link` | 直链 | 完整 URL |
| `local` | 本地文件 | 文件路径 |
| `localCache` | 本地缓存文件 | 缓存文件路径 |
| `LocalCacheId` | 缓存 ID | 缓存条目 ID（服务端转成实际路径） |
| `LocalContentUrl` | Android SAF | `content://` URI |
| `myid` | 自建/云服务资源 | 资源 ID |
| `mylink` | 自建/云服务直链 | URL |
| `mycos` | 对象存储 | 对象 key |
| `webdav` | WebDAV | **另一个资源描述串**（描述连接与路径） |
| `assest` | 应用内置资源 | 资源名 |
| `aliDrive` / `baiduPan` / `drive115` / `subsonic` / `jellyfin` / `emby` | 网盘 / 媒体库 | 各来源的定位信息 |
| `Lumenxx` | 使用同一协议的其它产品 | 该产品的资源标识 |
| `disable` | 占位 | 无（不可播放） |
| `""`（空） | 未知 | 整串当作定位串 |

音频元信息字段（出现于歌曲的 `audio` 项、`crudeSrc`、`parsedSrc`）：

| 字段 | 类型 | 说明 |
| --- | --- | --- |
| `type` | string | 见上表 |
| `size` | int | 文件大小（字节，可空） |
| `duration` | int | 时长（毫秒，可空） |
| `quality` | int | 音质：0=未知、1=最低、10=标准、20=高、30=超高、40=无损、100=尽量高 |
| `fileName` | string | 文件名（含扩展名，强烈建议填：跨设备匹配同名文件要用） |
| `appInfo1` | string | 来源附属信息（B 站分P、网盘 drive_id/路径/fid 等） |
| `hash_md5` / `hash_sha1` | string | 文件哈希（强烈建议填：跨设备识别"同一首歌/同一文件"） |

示例（本地文件）：

```text
{"type":"local","size":1024000,"duration":215000,"quality":20,"fileName":"song.flac","hash_md5":"7d4b...","hash_sha1":"a13f..."}/data/music/song.flac
```

示例（未解析的云资源，只有 ID）：

```text
{"type":"myid","size":1024000,"duration":215000,"quality":20,"fileName":"song.flac","hash_md5":"7d4b..."}123456789
```

> 自己构造描述串时：`fileName` 与 `hash_*` 能填就填，接收方靠它们判断"本机是否已有同一个文件"，从而避免重复传输。

### 4.4 歌曲对象（JSON）

`/control` 的 `song` 字段、事件的 `song`、列表里的每一项都是这个结构：

```json
{
  "sid": 12345,
  "name": "歌名",
  "artist": "歌手",
  "info": "<JSON 字符串：专辑/音轨/年份等>",
  "icon": "<资源描述串：封面>",
  "icon_96": "<资源描述串：小封面，可空>",
  "audio": "<JSON 字符串：音频源数组>",
  "video": "<JSON 字符串：视频源数组>",
  "lyric": "<资源描述串：歌词来源，可空>",
  "script": null
}
```

注意（**跨语言实现最容易出错的地方**）：

- `info`、`audio`、`video` 是**字符串里再嵌 JSON**（即对数组/对象再 `jsonEncode` 一次），不是嵌套对象。
  - `audio` 解码后是字符串数组：`["<资源描述串1>", "<资源描述串2>"]`。
- `sid` 是**接收方本机的临时编号**，不要跨设备保存或作为身份使用。
  跨设备识别"是不是同一首歌"要看 **`audio`（音频源列表）**：比较首个音源的类型与定位串/哈希。
- 反序列化请对缺失字段取默认值（`sid=-1`、字符串为空、数组为空）。`name` 为空视为无效歌曲。

`info` 内嵌字段（都可默认）：

```json
{ "name":"...", "artist":"...", "album":"...", "track":3, "year":2024,
  "genre":"...", "duration":215000, "created_time":0, "lasted_time":0, "append_time":0 }
```

### 4.5 歌单对象（JSON）

**变体 A：不带歌曲内容**（用于"播放这个歌单"）

```json
{ "pid": 1, "uid": 10086, "icon": "<资源描述串>", "icon_96": "<资源描述串|null>",
  "name": "我的歌单", "state": 1, "access": 1, "type": 1, "passwd": "", "depict": "",
  "listen": 0, "love": 0, "star": 0, "song_num": 10, "songAvailable": false,
  "islove": false, "isstar": false, "created_time": null, "lasted_time": null,
  "sort_type": 200, "sort_reverse": 0, "script": null, "first_song_icon": null }
```

**变体 B：控制信息**（事件 `playlistInfo` 用，只有 5 个字段）

```json
{ "pid": 1, "name": "我的歌单", "type": 1, "sort_type": 200, "sort_reverse": 0 }
```

- `pid`：歌单 ID（本地歌单与在线歌单各自的编号规则由来源决定，客户端只需原样传回）。
- `type`：歌单来源类型（原样传回即可）。
- `sort_type` / `sort_reverse`：排序方式与方向（见下表），`sort_reverse` 非 0 表示倒序。

排序方式 `sort_type`：

| 值 | 含义 |
| --- | --- |
| 200 | 自定义排序（**只有它允许手动拖拽顺序**） |
| 300 | 歌曲名称 |
| 310 | 歌手 |
| 320 | 专辑-音轨 |
| 340 | 年份 |
| 350 | 文件大小 |
| 360 | 文件名 |
| 370 | 创建时间 |
| 380 | 修改时间 |
| 390 | 添加时间 |
| 410 | 歌曲时长 |

### 4.6 常用枚举

**播放状态**（事件 `playerState`）：

| 值 | 名称 | 含义 |
| --- | --- | --- |
| 1 | Completed | 当前曲目自然播放结束 |
| 2 | Play | 播放中 |
| 3 | Pause | 已暂停 |
| 4 | Stop | 已停止 |

**循环模式**（指令 `mode`、事件 `playlistLoopMode`）：

| 值 | 名称 | 含义 |
| --- | --- | --- |
| 1 | Order | 顺序循环 |
| 2 | RealRand | 真随机（切歌时随机定位） |
| 3 | Only | 单曲循环 |
| 4 | SimulateRand | 伪随机（先把歌单打乱成队列，再顺序播） |
| 5 | SimulateRandReflush | 伪随机 + 每轮重新打乱 |

**应用标识**（TXT / `/active` 的 `appTypeId`、`appTypeName`）：`appTypeId` 是反向包名形式的唯一标识（musicxx 为 `run.bool.musicxx`，lumenxx 为 `run.bool.lumenxx`），对方据此判断“是不是同一个应用”；`appTypeName` 是给对方看的显示名，按自己的界面语言填写（musicxx 中文为「拟声」）。

int `appType` **已弃用**：`0`=未知、`1`=musicxx，只为兼容旧版本保留，**不再增加取值**。新实现只需声明 `appTypeId`（`appType` 填 `0` 即可）；旧版本客户端没有 `appTypeId`，会退回按 int 判断——想跟旧版本互通就把 `appType` 也填上。

音乐云盘 / 媒体库等来源在 `type` 字段里的字符串值见 4.3 表。

### 4.7 数字类型规则（**重要，最容易踩的坑**）

JSON 里 `1` 是整数、`1.0` 是小数，服务端按**类型严格判断**：

| 字段 | 必须发送 | 说明 |
| --- | --- | --- |
| `percent`（`SetCurrent` / `SetAppVolume` / `SetSystemVolume`） | **小数**（如 `0.5`、`1.0`） | 发整数会被忽略（指令失败） |
| `speed`（`SetSpeed`） | **小数**（如 `1.0`） | 同上 |
| `mode`（`SetPlaylistLoopMode`） | **整数**（如 `1`） | 发小数会被拒绝 |
| `sort_type` / `sort_reverse`（`SetPlaylistSort`） | **整数** | 同上 |
| `position`（`SetSong` / `SetNetPlaylist` / `SetTempPlaylist`） | **整数**（毫秒） | 发小数会导致类型错误（指令失败） |
| `factor`（`SetTempSpeed`） | 整数或小数都可 | |

结论：**小数一律写成 `x.0`，枚举/计数/毫秒一律写成整数。**

### 4.8 版本协商

- 服务端版本号见 2.3（本文对应 10004）。
- 客户端发送能力相关指令前，用"对方 `version` ≥ 能力下限"判断是否可用；不满足时不要发送，也不要显示入口。
- 版本兼容原则：**旧客户端忽略不认识的事件 ID；旧服务端对不认识的指令返回 `4004`。**

能力下限表：

| 能力 | 下限 |
| --- | --- |
| 播放歌曲/歌单（`SetSong`、`SetNetPlaylist`、`SetTempPlaylist`） | 4 |
| 临时主题（`SetTempThemeMode`）、音量（`SetAppVolume`、`SetSystemVolume`）、换歌词（`SetLyric`） | 5 |
| 追加到播放列表（`AddPlaylist`）、退出/前后台（`AppExit`、`AppForegroundOrBackground`） | 6 |
| 播放速度（`SetSpeed`） | 9 |
| 远程控制入口（能否连接 `/connectEvent`、发 `/control`） | 10000 |
| 循环模式（`SetPlaylistLoopMode`） | 10001 |
| 同步播放（邀请/加入） | 10002 |
| 调整播放列表排序（`SetPlaylistSort`，及 `playlistInfo` 事件） | 10003 |
| 副歌标记（`chorus` 事件） | 10004 |
| 长按“上一曲/下一曲”临时改变速度（`SetTempSpeed` / `RecoverTempSpeed`） | 10004 |

---

## 5. 路由总表与访问控制

### 5.1 路由表

| 路径 | 方法 | 作用 | 鉴权 | 依赖"服务已启用" |
| --- | --- | --- | --- | --- |
| `/active` | GET | 设备信息 + 存活探测 | 无 | 否 |
| `/help` | GET | `/cli` 与 `/mcp` 的使用说明（纯文本） | 无 | 否 |
| `/auth/token` | GET | 主动要一把授权密令 | 统一鉴权门 | 是（本机请求不限） |
| `/cli`、`/cli/ping`、`/cli/list` | GET/POST | 本机 CLI / agent 的命令面 | 统一鉴权门 | 是（远程） |
| `/mcp` | POST/GET/DELETE/OPTIONS | MCP（Streamable HTTP） | 统一鉴权门（`OPTIONS` 预检不判定） | 是（远程） |
| `/proxy` | * | 预留的 HTTP 代理（**未实现，勿依赖**） | 无 | 否 |
| `/ws/overlayWindow` | WS | 桌面悬浮歌词窗口通道（**本机进程间**，非本机回 403） | 本机 | 否 |
| `/getSrc` | GET | 返回/代理媒体或图片流 | 统一鉴权门 | 是（且 `lanType == 2`） |
| `/parseSrc` | GET | 探测"本机是否有该资源的本地/缓存文件" | 统一鉴权门 | 是（且 `lanType == 2`） |
| `/control` | POST | 远程控制指令 | 统一鉴权门 | 是 |
| `/connectEvent` | WS | 播放状态事件推送 | 统一鉴权门（**不弹窗**，没有身份就 403） | 是 |
| `/listenTogether` | POST | 同步播放邀请 / 回执 | 无（**不过鉴权门**：跨账号邀请自有确认弹窗） | 是 |
| `/share/<id>` | GET/HEAD | 注册式静态文件服务（把本机文件交给外部下载） | route id（猜不到，**不进统一鉴权门**） | 是（本机请求不限） |
| `/ws/listenTogether` | WS | 同步播放组内消息 | 无（**不过鉴权门**）+ `groupId` / `clientId` 匹配 | 是 |
| `/ws/controlEvent` | WS | 预留（**未实现**） | — | — |

`GET /help` 是给外部程序与排障用的纯文本说明：地址与明文 HTTP 提示、授权密令的四种写法与
`GET /auth/token`、`/cli` 的三种请求体与答复格式与状态码含义、`/mcp` 的四条方法与会话头
`mcp-session-id`、其它接口一句话清单。它**不过鉴权门、也不看局域网服务开关**：它讲的就是
“怎么拿密令再调接口”，拦下来只会让陌生来源无从下手；响应是 `text/plain; charset=utf-8`，
只有 GET（示例里写本次请求实际的端口）。

### 5.2 访问控制：统一鉴权门

**接口只过一个判定入口**，判定顺序：

```text
1. 来源是本机（回环，或者来源就是本机自己的网卡地址） → 通过（local）
2. 局域网服务（内置插件 LanServer）没开          → 拒绝 serviceDisabled
3. 档位是「公开」                               → 通过（public）
4. 带有效令牌（Bearer / X-Musicxx-Token / Token / ?token=） → 通过（token）
5. sign 与本机账号一致（且本机 uid > 0）         → 通过（sameAccount）
6. 陌生人：WebSocket 握手 → 拒绝 needToken
           其它路由       → 弹窗询问（30 秒），允许后发一把令牌（granted）
           （本机账号还没加载完时不弹窗，同样只回 needToken）
```

- **本机请求** = TCP 来源地址是回环，**或者就是本机自己的网卡地址**（用本机局域网 IP 访问自己，
  例如系统通知取封面、投屏、外部工具按 `/active` 里的地址回连）。链路本地（`169.254.x.x` / `fe80::`）
  与组播**不算本机**：它们同样可能是局域网里另一台设备的地址，按本机放行等于跳过令牌与弹窗。
  本机请求不看档位、不看令牌；
- **档位**（`ctrlType`）：`2` = 询问（默认）、`3` = 公开。原来的 `1`（不允许）已删除，
  读旧记录时归一成 `2`；写入只会写 2 / 3；
- 未启局域网服务时，远程的 `/cli`、`/mcp`、`/control`… 全部拒绝（403，远程不会进到各路由自己的处理）；
  本机仍然可用。`/share/<id>` 例外：它回 404（不暴露本机注册了什么）；
- `/getSrc`、`/parseSrc` 额外要求 `lanType == 2`（允许资源输出）——这是与"谁在问"无关的独立开关，
  「公开」档不放宽它；
- **本机账号还没加载完时不弹窗**：局域网服务（含 mDNS）先于账号初始化就起来了（启动那一下 uid 还是
  `-1`），这段时间同账号的 `sign` 也过不了第 5 步，弹出去只会把同账号设备当陌生人问一遍。
  这时同 WebSocket 握手一样直接回 `needToken`，不发令牌也不弹窗；账号读出来后恢复正常。
- `/active` 与 `/share/<id>` 不进这个门（前者是存活探测与设备信息，后者的 route id 就是权限）；
- 一起听的两条（`/listenTogether`、`/ws/listenTogether`）也不进：跨账号邀请由被邀请方的确认弹窗把关，
  WebSocket 只看 `groupId` / `clientId` —— 再多一层“允许远程访问”只会让用户点两次。

拒绝时的响应格式沿用各路由原来的失败格式，调用方不用改解析：

| 路由 | 拒绝响应 |
| --- | --- |
| `/control`、`/connectEvent`、`/listenTogether` | `{"code":4001,"data":{"deny":"…","message":"…","how":"…"},"tip":""}` |
| `/cli` | `{"ok":false,"error":"…","data":{"deny":"…","message":"…","how":"…"}}` |
| `/auth/token` | `{"ok":false,"error":"…","data":{"deny":"…","message":"…","how":"…"}}` |
| `/mcp` | JSON-RPC `error`（`code: -32001`，`data.deny` 同上） |
| `/getSrc`、`/parseSrc`、WebSocket 握手（含 `/ws/listenTogether`） | 403 + 纯文本 |

「共享与控制」没开时，远程请求在进到各路由之前就被统一拒成
`403 + {"deny":"serviceDisabled","message":"…","how":"…"}`（格式同上表；`/getSrc`、`/parseSrc`、
`/ws/listenTogether` 是 403 纯文本，`/auth/token` 是 `{ok:false,…}`）。不认识的路径仍然是 404。

`deny` 取值：`serviceDisabled` / `needToken` / `askDenied` / `askTimeout` / `askBusy` / `askUnavailable`。

> 一起听的两条（`/listenTogether`、`/ws/listenTogether`）**不在这里**：邀请的“接不接受”、
> 房间的“进不进得去”本来就各有一道判断（确认弹窗 + `groupId`），不再叠一层。

### 5.3 签名 `sign`（同账号标记，**不是凭据**）

`sign` 用来告诉对方"两边是同一个账号"，算法固定：

```text
sign = MD5_HEX_LOWER("KIMNIUNZ7WI7UVTAYP7" + uid)
```

- `uid` 是**发起请求方自己**登录的账号 ID（字符串拼接时直接用十进制）；
- 结果是 32 位小写十六进制；位置是**URL 查询串**（`?sign=...`）；
- **本机 uid ≤ 0（没登录）时同账号一律不成立**（否则所有未登录设备算出来的值都一样，等于公开）；
- **拼链接时要把它带上**：`/getSrc`、`/parseSrc` 这种"把地址交给对方去访问"的链接，
  末尾要带 `&sign=<md5>`（未登录不带）。不带的话对方只能按陌生来源弹窗，同账号设备之间本该直通；
  `/control`、`/connectEvent`、`/cli` 的请求同理，也是写进查询串；
- 算法是公开的，同网段能算出来冒充同账号。这是等账号服务端改造的**过渡做法**，
  它只用于"自己两台设备不用做任何操作"；真正的凭据是授权密令（§5.4）。

### 5.4 授权密令

**一把钥匙**：全权限（与"所有者本人"一致）、**不过期**、只能手动删。

```text
Authorization: Bearer <token>     （首选）
X-Musicxx-Token: <token>          （少数只能加头的客户端）
Token: <token>                    （另一种常见的头名，服务端两个头都认）
?token=<token>                    （WebSocket、不能设头的客户端）
```

- 自动生成的形态：`musicxx_` + 32 字节随机（base64url，共 51 字符）；用户也可以自己手写一把
  （至少 8 个字符、不含空白与 `/` `?` `#`）；
- 服务端**存明文**：密令列表的标题就是密令，点一下复制（`SingleDBId_e.NetAuth_tokens` 里的记录就是它）；
  代价是数据库文件泄露等于密令泄露（密令本来就是全权限钥匙）。旧版本只存 `sha256`，那些记录读不出明文，
  升级后被忽略，需要重新添加或重新授权一次；删掉之后下一次请求立刻失效；
- 通过弹窗授权的那一次请求，响应头带 `X-Musicxx-Token: <新令牌>`，客户端存下来复用
  （`/mcp` 的 `Access-Control-Expose-Headers` 包含它，`Access-Control-Allow-Headers`
  也加上了 `X-Musicxx-Token` 与 `Token`，浏览器跨域时可以带）；
- 三条获取路径：设置页「共享与控制 → 授权密令」手动添加、授权弹窗点「允许」时自动生成、
  `GET /auth/token` 主动取：

```http
GET /auth/token
→ 200 {"ok":true,"data":{"token":"musicxx_…","peer":"granted|local|sameAccount|token","name":"自 192.168.1.20 授权"}}
→ 200 {"ok":true,"data":{"needToken":false}}        # 档位是「公开」：免验证，不需要令牌
→ 403 {"ok":false,"error":"…","data":{"deny":"…","message":"…","how":"…"}}
```

WebSocket（`/connectEvent`、`/ws/listenTogether`）拿不到"弹窗后回写响应头"的机会，也不弹窗：
先调 `GET /auth/token`（可以弹）拿到令牌，再用 `?token=` 连。

### 5.5 授权弹窗

陌生来源请求非 WebSocket 路由时，本机会弹一个窗问用户：

- **30 秒倒计时**，到点按拒绝处理并自己关掉；
- **同一来源 IP 只弹一个窗**：等待期间的后续请求挂在同一个结果上（允许时共用这一把新令牌）；
- **不同 IP 排队**，一次只显示一个；排队上限 8，超了直接回 `askBusy`；
- 没有界面（路由表未就绪、悬浮窗进程、启动还没结束）→ `askUnavailable`，不排队；
- 只问"允不允许"，没有 scope 选项（令牌本来就只有一种）。

---

## 6. `GET /active`

### 6.1 用途

1. **存活探测**：判断某 `IP:端口` 是否在运行、协议是否匹配。
2. **设备信息刷新**：心跳周期（30 秒）逐个请求，刷新对方信息与存活时间。
3. **发现后立即校验**：TXT 可能落后，校验一次可立即修正"同账号"判定。

不做签名校验、不看服务模式，所以也可以用于"探测这是什么服务"。

### 6.2 请求与响应

```http
GET /active HTTP/1.1
Host: 192.168.1.20:34567
```

响应（`content-type: application/json; charset=utf-8`）：

```json
{
  "code": 2000,
  "data": {
    "clientId": "6f3c9a...",
    "appType": 1,
    "appTypeId": "run.bool.musicxx",
    "appTypeName": "拟声",
    "version": 10004,
    "httpPort": 34567,
    "uid": 10086,
    "name": "小明",
    "viewName": "客厅电视",
    "platform": "windows",
    "lanServerType": 2,
    "acceptRemoteCtrl": 2
  },
  "tip": ""
}
```

字段与 TXT 一一对应：

| JSON 字段 | 对应 TXT | 说明 |
| --- | --- | --- |
| `clientId` | `cid` | 安装 ID |
| `appType` | `appType` | 应用类型（**已弃用**，只为兼容旧版本保留） |
| `appTypeId` | `appTypeId` | 应用标识（反向包名形式） |
| `appTypeName` | `appTypeName` | 应用显示名（按界面语言声明） |
| `version` | `ver` | 服务版本号 |
| `httpPort` | `httpPort` | HTTP 端口 |
| `uid` | `uid` | 账号 ID |
| `name` | `name` | 账号昵称 |
| `viewName` | `viewName` | 设备显示名 |
| `platform` | `plat` | 平台 |
| `lanServerType` | `lanType` | 服务模式（1/2/3） |
| `acceptRemoteCtrl` | `ctrlType` | 接受跨设备控制（2=询问、3=公开；旧值 1 归一成 2） |

**服务未启用时**：返回 `{"code":2000,"data":"","tip":""}`（`data` 为空串）——客户端据此判定"对方没开共享"。

### 6.3 解析容错（建议保持一致）

- 数字允许是字符串（`"34567"`、`"2"`）。
- 默认回退：`appType=0`、`appTypeId=""`、`appTypeName=""`、`version=-1`、`uid=-1`、`name=""`、`viewName=""`、`platform=""`、`lanServerType=2`、`acceptRemoteCtrl=2`。
- `clientId` 为空或 `httpPort <= 0` → **整条信息不可用**，丢弃。

---

## 7. `GET /getSrc`：资源服务与代理

这是"媒体共享"的取流接口：客户端说明"要哪个资源"，服务端负责把它变成**可直接播放的字节流**（本地文件、缓存文件、Android SAF 流，或对远端源的二次代理）。

### 7.1 请求

```text
GET /getSrc?isMediaSrc=true
            &crudeSrc=<urlencode(资源描述串)>
            &parsedSrc=<urlencode(资源描述串)>
```

| 参数 | 必填 | 说明 |
| --- | --- | --- |
| `crudeSrc` | 二选一 | **原始资源**（例如"网盘里的某个资源 ID"）。服务端可用它做解析、查缓存、查本地同名文件，并据此启用缓存代理 |
| `parsedSrc` | 二选一 | **已解析资源**（已知的具体地址）。给定时直接按它取流/代理 |
| `isMediaSrc` | 否，默认 `true` | `true`=音频/视频；`false`=**图片**（缓存 ID 会走图片缓存目录） |

组合规则：

- 两者都给：以 `parsedSrc` 为准；同时用 `crudeSrc` 启用缓存代理（边下边播，数据同时写入缓存）。
- 只给 `crudeSrc`：服务端先执行一次"资源解析"（把 ID/网盘资源换成实际可访问地址），再按 `parsedSrc` 流程处理。
- 两个都空：返回 `{"code":4010,...}`。

### 7.2 服务端处理分支

| 解析后的资源类型 | 行为 |
| --- | --- |
| `local` / `localCache` | 以**文件流**返回（支持 Range） |
| `LocalCacheId` | 按 `isMediaSrc` 转成媒体缓存目录 / 图片缓存目录中的实际路径，再按文件流返回 |
| `LocalContentUrl` | Android `content://`：打开并流式读取（支持起点 + 长度） |
| `bili`/`myid`/`mylink`/`mycos`/`link`/`webdav`/网盘/媒体库/其它同协议产品/未知 | **代理**：解析出真实 URL 与所需请求头（含各来源鉴权），服务端获取数据流后转发给客户端；若同时给了 `crudeSrc` 且是媒体资源，另外接入缓存代理（边下边播，数据同时写入缓存） |
| `disable` / `assest` | 无数据可发（连接被关闭） |

代理细节（建议照此实现）：

1. 把客户端的请求头复制到上游，但**过滤 `Host`**（Host 必须由目标 URL 决定）与 **`Accept-Encoding`**（统一使用 `identity`，避免 chunked 传输让播放器一直处于加载状态）。
2. 上游的响应头与状态码**原样转发**给客户端。
3. 请求结束 / 客户端取消 / 出错时，必须：释放缓存流、取消上游请求、关闭客户端连接。

### 7.3 Range 与响应头

- 支持 `Range: bytes=a-b`、`bytes=a-`、`bytes=-n`：
  - 合法 → `206` + `Content-Range: bytes a-b/total`；
  - 起点合法、终点越界 → 截断到文件末尾（返回部分内容）；
  - 起点也不在文件范围内（完全越界）时：带 `If-Range` → 忽略 Range，返回完整文件（200）；不带 `If-Range` → `416` + `Content-Range: */total`。
- 本地文件附带 `Last-Modified`。
- 统一下发的响应头：`Accept-Ranges: bytes`、`Access-Control-Allow-Origin: *`、`Access-Control-Allow-Headers: *`、`Access-Control-Expose-Headers: *`、`Content-Type: audio/*`、`Content-Length`。
- 文件不存在 → `404`（无响应体）。

### 7.4 三种典型用法

**用法 1：直接取流播放**

```text
GET /getSrc?isMediaSrc=true&crudeSrc=<urlencode(原始资源描述串)>
```

把返回的 URL 当作播放地址（`link` 类型资源）交给播放器即可。

**用法 2：先问"你有没有"，再取流（自动共享）**

```text
① GET /parseSrc?src=<urlencode(资源描述串)>
   命中 → {"code":2000,"data":"<服务端本地可用的资源描述串（local/localCache）>"}
   未命中 → {"code":4004,...}

② GET /getSrc?isMediaSrc=true&parsedSrc=<上一步返回的 data>
```

musicxx客户端播放"本机没有文件"的歌曲时，会遍历可用设备并发请求 `/parseSrc`（**整体超时 3 秒**，最快成功者胜出），成功后把该设备 `/getSrc` 的链接当作播放地址——这就是"自动共享"。

**用法 3：取封面/图片**

```text
GET /getSrc?isMediaSrc=false&parsedSrc=<urlencode(封面资源描述串)>
```

（远程控制页面显示对方封面时就走这个方式；直接把对方的图片地址拿来用可能缺少鉴权头。）

### 7.5 权限

- 需要服务端**已启用**且 `lanType == 2`（开通）——或请求来自本机；
- 还要过**统一鉴权**（5.2）：同账号直通；不同账号要授权密令，或者由本机用户对这一次请求点一次「允许」；
  客户端把 `sign` 拼进 `/getSrc`、`/parseSrc` 的链接（5.3），同账号设备才不会弹窗；
- `lanType` 这个“允许资源输出”的开关与“谁在问”是两件事，「公开」档不放宽它。

---

## 8. `GET /parseSrc`：本地命中探测

**作用**：不做网络解析，只回答"这个资源在本机是否有**可直接播放的本地/缓存文件**"。用于决定"要不要找这台设备共享"。

```text
GET /parseSrc?src=<urlencode(资源描述串)>
```

响应：

```json
{ "code": 2000, "data": "<资源描述串：服务端本机可用的 local/localCache 源>", "tip": "" }
```

| 情况 | 返回 |
| --- | --- |
| 命中本地文件或媒体缓存 | `code=2000`，`data` 为本地可用资源描述串 |
| 未命中 | `code=4004`（NotFoundError） |
| 参数为空 | `code=4010`（ValueHiatusError） |

服务端行为要求：查缓存时**不要**再把请求转问其他设备（避免 A→B→C 链式询问与超时叠加）。

---

## 9. `POST /control`：远程控制指令

### 9.1 调用约定

```http
POST /control?sign=<md5> HTTP/1.1
Host: 192.168.1.20:34567
Authorization: Bearer musicxx_...     # 不同账号的设备用令牌（同账号可以不写）
Content-Type: application/json

{ "id": 100 }
```

- 请求体必须是 JSON 对象，且**包含整数 `id`**（指令 ID）；其余字段由指令定义。
- `sign` 在 **URL 查询串**里（见 5.3），令牌四种写法见 5.4；两者至少一个（同账号或令牌）。
- 响应（所有指令统一）：

| 情况 | 返回 |
| --- | --- |
| 执行成功 | `{"code":2000,"data":"","tip":""}` |
| `id` 未知 | `{"code":4004,...}` |
| 参数缺失 / 类型不符 / 执行失败 | `{"code":4010,...}` |
| 鉴权不通过 | `{"code":4001,"data":{"deny":"needToken","message":"…","how":"…"}}` |
| 服务未启用（且不是本机请求） | HTTP `404`（不返回响应结构） |
| `id` 缺失或不是整数 | `{"code":4010,...}` |

> **参考实现的答复码修正**：`Play`(100) / `Pause`(101) / `SwitchPrevSong`(102) /
> `SwitchNextSong`(103) / `SetCurrent`(104) / `SetPlaylistLoopMode`(105) 以前做完了事却回 `4010`，
> 现在参数合法时统一回 `2000`；`SetCurrent` 与音量的 `percent`、`SetSpeed` 的 `speed` 接受整数
> （`{"percent":1}` 不再被当成非数字），`SetPlaylistLoopMode` 的 `mode` 也接受模式名
> （`Order` / `Only` / `RealRand` / `SimulateRand` / `SimulateRandReflush`）。旧客户端本来就不看这几条的
> 答复，因此不影响兼容；自己实现服务端时请直接按上表回 `2000`。

### 9.2 指令总表

| id | 名称 | data 字段 | 说明 | 最低版本 |
| --- | --- | --- | --- | --- |
| 21 | `SetSong` | `song`、`position?` | 播放歌曲（单个对象或数组） | 4 |
| 22 | `SetNetPlaylist` | `pid`、`song?`、`position?` | 播放**在线**歌单，可指定从哪首开始 | 4 |
| 23 | `SetTempPlaylist` | `playlist?`、`songlist?`、`song?`、`position?` | 用"歌单信息 + 歌曲数组"构造临时队列并播放 | 4 |
| 24 | `SetLyric` | `lyric`、`lyricSrc`、`ssong`、`slist` | 远程换歌词 / 调整歌词时间 | 5 |
| 25 | `AddPlaylist` | `songlist` | 追加歌曲到播放列表（"下一首"语义） | 6 |
| 26 | `InviteListenTogether` | — | 同步播放邀请（走 `/listenTogether`） | 10002 |
| 27 | `InviteListenTogetherReply` | — | 同步播放邀请回执（走 `/listenTogether`） | 10002 |
| 28 | `SetPlaylistSort` | `sort_type`、`sort_reverse`、`songlist?` | 调整播放列表排序方式/顺序 | 10003 |
| 31 | `SetTempThemeMode` | `useNight`(bool) | 临时切换夜间模式 | 5 |
| 41 | `SetAppVolume` | `percent`(**小数** 0~1) | 应用内音量 | 5 |
| 42 | `SetSystemVolume` | `percent`(**小数** 0~1) | 系统音量 | 5 |
| 43 | `SetSpeed` | `speed`(**小数** 0.25~8) | 播放速度（写入对方设置） | 9 |
| 50 | `AppExit` | — | 退出对方应用（对方弹 3 秒确认倒计时） | 6 |
| 51 | `AppForegroundOrBackground` | — | 切换对方前后台（确认倒计时） | 6 |
| 100 | `Play` | — | 播放 | — |
| 101 | `Pause` | — | 暂停 | — |
| 102 | `SwitchPrevSong` | — | 上一曲 | — |
| 103 | `SwitchNextSong` | — | 下一曲 | — |
| 104 | `SetCurrent` | `percent`(**小数** 0~1) | 跳转进度（按比例） | — |
| 105 | `SetPlaylistLoopMode` | `mode`(**整数** 1~5) | 循环模式 | 10001 |
| 106 | `SetTempSpeed` | `factor`(数字>0) | **临时**变速：在对方当前速度上乘 `factor`，不写入设置 | 10004 |
| 107 | `RecoverTempSpeed` | — | 结束临时速度调整，恢复调整前的速度 | 10004 |

### 9.3 指令明细

#### 21 `SetSong` —— 播放歌曲

```json
{ "id": 21, "song": { ...歌曲对象... }, "position": 30000 }
```

- `song` 可以是单个对象，也可以是**数组**。
- 对方行为：
  1. 在当前播放列表里按**音频源**查找这首歌（不是按 `sid`）：
     - 找到 → 切过去播放（不改播放列表）；
     - 没找到 → 先执行"追加到播放列表"（插入到下一首、去重、必要时复制对象），再播放。
  2. `song` 是数组时：数组内歌曲会被加入/重排到下一曲，数组第一首作为播放目标。
  3. `position`（毫秒，可选）：播放开始且拿到总时长后跳转到该位置。

#### 22 `SetNetPlaylist` —— 播放在线歌单

```json
{ "id": 22, "pid": 123456, "song": { ... } , "position": 30000 }
```

- `pid` 是**对方账号能访问的在线歌单**。
- 对方加载歌单内容后**整体替换播放队列**，并从 `song`（默认取歌单第一首）开始播放。
- 歌单加载失败时回退为"直接播放 `song`"。

#### 23 `SetTempPlaylist` —— 播放临时歌单

```json
{ "id": 23,
  "playlist": { ...歌单对象（变体 A）... },
  "songlist": [ { ...歌曲对象... } ],
  "song": { ... },
  "position": 30000 }
```

- `playlist` 可省略或为 `null`（对方会自行构造临时队列）。
- `songlist` 是播放队列内容；`song` 是可选的"从哪首开始"。
- 无论 `playlist.pid` 是什么，对方都会把它当**临时队列**处理（不会误写回真实歌单）。
- 这是"把本机歌单推给对方播放"的推荐指令（本地歌单、他人分享的歌单都用它）。

#### 24 `SetLyric` —— 远程换歌词

```json
{ "id": 24,
  "lyric": { ...歌词对象... },
  "lyricSrc": "<资源描述串：歌词来源>",
  "ssong": { ...歌曲对象... },
  "slist": { ...歌单对象（变体 A）... } }
```

四个字段缺一个即整体失败（返回 4010）。

#### 25 `AddPlaylist` —— 追加到播放列表

```json
{ "id": 25, "songlist": [ { ...歌曲对象... } ] }
```

语义与 UI 的"添加到播放列表"一致：插入到当前歌曲的**下一首**，按音频源去重，已存在的曲目复用。

#### 28 `SetPlaylistSort` —— 调整排序

```json
{ "id": 28, "sort_type": 200, "sort_reverse": 0, "songlist": [ { ...新顺序... } ] }
```

- `sort_type` / `sort_reverse` **总是**尝试应用（未知 `sort_type` 视为"未指定"）。
- `songlist`（新的播放队列顺序）**只在 `sort_type == 200`（自定义排序）时生效**；其它排序方式带着顺序没有意义。
- 对方**只调整自己的播放队列**：
  - 歌单本体（本地歌单 / 自己的在线歌单）的排序方式与歌曲顺序**都不写回**（也不向服务器提交）；
    要改歌单自己的排序用能力 `musicxx.songlist.update` 的 `sort` / `sortReverse`；
  - 临时队列、别人的歌单同样只改队列。
- 应用后对方的播放队列会变化，从而把新的 `songlist` + `playlistInfo` 事件推回来，两台设备的状态最终一致。

#### 31 `SetTempThemeMode`

```json
{ "id": 31, "useNight": true }
```

#### 41 / 42 音量

```json
{ "id": 41, "percent": 0.8 }   // 应用内音量
{ "id": 42, "percent": 0.5 }   // 系统音量
```

`percent` 必须是小数；取值范围 0~1。

#### 43 `SetSpeed` / 106 `SetTempSpeed` / 107 `RecoverTempSpeed`

```json
{ "id": 43,  "speed": 1.5 }     // 设置播放速度（写入对方设置，重启后仍生效）
{ "id": 106, "factor": 2.0 }    // 临时加速：当前速度 × 2.0
{ "id": 107 }                   // 松开按钮：恢复调整前的速度
```

- 长按"上一曲/下一曲"临时减速/加速应当使用 106/107，**不要**用 43 代替（会把临时速度写进对方设置）。
- 106 的 `factor` 是**乘数**：上一曲常用 `0.5`（减速），下一曲常用 `2.0`（加速）。
- 备用方案（对方版本较旧或拒绝 106）：退回用 43 发 `当前速度 × factor`（并把结果钳制在 0.25~8），松开按钮时用长按前的速度再发一次 43 还原。

#### 104 `SetCurrent`

```json
{ "id": 104, "percent": 0.42 }
```

按**比例**跳转（不是毫秒）。客户端应保证 `0 <= percent <= 1`；对方总时长未知时不要发送。

#### 50 `AppExit` / 51 `AppForegroundOrBackground`

- 两者都会在对方设备上弹出 **3 秒确认倒计时**（用户可取消）。
- 因此"返回 `2000`"只代表**已受理**，不代表已经执行。
- 51 的行为：对方在前台 → 隐藏到后台；不在前台 → 回到前台。

### 9.4 播放队列语义（容易混淆，务必区分）

| 指令 | 对播放队列的影响 |
| --- | --- |
| `SetSong` | **不替换队列**：在当前队列里播这首歌（没有就追加进去） |
| `AddPlaylist` | 只做插入（加到下一首） |
| `SetNetPlaylist` / `SetTempPlaylist` | **整体替换队列**（改变对方的当前播放列表） |
| `SetPlaylistSort` | 只调整队列的**顺序/排序方式**，不改写歌单本体 |

另外：播放顺序的随机属于**播放模式**（循环模式），不会改写歌单顺序；远程排序也不会改写歌单本体的顺序（见 9.3 的 28）。

---

## 10. `WS /connectEvent`：播放状态事件

### 10.1 握手

```text
ws://192.168.1.20:34567/connectEvent?sign=<md5>
ws://192.168.1.20:34567/connectEvent?token=musicxx_...     # 不同账号用令牌（也可以两个都给）
```

- 必须是标准 WebSocket 升级请求；若不是升级请求，服务端返回 `{"code":4024}`（Deprecated）响应结构。
- 鉴权与 `/control` 同一道门，但**握手不弹窗**：没有身份时返回 `{"code":4001}` 响应结构（不升级）；
  不同账号的设备先调 `GET /auth/token`（那一步可以弹）拿到令牌，再用 `?token=` 连。
- 升级成功后，服务端**立即推送一份完整快照**（顺序见 10.4），之后按变化推送。

### 10.2 消息封装与心跳

每条消息是文本帧，内容为 JSON：

```json
{ "cmd": 12, "data": "<字符串或 null>" }
```

- `cmd`：事件 ID（整数）。
- `data`：字符串。可能本身是 JSON 文本，也可能是标量文本（`"123456"`、`"true"`、`"null"`）。
  - 服务端发送时该字段**始终存在**，无数据时为 `null`（例如心跳 `{"cmd":2,"data":null}`）；
  - 客户端发送时可省略该字段（`{"cmd":2}` 即可）。
- 心跳：
  - 服务端每 **1 秒**推送 `{"cmd":2}`，并清理超过 10 秒没有消息的连接。
  - 客户端应至少每 10 秒发一次消息（推荐也用 `{"cmd":2}` 每秒应答）；统计"多久没收到服务端消息"，超过 10 秒即可判为断线并重连。
- 服务端心跳检查失败会直接关闭连接；客户端断开后服务端清理该连接。

### 10.3 事件表（服务端 → 客户端）

| cmd | 名称 | data 格式 | 触发时机 |
| --- | --- | --- | --- |
| 1 | Undefined | — | 未知 |
| 2 | heartbeatCheck | 无 | 每秒心跳 |
| 11 | playerState | `"1"`~`"4"`（见 4.6） | 播放状态变化 |
| 12 | song | 歌曲对象 JSON | 当前歌曲变化 |
| 13 | loadingMediaSrc | `"true"` / `"false"` | 正在加载/缓冲音源变化 |
| 14 | duration | `"215000"`（毫秒） | 总时长变化 |
| 15 | current | `"30000"`（毫秒） | 播放进度变化（高频） |
| 16 | songlist | `[歌曲对象, ...]` JSON 数组 | 当前播放列表变化 |
| 17 | lyric | 歌词对象 JSON；无歌词时 `"null"` | 当前歌词变化 |
| 18 | lyricSelectShowIndex | `"12"`（当前高亮行下标，无效为 `-1`） | 歌词高亮行变化 |
| 19 | lyricSrc | 资源描述串；无则 `"null"` | 歌词来源变化 |
| 20 | isNightTheme | `"true"` / `"false"` | 夜间模式变化 |
| 21 | appVolume | `"0.8"`（0~1） | 应用内音量变化 |
| 22 | systemVolume | `"0.5"`（0~1） | 系统音量变化 |
| 23 | speed | `"1.25"` | 播放速度变化 |
| 24 | playlistLoopMode | `"1"`~`"5"`（见 4.6） | 循环模式变化 |
| 25 | playlistInfo | 歌单对象（变体 B）JSON | 播放列表信息（排序方式）变化 |
| 26 | chorus | 副歌（歌曲高潮段）结果 JSON；无结果时 `"null"` | 副歌分析完成 / 换歌清空 |

副歌结果（`chorus` 事件 `data` 的内容，**时间为毫秒**）：

```json
{ "sections": [ { "start": 45200, "end": 78600, "confidence": 0.82,
                  "energy": 0.71, "repeat": 3, "similarity": 0.68 } ],
  "totalDuration": 215000,
  "analyseTimeMs": 12 }
```

- `sections[].start` / `end`：区段起止（毫秒）；`repeat`：该段出现次数；`similarity`：与副歌模板的相似度（`0` 表示"没找到重复段落"的低可信度结果）；`confidence`：置信度。
- 解析时至少要有 `sections`，否则视为无结果；缺失的其它字段按 0 处理。
- 无结果（未分析 / 未启用 / 该歌曲不支持）时发送 `"null"`，客户端应清除进度条上的标记。
- 收到 `song`（换歌）时应先清掉旧标记，等对方分析完成后会再推一次。

### 10.4 初始快照顺序

连接建立后依次推送：

```text
song(12) → playerState(11) → loadingMediaSrc(13) → duration(14) → current(15)
→ songlist(16) → playlistInfo(25) → chorus(26)
→ lyric(17) → lyricSelectShowIndex(18) → lyricSrc(19)
→ isNightTheme(20) → appVolume(21) → systemVolume(22) → speed(23) → playlistLoopMode(24)
```

客户端据此完成一次完整初始化，**不需要**额外用 `/control` 查询状态。

### 10.5 客户端处理建议

- 收到任何消息都算"连接活着"（刷新心跳计时）。
- `current`（进度）事件很频繁：UI 侧建议"本地预览值 + 约 300ms 回弹"，避免用户拖动时被远端进度覆盖。
- 收到 `songlist` 时替换本地镜像列表；**不要**把它当作要写回的歌单（对方才是权威）。
- 收到 `playlistInfo` 后更新镜像的 `sort_type` / `sort_reverse`；只有 `sort_type == 200` 才允许拖拽。
- 断线处理：丢弃旧连接 → 回到"已断开"状态 → 允许重连；**不要**在断线时销毁页面状态（否则重连成功也刷不出界面）。
- 不认识的事件 ID 直接忽略（不要报错退出），以便兼容未来版本。

---

## 11. 多人同步播放（Listen Together）

### 11.1 拓扑与角色

```mermaid
flowchart TB
    H["主机 Host（创建者）"]
    M1["成员 1"]
    M2["成员 2"]
    M1 -- "WS 主动连接 /ws/listenTogether" --> H
    M2 -- "WS 主动连接 /ws/listenTogether" --> H
    H -- "广播状态 / 转发成员变更" --> M1
    H -- "广播状态 / 转发成员变更" --> M2
```

- 房间 ID（`groupId`）建议形如 `<主机安装ID>_<创建时刻毫秒>`。
- **主机是唯一基准**：歌曲、进度、播放状态、歌单、循环模式、速度都以主机为准。
- 成员也可以操作播放（成员 → 主机 → 其他成员）。
- 成员之间**不建立连接**，成员列表只用于展示。
- 主机离开 = 解散房间；成员离开 = 通知主机（主机转发给其他人）。

### 11.2 邀请协议（HTTP `POST /listenTogether`）

**专用路由**：**不过统一鉴权门、也不看 `ctrlType`**——邀请属于“请求加入”，跨账号本来就有自己的确认弹窗，
是否接受由被邀请方决定；`/ws/listenTogether` 同理（只看 `groupId` / `clientId`）。

#### 邀请（邀请方 → 被邀请方）

```http
POST /listenTogether
Content-Type: application/json

{ "id": 26, "invite": "<邀请载荷的 JSON 字符串>" }
```

> 注意：`invite` 是**JSON 字符串**（对载荷对象再做一次 `jsonEncode`），不是嵌套对象。

邀请载荷字段：

| 字段 | 说明 |
| --- | --- |
| `inviteId` | 邀请唯一 ID，建议 `<邀请方安装ID>-<毫秒>-<序号>`，用于去重与关联回执 |
| `groupId` | 房间 ID |
| `hostClientId` | 主机安装 ID |
| `hostAddr` | 主机地址（接收方优先用 TCP 实际来源地址覆盖它） |
| `hostHttpPort` | 主机 HTTP 端口 |
| `hostName` | 主机账号昵称（可空） |
| `hostViewName` | 主机设备显示名（可空） |
| `inviterViewName` | 邀请方设备显示名（可空） |
| `inviterClientId` | 邀请方安装 ID（用于识别"自己邀请自己"） |
| `inviterHttpPort` | 邀请方 HTTP 端口（回执时用） |
| `sign` | 邀请方账号签名（同账号自动加入用；未登录时不带） |

**响应**：`data` 是**回执载荷的 JSON 字符串**（对方的处理结果）：

```json
{ "code": 2000,
  "data": "{\"inviteId\":\"...\",\"clientId\":\"...\",\"accepted\":false,\"reason\":\"waitingConfirm\",\"viewName\":\"平板\"}",
  "tip": "" }
```

回执字段：`inviteId`、`clientId`（处理方安装 ID）、`accepted`（bool）、`reason`、`viewName`（处理方设备名）。

`reason` 取值：

| reason | 含义 |
| --- | --- |
| `autoJoin` | 同账号，已自动加入 |
| `switched` | 同账号，已放弃本机的空房间并加入 |
| `alreadyJoined` | 已经在该房间（重复邀请） |
| `confirmJoin` | 用户手动确认后加入 |
| `waitingConfirm` | 已收到，等待用户在本机确认（确认/拒绝后会**再回执一次**） |
| `rejected` | 用户拒绝 |
| `inOtherGroup` | 本机已在其他同步播放房间 |
| `joinFailed` | 接受后加入失败 |
| `ignored` | 未处理（例如广播给多台设备的、非同账号邀请） |

#### 用户事后确认/拒绝的回执（被邀请方 → 邀请方）

```http
POST /listenTogether
{ "id": 27, "reply": "<回执载荷 JSON 字符串>" }
```

发往 `邀请的 TCP 来源地址 : inviterHttpPort`。返回 `code=2000` 表示处理成功。

#### 接收方决策规则

| 条件 | 决策 |
| --- | --- |
| 载荷非法 / 缺少 `groupId` | 忽略（不回执） |
| 邀请来自本机（`inviterClientId` == 本机安装 ID） | 忽略 |
| 已在本房间 | 回执 `accepted=true, reason=alreadyJoined` |
| 已在其它房间，且"同账号 + 本机是自建的、无成员的残留空房间" | 放弃本机房间并加入（`switched`） |
| 已在其它房间（其他情况） | 提示 + 回执 `accepted=false, reason=inOtherGroup` |
| 最近 10 秒内处理过同一 `inviteId`（重复送达） | 忽略（若已在本房间则回 `alreadyJoined`） |
| `sign` 与本机账号签名一致（同账号） | **自动加入，不弹窗**（`autoJoin`） |
| 其它 | 弹窗确认：先回 `waitingConfirm`，用户确认/拒绝后再回一次（`confirmJoin` / `rejected`） |

#### 邀请方的用户提示

已加入 / 已收到等待确认 / 已在同步播放 / 加入失败 / 拒绝了邀请；
**请求无响应**时提示"对方没有响应邀请，请确认对方已开启局域网服务且处于同一局域网"。
整体等待上限建议 **8 秒**。

### 11.3 组内 WebSocket `WS /ws/listenTogether`

```text
ws://<主机地址>:<主机端口>/ws/listenTogether?groupId=<房间ID>&clientId=<本机安装ID>
```

- 主机接受条件：本机**在房间中**、`groupId` 与本机房间一致、`clientId` 非空。
  - 不在房间 → `503`（响应体是提示文本）；
  - `groupId` 不匹配 → `403`（响应体是提示文本）。
- 只有主机接受连入（星型拓扑）。
- 连接建立后：
  1. 新成员立即发送 `memberJoin(10)`，载荷为自身信息：

     ```json
     { "clientId": "...", "addr": "192.168.1.30", "httpPort": 34567,
       "name": "账号名", "viewName": "设备名" }
     ```

  2. 主机：记录成员（**以实际 TCP 来源地址为准**，可修正自报地址）→ 把新成员信息转发给其他成员（`memberJoin`）→ 向新成员发送 `syncFull(20)` 完整状态。
- 心跳：每 10 秒发一次 `heartbeat(1)`；**60 秒**没有任何消息即视为失联（主机主动关闭并移除成员）。
- 成员与主机断线：成员侧自动重连一次；失败则结束同步播放（提示"与主机断开连接，同步播放已结束"）。

### 11.4 组内消息表

| cmd | 名称 | 方向 | data 字段 |
| --- | --- | --- | --- |
| 1 | `heartbeat` | 双向 | `{ "clientId": "..." }` |
| 10 | `memberJoin` | 成员→主机；主机→其他成员 | 成员信息（`clientId`/`addr`/`httpPort`/`name`/`viewName`） |
| 11 | `memberLeave` | 成员→主机；主机→其他成员 | `{ "clientId": "...", "groupId": "..." }` |
| 20 | `syncFull` | 主机→成员 | 完整状态（见下） |
| 21 | `songChange` | 双向（主机转发） | `{ "song": { ...歌曲对象... } }` |
| 22 | `seekProgress` | 双向 | 见下 |
| 23 | `playState` | 双向（主机转发） | `{ "isPlaying": true, "position": 30000, "timestamp": 1730000000000, "speed": 1.0 }` |
| 24 | `playlistChange` | 双向（主机转发） | `[ { ...歌曲对象... } ]` |
| 25 | `lyricChange` | 保留 | 可忽略（歌词随歌曲变化自动加载） |
| 26 | `loopModeChange` | 双向（主机转发） | `{ "mode": 1 }` |
| 27 | `speedChange` | 双向（主机转发） | `{ "speed": 1.25 }` |
| 28 | `requestSyncFull` | 成员→主机 | 无（请求重发 `syncFull`） |
| 30 | `inviteMember` | 保留 | 可忽略（新成员自行连接主机） |
| 50 | `ntpTimeSync` | 保留（旧粗同步） | 忽略 |
| 51 | `ntpClockSyncRequest` | 成员→主机 | `{ "clientId": "...", "clientSendTime": 1730000000000, "rttMs": 12 }` |
| 52 | `ntpClockSyncResponse` | 主机→成员 | `{ "clientSendTime": ..., "serverReceiveTime": ..., "serverSendTime": ... }` |
| 60 | `lowLatencyModeUpdate` | 主机→成员 | `{ "enabled": true }` |
| 99 | `groupDismiss` | 主机→成员 | `{ "groupId": "..." }` |

**`syncFull` 的 data（主机完整状态）**：

```json
{
  "song": { ...歌曲对象... },
  "songlist": [ { ...歌曲对象... } ],
  "position": 30000,
  "timestamp": 1730000000000,
  "duration": 215000,
  "isPlaying": true,
  "lyric": { ...歌词对象... },
  "loopMode": 1,
  "speed": 1.0,
  "lowLatency": false,
  "members": [ { "clientId": "...", "addr": "...", "httpPort": 0,
                 "name": "...", "viewName": "..." } ]
}
```

- `position`：播放位置（毫秒）。播放中应从"最近采样"外推到"发送时刻"。
- `timestamp`：`position` 对应的发送时刻（主机时钟，毫秒），成员据此补偿传输延迟。
- `lowLatency`：主机当前是否处于低延迟模式（晚加入的成员靠它得知）。

**`seekProgress` 的 data**：

| 字段 | 说明 |
| --- | --- |
| `position` | 播放位置（毫秒） |
| `host` | `true` = 主机广播的权威位置 |
| `playing` | 主机是否在播放（低延迟模式才带） |
| `timestamp` | 该位置对应的发送时刻（低延迟模式才带） |
| `lowLatency` | 是否低延迟模式 |
| `speed` | 播放速率（用于外推） |

### 11.5 同步模型

#### 普通模式（默认）

- 主机每 **5 秒**广播一次 `seekProgress(position)`（仅在播放中、且不在加载时）。
- 成员收到后：与本地位置比较，**差异 > 2000ms 才跳转**；跳转目标钳制在本机媒体时长内（不超过 `时长 - 500ms`，避免越界导致"本机播放结束 → 自动下一曲"，使两台设备播放的歌曲不一致）。
- 成员按消息应用：歌曲、播放列表、播放状态、循环模式、速度。
- 加入房间收到 `syncFull` 时：先切歌（若不同源）→ 延迟 500ms 跳进度 → 延迟 600ms 应用播放状态（给媒体加载留时间）。

#### 低延迟模式（主机开启，通过 `lowLatencyModeUpdate` 同步给成员）

要点：

1. **主机是权威**：位置广播间隔降到 **500ms**；位置从"最近一次采样"**外推**到发送时刻（采样 = 播放位置 + 采样时刻 + 速率，外推上限 2 秒）。
2. **成员以"本机收到消息的时刻"为锚点**做外推，所以**不要求两台设备的系统时钟一致**；时钟估计只用于修正"消息单程延迟"。
3. **时钟校准（NTP 四时间戳）**：成员每 4 秒发一次 `ntpClockSyncRequest`，主机回 `ntpClockSyncResponse`。成员侧：

   ```
   RTT    = (t4 - t1) - (t3 - t2)
   offset = ((t2 - t1) + (t3 - t4)) / 2      // 主机时钟 - 本机时钟
   单程延迟 ≈ 用 offset 折算 t1 到 t4 的差值；无样本时回退为 RTT / 2
   ```

   建议：滑动窗口保留 8 个样本、取 RTT 最小的 3 个求平均；样本 RTT 上限 2 秒、有效期 2 分钟。
4. **主机对成员上报的位置也做延迟补偿**：用该成员的时钟估计把"成员上报时刻"换算到本机时钟后再比较；差异 > 100ms 才跳转，随后延迟约 300ms 重新广播一次权威位置（等跳转生效）。
5. **成员端校正**（建议每 200ms 评估一次）分档：

   | 误差 | 动作 |
   | --- | --- |
   | ≤ 30ms（容差范围） | 不动；若正在速率微调且误差 ≤12ms → 恢复基准速率 |
   | 30~350ms | **速率微调**（最多 ±3%，误差越大越快，最小 0.2%，两次调整间隔 ≥600ms） |
   | ≥ 350ms | **跳转**（seek；冷却 1.5 秒、下发后 400ms 等待期） |
   | 暂停中 | 速率追赶无意义：先把速率恢复为基准；若主机仍在播放则不校正（等状态同步）；双方都暂停且误差 ≥200ms 才跳转 |

6. **跳转验证窗口**：每次跳转下发后有 2 秒验证期——位置落到目标附近（±500ms）即算生效；期间不下发新跳转、也不计失败。超时仍未生效才重试；**连续 3 次**未生效且距上次请求 ≥5 秒，才请求 `syncFull` 重同步（重同步只校正播放位置，**不要重新打开媒体**）。
7. **防回声处理**（两台设备都要做）：
   - 应用远端状态时开一个"远程同步窗口"（1.5~3 秒），窗口内本地监听器的变化不回发；
   - 记录"自己下发的跳转目标"，进度跳变命中目标时**不当作用户手动跳转**上报（否则两台设备会互相追着跳，误差越来越大）；
   - 由同步写入的速率要与"用户手动改速"区分（同步写入不回发，用户改速作为新基准广播）。
8. **同一首歌重复收到 `syncFull` / `songChange` 时不要重新打开媒体**（会先把播放器停下并重新加载媒体 → 播放位置回到 0 → 再跳到目标位置），先按音频源判断是否同一首；同源只做"同步准备 + 位置校正"。

推荐的同步参数（可按需要调整）：

| 参数 | 默认 |
| --- | --- |
| 容差范围 `tolerance` | 30ms |
| 结束速率微调的容差范围 | 12ms |
| 直接跳转阈值 | 350ms |
| 暂停时跳转阈值 | 200ms |
| 速率微调上限 | ±3% |
| 达到最大微调幅度的误差 | 40ms |
| 两次跳转最小间隔（冷却） | 1500ms |
| 跳转后等待期 | 400ms |
| 跳转生效验证上限 | 2000ms |
| 判定"跳转已生效"的误差 | 500ms |
| 两次速率调整最小间隔 | 600ms |
| 单程延迟上限 | 500ms |
| 位置参考点过期时间 | 30000ms |
| 连续跳转失败触发重同步的次数 | 3 |
| 两次重同步请求最小间隔 | 5000ms |
| 进度采样/广播周期 | 250ms |
| 成员校正评估周期 | 200ms |
| 普通模式广播间隔 | 5000ms |
| 低延迟模式广播间隔 | 500ms |

### 11.6 参与同步播放的实现清单

- [ ] 实现 `POST /listenTogether` 的 `InviteListenTogether(26)` 与 `InviteListenTogetherReply(27)`。
- [ ] 实现 `WS /ws/listenTogether` 客户端：连接 → `memberJoin` → 心跳（10 秒）→ 应用 `syncFull`。
- [ ] 至少处理：`songChange` / `playState` / `seekProgress` / `playlistChange` / `loopModeChange` / `speedChange` / `memberLeave` / `groupDismiss`。
- [ ] 做防回声处理；（可选）实现低延迟校正。
- [ ] 若要**当主机**：广播位置、转发成员变更、响应 `requestSyncFull`、超时清理成员、发送 `groupDismiss`。

---

## 12. `/mcp` MCP 服务

- 传输：**Streamable HTTP**（MCP 规范）。
- 方法：`POST`（消息）、`GET`（SSE 事件流）、`DELETE`（结束会话）、`OPTIONS`（预检）。
- 会话：首个 `initialize` 请求不带会话头，响应头返回 `mcp-session-id`；后续请求必须带上该头。服务端为每个会话创建独立的传输实例。
- 地址：`http://<设备IP>:<端口>/mcp`（端口与共享服务相同）。
- CORS 全开（`Access-Control-Allow-Origin: *`、`Access-Control-Allow-Credentials: true`、暴露 `mcp-session-id`）；DNS rebinding 保护关闭。**安全边界 = 网络边界 + 统一鉴权门（5.2）**：`OPTIONS` 预检不判定，`POST` / `GET` / `DELETE` 要先拿到本机 / 公开档 / 令牌 / 同账号 / 弹窗授权之一。

工具列表（工具名固定）：

| 工具 | 作用 |
| --- | --- |
| `GetMediaInfo` | 当前媒体信息：标题/歌手/专辑/总时长/当前进度/播放状态/循环模式/速度/应用内音量/媒体文件名/音频格式/采样率/码率 |
| `GetCurrentLrc` | 当前歌词（标准 LRC 文本） |
| `GetCurrentEnhancedLrc` | 当前歌词（增强 LRC，可能含逐字时间） |
| `GetPlaylistSongs` | 当前播放列表内容 |
| `GetMineSonglists` | 我的歌单列表（本地 + 在线） |
| `GetSonglistContent` | 按 `pid` + `type`（`local`/`net`）读取歌单内容 |
| `PlayTheSonglist` | 按 `pid` 播放歌单（可选 `songName` 指定歌曲） |
| `SetCurrentPlaybackPosition` | 跳转进度：`position`（毫秒）或 `percent`（0~1），二选一 |
| `MediaPlayOrPause` | 播放 / 暂停 / 切换（`operator`: `play`/`pause`） |
| `MediaSwitch` | 上一首 / 下一首（`operator`: `previous`/`next`） |
| `MediaPlayByInfo` | 按名称/歌手等信息匹配播放记录并播放（`info`） |
| `SetSpeed` | 设置播放速度（0.25~8） |
| `SetAppVolume` | 设置应用内音量（0~1） |
| `SetPlayLoopMode` | 设置循环模式（枚举名：`Order`/`RealRand`/`Only`/`SimulateRand`/`SimulateRandReflush`） |
| `SetTimedPlaybackStop` | 设置定时停止：`duration`（秒，1~86400）、`enableStopAfterFinish`、`enableSleepMode`、`exitWhenStop` |
| `RemoveTimedPlaybackStop` | 取消定时停止 |
| `SwitchForegroundBackground` | 切换前后台（`operator`: `foreground`/`background`） |
| `GetAudioSpectrum` | 音频频谱与响度：按时间输出每行"时间 + 响度 + N 个频带"；参数 `path`/`start`/`duration`/`bandCount`/`frameStep`/`unit`(`db`/`raw`) |
| `AnalyseAudioChorus` | 副歌（高潮）识别：区段起止/时长/置信度/能量/相似度/出现次数；参数 `path`/`maxSegments`/`minSegmentSeconds`/`maxSegmentSeconds`/`segmentSimilarity`/`includeStructure` |
| `AnalyseImageMainColors` | 图片主色调（4 主色 + 4 亮色 + 4 暗色，`#RRGGBB`）：参数 `path` 或 `url`，都不给则取当前歌曲封面 |

注意：

- 频谱/副歌取色只支持**本地文件与媒体缓存**（网络歌曲需要已有本地缓存）。
- 工具返回文本（不是结构化业务对象）；参数 schema 对范围做基础校验。
- 目录读取（`GetPlaylistSongs` 等）在"还没播放过任何媒体"时返回提示文本，而不是错误。

---

## 13. 其它路由

| 路由 | 说明 |
| --- | --- |
| `/share/<id>[/相对路径]` | **注册式静态文件服务**（见 13.1）：只读 GET / HEAD，支持 Range；文件按 id 取，目录挂在 `/share/<id>/` 下且相对路径不许穿出挂载点；route id 随机且就是权限，非本机还要求「共享与控制」开着 |
| `/ws/overlayWindow` | 桌面端"悬浮歌词窗口"进程 / 安卓悬浮窗与主程序之间的内部通道。**不属于局域网共享协议**，第三方无需实现；**只接受本机来源**（回环或本机自己的网卡地址，其它回 403）；未启动悬浮窗时返回 200 + 文本提示 |
| `/ws/controlEvent` | 预留路由，**未实现**（会落到 404） |
| `/proxy` | 预留的 HTTP 代理入口，**未实现**（返回成功但什么都不做），请勿依赖 |

### 13.1 `GET /share/<id>[/相对路径]`（本机文件对外下载）

服务端先用 `musicxx.net.file.share.register`（本机 CLI / MCP / 链接都可以）把一个文件或目录登记下来，
拿到 `http://<ip>:<port>/share/<id>`（局域网地址在返回的 `lanUrls` 里）。

| 项 | 值 |
|---|---|
| 方法 | `GET` / `HEAD`（其它 405） |
| 文件项 | `/share/<id>` 给文件（末尾多一个 `/` 也一样）；`Range` 206 + `Content-Range`，越界 416 + `bytes */<长度>` |
| 目录项 | 目录挂在 `/share/<id>/<相对路径>` 下；`/share/<id>/` 给索引（HTML，`?format=json` 给结构化列表） |
| 越界 | 相对路径逐段解码后，`..`、带分隔符的段、绝对路径一律拒绝；归一化后必须仍在挂载目录内（符号链接指出去也拒绝）→ 403 |
| 附件 | 注册时 `download: true` 或请求时 `?download=1` → `Content-Disposition: attachment` |
| 失效 | 注册时 `ttlSeconds` 到期 / `musicxx.net.file.share.unregister` / 应用退出（不落库） |

协议上没有账号校验：**拿到链接就能下**，与“分享链接”一个性质。

---

## 14. 自定义客户端开发指南

### 14.1 最小可用流程

```text
1. 发现：mDNS 浏览 `_boolxx-service._udp`，读取 TXT（cid/httpPort/uid/ver/...）
        （没有 mDNS 能力时，也可让用户手填 IP:端口；注意端口默认是随机的）
2. 校验：GET http://<ip>:<port>/active → 解析设备信息，确认 version 达标
3. 鉴权：sign = MD5_HEX("KIMNIUNZ7WI7UVTAYP7" + 本机 uid)     ← 未登录用 -1
        （不同账号：先 GET /auth/token 拿一把令牌，或由本机用户对那一次请求点「允许」；
         拿到令牌后用 Authorization: Bearer <令牌>，之后的请求不再依赖 sign）
4. 控制：POST /control?sign=...  {"id": 100} / {"id": 103} / ...
5. 订阅：WS /connectEvent?sign=...   处理事件（1 秒心跳）
6. 取流（可选）：GET /parseSrc?src=... → GET /getSrc?...
7. 同步播放（可选）：POST /listenTogether + WS /ws/listenTogether
```

### 14.2 示例代码

**Python：读设备信息并控制下一曲**

```python
import hashlib, json, urllib.request

KEY  = "KIMNIUNZ7WI7UVTAYP7"
uid  = 10086                       # 未登录请用 -1
sign = hashlib.md5((KEY + str(uid)).encode()).hexdigest()
base = "http://192.168.1.20:34567"

# 设备信息
env = json.loads(urllib.request.urlopen(f"{base}/active", timeout=3).read())
info = env["data"]                 # 未开启共享时是 ""
print(info["viewName"], info["version"], info["httpPort"])

def control(cmd_id, **data):
    body = json.dumps({"id": cmd_id, **data}, ensure_ascii=False).encode()
    req = urllib.request.Request(f"{base}/control?sign={sign}", data=body,
                                 headers={"Content-Type": "application/json",
                                          # "Authorization": f"Bearer {token}",  # 不同账号时带令牌
                                          })
    return json.loads(urllib.request.urlopen(req, timeout=5).read())

print(control(103))                       # 下一曲
print(control(104, percent=0.5))          # 跳到 50%（小数！）
print(control(105, mode=1))               # 顺序循环（整数！）
print(control(41, percent=0.8))           # 应用内音量
```

**Python：订阅事件**

```python
import websocket                          # pip install websocket-client

ws = websocket.create_connection(f"ws://192.168.1.20:34567/connectEvent?sign={sign}")
while True:
    msg = json.loads(ws.recv())
    cmd, data = msg["cmd"], msg.get("data") or ""
    if cmd == 2:
        ws.send(json.dumps({"cmd": 2}))    # 心跳应答
    elif cmd == 12:
        song = json.loads(data)            # 歌曲对象
        print("now:", song["name"], "-", song["artist"])
    elif cmd == 15:
        print("position(ms):", int(data))
```

**JavaScript（Node）：取流地址**

```javascript
const params = new URLSearchParams({
  isMediaSrc: "true",
  crudeSrc: '{"type":"myid","fileName":"song.flac","hash_md5":"7d4b..."}123456789',
});
const url = `http://192.168.1.20:34567/getSrc?${params}`;   // 可直接交给 <audio src>
```

### 14.3 能力分级

| 级别 | 需要实现 | 效果 |
| --- | --- | --- |
| L0 发现 | mDNS 浏览 + `/active` | 列出设备、显示"可用 / 待确认" |
| L1 控制 | `sign` 或授权密令 + `/control`（100/101/102/103/104/105/41/42/43） | 基本遥控 |
| L2 订阅 | `/connectEvent` + 心跳 + 事件表 | 实时显示进度、歌词、封面 |
| L3 共享 | `/parseSrc` + `/getSrc` | 自动共享播放、取封面 |
| L4 同步播放 | `/listenTogether` + `/ws/listenTogether` +（可选）同步校正 | 多人同步 |
| L5 被共享 | 实现 3.5、15 节（本机当作服务端） | 对外提供媒体与远程控制 |

### 14.4 常见坑清单

1. **端口是随机的**：必须使用 TXT/`/active` 里给出的 `httpPort`，不要假设固定端口。
2. **TXT 可能过期**：判定"无权限"之前先打一次 `/active`。
3. **数字类型**：`percent`/`speed` 必须是小数，`mode`/`sort_type`/`position` 必须是整数（见 4.7）。
4. **`sign` 在查询串**，且必须用**自己的 uid** 计算；未登录用 `-1`。不同账号先 `GET /auth/token` 拿令牌，
   之后带 `Authorization: Bearer <令牌>`（`sign` 只是同账号标记，不是凭据）。
5. **`/connectEvent` 心跳双向**：1 秒一次 `{"cmd":2}`，10 秒没有任何消息即断线。
6. **同一首歌不要反复重开媒体**：按 `audio` 判同曲；`sid` 只在本机有效。
7. **`/getSrc` 是流**：不要按 JSON 解析；带 Range 会返回 206。
8. **未知事件要忽略**，未知指令对方返回 `4004`。
9. **本机回环绕过门控**：从 `127.0.0.1` 访问时不要求"服务已启用"，调试时别把"本机通"当成"局域网通"。
10. **图片要走 `/getSrc?isMediaSrc=false`**：直接使用对方的图片地址可能缺少鉴权头。

### 14.5 调试建议

- 先 `GET /active` 确认连通与版本，再 `POST /control` 发 `{"id":100}`，最后接 WebSocket。
- 收到 `4001` = 鉴权不通过（看 `data.deny`：`needToken` 要带令牌、`askDenied`/`askTimeout` 是本机用户没允许、
  `serviceDisabled` 是对方没开局域网服务）；收到 `4004` = 对方不认识该指令（检查版本）；收到 `4010` = 参数类型/缺失问题（重点看 4.7）。
- WebSocket 收不到事件时：先确认心跳是否正常收发（每 1 秒应有一次 `cmd=2`）。

---

## 15. 自定义服务端开发指南

目标：让 musicxx（或其它遵循本协议的实现）能**发现你**、**控制你**、**从你这里取媒体数据**、**邀请你加入同步播放**。

### 15.1 被发现（必需）

- [ ] 广播 `_boolxx-service._udp`，SRV 端口 = 你的 HTTP 端口。
- [ ] TXT 至少填 `cid` 与 `httpPort`；建议补齐 `appTypeId`（想要跟旧版本互通再加 `appType`=1）、`appTypeName`、`ver`、`uid`、`name`、`viewName`、`plat`、`lanType`、`ctrlType`。
- [ ] 提供 `GET /active`（第 6 节），响应为统一响应结构，`data` 是设备信息对象。
- [ ] 设备信息变化时重新注册 mDNS 服务（TXT 不可改）。

### 15.2 被控制（`/control` + `/connectEvent`）

- [ ] 解析查询串里的 `sign` 与请求里的令牌，按自己的权限策略放行（建议与 5.2/5.3/5.4 同语义）。
- [ ] 实现 `POST /control`：解析请求体 JSON 里的 `id`，逐条实现指令；成功 `2000`、参数错误 `4010`、未知 ID `4004`。
- [ ] 实现 `WS /connectEvent`：
  - 校验 sign 后升级；
  - 升级成功后**立刻**推送一份完整快照（建议按 10.4 的顺序，兼容性最好）；
  - 每 1 秒推送 `{"cmd":2}` 心跳；
  - 状态变化时推送对应事件（表见 10.3）；
  - 客户端 10 秒无消息即断开。
- [ ] 若要支持"从你这里获取媒体数据播放"，还需实现下一节。

### 15.3 被共享（`/parseSrc` + `/getSrc`）

- [ ] `GET /parseSrc?src=<资源描述串>`：命中本地/缓存 → `{"code":2000,"data":"<本地资源描述串>"}`；否则 `4004`。
- [ ] `GET /getSrc?...`：按 7.2 的分支返回数据流；**必须支持 Range**（否则很多播放器拖动进度会失败）。
- [ ] 处理完成或连接被中断时，正确关闭响应、释放上游资源与取消令牌。

### 15.4 同步播放

- [ ] **主机**：接受 `WS /ws/listenTogether?groupId&clientId`；维护成员表；发送 `syncFull`；广播位置与状态；响应 `requestSyncFull`；转发成员变更；60 秒失联清理；实现 `/listenTogether` 的邀请（26）与回执（27）。
- [ ] **成员**：主动连接主机；发 `memberJoin`；10 秒心跳；应用 `syncFull` 与状态消息；做防回声处理。

### 15.5 兼容性建议

- `version`（TXT `ver` 与 `/active`）决定对方会对你开放哪些 UI 能力（见 4.8）。**不要虚报版本**：否则对方会发送你不认识的指令，用户看到的是"点了没反应"。
- `uid`、`ctrlType`、`lanType` 要如实填写：对方的「可用 / 待确认」判定完全依赖它们。
- 收到不认识的事件/字段时忽略即可，不要报错退出。

---

## 16. 安全、限制与未实现项

**设计上的明确取舍（实现时请知晓）**：

1. **所有接口过同一道鉴权门**：本机直通；同账号靠 `sign`（`MD5(固定 key + uid)`，**不是安全凭据**，
   同网段能算出来冒充同账号）；不同账号要么带授权密令，要么由本机用户对那一次请求点「允许」。
   `ctrlType=3`（公开）时**任意设备都能访问**。
2. `/active`、`/help`、`/share/<id>` 不进这道门（`/active` 只回设备信息与存活，`/help` 只是接口说明，
   后者的 route id 就是权限）；
   `/getSrc`、`/parseSrc` 另外看 `lanType`（关闭 / 仅接收时不对外）。
3. `sign` 不防重放、不含时间戳；同账号的多台设备天然共享同一个 sign。
4. **令牌是全权限钥匙且不过期**：泄漏就是全部权限（装插件、写文件、改设置）；库里存明文（列表要显示与复制），
   数据库文件泄露等于密令泄露，列表里可随时删。
   令牌走明文 HTTP，同网段抓包就能拿到——不可信网络里不要开「公开」，也不要把令牌贴到公共脚本里。
5. MCP 的 CORS 全开、DNS rebinding 保护关闭；频谱/取色类工具能读取本机任意可访问文件（`path` 参数）。
   也不拦浏览器跨站请求，所以同一个局域网里的恶意网页能触发授权弹窗——用户只能靠弹窗里的来源 IP 自己认。
6. 服务监听 `0.0.0.0`；来自本机（`127.0.0.1`）的请求会绕过档位与 `lanType` 限制。

**已知未实现 / 占位**：

- `/proxy`：占位（不提供通用 HTTP 代理）。
- `/ws/controlEvent`：预留。
- 同步播放消息 `lyricChange(25)`、`inviteMember(30)`、`ntpTimeSync(50)`：保留/忽略。
- 同步播放是 **best-effort**（尽力而为）：受设备性能、网络抖动、系统休眠影响，不能当作严格的音频同步协议。

---

## 附录 A：常量与超时速查

| 项 | 值 |
| --- | --- |
| mDNS 服务类型 | `_boolxx-service._udp` |
| mDNS 扫描 / 心跳周期 | 30 秒 |
| 设备离线判定 | 7 分钟无任何通信 |
| mDNS `lost` 后清理 | 90 秒无通信 |
| 设备信息校验限流 | 每设备 30 秒 |
| 清理定时器周期 | 60 秒 |
| 事件 WS 心跳 | 1 秒（服务端推送） |
| 事件 WS 断线判定 | 10 秒无消息 |
| 同步播放心跳 | 10 秒 |
| 同步播放成员失联 | 60 秒 |
| 邀请 HTTP 等待上限 | 8 秒 |
| 授权弹窗等待上限 | 30 秒（同一来源合并，不同来源排队，上限 8） |
| 自动共享遍历（`/parseSrc`）总超时 | 3 秒 |
| 局域网请求超时（建议） | 连接 3 秒 / 发送 3 秒 / 接收 5 分钟 |
| sign 算法 key | `KIMNIUNZ7WI7UVTAYP7` |
| 服务版本（本文） | 10004 |

## 附录 B：枚举速查

| 枚举 | 取值 |
| --- | --- |
| `appType`（已弃用） | 0=未知、1=musicxx（只为兼容旧版本保留，不再增加取值） |
| `appTypeId` | 反向包名形式的应用标识：`run.bool.musicxx`（musicxx）、`run.bool.lumenxx`（lumenxx） |
| `lanType` / `lanServerType` | 1=关闭、2=开通（双向）、3=仅接收 |
| `ctrlType` / `acceptRemoteCtrl` | 2=询问（默认）、3=公开（旧值 1 读出来当成 2） |
| 播放状态 | 1=Completed、2=Play、3=Pause、4=Stop |
| 循环模式 | 1=Order、2=RealRand、3=Only、4=SimulateRand、5=SimulateRandReflush |
| 排序方式 `sort_type` | 200=自定义、300=名称、310=歌手、320=专辑、340=年份、350=大小、360=文件名、370=创建时间、380=修改时间、390=添加时间、410=时长 |
| 音质 `quality` | 0=未知、1=最低、10=标准、20=高、30=超高、40=无损、100=尽量高 |
| 资源类型 `type` | `bili`/`link`/`local`/`localCache`/`LocalCacheId`/`LocalContentUrl`/`myid`/`mylink`/`mycos`/`webdav`/`assest`/`aliDrive`/`baiduPan`/`drive115`/`subsonic`/`jellyfin`/`emby`/`Lumenxx`/`disable`/`""` |

## 附录 C：ID 速查

**控制指令（`/control` 的 `id`）**

```text
1 Undefined      21 SetSong        22 SetNetPlaylist  23 SetTempPlaylist
24 SetLyric      25 AddPlaylist    26 InviteListenTogether  27 InviteListenTogetherReply
28 SetPlaylistSort                31 SetTempThemeMode
41 SetAppVolume  42 SetSystemVolume  43 SetSpeed
50 AppExit       51 AppForegroundOrBackground
100 Play  101 Pause  102 SwitchPrevSong  103 SwitchNextSong  104 SetCurrent
105 SetPlaylistLoopMode  106 SetTempSpeed  107 RecoverTempSpeed
```

**事件（`/connectEvent` 的 `cmd`）**

```text
1 Undefined  2 heartbeatCheck
11 playerState  12 song  13 loadingMediaSrc  14 duration  15 current  16 songlist
17 lyric  18 lyricSelectShowIndex  19 lyricSrc  20 isNightTheme
21 appVolume  22 systemVolume  23 speed  24 playlistLoopMode
25 playlistInfo  26 chorus
```

**同步播放（组内 WS 的 `cmd`）**

```text
1 heartbeat  10 memberJoin  11 memberLeave  20 syncFull
21 songChange  22 seekProgress  23 playState  24 playlistChange
25 lyricChange（保留）  26 loopModeChange  27 speedChange  28 requestSyncFull
30 inviteMember（保留）  50 ntpTimeSync（保留）  51 ntpClockSyncRequest
52 ntpClockSyncResponse  60 lowLatencyModeUpdate  99 groupDismiss
```

## 附录 D：协议一致性自检清单

**作为服务端（供 musicxx 发现 / 控制 / 获取媒体数据）**

- [ ] `_boolxx-service._udp` 广播可用，TXT 字段齐全且随状态刷新。
- [ ] `GET /active` 返回统一响应结构 + 设备信息；未启用时 `data` 为空串。
- [ ] `/control` 支持全部需要的能力 ID，且返回码语义正确（2000/4004/4010/4001）。
- [ ] 数字字段类型严格（小数/整数）不导致指令被直接忽略。
- [ ] `/connectEvent` 升级后立即推送快照 + 每秒心跳；10 秒无消息断开。
- [ ] 快照与事件字段齐全（尤其 `song`/`songlist`/`playlistInfo`/`duration`/`current`）。
- [ ] `/getSrc` 支持 Range（206/416），本地/缓存/代理分支都可用。
- [ ] `/parseSrc` 只回答本机命中，不做转发询问。
- [ ] `/listenTogether` 两个 ID 都能处理，邀请响应携带回执载荷。
- [ ] `/ws/listenTogether` 校验 `groupId`，`memberJoin` → `syncFull` 流程正确。

**作为客户端（控制 musicxx）**

- [ ] mDNS 发现 + TXT 解析容错（数字字符串、默认字段）。
- [ ] 发现后立即 `/active` 校验一次；7 分钟无通信判离线。
- [ ] `sign` 计算正确（含未登录 `-1`），放在查询串。
- [ ] 指令的 `id` 与 data 字段、类型都正确；按版本门控发送。
- [ ] `/connectEvent` 双向心跳与断线重连。
- [ ] 处理 `songlist` / `playlistInfo` 作为"镜像状态"，不擅自写回。
- [ ] 进度拖动做本地预览回弹，避免被高频 `current` 覆盖。
- [ ] 不认识的事件/字段忽略而不是报错。
- [ ] 同步播放邀请/回执的载荷为 JSON 字符串，回执发往 `来源地址:inviterHttpPort`。
