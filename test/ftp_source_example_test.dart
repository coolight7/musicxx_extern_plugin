/// `example_ftp_source` 的集成测试（真实原生库 + 真实 JS 运行时 + 本地假 FTP 服务器）
///
/// 覆盖：
/// - 账号：表单字段 → 保存到插件 KV → 摘要视图不回显密码；
/// - 浏览：列目录（MLSD）、目录优先排序、按名称筛选、进入子目录、下拉刷新与滚到底加载更多；
///   只有音视频文件当歌曲（lrc / txt / 封面只给普通文件行，视频算歌）；
/// - 播放：`musicxx.player.source.resolve` 返回本机 http 地址 + `kind: url`，同一文件复用同一个地址；
/// - 转流：GET / HEAD / 单区间 Range（206 / 416）/ 服务器不支持 REST、SIZE 时的退化行为；
/// - 搜索类型：关键词变了才重搜；搜完由插件推送结果（刷新时带上次的搜索词，不是空变量）；
/// - 换账号后旧地址失效、插件卸载后端口释放。
///
/// 假 FTP 服务器只实现这个示例用到的命令（`USER` / `PASS` / `OPTS` / `FEAT` / `TYPE` / `EPSV` /
/// `PASV` / `MLSD` / `LIST` / `SIZE` / `REST` / `RETR` / `QUIT`）。
/// 前置：先跑 `tools/build_examples.ps1`（Windows）或 `tools/build_examples.sh`（Linux/macOS），
/// 产出原生库与 `.native/output/<平台>/plugins/` 里的示例插件；找不到时跳过。
library;

import 'dart:async';
import 'dart:convert' as convert;
import 'dart:io';
import 'dart:math' as math;
import 'dart:typed_data';

import 'package:flutter_test/flutter_test.dart';
import 'package:musicxx_extern_plugin/musicxx_extern_plugin.dart';
import 'package:path/path.dart' as path;

import 'ui_content_probe.dart';

const String pluginId = 'example_ftp_source';
const String ftpType = 'plugin.$pluginId.audio';

/// 假服务器上的文件（用可校验的内容：每字节 = 位置 % 251）
final Uint8List fileA = _bytesOf(64 * 1024 + 123);
final Uint8List fileB = _bytesOf(8 * 1024);
final Uint8List fileC = _bytesOf(3 * 1024);

Uint8List _bytesOf(int length) =>
    Uint8List.fromList(List<int>.generate(length, (int i) => i % 251));

