#version 460 core

// 播放页背景『倒影』（示例封面背景 · 模式四）：当前歌曲封面装在一个立着的方形相框里，
// 相框由底下的木支架撑在地面上，深色反光地板映出相框与支架的倒影。
//
// 视角与手势：
//   · 默认相机在相框左前方 30°（yaw = -30°）、略向下看（仰角 6°）；
//   · 横向拖动：`uDrag.x` 是累计横向拖动 ÷ 画面宽（向右为正），拖一屏宽转 120°，
//     可以连续绕相框转（`x` 不夹）；向右拖 = 抓住相框向右转（相机往左绕）。
//   · 纵向拖动：`uDrag.y` 是累计纵向拖动 ÷ 画面高（向下为正，背景手势块已夹在 -1..1），
//     乘 5 后经 `v / (1 + |v|)` 压到 ±5/6，再乘 18°：满拖动时上下各偏 15°，
//     中间灵敏、靠边界逐渐变缓，到边界后反向拖立刻回来；
//     向下拖 = 从更高处往下看，向上拖 = 从更低处往上看。
//
// 场景（世界坐标：x 向右、y 向上、z 朝观众；相框中心在原点）：
//   · 相框外方 1.0、厚 0.072，边框宽 0.085（开口半宽 0.415），封面凹进开口里 0.018；
//     正面是木纹边框（内外斜边 + 内侧一圈金色细条），侧面 / 背面是较暗的木料与背板；
//   · 支撑架：地板上一块底板 + 相框背后左右两条木腿；
//   · 地面：y = -0.86 的反光地板，用一次反射光线画出相框与支架的倒影，
//     叠加柔和接触阴影；视线接近地平线时和背景柔化过渡；
//   · 背景：封面绘制色压暗后的影棚渐变 + 相框后方的柔光 + 轻微暗角。
//
// 写法限制（与其它背景一致）：一份源码要过所有后端（GLES 后端翻译成 GLSL ES 1.00）——
// 只用浮点版内置函数、循环上界写常量、不用运行期下标取 uniform、不定义常量数组。
//
// uniform 约定（主程序每帧填充，成员名不能改）：
//   uParams    = (目标宽, 目标高, 时间秒, 速度)
//   uEnv       = (是否夜间, 是否有封面配色, 是否有频谱数据, 保留)
//   uCoverInfo = (纹理宽, 纹理高, 原图宽高比, 是否有封面)
//   uDrag      = 值作用域里的可写值 orbit：(累计横向拖动 ÷ 画面宽, 累计纵向拖动 ÷ 画面高, 正在拖动, 0)
//   uBg        = 封面绘制色 0（影棚高光色，夜间由主程序取色时已换算好）
//   uBg2       = 封面绘制色 1（影棚暗部色）
// 纹理：uniform sampler2D uCover（当前歌曲封面，正方形裁剪；没有封面时是 1×1 透明占位纹理）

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

// 相框几何
const float kHalf = 0.5;
const float kBorder = 0.085;
const float kInner = 0.415;          // kHalf - kBorder
const float kHalfT = 0.036;          // 相框厚度的一半
const float kPhotoZ = 0.018;         // 封面所在平面（比正面凹进去 0.018）
const float kFloorY = -0.86;

// 支撑架：底板 + 左右两条腿（木头）
const float kBaseHalfX = 0.30;
const float kBaseY0 = -0.86;
const float kBaseY1 = -0.816;
const float kBaseZ0 = -0.23;
const float kBaseZ1 = 0.13;
const float kLegX0 = 0.185;
const float kLegX1 = 0.255;
const float kLegY0 = -0.816;
const float kLegY1 = -0.45;
const float kLegZ0 = -0.13;
const float kLegZ1 = -0.036;

// 相机：竖直视场约 53°（焦距因子 2.0）；横屏按相框占画面高 42% 取距离，
// 竖屏按相框占画面宽 62% 取距离（远一点才装得下整个相框与地面倒影）
const float kFocal = 2.0;
const float kFrameHeightShare = 0.42;
const float kFrameWidthShare = 0.62;
const float kMinAspect = 0.42;

// 灯光方向：左上前方（长度已接近 1）
const vec3 kLightDir = vec3(-0.46, 0.72, 0.52);

