/// musicxx 外部插件示例 (JS, 零编译)
///
/// 行为与 `plugins/example_native` 等价, 用来验证原生插件与 JS 插件行为一致:
/// - `musicxx.player.beforePlaySong` 裁决: 含"广告"的曲目 → skip;
/// - `musicxx.song.changed` 观察: 切歌时记录名称并累加计数;
/// - `musicxx.player.error` 裁决: 首次错误时建议换源 (patch.tryNextSrc);
/// - `musicxx.player.speed` 前链 (处理器返回 Promise): 把越界的速度改回合法值 (限速演示);
/// - `example_js.probe` 能力: 返回自检信息 (计数/线程/快照频道读取)。
/// - `example_js.card` 能力: 主页入口打开的插件页面 (`ext://example_js/card`)。
/// - 插件自绘设置页 (`ext://example_js/settings`, 从 card 页的按钮进入; 框架不管理设置入口)
///   + 主程序网络代理通道 (musicxx.net.fetch) 演示。
///
/// 界面写法: 页面内容用**随插件分发的界面 kit** 拼装 (`pluginxx.ui.kit`, 见 plugin.yaml 的
/// `scripts`: 先加载两个 kit 文件再加载本脚本), kit 只负责拼装块描述, 渲染由客户端完成。
/// 页面里给的组件都会经客户端的适配步骤限制到客户端支持的组件 —— 客户端不支持的组件会被降级, 插件不用自己判断。
///
/// 播放页背景 (shader bundle) 与它的动画速率设置不在这个插件里, 而在独立插件
/// `plugins/example_js_playing_bg` —— 要照抄"插件渲染背景"那一套就看它。
///
/// 约束: 脚本顶层必须**同步**完成注册 (顶层不能用 await);
/// 异步逻辑放到钩子或定时器里。

/// 界面 kit（随插件目录分发: 基础 kit + musicxx 扩展 kit 都在 plugin.yaml 的 scripts 里）
const kit = pluginxx.ui.kit;

const BUDGET_KEY = "example_js.songChanged";

let songChangedCount = 0;
let lastSongName = "";
let errorCount = 0;
let timerTicks = 0;

/// 流结束自检 (广播表 v3: 带结束回调的订阅 + 所有者结束自己的流)
///
/// 订阅放在**脚本顶层**: 运行期订阅是"投递不等待", 同一段脚本里紧接着发布收不到值。
/// 值回调与结束回调都在之后的任务里执行, 所以结果分两次 probe 读。
const STREAM_TOPIC = "stream";
let streamSubscribed = 0;
let streamEndState = {
    subscribed: 0, publishOk: 0, endOk: 0, values: 0, ends: 0,
    reasonOk: 0, afterEndError: "", error: ""
};

/// 读当前歌曲名 (来自主程序快照频道的只读快照, 同步读取)
function currentSongName() {
    const song = musicxx.broadcast.read("musicxx.state.song");
    if (song && typeof song.name === "string") {
        return song.name;
    }
    return "";
}

/// 裁决型钩子: 播放前跳过"广告"曲目
/// 开关来自插件自己的配置 (config.json 的 skipAds; 脚本给默认值 true,
/// 在自绘设置页里切换, 见下面的 settingsView)。
musicxx.capability.implement("musicxx.player.beforePlaySong", { mode: "decision", priority: 0 }, function (ctx) {
    const name = (ctx && ctx.song && ctx.song.name) ? String(ctx.song.name) : "";
    if (!skipAdsEnabled()) {
        return null;
    }
    if (name.indexOf("广告") >= 0) {
        musicxx.host.log(2, "Skipping ad track: " + name);
        return { action: "skip" };
    }
    return null;
});

/// 观察型通知: 切歌 (广播频道 `musicxx.song.changed`, 不阻塞调用点)
musicxx.broadcast.subscribe("musicxx.song.changed", function (ctx) {
    songChangedCount += 1;
    lastSongName = (ctx && ctx.song && ctx.song.name) ? String(ctx.song.name) : "";
    musicxx.host.log(2, "Song changed: " + lastSongName);
    // 计数落到插件私有存储 (经主程序动作, 异步; 失败只记日志)
    musicxx.storage.set(BUDGET_KEY, songChangedCount).then(function () {
        return null;
    }, function (err) {
        musicxx.host.log(3, "Failed to write plugin storage: " + err.message);
    });
});

/// 裁决型钩子: 播放错误 (首个错误建议换源, 之后交给主程序原有策略)
musicxx.capability.implement("musicxx.player.error", { mode: "decision", priority: 0 }, function (ctx) {
    errorCount += 1;
    if (errorCount === 1) {
        return { action: "continue", patch: { tryNextSrc: true } };
    }
    return null;
});

