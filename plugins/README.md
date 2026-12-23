# 官方示例插件目录

> **术语约定**：本文档中的**主程序**指的就是 **musicxx**（Flutter/Dart 业务层）；外置插件的 C++ 框架层称为**插件框架**；插件目前分为**动态库插件**与**JS插件**。

本目录放 **musicxx 官方实现与示例插件**（第三方插件不需要放在这里：用户插件走应用内的
「从压缩包安装」或直接放入用户插件目录）。

## 目录约定

**每个子目录 = 一个插件**，目录名 = 插件 id = 清单 `name`，安装到 `<安装前缀>/plugins/<目录名>/`；
该目录可以直接作为插件目录使用。因此构建产物里的插件集合与本目录一一对应。

示例分两类：

> 这一版把两个播放页背景示例合并成了 `example_js_playing_bg`（旧 id `playing_bg_image` 与
> `example_js_shader` 已删除），并删掉了只教多脚本加载的 `example_js_multi_script`。
> 旧的两个插件选过的背景会回退到内置背景（`MusicWarpBackgroundRegistry_c` 找不到已保存的项时
> 就用内置样式），重新选一次即可。

| 类型 | 插件 | 说明 |
|---|---|---|
| 演示示例 | `example_native` | 动态库插件：能力 / 广播 / 快照频道 / 日志 / UI / 播放页背景 |
| 演示示例 | `example_native_multi` | 动态库插件：**多目标打包**（一个包里放多个系统/架构分支，运行时按当前系统与 CPU 架构选分支） |
| 演示示例 | `example_js` | JS插件：与 native 版行为等价（零编译） |
| 演示示例 | `example_js_playing_bg` | JS插件：播放页背景集合 —— 八种样式（封面四种：模糊 / 沉浸 / 黑胶 / 倒影；图案四种：晶格 / 光圈 / 流苏 / 插件纹理铺底）+ 歌曲图接管 + 歌曲图内容（热浪 / 油画 / 像素 / 雨幕，只换图片）+ 封面取色 + 自动前景色 + 频谱与内联 Shader 页面 |
| 演示示例 | `example_js_playing_slots` | JS插件：插件界面的位置 —— 插入块（歌词页顶部 / 播放列表页 header / 更多信息页 footer）+ 控制按钮栏（按钮级 / 整栏替换）+ 音频动效（频谱柱 shader）+ 歌曲页面背景（歌单封面 shader，用只在歌单页面内可用的纹理来源 `musicxx.songlist.cover`） |
| 演示示例 | `example_js_broadcast` | JS插件：广播（声明 / 发布自己的频道、订阅官方值频道并按需声明订阅频率） |
| 演示示例 | `example_js_font` | JS插件：全局字体切换（微软雅黑 / 字体文件示例 / 拟声默认） |
| 演示示例 | `example_js_net` | JS插件：插件框架内置网络能力 —— HTTP / TCP / WebSocket 的**客户端 + 服务端**（客户端支持 https / wss；载入后自动跑一遍本机自检，含 `fetch` / `download`） |
| 演示示例 | `example_override_media_source` | JS插件：参与音源解析（覆盖内置 Bili 解析 / 声明自己的音源类型 / 本地文件经静态路由代理） |
| 演示示例 | `example_ftp_source` | JS插件：**完整的一个自己的音源** —— FTP 账号页 / 歌单「添加歌曲」里的挑歌浮层 / `musicxx.playlist.addSong` 加歌 / 本机 HTTP 转流服务（socket 能力做 TCP 客户端 + 回环监听） |
| 对照示例 | `example_js_async` | JS插件：决策型能力返回 Promise（异步裁决：插件框架一直等到结算，结算后裁决生效；**会真的改拖动目标位置与音量**） |
| 对照示例 | `example_js_broken` | JS插件：脚本语法错误 → 演示加载失败与回滚（**永远加载失败**） |
| 对照示例 | `example_native_fail` | 动态库插件：处理器总是失败 → 演示"失败只记统计"（不暂停、不卸载） |
| 对照示例 | `example_native_bad_entry` | 动态库插件：缺 `start`/`stop` 入口符号 → 演示加载阶段按约定拒绝（**永远加载失败**） |

> **对照示例是故意做出问题行为的插件**：它们既服务原生测试（`src/tests/test_host.cpp`），
> 也是「写坏了会怎样」的现成例子。不要把它们装到日常使用的环境里 —— 其中两个插件的脚本/库
> 本身就是坏的，加载一定失败；`example_js_async` 装上去会改掉每一次拖动与改音量。

## 各插件的目录形态