/// 长方体求交（轴对齐）：返回是否命中，tHit 是进入面的距离，nrm 是进入面法线
bool hitBox(vec3 ro, vec3 rd, vec3 bmin, vec3 bmax, out float tHit, out vec3 nrm) {
  vec3 d = rd;
  if (abs(d.x) < 0.000001) {
    d.x = 0.000001;
  }
  if (abs(d.y) < 0.000001) {
    d.y = 0.000001;
  }
  if (abs(d.z) < 0.000001) {
    d.z = 0.000001;
  }
  vec3 inv = 1.0 / d;
  vec3 t0 = (bmin - ro) * inv;
  vec3 t1 = (bmax - ro) * inv;
  vec3 tminv = min(t0, t1);
  vec3 tmaxv = max(t0, t1);
  float tNear = max(max(tminv.x, tminv.y), tminv.z);
  float tFar = min(min(tmaxv.x, tmaxv.y), tmaxv.z);
  if (tFar < max(tNear, 0.0) || tNear < 0.0001) {
    tHit = 0.0;
    nrm = vec3(0.0, 0.0, 1.0);
    return false;
  }
  tHit = tNear;
  if (tNear == tminv.x) {
    nrm = vec3(d.x > 0.0 ? -1.0 : 1.0, 0.0, 0.0);
  } else if (tNear == tminv.y) {
    nrm = vec3(0.0, d.y > 0.0 ? -1.0 : 1.0, 0.0);
  } else {
    nrm = vec3(0.0, 0.0, d.z > 0.0 ? -1.0 : 1.0);
  }
  return true;
}

/// 穿过相框正面开口后的命中：先撞到哪面内壁 / 封面平面
void openingHit(vec3 ro, vec3 rd, out float tHit, out float mat, out vec3 nrm) {
  tHit = 1e9;
  mat = 0.0;
  nrm = vec3(0.0, 0.0, 1.0);

  // 封面平面
  if (rd.z < -0.00001) {
    float tPhoto = (kPhotoZ - ro.z) / rd.z;
    if (tPhoto > 0.0001) {
      vec3 p = ro + rd * tPhoto;
      if (abs(p.x) < kInner && abs(p.y) < kInner) {
        tHit = tPhoto;
        mat = 4.0;
        nrm = vec3(0.0, 0.0, 1.0);
      }
    }
  }

  // 开口四面的内壁（从开口里往边上看时能看到的厚度）
  float t;
  vec3 p;
  if (rd.x > 0.00001) {
    t = (kInner - ro.x) / rd.x;
    if (t > 0.0001 && t < tHit) {
      p = ro + rd * t;
      if (p.z <= kHalfT && p.z >= kPhotoZ && abs(p.y) <= kInner) {
        tHit = t;
        mat = 3.0;
        nrm = vec3(-1.0, 0.0, 0.0);
      }
    }
  } else if (rd.x < -0.00001) {
    t = (-kInner - ro.x) / rd.x;
    if (t > 0.0001 && t < tHit) {
      p = ro + rd * t;
      if (p.z <= kHalfT && p.z >= kPhotoZ && abs(p.y) <= kInner) {
        tHit = t;
        mat = 3.0;
        nrm = vec3(1.0, 0.0, 0.0);
      }
    }
  }
  if (rd.y > 0.00001) {
    t = (kInner - ro.y) / rd.y;
    if (t > 0.0001 && t < tHit) {
      p = ro + rd * t;
      if (p.z <= kHalfT && p.z >= kPhotoZ && abs(p.x) <= kInner) {
        tHit = t;
        mat = 3.0;
        nrm = vec3(0.0, -1.0, 0.0);
      }
    }
  } else if (rd.y < -0.00001) {
    t = (-kInner - ro.y) / rd.y;
    if (t > 0.0001 && t < tHit) {
      p = ro + rd * t;
      if (p.z <= kHalfT && p.z >= kPhotoZ && abs(p.x) <= kInner) {
        tHit = t;
        mat = 3.0;
        nrm = vec3(0.0, 1.0, 0.0);
      }
    }
  }
}