/// 裁决型钩子: 处理器返回 Promise 也能生效 —— 插件框架一直等到 Promise 结算
/// (没有等待超时, 也不会"超时按不裁决继续"), 结算之后裁决才生效。
/// 注意两件事:
/// - `musicxx.player.speed` 的"改速度"由应用自己执行（实现固定）: 插件只能在 **前链**
///   改这次的目标值（`{"patch":{"to":…}}`）或 `{"action":"cancel"}` 拦下这次，
///   在 **后链** 改最终值 / 作废；`impl` 阶段注册会被拒绝（返回 -4）;
/// - 这个钩子在约定里是**异步派发**的: 处理器返回 Promise 时调用方会等这 20 ms。
///   处理器里 `await` 主程序动作/变量会互相等死 —— 主程序线程正阻塞在这次钩子
///   调用上, 动作没人处理, 表现是应用一直卡住。
/// 这里演示"限速"这一常见需求: 把 0.25~3 之外的速度改回合法值。
/// **开关在插件自己的配置里** (`config.json` 的 `speedLimit`, 默认开): 插件不能默默改掉
/// 用户真正想要的速度, 所以关闭后直接不裁决。
/// 说明: 真实插件通常在这里 `await` 一次异步来源 (存储/网络/其它插件能力);
/// 用 Promise 只是让"异步裁决"这条路走通, 拿不到结果时插件应当不裁决。
musicxx.capability.implement("musicxx.player.speed", { phase: "before" }, function (ctx) {
    if (!speedLimitEnabled()) {
        return null;
    }
    const to = (ctx && typeof ctx.to === "number") ? ctx.to : 1;
    if (to >= 0.25 && to <= 3) {
        return null;   // 同步路径: 不需要裁决时立刻返回 (最省时)
    }
    return new Promise(function (resolve) {
        setTimeout(function () {
            resolve({ patch: { to: Math.min(3, Math.max(0.25, to)) } });
        }, 20);
    });
});

/// 定时器: 按"心跳间隔"配置写日志 (演示定时器用法; 卸载/禁用时插件框架自动清理)
///
/// 间隔是插件的设置项 (默认 30 秒, 设置页里能改, 也可以直接编辑 config.json):
/// 顶层先按默认值注册, 读到配置里的值后再换成实际间隔。
const DEFAULT_HEARTBEAT_MS = 30000;
const HEARTBEAT_OPTIONS = [10000, 30000, 60000];

let heartbeatTimer = 0;
let appliedHeartbeatMs = 0;

/// 把任意值归一到允许的心跳间隔 (非法值回退默认)
function normalizeHeartbeat(value) {
    const ms = Number(value);
    for (let i = 0; i < HEARTBEAT_OPTIONS.length; ++i) {
        if (HEARTBEAT_OPTIONS[i] === ms) {
            return ms;
        }
    }
    return DEFAULT_HEARTBEAT_MS;
}

/// 按间隔 (重新) 注册心跳定时器; 间隔没变则什么都不做
function applyHeartbeat(ms) {
    const value = normalizeHeartbeat(ms);
    if (value === appliedHeartbeatMs && heartbeatTimer !== 0) {
        return;
    }
    appliedHeartbeatMs = value;
    if (heartbeatTimer !== 0) {
        musicxx.timer.clear(heartbeatTimer);
    }
    heartbeatTimer = musicxx.timer.setInterval(function () {
        timerTicks += 1;
        musicxx.host.log(2, "example_js heartbeat: song changed " + songChangedCount + " times, errors " + errorCount + " times");
    }, value);
    musicxx.host.log(2, "Heartbeat interval → " + value + "ms");
}

applyHeartbeat(DEFAULT_HEARTBEAT_MS);

/// 声明式 UI 扩展: 主页入口项 + 歌曲菜单项
/// 说明: UI 项只做声明 (标题/图标/动作), 渲染由主程序负责; 运行期也能再注册/更新/注销。
/// 图标是**插件自己带的 svg**: 写一条相对插件目录的路径, 文件在 `resource/svg/example.svg`
/// (相对路径 + `resource/svg/` 只是推荐位置, 见 docs/plugin-ui.md §1.5)。
musicxx.ui.item.register({
    name: "card",
    type: "home.entry",
    order: 110,
    data: {
        title: "JS 示例插件",
        subtitle: "example_js 提供的入口",
        icon: "resource/svg/example.svg",
        action: { kind: "route", route: "ext://example_js/card" },
    },
});

musicxx.ui.item.register({
    name: "songInfo",
    type: "song.action",
    order: 910,
    data: {
        title: "JS 示例插件：查看歌曲信息",
        action: { kind: "call", name: "probe", args: { from: "ui" } },
    },
});

