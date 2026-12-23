# musicxx 客户端专属块

> 本文件由 `tools/gen_ui.dart` 生成，请勿手工修改。
> 定义来源：`schema/musicxx-ui-kit.def.json + schema/musicxx-ui-blocks.def.json`

这些块只属于 `musicxx`：其它客户端遇到它们会整块忽略（不是“不支持”，而是不属于自己）。字段解析与回写按定义里的字段表完成。

| 块 | 不支持时的降级 | 展开字段 | 纯文本配方 |
|---|---|---|---|
| `musicxx.DirListView` | plainTextMono | — | items（items） |
| `musicxx.SongListView` | plainTextMono | — | items（items） |
| `musicxx.AdaptLayout` | flatten | rowBody | blocks（rowBody） |
| `musicxx.Shader` | skip | — | fallback |
| `musicxx.LocalVars` | flatten | child | blocks（child） |
| `musicxx.AnimatedBuilder` | flatten | child | blocks（child） |
| `musicxx.SizeTransition` | flatten | child | blocks（child） |
| `musicxx.FadeTransition` | flatten | child | blocks（child） |
| `musicxx.SlideTransition` | flatten | child | blocks（child） |
| `musicxx.ScaleTransition` | flatten | child | blocks（child） |
| `musicxx.RotationTransition` | flatten | child | blocks（child） |

## `musicxx.DirListView`

目录/文件列表（对应客户端内置的 DirList）：一层目录的条目，顶部路径栏（可带“上一级”动作）；写了 multi 才在行尾出勾选框（勾选态取条目的 selected，变化派发 selectAction）；给了 refreshAction / loadMoreAction 就能在列表内下拉刷新、滑到底加载更多；条目带 data（附加数据）时由本客户端自己解释（musicxx：data.song = 这一项是一首歌，画成歌曲样式；其他客户端按普通列表降级）；进入目录与选中态都由插件维护

| 字段 | 类型 | 必填 | 默认值 |
|---|---|---|---|
| `path` | text | 否 | — |
| `items` | listItems | 是 | — |
| `multi` | bool | 否 | false |
| `showPath` | bool | 否 | true |
| `pathAction` | action | 否 | — |
| `itemAction` | action | 否 | — |
| `selectAction` | action | 否 | — |
| `refreshAction` | action | 否 | — |
| `loadMoreAction` | action | 否 | — |
| `height` | size | 否 | — |
| `padding` | edges | 否 | — |
| `variant` | enum:listVariant | 否 | card |
| `emptyText` | text | 否 | — |

## `musicxx.SongListView`

歌曲结果列表（对应客户端内置的歌曲列表）：条目只需要 data.song（type / src / artist / name / fileName / size / durationMs / cover，与 musicxx.DirListView 的歌曲项同一套写法）；行样式、点行播放（整份结果当作播放队列）、内置歌曲菜单、空列表提示都由客户端画；loading 为真表示结果还在取：客户端只画列表的加载占位（闪光占位），不看 items 也不看 emptyText，取到以后去掉这个标记再给 items；itemMenu 的项排在内置菜单之后，点了派发给插件（参数带 listId / index / itemId）；进播放页跟随客户端设置，其它客户端退成文本列表

| 字段 | 类型 | 必填 | 默认值 |
|---|---|---|---|
| `items` | listItems | 是 | — |
| `layout` | enum:listLayout | 否 | auto |
| `variant` | enum:listVariant | 否 | card |
| `height` | size | 否 | — |
| `padding` | edges | 否 | — |
| `emptyText` | text | 否 | — |
| `loading` | bool | 否 | false |
| `itemMenu` | menuItems | 否 | — |

## `musicxx.AdaptLayout`

按窗口宽高比切换两套内容（对应客户端内置的 XXAdaptiveLayout）：宽高比 < 1 用 columnBody，否则用 rowBody；给了第二套就按比例分两栏（其他客户端用 rowBody）

