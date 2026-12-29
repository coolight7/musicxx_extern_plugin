/// example_js_playing_bg 的页面脚本: 配置页 / 设置页 / 频谱页
///
/// 插件不写界面代码：页面是"块描述"（文本 / 行 / 分组 / 按钮 / 下拉控件 / 内联 shader 块），
/// 由客户端按自己的能力渲染（`kit` 是随插件分发的界面 kit）。
///
/// - `card`: 配置页（主页入口指向它）：状态 + 背景样式 / 歌曲图内容 / 参数下拉 + 开关 + 操作按钮；
/// - `settings`: 设置页：只放一个跳转配置页的按钮（配置项全部在 `card` 里）；
/// - `spectrumProbe`: 频谱页（快照频道 + 异步动作 + 内联 Shader 块 + 动画块示例）。
///
/// 页面只放控件与当前状态：样式说明、参数含义写在脚本注释与插件 README 里，不铺在页面上。
/// 处理器一律**同步返回**页面：要读实时数据读快照频道，动作结果异步读、读完记下来回读
/// （处理器里等动作会与调用方互锁，只能等到超时）。

/// 界面 kit（基础 kit + musicxx 扩展 kit，随插件目录分发）
const kit = pluginxx.ui.kit;

/// 卡片现在只收一块内容：多行先包一层 Column（`kit.card` 的 `child` 是单个块）
///
/// kit 的行模板自身留白很小（上下 6），卡片里多行时再按 [gap] 给行与行之间留一点空。
function columnOf(children, gap) {
    if (gap && gap > 0) {
        return { kind: "Column", gap: gap, children: children };
    }
    return { kind: "Column", children: children };
}

/// 客户端能力段（插件框架取页面时会放进参数）
function viewEnv(args) {
    if (args && typeof args.ui === "object" && args.ui !== null) {
        return args.ui;
    }
    return null;
}

/* ==================== 槽位状态文字 ==================== */

/// 当前生效的样式：`blur` / `card` / … 之一，或者 `builtin` / `other`
///
/// 已经在画的看 `itemId`（现在由谁在画），还没生效的看 `selectedId`（用户选中了谁）：
/// 切换要经过一次动作往返，选中后到生效之间用后者，按钮才算"点得动、有反应"。
function currentStyle() {
    const slot = slotMirrorOf(BACKGROUND_SLOT) || {};
    const itemStyle = styleOfItem(slot.itemId || "");
    if (itemStyle) {
        return itemStyle;
    }
    const selectedStyle = styleOfItem(slot.selectedId || "");
    if (selectedStyle) {
        return selectedStyle;
    }
    const selected = slot.selectedId || "";
    if (selected === "" || selected.indexOf("musicxx.") === 0) {
        return STYLE_BUILTIN;
    }
    return STYLE_OTHER;
}

/// 背景槽位的状态文本：是不是本插件在画 / 选中了本插件但还没渲染 / 内置 / 别人的样式
///
/// 镜像里的 `selectedId` 是"用户选中的是谁"（可能是 `musicxx.*` 内置项），`itemId` 是
/// "现在由哪个插件项在画"（没有插件项生效时为空）。两个字段分开读，才能既说清"内置背景"，
/// 又说清本插件到底有没有在画。
function backgroundStateText() {
    const slot = slotMirrorOf(BACKGROUND_SLOT) || {};
    const selected = slot.selectedId || "";
    const current = slot.itemId || "";
    // 镜像还没反映这次请求（动作还在往返）时先显示"已请求"；反映之后标记就没用了
    if (lastBackgroundRequest !== "" && selected !== lastBackgroundRequest) {
        return "已请求";
    }
    lastBackgroundRequest = "";
    if (styleOfItem(current) !== "") {
        return "生效中";
    }
    if (styleOfItem(selected) !== "") {
        return "已选中";
    }
    if (selected.indexOf("musicxx.") === 0) {
        return "内置背景";
    }
    return selected === "" ? "无状态" : "其它插件";
}

