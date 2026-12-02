# 任务：OpenSSL 最低系统版本 + 去掉 iOS 模拟器目标

## 目标

1. **去掉链接器的 "built for newer 'macOS' version (26.0) than being linked (12.0)" 警告**：
   从源码编 OpenSSL 时把目标平台的最低系统版本传给 Configure，缓存树按最低版本重新编。
2. **不再支持 iOS 模拟器**：插件框架只产出 iOS 设备（arm64）产物；构建脚本的
   `--ios-simulator`、模拟器产物目录、模拟器运行测试、主程序 iOS 构建阶段的模拟器分支一起删掉。

## 范围

改（插件框架包 `package_extend/musicxx_extern_plugin`）：
`tools/build_native.sh`（OpenSSL Configure 参数与缓存标记、iOS 目标、选项与文档头）、
`src/CMakeLists.txt`（iOS 模拟器的 OpenSSL / 随包目录候选）、
`lib/src/native_library.dart`（产物目录注释与失败提示）、`pubspec.yaml`、`tools/deps_openssl.ps1`（注释）、
`AGENTS.md`、`README.md`、`docs/plugin-guide.md`、`docs/plugin-native-api.md`、
本任务记录。

改（主程序）：
`ios/tool/embed_extern_plugin_dylib.sh`（模拟器构建跳过并提示，只做设备目标）、
`ios/Runner.xcodeproj/project.pbxproj`（构建阶段注释）、
`docs/architecture/08-extern-plugin.md`（架构分册里的模拟器说明）。

不改：插件 ABI、能力 / 广播声明、Dart C ABI、示例插件的代码与清单（JS 插件本来就跨平台）、
`docs/history/` 里既有的任务记录。

## 状态

已完成（2026-12-02）：macOS / iOS 设备重新构建，链接期 "built for newer" 警告 0 条，
macOS 原生测试 571 项全通过，主程序换上新的 macOS 库后两个示例插件仍正常加载；验证细节见 `work.md`。

## 关键决策

- **最低版本通过命令行参数传给 OpenSSL Configure**（`-mmacosx-version-min` / `-mios-version-min`）：
  OpenSSL 会把不认识的 `-` 参数追加到 `CFLAGS`，静态库里的对象因此带正确的 `LC_BUILD_VERSION`。
- **缓存树加"最低版本标记"**：`.native/openssl/<目标>` 里写 `musicxx_deploy_target.txt`，
  与本次目标不一致就重编。旧树没有这个文件 → 当作过期重编一次，不会拿 26.0 的对象去链 12.0 的库。
  `--openssl-root` 与 `resource/libs` 里手工放的安装树不受这个标记约束（那是使用者明确指定的）。
- **模拟器直接不支持，不做"能编但不推荐"**：模拟器与设备是两套二进制，维护两份依赖与测试没有实际收益；
  选项删掉，传 `--ios-simulator` 时给一句明确的错误（不是笼统的"未知选项"）。
- **主程序 iOS 构建阶段遇到模拟器构建只提示并跳过**，不失败：外部插件是可选功能，
  模拟器上运行期表现为"插件框架不可用"，与现在缺库时的行为一致。
