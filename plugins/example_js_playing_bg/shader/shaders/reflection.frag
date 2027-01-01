#version 460 core

// 播放页背景示例着色器：『倒影』（悬浮的封面投影 + 螺旋流星 + 底部水平水面上的光追倒影）
//
// 画面（新海诚式白天动漫风：透亮的蓝天积云 + 强烈的日光 + 粼粼海面；光与封面在左、流星在右；
// 竖屏时只留封面屏与水面，不画流星）：
//   · 左侧一块悬浮的封面屏（不偏转：法线 = 默认视角相机的朝向轴，面板平面与默认画面平行，
//     画面里是正对镜头的方形）：
//     封面顶边与左边被从左上方照下来的阳光照亮 —— 亮芯 + 往屏内晕开的暖光，
//     屏外也晕开一圈暖色光晕（屏外那段只在封面屏不遮住背景的像素上画），左上亮、右下暗；
//     左上角有几条软边的斜向光柱（sunShaft，丁达尔效应：离开太阳变宽变淡、沿光柱明暗起伏）；
//   · 宽屏右侧 6 个流星：位置一直在封面右边，时而偏左靠近封面、时而回到更右边；
//     拖尾始终向右拖在身后（头部朝左、尾巴向右，像镜头追着朝左飞的流星看），同组相位错开、互相追赶；
//     拖尾按过去时刻的螺旋位置采样，是弯曲的螺旋尾；螺旋角速度较慢；
//     竖屏（narrow > 0.5）不画流星：直接绘制与水里的倒影都不评估流星；
//   · 底部是一面水平的水面（世界坐标 y = kFloorY，与竖着的封面屏垂直），按光追算反射：
//     每个水面像素用一组方向 / 波长 / 速度各不相同的波叠出波面坡度（长涌浪 + 交叉波 + 细纹），
//     视线在波面法线上反射，沿反射射线去求交场景 —— 命中封面屏所在的平面
//     就取那里的颜色（封面图映进水里），没命中就取天空与左上角的暖色逆光（太阳）；
//     宽屏的 6 个流星也按世界坐标求交映进水面（反射射线进到流星活动区才评估）；
//     倒影是封面屏在水平面下方的镜面虚像（倒立、随视角与波面摆动），不是把封面放平铺在地板上；
//     比像素还短的波按像素在水面上的大小淡出（远处不闪成噪点），倒影的封面按水面的细微模糊多点采样；
//     菲涅耳混合（指数 1.7，让水面更通透）：贴水面看（掠射）反射强、向下看是偏亮的海水蓝色
//     （深水色 + 青绿散射，靠近掠射更亮），太阳在波面反光处留下会闪的暖色高光；
//     地平线附近渐隐到同一方向的天空色，天空和水面自然接在一起；
//   · 画风改成新海诚式的透亮白天：地平线淡青 → 中空青蓝 → 天顶钴蓝的天空 + 几层积云（朝光面乳白、背光面蓝灰；
//     云层随时间慢慢飘移，横竖屏都在动），
//     左上角太阳的大片暖白光晕 / 十字星芒 / 丁达尔光柱 / 沿日心连线的镜头光斑与日晕；
//     海水钴蓝发青、波面细碎闪光；后期提亮中间调、暗角更轻；
//     封面屏的圆角边在水面上方的像素按覆盖率叠在水面前（并补上屏外暖色光晕），
//     面板挡住的水面只算整块被盖住的像素，面板四周不会出现一圈被天空色硬切出来的暗边；
//   · 夜间模式（uEnv.x = 1）换成傍晚到黑夜的夜景：暗紫 → 深蓝 → 天顶玄蓝的夜空、
//     地平线落山方位的暖橙晚霞余光、稀疏闪烁的星星、冷白的月亮与月光柱、暗蓝灰的夜云；
//     海水换成暗夜海色，波面浮着青蓝荧光（蓝眼泪）成片光斑与细碎亮点；
//     封面屏 / 光晕的暖白受光换成较弱的冷白月光，整体不再叠白天的亮色；
//   · 参考图里的文字与底部频谱不画。
//
// 视角与手势（背景自己声明的可写值 `orbit`，见 backgrounds.js 的 reflectionOrbitView）：
//   · `uDrag.x` 是累计横向拖动 ÷ 画面宽（向右为正，不夹），拖一屏宽转 120°，可以连续绕场景转；
//     向右拖 = 相机往左绕（yaw 减小）；
//   · `uDrag.y` 是累计纵向拖动 ÷ 画面高（向下为正，手势块已夹在 -1..1），
//     乘 5 后经 `v / (1 + |v|)` 压到 ±5/6，再乘 18°：满拖动时上下各偏 15°；
//     向下拖 = 从更高处往下看，向上拖 = 从更低处往上看。
//
// 场景（世界坐标：x 向右、y 向上、z 朝观众）：
//   · 悬浮封面屏中心约 (-0.50, 0.06, 0.18)，边长约 1.0 世界单位；
//     法线 = 默认视角相机的朝向轴（yaw 20°、elev 10°）：面板平面与默认画面平行，默认视角下正对镜头、不歪；
//     水平位置：竖屏在画面正中（50%），宽屏在左半屏正中（25%），由相机目标 x 按面板中心投影反解；
//     竖屏时镜头拉近、取景目标下移：面板保持同样大小（约占画面宽 70%）、位置落到画面上方；
//   · 右侧流星活动区（只在宽屏画）：x 约 -0.1 ~ 1.2（始终在封面右边），
//     y 约 -0.45 ~ 0.55，z 约 -0.2 ~ 0.4；
//   · 水平水面在 y = kFloorY（-0.45），比封面屏下沿（约 -0.44）低一点，倒影紧贴在封面屏下方；
//   · 暖色逆光方向 `kSunDir` 在默认视角里落在画面左上角。
//
// uniform 约定（主程序每帧填充，成员名不能改）：
//   uParams    = (目标宽, 目标高, 时间秒, 速度)
//   uEnv       = (是否夜间, 是否有封面配色, 是否有频谱数据, 保留)
//   uCoverInfo = (纹理宽, 纹理高, 原图宽高比, 是否有封面)
//   uDrag      = orbit：(累计横向拖动 ÷ 画面宽, 累计纵向拖动 ÷ 画面高, 正在拖动, 0)
//   uBg        = 封面绘制色 0
//   uBg2       = 封面绘制色 1
// 纹理：uniform sampler2D uCover（当前歌曲封面，正方形裁剪；没有封面时是 1×1 透明占位纹理）
//
// 写法限制（与其它背景一致）：源码会翻译成 GLSL ES 1.00 ——
// 只用浮点版内置函数、循环上界写常量、不用运行期下标取 uniform、不定义常量数组。
//
// 编译耗时（第一次进播放页卡顿的来头，见插件包 docs/plugin-shader-bundle.md）：
// 管线在第一次 draw 里由显卡驱动编译；GLSL ES 1.00 里每处函数调用都会内联一份、
// 固定次数的循环会被驱动完全展开，所以「同一段代码出现几遍」直接等于编译时间。
// 这份着色器为此做了三件事，改代码时别把它们拆回去：
//   · 天空的白天 / 夜间共用一份云噪声，配色按 night 混合（原来是白天、夜间各写一份）；
//   · 主视线与水面反射射线共用一份天空、一份流星（main 的 5.1 / 5.2 按次数循环取用）；
//   · 光柱 / 六颗流星 / 拖尾 / 封面屏叠加都走循环，循环上界加 loopSlack()（运行期值，驱动不展开）。
// 改完重新量一次首次出帧耗时：超过 200ms 时日志里会有「Plugin shader first frame is slow」。

uniform MusicxxRenderInfo {
  vec4 uParams;
  vec4 uEnv;
  vec4 uCoverInfo;
  vec4 uDrag;
  vec4 uBg;
  vec4 uBg2;
} render_info;

uniform sampler2D uCover;

layout(location = 0) out vec4 frag_color;

