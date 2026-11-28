#version 460 core

// 播放页歌曲图内容『雨幕』：把当前歌曲图当作"窗外的景色"，在玻璃上画一层雨水 ——
// 看起来像隔着一扇挂满雨水的窗子看那张图片。
//
// 水全部是**算出来的**（没有贴图、不占额外显存），分三种画法：
//   1) 挂着的水珠（两层不同大小的格子 + 一层细密的雾珠）：水珠略微拉成椭圆，珠子里的景色
//      被压小并倒过来；亮部是左上一个小小的反光点 + 下缘内圈一道窄亮弧，右下缘再压一点点暗 ——
//      整圈描暗边就是气泡的观感，所以只给一侧；这几层也在**很慢地往下渗**（每秒一个像素量级）；
//   2) 往下滑的水珠（两层不同列宽）：本体是下水滴形（下方圆、上方收窄），身后只拖一条
//      **很细**的水痕（中间留一段空，大圆头连着同样宽的尾巴就是蝌蚪）；路径绝大多数接近
//      竖直、只偶尔横向错开一小段，快慢也差得开 —— 有的一路直冲，有的慢慢挪；
//      水痕上散着几颗没被带走的小水珠；
//   3) 停在玻璃上的水路（一层，不随时间动）：与水痕同一套粗细，只是速度是 0 —— 玻璃上
//      已经流过、现在不动的那些接近竖直的水线，一直在把下面的图横向折一下；
//   4) 背景模糊：`uFog` 是主程序预先模糊好的同一张图，按一块低频的"雾气场"不均匀地混进来
//      —— 玻璃被雨水打糊了，只有水珠 / 水痕里那一小块细节还是清楚的。
// 最后叠一层水汽：整幅画往冷色靠一点、边缘压暗（玻璃上的一层薄雾），夜间更明显。
//
// 水本身几乎不着色：真实的水在亮底上几乎看不见，只在细节被折弯、反光点闪一下的时候才"在"。
// 所以折射偏移给得足、颜色改动给得很小（偏蓝几个百分点），否则整片水看起来像划痕。
//
// 尺寸按像素算，再跟着图标盒子缩放（见 `main` 里的 `dropScale`）：200px 的小图标与 600px 的
// 大图标看起来密度差不多，不会一边被几颗大水珠占满、一边变成一层噪点。
//
// 动的只有玻璃上的水，图片本身不位移 —— 所以看起来是"水在窗玻璃上流"，而不是"图片在抖"。
//
// uniform 约定（主程序每帧填充，成员名不能改）：
//   uParams    = (目标宽, 目标高, 时间秒, 速度)
//   uEnv       = (是否夜间, …, …, …)
//   uCoverInfo = (纹理宽, 纹理高, 原图宽高比, 是否有封面)
//   uRain      = x 是雨的浓淡倍率（1 = 基准，插件在 args 里声明；0 = 不下雨，只剩暗角）
// 纹理：uniform sampler2D uCover（当前歌曲图；没有封面时是 1×1 透明占位）
//       uniform sampler2D uFog（同一张图预先模糊过的版本，用来做玻璃上的水汽）
uniform MusicxxRenderInfo {
  vec4 uParams;
  vec4 uEnv;
  vec4 uCoverInfo;
  vec4 uRain;
} render_info;

uniform sampler2D uCover;
uniform sampler2D uFog;

layout(location = 0) out vec4 frag_color;

// 挂着的水珠：两层格子的边长（像素）—— 小水珠铺底、中水珠做主体
//
// 格子再大一级就是半径二十来像素的“大水珠”，它对不上玻璃的尺度：看着是一颗颗贴上去的
// 气泡、跟雾和水痕不融合，速度慢下来更显突兀，所以不画那一层。
const float kBeadCellSmall = 17.0;
const float kBeadCellMid = 37.0;