/// 正在画的是哪一套样式（本插件的短名 / 内置背景 / 别人的样式）
function styleTextOfCurrent() {
    const slot = slotMirrorOf(BACKGROUND_SLOT) || {};
    const current = styleOfItem(slot.itemId || "");
    if (current !== "") {
        return STYLE_SHORT[current];
    }
    const selected = styleOfItem(slot.selectedId || "");
    if (selected !== "") {
        return STYLE_SHORT[selected];
    }
    const id = slot.selectedId || "";
    if (id.indexOf("musicxx.") === 0) {
        return "内置背景";
    }
    return id === "" ? "无状态" : "其它";
}

/// 本插件的渲染状态
///
/// `itemId` 是本插件时才有渲染可言：`visible:false` 表示主程序停止渲染（播放页被遮挡、
/// 切到后台，或者播放页当前根本不在页面上），插件可以据此停掉自己的耗时工作。
/// 槽位状态里不再有 `animate` / `maxFps`：它们是每个着色器块自己的字段。
function renderStateText() {
    const slot = slotMirrorOf(BACKGROUND_SLOT) || {};
    if (styleOfItem(slot.itemId || "") === "") {
        return "未生效";
    }
    if (slot.visible === false) {
        return "未在渲染";
    }
    return "渲染中";
}

/// 歌曲图槽位的状态文本
function iconStateText() {
    const slot = slotMirrorOf(ICON_SLOT) || {};
    if (!slot || Object.keys(slot).length === 0) {
        return "无状态";
    }
    if (slot.itemId === ITEM_ID_ICON) {
        return "已隐藏";
    }
    if (slot.selectedId === ITEM_ID_ICON && slot.itemId !== ITEM_ID_ICON) {
        return "检查中";
    }
    // 没有选中项、或选中项是内置显示（`musicxx.circle` / `musicxx.square` /
    // `musicxx.adaptive` 这些形状）时，画的是主程序自己的歌曲图
    if (!slot.selectedId || slot.selectedId.indexOf(BUILTIN_ICON_PREFIX) === 0) {
        return "显示中";
    }
    return "别的样式";
}

/* ==================== 通用排版 ==================== */

/// 开关行：用 kit 的 `switchRow` 预设（标题 + 右侧开关，整行可点）
///
/// `action` 只写调用名与参数（`view`）：取反后的值由开关控件自己带上，点行里任何位置
/// （标题或开关）都派发同一个动作。
function switchControl(id, title, value, viewId, env) {
    return kit.switchRow({
        id: id,
        title: title,
        value: value,
        action: {
            kind: "call",
            name: "setOption",
            args: { view: viewId },
        },
    }, env);
}

/// 下拉选择行：标题 + 下拉框（选中后把 `{id, value}` 交给 `setOption`）
///
/// 用 kit 的 `selectRow`（`Block` → `Column` → 标题 + `Control(select)`）：候选多时比一排
/// 按钮省地方，窄窗口也不会把按钮挤成好几行。`view` 写在动作参数里，改完刷新发起那一页。
function selectControl(id, title, value, options, viewId, env) {
    return kit.selectRow({
        id: id,
        title: title,
        value: value,
        options: options,
        action: {
            kind: "call",
            name: "setOption",
            args: { view: viewId },
        },
    }, env);
}

/// 数值候选项（`values` 里每一项生成一个 `{value, label}`）
function optionsOf(values, labelOf) {
    return values.map(function (value) {
        return { value: value, label: labelOf(value) };
    });
}

/// 候选项里没有当前值时，把当前值补到最前面
///
/// 手改 config.json 写了档位外的值（或者样式被别的插件切走）时，下拉框按 `value` 找不到当前项
/// 会落到第一项，显示出来的值和状态行对不上；补一项就能如实显示。
function withCurrentOption(options, current, labelOf) {
    for (let i = 0; i < options.length; ++i) {
        if (options[i].value === current) {
            return options;
        }
    }
    return [{ value: current, label: labelOf(current) }].concat(options);
}

