# 变更记录（框架 / SDK / 插件框架库）

这个文件只记**会影响插件开发者与接入方**的改动：协议、ABI、行为约定、破坏性变更。
细节说明在各篇插件开发文档里（`docs/`），这里给"从哪一版开始不一样了"。

版本按插件框架版本号（格式 `<年>.<月日>.<小版本号>`，见 `lib/src/version.dart`、
`src/include/musicxx_extern_plugin_api.h` 与 `docs/version-history.md`）与 git commit 记。

### 新增（未发布）：`musicxx.SongListView` 的 `loading`

一句话：**结果还在取的时候，让客户端画列表的加载占位**，不要自己拼一行“正在搜索”。

- 声明：`{ "kind": "musicxx.SongListView", "loading": true, "items": [] }`（描述层 `schema/ui.def.json`）；
- 主程序在这一块的位置画与内置列表同一套的**闪光骨架**（`XXShimmerList`），不看 `items` 也不看 `emptyText`；
  取到结果后去掉这个标记、把结果放进 `items` 再 `slot.update` 一次就行；
- 默认 `false`，不写就是普通列表；其它客户端适配时与普通列表一样（`plainTextMono`）；
- 不涉及 C ABI，不用重建插件框架库（只是描述层字段）。

### 约定（未发布）：`musicxx.SongListView` 第一行是歌名，`data.song.name` 不带音视频后缀

一句话：**列表上显示的是歌名（`c.ogg` → `c`），不是文件名**；进歌单、播放页、历史记录显示的也是它。

- 行高与排版跟内置歌曲列表一致（行高固定 220，第一行歌名、第二行 `subtitle`）；
- `data.song.name` 是歌名：给了就显示它，没给就退回条目 `title`（那时后缀要自己在 `title` 里去掉）；
- `data.song.fileName` 是完整文件名（`c.ogg`），播放 / 缓存 / 下载按它走，**不要去后缀**；
- 只去已知音视频后缀（与扫描表同一套），`07. 夜曲` 这种名字不动；本项只改文档与示例，不改声明。

### 重构
- 插件框架和接口都大幅重构，大幅简化概念、文档、开发难度，根据`musicxx_extern_plugin/2f701b7` 及之前版本编写的插件都需要重写