// 材质编号
//   1 相框正面  2 相框侧面 / 背面  3 开口内壁  4 封面  5 支撑架木料  6 地面（只在 main 里用）
void traceGeometry(vec3 ro, vec3 rd, out float tHit, out float mat, out vec3 nrm) {
  tHit = 1e9;
  mat = 0.0;
  nrm = vec3(0.0, 0.0, 1.0);

  float tb;
  vec3 nb;

  // 相框外盒
  if (hitBox(ro, rd,
      vec3(-kHalf, -kHalf, -kHalfT), vec3(kHalf, kHalf, kHalfT), tb, nb)) {
    vec3 pf = ro + rd * tb;
    if (nb.z > 0.5 && abs(pf.x) < kInner && abs(pf.y) < kInner) {
      // 从正面开口看进去：继续找内壁或封面
      float to;
      float mo;
      vec3 no;
      openingHit(ro, rd, to, mo, no);
      if (mo > 0.5 && to < tHit) {
        tHit = to;
        mat = mo;
        nrm = no;
      }
    } else if (tb < tHit) {
      tHit = tb;
      if (nb.z > 0.5) {
        mat = 1.0;
        nrm = vec3(0.0, 0.0, 1.0);
      } else {
        mat = 2.0;
        nrm = nb;
      }
    }
  }

  // 底板
  if (hitBox(ro, rd,
      vec3(-kBaseHalfX, kBaseY0, kBaseZ0), vec3(kBaseHalfX, kBaseY1, kBaseZ1), tb, nb)) {
    if (tb < tHit) {
      tHit = tb;
      mat = 5.0;
      nrm = nb;
    }
  }
  // 左腿
  if (hitBox(ro, rd,
      vec3(-kLegX1, kLegY0, kLegZ0), vec3(-kLegX0, kLegY1, kLegZ1), tb, nb)) {
    if (tb < tHit) {
      tHit = tb;
      mat = 5.0;
      nrm = nb;
    }
  }
  // 右腿
  if (hitBox(ro, rd,
      vec3(kLegX0, kLegY0, kLegZ0), vec3(kLegX1, kLegY1, kLegZ1), tb, nb)) {
    if (tb < tHit) {
      tHit = tb;
      mat = 5.0;
      nrm = nb;
    }
  }
}

/// 木纹底色（p 为物体上的位置，seed 让不同木件纹路错开）
vec3 woodColor(vec3 p, float seed) {
  float grain = sin(p.y * 46.0 + sin(p.x * 9.0 + seed) * 2.2);
  float fine = sin(p.y * 127.0 + p.x * 21.0 + seed * 3.0);
  vec3 base = vec3(0.255, 0.162, 0.092);
  return base * (0.86 + 0.14 * grain + 0.05 * fine);
}

/// 一盏方向光 + 环境光的着色
vec3 applyLight(vec3 base, vec3 n, vec3 rd, float ambient, float spec, float shininess) {
  float ndl = max(dot(n, kLightDir), 0.0);
  vec3 h = normalize(kLightDir - rd);
  float ndh = max(dot(n, h), 0.0);
  vec3 col = base * (ambient + (1.0 - ambient) * ndl);
  col += vec3(1.0, 0.95, 0.86) * spec * pow(ndh, shininess);
  return col;
}