const float kTau = 6.28318530718;
const float kFocal = 2.0;

// 暖色逆光方向：默认视角（yaw +20°、elev 10°）下落在画面左上角
const vec3 kSunDir = vec3(-0.774, 0.198, -0.601);

// 悬浮封面屏（世界坐标：x / z 固定；y 在 main 里按水面高度与面板大小算，下沿贴着水面）
const vec3 kPanelBase = vec3(-0.50, 0.06, 0.18);
const float kPanelHalf = 0.504;
// 竖屏时面板的半边长倍率（竖屏相机拉近，面板保持与宽屏同样大小 → 占画面宽约 70%）
const float kPanelNarrowScale = 1.0;
// 圆角框内沿的半边长（局部坐标，1 = kPanelHalf）
const float kPanelFit = 0.95;
// 流星活动区的世界包围盒（含光晕余量）：视线 / 反射射线先进这个盒子才评估流星
const vec3 kMeteorBoxMin = vec3(-0.35, -0.55, -0.25);
const vec3 kMeteorBoxMax = vec3(1.65, 0.75, 0.55);
// 水面：水平面 y = kFloorY（与竖着的封面屏垂直，紧贴封面屏下沿）
const float kFloorY = -0.45;

// 随机数（浮点哈希：暗部颗粒、星星与云层的格点）
float hash12(vec2 p) {
  vec3 p3 = fract(vec3(p.xyx) * 0.1031);
  p3 += dot(p3, p3.yzx + 33.33);
  return fract((p3.x + p3.y) * p3.z);
}

// 运行期才定下来的一个非正数（uEnv.w 是保留字段，主程序一直写 0；min(…, 0.0) 让它不会是正的）。
// 加在循环上界上：驱动编译时看不出循环能走几轮，就不会把固定次数的循环完全展开成很多份。
// 展开后的代码量是驱动编译着色器耗时的大头（见插件包 docs/plugin-shader-bundle.md）。
float loopSlack() {
  return min(render_info.uEnv.w, 0.0);
}

// 二维值噪声（0~1，平滑插值）：天空的云用
float valueNoise(vec2 p) {
  vec2 i = floor(p);
  vec2 f = fract(p);
  vec2 u = f * f * (3.0 - 2.0 * f);
  float a = hash12(i);
  float b = hash12(i + vec2(1.0, 0.0));
  float c = hash12(i + vec2(0.0, 1.0));
  float d = hash12(i + vec2(1.0, 1.0));
  return mix(mix(a, b, u.x), mix(c, d, u.x), u.y);
}

// 三层叠加的云状噪声（积云的形状）
float cloudNoise(vec2 p) {
  return 0.56 * valueNoise(p)
      + 0.28 * valueNoise(p * 2.07 + vec2(3.7, 1.9))
      + 0.16 * valueNoise(p * 4.13 + vec2(9.1, 4.3));
}

// 云层：白天与夜晚共用同一套形状（按视线方向投到云层平面上采样）
// - 近地平线压扁成小云带、越往上越大朵；云底贴地平线淡出，留出干净的海平线
// - 返回 (薄云丝数量, 积云覆盖, 积云迎光亮度 0~1, 保留)
vec4 cloudField(vec3 d, float time) {
  if (d.y <= 0.01) {
    return vec4(0.0);
  }
  vec3 sunDir = normalize(kSunDir);
  // 高处的薄云丝缕（随时间慢慢漂移）
  vec2 wuv = d.xz / (d.y + 0.20);
  float wisp = cloudNoise(vec2(
      wuv.x * 0.70 + time * 0.020, wuv.y * 1.60 + time * 0.008 + 1.7));
  float veil = smoothstep(0.52, 0.85, wisp) * smoothstep(0.03, 0.14, d.y);
  // 大朵积云（云层平面随时间平移：云从画面一侧慢慢飘向另一侧）
  vec2 cp = d.xz / (d.y + 0.16) * 1.90 + vec2(time * 0.042, time * 0.016);
  float n = cloudNoise(cp);
  float cloud = smoothstep(0.55, 0.67, n) * smoothstep(0.04, 0.15, d.y);
  // 迎光侧（朝太阳 / 月亮）更亮：沿太阳方向错开一点再取噪声比较
  float nSun = cloudNoise(cp + vec2(sunDir.x, sunDir.z) * 0.12);
  float lit = clamp(0.40 + (n - nSun) * 3.0 + 0.20 * smoothstep(0.04, 0.22, d.y), 0.0, 1.0);
  return vec4(veil, cloud, lit, 0.0);
}

// 天空底色（天空与水面反射共用）：白天与夜间共用同一套云形，只在配色上不同
// - 白天：地平线淡青白 → 中空透亮青蓝 → 天顶钴蓝，叠高处的薄云与横向铺开的大朵积云
//   （朝光面乳白、背光面蓝灰），太阳方向有暖白光晕与刺眼的日轮；
// - 夜间（uEnv.x = 1）：地平线暗紫 + 落山方位的暖橙晚霞余光 → 深蓝 → 天顶玄蓝，
//   高处稀疏闪烁的星星、冷白的月亮（小月轮 + 淡晕），云变成暗蓝灰的夜云（朝月一面银蓝）。
// 两套配色一起算、按 night 混合，而不是各写一份：云噪声是整份着色器里代码量最大的一段，
// 写两份等于把它翻译两遍，而驱动编译着色器的时间跟代码量成正比。
vec3 skyColorD(vec3 rd, float time) {
  vec3 d = normalize(rd);
  float up = clamp(d.y, 0.0, 1.0);
  float night = render_info.uEnv.x > 0.5 ? 1.0 : 0.0;
  vec3 sunDir = normalize(kSunDir);
  float s = max(dot(d, sunDir), 0.0);

  // 白天渐变：地平线淡青 → 中空透亮青蓝 → 天顶钴蓝
  vec3 col = mix(vec3(0.70, 0.89, 0.99), vec3(0.33, 0.67, 0.97), smoothstep(0.0, 0.07, up));
  col = mix(col, vec3(0.11, 0.42, 0.89), smoothstep(0.05, 0.20, up));
  col = mix(col, vec3(0.030, 0.165, 0.560), smoothstep(0.18, 0.62, up));
  // 夜空渐变：地平线暗紫 → 深蓝 → 天顶玄蓝
  vec3 ncol = mix(vec3(0.200, 0.145, 0.285), vec3(0.085, 0.075, 0.195), smoothstep(0.0, 0.11, up));
  ncol = mix(ncol, vec3(0.030, 0.036, 0.110), smoothstep(0.08, 0.28, up));
  ncol = mix(ncol, vec3(0.008, 0.014, 0.052), smoothstep(0.24, 0.70, up));
  col = mix(col, ncol, night);

  // 落山方位（太阳所在的水平方位）地平线上的暖橙晚霞（只在夜间）
  vec2 hVec = d.xz + vec2(0.00001, 0.0);
  vec2 hSun = sunDir.xz + vec2(0.00001, 0.0);
  float az = max(dot(normalize(hVec), normalize(hSun)), 0.0);
  float dusk = az * az * az * exp(-up * 11.0) * smoothstep(-0.03, 0.03, d.y) * night;
  col += vec3(0.62, 0.22, 0.08) * dusk;

  // 星星：在高处按格子稀疏撒小亮点，缓慢闪烁（地平线附近与晚霞里淡出；只在夜间）
  if (d.y > 0.02) {
    vec2 sp = d.xz / (d.y + 0.42) * 52.0;
    vec2 cell = floor(sp);
    vec2 fo = fract(sp) - 0.5;
    float h = hash12(cell);
    float h2 = hash12(cell + vec2(7.3, 3.1));
    vec2 off = (vec2(hash12(cell + vec2(1.9, 5.2)), hash12(cell + vec2(4.7, 8.1))) - 0.5) * 0.52;
    vec2 dv = fo - off;
    float rstar = mix(0.045, 0.10, h2);
    float core = exp(-dot(dv, dv) / (rstar * rstar));
    float tw = 0.62 + 0.38 * sin(time * (1.1 + h2 * 2.4) + h * 31.0);
    float vis = step(0.70, h) * smoothstep(0.03, 0.20, d.y);
    col += vec3(0.72, 0.84, 1.0) * core * tw * vis * (0.45 + 0.55 * h2)
        * (1.0 - 0.55 * dusk) * night;
  }

  // 云层：白天与夜间同一套形状（薄云丝缕 + 大朵积云），只换颜色
  // （cloudField 在 d.y <= 0.01 时返回全 0，下面的混合就都不起作用）
  vec4 cf = cloudField(d, time);
  col = mix(col, mix(vec3(0.93, 0.97, 1.0), vec3(0.15, 0.17, 0.27), night),
      cf.x * mix(0.22, 0.20, night));
  // 大朵积云：白天朝光面乳白、背光面蓝灰；夜间背光暗蓝灰、朝月一面银蓝
  vec3 ccol = mix(
      mix(vec3(0.58, 0.72, 0.93), vec3(1.0, 0.98, 0.95), cf.z),
      mix(vec3(0.026, 0.036, 0.082), vec3(0.30, 0.39, 0.62), cf.z),
      night);
  // 太阳（夜间是月亮）附近给云镶一圈亮边：白天暖白、夜间冷白
  ccol = mix(ccol, mix(vec3(1.0, 0.95, 0.86), vec3(0.58, 0.70, 0.98), night),
      smoothstep(0.25, 0.85, s) * mix(0.30, 0.35, night));
  // 云底贴地平线压暗一点，更有体积感
  ccol *= mix(0.92, 0.90, night)
      + mix(0.08, 0.10, night) * smoothstep(0.04, 0.18, d.y);
  // 夜间低空的云边染一点晚霞的暖橙
  ccol += vec3(0.28, 0.10, 0.04) * dusk * (1.0 - smoothstep(0.10, 0.30, up));
  col = mix(col, ccol, cf.y * mix(0.94, 0.90, night));

  // 太阳（夜间是月亮）：大片暖白光晕 + 收紧的日轮（夜间是月光 + 小月轮）
  float s2 = s * s;
  float s4 = s2 * s2;
  float s8 = s4 * s4;
  float s16 = s8 * s8;
  float s32 = s16 * s16;
  float s64 = s32 * s32;
  float s128 = s64 * s64;
  float s256 = s128 * s128;
  col += mix(vec3(1.0, 0.94, 0.80), vec3(0.42, 0.55, 0.92), night)
      * (s4 * mix(0.020, 0.010, night) + s16 * mix(0.055, 0.026, night)
          + s64 * mix(0.16, 0.060, night));
  col += mix(vec3(1.0, 0.99, 0.95), vec3(0.72, 0.84, 1.0), night)
      * (s128 * mix(0.30, 0.12, night) + s256 * mix(0.70, 0.24, night));
  col = mix(col, vec3(0.95, 0.97, 1.0),
      (1.0 - smoothstep(0.032, 0.040, length(d - sunDir))) * 0.85 * night);
  return col;
}

