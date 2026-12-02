# 方案：OpenSSL 最低系统版本 + 去掉 iOS 模拟器目标

## 背景

上一次构建（macOS / iOS 设备 / iOS 模拟器）过程中发现两件事：

- 链接插件框架库时 ld 反复报
  `object file (.../libcrypto.a[...]) was built for newer 'macOS' version (26.0) than being linked (12.0)`。
  原因是 OpenSSL 从源码编译时没有给最低系统版本，对象文件按构建机的系统版本（26.0）编，
  而插件框架库按主程序要求的最低版本（macOS 12.0 / iOS 15.0）链接。声明的最低版本与实际内容不符，
  在 macOS 12 这类旧系统上可能用到不存在的符号。
- 插件框架同时维护了 iOS 设备与 iOS 模拟器两套产物（`--ios-simulator`、`ios-simulator-<架构>` 目录、
  `DYLD_ROOT_PATH` 跑测试、主程序 iOS 构建阶段按 `PLATFORM_NAME` 二选一），
  这次决定只保留设备目标。

## 现状调查

### OpenSSL 的编译与缓存（`tools/build_native.sh`）

- `openssl_install_root="$(resolve_openssl_root)"`：解析顺序是
  `--openssl-root` → `MUSICXX_EXTERN_PLUGIN_OPENSSL_ROOT` → `resource/libs/<目标标签>` →
  `.native/openssl/<目标标签>` 缓存 → 源码编译。
- `openssl_cache_dir()`：Android 用 `android-<abi>`，iOS 用 `ios-simulator-<架构>` / `ios-arm64`，
  macOS 用 `macos-<架构>`，Linux 用 `linux-<架构>`。
- `test_openssl_patch_stamp()`：缓存树里 `musicxx_source_patch.txt` 与脚本里的补丁标记一致才算可用
  （目前只对 `*-arm64*` 目标检查）。
- `build_openssl_from_source()`：解包 → 打补丁 → `./Configure <目标> no-shared no-tests no-apps no-docs
  --prefix=... --openssldir=...` → `make` → `make install_sw`。
  **没有传最低系统版本**，这是警告的根因。
- OpenSSL 4.0.1 的 `Configure` 把不认识的 `-` 开头的参数追加进 `CFLAGS`（`Configure` 第 1177 行，
  合并逻辑在 1517 行之后），所以 `-mmacosx-version-min=` / `-mios-version-min=` 直接写在目标名后面即可。
- 缓存判据只看"头文件 + `libssl.a` + 补丁标记"：只改最低版本不会让旧树失效，
  必须新增标记，否则重新构建会继续复用 26.0 编出来的树。

### iOS 模拟器散落在哪些地方

插件框架包：

| 位置 | 内容 |
|---|---|
| `tools/build_native.sh` 头部注释 | `--ios-simulator` 用法、产物目录、`--run-tests` 说明 |
| 选项解析（`iossimulator`） | 置 `ios=1` + `ios_simulator=1` |
| 平台推导 | `os=ios-simulator`、`ios_sdk=iphonesimulator`、架构取开发机 |
| `resolve_ios_simulator_root()` | 用 `xcrun simctl list runtimes` 找模拟器运行时根 |
| 目录与库名 | `build/ios-simulator-<配置>`、`output/ios-simulator-<架构>-<配置>`、`lib_name` 分支 |
| OpenSSL | 缓存目录与 `iossimulator-arm64-xcrun` / `iossimulator-x64-xcrun` 目标 |
| CMake 参数 | `-DCMAKE_OSX_SYSROOT=iphonesimulator`，注释里说明模拟器 |
| 运行测试 | 模拟器分支导出 `DYLD_ROOT_PATH` 后直接跑测试可执行文件 |
| `src/CMakeLists.txt` | `CMAKE_OSX_SYSROOT MATCHES "simulator"` 时的 OpenSSL 目标与随包目录 |
| `lib/src/native_library.dart` | 产物目录注释（`ios` 前缀同时匹配 `ios` 与 `ios-simulator`）、iOS 失败提示 |
| `pubspec.yaml`、`tools/deps_openssl.ps1` | 注释里的目标标签列表 |
| 文档 | `AGENTS.md`、`README.md`、`docs/plugin-guide.md`、`docs/plugin-native-api.md` |

主程序：

| 位置 | 内容 |
|---|---|
| `ios/tool/embed_extern_plugin_dylib.sh` | 按 `PLATFORM_NAME` 选 `--ios-simulator` / `--ios`，模拟器产物目录与架构 |
| `ios/Runner.xcodeproj/project.pbxproj` | 构建阶段注释写着"模拟器目标用 --ios-simulator" |
| `docs/architecture/08-extern-plugin.md` | 第 39 / 40 / 42 行的模拟器说明 |

## 方案

### 1. OpenSSL 最低系统版本