/// 给一个几何命中着色（地面在 main 里单独处理）
vec3 shadeGeometry(vec3 ro, vec3 rd, float t, float mat, vec3 n, float coverOn) {
  vec3 p = ro + rd * t;

  if (mat < 1.5) {
    // 相框正面：木纹 + 内外斜边 + 内侧金色细条
    float ax = abs(p.x);
    float ay = abs(p.y);
    float q = max(ax, ay);
    float u = clamp((q - kInner) / kBorder, 0.0, 1.0);
    float innerSlope = 1.0 - smoothstep(0.0, 0.18, u);
    float outerSlope = smoothstep(0.82, 1.0, u);
    float slope = (innerSlope - outerSlope) * 1.55;
    vec2 dir;
    if (ax >= ay) {
      dir = vec2(p.x >= 0.0 ? 1.0 : -1.0, 0.0);
    } else {
      dir = vec2(0.0, p.y >= 0.0 ? 1.0 : -1.0);
    }
    n = normalize(vec3(-slope * dir.x, -slope * dir.y, 1.0));

    float band = smoothstep(0.11, 0.15, u) * (1.0 - smoothstep(0.19, 0.24, u));
    vec3 base = mix(woodColor(p, 0.7), vec3(0.72, 0.57, 0.31), band);
    float spec = mix(0.06, 0.55, band);
    float shininess = mix(18.0, 46.0, band);
    vec3 col = applyLight(base, n, rd, 0.36, spec, shininess);
    // 外沿压暗一点，让边框看起来有厚度
    col *= mix(0.90, 1.02, 1.0 - smoothstep(0.82, 1.0, u));
    return col;
  }

  if (mat < 2.5) {
    // 相框侧面 / 背面
    if (n.z < -0.5) {
      // 背面：深色背板，四周留一圈木框色
      vec3 back = vec3(0.058, 0.050, 0.044);
      float edge = max(abs(p.x), abs(p.y));
      float rim = smoothstep(kHalf - 0.085, kHalf - 0.075, edge);
      vec3 base = mix(back, woodColor(p, 2.1) * 0.62, rim);
      return applyLight(base, n, rd, 0.46, 0.02, 8.0);
    }
    vec3 base = woodColor(p, 1.3) * 0.82;
    return applyLight(base, n, rd, 0.32, 0.04, 16.0);
  }

  if (mat < 3.5) {
    // 开口内壁：深色木料，越靠里越暗一点
    vec3 base = vec3(0.115, 0.072, 0.042);
    base *= mix(0.62, 1.0, clamp((p.z - kPhotoZ) / (kHalfT - kPhotoZ), 0.0, 1.0));
    return applyLight(base, n, rd, 0.22, 0.03, 12.0);
  }

  if (mat < 4.5) {
    // 封面（开口内）：有封面就采样方形裁好的封面，没有就用封面主色渐变占位
    vec2 uv = vec2(
        0.5 + p.x / (2.0 * kInner),
        0.5 - p.y / (2.0 * kInner));
    uv = clamp(uv, 0.0, 1.0);
    vec3 img;
    if (coverOn > 0.5) {
      img = texture(uCover, uv).rgb;
    } else {
      float g = clamp(uv.y * 0.85 + (uv.x - 0.5) * 0.15, 0.0, 1.0);
      img = mix(render_info.uBg2.rgb * 0.58, render_info.uBg.rgb * 0.92, g);
      img += vec3(0.04) * sin((uv.x + uv.y) * 26.0);
    }
    // 开口边缘压一圈柔和阴影
    float edge = kInner - max(abs(p.x), abs(p.y));
    img *= mix(0.52, 1.0, smoothstep(0.0, 0.045, edge));
    // 封面玻璃上的一点高光与斜向柔光
    vec3 h = normalize(kLightDir - rd);
    float gloss = pow(max(h.z, 0.0), 48.0) * 0.16;
    float sweep = smoothstep(0.35, 0.68, uv.x * 0.6 + uv.y * 0.4) * 0.03;
    img += vec3(1.0, 0.98, 0.94) * (gloss + sweep);
    return img;
  }

  if (mat < 5.5) {
    // 支撑架木料：比相框稍暗，靠近地面再压一点
    vec3 base = woodColor(p, 3.7) * 0.72;
    base *= mix(0.70, 1.0, clamp((p.y - kFloorY) / 0.45, 0.0, 1.0));
    return applyLight(base, n, rd, 0.30, 0.04, 14.0);
  }

  return vec3(0.0);
}

/// 背景：封面绘制色压暗后的影棚渐变 + 相框后方柔光
vec3 backdropColor(vec2 suv) {
  vec3 dark = mix(render_info.uBg2.rgb, vec3(0.028, 0.035, 0.052), 0.80);
  vec3 lightC = mix(render_info.uBg.rgb, vec3(0.115, 0.145, 0.195), 0.76);
  vec2 q = suv * 2.0 - 1.0;
  q.x *= render_info.uParams.x / max(render_info.uParams.y, 1.0);
  float glow = exp(-dot(q, q) * 1.35);
  vec3 col = mix(dark, lightC, clamp(glow * 0.90, 0.0, 1.0));
  // 顶部略亮、底部更暗
  col *= mix(1.06, 0.78, smoothstep(0.0, 1.0, suv.y));
  col += vec3(0.06, 0.075, 0.10) * smoothstep(0.75, 0.0, suv.y) * 0.35;
  return col;
}