/// 提示 (等价动作 `musicxx.ui.toast`; fire-and-forget)
///
/// 提示语是插件设置项 (`greeting`): 等配置读完之后再弹，用户改了提示语下次启动就会看到。
function notifyGreeting(greeting) {
    const text = (typeof greeting === "string" && greeting !== "")
        ? greeting
        : "example_js 已加载";
    musicxx.ui.toast({ text: text }).then(function () {
        return null;
    }, function (err) {
        musicxx.host.log(3, "Failed to send notification: " + err.message);
    });
}

/// 能力: 跨插件调用 (JS → 原生/内置插件; 结果为 Promise, 插件框架线程执行)
///
/// - 目标是 JS 插件时同线程直接调用 (结果立即就绪);
/// - 目标是动态库插件时投递到插件框架线程执行, 脚本不阻塞 (插件框架线程可能正等 JS 处理器)。
/// 能力处理器必须**同步返回**, 所以跨插件调用的结果用"最后一次结果"记下来,
/// 由 probe 能力回读 (测试用; 真实插件应把异步结果写进自己的状态或 UI 项)。
let crossCallState = { pending: 0, ok: 0, keys: 0, error: "" };

musicxx.capability.register("crossCall", function (args) {
    const target = (args && args.target) ? String(args.target) : "example_native";
    const method = (args && args.method) ? String(args.method) : "probe";
    const callArgs = (args && args.args && typeof args.args === "object") ? args.args : {};
    crossCallState = { pending: 1, ok: 0, keys: 0, error: "" };
    musicxx.capability.call(target, method, callArgs).then(function (result) {
        crossCallState = { pending: 0, ok: 1, keys: Object.keys(result || {}).length, error: "" };
        musicxx.host.log(2, "Cross-plugin call ok: " + target + " returned " + crossCallState.keys + " fields");
    }, function (err) {
        crossCallState = { pending: 0, ok: 0, keys: 0, error: err.message };
        musicxx.host.log(3, "Cross-plugin call failed: " + err.message);
    });
    return { accepted: 1, target: target, method: method };
});

/// 配置读取: config.json 由插件自己读写 (自绘设置页 + 手改文件都改它),
/// 用 getConfig 异步读、给默认值 (框架不再提供 settings_schema 默认值)。
/// 能力处理器必须同步返回, 所以这里把最近一次读到的值记下来, 由 probe / 设置页回读。
/// 状态放在脚本自己的对象里: 不必往宿主对象 (`musicxx.*`) 上挂东西。
const configCache = {
    skipAds: null,
    greeting: "",
    heartbeatMs: null,
    speedLimit: null,
};

/// 是否开启"跳过广告" (默认开启; 配置还没读到时也按默认值处理)
function skipAdsEnabled() {
    return configCache.skipAds !== false;
}

/// 是否限制播放速度到 0.25x~3x (默认开启; 关掉后不裁决, 用户设什么就是什么)
function speedLimitEnabled() {
    return configCache.speedLimit !== false;
}

function refreshConfig() {
    musicxx.storage.getConfig("skipAds", true).then(function (value) {
        configCache.skipAds = (typeof value === "boolean") ? value : true;
    }, function () { return null; });
    musicxx.storage.getConfig("greeting", "example_js 已加载").then(function (value) {
        const text = (value === null || value === undefined) ? "" : String(value);
        configCache.greeting = text;
        // 读到了配置才弹提示: 用户设置的提示语才真正用得上
        notifyGreeting(text);
    }, function () { return null; });
    musicxx.storage.getConfig("heartbeatMs", DEFAULT_HEARTBEAT_MS).then(function (value) {
        const ms = normalizeHeartbeat(value);
        configCache.heartbeatMs = ms;
        applyHeartbeat(ms);
    }, function () { return null; });
    musicxx.storage.getConfig("speedLimit", true).then(function (value) {
        configCache.speedLimit = (typeof value === "boolean") ? value : true;
    }, function () { return null; });
}
refreshConfig();

/// 页面用的能力摘要: 客户端取页面时会把能力段放进参数 (`{"view":…,"ui":{…}}`)
///
/// 传给 kit 后它会挑"这个客户端支持的那个变体" (例如不支持图片时用文字行)。
/// 拿不到就传 null: kit 产出中立描述, 由客户端自己的适配步骤限制。
function viewEnv(args) {
    if (args && typeof args.ui === "object" && args.ui !== null) {
        return args.ui;
    }
    return null;
}