```text
plugins/
├── example_native/             动态库插件（构建助手 + 资源目录）
│   ├── CMakeLists.txt          产物目标（用 SDK 构建助手 musicxx_plugin_add_target）
│   ├── example_native.cpp
│   ├── shader/                 播放页背景样式用的 shader bundle（源码 + 打包脚本 + 编译产物）
│   └── plugin.yaml             清单（插件 id 取 name；库文件名取 entry，按 Linux 写法填）
├── example_native_multi/       动态库插件（多目标打包：库文件放在 lib/<系统>-<架构>/ 里）
│   ├── CMakeLists.txt          同构建助手，但多传 TARGET_TAG auto（标签与分支目录由助手推导）
│   ├── example_native_multi.cpp
│   └── plugin.yaml             清单只有一份（分支共用）；不用写 platforms/arch
├── example_native_fail/        动态库插件（同样形态：CMakeLists.txt + .cpp + plugin.yaml）
├── example_native_bad_entry/   动态库插件（不用构建助手，手工建库：导出面必须"有 create、没有 start"）
├── example_js/                  JS插件（零编译）
│   ├── plugin.js
│   ├── pluginxx_ui_kit.js      随插件分发的界面 kit（基础）：由 tools/sync_ui_kit.ps1 复制
│   ├── musicxx_ui_kit.js       随插件分发的界面 kit（musicxx 扩展）：由 tools/gen_ui_kit.ps1 生成后复制
│   └── plugin.yaml             清单里 kind: js，scripts 按顺序列出上面三个脚本
├── example_js_playing_bg/        JS插件 + shader/ 资源目录（八种背景样式七份片段着色器 + 歌曲图内容四份片段着色器）
│   ├── backgrounds.js          八种背景样式的声明与动画速率
│   ├── palette.js              封面取色钩子 + 自动调整播放页前景色
│   ├── views.js                说明页 / 设置页 / 频谱页
│   ├── plugin.js               配置、槽位跟随、能力入口与全部顶层注册
│   └── shader/                 heat / card / vinyl / bg / ring / tassel 六个背景 bundle + icon_heat / icon_oil / icon_pixel / icon_rain 四个歌曲图内容 bundle（源码 + 打包脚本 + 编译产物）
├── example_js_playing_slots/     JS插件 + shader/ + resource/svg/（插入块 / 控制栏 / 音频动效 / 歌曲页面背景）
├── example_js_async/             JS插件（对照示例：只要 plugin.yaml + plugin.js）
├── example_js_broadcast/         JS插件（广播：声明 / 发布 / 订阅频率）
├── example_js_net/              JS插件：网络能力示例（HTTP / TCP / WebSocket 客户端 + 服务端）
├── example_override_media_source/  JS插件：音源解析示例（按来源分流 / 自定义音源地址 / 本地 HTTP 服务）
├── example_ftp_source/          JS插件：FTP 音源示例（账号页 / 挑歌浮层 / 加歌 / 本机 HTTP 转流）
│   ├── plugin.js               注册、能力、音源解析、账号与浏览状态
│   ├── ftp.js                  FTP 客户端（控制连接 / 被动模式 / MLSD / REST / RETR）
│   ├── proxy.js                本机 HTTP 转流服务（socket 监听 + Range + 背压）
│   ├── ui.js                   账号页与浏览页的视图拼装
│   └── resource/svg/ftp.svg    主页入口 / 添加歌曲项的图标
└── example_js_broken/           JS插件（脚本里有语法错误）
```

- **插件 id** 取清单的 `name`（目录名与它保持一致，便于对照构建产物）；
  同名视为同一插件（再次安装即升级覆盖）。
- **版本号**用 `<年>.<月日>.<小版本号>`（例 `2026.1010.1` = 2026-10-10 的第 1 版）：
  打包脚本会把它带进安装包名 —— `<插件 id>-<版本号里的 . 换成 _>.zip`。
- **动态库插件**：源码放本目录，并在自己的 `CMakeLists.txt` 里建目标（照抄 `example_native/CMakeLists.txt`）；
  然后在 `src/host/CMakeLists.txt` 的插件列表里登记 —— 演示示例加进
  `MUSICXX_EXTERN_PLUGIN_DEMO_NATIVE`、对照示例加进 `MUSICXX_EXTERN_PLUGIN_TEST_NATIVE`，
  该文件的循环会做 `add_subdirectory` 与安装（库文件 + 清单 + 目录里的资源）。
- **JS 插件**：只要有清单 + 脚本（+ 自己的资源），把目录名加进同一个文件的
  `MUSICXX_EXTERN_PLUGIN_DEMO_JS`（或 `MUSICXX_EXTERN_PLUGIN_TEST_JS`）即可被
  `install(DIRECTORY ...)` 复制过去。
- **随插件分发的资源**（shader bundle、图标等）放在插件目录里：动态库插件用
  `musicxx_plugin_add_target(... ASSETS <目录>)` 让构建助手复制到产物目录旁，JS 插件直接放进去即可
  （照抄 `example_js_playing_bg/shader/`）。
