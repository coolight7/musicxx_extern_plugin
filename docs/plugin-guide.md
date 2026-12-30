# 插件开发指南（从选形态到发布）

> **术语约定**：本文档中的**主程序**指的就是 **musicxx**（Flutter/Dart 业务层）；外置插件的 C++ 框架层称为**插件框架**；插件目前分为**动态库插件**与**JS插件**。

> 这篇是插件的**总入口**：环境准备 → 第一个插件 → 能力地图 → 注意事项 → 调试 → 发布前检查。
> 每节都指向对应的详细文档，遇到具体写法就去看那一篇。

| 你要做的事 | 读这篇 |
|---|---|
| **查某个接口做什么、参数是什么、怎么用**（能力与广播） | [plugin-api.md](plugin-api.md)（两种形态共用） |
| 写 JS插件（零编译） | [plugin-js-api.md](plugin-js-api.md) |
| 写 动态库插件（含多目标打包） | [plugin-native-api.md](plugin-native-api.md) |
| 查能力 id / 模式 / 载荷 / 裁决 | [plugin-capabilities.md](plugin-capabilities.md)（生成物） |
| 查广播频道（有哪些、有没有当前值、值是什么）与“改它调哪个能力” | [plugin-broadcasts.md](plugin-broadcasts.md)（生成物） |
| 加界面（主页入口、歌曲菜单、插件页面） | [plugin-ui.md](plugin-ui.md) |
| 写着色器（播放页背景 / 页面内联块） | [plugin-shader-bundle.md](plugin-shader-bundle.md) |
| **用命令行 / AI agent 装插件、刷新、看日志**（不点管理页） | [plugin-agent-cli.md](plugin-agent-cli.md) |
| 构建插件框架库、把插件框架库随主程序分发 | 本包 `README.md` |

> 选形态之后**先读 [plugin-api.md](plugin-api.md)**：两种插件能用的接口是同一批（同一套能力声明、
> 同一份广播频道），只是写法不同（JS 是 Promise，C++ 是完成通知 / 协程）。
> 那份文档写清每个接口的功能、参数、返回、用法与坑，两篇形态文档只写各自的语言差异。

三句话理解这套框架：

1. **插件不写 Flutter 代码**：界面靠声明（UI 项 + 插件页面描述），着色器交给主程序渲染；
2. **两种形态**：JS插件（零编译、跨平台、能力处理器要同步返回）与 动态库插件
   （同进程、能自己起线程；桌面端与 Android 从应用包 / APK 里加载，iOS 只允许应用包内、与主程序同一签名身份的库）；两者共用同一套能力、广播与界面约定；
3. **插件框架是可选功能**：插件框架库缺失、插件写坏、用户关掉『拟声++』时，主程序照常启动，只是没有外部插件。

---

## 1. 选形态

| 形态 | 目录内容 | 适合 | 代价 |
|---|---|---|---|
| **JS插件** | `plugin.yaml` + `plugin.js`（+ 可选 kit / 资源，例如 `resource/svg/` 里的图标 —— 只是推荐位置） | 绝大多数需求：读状态、裁决、自绘页面、定时任务、走主程序网络或插件框架自带的 HTTP / TCP / WebSocket | 不能调系统 API，没有 `require` / `fs`（读本地文件走能力 `musicxx.fs.*`，只读）；所有 JS 插件共用一条 JS 线程，回调必须快 |
| **动态库插件** | `plugin.yaml` + 库文件（+ 可选 `shader/`、图标目录） | 需要自己起线程、要 CPU 密集计算、要链接自己的库 | 每个系统/架构各构建一次；iOS 只允许应用包内、与主程序同一签名身份的库（用户装的库通常被系统拒绝） |
| **C++ 多目标包** | `plugin.yaml` + `lib/<系统>-<架构>/库文件` | 一个包同时发布 Windows / Linux / macOS / Android | 打包步骤多一些（分支选择规则见 [plugin-native-api.md](plugin-native-api.md) §1.3） |

建议：**先用 JS 把想法跑通**（改完在管理页「重载」即可，不用编译），确实需要原生能力再换 C++；
两种形态的能力语义一致，迁移主要是改写法。

---

## 2. 环境准备

**只用 JS 插件**：不需要编译任何东西，也不需要本仓库 —— 装好应用、打开『拟声++』、
在「设置 → 插件 → 外部插件」确认入口可见即可。

**要写/调试动态库插件**（开发者）：

