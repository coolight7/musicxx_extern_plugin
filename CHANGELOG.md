# 变更记录（框架 / SDK / 插件框架库）

这个文件只记**会影响插件开发者与接入方**的改动：协议、ABI、行为约定、破坏性变更。
细节说明在各篇插件开发文档里（`docs/`），这里给"从哪一版开始不一样了"。

版本按插件框架版本号（格式 `<年>.<月日>.<小版本号>`，见 `lib/src/version.dart`、
`src/include/musicxx_extern_plugin_api.h` 与 `docs/version-history.md`）与 git commit 记。

### 原生插件 SDK 改名（原生插件需重编）
- 跟着 `cxx_pluginxx` 的命名统一，musicxx 侧给原生插件用的宏与类型把 `Iface` 改成 `Interface`、
  阶段名 `IMPL` 改成 `IMPLEMENTATION`。**结构体布局、IID 字符串、JSON 协议都不变**，按旧头编译好的
  原生插件库照常加载；要用新头重新编译的插件源码得改成新名：
  - `MUSICXX_PLUGIN_IFACE_*` → `MUSICXX_PLUGIN_INTERFACE_*`（`HOST` / `UI` / `KIND` 与预留表那组）
  - `MusicxxPluginHostIface` / `MusicxxPluginUIIface` / `MusicxxPluginKindIface` → `…Interface`；
    `MusicxxPluginIfaces` → `MusicxxPluginInterfaces`
  - `MUSICXX_CAPABILITY_IMPLS_*` → `MUSICXX_CAPABILITY_IMPLEMENTATIONS_*`
  - `MUSICXX_CAPABILITY_PHASE_IMPL` → `MUSICXX_CAPABILITY_PHASE_IMPLEMENTATION`，
    `MUSICXX_CAPABILITY_PHASE_MASK_IMPL` → `MUSICXX_CAPABILITY_PHASE_MASK_IMPLEMENTATION`，
    `MUSICXX_EXTERN_PLUGIN_CAPABILITY_PHASE_IMPL` → `MUSICXX_EXTERN_PLUGIN_CAPABILITY_PHASE_IMPLEMENTATION`
  - `musicxx::plugin::CapabilityPhase::Impl` → `musicxx::plugin::CapabilityPhase::Implementation`
- **JS 插件不用改**：插件描述里的 `impls`、阶段字符串 `"impl"` / `"before"` / `"after"` 以及能力、
  广播的 id 都没动。

### 插件 id 与能力超时
- 插件 id 只允许 ASCII 字母、数字、`_`、`-`，**不再允许 `.`**；`CON` / `PRN` / `AUX` / `NUL` /
  `COM1`–`COM9` / `LPT1`–`LPT9`（不分大小写）也不能当 id。id 会当目录名用，`.` 能拼出 `..` 越界路径。
  扫描与安装预检对这类清单判 `valid=false`（原因写明 `invalid plugin name`），`plugin_load` 以参数错拒绝。
  已经装好的旧插件如果 id 含 `.` 或保留名，需要改 `plugin.yaml` 里的 `name` 并改目录名。
- 应用能力声明表里等用户操作与联网的 7 条能力（`musicxx.ui.dialog`、`musicxx.ui.overlay.show`、
  `musicxx.ui.drive.pickSongs` / `musicxx.ui.drive.pickDir` / `musicxx.ui.drive.browse`、
  `musicxx.net.fetch`、`musicxx.net.download`）的 `timeoutMs` 由 `5000` 改成 `0`（不限制）。
  JS 插件发起应用能力调用时也按「调用方预算与声明上限里最小的正数」算有效超时，与原生插件同一套规则。
- 事件 `seq`：每条真正入队的事件（含队满时补发的溢出提示）只占一个号，由原子自增分配。
  JS 侧一个插件内的等待编号（JS→原生、JS→JS、能力与裁决处理器）也只从一个计数器分配，不再撞号。

### 界面模型（原生插件需重编）
- `cxx_pluginxx_ui` 的界面模型从「所有 kind 字段的扁平并集」改成「公共头 `Item` + 每个 kind 一个子类」
  （`include/pluginxx/ui/gen/model.g.h`，成员名 = JSON 字段名）：
  - **原生插件重编**：插件 ABI 代次 10 → 11。`build::` 与 `kit` 返回 `ItemPtr`（`std::unique_ptr<Item>`），
    `Document::blocks` / `ListItem.custom` / `ClientField.blocks` 改 `std::vector<ItemPtr>`，
    `resolveItem` / `resolveDocument` 返回 `ItemPtr`；`Item` 不再是值类型（不能写 `std::vector<Item>`），
    子类用 `as<TextItem>(item)` 取（`pluginxx/ui.h` 带下全部头）。
  - **JSON 协议一个字段都不改**：字段名、默认值、`schemaVersion` 2、`uiApiVersion` 7 都不变，
    JS 插件与已有内容不用改。
  - 绑定写到该 kind 没有的字段：以前静默接受（写进并集字段，渲染层用不到），现在记一条告警
    （`ResolveReport`）。
  - 大小：C++ 一个 `Text` 块 11560 → 504 字节（`Item` 基类 272）；Dart 一个 `Text` 块约 2079 → 144 字节。
  - 拷贝构造与赋值补上「有没有给」标记：拷贝列表块（`ListViewBaseItem` / `ListViewItem`）不再丢掉
    「显式写了 `padding`」这一项（`hasPadding`）。Dart 侧本来就是对的，只有 C++ 漏了。

