#version 460 core

// 播放页背景示例着色器：『流苏』（Diamond Dust 参考重做）
//
// 画面照 `temp.glsl` 的 Diamond Dust 场景：
// 深底上铺着流动的矿物颜料（颜色取自封面经主题映射后的 4 个绘制色、按色相轮转，
// 噪声导数把颜料揉出流纹、沙层横纹与一道冷色细线）；颜料上方悬浮两层微小镜面亮片（每格 4 片 × 两代生长消亡），
// 每片有随机朝向并随时间自转；两盏方向光照出 GGX 高光（顶层亮片随机是暖金或彩色，
// 反照率 = 所在位置的颜料色）。每个像素取中心 + 四角共 5 个采样点抗锯齿。
// 景深（失焦）：画面中部的对焦带保持锐利，越往上下两端越失焦 ——
// 过渡带里亮片先降对比度、背景颜料揉成模糊的颜色云；失焦区再铺上一层圆形的失焦光斑：
// 它们和锐利亮片用同一套自转法线着色（GGX 高光 + 顶层暖色），同样按 6 秒一代生灭并缓慢漂移，
// 只是画成了半径随失焦量变大的软边圆斑（亮度按 1/dof² 补回，过渡带不会变暗）。
// 最外圈（越靠屏幕上下边缘）把圆斑放大变软，并用 5x5 格子的高斯权重把整片光斑再糊一层
// （替掉一部分圆斑、换成缓慢起伏的柔光，背景的模糊半径也同步放大）；亮度按面积比补回。
// 收尾：曝光 → 暗角 → ACES → 35mm 胶片颗粒 → 中间调提亮 → sRGB → 夜间压暗 0.72。
//
// uniform 约定（主程序每帧填充，成员名字不能改）：
//   uParams = (目标宽, 目标高, 经过的秒数, 插件声明的 speed)
//   uEnv.x = 是否夜间；uEnv.y = 是否有有效的封面配色（这里不用它：没有取色结果时主程序给备用色）
//   uColor1..uColor4 = 4 个绘制色（封面经主题映射后的颜色，插件在 args 里声明来源）
uniform MusicxxRenderInfo {
  vec4 uParams;
  vec4 uEnv;
  vec4 uColor1;
  vec4 uColor2;
  vec4 uColor3;
  vec4 uColor4;
} render_info;

layout(location = 0) out vec4 frag_color;

const float PI = 3.14159265359;
const float TAU = 6.28318530718;
const float kSparkle = 0.80;   // 0..1：顶层亮片越亮、越锐、转得越快
const float kGlint = 0.6;      // 两盏方向光的强度倍率
const float kExposure = 1.0;   // 曝光
const float kGrain = 0.046;    // 35mm 胶片颗粒强度（0 = 关）

// 景深（失焦）：画面中间一条对焦带锐利，往上下两端散开
const float kFocusRow = 0.0;        // 对焦带中心（s.y，画面高 = 2）
// 画面高度分配（|s.y|）↔ 画面 0~1：
//   |s.y| < 3/7    中部约 3/7 保持锐利（闪粉区）
//   3/7 ~ 5/7      上下各约 1/7 由清晰渐变到失焦
//   |s.y| > 5/7    上下各约 1/7 完全失焦（光斑区）；从失焦带上沿到 kDefEdgeHi 之间
//                  把圆斑放大变软，并用柔光层把整片光斑再糊一层
const float kFocusHalf = 3.0 / 7.0; // 对焦带半宽（闪粉区占画面高度约 3/7）
const float kDofSpan = 2.0 / 7.0;   // 过渡带宽度（上下各占画面高度约 1/7），再往外全失焦
const float kDefEdgeHi = 0.90;      // 外圈加糊的终点（|s.y|）：到这里光斑已经糊到最糊
const float kSharpSoften = 0.60;    // 过渡带里锐利亮片的对比度往地面压多少（0=不压，1=全压到地面色）
const float kDefNormFloor = 0.08;   // 失焦圆斑亮度按 1/max(dof², 下限) 补偿：半径变小的时候亮度补回来
const float kBlurRadiusS = 0.060;   // 失焦区背景的屏幕模糊半径（s 单位，失焦最大时）
const float kBlurFarT = 3.3;        // 失焦背景取样距离上限（远处视角太扁，不压会把噪声缩成细条纹）
const float kDefCellS = 0.055;      // 失焦光斑层的屏幕格子边长（s 单位）
const float kDefCoc = 0.030;        // 光斑圆半径的基础值（s 单位）
const float kDefCocLo = 0.50;       // 每片光斑半径的随机下限 / 跨度（下限 + 跨度 * 随机^1.5）
const float kDefCocSpan = 1.8;
const float kDefCovLo = 0.70;       // 圆斑软边：半径的这个比例内全亮，到 1.0 淡到 0
const float kDefCovHi = 1.00;
const float kDefGain = 0.40;        // 亮片超出地面的那部分光照变成圆斑时的增益
const float kDefThr = 0.60;         // 只把比 ground * kDefThr 亮的部分画成光斑（暗片并进地面）
const float kDefBg = 0.35;          // 失焦区的地面亮度（相对锐利区的 ground）
const float kDefRMax = 0.059;       // 圆斑半径上限（约 1.08 × 格子：再大 3x3 邻格就查不到、会被切块）
const float kEdgeBlur = 2.0;        // 外圈圆斑 / 背景模糊半径的放大倍数（越靠边越大）
const float kDefEdgeSoft = 0.20;    // 外圈圆斑的软边起点（越小越糊，0 = 从中心就开始淡）
const float kGlowMix = 0.50;        // 外圈柔光层最多替掉多少光斑（1 = 只剩柔光，0.5 = 一半柔光 + 一半圆斑）
const float kGlowCellS = 0.075;     // 柔光层的格子边长（s 单位）
const float kGlowSig = 0.85;        // 柔光层高斯核的 σ（格子单位）
const float kGlowPow = 3.0;         // 每格的亮度分布：hash 的幂（越大亮点越少、越亮）
const float kGlowTw = 0.35;         // 柔光层的闪烁幅度
const float kGlowGain = 0.75;       // 柔光层的亮度倍率（对齐光斑层的平均亮度）
const float kGlowWarm = 0.10;       // 柔光层里暖金亮片占的比例（其余是颜料色）
const float kGlowCoolLo = 1.6;      // 颜料色亮片的亮度：pix * (Lo + Hi * 随机)
const float kGlowCoolHi = 4.0;

