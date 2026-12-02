# 实施记录

## 进度

- [x] 现状调查（见 `plan.md`）
- [x] `tools/build_native.sh`：OpenSSL 最低版本参数 + 缓存标记
- [x] `tools/build_native.sh`：删除 iOS 模拟器支持
- [x] `src/CMakeLists.txt` / `lib/src/native_library.dart` / `pubspec.yaml` / `tools/deps_openssl.ps1`
- [x] 主程序 `ios/tool/embed_extern_plugin_dylib.sh` 与 pbxproj 注释
- [x] 文档（包内 4 篇 + 主程序 08 分册）
- [x] 重新构建 macOS / iOS，验证无警告
- [x] 原生测试与主程序装载验证

## 每步改了什么、怎么验证

### 1. `tools/build_native.sh`：OpenSSL 最低系统版本

改动：

- `build_openssl_from_source()` 新增 `configure_deploy_flags`：iOS 传
  `-mios-version-min=<--ios-target>`，macOS 传 `-mmacosx-version-min=<--macos-target>`；
  Configure 的调用改成先拼参数数组再执行（顺带避免两条几乎相同的分支）。
- 新增 `openssl_deploy_stamp_file='musicxx_deploy_target.txt'`、`openssl_deploy_target_tag()`、
  `test_openssl_deploy_stamp()`：安装成功后写标记（`macos 12.0` / `ios 15.0` / `android android-24` / `linux`）；
  `resolve_openssl_root()` 检查 `.native/openssl/<目标>` 缓存时，标记不一致或缺失就重编。
  `--openssl-root`、环境变量与 `resource/libs` 里手工放的树不检查这个标记。

验证：

- 删掉 `.native/openssl/macos-arm64` 后重编：Configure 命令里出现 `-mmacosx-version-min=12.0`，
  `libcrypto.a` 里 1002 个对象全部 `minos 12.0`，插件框架库 `minos 12.0`。
- 构建日志 `grep -c "was built for newer"` = **0**（改动前每次链接都有几十条）。
- 删掉 `.native/openssl/ios-arm64` 后重编：`libcrypto.a` 里 1002 个对象全部 `platform 2 / minos 15.0`，
  `libmusicxx_extern_plugin.dylib` 为 `platform 2 (iOS) / minos 15.0 / arm64`，同样 0 条警告。
- 标记文件内容：`.native/openssl/macos-arm64/musicxx_deploy_target.txt` = `macos 12.0`，
  `.native/openssl/ios-arm64/musicxx_deploy_target.txt` = `ios 15.0`。

### 2. `tools/build_native.sh`：删除 iOS 模拟器

改动：

- 删除 `ios_simulator` 变量、`iossimulator` 选项分支（保留一个专门报错的入口）、
  `resolve_ios_simulator_root()`、`DYLD_ROOT_PATH` 分支、`ios-simulator` 目录/库名/strip/测试分支；
  iOS 一律 `os=ios`、`ios_sdk=iphoneos`、`arch=arm64`。
- OpenSSL 缓存目录只留 `openssl/ios-arm64`，Configure 只用 `ios64-xcrun`。
- 头部用法与说明同步改写。

验证：

- `bash -n tools/build_native.sh` 通过。
- `bash tools/build_native.sh --ios-simulator` → 退出码 1，打印
  "iOS 模拟器目标已取消支持 (只构建设备 arm64 产物): 去掉 --ios-simulator, 用 --ios"。
- `.native/output` 只剩 `ios-arm64-release`、`macos-arm64-release`；不再有模拟器目录。

### 3. CMake / Dart / pubspec / deps 注释

- `src/CMakeLists.txt`：iOS 的 OpenSSL 目标固定 `ios-arm64`，随包目录固定 `ios/arm64`、`ios-arm64`。
- `lib/src/native_library.dart`：产物目录注释改成"只构建设备"，iOS 加载失败提示去掉 `--ios-simulator`。
- `pubspec.yaml`、`tools/deps_openssl.ps1`：注释里的目标标签列表去掉模拟器。
- `fvm flutter analyze`（包内）：`No issues found!`。

### 4. 主程序 iOS 接入

- `ios/tool/embed_extern_plugin_dylib.sh`：识别到 `PLATFORM_NAME=iphonesimulator` 时打印两条警告并
  `exit 0`；其余一律按设备目标 `--ios` 查找与构建，`out_platform=ios`、`out_arch=arm64`；
  手工检查示例改成 `build/ios/iphoneos/Runner.app`。
- `ios/Runner.xcodeproj/project.pbxproj`：只改构建阶段注释（不改构建设置）。
- 手工验证（不跑完整 Xcode 构建）：
  - `PLATFORM_NAME=iphonesimulator` → 只打印警告，不创建 `Frameworks/`；
  - `PLATFORM_NAME=iphoneos` → 复制 `ios-arm64-release/bin/libmusicxx_extern_plugin.dylib` 进包。
- 恢复该脚本的可执行位（编辑工具改文件后会丢 755）。

### 5. 文档

- 包内：`AGENTS.md`、`README.md`（iOS 一节）、`docs/plugin-guide.md`、`docs/plugin-native-api.md`。
- 主程序：`docs/architecture/08-extern-plugin.md`（构建线、iOS 构建阶段、输出目录、`-RunTests` 四处）。
- 旧的 `docs/history/` 记录保持不变。

### 6. 主程序装载回归

- 新 macOS 库（`minos 12.0`）复制进 `build/macos/Build/Products/Release/musicxx.app/Contents/Frameworks/`
  并用 Apple Development 身份重签，重启 musicxx（原实例已结束）。
- `musicxx-cli plugin list`：`example_js_playing_bg`、`example_js_font` 均"启用 / 已加载"，
  `libraryVersion=2026.1125.1`、`libraryMatches=true`；播放页背景仍是
  `plugin.example_js_playing_bg.lattice`。
- `error.log` 没有新增插件框架相关错误。
- macOS 原生测试：`bash tools/build_native.sh --run-tests` → `checks=571 failed=0`（走脚本自己的测试流程）。

## 遗留事项

- 首次构建会重编一次 OpenSSL（缓存标记变化），之后命中缓存。
- 如果使用 `--openssl-root` 指向别的项目编好的安装树，脚本不会重编它，那条路径上仍可能出现
  "built for newer" 警告 —— 需要那棵树的构建方自己传最低版本。
- iOS 模拟器上外部插件不可用是本次的产品决定；要在模拟器里验插件，只能改用设备。
- 构建脚本还有一个与本次无关的小问题：输出目录里的测试可执行文件被
  `install_name_tool -delete_rpath` 报 "no LC_RPATH"，运行时需要 `DYLD_LIBRARY_PATH` 指向 `bin/`
  （本次验证就是这样做，未改动）。