void main() {
  final _Environment? env = _Environment.detect();

  /// 每个用例一套环境（插件状态不跨用例：账号、浏览状态、token 都在内存里）
  Future<_Harness?> start() async {
    if (env == null || !env.hasPlugin(pluginId)) {
      return null;
    }
    final _Harness harness = _Harness(env);
    addTearDown(harness.dispose);
    await harness.start();
    return harness;
  }

  bool unsupported() {
    if (env == null || !env.hasPlugin(pluginId)) {
      markTestSkipped(
        '未找到原生插件框架库或示例插件，跳过（先跑 tools/build_examples.ps1（Windows）'
        '或 tools/build_examples.sh（Linux/macOS）产出原生库与示例插件）',
      );
      return true;
    }
    return false;
  }

  test('账号：填表 → 保存 → 摘要不回显密码', () async {
    if (unsupported()) {
      return;
    }
    final _Harness harness = (await start())!;

    // 第一次进账号页：没配置 → 直接是表单，字段是缺省值
    final Map<String, Object?> form = await harness.accounts(
      const <String, Object?>{},
    );
    expect(_controlValue(form, 'host'), '');
    expect(_controlValue(form, 'port'), 21);
    expect(
      _controlValue(form, 'encoding'),
      isNull,
      reason: '编码是一排按钮（Button 块），不是 Control',
    );
    expect(_controlValue(form, 'timeoutSec'), 10);

    // 逐个字段填（控件的 action 只报 id 与 value，插件记在内存草稿里）
    await harness.setField('host', '127.0.0.1');
    await harness.setField('port', harness.ftp.port);
    await harness.setField('user', 'test');
    await harness.setField('password', '123456');
    await harness.setField('rootPath', '/Music');
    await harness.setField('encoding', 'utf-8');

    final Map<String, Object?> saved = await harness.accounts(
      const <String, Object?>{'op': 'save'},
    );
    final List<String> texts = _textsOf(saved);
    expect(
      texts.any((String text) => text.contains('已保存到本机')),
      isTrue,
      reason: '保存后应有一句提示: $texts',
    );

    final Map<String, Object?> probe = await harness.probe();
    expect(probe['configured'], isTrue);
    expect('${probe['fingerprint']}', matches(RegExp(r'^[0-9a-f]{8}$')));
    expect((probe['account']! as Map)['rootPath'], '/Music');

    // 账号存进了插件 KV（密码只在存储与内存里）
    final Map<Object?, Object?> stored = (harness.kv['account']! as Map)
        .cast<Object?, Object?>();
    expect(stored['password'], '123456');
    expect(stored['port'], harness.ftp.port);

    // 摘要页：密码不回显（只有"已保存（不回显）"这一句）
    final List<String> summaryTexts = _textsOf(saved);
    expect(
      summaryTexts.any((String text) => text == '已保存（不回显）'),
      isTrue,
      reason: '摘要里密码一栏只写"已保存（不回显）": $summaryTexts',
    );
    expect(
      summaryTexts.any((String text) => text.contains('123456')),
      isFalse,
      reason: '密码不能出现在页面文本里',
    );

    // 编辑：密码输入框从空开始（留空 = 不修改）
    final Map<String, Object?> edit = await harness.accounts(
      const <String, Object?>{'op': 'edit'},
    );
    expect(_controlValue(edit, 'password'), '');
    expect(_controlValue(edit, 'host'), '127.0.0.1');

    // 测试连接：真的去登录 + 读根路径
    final Map<String, Object?> tested = await harness.accounts(
      const <String, Object?>{'op': 'test'},
    );
    final List<String> testedTexts = _textsOf(tested);
    expect(
      testedTexts.any((String text) => text.contains('连接成功')),
      isTrue,
      reason: '测试连接应成功: $testedTexts',
    );
    expect(harness.ftp.loginCount, greaterThan(0));
  }, timeout: const Timeout(Duration(seconds: 90)));

  test('账号：没配置时点「取消」也回到表单（空状态不报错）', () async {
    if (unsupported()) {
      return;
    }
    final _Harness harness = (await start())!;

    final Map<String, Object?> form = await harness.accounts(
      const <String, Object?>{'op': 'view'},
    );
    expect(_controlValue(form, 'host'), '', reason: '没配置时直接给表单');

    // 取消：草稿清掉之后仍然要有可显示的内容（摘要页没有账号会没有可列的项）
    final Map<String, Object?> cancelled = await harness.accounts(
      const <String, Object?>{'op': 'cancel'},
    );
    expect(
      _controlValue(cancelled, 'host'),
      isNotNull,
      reason: '取消后应回到表单，而不是一张空摘要',
    );
    expect(_controlValue(cancelled, 'port'), 21);
  }, timeout: const Timeout(Duration(seconds: 60)));

  test('网盘：声明可浏览 + drive.list 分页 + drive.search', () async {
    if (unsupported()) {
      return;
    }
    final _Harness harness = (await start())!;

    // 0) 还没配置账号：能力回 ok:false（主程序提示，而不是一直转圈）
    final Map<String, Object?> noAccount = await harness.call(
      'drive.list',
      <String, Object?>{'path': '/', 'offset': '', 'limit': 10},
    );
    expect(noAccount['ok'], false);
    // 提示语现在是英文句子 + 中文提示（示例插件的提示文案改成了英文，见它的 plugin.js）
    expect('${noAccount['error']}', contains('FTP account'));

    await harness.configureAccount();

    // 1) 声明：同一个类型两个分类（「文件夹」完整能力 + 「按名称」换能力名）
    final List<Map<String, Object?>> declarations = harness.browseDeclarations;
    expect(declarations.length, 2, reason: '示例声明了两个分类');
    // 分类 id 的写法由主程序校验（只允许小写字母 / 数字 / _ / -）：示例要照着写，
    // 否则插件装上去只会在日志里留一行"声明可浏览来源失败"，界面里少一个分类
    for (final Map<String, Object?> item in declarations) {
      expect(
        RegExp(r'^[a-z0-9_-]{1,32}$').hasMatch('${item['view']}'),
        true,
        reason: 'view 只能小写字母 / 数字 / _ / -：${item['view']}',
      );
    }
    final Map<String, Object?> declared = declarations.firstWhere(
      (Map<String, Object?> item) => item['view'] == 'dir',
    );
    expect(declared['id'], ftpType);
    expect(declared['root'], '/');
    expect(declared['search'], true);
    final Map<String, Object?> caps = (declared['capabilities']! as Map)
        .cast<String, Object?>();
    expect(caps['list'], 'drive.list');
    expect(caps['search'], 'drive.search');
    // 整目录读歌不再有单独的能力（应用逐层用 drive.list 翻到底）
    expect(caps.containsKey('resolveSongs'), false);
    // 另一个分类：换了自己的能力名，不让下载
    final Map<String, Object?> byName = declarations.firstWhere(
      (Map<String, Object?> item) => item['view'] == 'byname',
    );
    expect(byName['order'], 20);
    expect(byName['download'], false);
    expect(
      (byName['capabilities']! as Map)['list'],
      'drive.list.byName',
      reason: '每个分类可以换自己的能力名',
    );

    // 2) drive.list：目录优先，按 offset / limit 切片
    final Map<String, Object?> first = await harness.call(
      'drive.list',
      <String, Object?>{'path': '/Music', 'offset': '', 'limit': 2},
    );
    expect(first['ok'], true);
    final List<Map<String, Object?>> page1 = _driveEntriesOf(first['entries']);
    expect(page1.length, 2);
    expect(page1.first['name'], 'sub');
    expect(page1.first['isDir'], true);
    expect(first['next'], '2');
    final Map<String, Object?> file = page1.last;
    expect(file['isDir'], false);
    final Map<String, Object?> song = (file['song']! as Map)
        .cast<String, Object?>();
    expect(song['type'], ftpType, reason: '歌曲要带自己声明的音源类型');
    expect(
      '${song['src']}',
      contains('/Music/'),
      reason: 'src 是插件自己的资源 id（账号指纹 + 路径）',
    );
    expect(song['fileName'], file['name']);

    final Map<String, Object?> second = await harness.call(
      'drive.list',
      <String, Object?>{'path': '/Music', 'offset': '2', 'limit': 2},
    );
    expect(_driveEntriesOf(second['entries']).length, 2);
    expect(second['next'], '', reason: '最后一页的 next 是空串');

    // 2.2) 不是音视频的文件（readme.txt / lrc / 封面）不能当歌：
    // 给了 song 主程序就当这一条能播，点行去解析播放必然失败。它们只显示成普通文件行。
    final List<Map<String, Object?>> page2 = _driveEntriesOf(second['entries']);
    final Map<String, Object?> textFile = page2.firstWhere(
      (Map<String, Object?> item) => item['name'] == 'readme.txt',
    );
    expect(textFile['isDir'], false, reason: '普通文件还是一个文件行');
    expect(
      textFile.containsKey('song'),
      false,
      reason: '不是音视频的文件不能带 song（否则加进歌单后播放必然失败）',
    );

    // 2.5) 另一个分类：`drive.list.byName` 把子目录里的歌摊平成一屏（不带文件夹行）
    final Map<String, Object?> flat = await harness.call(
      'drive.list.byName',
      <String, Object?>{
        'view': 'byname',
        'path': '/Music',
        'offset': '',
        'limit': 10,
      },
    );
    expect(flat['ok'], true);
    final List<Map<String, Object?>> flatEntries = _driveEntriesOf(
      flat['entries'],
    );
    expect(flatEntries.isNotEmpty, true);
    expect(
      flatEntries.every((Map<String, Object?> item) => item['isDir'] == false),
      true,
      reason: '「按名称」只给歌曲行，不给文件夹',
    );
    expect(
      flatEntries.map((Map<String, Object?> item) => item['name']).toList(),
      <String>['a.mp3', 'b.flac', 'c.ogg', 'd.mkv'],
      reason: '只摊平音视频文件：readme.txt / c.lrc 不进这个分类，视频算歌',
    );
    expect(flat['total'], 4);
    expect(flat['next'], '');

    // 3) drive.search：只在当前目录里按名字找
    final Map<String, Object?> found = await harness.call(
      'drive.search',
      <String, Object?>{'path': '/Music', 'keyword': 'FLAC'},
    );
    expect(
      _driveEntriesOf(found['entries']).map((item) => item['name']).toList(),
      <String>['b.flac'],
    );

    // 名字匹配上的普通文件照样列出来（与目录列表一致），但只是文件行，不是歌
    final Map<String, Object?> textFound = await harness.call(
      'drive.search',
      <String, Object?>{'path': '/Music', 'keyword': 'readme'},
    );
    final List<Map<String, Object?>> textEntries = _driveEntriesOf(
      textFound['entries'],
    );
    expect(textEntries.length, 1);
    expect(textEntries.single['name'], 'readme.txt');
    expect(
      textEntries.single.containsKey('song'),
      false,
      reason: '不是音视频的文件不能带 song',
    );

    // 4) 整目录读歌：应用逐层用 drive.list 翻到底（示例只要分页写对就行）
    final Map<String, Object?> firstPage = await harness.call(
      'drive.list',
      <String, Object?>{'path': '/Music', 'offset': '', 'limit': 2},
    );
    expect(firstPage['ok'], true);
    expect(_driveEntriesOf(firstPage['entries']).length, 2);
    expect('${firstPage['next']}'.isNotEmpty, true, reason: '还有下一页');
    final Map<String, Object?> nextPage = await harness.call(
      'drive.list',
      <String, Object?>{
        'path': '/Music',
        'offset': firstPage['next'],
        'limit': 2,
      },
    );
    expect(nextPage['ok'], true);
    expect(
      _driveEntriesOf(nextPage['entries']).isNotEmpty,
      true,
      reason: '按 next 能继续读',
    );
  }, timeout: const Timeout(Duration(seconds: 60)));

  test('网盘：写能力（新建 / 重命名 / 删除 / 条目信息）', () async {
    if (unsupported()) {
      return;
    }
    final _Harness harness = (await start())!;
    await harness.configureAccount();

    // 声明里带 write 与四个写能力：主程序据此才出「新建 / 重命名 / 删除 / 条目信息」
    final Map<String, Object?> declared = harness.browseDeclarations.firstWhere(
      (Map<String, Object?> item) => item['view'] == 'dir',
    );
    expect(declared['write'], true);
    final Map<String, Object?> caps = (declared['capabilities']! as Map)
        .cast<String, Object?>();
    for (final String name in <String>['mkdir', 'rename', 'remove', 'info']) {
      expect(caps.containsKey(name), true, reason: '声明里要给出 $name');
    }

    // 1) 新建目录（FTP MKD）
    final Map<String, Object?> made = await harness.call(
      'drive.mkdir',
      <String, Object?>{'parent': '/Music', 'name': 'newDir'},
    );
    expect(made['ok'], true);
    expect(made['path'], '/Music/newDir');
    expect(harness.ftp.dirs.contains('/Music/newDir'), true);

    // 名字空 / 带斜线：本地就拦掉，不发命令
    final Map<String, Object?> badName = await harness.call(
      'drive.mkdir',
      <String, Object?>{'parent': '/Music', 'name': 'a/b'},
    );
    expect(badName['ok'], false);

    // 2) 重命名（FTP RNFR + RNTO）
    final Map<String, Object?> renamed = await harness.call(
      'drive.rename',
      <String, Object?>{'path': '/Music/a.mp3', 'newName': 'a2.mp3'},
    );
    expect(renamed['ok'], true);
    expect(renamed['path'], '/Music/a2.mp3');
    expect(harness.ftp.files.containsKey('/Music/a2.mp3'), true);
    expect(harness.ftp.files.containsKey('/Music/a.mp3'), false);

    // 3) 删除：文件走 DELE，目录走 RMD（示例先试 DELE，失败再 RMD）
    final Map<String, Object?> removed = await harness.call(
      'drive.remove',
      <String, Object?>{
        'paths': <String>['/Music/a2.mp3', '/Music/newDir'],
      },
    );
    expect(removed['ok'], true);
    expect(removed['removed'], 2);
    expect(harness.ftp.files.containsKey('/Music/a2.mp3'), false);
    expect(harness.ftp.dirs.contains('/Music/newDir'), false);

    // 删不存在的东西：报错（主程序据此提示，不会把列表里的行去掉）
    final Map<String, Object?> missing = await harness.call(
      'drive.remove',
      <String, Object?>{
        'paths': <String>['/Music/nothing.mp3'],
      },
    );
    expect(missing['ok'], false);
    expect('${missing['error']}'.isNotEmpty, true);

    // 4) 条目信息：名字 + 大小
    final Map<String, Object?> info = await harness.call(
      'drive.info',
      <String, Object?>{'path': '/Music/b.flac'},
    );
    expect(info['ok'], true);
    expect(info['title'], 'b.flac');
    final String pairs = '${info['pairs']}';
    expect(pairs, contains('大小'));
    expect(pairs, contains('文件'));
  }, timeout: const Timeout(Duration(seconds: 60)));

  test('播放：解析出本机地址，GET / HEAD / Range 都能读到原字节', () async {
    if (unsupported()) {
      return;
    }
    final _Harness harness = (await start())!;
    await harness.configureAccount();
    final String fingerprint = '${(await harness.probe())['fingerprint']}';

    final Map<String, Object?>? verdict = await harness.resolve(
      '$fingerprint/Music/a.mp3',
    );
    expect(verdict, isNotNull, reason: '本插件自己的音源类型应当被接管');
    final String url = '${verdict!['path']}';
    expect(verdict['kind'], 'url');
    expect(url, startsWith('http://127.0.0.1:'));
    expect(url, matches(RegExp(r'/s/[0-9a-f]{32}$')));

    // 同一个 (账号, 路径) 再解析：地址不变（播放器 / 缓存流会拿它做缓存键）
    final Map<String, Object?>? again = await harness.resolve(
      '$fingerprint/Music/a.mp3',
    );
    expect('${again!['path']}', url);

    final HttpClient client = HttpClient();
    addTearDown(client.close);

    final _HttpResult full = await harness.httpGet(client, url);
    expect(full.status, 200);
    expect(full.contentLength, fileA.length);
    expect(full.acceptRanges, 'bytes');
    expect(full.contentType, 'audio/mpeg');
    expect(full.body.length, fileA.length);
    expect(full.body.sublist(0, 64), fileA.sublist(0, 64));
    expect(
      full.body.sublist(fileA.length - 64),
      fileA.sublist(fileA.length - 64),
    );

    final _HttpResult head = await harness.httpGet(client, url, method: 'HEAD');
    expect(head.status, 200);
    expect(head.contentLength, fileA.length);
    expect(head.body, isEmpty);

    final _HttpResult partial = await harness.httpGet(
      client,
      url,
      headers: <String, String>{'Range': 'bytes=1024-2047'},
    );
    expect(partial.status, 206);
    // 示例只支持「单区间」，结束位置一律做到文件末尾（播放器按 Content-Range 读自己需要的那段）；
    // 这样不需要在 JS 里截断数据片，也不会让 Content-Length 与正文对不上。
    expect(
      partial.contentRange,
      'bytes 1024-${fileA.length - 1}/${fileA.length}',
    );
    expect(partial.contentLength, fileA.length - 1024);
    expect(partial.body, fileA.sublist(1024));

    final _HttpResult suffix = await harness.httpGet(
      client,
      url,
      headers: <String, String>{'Range': 'bytes=-100'},
    );
    expect(suffix.status, 206);
    expect(suffix.body, fileA.sublist(fileA.length - 100));

    final _HttpResult open = await harness.httpGet(
      client,
      url,
      headers: <String, String>{'Range': 'bytes=${fileA.length - 10}-'},
    );
    expect(open.status, 206);
    expect(open.body, fileA.sublist(fileA.length - 10));

    final _HttpResult beyond = await harness.httpGet(
      client,
      url,
      headers: <String, String>{'Range': 'bytes=${fileA.length + 100}-'},
    );
    expect(beyond.status, 416);

    // 不认识的 token → 404（服务端按 token 查表，不解析路径）
    final _HttpResult missing = await harness.httpGet(
      client,
      url.replaceFirst(RegExp(r'/s/[0-9a-f]{32}$'), '/s/deadbeef'),
    );
    expect(missing.status, 404);

    final Map<String, Object?> probe = await harness.probe();
    final Map<String, Object?> proxy = (probe['proxy']! as Map)
        .cast<String, Object?>();
    expect(proxy['running'], isTrue);
    expect(proxy['port'], greaterThan(0));
    expect(proxy['requests'], greaterThanOrEqualTo(7));
    expect(proxy['tokens'], greaterThanOrEqualTo(1));
    expect((probe['counts']! as Map)['resolveOk'], 2);
  }, timeout: const Timeout(Duration(seconds: 120)));

  test('转流：服务器不支持 REST 时退回整段 200', () async {
    if (unsupported()) {
      return;
    }
    final _Harness harness = (await start())!;
    await harness.configureAccount();
    final String fingerprint = '${(await harness.probe())['fingerprint']}';

    harness.ftp.supportRest = false;
    final Map<String, Object?>? verdict = await harness.resolve(
      '$fingerprint/Music/b.flac',
    );
    final String url = '${verdict!['path']}';

    final HttpClient client = HttpClient();
    addTearDown(client.close);
    final _HttpResult ranged = await harness.httpGet(
      client,
      url,
      headers: <String, String>{'Range': 'bytes=100-199'},
    );
    expect(ranged.status, 200, reason: '服务器不支持 REST 时从头发，响应码变回 200');
    expect(ranged.contentLength, fileB.length);
    expect(ranged.body, fileB);
  }, timeout: const Timeout(Duration(seconds: 120)));

  test('转流：服务器不支持 SIZE 时不写 Content-Length，靠关连接结束', () async {
    if (unsupported()) {
      return;
    }
    final _Harness harness = (await start())!;
    await harness.configureAccount();
    final String fingerprint = '${(await harness.probe())['fingerprint']}';

    harness.ftp.supportSize = false;
    final Map<String, Object?>? verdict = await harness.resolve(
      '$fingerprint/Music/b.flac',
    );
    final String url = '${verdict!['path']}';

    final HttpClient client = HttpClient();
    addTearDown(client.close);
    // 有 Range 也要从头读（不知道大小就算不出区间）
    final _HttpResult result = await harness.httpGet(
      client,
      url,
      headers: <String, String>{'Range': 'bytes=100-199'},
    );
    expect(result.status, 200);
    expect(result.contentLength, -1, reason: '大小未知时不写 Content-Length');
    expect(result.body, fileB);
  }, timeout: const Timeout(Duration(seconds: 120)));

  test('换账号：旧地址失效（token 全部作废）', () async {
    if (unsupported()) {
      return;
    }
    final _Harness harness = (await start())!;
    await harness.configureAccount();
    final String fingerprint = '${(await harness.probe())['fingerprint']}';

    final Map<String, Object?>? verdict = await harness.resolve(
      '$fingerprint/Music/a.mp3',
    );
    final String url = '${verdict!['path']}';
    final HttpClient client = HttpClient();
    addTearDown(client.close);
    expect((await harness.httpGet(client, url)).status, 200);

    // 换用户名 = 换账号指纹（旧歌的 src 里还是老指纹）
    await harness.setField('user', 'other');
    await harness.accounts(const <String, Object?>{'op': 'save'});
    final Map<String, Object?> probe = await harness.probe();
    expect('${probe['fingerprint']}', isNot(fingerprint));

    final _HttpResult old = await harness.httpGet(client, url);
    expect(old.status, 404, reason: '换账号后旧 token 已经作废');

    // 旧指纹的歌也不再被接管（主程序会提示"没有可用的解析实现"）
    expect(await harness.resolve('$fingerprint/Music/a.mp3'), isNull);
  }, timeout: const Timeout(Duration(seconds: 120)));

  test('自检与卸载：probe 反映状态，卸载后端口释放', () async {
    if (unsupported()) {
      return;
    }
    final _Harness harness = (await start())!;
    await harness.configureAccount();
    final String fingerprint = '${(await harness.probe())['fingerprint']}';

    // 加载时就声明了自己的音源类型（短名由插件给，主程序显示成 [FTP]）
    expect(harness.definedSources, contains(ftpType));
    expect(
      harness.definedSourceArgs.single['tag'],
      'FTP',
      reason: '列表标签里的名字由插件给',
    );

    final Map<String, Object?> before = await harness.probe();
    expect(before['netOk'], isTrue);
    expect(before['hasCodec'], isTrue, reason: '插件框架应带 textEncode/textDecode');
    expect(
      (before['proxy']! as Map)['running'],
      isFalse,
      reason: '还没人播放时不该起监听',
    );

    final Map<String, Object?>? verdict = await harness.resolve(
      '$fingerprint/Music/a.mp3',
    );
    final String url = '${verdict!['path']}';
    final Map<String, Object?> after = await harness.probe();
    expect((after['proxy']! as Map)['running'], isTrue);
    expect((after['counts']! as Map)['resolveOk'], 1);

    // 卸载：框架关掉插件的全部 socket，回环端口随即释放
    await harness.runtime.plugins.unload(pluginId);
    await harness.pumpFor(const Duration(milliseconds: 200));
    final HttpClient client = HttpClient();
    addTearDown(client.close);
    await expectLater(
      harness.httpGet(client, url),
      throwsA(anyOf(isA<SocketException>(), isA<HttpException>())),
      reason: '插件卸载后本机转流服务应当已关闭',
    );
  }, timeout: const Timeout(Duration(seconds: 120)));

  test('内置测试服务端：自己起 FTP 服务 → 填账号 → 列目录 / 播放', () async {
    if (unsupported()) {
      return;
    }
    final _Harness harness = (await start())!;

    // 挂一个临时目录当 FTP 根：两首歌 + 一个子目录
    final Directory music = Directory(path.join(harness.work.path, 'local'))
      ..createSync(recursive: true);
    File(path.join(music.path, 'one.mp3')).writeAsBytesSync(fileB);
    Directory(path.join(music.path, 'sub')).createSync();
    File(path.join(music.path, 'sub', 'two.flac')).writeAsBytesSync(fileC);

    await harness.setServerField(
      'testServerRoot',
      music.path.replaceAll('\\', '/'),
    );
    // 端口 0 = 由系统分配（避免与别的程序撞端口）
    await harness.setServerField('testServerPort', 0);
    await harness.accounts(<String, Object?>{
      'op': 'serverSwitch',
      'value': true,
    });

    final Map<Object?, Object?> server =
        (await harness.probe())['testServer']! as Map<Object?, Object?>;
    expect(server['running'], true, reason: '开关打开后测试服务端应启动：$server');
    final int port = (server['port']! as num).toInt();
    expect(port, greaterThan(0), reason: '应当拿到一个真实端口：$server');

    // 把自己的账号填到这台服务上（账号页上的「用这个服务填账号」）
    await harness.accounts(const <String, Object?>{'op': 'serverFillAccount'});
    final Map<String, Object?> saved = await harness.accounts(
      const <String, Object?>{'op': 'save'},
    );
    expect(
      _textsOf(saved).any((String text) => text.contains('已保存到本机')),
      isTrue,
    );
    final Map<String, Object?> probe = await harness.probe();
    expect(probe['configured'], isTrue);
    expect((probe['account']! as Map)['host'], '127.0.0.1');
    expect((probe['account']! as Map)['port'], port);

    // 测试连接：这一次连的是插件自己起的服务器（文件走主程序的 fs 能力）
    final Map<String, Object?> tested = await harness.accounts(
      const <String, Object?>{'op': 'test'},
    );
    expect(
      _textsOf(tested).any((String text) => text.contains('连接成功')),
      isTrue,
      reason: '应当能登录到内置测试服务端：${_textsOf(tested)}',
    );

    // 列目录：一个文件 + 一个目录
    final Map<String, Object?> listed = await harness.call(
      'drive.list',
      <String, Object?>{
        'type': ftpType,
        'view': 'dir',
        'path': '/',
        'offset': '',
        'limit': 50,
      },
    );
    expect(listed['ok'], true, reason: '$listed');
    final List<Object?> entries = listed['entries']! as List<Object?>;
    final List<String> names = <String>[
      for (final Object? item in entries) '${(item! as Map)['name']}',
    ];
    expect(names, containsAll(<String>['one.mp3', 'sub']));

    // 反复进出目录：客户端每做一件事开一条控制连接、做完 QUIT。
    // 服务端的连接名额要随着断开还回去 —— 以前 `sessions` 只加不减，累计到
    // MAX_CONNECTIONS（8）以后新连接全被 421 拒掉（表现就是“进第二个文件夹就报错”）。
    for (int i = 0; i < 12; i++) {
      final Map<String, Object?> again = await harness
          .call('drive.list', <String, Object?>{
            'type': ftpType,
            'view': 'dir',
            'path': i.isEven ? '/' : '/sub',
            'offset': '',
            'limit': 50,
          });
      expect(again['ok'], true, reason: '第 ${i + 2} 次列目录不该被拒：$again');
    }
    final Map<Object?, Object?> afterLists =
        (await harness.probe())['testServer']! as Map<Object?, Object?>;
    expect(
      afterLists['sessions'],
      0,
      reason: '做完的会话应当还回去（当前连接数归零）：$afterLists',
    );
    expect(
      (afterLists['totalSessions']! as num).toInt(),
      greaterThan(8),
      reason: '累计会话条数照常增长：$afterLists',
    );

    // 播放：解析到本机 http 地址后读回来的字节就是本地文件
    final String fingerprint = '${probe['fingerprint']}';
    final Map<String, Object?>? verdict = await harness.resolve(
      '$fingerprint/one.mp3',
    );
    expect(verdict, isNotNull, reason: '内置测试服务端的文件应当能解析');
    final HttpClient client = HttpClient();
    addTearDown(client.close);
    final _HttpResult got = await harness.httpGet(
      client,
      '${verdict!['path']}',
    );
    expect(got.status, 200);
    expect(got.body, fileB, reason: '转流读到的字节应当与本地文件完全一致');

    // 关掉开关：端口释放，账号还在（服务器关掉不影响已保存的歌单条目）
    await harness.accounts(<String, Object?>{
      'op': 'serverSwitch',
      'value': false,
    });
    final Map<Object?, Object?> stopped =
        (await harness.probe())['testServer']! as Map<Object?, Object?>;
    expect(stopped['running'], false);
  }, timeout: const Timeout(Duration(seconds: 180)));

  test('搜索类型：注册在 musicxx.ui.search.type，关键词变了才重新搜', () async {
    if (unsupported()) {
      return;
    }
    final _Harness harness = (await start())!;
    final UiContentProbe probe = harness.uiProbe();
    const String searchId = 'plugin.$pluginId.search';

    // 注册：槽位、名称、依赖的两个作用域变量
    final List<MusicxxPluginUIContent> registrations = await probe
        .registrationsOf(pluginId, slot: 'musicxx.ui.search.type');
    expect(registrations.length, 1, reason: '一份内容 = 一个搜索类型');
    expect(registrations.single.title, 'FTP 音乐');
    expect(
      registrations.single.inputs,
      containsAll(<String>[
        'scope:musicxx.search.keyword',
        'scope:musicxx.search.request',
      ]),
    );

    Map<String, Object?> context(String keyword, int request) =>
        <String, Object?>{
          'scope:musicxx.search.keyword': keyword,
          'scope:musicxx.search.request': request,
          'scope:musicxx.search.type': 'search',
        };

    // 没账号：提示先配置
    final Map<String, Object?> noAccount = await probe.jsonOf(
      searchId,
      context: context('ogg', 1),
    );
    expect(_textOf(noAccount), contains('账号'));

    // 配上假 FTP 账号（根 /Music，里面有 sub/c.ogg）
    await harness.configureAccount();

    // 要一个关键词的结果：第一次是"正在搜"（列表加载占位），再等插件自己推上来的那一份
    Future<Map<String, Object?>> searchOf(String keyword, int request) async {
      final int from = harness.events.length;
      await harness.runtime.plugins.requestUiContent(
        searchId,
        context(keyword, request),
      );
      final ({int index, UiContentResult result}) running = await probe.next(
        searchId,
        from: from,
      );
      // 正在搜：同一个歌曲列表块加 `loading`，主程序据此画加载占位（闪光骨架）
      final Map<String, Object?>? loading = _blockOf(
        running.result.json,
        'musicxx.SongListView',
      );
      expect(
        loading,
        isNotNull,
        reason: '正在搜也要给歌曲列表块（加载占位）：${running.result.json}',
      );
      expect(loading!['loading'], true, reason: '正在搜：列表要进入加载占位：$loading');
      expect(_listItemsOf(loading), isEmpty, reason: '加载占位不画条目：$loading');

      // 后台搜完（本地假服务器很快）：插件自己调 `musicxx.ui.slot.update` 推一份新内容。
      // 这一份要用主程序上次给的变量重生成 —— 用空变量会变回"输入关键词"的提示，
      // 而界面看的正是这份推送（缓存里被它替换掉），用户就会看不到结果。
      final ({int index, UiContentResult result}) pushed = await probe.next(
        searchId,
        from: running.index + 1,
        timeout: const Duration(seconds: 20),
      );
      expect(
        _textOf(pushed.result.json),
        isNot(contains('请输入搜索内容')),
        reason: '刷新时要带上次的搜索词，不能回到空关键词的样子：${pushed.result.json}',
      );
      return pushed.result.json;
    }

    // 搜完：结果区只有歌曲列表本身，列表开头不写"找到 N 首"这类提示
    final Map<String, Object?> found = await searchOf('ogg', 2);
    final List<Object?> blocks = found['blocks']! as List<Object?>;
    expect(blocks.length, 1, reason: '结果区只有列表，不写提示：$found');
    final Map<String, Object?> block = blocks.single! as Map<String, Object?>;
    expect(block['kind'], 'musicxx.SongListView', reason: '换回歌曲列表：$block');
    expect(block['loading'], isNot(true), reason: '搜完要去掉加载占位：$block');
    final List<Map<String, Object?>> items = _listItemsOf(block);
    expect(items.length, 1, reason: '只有 sub/c.ogg 带关键词 ogg：$items');
    final Map<String, Object?> songRow = items.single;
    expect('${songRow['title']}', 'c', reason: '标题是歌名（不带后缀）：$songRow');
    expect(
      songRow.containsKey('trailing'),
      false,
      reason: '搜索列表不显示文件大小：$songRow',
    );
    expect(
      '${songRow['subtitle']}',
      '/Music/sub/c.ogg',
      reason: '第二行是它在 FTP 上的路径',
    );
    final Map<Object?, Object?> audio =
        (songRow['data']! as Map<Object?, Object?>)['song']!
            as Map<Object?, Object?>;
    expect(audio['type'], ftpType);
    expect('${audio['src']}', endsWith('/Music/sub/c.ogg'));
    expect(audio['name'], 'c', reason: '歌名不带后缀（带进歌单就到处显示 c.ogg）');
    expect(audio['fileName'], 'c.ogg', reason: '完整文件名要给（播放与缓存靠它）');

    // 文件夹不进结果（歌曲列表只列能播的歌）：关键词 sub 一个都搜不到
    final Map<String, Object?> folders = await searchOf('sub', 3);
    expect(
      _listItemsOf(_blockOf(folders, 'musicxx.SongListView')),
      isEmpty,
      reason: '文件夹不进歌曲结果：$folders',
    );
    expect(
      _textOf(folders),
      contains('没有找到文件名带这个词的歌曲'),
      reason: '空结果用列表自己的空提示：$folders',
    );

    // 重新进搜索页（主程序给空关键词）：回到"没搜过"的样子，上一次的结果也清掉
    final Map<String, Object?> blank = await probe.jsonOf(
      searchId,
      context: context('', 4),
    );
    expect(_textOf(blank), contains('请输入搜索内容'));
    final Map<Object?, Object?> searchState =
        (await harness.probe())['search']! as Map<Object?, Object?>;
    expect(searchState['state'], 'idle', reason: '空关键词要清掉上一次的搜索：$searchState');
    expect((searchState['count']! as num).toInt(), 0, reason: '$searchState');
  }, timeout: const Timeout(Duration(seconds: 180)));

  test('页面内容：账号页直接给文档（{title, blocks}），不是能力的 {view} 包装', () async {
    if (unsupported()) {
      return;
    }
    final _Harness harness = (await start())!;
    final UiContentProbe probe = harness.uiProbe();
    final Map<String, Object?> view = await probe.jsonOf(
      'plugin.$pluginId.accounts',
    );

    // 形状：生成函数交出去的必须是文档本体
    // （渲染层只认 `{title, blocks}` 与块数组，包一层 `{view: …}` 会画成"没有内容块"）
    expect(view['view'], isNull, reason: '不能把能力的 {view: …} 直接交出去：$view');
    final Object? blocks = view['blocks'];
    expect(blocks, isA<List<Object?>>(), reason: '$view');
    expect(blocks! as List<Object?>, isNotEmpty, reason: '$view');

    // 内容：账号表单与「测试服务端」一段都在这一页上
    final String text = _textOf(view);
    expect(text, contains('服务器地址'));
    expect(text, contains('启动测试服务端'));
  }, timeout: const Timeout(Duration(seconds: 180)));

  test('音源解析：src 是本机路径时不报警告，安静让给后面的实现', () async {
    if (unsupported()) {
      return;
    }
    final _Harness harness = (await start())!;
    await harness.configureAccount();

    // 主程序在本地库里认出同一个文件时，会先把这首歌换成本机路径再送来
    // （`crudeSrc` / `customType` 还是插件音源，所以处理器照样会被问到）。
    // 这不是资源 id，不归插件解析：只能安静跳过，记成警告会让人以为插件坏了。
    final Map<String, Object?>? verdict = await harness.resolve(
      r'C:\0Acoolight\Music\Chinese\9420 - 麦小兜.flac',
    );
    expect(verdict, isNull, reason: '不是资源 id，不该给出解析结果：$verdict');

    final List<String> logTexts = <String>[
      for (final MusicxxPluginEvent event in harness.events)
        if (event.type == MusicxxPluginEventType.pluginLog) '${event.payload}',
    ];
    expect(
      logTexts.where((String text) => text.contains('资源 id 格式不对')),
      isEmpty,
      reason: '本机路径不是错误，不该记警告：$logTexts',
    );

    final Map<Object?, Object?> counts =
        (await harness.probe())['counts']! as Map<Object?, Object?>;
    expect(
      (counts['resolveSkipped']! as num).toInt(),
      greaterThan(0),
      reason: '跳过的那一次要计数：$counts',
    );
  }, timeout: const Timeout(Duration(seconds: 120)));
}