// 调色板的亮度档（线性 RGB 的 Rec.709 加权亮度）：封面的 4 个绘制色先归到 kPaintLum，
// 底色 / 沙层暖色 / 流带细线再按各自跟 kPaintLum 的比例缩放（跟参考调色板一样的关系）——
// 这样换了封面画面亮度基本不变，只有色相跟着封面走
const float kPaintLum = 0.244;   // 参考场景 6 色矿物颜料的平均亮度
const float kPaintPeak = 0.50;   // 单个通道的封顶（很饱和的封面色不再往上翻）
const float kDeepLum = 0.098;    // 颜料最深的底色（参考的 DD_DEEP，已往亮挪约 2.8 倍）
const float kAmberLum = 0.181;   // 沙层夹层里的暖色（参考场景的 amber）
const float kLineLum = 0.067;    // 流带边界上的那道细线

// 稳定随机数（不用 sin，浮点运算）：同样的输入永远得到同样的值
float hash12(vec2 p) {
  vec3 p3 = fract(vec3(p.xyx) * 0.1031);
  p3 += dot(p3, p3.yzx + 33.33);
  return fract((p3.x + p3.y) * p3.z);
}

// 运行期才定下来的一个非正数（uEnv.w 是保留字段，主程序一直写 0；min(…, 0.0) 让它不会是正的）。
// 加在循环上界上：驱动编译时看不出循环能走几轮，就不会把固定次数的循环完全展开成很多份。
float loopSlack() {
  return min(render_info.uEnv.w, 0.0);
}

// 稳定的二维随机向量（两个分量都在 0~1）
vec2 hash22(vec2 p) {
  vec3 p3 = fract(vec3(p.xyx) * vec3(0.1031, 0.1030, 0.0973));
  p3 += dot(p3, p3.yzx + 33.33);
  return fract((p3.xx + p3.yz) * p3.zy);
}

// 按种子与通道号取一组随机数（参考场景里用 uint 种子，这里换成浮点种子）
vec2 rnd2(float seed, float lane) {
  return hash22(vec2(seed * 57.31 + 3.7, lane * 13.17 + 5.3));
}

// 值噪声 + 解析导数：返回 (值 0..1, d/dx, d/dy)
vec3 noiseSlope(vec2 p) {
  vec2 i = floor(p);
  vec2 f = p - i;
  vec2 u = f * f * (3.0 - 2.0 * f);
  vec2 du = 6.0 * f * (1.0 - f);
  float a = hash12(i);
  float b = hash12(i + vec2(1.0, 0.0));
  float c = hash12(i + vec2(0.0, 1.0));
  float d = hash12(i + vec2(1.0, 1.0));
  float k = a - b - c + d;
  return vec3(a + (b - a) * u.x + (c - a) * u.y + k * u.x * u.y,
      du * vec2((b - a) + k * u.y, (c - a) + k * u.x));
}

// 一个绘制色（封面的 sRGB 色）→ 一块深色矿物颜料：平方到近似线性、按亮度归到 kPaintLum，
// 再峰值封顶 kPaintPeak（白昼的粉彩配色、夜间的暗配色都归一化成同样亮度的深色颜料）
vec3 pigmentOf(vec4 src) {
  vec3 c = max(src.rgb, vec3(0.03));  // 全黑的通道给个下限：颜料不会真的黑掉
  c *= c;
  float l = dot(c, vec3(0.2126, 0.7152, 0.0722));
  c *= kPaintLum / max(l, 1e-6);
  float m = max(max(c.r, c.g), c.b);
  return c * min(1.0, kPaintPeak / max(m, 1e-6));
}

// 画面用的调色板：4 块颜料色（按色相轮转）、深底色、沙层暖色、流带细线
//   deep  = 4 色平均色 × kDeepLum/kPaintLum（底色跟着封面色相走）
//   amber = 4 色里最暖（红减蓝最大）的那个 × kAmberLum/kPaintLum（沙层夹层）
//   line  = 4 色里最冷（蓝减红最大）的那个 × kLineLum/kPaintLum（流带边界的细线）
struct Palette {
  vec3 c0;
  vec3 c1;
  vec3 c2;
  vec3 c3;
  vec3 deep;
  vec3 amber;
  vec3 line;
};

Palette makePalette() {
  Palette p;
  p.c0 = pigmentOf(render_info.uColor1);
  p.c1 = pigmentOf(render_info.uColor2);
  p.c2 = pigmentOf(render_info.uColor3);
  p.c3 = pigmentOf(render_info.uColor4);
  vec3 avg = (p.c0 + p.c1 + p.c2 + p.c3) * 0.25;
  p.deep = avg * (kDeepLum / kPaintLum);
  // 最暖 / 最冷的那个按 红-蓝 的差挑
  vec3 warm = p.c0;
  vec3 cool = p.c0;
  float wBest = p.c0.r - p.c0.b;
  float cBest = p.c0.b - p.c0.r;
  float w1 = p.c1.r - p.c1.b;
  float c1v = p.c1.b - p.c1.r;
  if (w1 > wBest) {
    wBest = w1;
    warm = p.c1;
  }
  if (c1v > cBest) {
    cBest = c1v;
    cool = p.c1;
  }
  float w2 = p.c2.r - p.c2.b;
  float c2v = p.c2.b - p.c2.r;
  if (w2 > wBest) {
    wBest = w2;
    warm = p.c2;
  }
  if (c2v > cBest) {
    cBest = c2v;
    cool = p.c2;
  }
  float w3 = p.c3.r - p.c3.b;
  float c3v = p.c3.b - p.c3.r;
  if (w3 > wBest) {
    warm = p.c3;
  }
  if (c3v > cBest) {
    cool = p.c3;
  }
  p.amber = warm * (kAmberLum / kPaintLum);
  p.line = cool * (kLineLum / kPaintLum);
  return p;
}

// 参考场景的矿物颜料调色板：4 块颜料色按色相环首尾相接，s 的小数部分决定落在哪一段；
// 段内 0.3~0.7 之间过渡，每段大部分是"纯色"，像一层层矿物颜料
vec3 paintAt(float s, Palette pal) {
  float a = fract(s) * 4.0;
  float idx = floor(a);
  float w = smoothstep(0.3, 0.7, a - idx);
  vec3 c;
  vec3 nb;
  if (idx < 1.0) {
    c = pal.c0;
    nb = pal.c1;
  } else if (idx < 2.0) {
    c = pal.c1;
    nb = pal.c2;
  } else if (idx < 3.0) {
    c = pal.c2;
    nb = pal.c3;
  } else {
    c = pal.c3;
    nb = pal.c0;
  }
  return mix(c, nb, w);
}

