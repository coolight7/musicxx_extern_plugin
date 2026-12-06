/// 安装 musicxx 的客户端专属块定义
///
/// 界面描述层（`pluginxx_ui`）本身不认识 `musicxx.*` 这些块：解析、回写、降级适配与
/// 纯文本都按这里装进去的表来（表由 `schema/musicxx-ui-blocks.def.json` 生成，
/// 生成物是 `src/gen/musicxx_ui_blocks.g.dart`）。
///
/// 解析或适配任何插件界面之前先调一次 [installMusicxxUiBlocks]；重复调用没有副作用
/// （后装的覆盖先装的，内容相同）。没装时这些块会被当成“别的客户端的块”整块忽略。
library;

import 'package:pluginxx_ui/pluginxx_ui.dart';

import 'gen/musicxx_ui_blocks.g.dart';

/// 装一次本客户端的块定义（幂等）
void installMusicxxUiBlocks() {
  installClientDefinition(
    ClientDefinition(host: kClientNamespace, blocks: kClientBlocks),
  );
}