// 挂着的水珠也在很慢地往下渗（每秒挪多少像素，乘图标缩放）。
// 整层平移：珠子是按格子生成的，平移一个格子就无缝接回，不会跳珠。几层速度不同，
// 叠起来就是“一层层慢慢凝下去”的感觉；全部定死不动反而像贴图。
const float kDewDrift = 1.2;
const float kBeadDriftSmall = 0.9;
const float kBeadDriftMid = 0.55;

// 一格留下水珠的比例：哈希落在这条线以下的格子空着，水珠才不会排成整齐的网格
const float kBeadKeep = 0.55;

// 水珠半径占格子的比例范围
const float kBeadRadiusMin = 0.10;
const float kBeadRadiusMax = 0.28;

// 水珠的透镜强度：边缘处的采样位置要挪多远（>1 时水珠里看到的是压小并倒过来的景象）
const float kBeadLens = 1.5;

// 往下滑的水珠：两层列宽（像素）与基准滑动速度（每秒走过多少个屏幕高度）
const float kSlideColumnsA = 63.0;
const float kSlideSpeedA = 0.05;
const float kSlideColumnsB = 37.0;
const float kSlideSpeedB = 0.14;

// 水珠身后那一段水痕最长多少像素（够细就不显胖，长一点才像参考图里那种淌过的路）
const float kSlideTrail = 170.0;

// 水痕的横向折射强度：带内的景色按"圆柱透镜"反过来取（采样位置会跑出带外，弯折才看得出来）
const float kTrailLens = 2.8;

// 水痕上残留的小水珠的间距（像素，会跟着图标大小缩放）
const float kSlideResidueSpacing = 32.0;

// 停在玻璃上的水路：列宽（像素）与横向折射强度
const float kStreakColumns = 53.0;
const float kStreakLens = 3.4;

// 水流方向的摆幅范围：曲率很小，绝大多数水痕接近竖直
// （下标 A / B 是两层下滑水珠，见 `slideLayer`）

/// 稳定随机向量：同样的格子坐标永远得到同样的值（要随时间变，就把时间加进坐标）
///
/// `sin` 的输入取得很大，是为了让相邻格子之间完全不相关（哈希的常见写法）。
vec2 hash22(vec2 p) {
  p = vec2(dot(p, vec2(127.1, 311.7)), dot(p, vec2(269.5, 183.3)));
  return fract(sin(p) * 43758.5453);
}

/// 一层挂着的水珠：返回 (折射偏移 x, 折射偏移 y, 高光亮度, 覆盖度)
///
/// 一格一颗水珠：中心、大小与椭圆的长宽都由哈希决定，格子其余地方是干的玻璃。水珠里的
/// 采样位置沿半径朝反方向挪 —— 于是珠子里的景色被压小并倒过来，这是球面水滴最显眼的特征，
/// 也是它和"画一个圆点"的区别。
/// [lightScale] 是反光的强弱：细密的雾珠只要一点点，否则整片看起来像一堆气泡。
vec4 beadLayer(vec2 p, float cell, float seed, float lightScale) {
  vec2 cellCoord = floor(p / cell);
  vec2 rnd = hash22(cellCoord + seed);
  // 中心在格子里随机偏一点（偏太多会压到隔壁格子的水珠上）
  vec2 center = (cellCoord + 0.5 + (rnd - 0.5) * 0.34) * cell;
  // 空着的格子把半径压成 0（比分支便宜，也不会在水珠之间留下跳变）
  float keep = step(kBeadKeep, rnd.x);
  float radius = mix(kBeadRadiusMin, kBeadRadiusMax, rnd.y) * cell * keep;
  // 水珠不是正圆：横向 / 纵向各给一点随机拉伸（水滴挂在玻璃上大多略扁或略长）
  vec2 stretch = vec2(mix(0.86, 1.14, fract(rnd.x * 7.3)),
                      mix(0.92, 1.28, fract(rnd.y * 5.1)));
  vec2 delta = (p - center) / stretch;
  float dist = length(delta);
  if (radius < 0.5 || dist > radius) {
    return vec4(0.0);
  }
  // inner：0 = 水珠中心，1 = 水珠边缘
  float inner = dist / radius;
  vec2 dir = delta / max(dist, 0.001);
  // 透镜：越靠边缘挪得越多，方向与半径相反（景色在水珠里压小并倒过来）
  vec2 offset = -dir * inner * radius * kBeadLens * stretch;
  // 反光点：小而亮，偏左上（光源方向）
  float spec = 1.0 - smoothstep(
      0.0, 0.20, length(delta - vec2(-0.26, -0.32) * radius));
  // 下缘内圈的窄亮弧：光穿过水珠聚在底部，这一道是"水"和"气泡"的分界
  float crescent = smoothstep(0.62, 0.94, inner) *
      clamp(dir.y, 0.0, 1.0) * (1.0 - smoothstep(0.94, 1.0, inner));
  // 右下缘一线暗边（很淡：整圈压暗就是气泡的观感了）
  float rim = smoothstep(0.88, 1.0, inner) *
      clamp(dot(dir, vec2(0.45, 0.89)), 0.0, 1.0);
  float light = (spec * 0.92 + crescent * 0.26 - rim * 0.10) * lightScale;
  // 边缘淡出：水珠边界不能是一条硬边
  float coverage = 1.0 - smoothstep(0.82, 1.0, inner);
  return vec4(offset, light * coverage, coverage);
}