```text
① git submodule update --init --recursive      # 本仓库依赖全是子模块，不用预编译库
② pwsh -NoProfile -File tools/build_native.ps1 # Windows：构建插件框架（插件框架库 + 插件 SDK）
   pwsh -NoProfile -File tools/build_examples.ps1  # 想要示例插件/原生测试时再跑（构建 + 打包）
   Linux/macOS 用 ./tools/build_native.sh（加 --with-examples 连示例插件一起构建，--run-tests 顺带跑测试）
   示例插件构建 + 打包成安装包：./tools/build_examples.sh（单个目录用 ./tools/pack_plugin.sh）
③ 产物：<构建目录>/musicxx-extern-plugin-install/
   ├── bin/     插件框架库（+ 跑过示例插件脚本后还有原生测试）
   └── plugins/ 示例插件（每个子目录一个插件，可直接拷进应用插件目录试用）
```

- 工具链要求（插件框架是 C++26）：MSVC ≥ 19.4x（VS 17.14+）、GCC ≥ 14、Clang/NDK ≥ 18；
  Linux 还需要 `pkg-config`；环境变量 `CC`/`CXX` 指向的编译器不满足要求时（Flutter 的 Linux 构建
  会设 `CC=clang`、`CXX=clang++`），构建脚本会改用 PATH 里合格的编译器并打印警告；
- 构建脚本会自己准备 Boost 头文件（只用头文件，不链接 Boost 编译库）；
- 详细开关（`-Config Debug`、`-DepsOnly`、`-RunTests`、`-Jobs`、Android 交叉编译）见本包 `README.md`。

---

## 3. 第一个插件（15 分钟）

### 3.1 JS：一个目录两个文件

```text
my_plugin/
├── plugin.yaml    # 清单
└── plugin.js      # 脚本（顶层同步完成注册）
```

```yaml
name: my_plugin
kind: js
version: 2026.1010.1
api_version: 3                  # JS 接口代次：当前与兼容下限都是 3（写 1 / 2 会被拒）
description: "我的第一个插件"
```

```js
// 广播频道：切歌时写一条日志
musicxx.broadcast.subscribe("musicxx.song.changed", function (ctx) {
    musicxx.host.log(2, "now playing: " + ((ctx.song && ctx.song.name) || "unknown"));
});

// 主页入口 → 打开插件自己的页面
musicxx.ui.item.register({
    name: "card",
    type: "home.entry",
    data: { title: "我的插件", action: { kind: "route", route: "ext://my_plugin/card" } },
});

// 页面内容：注册在 `musicxx.ui.page` 槽位上，主程序按需来要一份
musicxx.ui.content.register({ id: "card", slot: "musicxx.ui.page", title: "我的插件" },
    function () { return { title: "我的插件", blocks: [
        { kind: "Text", text: "你好，插件！" },
        { kind: "Button", label: "播放/暂停", variant: "full", highlight: true,
          action: { kind: "call", name: "musicxx.player.toggle" } },
    ] }; });
```

### 3.2 C++：SDK + 一个 CMake 助手

```cpp
#include <musicxx/plugin/plugin_kit.h>
```

入口、能力、广播的完整写法照抄 `plugins/example_native/example_native.cpp`（与 JS 版等价）；
构建只需要 SDK 与 `find_package(musicxx_extern_plugin CONFIG REQUIRED)`，
代码见 [plugin-native-api.md](plugin-native-api.md) §2 与 §9。

### 3.3 装上去

| 方式 | 做法 |
|---|---|
| 压缩包安装 | 打包成 `.zip`（**顶层就是插件目录内容**），管理页「从压缩包安装」；**新插件装完默认启用**（同名覆盖安装沿用已有的启用状态） |
| 命令行 / AI agent | `musicxx-cli plugin install "<zip绝对路径>"`（非交互、不弹确认框；新插件装完默认启用，`--disable` 才保持停用；之后用 `plugin list` / `plugin logs` / `plugin reload` 控制）。插件包在公网上时用 `plugin install --url <链接>`。见 [plugin-agent-cli.md](plugin-agent-cli.md) |
| 随包插件 | 放进主程序的随包插件目录，插件框架启动时与用户目录一起扫描 |

改完代码：JS 插件点「重新加载」（脚本会重新执行一遍）；动态库插件重新构建后再「重新加载」。
用命令行时对应 `musicxx-cli plugin reload <插件id>`（插件目录见 `plugin list` 的 `path` 字段）。

---

## 4. 能力地图（能做什么、看哪篇）