// 水面坡度（波面高度对世界 x / z 的梯度）：世界平面坐标 xz 处的波面高度梯度
// - 一组方向、波长、速度都不同的波相加（长涌浪 → 短细纹）：x 是沿世界 x 的坡度，y 是沿世界 z 的坡度
// - foot 是这个像素在水面上跨过的世界长度：比它短得多的波按 (foot * k)² 淡出，远处不闪成噪点
vec2 waterSlope(vec2 xz, float time, float foot) {
  // 缓慢变形的采样坐标：让波峰不是笔直的平行线
  vec2 w = xz + 0.22 * vec2(
      sin(xz.y * 1.35 + time * 0.31),
      sin(xz.x * 1.15 - time * 0.27 + 1.3));
  vec2 g = vec2(0.0);

  // 两条长涌浪（主方向大致朝远处，波峰横着）
  float k1 = 5.4;
  float d1 = foot * k1 * 0.6;
  g += vec2(0.10, 0.995) * (0.070 * cos((0.10 * w.x + 0.995 * w.y) * k1 - time * 1.55) / (1.0 + d1 * d1));
  float k2 = 8.1;
  float d2 = foot * k2 * 0.6;
  g += vec2(-0.36, 0.933) * (0.048 * cos((-0.36 * w.x + 0.933 * w.y) * k2 - time * 2.05 + 1.7) / (1.0 + d2 * d2));

  // 细纹的强弱缓慢起伏（有的地方密、有的地方疏）
  float gust = 0.55 + 0.45 * sin(w.x * 2.3 + w.y * 1.7 + time * 0.42);

  // 六条中短波（斜向交叉，方向 / 波长 / 速度互不成倍数）
  float k3 = 13.5;
  float d3 = foot * k3 * 0.6;
  g += vec2(0.62, 0.785) * (0.034 * gust * cos((0.62 * w.x + 0.785 * w.y) * k3 - time * 2.75 + 3.1) / (1.0 + d3 * d3));
  float k4 = 20.0;
  float d4 = foot * k4 * 0.6;
  g += vec2(-0.70, 0.714) * (0.028 * gust * cos((-0.70 * w.x + 0.714 * w.y) * k4 - time * 3.30 + 5.2) / (1.0 + d4 * d4));
  float k5 = 32.0;
  float d5 = foot * k5 * 0.6;
  g += vec2(0.22, 0.975) * (0.022 * gust * cos((0.22 * w.x + 0.975 * w.y) * k5 - time * 4.10 + 0.7) / (1.0 + d5 * d5));
  float k6 = 48.0;
  float d6 = foot * k6 * 0.6;
  g += vec2(-0.52, 0.854) * (0.016 * gust * cos((-0.52 * w.x + 0.854 * w.y) * k6 - time * 5.00 + 2.9) / (1.0 + d6 * d6));
  float k7 = 68.0;
  float d7 = foot * k7 * 0.6;
  g += vec2(0.88, 0.475) * (0.011 * gust * cos((0.88 * w.x + 0.475 * w.y) * k7 - time * 5.80 + 4.4) / (1.0 + d7 * d7));
  float k8 = 92.0;
  float d8 = foot * k8 * 0.6;
  g += vec2(-0.18, 0.984) * (0.008 * gust * cos((-0.18 * w.x + 0.984 * w.y) * k8 - time * 6.60 + 1.1) / (1.0 + d8 * d8));

  return g;
}

float sdRoundRect2(vec2 p, vec2 b, float r) {
  vec2 q = abs(p) - b + r;
  return min(max(q.x, q.y), 0.0) + length(max(q, vec2(0.0))) - r;
}