/// 一层往下滑的水珠：返回 (折射偏移 x, 折射偏移 y, 高光亮度, 覆盖度)
///
/// 一列一颗水珠：`head` 是它的纵向位置（像素，y 向下），随时间往下走，走出画面后
/// 从顶上再来一颗（`fract` 回绕，不需要记状态）。本体是下水滴形（下方圆、上方收窄），
/// 身后只拖一小段很细的水痕，中间留一小段空；水痕上再散几颗没被带走的小水珠。
/// [scale] 是尺寸倍率（跟着图标盒子缩放，见 `main` 里的 `dropScale`）。
vec4 slideLayer(vec2 p, vec2 res, float columns, float speed, float t, float seed,
                float scale) {
  float col = floor(p.x / columns);
  vec2 rnd = hash22(vec2(col + seed, seed * 1.7 + 9.3));
  // 水珠半径（像素）
  float headRadius = columns * mix(0.10, 0.16, rnd.y);
  // 滑过的总路程：上下各留一段，水珠进出画面都不截断
  float trailLength = kSlideTrail * scale;
  float travel = res.y + trailLength + 120.0;
  // 快慢差得开：有的几乎只是慢慢挪，有的一路直冲（参考图里两者都有）
  float speedFactor = mix(0.35, 2.1, fract(rnd.y * 5.1));
  float head = fract(rnd.x + t * speed * speedFactor) * travel -
      (trailLength + 60.0);
  // 路径：绝大多数接近竖直，少数带一点弯；再叠一小段一小段的横向错位
  // （水珠在玻璃上走走停停，停一下错开一点，不会一路左右扭）
  float bend = mix(0.06, 0.45, fract(rnd.x * 11.7));
  float bendFreq = mix(0.012, 0.038, fract(rnd.y * 7.7));
  float curve = sin(p.y * bendFreq + rnd.x * 6.2831) * headRadius * bend;
  float stepLen = mix(34.0, 72.0, fract(rnd.y * 3.3)) * scale;
  float stepShift =
      (hash22(vec2(col + seed * 1.3, floor(p.y / max(stepLen, 1.0)))).x - 0.5) *
      headRadius * 0.5;
  float centerX = (col + 0.5 + (rnd.y - 0.5) * 0.55) * columns + curve + stepShift;
  float dx = p.x - centerX;
  // up > 0 表示这个像素在水珠上方（水痕那一侧）
  float up = head - p.y;

  // 本体：下水滴形 —— 上方收窄到 55%，下方是圆的
  float ny = (p.y - head) / (headRadius * 1.20);
  float halfWide = headRadius * mix(0.55, 1.0, smoothstep(-1.0, 0.10, ny));
  vec2 bodySpace = vec2(dx / max(halfWide, 0.001), ny);
  float bodyDist = length(bodySpace);
  float bodyMask = 1.0 - smoothstep(0.80, 1.0, bodyDist);

  // 水痕：很细的一条湿线，与水珠之间留一段空（gap），免得连成蝌蚪的尾巴
  float gap = headRadius * 1.30;
  float span = max(trailLength * mix(0.30, 1.50, fract(rnd.x * 4.3)), 1.0);
  float along = clamp((up - gap) / span, 0.0, 1.0);
  float halfTrail = max(
      headRadius * mix(0.24, 0.36, fract(rnd.y * 9.1)) * (1.0 - 0.35 * along), 0.001);
  // 边缘的淡出范围给得窄：折射量要在整条带子里都保持满额，否则中间几乎挪不动
  float trailMask = step(gap, up) * (1.0 - smoothstep(0.55, 1.0, along)) *
      (1.0 - smoothstep(0.62, 1.0, abs(dx) / halfTrail));

  // 水痕上残留的小水珠：每段一颗，只算当前像素落在的那一段
  float segLen = kSlideResidueSpacing * scale;
  float segUp = up - gap;
  float seg = floor(segUp / max(segLen, 1.0));
  vec2 rndSeg = hash22(vec2(col * 3.7 + seg, seed + seg * 1.9));
  float beadR = mix(0.8, 1.8, rndSeg.y) * scale;
  float beadX = centerX + (rndSeg.x - 0.5) * halfTrail * 1.4;
  float beadY = head - gap - (seg + 0.2 + 0.6 * rndSeg.y) * segLen;
  vec2 beadDelta = vec2(p.x - beadX, p.y - beadY);
  float beadDist = length(beadDelta);
  float beadMask = (1.0 - smoothstep(0.70, 1.0, beadDist / max(beadR, 0.1))) *
      step(0.0, segUp) * (1.0 - smoothstep(0.45, 1.0, along));

  float coverage = clamp(max(max(bodyMask, trailMask), beadMask * 0.9), 0.0, 1.0);

  // 折射：本体按水珠的透镜做法，水痕按圆柱透镜（只横向拉开），残留水珠同本体
  float bodyPix = length(vec2(dx, p.y - head));
  vec2 bodyOffset = -vec2(dx, p.y - head) / max(bodyPix, 0.001) *
      min(bodyPix, headRadius) * kBeadLens * 0.8;
  vec2 trailOffset = vec2(-dx * kTrailLens, 0.0) * trailMask;
  vec2 beadOffset = -beadDelta / max(beadDist, 0.001) * min(beadDist, beadR) *
      kBeadLens * beadMask;
  vec2 offset = bodyOffset * bodyMask + trailOffset + beadOffset;

  // 光：本体左上小反光点 + 下缘亮弧 + 外缘暗边；水痕几乎不发光，只在迎光那侧亮一线
  float spec = 1.0 - smoothstep(
      0.0, 0.35, length(bodySpace - vec2(-0.28, -0.32)));
  float crescent = smoothstep(0.45, 0.88, bodyDist) *
      clamp(ny, 0.0, 1.0) * bodyMask;
  float rim = smoothstep(0.88, 1.0, bodyDist) * bodyMask;
  float sheen = trailMask * (0.07 * smoothstep(0.0, 0.85, -dx / halfTrail) - 0.02);
  float residue = beadMask * 0.22;
  float light = spec * 0.90 + crescent * 0.24 - rim * 0.16 + sheen + residue;
  return vec4(offset, light, coverage);
}