| 能力 | 什么时候用 | 入口 | 详细 |
|---|---|---|---|
| **应用来问插件（决策型能力）** | 想被应用的事件调用（切歌、播放状态、解析音源、播放出错…），或要拦一下（跳过本曲、换源、停止播放）、要在一次调用前后插手（改输入 / 改输出） | `musicxx.capability.implement` / `PluginBase::implement`（带 `phase`） | [plugin-capabilities.md](plugin-capabilities.md) + 写法 [plugin-api.md](plugin-api.md) §8 |
| **广播 · 带当前值的频道** | 想读当前状态（播放中？当前歌曲？播放列表？频谱？）——这是最快的读法 | `musicxx.broadcast.read` / `co_await readBroadcast` | [plugin-api.md](plugin-api.md) §2 |
| **广播 · 官方频道** | 读应用的设置项与状态（动画等级、字体、主题、前后台、播放进度），订它的变化；**要改它调能力** | JS `musicxx.broadcast.read/subscribe` / 原生 `readBroadcast` / `subscribeBroadcast` | [plugin-api.md](plugin-api.md) §5 + [plugin-broadcasts.md](plugin-broadcasts.md) |
| **应用实现的能力** | 要应用做一件事：播放控制、库查询、存储、网络、界面反馈、渲染槽位…（异步，返回结果） | `musicxx.capability.call` / `capabilityCall` | [plugin-api.md](plugin-api.md) §3（全部能力的参数与返回） |
| **广播 · 自己的频道** | 插件之间 / 插件与插件框架之间传小消息 | `musicxx.broadcast.publish/subscribe` / `subscribeBroadcast` | [plugin-api.md](plugin-api.md) §4 |
| **能力（跨插件调用）** | 暴露自己的功能给别的插件，或调用别的插件的能力 | `musicxx.capability.*` / `capabilityCall` | [plugin-api.md](plugin-api.md) §6 |
| **功能埋点（声明 + 实现 + 调用）** | 想让"这个功能谁都能实现"：自己声明一个功能埋点并给出实现，或调用应用留出的功能埋点（频谱 / 副歌 / 封面取色）与别的插件声明的点 | `musicxx.capability.define/provide/call` / `featurePointDefine/Provide/Call` | [plugin-api.md](plugin-api.md) §7 |
| **界面** | 主页入口、歌曲菜单、歌单菜单、音效是**声明项**；页面 / 插入块 / 控制栏 / 背景是**内容** | `musicxx.ui.item.*` / `musicxx.ui.content.*` / `uiItemRegister` / `uiContentRegister` | [plugin-ui.md](plugin-ui.md) §1 |
| **插件音效** | 注册一段自己的音频滤镜（音效），追加在『音效』插件的音效页面里供用户选择；与内置音效同一套互斥规则（均衡器 / 自定义音调） | UI 项 `musicxx.ui.audioEffect`（JS 简称 `audio.effect`） | [plugin-ui.md](plugin-ui.md) §1.8 |
| **插件页面** | 插件的功能页 / 设置页（框架不提供设置表单，自己画） | `musicxx.ui.content.register`（`musicxx.ui.page` 槽位上的内容）+ 路由 `ext://<插件id>/<内容 id>` | [plugin-ui.md](plugin-ui.md) §2 |
| **着色器 / 渲染槽位** | 播放页背景、播放页歌曲图（接管中间那张图）、播放页歌曲图内容（只换图片里的内容）、播放页音频动效（音频可视化）、普通页面背景、页面里画一块自己的着色器；纹理（当前歌曲封面 / 插件自己绑定的图片）写在着色器块的 `args` 里 | UI 项 `playing.background` / `page.background` / `playing.icon` / `playing.icon.image` / `playing.visualizer` + 块 `musicxx.Shader` | [plugin-shader-bundle.md](plugin-shader-bundle.md) |
| **封面取色 / 封面变化** | 读 / 写封面取色（`musicxx.media.palette` / `musicxx.media.setPalette`，对应能力 `musicxx.media.palette.get` / `.set`），用能力注册取色实现替代内置分析；也可以订阅封面变化（`musicxx.media.cover.changed`，可随时移除） | 能力 `musicxx.media.palette.get` / `.set` + 能力 `musicxx.media.palette.analyse` + 广播频道 `musicxx.media.cover.changed` | [plugin-api.md](plugin-api.md) §3.2.8 + [plugin-capabilities.md](plugin-capabilities.md) |
| **频谱提取 / 副歌分析实现** | 用自己的实现替代应用内置的整曲频谱提取与副歌（高潮）识别：进度条波形、播放页动效、`musicxx.media.spectrum` 与广播 `musicxx.state.spectrum` 都用这一份数据；两边都没有实现时这个功能整体不可用 | 能力 `musicxx.media.spectrum.extract` / `musicxx.media.chorus.analyse` | [plugin-api.md](plugin-api.md) §7 + [plugin-capabilities.md](plugin-capabilities.md) |
| **播放内核信息** | 想知道"这个应用能播什么、过滤器能不能用"：mpv / ffmpeg 版本、能直接写进 `af` / `vf` 的名字、解码器（含硬件）、应用认得的音视频后缀。**按它判断，不要按上游 ffmpeg 文档假设**（应用内嵌的是裁剪过的 ffmpeg） | 能力 `musicxx.media.kernel`（`musicxx.media.kernel()`） | [plugin-api.md](plugin-api.md) §3.2.8 |
| **自己的音源** | 插件带来的音乐来源：在歌曲里存成"类型 + 资源 id"（类型 `plugin.<插件 id>.<类型名>`，`src` 是你自己定义的标识 / 路径），播放时由你自己给出真正的播放地址与请求头；也能顺手给内置来源换地址（代理 / 换 CDN） | 能力 `musicxx.player.source.resolve` + 能力 `musicxx.source.define/list` | [plugin-api.md](plugin-api.md) §8.6 |
| **存储** | 插件私有 KV 与用户可见配置（`config.json`） | `musicxx.storage.*` | [plugin-api.md](plugin-api.md) §3.2.5（本文 §5.6 是注意事项） |
| **网络** | 取数据、下载文件、自己起 HTTP/TCP/WebSocket 服务、UDP 广播 / 组播 | `musicxx.net.*` | [plugin-api.md](plugin-api.md) §3.2.6 |
| **定时器 / 统计** | 后台任务；读自己的运行统计、自报指标 | `musicxx.timer.*` / `musicxx.stats.*` | [plugin-js-api.md](plugin-js-api.md) §13 / [plugin-api.md](plugin-api.md) §3.2.14 |