/* ==================== 测试环境 ==================== */

class _Harness {
  _Harness(this.env);

  final _Environment env;
  final MusicxxPluginRuntime runtime = MusicxxPluginRuntime.create();
  late final Directory work;
  late final Directory pluginRoot;
  late final _FakeFtpServer ftp;

  /// 插件 KV（`musicxx.storage` 的假实现）
  final Map<String, Object?> kv = <String, Object?>{};

  final List<String> definedSources = <String>[];

  /// 插件发出的 `musicxx.source.define` 参数（含列表标签短名 `tag`）
  final List<Map<String, Object?>> definedSourceArgs = <Map<String, Object?>>[];

  /// 插件发出的 `musicxx.source.browse` 声明
  final List<Map<String, Object?>> browseDeclarations =
      <Map<String, Object?>>[];

  /// 插件框架事件（UI 内容生成结果从这里取）
  final List<MusicxxPluginEvent> events = <MusicxxPluginEvent>[];
  final List<Map<String, Object?>> addedSongs = <Map<String, Object?>>[];
  int addSongPid = 0;
  int overlayCloseCalls = 0;
  int toastCount = 0;
  String lastToast = '';

  Future<void> start() async {
    work = Directory.systemTemp.createTempSync('musicxx_ftp_source_test');
    pluginRoot = Directory(path.join(work.path, 'plugins'))
      ..createSync(recursive: true);
    ftp = await _FakeFtpServer.start(
      files: <String, Uint8List>{
        '/Music/a.mp3': fileA,
        '/Music/b.flac': fileB,
        '/Music/sub/c.ogg': fileC,
        // 视频也是歌（主程序支持音视频）：列目录时它要带 song
        '/Music/sub/d.mkv': _bytesOf(1024),
      },
      textFiles: <String, Uint8List>{
        // 不是音视频的文件（lrc / txt / …）不能当歌：列目录时只给普通文件行
        '/Music/readme.txt': Uint8List.fromList(convert.utf8.encode('hello')),
        '/Music/sub/c.lrc': Uint8List.fromList(
          convert.utf8.encode('[00:01.00]歌词'),
        ),
      },
    );
    addTearDown(ftp.close);

    _copyPlugin();
    _registerHostActions();

    await runtime.init(
      config: MusicxxPluginRuntimeConfig(
        appVersion: '0.0.0-test',
        platform: MusicxxPluginRuntime.currentPlatform,
        language: 'zh-cn',
        userPluginDir: pluginRoot.path,
        observeEvents: true,
      ),
      libraryPath: env.libraryPath,
    );
    runtime.events.listen(events.add);
    await runtime.plugins.scan();
    await runtime.plugins.load(pluginId);
    expect(runtime.plugins.findLoaded(pluginId), isNotNull, reason: '插件应能加载');
    expect(
      (await runtime.capabilities.refreshNativeHandlers(
        MusicxxCapabilityId.playerSourceResolve,
      ))!.length,
      1,
      reason: '音源解析钩子应登记成功',
    );
    // 账号读取是顶层发起的异步动作：泵一会儿让它落地
    await pumpFor(const Duration(milliseconds: 100));
  }