/// 停在玻璃上的水路（不随时间动）：返回 (折射偏移 x, 折射偏移 y, 高光亮度, 覆盖度)
///
/// 一道几乎竖直、微微弯的细水膜，没有水珠头，只把下面的景色横向折一下；两端淡出，
/// 看起来是"水已经从这里流过去了"。水痕的扭曲感主要靠这一层，单独的水珠只会闪，不会折。
vec4 streakLayer(vec2 p, vec2 res, float columns, float seed, float scale) {
  float col = floor(p.x / columns);
  vec2 rnd = hash22(vec2(col + seed, seed * 3.1 + 2.7));
  float halfWidth = mix(1.6, 4.2, rnd.y) * scale;
  // 这道水路的起止（像素 y）：起点露在画面外也行，两端都会淡出
  float top = (rnd.x * 1.4 - 0.2) * res.y;
  float length = res.y * mix(0.25, 0.90, fract(rnd.y * 5.3));
  // 水路也以接近竖直为主，只有很轻的弯
  float bend = mix(0.10, 0.42, fract(rnd.y * 4.7));
  float curve = sin(p.y * mix(0.012, 0.030, fract(rnd.x * 6.1)) + rnd.x * 6.2831) *
      halfWidth * bend * 4.0;
  float centerX = (col + 0.5 + (rnd.y - 0.5) * 0.6) * columns + curve;
  float dx = p.x - centerX;
  // 沿水路的位置（0 = 起点，length = 终点）
  float dy = p.y - top;
  if (dy < 0.0 || dy > length) {
    return vec4(0.0);
  }
  // 两端各淡出十几个像素
  float fade = smoothstep(0.0, 14.0 * scale, dy) *
      smoothstep(0.0, 14.0 * scale, length - dy);
  float mask = fade * (1.0 - smoothstep(0.55, 1.0, abs(dx) / halfWidth));
  if (mask < 0.002) {
    return vec4(0.0);
  }
  vec2 offset = vec2(-dx * kStreakLens, 0.0) * mask;
  // 迎光那侧亮一线，中间几乎不动色
  float light = mask * (0.07 * smoothstep(0.0, 0.85, -dx / halfWidth) - 0.02);
  return vec4(offset, light, mask * 0.9);
}