/// 数字标签（档位数字直接显示）
function numberLabel(value) {
    return String(value);
}

/// 倍率标签（1 → "1×"）
function timesLabel(value) {
    return value + "×";
}

/// 百分比标签（0.75 → "75%"）
function percentLabel(value) {
    return Math.round(value * 100) + "%";
}

/// 背景样式候选：八种样式 + 内置背景
///
/// 当前样式是别人的（`other`）时把『其它样式』也放进去，如实显示当前状态。
function styleOptions() {
    const options = [
        { value: STYLE_BLUR, label: STYLE_SHORT[STYLE_BLUR] },
        { value: STYLE_CARD, label: STYLE_SHORT[STYLE_CARD] },
        { value: STYLE_VINYL, label: STYLE_SHORT[STYLE_VINYL] },
        { value: STYLE_REFLECTION, label: STYLE_SHORT[STYLE_REFLECTION] },
        { value: STYLE_LATTICE, label: STYLE_SHORT[STYLE_LATTICE] },
        { value: STYLE_RING, label: STYLE_SHORT[STYLE_RING] },
        { value: STYLE_TASSEL, label: STYLE_SHORT[STYLE_TASSEL] },
        { value: STYLE_BOUND, label: STYLE_SHORT[STYLE_BOUND] },
        { value: STYLE_BUILTIN, label: "内置背景" },
    ];
    if (currentStyle() === STYLE_OTHER) {
        options.push({ value: STYLE_OTHER, label: "其它样式" });
    }
    return options;
}

/// 歌曲图内容候选：原图 + 四种效果
///
/// 只换歌曲图里那张图（渲染槽位 `player.icon.image`）：形状裁剪、描边、点击播放 / 暂停与拖动切歌
/// 都还是主程序画。
function iconImageOptions() {
    const options = [
        { value: ICON_IMAGE_BUILTIN, label: "原图" },
        { value: ICON_IMAGE_HEAT, label: ICON_IMAGE_SHORT[ICON_IMAGE_HEAT] },
        { value: ICON_IMAGE_OIL, label: ICON_IMAGE_SHORT[ICON_IMAGE_OIL] },
        { value: ICON_IMAGE_PIXEL, label: ICON_IMAGE_SHORT[ICON_IMAGE_PIXEL] },
        { value: ICON_IMAGE_RAIN, label: ICON_IMAGE_SHORT[ICON_IMAGE_RAIN] },
    ];
    if (currentIconImageStyle() === ICON_IMAGE_OTHER) {
        options.push({ value: ICON_IMAGE_OTHER, label: "其它样式" });
    }
    return options;
}

/// 状态区：槽位 / 样式 / 渲染 / 歌曲图 / 取色 / 前景色 / 纹理 / 封面变化通知 / 最近一次操作
///
/// 用 kit 的 `listRow` 预设（标题 + 右侧状态）。右侧文本没有宽度约束，所以只写最短的
/// 关键词（详细原因在脚本注释与日志里）。
function statusRows(env) {
    return [
        kit.listRow({ title: "播放页背景", trailing: backgroundStateText() }, env),
        kit.listRow({ title: "当前样式", trailing: styleTextOfCurrent() }, env),
        kit.listRow({ title: "渲染状态", trailing: renderStateText() }, env),
        kit.listRow({ title: "播放页歌曲图", trailing: iconStateText() }, env),
        kit.listRow({ title: "歌曲图内容", trailing: iconImageStateText() }, env),
        kit.listRow({ title: "封面取色", trailing: paletteStateText() }, env),
        kit.listRow({ title: "自动调整前景色", trailing: foregroundStateText() }, env),
        kit.listRow({ title: "插件纹理", trailing: boundImageState }, env),
        kit.listRow({ title: "封面变化通知", trailing: coverHookBound ? "已绑定" : "已移除" }, env),
        kit.listRow({ title: "最近一次操作", trailing: lastLinkNote || "无" }, env),
    ];
}