  void _copyPlugin() {
    final Directory from = Directory(path.join(env.pluginRoot, pluginId));
    final Directory to = Directory(path.join(pluginRoot.path, pluginId));
    for (final FileSystemEntity entity in from.listSync(recursive: true)) {
      final String relative = path.relative(entity.path, from: from.path);
      final String target = path.join(to.path, relative);
      if (entity is Directory) {
        Directory(target).createSync(recursive: true);
      } else if (entity is File) {
        Directory(path.dirname(target)).createSync(recursive: true);
        entity.copySync(target);
      }
    }
  }

  void _registerHostActions() {
    runtime.appCapabilities.register(MusicxxCapabilityId.storageGet, (
      invocation,
    ) {
      final String key = '${invocation.args['key']}';
      if (invocation.args['namespace'] == 'config') {
        return null;
      }
      return kv[key];
    });
    runtime.appCapabilities.register(MusicxxCapabilityId.storageSet, (
      invocation,
    ) {
      kv['${invocation.args['key']}'] = invocation.args['value'];
      return <String, Object?>{'ok': true};
    });
    runtime.appCapabilities.register(MusicxxCapabilityId.storageDelete, (
      invocation,
    ) {
      kv.remove('${invocation.args['key']}');
      return <String, Object?>{'ok': true};
    });
    runtime.appCapabilities.register(MusicxxCapabilityId.storageList, (_) {
      return <String, Object?>{'keys': kv.keys.toList()..sort()};
    });
    runtime.appCapabilities.register(MusicxxCapabilityId.uiToast, (invocation) {
      ++toastCount;
      lastToast = '${invocation.args['text']}';
      return <String, Object?>{'ok': true};
    });
    runtime.appCapabilities.register(MusicxxCapabilityId.uiToast, (_) {
      return <String, Object?>{'ok': true};
    });
    runtime.appCapabilities.register(MusicxxCapabilityId.uiOverlayClose, (_) {
      ++overlayCloseCalls;
      return <String, Object?>{'ok': true, 'closed': true};
    });
    runtime.appCapabilities.register(MusicxxCapabilityId.playlistAddSong, (
      invocation,
    ) {
      addSongPid = int.tryParse('${invocation.args['pid']}') ?? 0;
      final Object? songs = invocation.args['songs'];
      if (songs is List) {
        for (final Object? item in songs) {
          if (item is Map) {
            addedSongs.add(item.cast<String, Object?>());
          }
        }
      }
      return <String, Object?>{
        'ok': true,
        'pid': addSongPid,
        'name': '测试歌单',
        'total': addedSongs.length,
        'added': addedSongs.length,
        'skipped': 0,
      };
    });
    runtime.appCapabilities.register(MusicxxCapabilityId.playerPlaySrc, (
      invocation,
    ) {
      // 浏览页的「播放」会走到这里：只要不报错就行（真正的队列由主程序组）
      return <String, Object?>{'ok': true};
    });
    runtime.appCapabilities.register(MusicxxCapabilityId.sourceDefine, (
      invocation,
    ) {
      definedSourceArgs.add(invocation.args.cast<String, Object?>());
      final Object? id = invocation.args['id'];
      if (id is String && !definedSources.contains(id)) {
        definedSources.add(id);
      }
      return <String, Object?>{'ok': true, 'id': id};
    });
    runtime.appCapabilities.register(MusicxxCapabilityId.sourceBrowse, (
      invocation,
    ) {
      browseDeclarations.add(invocation.args.cast<String, Object?>());
      return <String, Object?>{'ok': true, 'type': invocation.args['id']};
    });
    runtime.appCapabilities.register(MusicxxCapabilityId.sourceUndefine, (_) {
      return <String, Object?>{'ok': true};
    });
    // 内置测试服务端读本地文件用的只读能力（与主程序 `musicxx.fs.*` 同一套形状）
    runtime.appCapabilities.register(MusicxxCapabilityId.fsStat, (invocation) {
      final String target = '${invocation.args['path'] ?? ''}';
      final FileStat stat = FileStat.statSync(target);
      final bool isDir = stat.type == FileSystemEntityType.directory;
      final bool isFile = stat.type == FileSystemEntityType.file;
      return <String, Object?>{
        'ok': true,
        'path': target,
        'name': path.basename(target),
        'exists': stat.type != FileSystemEntityType.notFound,
        'isDir': isDir,
        'isFile': isFile,
        'size': isFile ? stat.size : 0,
        'modifiedMs': stat.modified.millisecondsSinceEpoch,
      };
    });
    runtime.appCapabilities.register(MusicxxCapabilityId.fsList, (invocation) {
      final String target = '${invocation.args['path'] ?? ''}';
      final bool dirsOnly = invocation.args['dirsOnly'] == true;
      final int offset = (invocation.args['offset'] as num?)?.toInt() ?? 0;
      final int limit = (invocation.args['limit'] as num?)?.toInt() ?? 500;
      final Directory dir = Directory(target);
      if (!dir.existsSync()) {
        return <String, Object?>{
          'ok': false,
          'error': 'not_found',
          'message': '目录不存在: $target',
        };
      }
      final List<Map<String, Object?>> all = <Map<String, Object?>>[];
      for (final FileSystemEntity entity in dir.listSync(followLinks: true)) {
        final FileStat stat = FileStat.statSync(entity.path);
        if (stat.type == FileSystemEntityType.notFound) {
          continue;
        }
        final bool isDir = stat.type == FileSystemEntityType.directory;
        if (dirsOnly && !isDir) {
          continue;
        }
        all.add(<String, Object?>{
          'name': path.basename(entity.path),
          'path': entity.path,
          'isDir': isDir,
          'size': isDir ? 0 : stat.size,
          'modifiedMs': stat.modified.millisecondsSinceEpoch,
        });
      }
      all.sort(
        (Map<String, Object?> a, Map<String, Object?> b) => '${a['name']}'
            .toLowerCase()
            .compareTo('${b['name']}'.toLowerCase()),
      );
      final List<Map<String, Object?>> page = all
          .skip(offset)
          .take(limit)
          .toList();
      return <String, Object?>{
        'ok': true,
        'path': target,
        'entries': page,
        'total': all.length,
        'hasMore': offset + page.length < all.length,
      };
    });
    runtime.appCapabilities.register(MusicxxCapabilityId.fsRead, (invocation) {
      final String target = '${invocation.args['path'] ?? ''}';
      final int offset = (invocation.args['offset'] as num?)?.toInt() ?? 0;
      final int want = (invocation.args['size'] as num?)?.toInt() ?? 256 * 1024;
      final File file = File(target);
      if (!file.existsSync()) {
        return <String, Object?>{
          'ok': false,
          'error': 'not_found',
          'message': '文件不存在: $target',
        };
      }
      final List<int> bytes = file.readAsBytesSync();
      final int from = offset.clamp(0, bytes.length);
      final int to = (from + want).clamp(from, bytes.length);
      final List<int> part = bytes.sublist(from, to);
      return <String, Object?>{
        'ok': true,
        'path': target,
        'offset': from,
        'bytes': part.length,
        'size': bytes.length,
        'data': convert.base64Encode(part),
        'eof': to >= bytes.length,
      };
    });
  }