// 流动的彩色矿物颜料：q 是世界平面坐标，t 是已经乘过速度的秒数
// 结构照参考场景的 diamondDustPigment：4 次涡流位移（噪声导数）→ 6 个噪声场
// 决定色相（4 块颜料轮转）、流带遮罩、沙层横纹、明暗与暖色夹层，最后加底色
vec3 pigment(vec2 q, float t, Palette pal) {
  vec2 p = q * 0.72 + vec2(0.028, -0.020) * t;
  for (int i = 0; i < 4; ++i) {
    vec3 n = noiseSlope(p + vec2(3.1, 8.3) + vec2(0.025, -0.018) * t);
    p += 0.28 * vec2(n.z, -n.y) / max(0.35, length(n.yz));
  }
  // 6 个噪声场：同一段 noiseSlope 换 6 组（频率, 偏移）各取一次值。
  // 写 6 遍的话翻译时每遍都会各自内联一份代码（第一次出帧卡顿跟代码量成正比），
  // 写成循环只留一份；上界带 loopSlack()，驱动看不出循环能走几轮
  float n0 = 0.0;
  float n1 = 0.0;
  float n2 = 0.0;
  float n3 = 0.0;
  float n4 = 0.0;
  float n5 = 0.0;
  float fieldLimit = 6.0 + loopSlack();
  for (int i = 0; i < 6; ++i) {
    if (float(i) >= fieldLimit) {
      break;
    }
    float f = i == 0 ? 0.90 : i == 1 ? 0.55 : i == 2 ? 1.60
        : i == 3 ? 1.30 : i == 4 ? 2.40 : 0.80;
    float c = i == 0 ? 23.1 : i == 1 ? 11.7 : i == 2 ? 2.9
        : i == 3 ? 4.7 : i == 4 ? 7.7 : 31.7;
    float v = noiseSlope(p * f + c).x;
    n0 = i == 0 ? v : n0;
    n1 = i == 1 ? v : n1;
    n2 = i == 2 ? v : n2;
    n3 = i == 3 ? v : n3;
    n4 = i == 4 ? v : n4;
    n5 = i == 5 ? v : n5;
  }

  float stream = smoothstep(0.44, 0.74, n1 * 0.8 + n2 * 0.2);
  // 沙层横纹：沿 y 方向分层，层的边缘被 n3 扭弯
  float layer = p.y * 6.5 + n3 * 4.0;
  float lf = fract(layer);
  float stripe = smoothstep(0.15, 0.50, lf)
      * (1.0 - smoothstep(0.65, 1.0, lf));
  vec3 col = paintAt(n0, pal) * (0.68 + 0.95 * n4);
  col = mix(col, pal.amber, stripe * smoothstep(0.58, 0.76, n5))
      * stream * (0.68 + 0.32 * stripe);
  // 流带边界上一道冷色细线
  col += pal.line
      * smoothstep(0.0, 0.045, stream) * (1.0 - smoothstep(0.045, 0.12, stream));
  return pal.deep + col;
}

// 失焦区的颜料：不做涡流，噪声频率降到锐利区的四成，条纹柔化、没有冷色细线，
// 像被揉开的一大片颜色云（配合屏幕多点平均用）
vec3 pigmentSoft(vec2 q, float t, Palette pal) {
  vec2 p = q * 0.72 + vec2(0.028, -0.020) * t;
  // 6 个噪声场：同一段 noiseSlope 换 6 组（频率, 偏移）各取一次值。
  // 写 6 遍的话翻译时每遍都会各自内联一份代码（第一次出帧卡顿跟代码量成正比），
  // 写成循环只留一份；上界带 loopSlack()，驱动看不出循环能走几轮
  float n0 = 0.0;
  float n1 = 0.0;
  float n2 = 0.0;
  float n3 = 0.0;
  float n4 = 0.0;
  float n5 = 0.0;
  float fieldLimit = 6.0 + loopSlack();
  for (int i = 0; i < 6; ++i) {
    if (float(i) >= fieldLimit) {
      break;
    }
    float f = i == 0 ? 0.26 : i == 1 ? 0.17 : i == 2 ? 0.42
        : i == 3 ? 0.34 : i == 4 ? 0.68 : 0.26;
    float c = i == 0 ? 23.1 : i == 1 ? 11.7 : i == 2 ? 2.9
        : i == 3 ? 4.7 : i == 4 ? 7.7 : 31.7;
    float v = noiseSlope(p * f + c).x;
    n0 = i == 0 ? v : n0;
    n1 = i == 1 ? v : n1;
    n2 = i == 2 ? v : n2;
    n3 = i == 3 ? v : n3;
    n4 = i == 4 ? v : n4;
    n5 = i == 5 ? v : n5;
  }
  float stream = smoothstep(0.40, 0.80, n1 * 0.8 + n2 * 0.2);
  float layer = p.y * 1.8 + n3 * 1.2;
  float lf = fract(layer);
  float stripe = smoothstep(0.15, 0.50, lf)
      * (1.0 - smoothstep(0.65, 1.0, lf));
  vec3 col = paintAt(n0, pal) * (0.68 + 0.95 * n4);
  col = mix(col, pal.amber, stripe * smoothstep(0.52, 0.80, n5) * 0.55)
      * stream * (0.68 + 0.32 * stripe);
  return pal.deep + col;
}

// 失焦量：0 = 对焦带内保持锐利，1 = 完全失焦（画面上下两端）
float dofAmount(float y) {
  return smoothstep(kFocusHalf, kFocusHalf + kDofSpan,
      abs(y - kFocusRow));
}