void main() {
  vec2 res = max(render_info.uParams.xy, vec2(1.0));
  float t = render_info.uParams.z * max(render_info.uParams.w, 0.0001);
  // 像素坐标（y 向下）：水珠大小先按像素定，再乘下面那个 `dropScale`
  vec2 p = gl_FragCoord.xy;
  float rain = clamp(render_info.uRain.x, 0.0, 2.0);
  float night = render_info.uEnv.x > 0.5 ? 1.0 : 0.0;

  // 一共六层水：两层挂着的水珠 + 一层细雾珠 + 两层下滑的水珠 + 一层停在玻璃上的水路
  //
  // 尺寸跟着图标盒子缩放：200px 的小图标与 600px 的大图标上看到的密度差不多
  // （不缩放时小图标会被几颗大水珠占满，大图标又像一层噪点）
  float dropScale = clamp(min(res.x, res.y) / 320.0, 0.55, 1.6);
  vec4 beadsSmall = beadLayer(
      p - vec2(0.0, t * kBeadDriftSmall * dropScale), kBeadCellSmall * dropScale, 3.0, 1.0);
  vec4 beadsMid = beadLayer(
      p - vec2(0.0, t * kBeadDriftMid * dropScale), kBeadCellMid * dropScale, 17.0, 1.0);
  // 细密的雾珠：尺寸与反光都给得很小，只给玻璃一层"结露"的质感（渗得稍快一点）
  vec4 dew = beadLayer(
      p - vec2(0.0, t * kDewDrift * dropScale), 11.0 * dropScale, 131.0, 0.30);
  vec4 slideSlow = slideLayer(
      p, res, kSlideColumnsA * dropScale, kSlideSpeedA, t, 5.0, dropScale);
  vec4 slideFast = slideLayer(
      p, res, kSlideColumnsB * dropScale, kSlideSpeedB, t, 37.0, dropScale);
  vec4 streak = streakLayer(
      p, res, kStreakColumns * dropScale, 61.0, dropScale);

  // 覆盖度取最大值（都是水，叠在一起还是水）；偏移与高光按各自覆盖度加权，
  // 重叠的地方不会叠成两倍位移。`uRain` 连覆盖度一起缩：写 0 就是干玻璃。
  float rainOn = clamp(rain, 0.0, 1.0);
  float wet = clamp(
          max(max(max(beadsSmall.w, beadsMid.w), max(slideSlow.w, slideFast.w)),
              max(streak.w, dew.w)),
          0.0, 1.0) *
      rainOn;
  vec2 offset = (beadsSmall.xy * beadsSmall.w + beadsMid.xy * beadsMid.w +
                 dew.xy * dew.w + slideSlow.xy * slideSlow.w +
                 slideFast.xy * slideFast.w + streak.xy * streak.w) * rain;
  float light = (beadsSmall.z + beadsMid.z + dew.z + slideSlow.z +
                 slideFast.z + streak.z) * rain;

  // 铺满（cover）：屏幕坐标 → 纹理坐标，**逐分量相除**
  // （写成相乘在屏幕与纹理横竖比不同时会把画面拉伸变形）
  vec2 texSize = max(render_info.uCoverInfo.xy, vec2(1.0));
  float fill = max(res.x / texSize.x, res.y / texSize.y);
  vec2 uvStep = res / (texSize * fill);
  vec2 dryUV = (p / res - 0.5) * uvStep + 0.5;
  vec2 wetUV = ((p + offset) / res - 0.5) * uvStep + 0.5;
  // 偏移之后可能越出纹理：镜像折回（用 clamp 会在边缘拉出一圈条纹）
  wetUV = 1.0 - abs(fract(wetUV * 0.5) * 2.0 - 1.0);

  // 干玻璃：`uFog` 是主程序预先模糊过的同一张图（在 args 里声明 texture 的 blur），
  // 拿它做玻璃上的水汽 —— 而且糊得不均匀：有的地方雾厚、有的地方还能看清。
  // 水珠与水痕本身是一枚透镜，里面的景色用清晰的纹理，反而比周围更清楚。
  vec3 sharpDry = texture(uCover, clamp(dryUV, 0.0, 1.0)).rgb;
  vec3 fogDry = texture(uFog, clamp(dryUV, 0.0, 1.0)).rgb;
  // 低频的"雾厚薄"（三块不同频率的行波叠在一起，比哈希格子平滑、不会成块）
  float fogField = 0.5 + 0.5 *
      sin(p.x * 0.013 + sin(p.y * 0.008) * 2.4) *
      sin(p.y * 0.010 - p.x * 0.004 + 1.7);
  fogField = clamp(fogField * (0.85 + 0.15 * sin(p.y * 0.043 + p.x * 0.017)),
                   0.0, 1.0);
  float fogAmount =
      mix(0.45, 1.00, fogField) * (1.0 - 0.70 * wet) * clamp(rain, 0.0, 1.0);
  vec3 dry = mix(sharpDry, fogDry, fogAmount);

  // 水上的景色：取折射后的位置（清晰的那张，水珠里看得更清）
  vec3 throughWater = texture(uCover, wetUV).rgb;
  throughWater *= vec3(0.975, 0.99, 1.005);
  vec3 color = mix(dry, throughWater, wet);
  color += light;

  // 水汽：往冷色靠一点、提一点灰（玻璃上的薄雾），夜间更重
  float luma = dot(color, vec3(0.299, 0.587, 0.114));
  vec3 mist = vec3(0.66, 0.75, 0.86) * (0.35 + 0.30 * luma);
  color = mix(color, mist, (0.05 + 0.05 * night) * rain);

  // 夜间压暗一点，水珠的高光更显眼
  color *= mix(1.0, 0.90, night);

  // 很轻的暗角：把视线收在歌曲图中间
  color *= 1.0 - 0.16 * smoothstep(0.30, 1.05, length(p / res - 0.5));

  // 没有封面：输出透明，让应用画的默认图 / 回退图透出来（不要靠采样到的颜色猜）
  float coverOn = render_info.uCoverInfo.w > 0.5 ? 1.0 : 0.0;
  frag_color = vec4(max(color, vec3(0.0)), coverOn);
}