/// 插件自绘设置页: 主程序打开 ext://example_js/settings 时调用同名能力取页面描述。
///
/// 设置界面属于插件自己的页面 (框架不管理设置入口, 也不渲染设置控件): 入口就是
/// card 页里的『打开本插件设置页』按钮, 页面只用 kit 的组合 (settingRow / button / ...)
/// 画出插件自己的配置界面; 值改动由按钮触发能力写回 config.json (返回 {view:...}
/// 让主程序直接用新页面刷新)。
function settingsView(args, override) {
    const env = viewEnv(args);
    const cache = configCache;
    const skipAds = (override && typeof override.skipAds === "boolean")
        ? override.skipAds
        : skipAdsEnabled();
    const speedLimit = (override && typeof override.speedLimit === "boolean")
        ? override.speedLimit
        : speedLimitEnabled();
    const greeting = (override && typeof override.greeting === "string")
        ? override.greeting
        : (cache.greeting || "");
    const heartbeatMs = (override && typeof override.heartbeatMs === "number")
        ? override.heartbeatMs
        : configuredHeartbeatMs();
    return {
        title: "JS 示例插件设置",
        subtitle: "页面由插件绘制; 值保存在插件目录的 config.json",
        blocks: [
            kit.hint({ text: "这些设置由脚本用 musicxx.storage.getConfig/setConfig 读写, 没有主程序提供的表单。" }, env),
            kit.divider({}, env),
            kit.listRow({
                title: "跳过广告曲目",
                subtitle: "播放前裁决: 名字含『广告』的曲目直接跳过",
                trailing: skipAds ? "已开启" : "已关闭",
            }, env),
            kit.listRow({
                title: "限制播放速度",
                subtitle: "前链裁决: 把 0.25x~3x 之外的速度改回合法值（关掉后不干预用户设置）",
                trailing: speedLimit ? "已开启" : "已关闭",
            }, env),
            kit.listRow({
                title: "启动提示语",
                subtitle: "加载时弹出的提示",
                trailing: greeting === "" ? "(未设置)" : greeting,
            }, env),
            kit.listRow({
                title: "心跳间隔(毫秒)",
                subtitle: "定时器写日志的间隔, 改完立即换成新间隔",
                trailing: String(heartbeatMs),
            }, env),
            kit.button({
                label: skipAds ? "关闭『跳过广告曲目』" : "开启『跳过广告曲目』",
                variant: "full",
                highlight: true,
                action: "toggleSkipAds",
            }, env),
            kit.button({
                label: speedLimit ? "关闭『限制播放速度』" : "开启『限制播放速度』",
                variant: "full",
                action: "toggleSpeedLimit",
            }, env),
            kit.button({
                label: "切换心跳间隔（10 / 30 / 60 秒）",
                variant: "full",
                action: "cycleHeartbeat",
            }, env),
            kit.button({
                label: "把提示语改回默认值",
                variant: "full",
                action: { kind: "call", name: "resetGreeting", args: { value: "example_js 已加载" } },
            }, env),
            kit.button({ label: "测试网络通道", variant: "full", action: "fetchEcho" }, env),
        ],
    };
}

/// 写一个配置项: 先更新脚本里记下的值, 再异步写 config.json (失败只记日志)
function saveConfig(key, value) {
    configCache[key] = value;
    musicxx.storage.setConfig(key, value).then(function () {
        return null;
    }, function (err) {
        musicxx.host.log(3, "Failed to write config: " + err.message);
    });
}

/// 当前生效的心跳间隔 (配置还没读到 / 值非法时用默认值)
function configuredHeartbeatMs() {
    const value = configCache.heartbeatMs;
    return (typeof value === "number") ? value : DEFAULT_HEARTBEAT_MS;
}

/// 慢生成页 `slow` 用到的两个值: 生成函数占住线程多久、已经生成过几次
///
/// 只有原生用例用这份页面: 它要证明主程序在生成慢的时候既不卡住、也不清掉上一份内容。
const SLOW_CONTENT_MS = 300;
let slowContentRuns = 0;

/// 三个页面（`card` / `settings` / `slow`）都是 `musicxx.ui.page` 上的内容
///
/// 地址 `ext://<插件 id>/<内容 id>` 的最后一段就是内容 id。动作不再返回视图：
/// 改完状态调 [refreshPage]，主程序让那一页的内容重生成一份。
function registerPages() {
    musicxx.ui.content.register({
        id: "card",
        slot: "musicxx.ui.page",
        title: "example_js 说明页",
    }, function () {
        return cardView({ view: "card" });
    });
    musicxx.ui.content.register({
        id: "settings",
        slot: "musicxx.ui.page",
        title: "example_js 设置页",
    }, function () {
        return settingsView({ view: "settings" }, null);
    });
    // 测试用：生成函数占住线程 300 ms，每次交回一份递增的内容
    musicxx.ui.content.register({
        id: "slow",
        slot: "musicxx.ui.page",
        title: "example_js 慢生成页",
    }, function () {
        const end = Date.now() + SLOW_CONTENT_MS;
        while (Date.now() < end) {
            // 故意忙等（模拟插件在生成里卡住）
        }
        slowContentRuns += 1;
        return { blocks: [{ kind: "Text", text: "slow run " + slowContentRuns }] };
    });
}