// 封面内容（面板或水面倒影）：la 是面板局部坐标（±1 = 面板半边长的 kPanelFit 内）
// - blur > 0 时按水面的细微模糊多点采样（倒影用），blur = 0 是清晰的封面屏
vec3 coverLook(vec2 la, float blur, float coverOn, float time) {
  vec2 uv = clamp(vec2(la.x, -la.y) / (2.0 * kPanelFit) + 0.5, 0.0, 1.0);
  vec3 img;
  if (coverOn > 0.5) {
    if (blur > 0.0001) {
      // 倒影：中心 + 上下左右 4 点软化（水面倒影比实像模糊，横向拉丝更明显）
      vec3 c0 = texture(uCover, uv).rgb;
      vec3 cx1 = texture(uCover, clamp(uv + vec2(blur, 0.0), 0.0, 1.0)).rgb;
      vec3 cx2 = texture(uCover, clamp(uv - vec2(blur, 0.0), 0.0, 1.0)).rgb;
      vec3 cy1 = texture(uCover, clamp(uv + vec2(0.0, blur * 1.2), 0.0, 1.0)).rgb;
      vec3 cy2 = texture(uCover, clamp(uv - vec2(0.0, blur * 1.2), 0.0, 1.0)).rgb;
      img = (c0 * 2.0 + cx1 + cx2 + cy1 + cy2) / 6.0;
    } else {
      // 封面屏：轻微的横向色散（边缘处更明显，圆角边显得通透）
      float edgeQ = max(abs(la.x), abs(la.y));
      float split = 0.0005 + 0.0035 * smoothstep(0.62, 0.94, edgeQ);
      vec3 c0 = texture(uCover, uv).rgb;
      float cR = texture(uCover, vec2(uv.x + split, uv.y)).r;
      float cB = texture(uCover, vec2(uv.x - split, uv.y)).b;
      img = vec3(cR, c0.g, cB);
    }
    img *= 1.04;
    // 轻微的滚动亮带
    float sweep = smoothstep(0.10, 0.0,
        abs(fract(la.y * 0.5 + 0.5 - time * 0.075) - 0.5));
    img *= 1.0 + 0.06 * sweep;
  } else {
    float g = clamp(uv.y * 0.82 + (uv.x - 0.5) * 0.18, 0.0, 1.0);
    img = mix(render_info.uBg2.rgb * 0.42, render_info.uBg.rgb * 0.80, g);
    img += vec3(0.025) * sin((uv.x + uv.y) * 28.0 + time * 0.7);
  }
  // 从左上方照下来的光：左上亮、右下暗
  float wash = smoothstep(-0.25, 1.35, -la.x * 0.65 + la.y * 0.75);
  img *= 0.72 + 0.56 * wash;
  return img;
}

// 封面屏的画面：封面图 + 阳光照在顶边 / 左边的亮芯与暖光 + 内沿压暗（夜间换成较弱的冷白月光）
// - la 是面板局部坐标（±1 = 面板半边长的 kPanelFit 内）
// - d 是圆角边框的有符号距离（与 sdRoundRect2(la, …) 同值，负 = 在框内）
vec3 panelShade(vec2 la, float d, float coverOn, float time) {
  float night = render_info.uEnv.x > 0.5 ? 1.0 : 0.0;
  float rimK = mix(1.0, 0.55, night);
  vec3 img = coverLook(la, 0.0, coverOn, time);
  // 阳光直射顶边与左边的发光：亮芯 + 往内晕开的暖光
  float et = smoothstep(0.885, 0.945, la.y);
  float el = smoothstep(0.885, 0.945, -la.x);
  float et2 = et * et;
  float el2 = el * el;
  img += mix(vec3(1.0, 0.96, 0.84), vec3(0.60, 0.76, 1.0), night) * (et2 * 1.05 + el2 * 0.85) * rimK;
  img += mix(vec3(1.0, 0.99, 1.0), vec3(0.80, 0.90, 1.0), night) * (et2 * el2 * 0.45) * rimK;
  img += mix(vec3(1.0, 0.90, 0.70), vec3(0.40, 0.56, 0.95), night) * (
      smoothstep(0.62, 0.96, la.y) * 0.20
      + smoothstep(0.62, 0.96, -la.x) * 0.16) * rimK;
  // 内沿压暗一点，让圆角边看得清
  img *= mix(0.88, 1.0, smoothstep(0.0, 0.05, -d));
  return img;
}

// 封面屏外侧的光晕（只在顶边与左边发光；d 同上；夜间换成较弱的冷白月光）
vec3 panelHalo(vec2 la, float d) {
  float night = render_info.uEnv.x > 0.5 ? 1.0 : 0.0;
  float top = smoothstep(0.72, 0.95, la.y);
  float left = smoothstep(0.72, 0.95, -la.x);
  return mix(vec3(1.0, 0.92, 0.74), vec3(0.48, 0.66, 1.0), night)
      * smoothstep(0.0, 0.04, d) * exp(-d * 18.0)
      * (top * 0.34 + left * 0.28) * mix(1.0, 0.60, night);
}

// 射线是否穿过一个轴对齐盒子（slab 法；零分量先换成很小的正 / 负数避免除零）
bool rayBoxHit(vec3 origin, vec3 dir, vec3 boxMin, vec3 boxMax) {
  vec3 ds = vec3(
      abs(dir.x) < 0.0001 ? (dir.x >= 0.0 ? 0.0001 : -0.0001) : dir.x,
      abs(dir.y) < 0.0001 ? (dir.y >= 0.0 ? 0.0001 : -0.0001) : dir.y,
      abs(dir.z) < 0.0001 ? (dir.z >= 0.0 ? 0.0001 : -0.0001) : dir.z);
  vec3 inv = vec3(1.0) / ds;
  vec3 t0 = (boxMin - origin) * inv;
  vec3 t1 = (boxMax - origin) * inv;
  vec3 tmn = min(t0, t1);
  vec3 tmx = max(t0, t1);
  float tEnter = max(max(tmn.x, tmn.y), tmn.z);
  float tExit = min(min(tmx.x, tmx.y), tmx.z);
  return tExit > 0.0 && tEnter < tExit;
}

// 一条从太阳射出的丁达尔光柱：q 是离光柱中心的垂直距离，a 是沿光柱方向的距离
// 光在空气里散射：中间亮、两边自然淡出（高斯截面），离开太阳后慢慢变宽变淡，
// 亮度沿光柱不均匀起伏（尘埃 / 水汽），像自然光穿过树叶缝隙
float sunShaft(float a, float q, float w, float time, float seed) {
  // 光柱中心随距离轻微摆动（像风吹动树叶，光路跟着晃）
  float sway = w * 0.75 * sin(a * 1.15 + seed * 4.1 + time * 0.13)
      + w * 0.30 * sin(a * 2.7 - time * 0.19 + seed * 7.3);
  float ww = w * (1.0 + 0.45 * max(a, 0.0));
  float x = (q - sway) / ww;
  // 亮芯 + 周围一圈软散射（空气里的光不是均匀的一条）
  float body = exp(-x * x * 3.2) * 0.72 + exp(-x * x * 0.85) * 0.28;
  float near = smoothstep(0.0, 0.18, a);
  float fade = 1.0 / (1.0 + a * a * 0.20);
  float dust = 0.66 + 0.34 * sin(a * 1.55 + seed * 5.0)
      * sin(a * 0.55 + seed * 2.1 + time * 0.10);
  // 树叶缝隙挡出的明暗断口
  float leaf = 0.82 + 0.18 * sin(a * 3.4 + seed * 9.0 + sin(a * 1.1) * 1.4);
  float shimmer = 0.90 + 0.10 * sin(time * 0.31 + seed * 5.0);
  return body * near * fade * dust * leaf * shimmer;
}

// 螺旋流星在时刻 tt 的世界坐标：沿 x 轴在封面右侧来回 —— 时而快时而慢地靠近封面，
// 再向右回退远离封面（始终在封面右边，不跑到左边也不出屏）
//   period 来回一趟的秒数；phase 相位（决定在队伍里靠前还是靠后）
//   prog = 0.5 - 0.5 cos(g)，g = a + 0.55 sin a + 0.25 sin 2a：
//   a 从 0 到 π 靠近封面（prog 0 → 1），从 π 到 2π 向右退回（prog 1 → 0）；
//   g 的导数在 0.43 ~ 2.05 之间起伏，所以靠近与退回都是时快时慢的
vec3 helixPos(float tt, float period, float phase, float x0, float x1,
              float yBase, float zBase, float slopeY, float slopeZ,
              float radius, float flattenZ, float spin, float spinPhase) {
  float u = tt / period + phase;
  float a = kTau * u;
  float sa = sin(a);
  float ca = cos(a);
  float g = a + 0.55 * sa + 0.25 * (2.0 * sa * ca);
  float prog = 0.5 - 0.5 * cos(g);
  float th = spin * tt + spinPhase;
  float x = mix(x0, x1, prog);
  float y = yBase + slopeY * (prog - 0.5)
      + 0.050 * sin(tt * 0.43 + phase * 9.0) + radius * sin(th);
  float z = zBase + slopeZ * (prog - 0.5)
      + 0.040 * sin(tt * 0.35 + phase * 7.0 + 1.7) + radius * flattenZ * cos(th);
  return vec3(x, y, z);
}