  Future<void> dispose() async {
    await runtime.dispose();
    try {
      if (work.existsSync()) {
        work.deleteSync(recursive: true);
      }
    } catch (_) {
      // Windows 上插件框架可能还持有文件句柄：留着临时目录也不影响测试结论
    }
  }

  /// 调一个能力并泵事件直到结果回来
  Future<Map<String, Object?>> call(
    String capability,
    Map<String, Object?> args,
  ) async {
    final Object? raw = await _pumpFuture(
      runtime,
      runtime.plugins.call(pluginId, 'plugin.$pluginId.$capability', args),
    );
    expect(
      raw,
      isA<Map<String, Object?>>(),
      reason: '$capability 应返回对象，实际：$raw',
    );
    return raw! as Map<String, Object?>;
  }

  Future<Map<String, Object?>> accounts(Map<String, Object?> args) =>
      call('accounts', args);

  Future<Map<String, Object?>> probe() =>
      call('probe', const <String, Object?>{});

  /// 设一个表单字段（等价于控件派发：只有 id 与 value）
  Future<void> setField(String id, Object? value) async {
    await accounts(<String, Object?>{'op': 'field', 'id': id, 'value': value});
  }

  /// 填好账号并保存（假服务器的地址与端口）
  Future<void> configureAccount() async {
    await setField('host', '127.0.0.1');
    await setField('port', ftp.port);
    await setField('user', 'test');
    await setField('password', '123456');
    await setField('rootPath', '/Music');
    await accounts(const <String, Object?>{'op': 'save'});
    final Map<String, Object?> probe = await this.probe();
    expect(probe['configured'], isTrue, reason: '账号应当保存成功：$probe');
  }