// 失焦区的颜料：屏幕空间黄金角旋轮 5 个采样点各打一条射线到地面取 pigmentSoft，再平均
// （屏幕空间取点才会像镜头模糊：远处掠射角大，同样的屏幕半径对应一大片世界地面）
vec3 blurredPigment(vec3 eye, vec2 s, float dof, float edge, vec3 camRight,
    vec3 camUp, vec3 camFwd, float camZoom, float t, Palette pal) {
  float ang = hash12(vec2(s.x * 37.7 + 3.3, s.y * 51.1 + 7.9)) * TAU;
  float rb = kBlurRadiusS * (0.35 + 0.65 * dof) * (1.0 + edge * kEdgeBlur);
  vec3 acc = vec3(0.0);
  for (int k = 0; k < 5; ++k) {
    float rk = rb * sqrt((float(k) + 0.5) / 5.0);
    float a0 = ang + float(k) * 2.3999632;
    vec2 so = s + vec2(cos(a0), sin(a0)) * rk;
    vec3 dir = camRight * so.x + camUp * so.y + camFwd * camZoom;
    float tt = min(-eye.y / min(dir.y, -0.001), kBlurFarT);
    acc += pigmentSoft(eye.xz + dir.xz * tt, t, pal);
  }
  return acc * 0.2;
}

// 亮片床整体随风慢慢漂移的速度（世界坐标/秒）
vec2 dustDrift(vec2 q, float t) {
  return vec2(0.042 * cos(q.y * 0.8 + t * 0.16) + 0.026,
      -0.042 * sin(q.x * 0.8 - t * 0.14) - 0.018);
}

// 绕任意轴旋转的矩阵（参考场景的写法，列主序）
mat3 axisRotation(float angle, vec3 axis) {
  float c = cos(angle);
  float s = sin(angle);
  float t = 1.0 - c;
  vec3 n = normalize(axis);
  return mat3(
      t * n.x * n.x + c, t * n.x * n.y + s * n.z, t * n.x * n.z - s * n.y,
      t * n.x * n.y - s * n.z, t * n.y * n.y + c, t * n.y * n.z + s * n.x,
      t * n.x * n.z + s * n.y, t * n.y * n.z - s * n.x, t * n.z * n.z + c);
}

// 一片亮片的朝向：随机轴 + 随机初始角，顶层转得快（快慢还按种子略有差别）
mat3 flakeRotMatrix(float seed, int layer, float t) {
  vec2 rate = (layer == 0) ? vec2(0.040, 0.020) : vec2(0.011, 0.004);
  vec2 a = rnd2(seed, 3.0);
  float dir = (rnd2(seed, 2.0).y < 0.5) ? -1.0 : 1.0;
  float spin = (a.y * rate.y + rate.x) * 14.0 * dir
      * ((layer == 0) ? (1.0 + 0.5 * kSparkle) : 1.0);
  float angle = mod((a.x * 2.0 - 1.0) * 2.0 * TAU + spin * t, TAU);
  vec3 axis = vec3(rnd2(seed, 4.0) * 2.0 - 1.0, rnd2(seed, 5.0).x * 2.0 - 1.0);
  return axisRotation(angle, axis + vec3(0.0, 0.001, 0.0));
}

// 一次命中：命中的视线距离 t、亮片中心（世界 XZ）、种子、层号（-1 = 没命中亮片）
struct Hit0 {
  float t;
  vec2 center;
  float seed;
  int layer;
};

// 四角采样点的命中（vec4 的四个分量对应四个角）；四角同时判定，一次步进覆盖 5 个采样
struct HitCorners {
  vec4 t;
  vec4 cx;
  vec4 cz;
  vec4 layer;
  vec4 seed;
};

// 把一片亮片的四边形投影到屏幕，判断中心点（h0）与四角采样（c）是否命中它
//   oc: 亮片中心相对眼睛、dist: 距离、R: 朝向、halfSize: 半边长
//   s: 画面坐标（y 向上）、quarter: 四角采样相对中心的偏移
void touchFlake5(vec3 oc, float dist, mat3 R, vec2 centerXZ, float halfSize,
    float seed, int layer, vec2 s, float quarter,
    vec3 camRight, vec3 camUp, vec3 camFwd, float camZoom,
    inout Hit0 h0, inout HitCorners c) {
  float z = dot(oc, camFwd);
  if (z <= 0.1) return;
  vec2 sc = vec2(dot(oc, camRight), dot(oc, camUp)) * camZoom / z;
  vec3 jx = (camRight * camZoom - sc.x * camFwd) / z;
  vec3 jy = (camUp * camZoom - sc.y * camFwd) / z;
  vec2 a = vec2(dot(jx, R[0]), dot(jy, R[0])) * halfSize;
  vec2 b = vec2(dot(jx, R[1]), dot(jy, R[1])) * halfSize;
  float det = a.x * b.y - a.y * b.x;
  if (abs(det) < 1e-18) return;
  vec2 d = (s - sc) / det;
  vec2 du = vec2(b.y, -b.x) * quarter / det;
  vec2 dv = vec2(-a.y, a.x) * quarter / det;
  float u = b.y * d.x - b.x * d.y;
  float v = a.x * d.y - a.y * d.x;
  if (max(abs(u), abs(v)) <= 1.0 && dist < h0.t) {
    h0 = Hit0(dist, centerXZ, seed, layer);
  }
  const vec4 SX = vec4(-1.0, 1.0, -1.0, 1.0);
  const vec4 SY = vec4(-1.0, -1.0, 1.0, 1.0);
  vec4 cu = u + SX * du.x + SY * du.y;
  vec4 cv = v + SX * dv.x + SY * dv.y;
  vec4 inBox = step(max(abs(cu), abs(cv)), vec4(1.0));
  vec4 nearer = step(vec4(dist), c.t);
  vec4 hit = inBox * nearer;
  c.t = mix(c.t, vec4(dist), hit);
  c.cx = mix(c.cx, vec4(centerXZ.x), hit);
  c.cz = mix(c.cz, vec4(centerXZ.y), hit);
  c.layer = mix(c.layer, vec4(float(layer)), hit);
  c.seed = mix(c.seed, vec4(seed), hit);
}

// 参考场景的 GGX 单次散射能量表（32 项按 dot(N,V) 与粗糙度混合）的近似：
// 低粗糙度一列几乎平（0.9 左右），高粗糙度一列从 0.935 降到 0.318；
// 用两条拟合曲线代替查表（省掉动态数组索引，GLES 1.00 也能编译）
float ggxEnergy(float ndv, float eBlend) {
  float lo = 0.90 + 0.09 * ndv;
  float hi = 0.9611 - 0.6673 * pow(ndv, 0.45);
  return mix(lo, hi, eBlend);
}