/// 动作改完状态后让发起的那一页重出一份内容
function refreshPage(args) {
    const view = (args && args.view === "card") ? "card" : "settings";
    musicxx.ui.slot.update("musicxx.ui.page", [view]);
    return { ok: true };
}

/// 设置页按钮: 切换"跳过广告曲目"
///
/// 功能页 (`card`) 的列表项也复用这个能力: 用 `args.view` 说明要刷新成哪个页面
/// (缺省 = 设置页)。
musicxx.capability.register("toggleSkipAds", function (args) {
    const next = !skipAdsEnabled();
    saveConfig("skipAds", next);
    musicxx.host.log(2, "Settings page: skip ad tracks → " + next);
    return refreshPage(args);
});

/// 设置页按钮: 切换"限制播放速度"
///
/// 同 `toggleSkipAds`：功能页 (`card`) 的列表项也复用这个能力 (看清楚现生效的值)。
musicxx.capability.register("toggleSpeedLimit", function (args) {
    const next = !speedLimitEnabled();
    saveConfig("speedLimit", next);
    musicxx.host.log(2, "Settings page: limit playback speed → " + next);
    return refreshPage(args);
});

/// 设置页按钮: 把提示语改回默认值
musicxx.capability.register("resetGreeting", function (args) {
    const value = (args && args.value) ? String(args.value) : "example_js 已加载";
    saveConfig("greeting", value);
    return refreshPage(args);
});

/// 设置页按钮: 循环切换心跳间隔 (10 → 30 → 60 秒 → 10)
musicxx.capability.register("cycleHeartbeat", function (args) {
    const current = configuredHeartbeatMs();
    let index = 0;
    for (let i = 0; i < HEARTBEAT_OPTIONS.length; ++i) {
        if (HEARTBEAT_OPTIONS[i] === current) {
            index = i;
        }
    }
    const next = HEARTBEAT_OPTIONS[(index + 1) % HEARTBEAT_OPTIONS.length];
    saveConfig("heartbeatMs", next);
    applyHeartbeat(next);
    return refreshPage(args);
});

/// 广播 (`musicxx.broadcast`)
///
/// 广播 = 所有者改了东西, 通知所有关心的人。这里演示两件事:
/// 1. 声明并发布自己的一个频道 (`cache: latest` = 有当前值, 订阅时先补一次);
/// 2. 订阅官方频道 (用户改动画等级时回调) 与读一次当前值。
///
/// 广播没有写入: 要改应用或别的插件的状态, 调能力 (`musicxx.capability.call`)。
const GREETING_TOPIC = "demo.greeting";
musicxx.broadcast.declare({
    id: GREETING_TOPIC,
    cache: "latest",
    publish: "owner",
    title: "示例问候语",
    subtitle: "演示用: 订阅它就能收到本插件发布的问候语"
});
musicxx.broadcast.publish(GREETING_TOPIC, "example_js 已加载");

/// 流结束自检用的频道: 顶层声明 + 顶层订阅 (登记回放时就建好),
/// probe 只负责发布 / 结束 (运行期订阅是投递不等待, 当场发布收不到值)
musicxx.broadcast.declare({
    id: STREAM_TOPIC,
    cache: "none",
    publish: "owner",
    title: "示例流",
    subtitle: "演示用: 属主结束这条流时, 订阅方会收到结束回调"
});
musicxx.broadcast.subscribe(STREAM_TOPIC, function () {
    streamEndState.values += 1;
}, null, function (reason) {
    streamEndState.ends += 1;
    streamEndState.reasonOk = (reason && reason.reason === "example_js") ? 1 : 0;
});
streamSubscribed = 1;

/// 官方频道变化 (broadcast.subscribe): 用户改动画等级时会被叫到
let animatedLevelChanges = 0;
let lastAnimatedLevel = "";
musicxx.broadcast.subscribe("musicxx.ui.animatedLevel", function (value, info) {
    ++animatedLevelChanges;
    lastAnimatedLevel = String(value);
    musicxx.host.log(2, "Animation level changed to " + value + " (channel=" + info.id + ")");
});

/// 权威读一次当前值 (启动时读就好); 结果留给 probe 展示
let readAnimatedLevel = "(没有当前值)";
{
    const level = musicxx.broadcast.read("musicxx.ui.animatedLevel");
    if (level !== null && level !== undefined) {
        readAnimatedLevel = String(level);
    }
}

/// 异步能力 (返回 Promise): 插件框架会一直等到它结算, 再把结果交给调用方
///
/// 与钩子处理器同一套做法 (没有等待超时): 慢就是调用方多等一会儿。
musicxx.capability.register("slowProbe", function (args) {
    const waitMs = (args && Number.isFinite(args.waitMs)) ? Math.trunc(args.waitMs) : 200;
    return new Promise(function (resolve) {
        setTimeout(function () {
            resolve({ ok: true, waitedMs: waitMs, pluginId: musicxx.pluginId });
        }, waitMs);
    });
});