---

## 5. 注意事项（写代码之前先看一遍）

### 5.1 进程与线程

- **动态库插件与主程序同进程**：没有沙箱，插件崩溃 = 主程序崩溃；权限只是声明（安装弹窗与详情页展示），
  不拦截任何调用。
- **不要有可变全局状态**：同一份库文件可能被创建多个实例（不同 id / 参数），全局量会互相干扰。
- **JS 插件共用一条 JS 线程**：多个 JS 插件排队执行，处理器要尽快返回；死循环会一直占住这条线程
  （插件框架不打断脚本、也没有中断开关），只能重启主程序。
- **原生处理器跑在插件执行线程上**（单条，与框架收发分开）：网络、大文件、编解码、`sleep`
  都不要直接在处理器里做 —— 卡住只影响这个插件，但它的其它处理器会排队。耗时工作写成协程处理器，
  或 `co_await pluginxx::asyncOffload(*this, ex, work)` 交给线程池（见 [plugin-native-api.md](plugin-native-api.md) §3）。

### 5.2 处理器里不要久等

插件代码跑在**插件执行线程**（原生）/ 共享 JS 线程上，框架收发与主程序界面不受影响；
但一个处理器慢，就会让这个插件的其它处理器排队。所以要记住：

- **可以等，但要有数**：应用声明的能力都是异步派发的，处理器里 `await` 应用实现的能力不会互相等死；
  只是等待期间占着这条线程。当场要的数据优先读广播缓存（`musicxx.broadcast.read` /
  `co_await readBroadcast`），要能力结果又不想卡住就用异步处理器（返回 Promise / 协程处理器）。
- **功能埋点的处理函数必须同步返回**（通道是同步裁决），长任务请提前算好或做成能力。
- **JS 里应用声明的能力处理器是“就地等”的**：它跑在插件执行线程被等待的位置，所以别在那里面等
  要插件执行线程的事（跨插件调用、广播写、能力自省），细节见 [plugin-js-api.md](plugin-js-api.md) §10。
- 排查“界面卡住 / 某次调用一直不返回”：看主程序日志目录下的 `host_call.log`（同步轨迹，
  **最后一行就是没有返回的那次调用**），再对照「插件详情 → 日志」。
- **插件日志文字一律写英文**（如 `musicxx.host.log(2, "now playing: " + name)`）：错误原因串也一样；
  中文只留在代码注释与走本地化表的界面文案里（`AGENTS.md` §9.4，检查 `tools/check_log_language.ps1`）。

### 5.3 应用来问插件（决策型能力）

- **能力 id 表示一次调用，参与方式由阶段表达**：一个调用 = **前链（`before`，正序，改输入 / 停下）
  + 实现链（`impl`，给结果）+ 后链（`after`，逆序，改输出 / 丢弃）**。不再有 `.before` / `.after`
  后缀的能力 id，那类成对的旧 id 已经合并成一条能力上的两个阶段。后链逆序是刻意的：外置插件
  最后改输出，应用自己的兜底实现不能盖掉你的改写。写法见 [plugin-api.md](plugin-api.md) §8.1；