void main() {
  vec2 res = max(render_info.uParams.xy, vec2(1.0));
  vec2 suv = gl_FragCoord.xy / res;
  float night = render_info.uEnv.x > 0.5 ? 1.0 : 0.0;
  float coverOn = render_info.uCoverInfo.w > 0.5 ? 1.0 : 0.0;

  // 1) 相机：绕相框的球面轨道（yaw 绕 y，elev 决定高度；相机始终在地板上方）
  float aspect = res.x / res.y;
  float fitAspect = max(aspect, kMinAspect);
  float distHeight = kFocal / (2.0 * kFrameHeightShare);
  float distWidth = kFocal / (2.0 * fitAspect * kFrameWidthShare);
  float dist = max(distHeight, distWidth);

  float yaw = radians(-30.0) - render_info.uDrag.x * radians(120.0);
  float vy = render_info.uDrag.y * 5.0;
  // vy/(1+|vy|) 在 |uDrag.y| = 1 时是 5/6，乘 18° 正好上下各 15°
  float pitch = radians(18.0) * (vy / (1.0 + abs(vy)));
  float elev = radians(14.0) + pitch;

  vec3 target = vec3(0.0, -0.34, 0.0);
  float ce = cos(elev);
  vec3 camPos = target + dist * vec3(sin(yaw) * ce, sin(elev), cos(yaw) * ce);
  vec3 fwd = normalize(target - camPos);
  vec3 right = normalize(cross(fwd, vec3(0.0, 1.0, 0.0)));
  vec3 up = cross(right, fwd);

  // 2) 主光线（渲染目标 y 向下，先翻成屏幕上方为正；p.x 范围是 ±aspect）
  vec2 p = (gl_FragCoord.xy * 2.0 - res) / res.y;
  p.y = -p.y;
  vec3 rd = normalize(fwd * kFocal + right * p.x + up * p.y);
  vec3 ro = camPos;

  // 3) 几何命中（不含地面）
  float tHit;
  float mat;
  vec3 nrm;
  traceGeometry(ro, rd, tHit, mat, nrm);

  // 4) 地面：平面 y = kFloorY，只在地板前面、且比几何更近时算命中
  if (rd.y < -0.00001 && ro.y > kFloorY) {
    float tf = (kFloorY - ro.y) / rd.y;
    if (tf > 0.0001 && tf < tHit) {
      tHit = tf;
      mat = 6.0;
      nrm = vec3(0.0, 1.0, 0.0);
    }
  }

  vec3 color;
  if (mat < 0.5) {
    color = backdropColor(suv);
  } else if (mat > 5.5) {
    // 5) 地面：深色反光地板 + 一次反射光线画倒影 + 接触阴影
    vec3 fp = ro + rd * tHit;
    vec3 floorBase = mix(render_info.uBg2.rgb * 0.20, vec3(0.032, 0.039, 0.054), 0.70);
    vec2 fq = vec2(fp.x / 0.62, (fp.z + 0.05) / 0.50);
    float contact = 1.0 - 0.55 * (1.0 - smoothstep(0.35, 1.25, length(fq)));
    floorBase *= contact;

    float cosI = clamp(-rd.y, 0.0, 1.0);
    float fres = 0.16 + 0.62 * pow(1.0 - cosI, 3.0);
    vec3 rdir = reflect(rd, vec3(0.0, 1.0, 0.0));
    vec3 rorg = fp + vec3(0.0, 0.002, 0.0);
    float rt;
    float rmat;
    vec3 rn;
    traceGeometry(rorg, rdir, rt, rmat, rn);
    vec3 reflCol;
    if (rmat > 0.5) {
      reflCol = shadeGeometry(rorg, rdir, rt, rmat, rn, coverOn);
    } else {
      reflCol = backdropColor(suv);
    }
    vec3 floorCol = floorBase * (1.0 - fres * 0.55) + reflCol * fres * 1.15;
    // 视线接近地平线时淡到背景，避免远处出现硬边
    float horizon = smoothstep(0.0, 0.085, -rd.y);
    color = mix(backdropColor(suv), floorCol, horizon);
  } else {
    color = shadeGeometry(ro, rd, tHit, mat, nrm, coverOn);
  }

  // 6) 夜间整体压暗 + 轻微暗角
  color *= mix(1.0, 0.86, night);
  vec2 vq = (suv - 0.5) * vec2(res.x / res.y, 1.0);
  float vig = length(vq);
  color *= 1.0 - 0.20 * smoothstep(0.32, 0.95, vig);

  frag_color = vec4(max(color, vec3(0.0)), 1.0);
}