/// 流结束自检: 发布 → 所有者结束 → 再发布（应当被拒）
///
/// 期望: 发布/结束都成功；结束之后再发布抛错（结束过的频道发不出去）；
/// 订阅方的结束回调恰好一次且拿到 reason。
function runStreamEndCheck() {
    streamEndState = {
        subscribed: streamSubscribed, publishOk: 0, endOk: 0, values: 0, ends: 0,
        reasonOk: 0, afterEndError: "", error: ""
    };
    try {
        musicxx.broadcast.publish(STREAM_TOPIC, { v: 1 });
        streamEndState.publishOk = 1;
        musicxx.broadcast.end(STREAM_TOPIC, { reason: "example_js" });
        streamEndState.endOk = 1;
        try {
            musicxx.broadcast.publish(STREAM_TOPIC, { v: 2 });
        } catch (e) {
            streamEndState.afterEndError = String((e && e.message) ? e.message : e);
        }
    } catch (e) {
        streamEndState.error = String((e && e.message) ? e.message : e);
    }
}

/// 能力: 供 Dart 侧 `plugin_call` 探针调用
musicxx.capability.register("probe", function (args) {
    // 调试级日志（1 = debug）：只有打开了插件框架的调试模式才会记录与回传。
    // 这里是插件的“每次调用都打一行”的日志，正好拿来对照调试开关。
    musicxx.host.log(1, "Debug probe: someone is reading self-check info");
    if (args && args.streamEndCheck) { runStreamEndCheck(); }
    const info = musicxx.host.info();
    const ui = (info && typeof info.ui === "object" && info.ui !== null) ? info.ui : null;
    const greetingPeek = musicxx.broadcast.read(GREETING_TOPIC);
    // 自己的统计: 实现链能力几个 (3 个裁决 + 功能埋点通用通道)、订阅几个、定时器几个
    const selfStats = musicxx.stats.getSelf() || {};
    return {
        pluginId: musicxx.pluginId,
        implementationCount: selfStats.implementations || 0,
        songChangedCount: songChangedCount,
        lastSongName: lastSongName,
        errorCount: errorCount,
        timerTicks: timerTicks,
        hostPlatform: info.platform || "",
        // 客户端界面能力段 (host.info().ui): 插件据此决定该给什么界面内容
        hostUiKind: (ui && ui.kind) ? String(ui.kind) : "",
        hostUiBlocks: (ui && Array.isArray(ui.blocks)) ? ui.blocks.length : -1,
        currentSongName: currentSongName(),
        uiEntries: musicxx.ui.item.entries().length,
        // 自读统计 (只观测不限制; 插件可据此显示自己的用量)
        selfStatsImplementations: selfStats.implementations || 0,
        crossPending: crossCallState.pending,
        crossOk: crossCallState.ok,
        crossKeys: crossCallState.keys,
        crossError: crossCallState.error,
        // 配置读取 (config.json; 默认值由脚本在 getConfig 里给)
        configSkipAds: configCache.skipAds,
        configGreeting: configCache.greeting,
        configSpeedLimit: configCache.speedLimit,
        // 广播: 自己声明的条数 / 官方频道的变化次数与最新值 / 读到的当前值 / 订阅人数
        varOwn: musicxx.broadcast.declared().length,
        animatedLevelChanges: animatedLevelChanges,
        lastAnimatedLevel: lastAnimatedLevel,
        readAnimatedLevel: readAnimatedLevel,
        greetingPeek: (greetingPeek === undefined) ? null : greetingPeek,
        greetingSubscribers: musicxx.broadcast.subscribers(GREETING_TOPIC),
        // 流结束自检 (广播表 v3)
        streamEndSubscribed: streamEndState.subscribed,
        streamEndPublishOk: streamEndState.publishOk,
        streamEndEndOk: streamEndState.endOk,
        streamEndValues: streamEndState.values,
        streamEndEnds: streamEndState.ends,
        streamEndReasonOk: streamEndState.reasonOk,
        streamEndAfterEndError: streamEndState.afterEndError,
        streamEndError: streamEndState.error,
    };
});