/// 频谱状态文字（读快照频道 `musicxx.state.spectrum`，播放中约 10 Hz 推送）
///
/// `available` 为假时 `level` / `bands` 都是 0，用 `status` 说明原因
/// （"正在提取" / "未启用音乐动效" / ...）。不要按数值判断"有没有数据"。
function spectrumStateText() {
    const s = musicxx.broadcast.read("musicxx.state.spectrum");
    if (!s) {
        return "无状态";
    }
    if (s.available === true) {
        const level = (typeof s.level === "number" && isFinite(s.level)) ? s.level : 0;
        return "有数据（响度 " + Math.round(level * 100) + "%）";
    }
    switch (s.status) {
        case "loading":
            return "正在提取";
        case "off":
            return "『音乐动效』未启用";
        case "unavailable":
        default:
            return "无数据";
    }
}

/* ==================== 设置页 ==================== */

/// 设置页：只留一个跳转配置页的按钮
///
/// 配置项（样式 / 歌曲图内容 / 参数 / 开关 / 操作）都在配置页 `card` 里：
/// 从「插件 → 设置」进来的用户点这个按钮跳到那边。
function settingsView(args) {
    const env = viewEnv(args);
    return {
        title: PLUGIN_TITLE + " · 设置",
        blocks: [
            kit.button({
                label: "打开配置页面",
                variant: "full",
                highlight: true,
                action: { kind: "route", route: "ext://" + PLUGIN_ID + "/" + HOME_VIEW_ID },
            }, env),
        ],
    };
}

/* ==================== 配置页 ==================== */