- **多目标打包**（`example_native_multi`）：一个包里放多个系统/架构分支时，清单只有一份，
  库文件按 `lib/<系统>-<架构>/` 摆放（仿 APK 的 `lib/<abi>/`）。构建助手在传
  `TARGET_TAG auto` 时按当前构建目标推标签、把库放进 `<包目录>/lib/<标签>/`，
  并把清单与 `ASSETS` 放进 `<包目录>/`；每个平台/架构各构建一次、把 `lib/<标签>/` 合并进同一个
  包目录，就得到一个通用包。插件框架扫描与加载时会按当前系统与 CPU 架构选分支，插件详情页
  会显示"已选分支 / 包内分支"。规则与手工打包方式见 `docs/plugin-native-api.md` §1.3。
- **界面 kit 要随插件一起分发**（插件框架不提供 kit）：JS插件用
  `pwsh tools/sync_ui_kit.ps1` 把基础 kit（库的 `js/pluginxx_ui_kit.js`）与 musicxx 扩展 kit
  （本包 `js/musicxx_ui_kit.js`，由 `pwsh tools/gen_ui_kit.ps1` 生成）复制进插件目录，
  并在清单里写 `scripts: [pluginxx_ui_kit.js, musicxx_ui_kit.js, plugin.js]` —— 插件框架会在同一个
  JS 上下文里按这个顺序执行；清单 `scripts` 里没写 kit 的插件（例如 `example_js_async` 这类对照示例）不会被同步，
  C++ 插件不用复制，直接用 SDK 头文件里的 `musicxx::ui::kit`。
- **多脚本怎么摆**：一个插件可以放多个业务脚本（`example_js_playing_bg`、`example_js_playing_slots`、
  `example_ftp_source` 都是 6 个脚本）。它们共用同一个 JS 上下文，所以顶层 `const` / `let` / `function`
  名字必须全局唯一；顶层注册与定时器统一放在**最后一个**脚本里，前面的文件只声明常量与函数。
- 新增插件后跑一次 `pwsh tools/build_examples.ps1`，产物会复制到
  `.native/output/<平台>-<架构>-<配置>/plugins/`（原生测试用的就是这个目录）。

## 试着跑一下

```powershell
pwsh -NoProfile -File tools/build_examples.ps1              # 构建示例插件（并打包成 .zip）
pwsh -NoProfile -File tools/build_examples.ps1 -RunTests    # 顺带跑原生测试（父目录 = 插件目录）
```

在应用里试：把 `.native/output/<平台>-<架构>-<配置>/plugins/<插件>/` 打包成 `.zip` 用「从压缩包安装」（新插件默认启用）。

不点管理页也可以（AI agent / 自动化常用）：`musicxx-cli plugin install "<zip绝对路径>"`
安装（新插件默认启用），之后用 `plugin list` / `plugin logs` / `plugin reload` 控制（见
`docs/plugin-agent-cli.md`）。

## 写作参考

| 主题 | 文档 |
|---|---|
| 总入口：选形态 / 环境准备 / 第一个插件 / 注意事项 / 发布检查 | `docs/plugin-guide.md` |
| **两种形态共用的接口手册**（能力与广播：快照频道 / 官方值频道 / 动作全表 / 事件 / 插件服务 / 功能埋点 / 应用来问插件 / 约定 / 通用排障） | `docs/plugin-api.md` |
| 能力总表（id / 能不能参与 / 派发 / 主程序是否已接入 + 已接入能力的载荷与回答） | `docs/plugin-capabilities.md`（由 `tools/capabilities.def.json` 生成） |
| C++ 插件 SDK 与导出宏 | `src/sdk/include/musicxx/plugin/api/plugin_kit.h`（总头文件）与 `plugin_api.h`（musicxx 专用约定） |
| 动态库插件作者指南（清单与多目标打包 / SDK / 线程 / 常用接口的 C++ 写法 / 构建部署） | `docs/plugin-native-api.md` |
| JS 插件作者指南（目录与清单 / 生命周期 / `musicxx` 全局对象 / 排障） | `docs/plugin-js-api.md` |
| 界面（UI 项类型与字段 / 插件页面组件 / 用 kit 拼装内容 / 设置页写法） | `docs/plugin-ui.md` |
| musicxx 扩展 kit 的组件与参数（生成物） | `docs/musicxx-ui-kit.md` |
| 界面描述层的组件全集、字段与适配规则（库的生成文档） | `src/third_party/cxx_pluginxx_ui/docs/ui-schema.md` |
| 播放页背景（shader bundle 打包与 uniform 约定） | `docs/plugin-shader-bundle.md` |
| 用命令行 / MCP 装插件、刷新、看日志（给 AI agent 与自动化） | `docs/plugin-agent-cli.md` |