/// 能力: 演示主程序网络代理通道 (musicxx.net.fetch)
///
/// 说明: 这条通道是**可选便利能力**, `musicxx.net` 权限只表示
/// "允许用主程序代理通道"; 主程序不限定可访问的域名 (任意 http/https 地址都可以请求)。
/// 非 2xx 也会正常返回 (status 交给脚本判断); 只有传输失败/超时才是 ok=false + error。
let fetchState = { pending: 0, ok: 0, status: 0, bytes: 0, error: "" };
musicxx.capability.register("fetchEcho", function (args) {
    const url = (args && args.url) ? String(args.url) : "https://api.github.com/zen";
    fetchState = { pending: 1, ok: 0, status: 0, bytes: 0, error: "" };
    musicxx.net.fetch({ url: url, timeoutMs: 10000 }).then(function (resp) {
        fetchState = {
            pending: 0,
            ok: (resp && resp.ok) ? 1 : 0,
            status: (resp && resp.status) ? resp.status : 0,
            bytes: (resp && resp.bodyBytes) ? resp.bodyBytes : 0,
            error: (resp && resp.ok) ? "" : ((resp && resp.error) || "unknown"),
        };
        musicxx.host.log(2, "net.fetch done: ok=" + fetchState.ok + " status=" + fetchState.status);
    }, function (err) {
        fetchState = { pending: 0, ok: 0, status: 0, bytes: 0, error: err.message };
        musicxx.host.log(3, "net.fetch failed: " + err.message);
    });
    return { accepted: 1, url: url };
});

/// 能力: 回读最近一次 net.fetch 的结果 (测试用)
musicxx.capability.register("fetchProbe", function () {
    return {
        pending: fetchState.pending,
        ok: fetchState.ok,
        status: fetchState.status,
        bytes: fetchState.bytes,
        error: fetchState.error,
    };
});

/// 能力: 重新读取 config.json (设置页改完配置后调用)
musicxx.capability.register("reloadConfig", function () {
    refreshConfig();
    return { accepted: 1 };
});

/// 主动调用应用功能埋点的最近一次结果（`featureProbe` 回读用）
let featureCallState = { pending: 0, ok: 0, keys: 0, error: "" };

/// 插件页面: 主页入口指向 `ext://example_js/card`
///
/// 主程序打开这个页面时调用**同名能力** (`card`), 由脚本返回视图描述 ——
/// 页面内容由插件给 (这里用 kit 拼装), 排版与控件仍由客户端渲染。
/// 页面里的按钮可以调用本插件能力 (返回 `{view:...}` 时直接刷新当前页)、
/// 执行官方动作, 或跳到另一个插件页面 (这里跳本插件的设置页)。
function cardView(args) {
    const env = viewEnv(args);
    const cross = crossCallState.pending === 1
        ? "调用中"
        : (crossCallState.ok === 1
            ? ("成功, returned " + crossCallState.keys + " fields")
            : (crossCallState.error === "" ? "未调用" : ("失败: " + crossCallState.error)));
    const net = fetchState.pending === 1
        ? "请求中"
        : (fetchState.error !== ""
            ? ("失败: " + fetchState.error)
            : (fetchState.ok === 1 ? ("HTTP " + fetchState.status + ", " + fetchState.bytes + " 字节") : "未调用"));
    return {
        title: "JS 示例插件",
        subtitle: "页面内容来自能力 `card`, 渲染由客户端完成",
        blocks: [
            kit.hint({ text: "这个页面演示插件的声明式页面: 插件只返回块描述 (文本 / 布局 / 按钮), 不写界面代码。" }, env),
            kit.divider({}, env),
            kit.listRow({
                title: "切歌次数",
                subtitle: lastSongName === "" ? "还没有切过歌" : ("最后播放: " + lastSongName),
                trailing: String(songChangedCount),
            }, env),
            kit.listRow({
                title: "播放错误次数",
                subtitle: "第 1 次错误建议换源, 之后交给主程序原有策略",
                trailing: String(errorCount),
            }, env),
            kit.listRow({
                title: "定时器心跳",
                subtitle: "每 " + configuredHeartbeatMs() + " 毫秒写一条日志",
                trailing: String(timerTicks),
            }, env),
            kit.listRow({
                title: "已注册的 UI 项",
                subtitle: "主页入口 / 歌曲菜单",
                trailing: String(musicxx.ui.item.entries().length),
            }, env),
            kit.listRow({
                title: "跨插件调用",
                subtitle: "目标: example_native 的 probe 能力",
                trailing: cross,
            }, env),
            kit.listRow({
                title: "主程序网络通道",
                subtitle: "musicxx.net.fetch 最近一次结果",
                trailing: net,
            }, env),
            kit.listRow({
                title: "跳过广告曲目",
                subtitle: "点这一条直接切换 (等于设置页里的开关)",
                trailing: skipAdsEnabled() ? "已开启" : "已关闭",
                action: { kind: "call", name: "toggleSkipAds", args: { view: "card" } },
            }, env),
            kit.listRow({
                title: "限制播放速度",
                subtitle: "点这一条直接切换 (0.25x~3x 之外的改回合法值)",
                trailing: speedLimitEnabled() ? "已开启" : "已关闭",
                action: { kind: "call", name: "toggleSpeedLimit", args: { view: "card" } },
            }, env),
            kit.button({ label: "刷新本页", variant: "full", highlight: true, action: "card" }, env),
            kit.button({
                label: "调用 example_native 的能力",
                variant: "full",
                action: { kind: "call", name: "crossCall", args: { target: "example_native", method: "probe" } },
            }, env),
            kit.button({ label: "测试主程序网络通道", variant: "full", action: "fetchEcho" }, env),
            kit.button({
                label: "打开本插件设置页",
                variant: "full",
                action: { kind: "route", route: "ext://example_js/settings" },
            }, env),
        ],
    };
}