  /// 派发一次音源解析（插件自己的音源类型），返回合并后的裁决
  Future<Map<String, Object?>?> resolve(String src) async {
    final Map<String, Object?>? verdict = await _pumpFuture(
      runtime,
      runtime.capabilities
          .dispatch(MusicxxCapabilityId.playerSourceResolve, <String, Object?>{
            'srcKey': 'test-$src',
            'type': '',
            'src': src,
            'crudeType': '',
            'crudeSrc': src,
            'fileName': 'a.mp3',
            'durationMs': 213000,
            'quality': 'upper',
            'isMediaSrc': true,
            'pluginType': ftpType,
            'caller': null,
          }),
    );
    if (verdict == null) {
      return null;
    }
    final Object? merged = verdict['src'];
    if (merged is Map) {
      return merged.cast<String, Object?>();
    }
    return verdict;
  }

  /// 发一次 HTTP 请求（过程中持续泵事件：转流是 JS 在处理 socket 事件）
  Future<_HttpResult> httpGet(
    HttpClient client,
    String url, {
    Map<String, String>? headers,
    String method = 'GET',
  }) {
    final Future<_HttpResult> future = () async {
      final HttpClientRequest request = await client.openUrl(
        method,
        Uri.parse(url),
      );
      headers?.forEach(request.headers.set);
      final HttpClientResponse response = await request.close();
      final List<int> body = method == 'HEAD'
          ? <int>[]
          : await response.fold<List<int>>(
              <int>[],
              (List<int> acc, List<int> chunk) => acc..addAll(chunk),
            );
      return _HttpResult(response.statusCode, response.headers, body);
    }();
    return _pumpFuture(runtime, future);
  }

  Future<void> pumpFor(Duration duration) async {
    final DateTime deadline = DateTime.now().add(duration);
    while (DateTime.now().isBefore(deadline)) {
      runtime.pumpEvents();
      await Future<void>.delayed(const Duration(milliseconds: 5));
    }
  }

  Future<void> pumpUntil(
    bool Function() condition, {
    Duration timeout = const Duration(seconds: 10),
  }) async {
    final DateTime deadline = DateTime.now().add(timeout);
    while (!condition()) {
      if (DateTime.now().isAfter(deadline)) {
        return;
      }
      runtime.pumpEvents();
      await Future<void>.delayed(const Duration(milliseconds: 10));
    }
  }

  /// 取插件内容的工具（向插件要一次，从事件里拿结果）
  UiContentProbe uiProbe() => UiContentProbe(runtime, events);

  /// 改一个测试服务端字段（与控件派发同一个动作）
  Future<void> setServerField(String id, Object? value) async {
    await accounts(<String, Object?>{
      'op': 'serverField',
      'id': id,
      'value': value,
    });
  }
}

/* ==================== 一次 HTTP 请求的结果 ==================== */

class _HttpResult {
  _HttpResult(this.status, this.headers, this.body);

  final int status;
  final HttpHeaders headers;
  final List<int> body;

  int get contentLength =>
      int.tryParse(headers.value(HttpHeaders.contentLengthHeader) ?? '') ?? -1;

  String? get contentType => headers.contentType?.mimeType;

  String? get acceptRanges => headers.value('accept-ranges');

  String? get contentRange => headers.value('content-range');
}

/* ==================== 视图取值小工具 ==================== */