- `build_openssl_from_source()` 增加部署目标参数：
  - iOS：`-mios-version-min=${ios_target}`；
  - macOS：`-mmacosx-version-min=${macos_target}`；
  - Android / Linux：不传（Android 的 API 级别由 NDK 目标三元组决定）。
- 新增 `openssl_deploy_target_tag()` 与 `musicxx_deploy_target.txt` 标记：
  - 编译成功后写入（如 `macos 12.0` / `ios 15.0` / `android android-24`）；
  - `resolve_openssl_root()` 检查 `.native/openssl/<目标>` 缓存时，标记不一致就重编；
  - 没有标记的旧树按过期处理（这次会重编一次）；
  - `--openssl-root`、`MUSICXX_EXTERN_PLUGIN_OPENSSL_ROOT`、`resource/libs` 不检查这个标记。
- 构建签名（`signature`）已经包含 `macos=macos12.0` / `ios=iphoneos/ios15.0`，
  最低版本变化会重置构建目录，不需要另加。

### 2. 去掉 iOS 模拟器

- `tools/build_native.sh`：
  - 删除 `ios_simulator` 变量与 `iossimulator` 分支；保留一个明确报错的入口
    （"iOS 只支持设备目标，模拟器不再构建"）；
  - iOS 一律 `os=ios`、`ios_sdk=iphoneos`、`arch=arm64`；
  - 删除 `resolve_ios_simulator_root()` 与 `DYLD_ROOT_PATH` 分支；
  - OpenSSL 缓存目录与 Configure 目标只留 `ios-arm64` / `ios64-xcrun`；
  - 目录、`lib_name`、`strip`、运行测试的分支去掉 `ios-simulator`。
- `src/CMakeLists.txt`：iOS 分支只留 `ios-arm64` 与 `ios/arm64`、`ios-arm64` 两个随包候选。
- `lib/src/native_library.dart`：目录前缀注释改成"iOS 只有设备产物"，失败提示去掉模拟器说法。
- 主程序 `ios/tool/embed_extern_plugin_dylib.sh`：
  - 识别 `PLATFORM_NAME=iphonesimulator`（或 SDK 名）时打印一条警告并 `exit 0`；
  - 其余一律按设备目标 `--ios`、`ios-arm64` 查找与构建；
  - 手工检查示例改成一个设备 `.app` 路径。
- `ios/Runner.xcodeproj/project.pbxproj`：只改构建阶段注释，不改构建设置。

## 边界与兼容

- 插件 ABI、Dart C ABI、能力与广播声明都不变，已装的插件不需要重装。
- JS 插件与平台无关，iOS 设备上照常可用；动态库插件本来就只能在设备上随应用签名加载。
- 模拟器上运行时：插件框架库不在包里 → 与现在缺库时一样，`hostStarted=false`、界面提示不可用。
- 旧缓存目录 `.native/openssl/ios-simulator-*`、`.native/build|output/ios-simulator-*` 属于本机构建产物
  （不进版本库），实施时直接删除。

## 实施步骤

1. `tools/build_native.sh`：OpenSSL 部署目标参数 + 标记 + 缓存检查。
2. 同一个文件：删除 iOS 模拟器相关的选项、分支、函数与注释。
3. `src/CMakeLists.txt`、`lib/src/native_library.dart`、`pubspec.yaml`、`tools/deps_openssl.ps1`。
4. 主程序 `ios/tool/embed_extern_plugin_dylib.sh` 与 pbxproj 注释。
5. 包内文档（`AGENTS.md`、`README.md`、`docs/plugin-guide.md`、`docs/plugin-native-api.md`）
   与主程序 `docs/architecture/08-extern-plugin.md`。
6. 删除本机的模拟器产物与旧的 OpenSSL 缓存树，重新构建 macOS / iOS。

## 验证

- `bash -n tools/build_native.sh`（语法）。
- 重新编 macOS（`--with-examples --with-tests`）：
  - 构建日志里没有 `was built for newer` 警告；
  - `.native/openssl/macos-arm64` 里的对象与 `libmusicxx_extern_plugin.dylib` 的 `LC_BUILD_VERSION`
    最低版本都是 12.0；
  - 原生测试 `musicxx_extern_plugin_test` 全通过。
- 重新编 iOS 设备：`file` 是 arm64、`LC_BUILD_VERSION` 为 iOS 15.0，无 warning。
- `--ios-simulator` 报明确错误；`.native/output/ios-simulator-*` 不再产生。
- 主程序：把新 dylib 换进 `musicxx.app` 重启，`plugin list` 两个示例插件仍为已加载。

## 风险

- 首次重编 OpenSSL 需要几分钟（源码编译），之后命中缓存。
- 如果机器上已有别的项目复用同一份 OpenSSL 安装树（`--openssl-root`），那条路径不会重编，
  警告可能仍出现 —— 这是使用者显式指定的树，脚本只提示不覆盖。
- 去掉模拟器后，iOS 模拟器上无法再验证插件加载；与"只支持设备"的产品决定一致。
