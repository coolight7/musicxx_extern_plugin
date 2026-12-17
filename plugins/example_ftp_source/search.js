/*
 * search.js —— 搜索页里的「FTP 音乐」搜索类型
 *
 * 搜索页顶部那排标签（本地歌曲 / B站 / 网盘……）里可以多一个插件自己的类型：在槽位
 * `musicxx.ui.search.type` 上注册一份内容就是。用户切到这个标签、输入关键词、点搜索之后，
 * 主程序把关键词与请求序号写进作用域变量，再让 `view()` 生成结果界面。
 *
 * 几条必须记住的规则（见包内 docs/plugin-ui.md §1.11）：
 * - 生成函数**不能等网络**：这里只读缓存，搜完调 `musicxx.ui.slot.update` 让主程序再问一次
 *   （这次重生成用的是主程序上次给的关键词与请求序号，插件不用自己存）；
 * - 关键词变了才重新搜：用 `keyword + request` 当这次的凭据，回来的结果对不上就丢掉
 *   （用户可能又点了搜索或换了词）；
 * - 主程序给**空关键词**（刚进搜索页 / 重新进页面）时把缓存清掉：回到"没搜过"的样子，
 *   而不是留着上一次的结果。
 *
 * 结果直接写 `musicxx.SongListView`：插件只给 items 里的 data.song，行样式、点行播放、
 * 内置歌曲菜单都由主程序画。**正在搜的时候给同一个块加 `loading: true`**：主程序画列表的
 * 加载占位（闪光骨架），比一行"正在搜索"更清楚，也不用自己拼提示文字。
 */

var FtpSearch = globalThis.FtpSearch || (globalThis.FtpSearch = {});