/// 配置页（主页入口）：状态、样式与歌曲图内容、参数、开关与操作
///
/// 页面只放控件与当前状态：各项参数怎么影响画面写在 `backgrounds.js` / `icons.js` 的注释与
/// 插件 README 里。
function cardView(args) {
    const env = viewEnv(args);
    return {
        title: PLUGIN_TITLE,
        blocks: [
            kit.card({
                title: "状态",
                child: columnOf(statusRows(env), 30),
            }, env),
            kit.card({
                title: "样式",
                child: columnOf([
                    selectControl("mode", "背景样式", currentStyle(), styleOptions(), HOME_VIEW_ID, env),
                    selectControl("iconImage", "歌曲图内容", currentIconImageStyle(), iconImageOptions(),
                        HOME_VIEW_ID, env),
                ], 30),
            }, env),
            kit.card({
                title: "参数",
                child: columnOf([
                    selectControl("blur", "模糊档位", configuredBlur(),
                        withCurrentOption(optionsOf(BLUR_CHOICES, numberLabel), configuredBlur(), numberLabel),
                        HOME_VIEW_ID, env),
                    selectControl("zoom", "背景放大倍数", configuredZoom(),
                        withCurrentOption(optionsOf(ZOOM_CHOICES, timesLabel), configuredZoom(), timesLabel),
                        HOME_VIEW_ID, env),
                    selectControl("share", "图片占比（沉浸）", configuredShare(),
                        withCurrentOption(optionsOf(SHARE_CHOICES, percentLabel), configuredShare(), percentLabel),
                        HOME_VIEW_ID, env),
                    selectControl("spin", "唱片转速（黑胶）", configuredSpin(),
                        withCurrentOption(optionsOf(SPIN_CHOICES, timesLabel), configuredSpin(), timesLabel),
                        HOME_VIEW_ID, env),
                    selectControl("bgRate", "背景动画速率", configuredBgRateValue(),
                        withCurrentOption(optionsOf(BG_RATE_OPTIONS, bgRateText), configuredBgRateValue(), bgRateText),
                        HOME_VIEW_ID, env),
                ], 30),
            }, env),
            kit.card({
                title: "开关",
                child: columnOf([
                    switchControl("ripple", "热浪扭曲波纹", configuredRipple(), HOME_VIEW_ID, env),
                    switchControl("hideIcon", "隐藏歌曲图", configuredHideIcon(), HOME_VIEW_ID, env),
                    switchControl("autoForeground", "自动调整前景色", configuredAutoForeground(), HOME_VIEW_ID, env),
                ], 30),
            }, env),
            kit.card({
                title: "操作",
                child: columnOf([
                    kit.button({
                        label: "把当前封面绑成纹理",
                        variant: "full",
                        action: { kind: "call", name: "bindCoverTexture", args: { view: HOME_VIEW_ID } },
                    }, env),
                    kit.button({
                        label: "释放绑定的纹理",
                        variant: "full",
                        action: { kind: "call", name: "unbindCoverTexture", args: { view: HOME_VIEW_ID } },
                    }, env),
                    kit.button({
                        label: coverHookBound ? "移除封面变化处理器" : "绑定封面变化处理器",
                        variant: "full",
                        action: { kind: "call", name: "toggleCoverHook", args: { view: HOME_VIEW_ID } },
                    }, env),
                    kit.button({
                        label: "手动隐藏歌曲图（10 分钟内不自动跟随）",
                        variant: "full",
                        action: { kind: "call", name: "takeIcon", args: { view: HOME_VIEW_ID } },
                    }, env),
                    kit.button({
                        label: "交还歌曲图（恢复上一个形状）",
                        variant: "full",
                        action: { kind: "call", name: "releaseIcon", args: { view: HOME_VIEW_ID } },
                    }, env),
                    kit.button({
                        label: "清空取色缓存",
                        variant: "full",
                        action: { kind: "call", name: "clearPaletteCache", args: { view: HOME_VIEW_ID } },
                    }, env),
                    kit.button({
                        label: "打开频谱读取页",
                        variant: "full",
                        action: { kind: "route", route: "ext://" + PLUGIN_ID + "/spectrumProbe" },
                    }, env),
                ]),
            }, env),
        ],
    };
}

/* ==================== 频谱页 ==================== */

/// 频谱动作结果的说明文本（动作 `musicxx.media.spectrum` 的返回）
///
/// 没有数据不是错误：结果里用 `status` / `available` / `loading` 说明原因，
/// 这时 `level` 与 `bands` 都是 0，但数组长度仍按请求给（结构稳定，不用判键在不在）。
function spectrumActionText(s, err) {
    if (err) {
        return "读取失败: " + err;
    }
    const bands = (s.bands || []).map(function (v) {
        return String(Math.round(v * 100));
    }).join(" / ");
    const where = (typeof s.positionMs === "number" && typeof s.durationMs === "number")
        ? ("，位置 " + Math.round(s.positionMs / 1000) + "s / " + Math.round(s.durationMs / 1000) + "s")
        : "";
    const head = "status = " + s.status
        + "，available = " + (s.available === true)
        + "，unit = " + s.unit
        + "，bandCount = " + s.bandCount
        + "，频带(%) = " + bands
        + where;
    return (s.reason ? (head + "（原因: " + s.reason + "）") : head);
}

/// 最近一次异步读取到的动作结果（还没读回 / 失败都在这里说明）
///
/// 为什么不在处理器里 `await` 动作：主程序打开页面、点按钮都是**同步进插件框架**调用这个
/// 能力（主程序线程全程等插件框架返回），而动作要由应用线程执行 —— 处理器里等动作就会与
/// 调用方互相等下去，最后只能等到超时。所以这一页当场用快照频道画，动作结果异步读、
/// 读完记下来回读。
let spectrumActionState = { pending: 0, text: "", error: "" };

