// 本文件由 tools/gen_ui.dart 生成，请勿手工修改。
// 定义来源：schema/ui.def.json + 客户端块定义（schema/musicxx-ui-kit.def.json + schema/musicxx-ui-blocks.def.json）

// 客户端专属块：命名空间、组件表、追加的枚举取值。

import 'package:pluginxx_ui/pluginxx_ui.dart';

/// 客户端命名空间（能力名 / 变量名 / 块名前缀）
const String kClientNamespace = 'musicxx';

/// 客户端专属块（顺序与定义文件一致）
const List<ClientBlockMeta> kClientBlocks = <ClientBlockMeta>[
  ClientBlockMeta(
    kind: 'musicxx.DirListView',
    client: 'musicxx',
    rule: AdaptRule.plainTextMono,
    plainText: ClientPlainTextKind.items,
    plainTextField: 'items',
    fields: <ClientFieldMeta>[
      ClientFieldMeta(name: 'path', type: 'text'),
      ClientFieldMeta(name: 'items', type: 'listItems'),
      ClientFieldMeta(name: 'multi', type: 'bool', def: 'false'),
      ClientFieldMeta(name: 'showPath', type: 'bool', def: 'true'),
      ClientFieldMeta(name: 'pathAction', type: 'action'),
      ClientFieldMeta(name: 'itemAction', type: 'action'),
      ClientFieldMeta(name: 'selectAction', type: 'action'),
      ClientFieldMeta(name: 'refreshAction', type: 'action'),
      ClientFieldMeta(name: 'loadMoreAction', type: 'action'),
      ClientFieldMeta(name: 'height', type: 'size'),
      ClientFieldMeta(name: 'padding', type: 'edges'),
      ClientFieldMeta(name: 'variant', type: 'enum:listVariant', enumName: 'listVariant', def: 'card'),
      ClientFieldMeta(name: 'emptyText', type: 'text'),
    ],
  ),
  ClientBlockMeta(
    kind: 'musicxx.SongListView',
    client: 'musicxx',
    rule: AdaptRule.plainTextMono,
    plainText: ClientPlainTextKind.items,
    plainTextField: 'items',
    fields: <ClientFieldMeta>[
      ClientFieldMeta(name: 'items', type: 'listItems'),
      ClientFieldMeta(name: 'layout', type: 'enum:listLayout', enumName: 'listLayout', def: 'auto'),
      ClientFieldMeta(name: 'variant', type: 'enum:listVariant', enumName: 'listVariant', def: 'card'),
      ClientFieldMeta(name: 'height', type: 'size'),
      ClientFieldMeta(name: 'padding', type: 'edges'),
      ClientFieldMeta(name: 'emptyText', type: 'text'),
      ClientFieldMeta(name: 'loading', type: 'bool', def: 'false'),
      ClientFieldMeta(name: 'itemMenu', type: 'menuItems'),
    ],
  ),
  ClientBlockMeta(
    kind: 'musicxx.AdaptLayout',
    client: 'musicxx',
    rule: AdaptRule.flatten,
    flattenFrom: 'rowBody',
    plainText: ClientPlainTextKind.blocks,
    plainTextField: 'rowBody',
    fields: <ClientFieldMeta>[
      ClientFieldMeta(name: 'columnBody', type: 'items'),
      ClientFieldMeta(name: 'rowBody', type: 'items'),
      ClientFieldMeta(name: 'columnSecondBody', type: 'items'),
      ClientFieldMeta(name: 'rowSecondBody', type: 'items'),
      ClientFieldMeta(name: 'rowBodyRatio', type: 'float', def: '0.5'),
      ClientFieldMeta(name: 'columnBodyRatio', type: 'float', def: '0.5'),
      ClientFieldMeta(name: 'enableAnimations', type: 'bool'),
    ],
  ),
  ClientBlockMeta(
    kind: 'musicxx.Shader',
    client: 'musicxx',
    rule: AdaptRule.skip,
    noBindFields: <String>['args'],
    fields: <ClientFieldMeta>[
      ClientFieldMeta(name: 'bundle', type: 'string'),
      ClientFieldMeta(name: 'args', type: 'json'),
      ClientFieldMeta(name: 'speed', type: 'float', def: '1'),
      ClientFieldMeta(name: 'maxFps', type: 'int'),
      ClientFieldMeta(name: 'animate', type: 'bool', def: 'true'),
      ClientFieldMeta(name: 'resolutionScale', type: 'float', def: '1'),
    ],
  ),
  ClientBlockMeta(
    kind: 'musicxx.AnimatedBuilder',
    client: 'musicxx',
    rule: AdaptRule.flatten,
    flattenFrom: 'child',
    plainText: ClientPlainTextKind.blocks,
    plainTextField: 'child',
    fields: <ClientFieldMeta>[
      ClientFieldMeta(name: 'values', type: 'json'),
      ClientFieldMeta(name: 'maxFps', type: 'int'),
      ClientFieldMeta(name: 'child', type: 'item'),
    ],
  ),
  ClientBlockMeta(
    kind: 'musicxx.SizeTransition',
    client: 'musicxx',
    rule: AdaptRule.flatten,
    flattenFrom: 'child',
    plainText: ClientPlainTextKind.blocks,
    plainTextField: 'child',
    fields: <ClientFieldMeta>[
      ClientFieldMeta(name: 'axis', type: 'enum:axis', enumName: 'axis', def: 'vertical'),
      ClientFieldMeta(name: 'axisAlignment', type: 'float', def: '-1'),
      ClientFieldMeta(name: 'value', type: 'value'),
      ClientFieldMeta(name: 'curve', type: 'enum:ease', enumName: 'ease'),
      ClientFieldMeta(name: 'child', type: 'item'),
    ],
  ),
  ClientBlockMeta(
    kind: 'musicxx.FadeTransition',
    client: 'musicxx',
    rule: AdaptRule.flatten,
    flattenFrom: 'child',
    plainText: ClientPlainTextKind.blocks,
    plainTextField: 'child',
    fields: <ClientFieldMeta>[
      ClientFieldMeta(name: 'value', type: 'value'),
      ClientFieldMeta(name: 'curve', type: 'enum:ease', enumName: 'ease'),
      ClientFieldMeta(name: 'child', type: 'item'),
    ],
  ),
  ClientBlockMeta(
    kind: 'musicxx.SlideTransition',
    client: 'musicxx',
    rule: AdaptRule.flatten,
    flattenFrom: 'child',
    plainText: ClientPlainTextKind.blocks,
    plainTextField: 'child',
    fields: <ClientFieldMeta>[
      ClientFieldMeta(name: 'from', type: 'value'),
      ClientFieldMeta(name: 'to', type: 'value'),
      ClientFieldMeta(name: 'value', type: 'value'),
      ClientFieldMeta(name: 'curve', type: 'enum:ease', enumName: 'ease'),
      ClientFieldMeta(name: 'child', type: 'item'),
    ],
  ),
  ClientBlockMeta(
    kind: 'musicxx.ScaleTransition',
    client: 'musicxx',
    rule: AdaptRule.flatten,
    flattenFrom: 'child',
    plainText: ClientPlainTextKind.blocks,
    plainTextField: 'child',
    fields: <ClientFieldMeta>[
      ClientFieldMeta(name: 'from', type: 'value', def: '0'),
      ClientFieldMeta(name: 'to', type: 'value', def: '1'),
      ClientFieldMeta(name: 'value', type: 'value'),
      ClientFieldMeta(name: 'curve', type: 'enum:ease', enumName: 'ease'),
      ClientFieldMeta(name: 'child', type: 'item'),
    ],
  ),
  ClientBlockMeta(
    kind: 'musicxx.RotationTransition',
    client: 'musicxx',
    rule: AdaptRule.flatten,
    flattenFrom: 'child',
    plainText: ClientPlainTextKind.blocks,
    plainTextField: 'child',
    fields: <ClientFieldMeta>[
      ClientFieldMeta(name: 'from', type: 'value', def: '0'),
      ClientFieldMeta(name: 'to', type: 'value', def: '1'),
      ClientFieldMeta(name: 'value', type: 'value'),
      ClientFieldMeta(name: 'curve', type: 'enum:ease', enumName: 'ease'),
      ClientFieldMeta(name: 'child', type: 'item'),
    ],
  ),
];