// GGX 双光反射：albedo 当 F0，带 Kulla-Conty 多次散射补偿
vec3 ggxLight(vec3 lightDir, float power, vec3 viewDir, vec3 normal,
    vec3 albedo, float a2, float energy) {
  vec3 h = normalize(lightDir + viewDir);
  float NoL = clamp(dot(normal, lightDir), 0.0, 1.0);
  float NoV = clamp(dot(normal, viewDir), 0.0, 1.0);
  float NoH = max(dot(normal, h), 0.0);
  float VoH = clamp(dot(h, viewDir), 0.0, 1.0);
  vec3 F = albedo + (1.0 - albedo) * pow(1.0 - VoH, 5.0);
  float d = NoH * NoH * (a2 - 1.0) + 1.0;
  float D = a2 / (PI * d * d + 1e-6);
  float G = 0.5 / max(
      NoL * sqrt(NoV * NoV * (1.0 - a2) + a2)
      + NoV * sqrt(NoL * NoL * (1.0 - a2) + a2), 0.0005);
  vec3 multiScatter = 1.0 + albedo * (1.0 - energy) / max(energy, 0.25);
  return F * multiScatter * D * G * NoL * power;
}

// 给一片命中的亮片着色：法线朝视线翻正、反照率 = 所在位置的颜料 × 随机色差、
// 顶层（layer 0）更光滑且一半是暖金色，底层（layer 1）粗糙当垫底
vec3 shadeDiamondHit(Hit0 hit, vec3 rd, vec3 pigment, float t) {
  mat3 R = flakeRotMatrix(hit.seed, hit.layer, t);
  vec3 n = R[2];
  if (dot(rd, n) > 0.0) n = -n;

  vec2 j2 = rnd2(hit.seed, 6.0);
  float j3 = rnd2(hit.seed, 7.0).x;
  vec3 jitter = 0.75 + 0.50 * vec3(j2, j3);
  vec3 albedo = 2.49 * pigment * jitter;

  float roughness = 0.90 - 0.16 * kSparkle;
  if (hit.layer == 0) {
    vec2 g = rnd2(hit.seed, 8.0);
    float c3 = g.x * g.x * g.x;
    float cubicPower = 0.08 + 0.92 * c3;
    if (g.y < 0.50) {
      vec3 warm = mix(vec3(1.0, 0.45, 0.20), vec3(1.0, 0.74, 0.38), g.x);
      albedo = warm * (0.92 * cubicPower);
    } else {
      albedo *= (0.55 + 1.15 * cubicPower);
    }
    albedo *= 0.90 + 0.65 * kSparkle;
    roughness = 0.27 - 0.08 * kSparkle;
  }

  float a = roughness * roughness;
  float a2 = max(a * a, 0.0012);
  float eBlend = clamp((a - 0.1538) / 0.8462, 0.0, 1.0);
  float ndv = clamp(dot(n, -rd), 0.0, 1.0);
  float energy = ggxEnergy(ndv, eBlend);

  vec3 l1 = normalize(vec3(0.5037, 0.6960, -0.5117));
  vec3 l2 = normalize(vec3(-0.28, 0.52, 0.80));
  vec3 lit = ggxLight(l1, 9.2 * kGlint, -rd, n, albedo, a2, energy);
  lit += ggxLight(l2, 4.0 * kGlint, -rd, n, albedo, a2, energy);
  float lift = 0.14 + 0.15 * max(n.y, 0.0);
  lit += pigment * lift * jitter;
  return lit;
}

// 沿视线在两层薄薄的亮片床里做 2D DDA：
// 两代亮片（每 6 秒换代，新的一代从小长到大、旧的一代慢慢消失）；
// 每格 4 片（2 层 × 2），只有离视线足够近的片才做投影判定；最多步进 16 格
void marchFlakeBed(vec3 eye, vec3 d0, vec2 s, float quarter, float spread,
    vec3 camRight, vec3 camUp, vec3 camFwd, float camZoom, float t,
    inout Hit0 h0, inout HitCorners corners) {
  float CELL = 0.02;
  const float GEN_SPAN = 6.0;
  float topY = 0.066;
  float enterT = (topY - eye.y) / min(d0.y, -0.001);
  float leaveT = (0.002 - eye.y) / min(d0.y, -0.001);
  vec2 midXZ = eye.xz + d0.xz * (0.5 * (enterT + leaveT));

  int genBase = int(floor(t / GEN_SPAN));
  vec2 safeRay = vec2(
      abs(d0.x) < 1e-6 ? (d0.x < 0.0 ? -1e-6 : 1e-6) : d0.x,
      abs(d0.z) < 1e-6 ? (d0.z < 0.0 ? -1e-6 : 1e-6) : d0.z);
  vec2 dirSign = sign(d0.xz);
  vec2 deltaT = abs(vec2(CELL) / safeRay);

  for (int g = 0; g < 2; ++g) {
    int genId = genBase - g;
    float ageSec = t - float(genId) * GEN_SPAN;
    float life = clamp(ageSec / (2.0 * GEN_SPAN), 0.0, 1.0);
    float grow = smoothstep(0.0, 0.14, life)
        * (1.0 - smoothstep(0.86, 1.0, life));
    if (grow <= 0.01) continue;

    vec2 drift = dustDrift(midXZ, t) * ageSec;
    vec2 p0 = (eye.xz + d0.xz * enterT - drift) / CELL;
    ivec2 cell = ivec2(floor(p0));
    vec2 nextT = (vec2(cell) + max(dirSign, vec2(0.0)) - p0)
        * CELL / safeRay;
    nextT = mix(nextT, vec2(1e30), equal(dirSign, vec2(0.0)));
    float genSalt = hash12(
        vec2(float(genId) * 37.17 + 5.3, float(genId) * 11.91 + 2.7));

    for (int stepIdx = 0; stepIdx < 16; ++stepIdx) {
      float ch = hash12(vec2(float(cell.x), float(cell.y))
          + vec2(genSalt * 41.3, genSalt * 17.9));
      for (int k = 0; k < 4; ++k) {
        int layer = k / 2;
        float fSeed = hash12(vec2(ch * 57.3 + float(k) * 11.7,
            genSalt * 3.1 + float(k) * 5.3));
        vec2 r0 = rnd2(fSeed, 0.0);
        vec2 xz = (vec2(cell) + rnd2(fSeed, 1.0)) * CELL + drift;
        float baseH = (layer == 0) ? 0.038 : 0.028;
        float fy = (rnd2(fSeed, 2.0).x - 0.5) * 0.048 + baseH;
        vec3 oc = vec3(xz.x, fy, xz.y) - eye;
        float sz = (layer == 1)
            ? (0.0054 + 0.0024 * r0.y)
            : (0.0045 + 0.0022 * r0.y);
        float halfSize = sz * grow;
        vec3 miss = cross(oc, d0);
        float dist = length(oc);
        float reach = 1.5 * halfSize + spread * dist;
        if (dot(miss, miss) <= reach * reach) {
          mat3 R = flakeRotMatrix(fSeed, layer, t);
          touchFlake5(oc, dist, R, xz, halfSize, fSeed, layer, s, quarter,
              camRight, camUp, camFwd, camZoom, h0, corners);
        }
      }
      float boundary = enterT + min(nextT.x, nextT.y);
      float farC = max(max(corners.t.x, corners.t.y),
          max(corners.t.z, corners.t.w));
      float farthest = max(h0.t, farC);
      if (boundary >= leaveT || farthest <= boundary) break;
      if (nextT.x < nextT.y) {
        nextT.x += deltaT.x;
        cell.x += int(dirSign.x);
      } else {
        nextT.y += deltaT.y;
        cell.y += int(dirSign.y);
      }
    }
  }
}