/// 异步读一次动作结果（不等待；读完记进 spectrumActionState，由页面回读）
function refreshSpectrumAction() {
    spectrumActionState.pending = 1;
    musicxx.media.spectrum({ bandCount: 8, unit: "normalized" }).then(function (s) {
        spectrumActionState = {
            pending: 0,
            text: spectrumActionText(s, null),
            error: "",
        };
        musicxx.host.log(2, "Action musicxx.media.spectrum returned: " + spectrumActionState.text);
    }, function (err) {
        spectrumActionState = { pending: 0, text: "", error: err.message };
        musicxx.host.log(3, "Action musicxx.media.spectrum failed: " + err.message);
    });
}

/// 动作结果那一行的说明（第一次打开时通常已经有值：插件加载时就发起过一次读取）
function spectrumActionResultText() {
    if (spectrumActionState.error !== "") {
        return "读取失败: " + spectrumActionState.error;
    }
    if (spectrumActionState.pending === 1) {
        return "读取中（动作已发起，读回后下一次刷新这一页就能看到）";
    }
    if (spectrumActionState.text === "") {
        return "还没读回结果（点按钮会发起读取，读回后再点一次就能看到）";
    }
    return spectrumActionState.text;
}

/// 动作结果那一行的短状态（具体内容看下面的说明）
function spectrumActionShortText() {
    if (spectrumActionState.pending === 1) {
        return "读取中…";
    }
    if (spectrumActionState.error !== "") {
        return "读取失败";
    }
    return (spectrumActionState.text === "") ? "还没有结果" : "已读回";
}

