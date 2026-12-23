# 打包本插件（example_js_playing_bg）的十一份 shader bundle（Windows 用 pwsh）
#
# 八个背景样式共用六份片段着色器（『晶格』与『插件纹理铺底』是同一个 bundle，
# 区别在底层纹理的来源）；歌曲图内容的四种效果各一份：
#   bundle_heat.json       + shaders/full.vert + shaders/heat.frag       → heat.shaderbundle        （『模糊』）
#   bundle_card.json       + shaders/full.vert + shaders/card.frag       → card.shaderbundle        （『沉浸』）
#   bundle_vinyl.json      + shaders/full.vert + shaders/vinyl.frag      → vinyl.shaderbundle       （『黑胶』）
#   bundle_reflection.json + shaders/full.vert + shaders/reflection.frag → reflection.shaderbundle  （『倒影』）
#   bundle_lattice.json    + shaders/full.vert + shaders/bg.frag         → bg.shaderbundle          （『晶格』『插件纹理铺底』）
#   bundle_ring.json       + shaders/full.vert + shaders/ring.frag       → ring.shaderbundle        （『光圈』）
#   bundle_tassel.json     + shaders/full.vert + shaders/tassel.frag     → tassel.shaderbundle      （『流苏』）
#   bundle_icon_heat.json  + shaders/full.vert + shaders/icon_heat.frag  → icon_heat.shaderbundle   （歌曲图内容『热浪』）
#   bundle_icon_oil.json   + shaders/full.vert + shaders/icon_oil.frag   → icon_oil.shaderbundle    （歌曲图内容『油画』）
#   bundle_icon_pixel.json + shaders/full.vert + shaders/icon_pixel.frag → icon_pixel.shaderbundle  （歌曲图内容『像素』）
#   bundle_icon_rain.json  + shaders/full.vert + shaders/icon_rain.frag  → icon_rain.shaderbundle   （歌曲图内容『雨幕』）
#
# 用法：
#   pwsh -NoProfile -File .\build_bundle.ps1 [-FlutterRoot <Flutter SDK 根目录>]
#
# 产物与描述文件同目录，随插件一起分发。
#
# Linux / macOS 用同样的参数调用对应平台的 impellerc（无 .exe 后缀）：
#   "$FLUTTER_ROOT/bin/cache/artifacts/engine/linux-x64/impellerc" \
#     --shader-bundle="$(tr -d '\n' < bundle_heat.json)" --sl=heat.shaderbundle
param(
    [string]$FlutterRoot = ""
)

$ErrorActionPreference = "Stop"
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
# bundle 描述里的 file 路径是相对**当前工作目录**解析的：统一在 shader 目录里编译
Push-Location $here

if ([string]::IsNullOrEmpty($FlutterRoot)) {
    # 优先用当前 flutter（fvm 环境也能取到）
    $flutterCmd = Get-Command flutter -ErrorAction SilentlyContinue
    if ($null -ne $flutterCmd) {
        $FlutterRoot = Split-Path -Parent (Split-Path -Parent $flutterCmd.Source)
    }
}
if ([string]::IsNullOrEmpty($FlutterRoot) -or -not (Test-Path $FlutterRoot)) {
    throw '找不到 Flutter SDK：请用 -FlutterRoot 指定（例如 C:\Users\me\fvm\versions\3.50.0）'
}

$engineDir = Join-Path $FlutterRoot 'bin\cache\artifacts\engine'
$impellerc = Get-ChildItem -Path $engineDir -Recurse -Filter 'impellerc.exe' -ErrorAction SilentlyContinue | Select-Object -First 1 -ExpandProperty FullName
if ([string]::IsNullOrEmpty($impellerc)) {
    throw "找不到 impellerc.exe（$engineDir）"
}

# 要编译的 bundle：描述文件 → 产物文件名
$targets = @(
    @{ Spec = 'bundle_heat.json'; Out = 'heat.shaderbundle' },
    @{ Spec = 'bundle_card.json'; Out = 'card.shaderbundle' },
    @{ Spec = 'bundle_vinyl.json'; Out = 'vinyl.shaderbundle' },
    @{ Spec = 'bundle_reflection.json'; Out = 'reflection.shaderbundle' },
    @{ Spec = 'bundle_lattice.json'; Out = 'bg.shaderbundle' },
    @{ Spec = 'bundle_ring.json'; Out = 'ring.shaderbundle' },
    @{ Spec = 'bundle_tassel.json'; Out = 'tassel.shaderbundle' },
    @{ Spec = 'bundle_icon_heat.json'; Out = 'icon_heat.shaderbundle' },
    @{ Spec = 'bundle_icon_oil.json'; Out = 'icon_oil.shaderbundle' },
    @{ Spec = 'bundle_icon_pixel.json'; Out = 'icon_pixel.shaderbundle' },
    @{ Spec = 'bundle_icon_rain.json'; Out = 'icon_rain.shaderbundle' }
)

foreach ($target in $targets) {
    $specPath = Join-Path $here $target.Spec
    if (-not (Test-Path $specPath)) {
        throw "找不到 bundle 描述文件：$specPath"
    }
    # bundle 描述必须以「单行」传给 --shader-bundle：带换行时会被当成多个参数，
    # impellerc 会报 "Target shading language file name was empty"
    $spec = ((Get-Content $specPath -Raw) -replace "`r?`n", ' ').Trim()
    $out = Join-Path $here $target.Out

    & $impellerc --shader-bundle="$spec" --sl="$out"
    if ($LASTEXITCODE -ne 0) {
        throw "impellerc 编译失败（$($target.Spec)，exit=$LASTEXITCODE）"
    }
    Write-Output "已生成: $out ($((Get-Item $out).Length) 字节)"
}

Pop-Location