// 失焦区的圆形光斑：屏幕格子里的「失焦亮片」
// - 着色与锐利亮片同一套（shadeDiamondHit：自转的亮片法线 + 两盏方向光 + 顶层暖色）；
// - 同样的 6 秒一代生灭（grow 淡入淡出）与缓慢漂移（每代一个方向）；
// - 每片不画小方片，而是半径随失焦量变大的软边圆斑；只把比地面亮的部分加起来，暗片并进地面；
// - 每格 1 片 × 2 代；格子比圆斑小，所以查 3×3 邻格。
vec3 defocusSprites(vec2 s, float t, vec3 rd, vec3 pix, vec3 ground,
    float dof, float edge) {
  if (dof <= 0.02) return vec3(0.0);
  const float GEN_SPAN = 6.0;
  int genBase = int(floor(t / GEN_SPAN));
  // 越往屏幕上下边缘（edge 越大）圆斑越大越软；半径上限压在一个格子里，3x3 邻格才查得全
  float ba = 1.0 + edge * kEdgeBlur;
  float lo = kDefCovLo + (kDefEdgeSoft - kDefCovLo) * edge;
  // 软边占比变了，圆斑的平均亮度跟着变（有效覆盖面积 = lo + 0.3 * (1 - lo)^2），
  // 按面积比把亮度补回基准值，外圈不会突然变暗
  float covRef = kDefCovLo + 0.3 * (1.0 - kDefCovLo) * (1.0 - kDefCovLo);
  float covArea = lo + 0.3 * (1.0 - lo) * (1.0 - lo);
  // 半径 ∝ dof 时覆盖面积 ∝ dof²，把每片亮度按 1/max(dof², 下限) 补回来，
  // 否则过渡带里的失焦层会先变暗，看起来像一条边界
  float gain = kDefGain * (covRef / covArea)
      / max(dof * dof, kDefNormFloor);
  vec3 acc = vec3(0.0);
  for (int g = 0; g < 2; ++g) {
    int genId = genBase - g;
    float ageSec = t - float(genId) * GEN_SPAN;
    float life = clamp(ageSec / (2.0 * GEN_SPAN), 0.0, 1.0);
    float grow = smoothstep(0.0, 0.14, life)
        * (1.0 - smoothstep(0.86, 1.0, life));
    if (grow <= 0.01) continue;
    float genSalt = hash12(
        vec2(float(genId) * 37.17 + 5.3, float(genId) * 11.91 + 2.7));
    vec2 drift = vec2(0.034 * cos(genSalt * 6.0 + t * 0.16) + 0.020,
        -0.034 * sin(genSalt * 6.0 - t * 0.14) - 0.014) * ageSec;
    vec2 gq = (s - drift) / kDefCellS;
    vec2 base = floor(gq);
    for (int oy = -1; oy <= 1; ++oy) {
      for (int ox = -1; ox <= 1; ++ox) {
        vec2 c = base + vec2(float(ox), float(oy));
        float ch = hash12(c + vec2(genSalt * 41.3, genSalt * 17.9));
        float fSeed = hash12(vec2(ch * 57.3 + 11.7, genSalt * 3.1 + 5.3));
        vec2 r1 = rnd2(fSeed, 1.0);
        vec2 sc = (c + 0.1 + 0.8 * r1) * kDefCellS + drift;
        int layer = int(step(0.5, rnd2(fSeed, 5.0).x));
        float crnd = rnd2(fSeed, 9.0).x;
        float rnom = kDefCoc
            * (kDefCocLo + kDefCocSpan * pow(crnd, 1.5)) * dof * grow;
        float coc = min(rnom * ba, kDefRMax);
        // 半径被截顶时覆盖面积变小了，同样按面积比把亮度补回来
        float rfac = rnom / max(coc, 1e-5);
        rfac = rfac * rfac;
        float d2 = length(s - sc) / max(coc, 1e-5);
        float cov = 1.0 - smoothstep(lo, kDefCovHi, d2);
        if (cov > 0.002) {
          Hit0 hit = Hit0(0.0, vec2(0.0), fSeed, layer);
          vec3 lit = shadeDiamondHit(hit, rd, pix, t);
          acc += max(lit - ground * kDefThr, vec3(0.0)) * cov * rfac * gain;
        }
      }
    }
  }
  return acc;
}