/// 频谱探测页: 处理器**同步返回** (镜像当场可用, 动作结果取自上一次异步读取)
function spectrumProbeView(args) {
    const env = viewEnv(args);
    return {
        title: "当前音频频谱",
        subtitle: "数据来自内置『音乐动效』插件提取的频谱",
        blocks: [
            kit.listRow({
                title: "快照频道",
                subtitle: "musicxx.state.spectrum（同步读，播放中约 10 Hz 刷新）",
                trailing: spectrumStateText(),
            }, env),
            kit.listRow({
                title: "动作结果",
                subtitle: "musicxx.media.spectrum（异步读取，这一行是最近一次读回的结果）",
                trailing: spectrumActionShortText(),
            }, env),
            kit.hint({ text: "动作结果: " + spectrumActionResultText() }, env),
            kit.hint({
                text: "• 没有数据时 status 是 loading（正在提取）/ off（未启用音乐动效）/ " +
                    "unavailable（来源不是本地或缓存、时长超限），这时值恒为 0，请按 status 判断。",
            }, env),
            kit.hint({
                text: "• 这一页也演示了『能力处理器里不能等动作』这条规则：要实时数据读快照频道，" +
                    "要动作结果就异步读、把结果记下来回读。",
            }, env),
            // 动画示例：值表达式 + 动画块（musicxx.AnimatedBuilder / SizeTransition / FadeTransition）
            //
            // 一次声明就够：通道表里定义"这一页用到的几个值"，子树里的字段用
            // {"kind":"source","name":...} 读它们；插件框架每帧求值并只重建读到值的块。
            kit.card({
                title: "动画示例",
                child: columnOf([
                    kit.hint({
                        text: "下面这块由 musicxx.AnimatedBuilder 驱动：高度跟着响度呼吸（smooth + lfo），" +
                            "进场先淡入再撑开（tween 驱动 SizeTransition / FadeTransition）。" +
                            "没有频谱数据时高度取 lfo 的下限，所以画面仍然在动。",
                    }, env),
                    {
                        kind: "musicxx.AnimatedBuilder",
                        maxFps: 30,
                        values: {
                            // 进场进度：打开这一页后从 0 到 1（once，停在终点）
                            "demo.intro": {
                                kind: "tween",
                                from: 0,
                                to: 1,
                                durationMs: 900,
                                ease: "outCubic",
                            },
                            // 呼吸高度：响度（快起慢落）× 缓慢摆动，取不到频谱时是 60~90 的摆动
                            "demo.h": {
                                kind: "mul",
                                of: [
                                    {
                                        kind: "smooth",
                                        attackMs: 20,
                                        releaseMs: 260,
                                        of: { kind: "source", name: "musicxx.spectrum.level" },
                                    },
                                    {
                                        kind: "lfo",
                                        shape: "sine",
                                        periodMs: 2600,
                                        from: 60,
                                        to: 90,
                                    },
                                ],
                            },
                        },
                        child: {
                            kind: "musicxx.FadeTransition",
                            value: { kind: "source", name: "demo.intro" },
                            child: {
                                kind: "musicxx.SizeTransition",
                                axis: "vertical",
                                value: { kind: "source", name: "demo.intro" },
                                child: {
                                    kind: "SizedBox",
                                    height: { kind: "source", name: "demo.h" },
                                    child: { kind: "Text", text: "跟着音乐呼吸的一块（高度由通道驱动）", type: "caption", color: "hint" },
                                },
                            },
                        },
                    },
                    kit.hint({
                        text: "• 值表达式也能写在普通字段上（尺寸 / 进度 / 文本 / visible）。" +
                            "节点表与来源见 docs/plugin-shader-bundle.md §7。",
                    }, env),
                ]),
            }, env),
            // 页面里也能直接画一块着色器（`musicxx.Shader` 块）：用 `SizedBox` 给它确定的高度
            kit.hint({ text: "• 下面两块是页面内联的 Shader 块：上面是晶格，下面是光圈（跟着频谱起伏）：" }, env),
            kit.card({
                child: columnOf([
                    {
                        kind: "SizedBox", height: 300, child: {
                            kind: "Column",
                            children: [
                                kit.shaderBlock({
                                    bundle: "shader/bg.shaderbundle",
                                    speed: 1,
                                    maxFps: 16,
                                    args: {
                                        // 颜色来源：主题色 + 封面提取色（取不到时用 fallback）
                                        uColor1: { kind: "source", name: "musicxx.theme.primary" },
                                        uColor2: { kind: "source", name: "musicxx.icon.main", convert: true, fallback: "#8899aa" },
                                        uColor3: { kind: "source", name: "musicxx.icon.dark", fallback: "#223344" },
                                        uColor4: { kind: "source", name: "musicxx.icon.themeMapping.3" },
                                    },
                                }, env),
                            ]
                        }
                    },
                ]),
            }, env),
            kit.card({
                child: columnOf([
                    {
                        kind: "SizedBox", height: 300, child: {
                            kind: "Column",
                            children: [
                                kit.shaderBlock({
                                    bundle: "shader/ring.shaderbundle",
                                    speed: 1,
                                    maxFps: 16,
                                    args: ringArgs(
                                        { kind: "source", name: "musicxx.theme.primary" },
                                        { kind: "source", name: "musicxx.icon.main", convert: true, fallback: "#8899aa" },
                                        { kind: "source", name: "musicxx.icon.dark", fallback: "#223344" },
                                        { kind: "source", name: "musicxx.icon.themeMapping.3" }
                                    ),
                                }, env),
                            ]
                        }
                    },
                ]),
            }, env),
            kit.button({
                label: "重新读取（镜像实时 + 发起一次动作读取）",
                variant: "full",
                highlight: true,
                action: { kind: "call", name: "spectrumProbe", args: { view: "spectrum" } },
            }, env),
            kit.button({
                label: "返回配置页",
                action: { kind: "route", route: "ext://" + PLUGIN_ID + "/" + HOME_VIEW_ID },
            }, env),
        ],
    };
}

/// 动作从哪个页面发起就刷新哪个页面（`musicxx.ui.slot.update`，见 plugin.js 的 [refreshPage]）