/// 取某个控件（`kind: Control`）的 `value`
Object? _controlValue(Map<String, Object?> view, String id) {
  Object? found;
  bool visit(Object? node) {
    if (node is Map) {
      if (node['kind'] == 'Control' && node['id'] == id) {
        found = node['value'];
        return true;
      }
      for (final Object? value in node.values) {
        if (visit(value)) {
          return true;
        }
      }
    } else if (node is List) {
      for (final Object? item in node) {
        if (visit(item)) {
          return true;
        }
      }
    }
    return false;
  }

  visit(view);
  return found;
}

/// 递归收集视图里的文本（断言文案用）
List<String> _textsOf(Map<String, Object?> view) {
  final List<String> out = <String>[];
  void visit(Object? node) {
    if (node is String) {
      out.add(node);
      return;
    }
    if (node is Map) {
      for (final Object? value in node.values) {
        visit(value);
      }
      return;
    }
    if (node is List) {
      for (final Object? item in node) {
        visit(item);
      }
    }
  }

  visit(view);
  return out;
}

/// 视图里拼起来的全部文本（一份内容里的几块文字，断言用）
String _textOf(Map<String, Object?> view) => _textsOf(view).join(" | ");

/// 按 kind 找第一块（搜索结果的 `musicxx.SongListView` 等）
Map<String, Object?>? _blockOf(Map<String, Object?> view, String kind) {
  Map<String, Object?>? found;
  bool visit(Object? node) {
    if (node is Map) {
      if (node['kind'] == kind) {
        found = node.cast<String, Object?>();
        return true;
      }
      for (final Object? value in node.values) {
        if (visit(value)) {
          return true;
        }
      }
    } else if (node is List) {
      for (final Object? item in node) {
        if (visit(item)) {
          return true;
        }
      }
    }
    return false;
  }

  visit(view);
  return found;
}

/// 列表块里的条目（`items`）：形状不对当空表
List<Map<String, Object?>> _listItemsOf(Map<String, Object?>? block) {
  final Object? raw = block?['items'];
  if (raw is! List) {
    return <Map<String, Object?>>[];
  }
  return <Map<String, Object?>>[
    for (final Object? item in raw)
      if (item is Map) item.cast<String, Object?>(),
  ];
}

/// 网盘能力返回的条目列表（`drive.list` / `drive.search` 的 `entries`）：
/// 转成 `List<Map<String, Object?>>`，形状不对当空表
List<Map<String, Object?>> _driveEntriesOf(Object? raw) {
  if (raw is! List) {
    return <Map<String, Object?>>[];
  }
  return <Map<String, Object?>>[
    for (final Object? item in raw)
      if (item is Map) item.cast<String, Object?>(),
  ];
}

/* ==================== 假 FTP 服务器 ==================== */

/// 只实现这个示例用到的命令；每个请求都能切换"支持 / 不支持"，用来覆盖退化路径
class _FakeFtpServer {
  _FakeFtpServer._(this._server, this.files);

  final ServerSocket _server;
  final Map<String, Uint8List> files;
  final Set<String> dirs = <String>{'/'};
  final List<Socket> _clients = <Socket>[];

  String user = 'test';
  String password = '123456';

  /// 统计：登录次数、RETR 次数（断言插件真的连上来过）
  int loginCount = 0;
  int retrCount = 0;

  /// 服务器不支持这两条命令时的退化行为（插件应当还能播）
  bool supportRest = true;
  bool supportSize = true;
  bool supportMlsd = true;

  int get port => _server.port;

  static Future<_FakeFtpServer> start({
    required Map<String, Uint8List> files,
    Map<String, Uint8List> textFiles = const <String, Uint8List>{},
  }) async {
    final ServerSocket server = await ServerSocket.bind(
      InternetAddress.loopbackIPv4,
      0,
    );
    final Map<String, Uint8List> all = <String, Uint8List>{
      ...files,
      ...textFiles,
    };
    final _FakeFtpServer result = _FakeFtpServer._(server, all);
    for (final String file in all.keys) {
      String parent = path.posix.dirname(file);
      while (parent.isNotEmpty && parent != '/') {
        result.dirs.add(parent);
        parent = path.posix.dirname(parent);
      }
    }
    server.listen((Socket socket) {
      result._clients.add(socket);
      _FtpSession(socket, result);
    });
    return result;
  }

  /// 某个目录下的条目名（排序：目录在前，再按名字）
  List<String> childrenOf(String dir) {
    final String base = (dir == '/' ? '' : dir);
    final Set<String> names = <String>{};
    for (final String file in files.keys) {
      final String parent = path.posix.dirname(file);
      if (parent == (base.isEmpty ? '/' : base)) {
        names.add(path.posix.basename(file));
      }
    }
    for (final String folder in dirs) {
      if (folder == '/') {
        continue;
      }
      if (path.posix.dirname(folder) == (base.isEmpty ? '/' : base)) {
        names.add(path.posix.basename(folder));
      }
    }
    final List<String> result = names.toList();
    result.sort((String left, String right) {
      final bool leftDir = dirs.contains(
        path.posix.join(base.isEmpty ? '/' : base, left),
      );
      final bool rightDir = dirs.contains(
        path.posix.join(base.isEmpty ? '/' : base, right),
      );
      if (leftDir != rightDir) {
        return leftDir ? -1 : 1;
      }
      return left.compareTo(right);
    });
    return result;
  }

  bool isDir(String absolute) => dirs.contains(absolute);

  Uint8List? fileAt(String absolute) => files[absolute];

  /// 删掉一项（目录连同里面的东西一起删，测试够用）
  void removeEntry(String absolute) {
    dirs.remove(absolute);
    dirs.removeWhere((String dir) => dir.startsWith('$absolute/'));
    files.removeWhere((String file, _) => file.startsWith('$absolute/'));
  }

  /// 改名 / 移动（`RNFR` + `RNTO`）
  void renameEntry(String from, String to) {
    final Uint8List? file = files.remove(from);
    if (null != file) {
      files[to] = file;
      return;
    }
    if (dirs.remove(from)) {
      dirs.add(to);
      for (final String dir
          in dirs.where((String dir) => dir.startsWith('$from/')).toList()) {
        dirs.remove(dir);
        dirs.add('$to${dir.substring(from.length)}');
      }
      final Map<String, Uint8List> moved = <String, Uint8List>{
        for (final MapEntry<String, Uint8List> entry in files.entries)
          if (entry.key.startsWith('$from/')) entry.key: entry.value,
      };
      for (final MapEntry<String, Uint8List> entry in moved.entries) {
        files.remove(entry.key);
        files['$to${entry.key.substring(from.length)}'] = entry.value;
      }
    }
  }

  Future<void> close() async {
    for (final Socket socket in _clients) {
      try {
        socket.destroy();
      } catch (_) {
        // 已经关了
      }
    }
    _clients.clear();
    try {
      await _server.close();
    } catch (_) {
      // 已经关了
    }
  }
}

class _FtpSession {
  _FtpSession(this._socket, this._server) {
    _socket.listen(
      _onData,
      onDone: _dispose,
      onError: (Object error) => _dispose(),
      cancelOnError: true,
    );
    // 控制连接建好后先打招呼（插件要收到 220 才开始登录）
    _write('220 Fake FTP server ready.\r\n');
  }

  final Socket _socket;
  final _FakeFtpServer _server;

  String _buffer = '';
  ServerSocket? _passive;
  Completer<Socket>? _dataReady;
  bool _closed = false;
  int _restOffset = 0;

  /// `RNFR` 记下的来源路径（下一条 `RNTO` 用它改名）
  String? _renameFrom;

  void _write(String text) {
    if (_closed) {
      return;
    }
    try {
      _socket.write(text);
    } catch (_) {
      _dispose();
    }
  }

  void _onData(Uint8List bytes) {
    _buffer += convert.utf8.decode(bytes, allowMalformed: true);
    for (;;) {
      final int at = _buffer.indexOf('\r\n');
      if (at < 0) {
        return;
      }
      final String line = _buffer.substring(0, at);
      _buffer = _buffer.substring(at + 2);
      _handle(line);
    }
  }