- **只能注册能力声明过的阶段**。三个阶段写法一样（普通函数 / 协程 / JS 的同步值或 Promise），
  框架按顺序等上一步结算再跑下一步。没声明的阶段注册会被拒绝（C++ 返回 -1，JS 在后台拒绝并记日志），
  因为"注册成功但永远不触发"比报错更难查；
- **只有"已接入"的能力会触发**：`plugin-capabilities.md` 的「状态」列标「已接入」的才会派发，
  其余注册成功但不会触发 —— 别把功能押在未接入的能力上；
- **同一个阶段只注册一次**：用不同 `ownerTag` 在**同一个阶段**注册同一条能力，JS 侧只留一个处理器、
  框架侧却留下多条注册，表现为处理器被重复调用（不同阶段用同一个 `ownerTag` 没问题，互不覆盖）；
- **裁决是"建议"**：调用点会校验裁决的身份字段（如 `sid`），过期的裁决会被丢掉；
  异步派发的能力尤其要注意（等待期间可能已经切歌 / 切列表）；
- **处理器失败只记统计**：抛异常 / 返回失败不会暂停派发、也不会卸载插件；
- **异步裁决的 Promise 一定要结算**：插件框架一直等到它结算（没有超时），不结算就是调用点一直等；
- **外置插件永远排在应用自带的实现之前**：功能埋点（应用留出的扩展点）的询问顺序是
  「外置插件实现 → 内置插件登记的实现 → 应用自身兜底」，同一条能力上多个处理器按 `priority`
  升序执行（同优先级按注册顺序）。所以你注册上的实现会盖过内置功能，不需要额外声明；
  想看"这个功能现在有谁在提供、排第几"，用能力 `musicxx.capability.subscribers` 或
  `musicxx.feature.point.list`（命令行 `musicxx.capability.list`、MCP `ListCapabilities` 读同一份数据；
  里面的 `broadcasts` 是主程序自己注册的订阅方，只收"被使用了 / 处理器变了"的通知，与实现无关）；
- **想拦下整次调用就用 `{"action":"cancel"}`**：频谱提取、副歌分析、封面取色这三个取值型能力支持它。
  返回它等于"这次不要用别的实现"（应用自己的兜底也不会被问），应用会记一条日志并在自省里标出
  是谁拦的；处理器被摘除（插件停用 / 卸载 / 关闭『拟声++』）后自动还原。**不要用它当"实现方还没算完"的
  挡箭牌**：返回 `null` 才是"这次不提供"。

### 5.4 界面

- **页面是内容注册**：用 `musicxx.ui.content.register({id, slot: "musicxx.ui.page", title}, generate)`
  注册一页，打开页面时主程序读的是缓存里那份内容；改完配置要让这一页重出内容，就调
  `musicxx.ui.slot.update(slot, [内容 id])`（或 `musicxx.ui.content.push`）；
- **入口 / 按钮指向的页面内容必须真的注册**：只声明入口、没注册对应内容时，打开页面只会提示
  「插件『<插件id>』没有提供『xxx』」；
- **动作写法**：`call` / `route` / `none`（`call` 的字符串短写也算；`route` 允许跳到任意插件的
  `ext://<插件id>/<内容 id>` 页面）；
- **组件要按客户端能力降级**：`host.info().ui` 是客户端如实上报的能力段 —— 它支持哪些块、控件
  都在里面；用 `fallback` 或 kit 的变体处理不支持的情况（不要假设所有客户端都支持 `Image`、
  `Icon` 或 `musicxx.Shader`）；
- **图标要插件自己带**：写一条**相对插件目录**的 svg 路径（`icon: "resource/svg/logo.svg"`，
  `resource/svg/` 只是推荐位置，可省 `.svg` 后缀）；能力段里**没有** `icons` 清单，写主程序图标名
  等于没写图标（见 [plugin-ui.md](plugin-ui.md) §1.5）；
- **块只画自己的职责**：文本就是一段文本、按钮就是一个按钮，没有隐含边距；要留白就自己写
  `margin` / `padding`（见 [plugin-ui.md](plugin-ui.md) §2.5 与 `docs/musicxx-ui-kit.md`）；
- **字重只来自 `bold: true` 或 `type: "title"`**，正文不要指望客户端的默认字重。

### 5.5 着色器

- **`format_version` 必须与应用使用的 Flutter 版本一致**（当前基线 3.47.5 → 2），否则 bundle 预检不过；
- **只用浮点版的内置函数**：源码先编成 SPIR-V，运行时再翻译一次（GLES 后端 → GLSL ES 1.00），
  那边 `clamp` / `min` / `max` / `abs` 只有浮点重载，对 `int` 用会编不过；