// 一个螺旋流星的画面贡献：亮头 + 沿过去 7 个时刻的位置连成的弯曲拖尾
//   width 是头部在世界坐标里的半径；tint 是拖尾颜色
vec3 helixMeteor(vec2 p, vec3 ro, vec3 right, vec3 up, vec3 fwd, float time,
                 float period, float phase, float x0, float x1,
                 float yBase, float zBase, float slopeY, float slopeZ,
                 float radius, float flattenZ, float spin, float spinPhase,
                 float width, vec3 tint) {
  vec3 acc = vec3(0.0);

  // 头部位置与屏幕投影
  vec3 hw = helixPos(time, period, phase, x0, x1, yBase, zBase,
      slopeY, slopeZ, radius, flattenZ, spin, spinPhase);
  vec3 hr = hw - ro;
  float hdep = dot(hr, fwd);
  if (hdep < 0.26) {
    return acc;
  }
  float hdist = length(hr);
  // 离相机太近时淡出（转到侧面时相机可能穿过流星活动区，避免拖尾抽满屏幕）
  float hnear = smoothstep(0.55, 1.15, hdist);
  if (hnear <= 0.001) {
    return acc;
  }
  vec2 prev = kFocal * vec2(dot(hr, right), dot(hr, up)) / hdep;
  float prevPx = kFocal / hdep;
  float spanX = abs(x1 - x0);
  // 尾端每个采样点往左多跨多少世界单位（拉成一条朝右的流星尾）
  float tailStep = spanX * 0.034;

  // 头部的亮斑
  float hd = length(p - prev);
  float hw0 = max(width * prevPx, 0.0008);
  float hn = hd / (hw0 * 1.15);
  float hcore = exp(-hn * hn);
  float hhalo = exp(-hd / (hw0 * 4.5)) * 0.16;
  acc += (tint * (hcore * 0.88 + hhalo)
      + vec3(1.0, 0.98, 0.94) * hcore * 0.28) * hnear;

  // 尾巴：位置始终拖在头部右侧（朝向固定向左，头部漂到左边 / 退回右边时尾巴都向右），
  // y / z 按过去时刻的螺旋角取，连起来是一条弯曲的螺旋尾
  const float kStep = 0.070;
  float trailLimit = 10.0 + loopSlack();
  for (int i = 1; i <= 10; i++) {
    if (float(i) > trailLimit) {
      break;
    }
    float tt = time - kStep * float(i);
    float theta = spin * tt + spinPhase;
    float sx = hw.x + tailStep * float(i);
    float frac = clamp((x0 - sx) / spanX, -0.25, 1.0);
    vec3 w = vec3(
        sx,
        yBase + slopeY * (frac - 0.5)
            + 0.050 * sin(tt * 0.43 + phase * 9.0) + radius * sin(theta),
        zBase + slopeZ * (frac - 0.5)
            + 0.040 * sin(tt * 0.35 + phase * 7.0 + 1.7)
            + radius * flattenZ * cos(theta));
    vec3 r2 = w - ro;
    float dep = dot(r2, fwd);
    if (dep < 0.24) {
      break;
    }
    float dist = length(r2);
    float nearF = smoothstep(0.55, 1.15, dist);
    if (nearF <= 0.001) {
      break;
    }
    vec2 cur = kFocal * vec2(dot(r2, right), dot(r2, up)) / dep;
    float curPx = kFocal / dep;
    vec2 ab = cur - prev;
    float ab2 = dot(ab, ab);
    float s = 0.0;
    float d;
    if (ab2 > 0.0000001) {
      s = clamp(dot(p - prev, ab) / ab2, 0.0, 1.0);
      d = length(p - (prev + ab * s));
    } else {
      d = length(p - prev);
    }
    float along = (float(i) - 1.0 + s) / 11.0;
    float taper = pow(1.0 - along, 1.35);
    float segW = max(width * mix(prevPx, curPx, s) * mix(0.58, 1.0, taper), 0.0008);
    float q = d / segW;
    float core = exp(-q * q);
    float halo = exp(-q * q * 0.12) * 0.18;
    acc += (tint * (core * 0.70 + halo)
        + vec3(1.0, 0.98, 0.94) * core * core * 0.22) * (taper * nearF);
    prev = cur;
    prevPx = curPx;
  }
  return acc;
}

// 新海诚式的白天天空背景：底 = skyColorD（渐变 + 积云 + 日轮），
// 再叠画面上的镜头效果：十字星芒、横向拉丝、暖白丁达尔光柱、沿日心连线的镜头光斑与日晕
// 天空分支直接拿它当底色；水面在靠近地平线处也混到它，水面和天空在交界处颜色连续。
// `base` 是主调调用方先用 skyColorD 算好的天空色（渐变 + 积云 + 日轮），这里不再重复算一遍
vec3 skyBackdrop(vec2 p, float aspect, vec3 right, vec3 up, vec3 fwd, float time, vec3 base) {
  float night = render_info.uEnv.x > 0.5 ? 1.0 : 0.0;
  vec3 bg = base;
  // 画面中部的空气感柔光（白天淡青白，夜间弱一点）
  vec2 gc = vec2(p.x * 0.5 - 0.14 * aspect, -p.y * 0.5);
  float coreGlow = exp(-dot(gc, gc) * 2.2);
  bg += vec3(0.020, 0.036, 0.052) * coreGlow * mix(1.0, 0.30, night);

  // 太阳（夜里是月亮）方向的星芒 + 斜向光柱 + 镜头光斑（世界方向的逆光，转视角时跟着走）
  vec3 sunCol = mix(vec3(1.0, 0.93, 0.80), vec3(0.58, 0.74, 1.0), night);
  float cs = dot(kSunDir, fwd);
  if (cs > 0.03) {
    vec2 sunP = kFocal * vec2(dot(kSunDir, right), dot(kSunDir, up)) / cs;
    vec2 ds = p - sunP;
    float streakH = exp(-abs(ds.y) * 80.0) * exp(-abs(ds.x) * 1.25);
    float streakV = exp(-abs(ds.x) * 100.0) * exp(-abs(ds.y) * 2.2);
    // 七条丁达尔光柱：方向 / 宽度 / 相位 / 权重各不同，用循环逐条叠加
    // （写七遍调用会被翻译成七份 sunShaft；循环 + 运行期上界只留一份）
    float shafts = 0.0;
    float shaftLimit = 7.0 + loopSlack();
    for (int i = 0; i < 7; i++) {
      if (float(i) > shaftLimit) {
        break;
      }
      vec2 dir;
      float sw;
      float seed;
      float amp;
      if (i == 0) {
        dir = vec2(0.8207, -0.5714); sw = 0.018; seed = 0.3; amp = 0.52;
      } else if (i == 1) {
        dir = vec2(0.9474, -0.3200); sw = 0.050; seed = 1.1; amp = 0.30;
      } else if (i == 2) {
        dir = vec2(0.6626, -0.7490); sw = 0.015; seed = 2.4; amp = 0.46;
      } else if (i == 3) {
        dir = vec2(0.8990, -0.4380); sw = 0.105; seed = 3.3; amp = 0.15;
      } else if (i == 4) {
        dir = vec2(0.5450, -0.8385); sw = 0.012; seed = 4.6; amp = 0.40;
      } else if (i == 5) {
        dir = vec2(0.7600, -0.6500); sw = 0.036; seed = 5.5; amp = 0.34;
      } else {
        dir = vec2(0.7900, -0.6130); sw = 0.024; seed = 6.8; amp = 0.42;
      }
      shafts += sunShaft(dot(ds, dir), dot(ds, vec2(-dir.y, dir.x)), sw, time, seed) * amp;
    }
    float star = streakH * 0.18 + streakV * 0.06;
    float sunVis = clamp(cs * 2.0, 0.0, 1.0);
    // 太阳在窄屏里落到画面外很远时把光柱调淡，避免变成悬在画面上的几条宽光带
    float sunNear = 1.0 - smoothstep(0.85, 1.9, abs(sunP.x) / max(aspect, 0.001));
    bg += sunCol * (star * 0.14 + shafts * 0.11) * sunVis
        * mix(0.40, 1.0, sunNear) * mix(1.0, 0.32, night);

    // 镜头光斑：沿日心连线排几枚柔和的淡青 / 淡白光斑，围着太阳一圈淡彩日晕
    float fdist = length(sunP);
    if (fdist > 0.05) {
      vec2 ax = sunP / fdist;
      vec2 q1 = (p - ax * fdist * 0.55) / 0.11;
      vec2 q2 = (p - ax * fdist * 0.95) / 0.055;
      vec2 q3 = (p - ax * fdist * 1.55) / 0.16;
      vec2 q4 = (p + ax * fdist * 0.28) / 0.09;
      float g1 = exp(-dot(q1, q1));
      float g2 = exp(-dot(q2, q2));
      float g3 = exp(-dot(q3, q3));
      float g4 = exp(-dot(q4, q4));
      float ghost = sunVis * sunNear * mix(1.0, 0.40, night);
      bg += vec3(0.72, 0.90, 1.0) * (g1 * 0.05 + g2 * 0.04 + g4 * 0.035) * ghost;
      bg += mix(vec3(1.0, 0.92, 0.78), vec3(0.72, 0.84, 1.0), night) * g3 * 0.03 * ghost;
      float rr = length(ds);
      float rd0 = (rr - 0.62) / 0.045;
      float halo = exp(-rd0 * rd0) * sunVis;
      vec3 haloCol = vec3(0.72, 0.86, 1.0)
          + vec3(0.16) * vec3(cos(rr * 9.0), cos(rr * 9.0 + 2.1), cos(rr * 9.0 + 4.2));
      bg += haloCol * halo * 0.05 * mix(1.0, 0.45, night);
    }
  }
  return bg;
}