| 字段 | 类型 | 必填 | 默认值 |
|---|---|---|---|
| `columnBody` | items | 是 | — |
| `rowBody` | items | 是 | — |
| `columnSecondBody` | items | 否 | — |
| `rowSecondBody` | items | 否 | — |
| `rowBodyRatio` | float | 否 | 0.5 |
| `columnBodyRatio` | float | 否 | 0.5 |
| `enableAnimations` | bool | 否 | — |

## `musicxx.Shader`

插件着色器（字段集照搬 shader bundle 文档；其他客户端跳过）。args 是同步计算表达式（值表达式），每帧求值，不参与变量绑定

| 字段 | 类型 | 必填 | 默认值 |
|---|---|---|---|
| `bundle` | string | 是 | — |
| `args` | json | 否 | — |
| `speed` | float | 否 | 1 |
| `maxFps` | int | 否 | — |
| `animate` | bool | 否 | true |
| `resolutionScale` | float | 否 | 1 |

## `musicxx.LocalVars`

局部变量（客户端专属，其他客户端展开子节点）：在子树里声明一组可写的局部变量。values 是名字 → 初值（字面量或值表达式；表达式在外层作用域下求值一次）；子树里所有组件的值表达式（文本 / 尺寸 / 进度 / visible / 过渡值 / AnimatedBuilder 通道 / Shader args 等）都能用 source 读到这些名字。块里的手势块、按钮、控件、列表行等用本地动作 musicxx.ui.local 写入：args.set 是名字 → 值（字面量或值表达式，按写入前的值同时求值，手势回调里另有 event.* 事件来源）。状态按 id 存在当前内容项里（内容刷新只要还有同一个 id 就保留当前值，换内容项 / 离开页面重置）

| 字段 | 类型 | 必填 | 默认值 |
|---|---|---|---|
| `id` | string | 是 | — |
| `values` | json | 否 | — |
| `child` | item | 否 | — |

## `musicxx.AnimatedBuilder`

动画作用域：声明若干通道（each 是一条同步计算表达式），子树每帧重建（其他客户端展开子节点）

| 字段 | 类型 | 必填 | 默认值 |
|---|---|---|---|
| `values` | json | 否 | — |
| `maxFps` | int | 否 | — |
| `child` | item | 否 | — |

## `musicxx.SizeTransition`

尺寸过渡：按 value（0~1）把子节点从 0 撑开 / 收拢（其他客户端展开子节点）

| 字段 | 类型 | 必填 | 默认值 |
|---|---|---|---|
| `axis` | enum:axis | 否 | vertical |
| `axisAlignment` | float | 否 | -1 |
| `value` | value | 否 | — |
| `curve` | enum:ease | 否 | — |
| `child` | item | 否 | — |

## `musicxx.FadeTransition`

透明度过渡：按 value（0~1）淡入淡出（其他客户端展开子节点）

| 字段 | 类型 | 必填 | 默认值 |
|---|---|---|---|
| `value` | value | 否 | — |
| `curve` | enum:ease | 否 | — |
| `child` | item | 否 | — |

## `musicxx.SlideTransition`

位移动画：按 value（0~1）从 from 移到 to（单位 = 自身尺寸的倍数；其他客户端展开子节点）

| 字段 | 类型 | 必填 | 默认值 |
|---|---|---|---|
| `from` | value | 否 | — |
| `to` | value | 否 | — |
| `value` | value | 否 | — |
| `curve` | enum:ease | 否 | — |
| `child` | item | 否 | — |

## `musicxx.ScaleTransition`

缩放动画：按 value（0~1）从 from 缩放到 to（其他客户端展开子节点）

| 字段 | 类型 | 必填 | 默认值 |
|---|---|---|---|
| `from` | value | 否 | 0 |
| `to` | value | 否 | 1 |
| `value` | value | 否 | — |
| `curve` | enum:ease | 否 | — |
| `child` | item | 否 | — |

## `musicxx.RotationTransition`

旋转动画：按 value（0~1）从 from 转到 to（单位 = 圈数；其他客户端展开子节点）

| 字段 | 类型 | 必填 | 默认值 |
|---|---|---|---|
| `from` | value | 否 | 0 |
| `to` | value | 否 | 1 |
| `value` | value | 否 | — |
| `curve` | enum:ease | 否 | — |
| `child` | item | 否 | — |