### 界面
- 描述层不再有中立块 `Diff` / `Diagram`：差异对比与状态图是客户端自己的界面形态，现在由需要它们的客户端
  在自己的客户端定义里声明（终端客户端是 `agentxx.Diff` / `agentxx.Diagram`）。本客户端不实现它们，
  插件写了会被当成“别的客户端的块”整块忽略（不看 `fallback`，也不展开子块）。要两边都能看到的内容，
  用 `Text`（`mono: true`）给一份文本。
- 加载动画：新增 `Spinner` 块（`active` / `intervalMs` / `color`）与 `Collapse.loading`。
  **前导标记与加载动画的形态由客户端决定**，本客户端用 svg 图标旋转（不是字符动画），换版本时
  样子可能变；插件只依赖“在加载”这个语义。
- 字段补齐：`Progress.thresholds` / `Progress.width`（阈值配色、固定宽度）、`KV.sep`
  （缺省的 ` : ` 在图形界面里按留白画，写别的分隔符才画字符）、`Control.step`（数值按步长对齐）、
  `SizedBox.aspect` / `Image.aspect`（按宽高比定尺寸）。
- 描述层新增 `GestureDetector` / `GestureListener` / `MouseRegion`（界面组件版本抬到 6）：插件界面可以接
  `GestureDetector` 的全部回调——单击 / 双击 / 左键长按 / 右键 / 中键 / 单向拖动 / 平移 / 缩放 / 压感，
  以及按下 / 开始 / 移动 / 结束 / 取消这些过程；另有原始指针过程（按下 / 移动 / 抬起 / 取消 / 滚轮 /
  触控板平移缩放）与鼠标悬停。回调动作的参数里带 `pointer`（位置 / 设备类型 / 按键 / 位移 / 缩放 /
  旋转 / 速度 / 压力）。客户端不声明这三个块时自动展开子块，内容照常显示。
  缩放 / 平移 / 单向拖动三组不能同时生效（同时写只接优先级高的那一组，日志里有警告）；
  中键只有 down / up / cancel（Flutter 没提供“中键单击完成”回调）。写法见 `docs/plugin-ui.md` §2.5.2。
- 描述层新增共享基础块 `ValueScope`（界面组件版本抬到 7）：在子树里声明一组具名值，`values` 是条目数组
  `[{ id, value, final? }]`；`final: true` 是只读值，其余是可写值（初值取一次、按块 `id` 保留，由
  `musicxx.ui.valueScope.write` 写入，`args.set` 是 `[{ id, value }]` 条目数组）。`event.*` 事件来源
  （含 `event.unitDeltaX/Y`）与写入只在 musicxx 客户端生效；手势直接写值，所有组件的同步计算表达式
  当场读到新值。不声明 `ValueScope` 的客户端按 `adapt` 展开 `child`。
- 槽位不再一律包 `IgnorePointer`：纯展示块自动不参与命中，写了手势 / 按钮 / `action` 的块
  可以响应（铺在内容下面的槽位仍只在前景没命中的区域生效）。播放页背景拖动来源 `musicxx.pointer.drag`
  已删除（示例『倒影』改用 `ValueScope` + `GestureDetector` 平移：与播放页整页下滑在同一指针上竞争，
  竖向拖动归整页下滑，横向等其它方向归背景；`GestureListener` 原始指针不参加竞争，会和整页下滑同时响应）。
  写法见 `docs/plugin-ui.md` §2.5.3。
- 界面 kit 模板（`js/pluginxx_ui_kit.js` / `js/musicxx_ui_kit.js` 与 C++ / Dart 的 kit 展开器）：
  `$map` 节点可以写 `item` 给当前项换名（缺省还是 `item`），嵌套映射因此还能读到外层项；
  `$` 开头但不是合法变量名的文本（例如 `$100`）按普通文本原样保留；JS 侧补上
  `kit.expandTemplate`（与 C++ `expandKitTemplate`、Dart `KitRuntime.expandNode` 同一个函数）。
  已随包分发的 kit 文件要重新复制进插件目录（`tools/sync_ui_kit.ps1`）。

### 重构
- 插件框架和接口都大幅重构，大幅简化概念、文档、开发难度，根据`musicxx_extern_plugin/2f701b7` 及之前版本编写的插件都需要重写