// 六个螺旋流星在给定相机下的画面贡献（只在宽屏评估：竖屏不画流星）
// - 直接绘制用主相机的 p / ro / right / up / fwd；
// - 水面倒影把 ro 换成水面命中点、fwd 换成反射方向、p = (0, 0)，
//   得到的就是沿这条反射射线看到的流星（同一条世界坐标轨迹）
vec3 meteorsRender(vec2 p, vec3 ro, vec3 right, vec3 up, vec3 fwd, float time, float narrow) {
  vec3 meteor = vec3(0.0);
  float mx0 = mix(1.10, 0.26, narrow);
  float mx1 = mix(0.22, -0.08, narrow);
  // 六颗流星逐颗叠加：参数各不相同，用循环 + 运行期上界只译出一份 helixMeteor
  float meteorLimit = 6.0 + loopSlack();
  for (int k = 0; k < 6; k++) {
    if (float(k) > meteorLimit) {
      break;
    }
    float period;
    float phase;
    float yBase;
    float zBase;
    float slopeY;
    float slopeZ;
    float radius;
    float flattenZ;
    float spin;
    float spinPhase;
    float width;
    vec3 tint;
    if (k < 3) {
      // 三股螺旋：绕同一根前进轴转 120°，相位略错开，靠近 / 退回时互相追赶
      period = 7.2;
      yBase = 0.08; zBase = 0.06; slopeY = 0.10; slopeZ = -0.04;
      radius = 0.120; flattenZ = 0.64; spin = 1.5;
      phase = k == 0 ? 0.000 : (k == 1 ? 0.100 : 0.220);
      spinPhase = float(k) * 2.0944;
      width = k == 0 ? 0.0150 : (k == 1 ? 0.0130 : 0.0140);
      tint = k == 0
          ? vec3(1.0, 0.90, 0.72)
          : (k == 1 ? vec3(0.78, 0.92, 1.0) : vec3(1.0, 0.85, 0.64));
    } else if (k < 5) {
      // 双股螺旋（反向旋转）
      period = 5.6;
      yBase = -0.20; zBase = 0.24; slopeY = 0.07; slopeZ = 0.03;
      radius = 0.095; flattenZ = 0.56; spin = -1.7;
      phase = k == 3 ? 0.000 : 0.045;
      spinPhase = k == 3 ? 0.0 : 3.1416;
      width = k == 3 ? 0.0135 : 0.0145;
      tint = k == 3 ? vec3(0.78, 0.92, 1.0) : vec3(1.0, 0.90, 0.72);
    } else {
      // 单独的一颗长流星，位置偏上，螺旋半径更大
      period = 8.4; phase = 0.55;
      yBase = 0.30; zBase = 0.08; slopeY = -0.08; slopeZ = 0.02;
      radius = 0.100; flattenZ = 0.70; spin = 1.2; spinPhase = 1.0;
      width = 0.0150;
      tint = vec3(1.0, 0.92, 0.76);
    }
    meteor += helixMeteor(p, ro, right, up, fwd, time,
        period, phase, mx0, mx1, yBase, zBase, slopeY, slopeZ,
        radius, flattenZ, spin, spinPhase, width, tint);
  }
  return meteor;
}