  void _handle(String line) {
    final int space = line.indexOf(' ');
    final String cmd = (space < 0 ? line : line.substring(0, space))
        .toUpperCase();
    final String arg = space < 0 ? '' : line.substring(space + 1);
    switch (cmd) {
      case 'USER':
        _write('331 Password required for $arg\r\n');
        break;
      case 'PASS':
        if (arg == _server.password) {
          ++_server.loginCount;
          _write('230 Login successful.\r\n');
        } else {
          _write('530 Login incorrect.\r\n');
        }
        break;
      case 'OPTS':
        _write('200 Always in UTF8 mode.\r\n');
        break;
      case 'FEAT':
        final List<String> lines = <String>['211-Features:'];
        if (_server.supportMlsd) {
          lines.add(' MLSD');
        }
        if (_server.supportSize) {
          lines.add(' SIZE');
        }
        if (_server.supportRest) {
          lines.add(' REST STREAM');
        }
        lines.add(' UTF8');
        lines.add('211 End');
        _write('${lines.join('\r\n')}\r\n');
        break;
      case 'TYPE':
        _write('200 Type set to I.\r\n');
        break;
      case 'EPSV':
        unawaited(_enterPassive(extended: true));
        break;
      case 'PASV':
        unawaited(_enterPassive(extended: false));
        break;
      case 'MLSD':
        unawaited(_sendListing(arg, mlsd: true));
        break;
      case 'LIST':
        unawaited(_sendListing(arg, mlsd: false));
        break;
      case 'SIZE':
        if (!_server.supportSize) {
          _write('550 SIZE not allowed in ASCII mode.\r\n');
          break;
        }
        final Uint8List? file = _server.fileAt(_normalize(arg));
        if (file == null) {
          _write('550 Could not get file size.\r\n');
        } else {
          _write('213 ${file.length}\r\n');
        }
        break;
      case 'REST':
        if (!_server.supportRest) {
          _write('502 Command not implemented.\r\n');
          break;
        }
        _restOffset = int.tryParse(arg) ?? 0;
        _write('350 Restarting at $arg. Send STORE or RETRIEVE.\r\n');
        break;
      case 'RETR':
        unawaited(_sendFile(arg));
        break;
      case 'MKD':
        final String target = _normalize(arg);
        if (_server.dirs.contains(target) ||
            _server.files.containsKey(target)) {
          _write('550 Already exists.\r\n');
          break;
        }
        _server.dirs.add(target);
        _write('257 "$target" created.\r\n');
        break;
      case 'RMD':
        final String target = _normalize(arg);
        if (!_server.dirs.contains(target)) {
          _write('550 No such directory.\r\n');
          break;
        }
        _server.removeEntry(target);
        _write('250 Directory removed.\r\n');
        break;
      case 'DELE':
        final String target = _normalize(arg);
        if (null == _server.files.remove(target)) {
          _write('550 No such file.\r\n');
          break;
        }
        _write('250 File deleted.\r\n');
        break;
      case 'RNFR':
        final String target = _normalize(arg);
        if (!_server.files.containsKey(target) &&
            !_server.dirs.contains(target)) {
          _write('550 No such file or directory.\r\n');
          break;
        }
        _renameFrom = target;
        _write('350 Ready for RNTO.\r\n');
        break;
      case 'RNTO':
        final String? from = _renameFrom;
        _renameFrom = null;
        if (null == from) {
          _write('503 RNFR required first.\r\n');
          break;
        }
        _server.renameEntry(from, _normalize(arg));
        _write('250 Rename successful.\r\n');
        break;
      case 'QUIT':
        _write('221 Goodbye.\r\n');
        _dispose();
        break;
      default:
        _write('502 Command not implemented.\r\n');
    }
  }

  Future<void> _enterPassive({required bool extended}) async {
    await _closePassive();
    final ServerSocket passive = await ServerSocket.bind(
      InternetAddress.loopbackIPv4,
      0,
    );
    _passive = passive;
    _dataReady = Completer<Socket>();
    passive.listen((Socket client) {
      final Completer<Socket>? ready = _dataReady;
      if (ready != null && !ready.isCompleted) {
        ready.complete(client);
      }
    });
    final int port = passive.port;
    if (extended) {
      _write('229 Entering Extended Passive Mode (|||$port|)\r\n');
    } else {
      _write(
        '227 Entering Passive Mode (127,0,0,1,${port ~/ 256},${port % 256})\r\n',
      );
    }
  }

  Future<Socket?> _awaitData() async {
    final Completer<Socket>? ready = _dataReady;
    if (ready == null) {
      return null;
    }
    try {
      return await ready.future.timeout(const Duration(seconds: 5));
    } on TimeoutException {
      return null;
    }
  }

  Future<void> _sendListing(String rawPath, {required bool mlsd}) async {
    if (mlsd && !_server.supportMlsd) {
      _write('500 Unknown command.\r\n');
      return;
    }
    final String dir = _normalize(rawPath);
    final Socket? data = await _awaitData();
    if (data == null) {
      _write('425 Use PASV or EPSV first.\r\n');
      return;
    }
    if (!_server.isDir(dir)) {
      _write('550 No such directory.\r\n');
      await _closeData(data);
      return;
    }
    _write('150 Here comes the directory listing.\r\n');
    final List<String> lines = <String>[];
    for (final String name in _server.childrenOf(dir)) {
      final String child = dir == '/' ? '/$name' : '$dir/$name';
      if (mlsd) {
        // MLSD 的事实全部写在第一个空格之前（事实之间不加空格）
        lines.add(
          _server.isDir(child)
              ? 'type=dir;modify=20260101120000; $name'
              : 'type=file;size=${_server.fileAt(child)?.length ?? 0};'
                    'modify=20260101120000; $name',
        );
      } else {
        lines.add(
          _server.isDir(child)
              ? 'drwxr-xr-x 1 ftp ftp 0 Jan 01 12:00 $name'
              : '-rw-r--r-- 1 ftp ftp ${_server.fileAt(child)?.length ?? 0} '
                    'Jan 01 12:00 $name',
        );
      }
    }
    final String body = lines.isEmpty ? '' : '${lines.join('\r\n')}\r\n';
    await _writeData(data, convert.utf8.encode(body));
    await _closeData(data);
    await _closePassive();
    _write('226 Directory send OK.\r\n');
  }

  Future<void> _sendFile(String rawPath) async {
    final String target = _normalize(rawPath);
    final Uint8List? file = _server.fileAt(target);
    final Socket? data = await _awaitData();
    if (file == null) {
      _write('550 No such file or directory.\r\n');
      if (data != null) {
        await _closeData(data);
      }
      return;
    }
    if (data == null) {
      _write('425 Use PASV or EPSV first.\r\n');
      return;
    }
    _write('150 Opening BINARY mode data connection.\r\n');
    ++_server.retrCount;
    final int offset = _server.supportRest
        ? math.min(_restOffset, file.length)
        : 0;
    const int chunk = 16 * 1024;
    // 插件在拿到它要的数据后会主动断开（拖动 / 只看开头几 KB）：写失败是很常见的事，
    // 这里不能把异常漏出去（异步函数里的未捕获异常会直接把用例判失败）。
    for (int at = offset; at < file.length; at += chunk) {
      final int end = math.min(at + chunk, file.length);
      if (!await _writeData(data, file.sublist(at, end))) {
        await _closePassive();
        return;
      }
    }
    await _closeData(data);
    await _closePassive();
    _write('226 Transfer complete.\r\n');
  }

  /// 往数据连接写一段；对方已经关掉连接时返回 false（不抛异常）
  Future<bool> _writeData(Socket data, List<int> bytes) async {
    try {
      data.add(bytes);
      await data.flush();
      return true;
    } catch (_) {
      return false;
    }
  }

  /// 关数据连接（可能已经被对方关掉）
  Future<void> _closeData(Socket data) async {
    try {
      await data.close();
    } catch (_) {
      // 已经关了
    }
  }

  String _normalize(String raw) {
    String text = raw.trim();
    if (text.isEmpty) {
      return '/';
    }
    if (!text.startsWith('/')) {
      text = '/$text';
    }
    while (text.length > 1 && text.endsWith('/')) {
      text = text.substring(0, text.length - 1);
    }
    return text;
  }

  Future<void> _closePassive() async {
    final ServerSocket? passive = _passive;
    _passive = null;
    if (passive != null) {
      try {
        await passive.close();
      } catch (_) {
        // 已经关了
      }
    }
  }

  void _dispose() {
    if (_closed) {
      return;
    }
    _closed = true;
    try {
      _socket.destroy();
    } catch (_) {
      // 已经关了
    }
    unawaited(_closePassive());
  }
}

/* ==================== 环境探测 ==================== */

/// 等一个 Future 完成，同时持续泵事件（插件的能力 / 钩子结果是经事件回来的）
Future<T> _pumpFuture<T>(MusicxxPluginRuntime runtime, Future<T> future) async {
  T? value;
  Object? error;
  bool done = false;
  future.then(
    (T result) {
      value = result;
      done = true;
    },
    onError: (Object e) {
      error = e;
      done = true;
    },
  );
  final DateTime deadline = DateTime.now().add(const Duration(seconds: 30));
  while (!done) {
    if (DateTime.now().isAfter(deadline)) {
      throw TimeoutException('等待插件返回超时（事件泵 30 s 内没有结果）');
    }
    runtime.pumpEvents();
    await Future<void>.delayed(const Duration(milliseconds: 5));
  }
  if (error != null) {
    throw error!;
  }
  return value as T;
}

/// 原生库 + 示例插件目录探测（找不到就跳过需要它们的用例）
class _Environment {
  const _Environment(this.libraryPath, this.pluginRoot);

  final String libraryPath;
  final String pluginRoot;

  bool hasPlugin(String id) =>
      Directory(path.join(pluginRoot, id)).existsSync();

  static _Environment? detect() {
    String? library;
    for (final String candidate
        in MusicxxPluginNativeLibrary.defaultCandidates()) {
      if (File(candidate).existsSync()) {
        library = candidate;
        break;
      }
    }
    if (library == null) {
      return null;
    }
    final Directory binDir = File(library).parent;
    for (final String root in <String>[
      '${binDir.parent.path}/plugins',
      '${binDir.path}/plugins',
    ]) {
      if (Directory(root).existsSync()) {
        return _Environment(library, root);
      }
    }
    return null;
  }
}