- **不要用运行时下标取 uniform**（GLSL ES 1.00 不允许）：小表用几条比较挑，大表用循环下标；
- **渲染目标是左上角原点的像素坐标**（`gl_FragCoord.y` 向下增大），上下不对称的效果要自己翻 y；
- **本地验证**：`impellerc --runtime-stage-gles --gles-language-version=100 …` 打出来的就是后端要编的那份源码；
- **动画速率由插件自己声明**（`speed`），主程序不做二次缩放；想给用户开关就做成自己设置页里的设置项，
  改完用 `musicxx.ui.content.register` 重新注册同一份内容 + `musicxx.ui.slot.update` 让主程序再要一次；
- **渲染失败会自动回退**：预检不过 / 结构体不符 / 运行期异常 / 插件停用，都会退回内置背景；
  运行期失败最多重试 3 次（每次隔 2 秒），连续失败才停用该样式。

### 5.6 存储与配置

- 配置放插件目录里的 `config.json`，由插件自己读写（框架不渲染配置表单、也不列设置入口）；
- `musicxx.storage.get` / `getConfig` 的**应答就是值本身**（键不存在时是空应答，用你给的第 2 个参数当默认值）；
- 读配置是异步的：**读回来的旧值后到会覆盖用户刚改的值**，自己加"已经改过就不再覆盖"的保护；
- 路径类数据一律用插件框架给的插件数据目录，不要写死位置。

### 5.7 网络

- **网络能力全部由插件框架自己实现**（不再经过应用实现的能力）：`musicxx.net.fetch` / `download`
  就是 `http.fetch` / `http.download`，客户端支持 `http://` 与 `https://`（OpenSSL 静态链接，
  证书链与主机名校验默认开，`tlsVerify` / `caFile` / `caPem` / `serverName` 可调）；
- **非 2xx 也按请求完成返回**（看 `status` 自己判断）；`maxBytes` 缺省不限制，自己给了上限时
  读满会断开并标 `truncated`；超时（`timeoutMs`，缺省 15000，`<=0` = 不设）与大小都不再夹区间；
  只有传输失败 / TLS 失败 / 超时才 `ok:false`；
- 下载只落在插件自己的数据目录里，正文边读边写（不进内存）；框架不限定可访问域名。
- **要自己起服务 / 用 TCP / WebSocket / UDP**：用同一套的 `musicxx.net.http/socket/ws/udp`
  （JS 与动态库插件共用，见 [plugin-api.md](plugin-api.md) §3.2.6「内置网络能力」）。记住四条：
  客户端支持 `https` / `wss` 但**服务端只监听明文**、服务端默认只监听 `127.0.0.1`、
  **UDP 可广播与组播**（建好就带 `SO_BROADCAST`，组播用 `multicast` / `udp.join`）、
  服务与通道跟着插件实例关掉。示例：`plugins/example_js_net`。

### 5.8 平台

| 平台 | JS 插件 | 动态库插件 |
|---|---|---|
| Windows / Linux / macOS | 可用 | 可用（随主程序分发插件框架库） |
| Android | 可用 | **受限**：用户安装的 `.so` 可能加载失败（系统只允许从 APK 的原生库目录加载），插件框架按"安全降级"处理：标记不可用 + 给原因 + 不重试 |
| iOS | 可用 | **受限**：只允许加载应用包内、与主程序同一签名身份的库（插件框架库本身随 `.app` 分发即可用）；用户安装的库在真机上会被系统拒绝（`code signature invalid` / `Library Validation`），插件框架同样按安全降级处理。**模拟器比真机宽松**（模拟器里能加载的插件，真机上不一定能加载） |
| OHOS | 可用 | 不支持（只跑 JS 插件） |

- 清单 `entry` **按 Linux 写法填 `<名字>.so`**：Windows / macOS 的扩展名由插件框架按平台修正，一份清单三平台通用；
- 多目标包的分支目录用 `lib/<系统>-<架构>/`，运行时按「系统+架构 → 只系统 → 只架构 → 通用 → 插件根目录」
  选分支（不认识的分支目录会被忽略）；
- 清单 `platforms` / `arch` 是**整包**的额外限制（不写 = 不限）：取值与分支标签共用同一张别名表
  （`win32` / `osx` / `gnu`、`amd64` / `aarch64` 都认）。它只在"当前运行环境能不能用"这一层比较，
  写错平台的表现是**装不上 / 扫描结果里 `supported=false`**：管理页与安装提示会写明
  「当前平台不在清单声明内 (当前 windows，清单声明: linux)」，照提示改清单即可；
- 每个架构各构建一次，库文件不能互换；
- **32 位 ARM（`armeabi-v7a` / armhf）**：插件框架的架构标识报 `armv7`，分支目录按 `lib/android-armeabi-v7a/`
  写即可（`musicxx_plugin_add_target(... TARGET_TAG auto)` 在 Android 上直接用 ABI 名）；清单 `arch` 写
  `armv7` / `arm` / `armeabi-v7a` 都认。