void main() {
  vec2 res = max(render_info.uParams.xy, vec2(1.0));
  vec2 suv = gl_FragCoord.xy / res;
  float time = render_info.uParams.z * render_info.uParams.w;
  float night = render_info.uEnv.x > 0.5 ? 1.0 : 0.0;
  float coverOn = render_info.uCoverInfo.w > 0.5 ? 1.0 : 0.0;

  float aspect = res.x / res.y;
  float narrow = 1.0 - smoothstep(0.85, 1.25, aspect);
  float panelHalf = kPanelHalf * mix(1.0, kPanelNarrowScale, narrow);

  // 1) 相机：绕场景转的球面轨道（向右拖 = 相机往左绕：yaw 减小）
  float yaw = radians(20.0) - render_info.uDrag.x * radians(120.0);
  float vy = render_info.uDrag.y * 5.0;
  float pitch = radians(18.0) * (vy / (1.0 + abs(vy)));
  float elev = radians(10.0) + pitch;
  // 相机目标与取景：竖屏时目标下移（封面屏落到画面上方）、镜头拉近（面板约占画面宽 70%）
  float wantWidth = mix(2.95, 1.42, narrow);
  float fitAspect = max(aspect, 0.45);
  float distWidth = kFocal * wantWidth / (2.0 * fitAspect * 0.94);
  float distHeight = kFocal * 1.34 / (2.0 * 0.78);
  float dist = max(distWidth, distHeight);
  // 封面屏的水平位置：竖屏在画面正中（50%），宽屏在左半屏正中（25%）。
  // 面板平面和画面平行，在画面里只随相机目标 x 平移：按“面板中心投影 x 落在 centerX”反解目标 x。
  // 反解只用默认视角（yaw 20°、elev 10°），拖动时目标不动。
  float defYaw = radians(20.0);
  float defElev = radians(10.0);
  float defCe = cos(defElev);
  float panelCY = kFloorY + 0.035 + 0.95 * panelHalf;
  float targetY = mix(-0.06, -0.36, narrow);
  float centerX = mix(0.25, 0.5, narrow);
  float uWant = aspect * (2.0 * centerX - 1.0);
  float camShift = (uWant * (dist - (panelCY - targetY) * sin(defElev)
      - kPanelBase.z * cos(defYaw) * defCe)
      + kFocal * kPanelBase.z * sin(defYaw) * defCe)
      / (kFocal * cos(defYaw) + uWant * sin(defYaw) * defCe);
  vec3 target = vec3(kPanelBase.x - camShift, targetY, 0.0);
  float ce = cos(elev);
  vec3 camPos = target + dist * vec3(sin(yaw) * ce, sin(elev), cos(yaw) * ce);
  vec3 fwd = normalize(target - camPos);
  vec3 right = normalize(cross(fwd, vec3(0.0, 1.0, 0.0)));
  vec3 up = cross(right, fwd);
  vec3 ro = camPos;

  // 2) 悬浮封面屏：上下与远近轻轻飘动（横向不飘，保持画面里水平居中），朝向固定
  // 下沿离水面固定一小段（竖屏面板与宽屏同样大小）
  vec3 panelBase = vec3(kPanelBase.x, panelCY, kPanelBase.z);
  vec3 panelC = panelBase + vec3(
      0.0,
      0.032 * sin(time * 0.29 + 1.2),
      0.020 * sin(time * 0.23 + 0.5));
  // 封面屏不偏转：法线用默认视角相机的朝向轴（yaw 20°、elev 10°），面板平面与默认画面平行，
  // 投影是正对镜头的矩形。不能指向「相机到面板中心」的连线：面板不在画面正中时，
  // 那样算出来的平面会跟着偏移角歪向一侧（宽屏偏右约 20°）
  vec3 panelN = normalize(vec3(
      sin(defYaw) * defCe, sin(defElev), cos(defYaw) * defCe));
  vec3 panelU = normalize(cross(vec3(0.0, 1.0, 0.0), panelN));
  vec3 panelV = cross(panelN, panelU);

  // 水面：水平面 y = kFloorY（与竖着的封面屏垂直）；水面像素的反射在下面按光线追迹算
  vec2 p = (gl_FragCoord.xy * 2.0 - res) / res.y;
  p.y = -p.y;
  vec3 rd = normalize(fwd * kFocal + right * p.x + up * p.y);

  // 先粗算一次封面屏平面的命中，用来和水面比深度（面板在水面上方）
  float dnTmp = dot(rd, panelN);
  float panelT0 = -1.0;
  vec2 laTmp = vec2(0.0);
  float shapeTmp = 1.0;
  if (abs(dnTmp) > 0.0002) {
    float tTmp = dot(panelC - ro, panelN) / dnTmp;
    if (tTmp > 0.0001) {
      panelT0 = tTmp;
      vec3 qTmp = ro + rd * tTmp - panelC;
      float flipTmp = dnTmp > 0.0 ? -1.0 : 1.0;
      laTmp = vec2(dot(qTmp, panelU) * flipTmp, dot(qTmp, panelV)) / panelHalf;
      shapeTmp = sdRoundRect2(laTmp, vec2(kPanelFit, kPanelFit), 0.075);
    }
  }
  float floorT = -1.0;
  if (rd.y < -0.0001) {
    float tF = (kFloorY - ro.y) / rd.y;
    if (tF > 0.0001) {
      floorT = tF;
    }
  }
  bool onFloor = false;
  if (floorT > 0.0) {
    // 平面上不透明的只有封面屏本体；
    // 封面屏只挡住“整块被覆盖”的像素，圆角边（sd 在 -0.012..0）留在水面分支里
    // 按覆盖率混合——否则面板四周会被划出一圈用天空色画的水面（看起来是一圈黑边）
    bool drawn = panelT0 > 0.0 && shapeTmp < -0.012;
    onFloor = !(drawn && panelT0 < floorT);
  }
  // 水面像素的反射在下一节按光线追迹算，这里不再把倒影铺到屏幕上

  // 3) 封面屏的局部坐标与画面：直接用上面粗算的 panelT0 / laTmp / shapeTmp
  //    （封面屏在这个平面上；水面上的倒影在下面按反射求交）
  // 5) 背景 / 水面
  //
  // 水面命中点上的反射射线（只有 onFloor 的像素用得到）先算出来：
  // 下面的天空与流星都按「用几次」循环取用 —— 同一段代码只译一份，
  // 驱动编译着色器的时间跟翻译出来的代码量成正比（见插件包 docs/plugin-shader-bundle.md）。
  vec3 fP = ro + rd * max(floorT, 0.00001);
  vec3 rdRef = vec3(0.0, 1.0, 0.0);
  float fres = 0.0;
  float foot = 0.0;
  if (onFloor) {
    // 这个像素在水面上跨过的世界长度：越远、越贴近水平面越大
    float pixelAngle = 2.0 / (res.y * kFocal);
    foot = floorT * pixelAngle / max(-rd.y, 0.035);
    // 水面法线：一组波的坡度叠起来（x 沿世界 x，y 沿世界 z）
    vec2 slope = waterSlope(fP.xz, time, foot);
    vec3 waterN = normalize(vec3(-slope.x, 1.0, -slope.y));
    // 反射射线（向上；贴水平面时压一点，避免反射进水下）
    rdRef = reflect(rd, waterN);
    rdRef.y = max(rdRef.y, 0.015);
    rdRef = normalize(rdRef);
    // 菲涅耳：贴水面看（掠射）反射接近满，垂直往下看大多是深水色
    // （输出直接写进屏幕色域，指数与底反射率比物理值略大一点，暗处才看得出反射；
    //  指数取 1.7 让水面更通透，倒影里的封面颜色更清楚）
    float cosV = clamp(dot(-rd, waterN), 0.0, 1.0);
    float oneMinus = 1.0 - cosV;
    fres = 0.05 + 0.95 * pow(oneMinus, 1.7);
  }

  // 5.1) 两次天空：主视线（rd）与水面反射射线（rdRef）走同一份 skyColorD
  vec3 skyMain = vec3(0.0);
  vec3 reflSky = vec3(0.0);
  float skyCount = (onFloor ? 2.0 : 1.0) + loopSlack();
  for (int v = 0; v < 2; v++) {
    if (float(v) >= skyCount) {
      break;
    }
    vec3 skyOne = skyColorD(v == 0 ? rd : rdRef, time);
    if (v == 0) {
      skyMain = skyOne;
    } else {
      reflSky = skyOne;
    }
  }
  // 主视线再叠上画面上的镜头效果（十字星芒、丁达尔光柱、镜头光斑与日晕）
  skyMain = skyBackdrop(p, aspect, right, up, fwd, time, skyMain);

  // 5.2) 两次流星：主视线（空气里，直接叠在背景上）与水面反射射线（映进水里）
  // 只在宽屏画流星，射线进流星活动区才评估
  vec3 directMeteor = vec3(0.0);
  vec3 reflMeteor = vec3(0.0);
  if (narrow < 0.5) {
    float meteorCount = (onFloor ? 2.0 : 1.0) + loopSlack();
    for (int v = 0; v < 2; v++) {
      if (float(v) >= meteorCount) {
        break;
      }
      // v = 0 用主相机；v = 1 以水面命中点为视点、沿反射方向看（同一套世界坐标轨迹）
      vec3 mro = v == 0 ? ro : fP;
      vec3 mfwd = v == 0 ? fwd : rdRef;
      if (rayBoxHit(mro, mfwd, kMeteorBoxMin, kMeteorBoxMax)) {
        // 沿射线看的相机基：p = 0 处就是这条射线看到的流星
        vec3 mright = cross(mfwd, vec3(0.0, 1.0, 0.0));
        float mrlen = length(mright);
        mright = mrlen > 0.0001 ? mright / mrlen : vec3(1.0, 0.0, 0.0);
        vec3 mup = cross(mright, mfwd);
        vec3 mm = meteorsRender(v == 0 ? p : vec2(0.0), mro, mright, mup, mfwd,
            time, narrow);
        if (v == 0) {
          directMeteor = mm;
        } else {
          reflMeteor = mm;
        }
      }
    }
  }

  // 5.3) 背景 / 水面
  vec3 color = vec3(0.0);
  if (onFloor) {
    // 水面（光追反射）：从水面命中点出发，视线按波面法线反射，沿反射射线去求交场景
    // 反射到的环境：天空 + 映进水里的流星（封面屏的倒影在下面盖上去）
    vec3 refl = reflSky + reflMeteor;
    // 光线追到封面屏所在的平面：命中处就是倒影里的封面
    float dnR = dot(rdRef, panelN);
    float tR = -1.0;
    vec2 laR = vec2(0.0);
    float shapeR = 1.0;
    if (abs(dnR) > 0.0002) {
      float tHitR = dot(panelC - fP, panelN) / dnR;
      if (tHitR > 0.0001) {
        tR = tHitR;
        vec3 qR = fP + rdRef * tHitR - panelC;
        float flipR = dnR > 0.0 ? -1.0 : 1.0;
        laR = vec2(dot(qR, panelU) * flipR, dot(qR, panelV)) / panelHalf;
        shapeR = sdRoundRect2(laR, vec2(kPanelFit, kPanelFit), 0.075);
      }
    }
    // 封面图盖在流星上面（与直接绘制同样的前后顺序）
    if (tR > 0.0) {
      float maskR = 1.0 - smoothstep(-0.07, 0.03, shapeR);
      if (maskR > 0.001) {
        // 水面的细小晃动把倒影糊开一点：越远越软
        float blur = 0.010 + 0.012 * clamp(foot * 55.0, 0.0, 1.0);
        vec3 reflCover = coverLook(laR, blur, coverOn, time);
        // 倒影里也带上封面屏的亮边与内沿明暗（弱一点）：所有内容都映得出来
        float ert = smoothstep(0.885, 0.945, laR.y);
        float erl = smoothstep(0.885, 0.945, -laR.x);
        reflCover += mix(vec3(1.0, 0.96, 0.84), vec3(0.58, 0.74, 1.0), night)
            * (ert * ert * 0.55 + erl * erl * 0.45) * mix(1.0, 0.60, night);
        reflCover += mix(vec3(1.0, 0.99, 1.0), vec3(0.78, 0.88, 1.0), night)
            * (ert * erl * 0.20) * mix(1.0, 0.60, night);
        reflCover += mix(vec3(1.0, 0.90, 0.70), vec3(0.38, 0.54, 0.95), night) * (
            smoothstep(0.62, 0.96, laR.y) * 0.10
            + smoothstep(0.62, 0.96, -laR.x) * 0.08) * mix(1.0, 0.60, night);
        reflCover *= mix(0.94, 1.0, smoothstep(0.0, 0.05, -shapeR));
        refl = mix(refl, reflCover, maskR);
      }
    }
    // 新海诚式的通透海蓝：深处钴蓝、掠射偏青绿；夜间是暗夜海色
    vec3 deep = vec3(0.016, 0.140, 0.400)
        + render_info.uBg2.rgb * 0.020 + render_info.uBg.rgb * 0.010;
    deep += vec3(0.028, 0.155, 0.230) * smoothstep(0.0, 0.35, fres);
    vec3 deepN = vec3(0.004, 0.014, 0.052)
        + render_info.uBg2.rgb * 0.010 + render_info.uBg.rgb * 0.005;
    deepN += vec3(0.008, 0.028, 0.082) * smoothstep(0.0, 0.35, fres);
    deep = mix(deep, deepN, night);
    color = mix(deep, refl, fres);
    // 太阳（夜间是月亮）在波面上留下的高光（跟着反射方向闪，法线已按像素大小过滤过）
    float sunDot = max(dot(rdRef, kSunDir), 0.0);
    float sd2 = sunDot * sunDot;
    float sd4 = sd2 * sd2;
    float sd8 = sd4 * sd4;
    float sd16 = sd8 * sd8;
    float sd32 = sd16 * sd16;
    float sd64 = sd32 * sd32;
    float sd128 = sd64 * sd64;
    float sd256 = sd128 * sd128;
    color += mix(vec3(1.0, 0.95, 0.82), vec3(0.52, 0.76, 1.0), night)
        * (sd64 * 0.32 + sd128 * 0.55 + sd256 * 0.85)
        * (0.35 + 0.65 * fres) * mix(1.0, 0.40, night);
    // 水面上的细碎闪光（粼粼波光）：高频噪声阈值化，太阳方向的高光带附近更多
    float spA = valueNoise(fP.xz * 33.0 + vec2(time * 0.62, -time * 0.44));
    float spB = valueNoise(fP.xz * 71.0 + vec2(-time * 0.88, time * 0.72) + 4.3);
    float spC = valueNoise(fP.xz * 149.0 + vec2(time * 1.35, time * 1.05) + 9.7);
    if (night > 0.5) {
      // 蓝眼泪：成片的青蓝荧光斑块（横向拉长、沿波浪慢慢流动）+ 荧光核 + 细碎蓝白亮点（带柔边）
      float gn = valueNoise(fP.xz * vec2(3.4, 6.0) + vec2(time * 0.26, -time * 0.20) + 17.3);
      float gb = valueNoise(fP.xz * vec2(7.5, 12.0) + vec2(-time * 0.45, time * 0.36) + 5.9);
      float glowBlob = smoothstep(0.50, 0.78, gn * 0.62 + gb * 0.38);
      float glowCore = smoothstep(0.66, 0.90, gn * 0.42 + gb * 0.58);
      float dotMix = spA * 0.44 + spB * 0.32 + spC * 0.24;
      float spotSoft = smoothstep(0.62, 0.86, dotMix + 0.16 * glowBlob);
      float spot = smoothstep(0.74, 0.90, dotMix + 0.12 * glowBlob);
      color += vec3(0.05, 0.34, 0.95) * (glowBlob * 0.26 + glowCore * 0.30) * (0.45 + 0.55 * fres);
      color += vec3(0.10, 0.62, 1.0) * spotSoft * 0.22 * (0.40 + 0.60 * fres);
      color += vec3(0.48, 0.96, 1.0) * spot * (0.55 + 0.60 * fres) * (0.40 + 0.60 * glowBlob);
    } else {
      float sparkle = smoothstep(0.70, 0.90, spA * 0.50 + spB * 0.32 + spC * 0.18);
      float sunGlare = smoothstep(0.08, 0.72, sunDot);
      color += vec3(0.86, 0.96, 1.0) * sparkle * (0.35 + 0.85 * fres) * (0.22 + 0.78 * sunGlare);
    }
    // 地平线附近渐隐到同一方向的天空背景（与天空分支同一套背景，交界处不出亮暗接缝）
    float graze = smoothstep(0.0, 0.16, -rd.y);
    if (graze < 0.999) {
      color = mix(skyMain, color, graze);
    }
    // 空气里的流星在水面前方，直接看到的流星也补在水面上（与水面下的倒影分开）
    color += directMeteor;
  } else {
    // 5) 背景（天空） + 空气里的流星
    color = skyMain + directMeteor;
  }
  // 7) 封面屏叠在天空 / 水面前面：
  //    · 竖着的封面屏边缘清楚、窄过渡，圆角边按覆盖率混合；
  //    · 水面上方的像素只处理"视线先穿过封面屏平面"（panelT0 < floorT）的那些，
  //      面板挡住的水面走的是天空分支，面板四周不会被切出一圈暗边；
  //    · 最后补上屏外（顶边 / 左边）晕出的暖色光晕。
  //    两种情况写在一处：panelShade / panelHalo 只译出一份
  if (panelT0 > 0.0 && (!onFloor || panelT0 < floorT)) {
    float panelInside = 1.0 - smoothstep(-0.012, 0.0, shapeTmp);
    if (panelInside > 0.001) {
      color = mix(color, panelShade(laTmp, shapeTmp, coverOn, time), panelInside);
    }
    color += panelHalo(laTmp, shapeTmp);
  }

  // 10) 轻微提亮与蓝色倾向 + 夜间冷蓝倾向 + 柔和暗角 + 轻微颗粒（防暗部色带）
  color = pow(max(color, vec3(0.0)), vec3(mix(0.985, 1.0, night)));
  color *= mix(vec3(1.0, 1.01, 1.04), vec3(0.96, 0.98, 1.04), night);
  vec2 vq = (suv - 0.5) * vec2(res.x / res.y, 1.0);
  float vig = length(vq);
  color *= 1.0 - mix(0.10, 0.15, night) * smoothstep(0.35, 1.05, vig);
  color += (hash12(gl_FragCoord.xy + vec2(13.0, 7.0)) - 0.5) * (1.5 / 255.0);

  frag_color = vec4(clamp(color, 0.0, 1.0), 1.0);
}