// 最外圈的柔光层（配合 kGlowMix 把光斑再糊一层，越靠屏幕上下边缘越明显）
// - 把光斑层看成一片「每格有多亮、是暖金还是颜料色」的随机亮度场，用 5x5 格子的高斯权重
//   加起来，相当于把整片光斑做一次大半径模糊：圆斑的边缘被抹开，只剩缓慢起伏的柔光；
// - 同样按 6 秒一代生灭、往同一个方向缓慢漂移，另外带一点慢速闪烁。
vec3 edgeGlow(vec2 s, float t, vec3 pix) {
  const float GEN_SPAN = 6.0;
  int genBase = int(floor(t / GEN_SPAN));
  vec3 acc = vec3(0.0);
  float wsum = 0.0;
  for (int g = 0; g < 2; ++g) {
    int genId = genBase - g;
    float ageSec = t - float(genId) * GEN_SPAN;
    float life = clamp(ageSec / (2.0 * GEN_SPAN), 0.0, 1.0);
    float grow = smoothstep(0.0, 0.14, life)
        * (1.0 - smoothstep(0.86, 1.0, life));
    if (grow <= 0.01) continue;
    float genSalt = hash12(
        vec2(float(genId) * 37.17 + 5.3, float(genId) * 11.91 + 2.7));
    vec2 drift = vec2(0.034 * cos(genSalt * 6.0 + t * 0.16) + 0.020,
        -0.034 * sin(genSalt * 6.0 - t * 0.14) - 0.014) * ageSec;
    vec2 gq = (s - drift) / kGlowCellS;
    vec2 base = floor(gq);
    vec2 fr = gq - base;
    for (int oy = -2; oy <= 2; ++oy) {
      for (int ox = -2; ox <= 2; ++ox) {
        vec2 off = vec2(float(ox), float(oy));
        vec2 dd = off - fr;
        float w = exp(-dot(dd, dd) / (2.0 * kGlowSig * kGlowSig));
        vec2 c = base + off;
        float h = hash12(c + vec2(genSalt * 41.3, genSalt * 17.9));
        float b = pow(h, kGlowPow);
        vec2 hc = hash22(c * vec2(1.71, 1.37)
            + vec2(genSalt * 7.3, genSalt * 3.1));
        float pulse = 1.0 - kGlowTw
            + kGlowTw * (0.5 + 0.5 * sin(t * 2.7 + h * 39.0));
        vec3 warm = vec3(1.0, 0.48 + 0.30 * hc.x, 0.22 + 0.20 * hc.x);
        vec3 col = (hc.y < kGlowWarm) ? warm
            : pix * (kGlowCoolLo + kGlowCoolHi * hc.x);
        acc += col * (w * b * pulse * grow);
        wsum += w;
      }
    }
  }
  return acc * (kGlowGain / max(wsum, 1e-4));
}

// ACES 色调映射（胶片观感）
vec3 acesToneMap(vec3 color) {
  vec3 a = vec3(
      dot(vec3(0.59719, 0.35458, 0.04823), color),
      dot(vec3(0.07600, 0.90834, 0.01566), color),
      dot(vec3(0.02840, 0.13383, 0.83777), color));
  vec3 m = (a * (a + 0.0245786) - 0.000090537)
      / (a * (0.983729 * a + 0.432951) + 0.238081);
  return clamp(vec3(
      dot(vec3(1.60475, -0.53108, -0.07367), m),
      dot(vec3(-0.10208, 1.10813, -0.00605), m),
      dot(vec3(-0.00327, -0.07276, 1.07602), m)), 0.0, 1.0);
}

// 旋转颗粒坐标（三个通道各转一个角度，颗粒不会对齐）
vec2 rotateGrainUv(vec2 uv, float angle, float aspect) {
  float c = cos(angle);
  float s = sin(angle);
  vec2 p = vec2(uv.x * aspect, uv.y);
  p = vec2(c * p.x - s * p.y, s * p.x + c * p.y);
  return vec2(p.x / aspect, p.y);
}

// 梯度方向（由 hash 直接给出，代替参考里的 cos/sin 角度）
vec2 gradDir(vec2 p, float seed) {
  return hash22(p + vec2(seed * 37.3 + 1.7, seed * 19.1 + 3.3)) * 2.0 - 1.0;
}

// 二维梯度噪声（五次曲线插值，参考的 35mm 颗粒噪声）
float gradNoise2(vec2 p, float chSeed) {
  vec2 i = floor(p);
  vec2 f = p - i;
  vec2 u = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
  float a = dot(gradDir(i, chSeed), f);
  float b = dot(gradDir(i + vec2(1.0, 0.0), chSeed), f - vec2(1.0, 0.0));
  float c = dot(gradDir(i + vec2(0.0, 1.0), chSeed), f - vec2(0.0, 1.0));
  float d = dot(gradDir(i + vec2(1.0, 1.0), chSeed), f - vec2(1.0, 1.0));
  return mix(mix(a, b, u.x), mix(c, d, u.x), u.y);
}

// 35mm 胶片颗粒：三通道各转一个角度做梯度噪声（部分混合），中间调最明显，
// 暗部轻提一点青绿（参考场景 applyFilmGrain 的写法）
vec3 applyFilmGrain(vec3 ldr, vec2 uv, vec2 res) {
  if (kGrain <= 0.0001) return ldr;
  float aspect = res.x / res.y;
  // 渲染目标比输出小一档（0.75 倍），除以 1.35 让放大后的颗粒约 1.8 像素
  vec2 freq = res / 1.35;
  vec2 uvR = rotateGrainUv(uv, 1.425, aspect);
  vec2 uvG = rotateGrainUv(uv, 3.892, aspect);
  vec2 uvB = rotateGrainUv(uv, 5.835, aspect);
  vec3 n = vec3(
      gradNoise2(uvR * freq, 1.0),
      gradNoise2(uvG * freq, 2.0),
      gradNoise2(uvB * freq, 3.0));
  n = mix(vec3(n.r), n, 0.502);

  vec3 lumaW = vec3(0.30, 0.587, 0.114);
  float lum = dot(ldr, lumaW) * 0.557;
  float rev = clamp((lum - 0.2) / -0.2, 0.0, 1.0);
  rev = rev * rev * (3.0 - 2.0 * rev);
  float midWeight = max(1.0 - pow(rev + lum, 4.0), 0.0);

  vec3 grained = ldr + n * midWeight * kGrain * 1.3;
  grained += vec3(-0.001, 0.0045, 0.0055) * clamp(kGrain / 0.045, 0.0, 1.0);
  return clamp(grained, 0.0, 1.0);
}

// 线性转 sRGB
vec3 linearToSrgb(vec3 c) {
  c = max(c, vec3(0.0));
  vec3 lo = c * 12.92;
  vec3 hi = 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055;
  return vec3(c.r <= 0.0031308 ? lo.r : hi.r,
      c.g <= 0.0031308 ? lo.g : hi.g,
      c.b <= 0.0031308 ? lo.b : hi.b);
}