### 5.9 失败与安全模式

- **加载失败会回滚**：脚本顶层报错、缺 `start`/`stop` 入口符号、清单声明的脚本文件缺失，
  都在加载阶段明确失败，不会留下半注册状态；
- **运行期失败不会卸载插件**：处理器/脚本报错只记日志与统计，插件继续工作；
- **安全模式**：应用启动开始时会写一个标记（"本次启动正在进行中"），正常走完才写成"已完成"；连续两次启动没有走完
  （插件把应用拖住），应用会**自动进入安全模式 —— 不加载任何外部插件**，并且这个状态**跨启动保留**，
  直到用户在管理页手动关掉安全模式（直接清缓存 / 重装插件不会自动恢复，插件被禁用时看 `plugin list` 的
  `safeMode` / `autoSafeMode`）；
- 写插件时把"启动路径上的工作"做轻：启动时不要做重活（大量 IO、同步等待、长时间循环）。

### 5.10 性能

- **高频数据用带当前值的广播频道**：应用按变化发布，插件的 `read` 是同步读，比反复调能力便宜得多；
- **声明式界面的动画是局部的**：只有放进 `musicxx.AnimatedBuilder` 的子树会逐帧重建，
  其它部分不重建；动画等级低时连时间都不推进；
- **高频频道声明订阅频率**：超过约 5 Hz 的变化，订阅时声明 `{intervalMs, mode}`；
  自己发布的高频频道先看 `subscribers(id)` 是不是 0（没人听就不发）；
- **着色器 uniform 成员越多越慢**：实测 16 个频带成员约 5 ms 量级，64 个成员（256 个频点）会到
  90 ms 以上 —— 需要更细的频带就用 `bands64`，不要逐像素在 64 个成员里挑；
- 定时器精度是 ≤ 50 ms 轮询，不要用它做高精度计时；日志不要当数据通道用（高频写日志会拖慢应用）。
- 写日志时 `2 info` 及以上始终上报，`0 trace` / `1 debug` 只在打开插件调试模式后上报
  （`musicxx-cli plugin debug on`）：平时想让人看到的信息用 `info`。

---

## 6. 调试

| 手段 | 看什么 |
|---|---|
| 管理页「插件」分页 | 扫描结果、启用 / 禁用 / 重载 / 卸载、插件详情（清单、声明的权限、注册项、日志、统计） |
| 命令行 / MCP | 同一批操作不用点界面：`musicxx-cli plugin list / install / enable / disable / reload / uninstall / restart / logs`，MCP 工具同名对应（见 [plugin-agent-cli.md](plugin-agent-cli.md)） |
| 管理页「调试」分页 | 能力统计（调用次数 / 平均 / 最大 / 超时 / 失败）、每个插件的阶段耗时与计数、JS 实例统计与内存采样、最近事件、广播频道（订阅数与当前值）、界面描述层版本 |
| 管理页「设置」分页 | 框架开关（总开关、动态库 / JS 开关、安全模式、事件日志开关） |
| 插件日志 | `console.*` / `musicxx.host.log(...)` 与框架日志；设 `MUSICXX_EXTERN_PLUGIN_LOG_STDERR=1` 可让框架日志打进 stderr |
| 插件调试模式 | `musicxx-cli plugin debug on`（默认关，每启动后需重开）：`trace` / `debug` 级日志开始上报、框架日志门槛降到 `debug`；查完 `plugin debug off` |
| `host_call.log` | 应用日志目录下的同步调用轨迹：应用卡住时最后一行就是没返回的那次调用 |
| 原生测试 | `pwsh -NoProfile -File tools/build_examples.ps1 -RunTests`（用安装前缀的 `plugins/` 当插件目录；Linux/macOS 用 `./tools/build_examples.sh --run-tests`；iOS 只构建设备产物，测试跳过） |
| 包内 Dart 测试 | `flutter test`（对真实插件框架库做整套流程验证；先跑一次 `tools/build_examples.ps1`（Windows）或 `./tools/build_examples.sh`（Linux/macOS）产出原生库与示例插件） |
| iOS 上的库有没有进包 | 设备构建 `flutter build ios` 后看 `Runner.app/Frameworks/libmusicxx_extern_plugin.dylib`（由主程序 `ios/tool/embed_extern_plugin_dylib.sh` 复制并补签名；手工检查用 `MUSICXX_EXTERN_PLUGIN_APP_DIR=<Runner.app>` 跑同一个脚本；模拟器构建跳过并提示） |