/* ==================== 页面内容（`musicxx.ui.page`） ==================== */

/// 注册两个页面（内容 id 就是地址里那一段）
registerPages();

/// 兼容旧客户端的取视图入口（主程序新版不调它，页面读 `musicxx.ui.page` 上的内容）
///
/// 删除时间：主程序删掉 `callPluginView` 的那一步（旧客户端不再存在）。
musicxx.capability.register("settings", function (args) {
    return { view: settingsView(args, null) };
});

musicxx.capability.register("card", function (args) {
    return { view: cardView(args) };
});

/* ==================== 功能埋点: 声明 + 实现 + 调用（插件互通） =====================
 *
 * 这一段演示"插件自己定义功能、别的插件与应用都能调它":

 * 1) `feature.define(...)` 声明一个功能埋点（id 必须落在自己的命名空间里）；
 * 2) `feature.provide(id, fn)` 登记实现 —— 实现走**一条固定通道**
 *    (`musicxx.feature.point.call`)，同一条通道上的所有实现都收到同一次调用，
 *    所以 `fn` 只需按 args 算自己的结果，过滤与包装由糖负责；
 * 3) 任何一方（应用、别的插件）用 `musicxx.capability.call(id, args)` 调它。
 *
 * 注意：这条通道是**同步裁决**（处理器必须同步返回）。长任务请提前算好，
 * 或者做成能力（`musicxx.capability.register` + `musicxx.capability.call`）。
 */
musicxx.capability.define({
    id: "plugin." + musicxx.pluginId + ".beat",
    title: "节拍检测（示例）",
    subtitle: "按 BPM 与拍号算出若干拍的时刻（示例：不读音频，只做算式）",
    args: "bpm（每分钟拍数，缺省 120）、beats（要几拍，缺省 4）",
    result: "{bpm, beats: [ms, ...], confident}",
});

musicxx.capability.provide("plugin." + musicxx.pluginId + ".beat", function (args) {
    const bpm = (args && Number.isFinite(args.bpm) && args.bpm > 0) ? args.bpm : 120;
    const count = (args && Number.isFinite(args.beats) && args.beats > 0)
        ? Math.min(Math.trunc(args.beats), 64)
        : 4;
    const stepMs = Math.round(60000 / bpm);
    const beats = [];
    for (let i = 0; i < count; i++) {
        beats.push(i * stepMs);
    }
    return { bpm: bpm, beats: beats, confident: 0.9 };
});

/// 能力: 让 Dart 侧/测试回读功能埋点这一段的状态（谁声明了、provide 了哪些点）
musicxx.capability.register("featureProbe", function () {
    // 主动调应用留出的一个功能埋点: 封面取色（`path`/`url`/`data` 三选一；
    // 这里不给来源 = 当前歌曲的封面）。调用零副作用: 不改应用状态。
    // 没有实现/当前没有封面时拿到的是 `no_impl`/`bad_args`，属于正常结果。
    musicxx.capability.call("musicxx.media.palette.analyse", {}).then(function (result) {
        featureCallState = { pending: 0, ok: 1, keys: Object.keys(result || {}).length, error: "" };
        musicxx.host.log(2, "App feature point call ok: " + featureCallState.keys + " fields");
    }, function (err) {
        featureCallState = { pending: 0, ok: 0, keys: 0, error: err.message };
        musicxx.host.log(3, "App feature point call failed: " + err.message);
    });
    return {
        declared: "plugin." + musicxx.pluginId + ".beat",
        ownerTag: "plugin." + musicxx.pluginId + ".beat",
        callPending: featureCallState.pending,
        callOk: featureCallState.ok,
        callKeys: featureCallState.keys,
        callError: featureCallState.error,
    };
});

/// 能力: 让 Dart 侧/测试摘除上面那个功能埋点的实现（`feature.unprovide`）
///
/// 用来验证"摘除之后不再回答"：真实插件一般不需要主动摘除（停用/卸载自动撤）。
musicxx.capability.register("featureUnprovide", function () {
    musicxx.capability.unprovide("plugin." + musicxx.pluginId + ".beat");
    return { accepted: 1 };
});

console.log("example_js loaded (pid=" + musicxx.pluginId + ")");