void main() {
  vec2 res = max(render_info.uParams.xy, vec2(1.0));
  vec2 fc = gl_FragCoord.xy;
  vec2 uv = fc / res;
  // 等比例的画面坐标（y 向上），与参考场景的取景一致
  vec2 s = vec2((2.0 * fc.x - res.x) / res.y, (res.y - 2.0 * fc.y) / res.y);
  float t = render_info.uParams.z * render_info.uParams.w;
  // 景深：中间对焦带锐利，上下两端越往外越失焦
  float dof = dofAmount(s.y);
  // 外圈加糊的权重：从失焦带的上沿（|s.y| = kFocusHalf + kDofSpan）到 kDefEdgeHi 越来越大
  float edge = smoothstep(kFocusHalf + kDofSpan, kDefEdgeHi,
      abs(s.y - kFocusRow));

  // 1) 相机：参考场景的机位（baseEye → target、camZoom 2.4142），绕目标缓慢摆动
  float yaw = 0.30 * sin(t * 0.07);
  float pitch = 0.16 * sin(t * 0.05 + 1.3);
  vec3 target = vec3(0.0, 0.04, 0.0);
  vec3 rel = vec3(1.1804, 1.2920, -1.9963) - target;
  float cy = cos(yaw * 0.55);
  float sy = sin(yaw * 0.55);
  rel = vec3(rel.x * cy - rel.z * sy,
      rel.y * (1.0 + pitch * 0.45 * 0.6),
      rel.x * sy + rel.z * cy);
  vec3 eye = target + rel;
  vec3 camFwd = normalize(target - eye);
  vec3 camRight = normalize(cross(vec3(0.0, 1.0, 0.0), camFwd));
  vec3 camUp = cross(camFwd, camRight);
  float camZoom = 2.4142;
  vec3 d0 = normalize(camRight * s.x + camUp * s.y + camFwd * camZoom);
  float quarter = 0.5 / res.y;
  float spread = 1.0 / (res.y * camZoom);

  // 四角子采样点各自的射线（未归一）：算它们各自的地板交点初值
  const vec4 SX = vec4(-1.0, 1.0, -1.0, 1.0);
  const vec4 SY = vec4(-1.0, -1.0, 1.0, 1.0);
  vec4 lx = s.x + SX * quarter;
  vec4 ly = s.y + SY * quarter;
  vec4 dx = camRight.x * lx + camUp.x * ly + camFwd.x * camZoom;
  vec4 dy = camRight.y * lx + camUp.y * ly + camFwd.y * camZoom;
  vec4 dz = camRight.z * lx + camUp.z * ly + camFwd.z * camZoom;

  // 2) 亮片床求交：中心点（h0）+ 四角采样（corners）一次步进一起算
  float floorT = -eye.y / min(d0.y, -0.001);
  vec2 floorXZ = eye.xz + d0.xz * floorT;
  Hit0 h0 = Hit0(floorT, floorXZ, 0.0, -1);
  HitCorners corners = HitCorners(
      -eye.y / min(dy * inversesqrt(dx * dx + dy * dy + dz * dz),
          vec4(-0.001)),
      vec4(0.0), vec4(0.0), vec4(-1.0), vec4(0.0));
  // 完全失焦区不用求交（亮片已经全淡掉，只用模糊后的颜料地面）
  if (dof < 0.999) {
    marchFlakeBed(eye, d0, s, quarter, spread, camRight, camUp, camFwd,
        camZoom, t, h0, corners);
  }

  Palette pal = makePalette();
  // 3) 每个像素只算一次颜料（用中心视线的落点 / 命中点），亮片反照率与地面都取它
  //    失焦区混入屏幕多点平均后的模糊颜料云
  vec3 pixSharp = pigment(h0.center, t, pal);
  vec3 pix = pixSharp;
  if (dof > 0.01) {
    pix = mix(pixSharp,
        blurredPigment(eye, s, dof, edge, camRight, camUp, camFwd, camZoom,
            t, pal), dof);
  }
  vec3 ground = pix * 0.55;

  // 4) 汇总 5 个采样：命中亮片按命中点着色（同一片复用缓存），没命中用颜料地面
  vec3 colorSum = vec3(0.0);
  float lastSeed = -1.0;
  int lastLayer = -2;
  vec3 cached = vec3(0.0);
  for (int k = 0; k < 5; ++k) {
    Hit0 hit = h0;
    vec3 rd = d0;
    if (k > 0) {
      vec4 e = vec4(k == 1 ? 1.0 : 0.0, k == 2 ? 1.0 : 0.0,
          k == 3 ? 1.0 : 0.0, k == 4 ? 1.0 : 0.0);
      float sxk = s.x + quarter * dot(SX, e);
      float syk = s.y + quarter * dot(SY, e);
      rd = normalize(camRight * sxk + camUp * syk + camFwd * camZoom);
      hit.t = dot(corners.t, e);
      hit.center = vec2(dot(corners.cx, e), dot(corners.cz, e));
      hit.seed = dot(corners.seed, e);
      hit.layer = int(dot(corners.layer, e));
    }
    if (hit.layer < 0 || dof > 0.999) {
      colorSum += 0.2 * ground;
    } else {
      if (hit.seed != lastSeed || hit.layer != lastLayer) {
        cached = shadeDiamondHit(hit, rd, pix, t);
        lastSeed = hit.seed;
        lastLayer = hit.layer;
      }
      // 过渡带里亮片颜色往地面色靠（对比度降下来），后面再按 dof 混进失焦区
      colorSum += 0.2 * mix(cached, ground, dof * kSharpSoften);
    }
  }

  // 5) 失焦区：模糊地面 + 和亮片同一套着色的失焦圆斑（各片的光相加）；
  //    外圈（edge 越大）把圆斑放大变软，同时用柔光层（kGlowMix）把整片光斑再糊一层
  if (dof > 0.01) {
    vec3 spots = defocusSprites(s, t, d0, pix, ground, dof, edge);
    if (edge > 0.01) {
      spots = mix(spots, edgeGlow(s, t, pix), edge * kGlowMix);
    }
    colorSum = mix(colorSum, ground * kDefBg + spots, dof);
  }

  // 6) 收尾：曝光 → 暗角 → ACES → 胶片颗粒 → 中间调提亮 → sRGB
  vec3 hdr = colorSum * kExposure;
  vec2 cd = uv - vec2(0.5);
  hdr *= 1.0 - dot(cd, cd) * 0.11;
  vec3 ldr = acesToneMap(hdr);
  ldr = applyFilmGrain(ldr, uv, res);
  ldr = clamp(mix(ldr, pow(max(ldr, vec3(0.0)), vec3(0.86)), 0.48), 0.0, 1.0);
  vec3 srgb = linearToSrgb(ldr);

  float dim = render_info.uEnv.x > 0.5 ? 0.72 : 1.0;
  frag_color = vec4(clamp(srgb * dim, 0.0, 1.0), 1.0);
}