(function (ns) {
  "use strict";

  /// 搜索类型的内容短 id（同时也是 `slot.update` 里用的 id）
  var CONTENT_ID = "search";
  /// 本插件声明的音源类型（不引用 plugin.js 里的常量：脚本按顺序执行，这个文件先加载）
  var TYPE_ID = "plugin." + musicxx.pluginId + ".audio";
  /// 往下搜几层（示例只演示形状：整棵目录树可能很大，不适合一次全读）
  var MAX_DEPTH = 3;
  /// 最多读几个目录 / 返回几首
  var MAX_DIRS = 40;
  var MAX_ITEMS = 200;

  /// 上一次搜索的结果（生成函数只读这里）
  var cache = {
    keyword: "",
    request: -1,
    /// idle = 还没搜过；running = 正在搜；ok = 有结果；error = 失败
    state: "idle",
    rows: [],
    error: "",
    at: 0
  };

  /// 账号来源由 plugin.js 注入（它才是账号状态的所有者）
  var accountProvider = null;

  ns.setAccountProvider = function (provider) {
    accountProvider = (typeof provider === "function") ? provider : null;
  };

  function accountNow() {
    if (!accountProvider) {
      return { loaded: false, account: null };
    }
    try {
      return accountProvider() || { loaded: false, account: null };
    } catch (e) {
      return { loaded: false, account: null };
    }
  }

  /// 清掉上一次的搜索结果（换账号、重新进搜索页时用）
  ns.reset = function () {
    cache.keyword = "";
    cache.request = -1;
    cache.state = "idle";
    cache.rows = [];
    cache.error = "";
    cache.at = 0;
  };

  /* ==================== 搜索 ==================== */

  /// 名字里带关键词吗（大小写不敏感）
  function nameMatches(name, keyword) {
    return String(name).toLowerCase().indexOf(keyword) >= 0;
  }

  /// 在 `dir` 下面按名字找（递归到 [MAX_DEPTH] 层，目录与结果都有上限）
  ///
  /// 只收音视频文件：FTP 上也放字幕 / 封面，它们播不了，不能当歌。
  /// 读不了的子目录直接跳过：FTP 上一个权限不够的目录不应该让整次搜索失败。
  function collect(account, dir, depth, keyword, out, budget) {
    if (budget.dirs >= MAX_DIRS || out.length >= MAX_ITEMS) {
      return Promise.resolve(out);
    }
    budget.dirs += 1;
    return FtpSource.list(account, dir).then(function (result) {
      var chain = Promise.resolve(null);
      var entries = (result && result.entries) ? result.entries : [];
      for (var i = 0; i < entries.length; i++) {
        var entry = entries[i];
        if (entry.isDir) {
          if (depth < MAX_DEPTH) {
            chain = chain.then(function (sub) {
              return collect(account, sub.path, depth + 1, keyword, out, budget);
            }.bind(null, entry));
          }
          continue;
        }
        if (!FtpMedia.isMediaName(entry.name)) {
          continue;
        }
        if (!nameMatches(entry.name, keyword)) {
          continue;
        }
        if (out.length >= MAX_ITEMS) {
          break;
        }
        out.push({
          title: entry.name,
          path: entry.path,
          src: FtpSource.resourceIdOf(account, entry.path)
        });
      }
      return chain.then(function () {
        return out;
      });
    }, function () {
      // 这个目录读不了：已经有结果照常返回（不要让整次搜索失败 / 拿到 null）
      return out;
    });
  }

  /// 按名字排一下（与目录列表一致）
  function sortRows(rows) {
    rows.sort(function (left, right) {
      var a = String(left.title).toLowerCase();
      var b = String(right.title).toLowerCase();
      return a < b ? -1 : (a > b ? 1 : 0);
    });
    return rows;
  }

  function refresh() {
    try {
      musicxx.ui.slot.update("musicxx.ui.search.type", [CONTENT_ID]);
    } catch (e) {
      musicxx.host.log(3, "[ftp-search] request regenerate failed: " +
        ((e && e.message) ? e.message : String(e)));
    }
  }

  /// 发起一次搜索（结果回来以后让主程序再问一次；过期的结果丢掉）
  function startSearch(account, keyword, request) {
    cache.keyword = keyword;
    cache.request = request;
    cache.state = "running";
    cache.rows = [];
    cache.error = "";
    cache.at = Date.now();
    var root = FtpSource.normalizePath(account.rootPath || "/");
    collect(account, root, 1, keyword, [], { dirs: 0 }).then(function (rows) {
      if (cache.keyword !== keyword || cache.request !== request) {
        return;
      }
      cache.rows = sortRows(Array.isArray(rows) ? rows : []);
      cache.state = "ok";
      cache.at = Date.now();
      refresh();
    }, function (err) {
      if (cache.keyword !== keyword || cache.request !== request) {
        return;
      }
      cache.state = "error";
      cache.error = (err && err.message) ? err.message : String(err);
      cache.at = Date.now();
      refresh();
    });
  }

  /* ==================== 视图 ==================== */

  function tip(text, color) {
    return {
      blocks: [{
        kind: "Text",
        text: text,
        type: "caption",
        color: color || "hint"
      }]
    };
  }

  /// 正在搜：同一个歌曲列表块加 `loading` —— 主程序画列表的加载占位（闪光骨架）
  function loadingView() {
    return {
      blocks: [{
        kind: "musicxx.SongListView",
        loading: true,
        items: []
      }]
    };
  }

  /// 缓存里的条目 → 歌曲结果的行
  ///
  /// `title` 是**歌名**（不带后缀）：它同时是列表上那一行的标题与歌曲名（主程序没收到
  /// `data.song.name` 时用标题当歌名）；`fileName` 给完整文件名（后缀留着：播放与缓存要靠它）。
  /// 第二行是 FTP 路径（同名文件能分清）；不给 `trailing`（搜索不显示文件大小）。
  function blockItems(rows) {
    var items = [];
    for (var i = 0; i < rows.length; i++) {
      var row = rows[i];
      if (!row.src) {
        continue;
      }
      items.push({
        id: row.src,
        title: FtpMedia.songNameOf(row.title),
        subtitle: row.path,
        data: {
          song: {
            type: TYPE_ID,
            src: row.src,
            name: FtpMedia.songNameOf(row.title),
            fileName: row.title
          }
        }
      });
    }
    return items;
  }

  /// 结果列表：块 `musicxx.SongListView`（行样式、封面、正在播放的高亮、点击播放都由主程序画）
  function listView(rows) {
    return {
      blocks: [{
        kind: "musicxx.SongListView",
        emptyText: "没有找到文件名带这个词的歌曲",
        items: blockItems(rows)
      }]
    };
  }

  /// 生成函数的正文（外面包一层 try/catch：生成函数抛异常会让整份内容失败）
  function buildView(ctx) {
    var keywordRaw = (ctx && ctx["scope:musicxx.search.keyword"]) || "";
    var keyword = String(keywordRaw).trim();
    var request = Number(ctx && ctx["scope:musicxx.search.request"]) || 0;
    var current = accountNow();
    if (!current.loaded) {
      return tip("正在读取 FTP 账号…");
    }
    var account = current.account;
    if (!FtpSource.accountReady(account)) {
      return tip("未配置 FTP 账号");
    }
    if (!keyword) {
      // 主程序给的是空关键词（刚进搜索页 / 从没搜过）：回到"没搜过"的状态，
      // 别把上一次的结果留在缓存里（重新进页面就不该还看到它）
      ns.reset();
      return tip("请输入搜索内容");
    }
    var sameSearch = (cache.keyword === keyword && cache.request === request);
    if (!sameSearch) {
      startSearch(account, keyword, request);
      return loadingView();
    }
    if (cache.state === "running") {
      return loadingView();
    }
    if (cache.state === "error") {
      return tip("搜索失败：" + cache.error, "error");
    }
    if (cache.state !== "ok") {
      return loadingView();
    }
    return listView(cache.rows);
  }

  /// 生成函数：只读缓存，不发请求（规则见文件头）
  ns.view = function (ctx) {
    try {
      return buildView(ctx);
    } catch (e) {
      musicxx.host.log(4, "[ftp-search] generate failed: " +
        ((e && e.stack) ? e.stack : String(e)));
      return tip("界面生成失败：" + ((e && e.message) ? e.message : String(e)), "error");
    }
  };

  /// 给 `probe` 用的摘要
  ns.stats = function () {
    return {
      state: cache.state,
      keyword: cache.keyword,
      request: cache.request,
      count: cache.rows.length,
      error: cache.error,
      at: cache.at
    };
  };

})(FtpSearch);

/* ==================== 注册搜索类型 ==================== */

/// 一份内容 = 一个搜索类型：`title` 是标签名，`order` 决定它排在内置类型之后的哪个位置。
/// `inputs` 里的两个变量缺一不可：少了哪个，点搜索时插件都收不到新关键词。
musicxx.ui.content.register({
  id: "search",
  slot: "musicxx.ui.search.type",
  title: "FTP 音乐",
  subtitle: "在 FTP 目录里按文件名搜索",
  order: 30,
  inputs: [
    "scope:musicxx.search.keyword",
    "scope:musicxx.search.request",
    "scope:musicxx.search.type"
  ]
}, function (ctx) {
  return FtpSearch.view(ctx);
});