**对照示例**（故意写坏的插件，演示插件框架怎么保护自己）：`plugins/example_native_fail/`（处理器总是失败）、
`plugins/example_native_bad_entry/`（缺入口符号 → 拒绝加载）、`plugins/example_js_async/`（异步裁决）、
`plugins/example_js_broken/`（脚本语法错误 → 加载失败并回滚）。不要把它们装到日常使用的环境里。

---

## 7. 发布前检查清单

清单与打包：

- [ ] `plugin.yaml` 的 `name` = 插件 id = 目录名（只能字母、数字、`_`、`-`，不能含点，不能是 Windows
      保留设备名）；`version` 已递增（同名视为同一插件的升级覆盖）；
- [ ] `api_version`：填**插件所属形态**的当前代次（动态库插件 11、JS 插件 3）；兼容下限是 11 / 3，
      写低到下限以下会被拒，写高不会被拒；
- [ ] `platforms` / `arch` 只列真的支持的目标；`depends` / `optional_depends` 写对（缺失会拒绝加载 / 只影响顺序）；
- [ ] `permissions` 声明齐全（只做展示：安装弹窗与详情页会列给用户看）；
- [ ] 动态库插件：`entry` 按 Linux 写法填 `<名字>.so`；导出面只有 5 个入口符号
      （`dumpbin /exports` / `nm -D --defined-only` 自查）；
- [ ] 多目标包：每个分支都有库文件，打包时用 `pwsh tools/pack_plugin.ps1 -PluginDir <包目录>` 核对包内分支；
- [ ] JS 插件：`scripts` 列全（用 kit 就必须把 kit 文件写进去），压缩包**顶层就是插件目录内容**。

代码：

- [ ] 顶层同步完成注册（JS 不能有顶层 `await`）；注册写成**幂等**的（每次启用都会重新执行脚本）；
- [ ] 同一条能力只注册一次；不需要时注销（或随插件停用自动摘除）；
- [ ] 没有长时间阻塞的处理器 / 脚本循环；耗时工作拆成回调、定时器或 `offload`；
- [ ] 没有可变全局状态（原生插件会被创建多个实例）；
- [ ] 能力处理器同步返回或返回一定会结算的 Promise；**没有在里面等应用实现的能力**；
- [ ] 界面用 `host.info().ui` 的能力段做降级；入口指向的能力真的注册了；视图里块类型名拼写正确
      （拼错会被静默忽略）；
- [ ] 设置页自己画在插件页面里，配置读写走 `config.json`（读到旧值不要覆盖用户刚改的值）；
- [ ] 着色器 bundle 用与应用相同的 Flutter 版本编出，`format_version` 对得上；
- [ ] 失败路径都有日志（应用整体卡住时，日志之外还能靠 `host_call.log` 定位）。

---

## 8. 相关文档

- [plugin-api.md](plugin-api.md) —— **两种形态共用的接口手册**：能力（全部参数与返回）、广播、功能埋点、
  应用来问插件、界面入口、日志与自省、命名空间 / 超时 / 容量、通用排障
- [plugin-js-api.md](plugin-js-api.md) —— JS 插件专有：目录与清单、生命周期与硬约束、`musicxx` 全局对象、
  定时器与工具、常见坑（§15）、v1 边界（§16）
- [plugin-native-api.md](plugin-native-api.md) —— 动态库插件专有：清单与多目标打包、SDK、插件执行线程、
  接口表判定、常用接口的 C++ 写法（§4.2）、构建、部署、排障
- [plugin-capabilities.md](plugin-capabilities.md) —— 能力总表：能不能参与、参与哪一步、载荷与回答（生成物）
- [plugin-broadcasts.md](plugin-broadcasts.md) —— 广播总表：频道、有没有当前值、谁能发布、载荷与取值域（生成物）
- [plugin-ui.md](plugin-ui.md) —— UI 项、插件页面组件、用 kit 拼装、页面间跳转
- [plugin-shader-bundle.md](plugin-shader-bundle.md) —— bundle 打包、uniform 约定、参数表达式、排查
- [plugin-agent-cli.md](plugin-agent-cli.md) —— 用命令行 / MCP 装插件、刷新、看日志（给 AI agent 与自动化）
- [musicxx-interfaces.md](musicxx-interfaces.md) —— musicxx 对外暴露的**全部接口**：MCP 工具全表、命令行命令全表、本机 HTTP 与 WebSocket 路由、权限边界
- [musicxx-ui-kit.md](musicxx-ui-kit.md) —— musicxx 扩展 kit 的组件与参数（生成物）
- 本包 `README.md` —— 构建插件框架库、随主程序打包、包内 Dart 接入、能力现状
- `plugins/` —— 官方示例与对照示例（每个子目录一个插件）