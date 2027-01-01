# musicxx_extern_plugin 原生构建顶层工程 (superbuild)
#
# 结构仿照 agentxx (agent/CMakeLists.txt + agent/lib/CMakeLists.txt):
#   1) 本文件 (superbuild): 推导 XX_IS_* 平台/编译器/配置宏, 准备 Boost 头文件与
#      BoostConfig.cmake, 构造 _COMMON_CMAKE_ARGS / _COMMON_CMAKE_CACHE_ARGS,
#      再用 ExternalProject_Add 把 third_party 的依赖库逐个 configure+build+install
#      到统一安装目录;
#   2) src/host/CMakeLists.txt (嵌套工程): 用 find_package 从安装目录取依赖,
#      编译插件框架库 / 插件 SDK / 示例插件 / 原生测试。
# 依赖只来自 src/third_party 下的 git 子模块源码与 Boost 头文件, 不需要任何预编译库。
#
# 命令行 (一般由 tools/build_native.ps1 调用):
#   cmake -DXX_IS_RELEASE_D=1 -DCMAKE_BUILD_TYPE=Release -DCMAKE_CONFIGURATION_TYPES=Release \
#         -DMUSICXX_EXTERN_PLUGIN_BOOST_INCLUDE=<含 boost/ 的目录> \
#         -B <build 目录> -S src -G "Visual Studio 18 2026" -A x64
#   cmake --build <build 目录> --config Release --parallel
cmake_minimum_required(VERSION 3.20)
# find_package 使用 <PackageName>_ROOT 变量
cmake_policy(SET CMP0074 NEW)
# MSVC 运行时库标志由抽象层选择
cmake_policy(SET CMP0091 NEW)
# find_package 使用大写的 _ROOT 变量
cmake_policy(SET CMP0144 NEW)
# 不使用 CMake 内置 FindBoost 模块, 统一走 BoostConfig.cmake (见下方生成逻辑)
cmake_policy(SET CMP0167 OLD)

project(musicxx_extern_plugin_superbuild LANGUAGES C CXX)

# 说明: CMAKE_CONFIGURATION_TYPES 由构建脚本在命令行收窄成"本次构建的配置" (多配置生成器只保留一种配置),
# 但**不往嵌套构建传** —— 原因见下方 _COMMON_CMAKE_CACHE_ARGS 处的注释 (嵌套编译器探测固定用 Debug)。
# 多配置生成器统一用 `cmake --build --config <配置>` 指定要构建的配置。

# ===== 编译标准 =====
# 插件框架要求 C++26 (MSVC 用 /std:c++latest); 嵌套构建沿用同一标准
set(CMAKE_C_STANDARD 17)
set(CMAKE_CXX_STANDARD 26)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD_REQUIRED OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# ===== Debug / Release 开关 (含义与 agentxx 的 XX_IS_RELEASE_D 一致) =====
# 仅表示"是否按调试用途编译": XX_IS_DEBUG_D=1 时库内打开更多日志/断言, 不代表编译类型。
# 构建脚本按 -Config 传 -DXX_IS_RELEASE_D=0|1。
option(XX_IS_RELEASE_D "Release Build." ON)
if (XX_IS_RELEASE_D)
  set(XX_IS_DEBUG_D   0)
  set(XX_IS_RELEASE_D 1)
else ()
  set(XX_IS_DEBUG_D   1)
  set(XX_IS_RELEASE_D 0)
endif ()

# ===== 目标平台 (XX_IS_*_D) =====
set(XX_IS_LINUX_D   0)
set(XX_IS_WIN_D     0)
set(XX_IS_MACOS_D   0)
set(XX_IS_ANDROID_D 0)
set(XX_IS_IOS_D     0)

if (CMAKE_SYSTEM_NAME STREQUAL "Windows")
  set(XX_IS_WIN_D 1)
elseif (CMAKE_SYSTEM_NAME STREQUAL "Android")
  set(XX_IS_ANDROID_D 1)
elseif (APPLE AND CMAKE_SYSTEM_NAME STREQUAL "Darwin")
  set(XX_IS_MACOS_D 1)
elseif (APPLE AND CMAKE_SYSTEM_NAME STREQUAL "iOS")
  set(XX_IS_IOS_D 1)
elseif (CMAKE_SYSTEM_NAME STREQUAL "Linux")
  set(XX_IS_LINUX_D 1)
else ()
  message(FATAL_ERROR "[musicxx_ext] 不支持的平台: ${CMAKE_SYSTEM_NAME}")
endif ()

# ===== 工具链 (XX_IS_*_D) =====
set(XX_IS_MSVC_D  0)
set(XX_IS_GCC_D   0)
set(XX_IS_CLANG_D 0)
set(XX_IS_MINGW_D 0)

if (MSVC)
  set(XX_IS_MSVC_D 1)
elseif (CMAKE_C_COMPILER_ID MATCHES "GNU")
  set(XX_IS_GCC_D 1)
elseif (CMAKE_C_COMPILER_ID MATCHES "Clang")
  set(XX_IS_CLANG_D 1)
else ()
  message(FATAL_ERROR "[musicxx_ext] 不支持的编译器: ${CMAKE_C_COMPILER_ID}")
endif ()

# MinGW: Windows 目标 + 非 MSVC 编译器
if (XX_IS_WIN_D AND NOT XX_IS_MSVC_D)
  set(XX_IS_MINGW_D 1)
endif ()

message("[musicxx_ext] platform: linux=${XX_IS_LINUX_D} win=${XX_IS_WIN_D} macos=${XX_IS_MACOS_D} "
        "android=${XX_IS_ANDROID_D} ios=${XX_IS_IOS_D} | toolchain: msvc=${XX_IS_MSVC_D} "
        "gcc=${XX_IS_GCC_D} clang=${XX_IS_CLANG_D} mingw=${XX_IS_MINGW_D} | debug=${XX_IS_DEBUG_D}")
message("[musicxx_ext] generator=${CMAKE_GENERATOR} configs=${CMAKE_CONFIGURATION_TYPES} build_type=${CMAKE_BUILD_TYPE}")

# ===== MSVC 运行时库 (统一动态链接标准库) =====
# 插件框架库与插件、依赖库必须一致, 否则跨 DLL 传递 CRT 对象会崩
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
# 优先使用静态库
if (XX_IS_MSVC_D)
  list(PREPEND CMAKE_FIND_LIBRARY_SUFFIXES .lib .a)
else ()
  list(PREPEND CMAKE_FIND_LIBRARY_SUFFIXES .a)
endif ()

# ===== AddressSanitizer (Debug 默认开, Release 默认关) =====
# 打开后编译与链接都带上 ASan 开关, 并且这些开关随 _COMMON_CMAKE_ARGS 传进每个嵌套构建
# (依赖库、插件框架工程、示例插件、原生测试), 整条链路用同一套运行时:
#   - MSVC: /fsanitize=address (运行时是编译器目录下的 clang_rt.asan*_dynamic-<arch>.dll,
#     由插件框架工程复制到测试可执行文件旁边, 见 src/host/CMakeLists.txt);
#     调试配置默认带的 /RTC1 与 /INCREMENTAL 与它不兼容, 打开时一并改掉;
#   - GCC / Clang: -fsanitize=address -fno-omit-frame-pointer.
# 默认值跟 XX_IS_RELEASE_D 走 (就是构建脚本的 -Config): 调试构建查内存错误, 发布构建不插桩。
# 显式传 -DMUSICXX_EXTERN_PLUGIN_ENABLE_ASAN=ON|OFF 可覆盖。
if (XX_IS_RELEASE_D)
  set(_musicxx_ext_asan_default OFF)
else ()
  set(_musicxx_ext_asan_default ON)
endif ()
option(MUSICXX_EXTERN_PLUGIN_ENABLE_ASAN
  "打开 AddressSanitizer (查内存错误; Debug 默认开, Release 默认关)" ${_musicxx_ext_asan_default})
unset(_musicxx_ext_asan_default)
if (MUSICXX_EXTERN_PLUGIN_ENABLE_ASAN)
  if (MSVC)
    string(REPLACE "/RTC1" "" CMAKE_C_FLAGS_DEBUG "${CMAKE_C_FLAGS_DEBUG}")
    string(REPLACE "/RTC1" "" CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG}")
    # 增量链接与 ASan 互斥 (链接器只给一条 LNK4300 警告就按非增量链): 直接把调试链接参数换掉
    foreach (_ld IN ITEMS CMAKE_EXE_LINKER_FLAGS_DEBUG CMAKE_SHARED_LINKER_FLAGS_DEBUG)
      string(REGEX REPLACE "(^| )/INCREMENTAL(:[A-Za-z0-9:]+)?( |$)" " " ${_ld} "${${_ld}}")
      string(APPEND ${_ld} " /INCREMENTAL:NO")
    endforeach ()
    string(APPEND CMAKE_C_FLAGS " /fsanitize=address")
    string(APPEND CMAKE_CXX_FLAGS " /fsanitize=address")
  else ()
    string(APPEND CMAKE_C_FLAGS " -fsanitize=address -fno-omit-frame-pointer")
    string(APPEND CMAKE_CXX_FLAGS " -fsanitize=address -fno-omit-frame-pointer")
    string(APPEND CMAKE_EXE_LINKER_FLAGS " -fsanitize=address")
    string(APPEND CMAKE_SHARED_LINKER_FLAGS " -fsanitize=address")
  endif ()
  message("[musicxx_ext] AddressSanitizer: 打开")
endif ()

# ===== 发布构建的性能选项 (Release 生效) =====
# 参考 agentxx 的发行编译参数: 段级裁剪 + LTO + 链接期优化。
#   - MSVC: 编译 /Gy (函数级链接) + /GL, 链接 /OPT:REF /OPT:ICF + /LTCG;
#   - GCC / Clang: 编译 -ffunction-sections -fdata-sections + -flto=auto|thin,
#     链接 -Wl,--gc-sections (ELF) / -Wl,-dead_strip (Mach-O) + 同名 LTO 开关。
# -O2 / -Ob2 (MSVC) 与 -O3 (GCC/Clang) 已在 CMake 的 Release 默认参数里, 这里不重复。
# 显式在 Release 打开 ASan 时不加 LTO (两种插桩不同时用)。
option(MUSICXX_EXTERN_PLUGIN_ENABLE_LTO "Release 打开链接期优化 (LTO)" ON)
if (XX_IS_RELEASE_D)
  set(_musicxx_ext_lto "${MUSICXX_EXTERN_PLUGIN_ENABLE_LTO}")
  if (MUSICXX_EXTERN_PLUGIN_ENABLE_ASAN)
    set(_musicxx_ext_lto OFF)
  endif ()
  if (MSVC)
    string(APPEND CMAKE_C_FLAGS_RELEASE   " /Gy")
    string(APPEND CMAKE_CXX_FLAGS_RELEASE " /Gy")
    if (_musicxx_ext_lto)
      string(APPEND CMAKE_C_FLAGS_RELEASE   " /GL")
      string(APPEND CMAKE_CXX_FLAGS_RELEASE " /GL")
      string(APPEND CMAKE_EXE_LINKER_FLAGS_RELEASE    " /LTCG")
      string(APPEND CMAKE_SHARED_LINKER_FLAGS_RELEASE " /LTCG")
    endif ()
    string(APPEND CMAKE_EXE_LINKER_FLAGS_RELEASE    " /OPT:REF /OPT:ICF")
    string(APPEND CMAKE_SHARED_LINKER_FLAGS_RELEASE " /OPT:REF /OPT:ICF")
  else ()
    string(APPEND CMAKE_C_FLAGS_RELEASE   " -ffunction-sections -fdata-sections")
    string(APPEND CMAKE_CXX_FLAGS_RELEASE " -ffunction-sections -fdata-sections")
    if (_musicxx_ext_lto)
      if (XX_IS_GCC_D)
        # GCC 的 -flto 默认单线程跑代码生成, =auto 让多核一起编译
        set(_musicxx_ext_lto_flag "-flto=auto")
      else ()
        set(_musicxx_ext_lto_flag "-flto=thin")
      endif ()
      string(APPEND CMAKE_C_FLAGS_RELEASE   " ${_musicxx_ext_lto_flag}")
      string(APPEND CMAKE_CXX_FLAGS_RELEASE " ${_musicxx_ext_lto_flag}")
      string(APPEND CMAKE_EXE_LINKER_FLAGS_RELEASE    " ${_musicxx_ext_lto_flag}")
      string(APPEND CMAKE_SHARED_LINKER_FLAGS_RELEASE " ${_musicxx_ext_lto_flag}")
      unset(_musicxx_ext_lto_flag)
    endif ()
    if (APPLE)
      string(APPEND CMAKE_EXE_LINKER_FLAGS_RELEASE    " -Wl,-dead_strip")
      string(APPEND CMAKE_SHARED_LINKER_FLAGS_RELEASE " -Wl,-dead_strip")
    else ()
      string(APPEND CMAKE_EXE_LINKER_FLAGS_RELEASE    " -Wl,--gc-sections")
      string(APPEND CMAKE_SHARED_LINKER_FLAGS_RELEASE " -Wl,--gc-sections")
    endif ()
  endif ()
  message("[musicxx_ext] Release 优化: LTO=${_musicxx_ext_lto}, 段级裁剪与链接优化已打开")
  unset(_musicxx_ext_lto)
endif ()

# ===== Windows/MSVC 嵌套构建输出中文乱码修复 (做法与 agentxx 一致) =====
# ExternalProject 的步骤跑在 MSBuild 的 CustomBuild 任务里, 该任务未显式指定
# StdOutEncoding/StdErrEncoding 时按 OEM 代码页 (中文系统 936/GBK) 解码子进程输出,
# 于是嵌套构建里编译器/内层 MSBuild 的中文诊断会显示成乱码。这里在构建目录写下
# Directory.Build.targets (MSBuild 会自动向上查找并导入), 当构建环境声明控制台为
# UTF-8 (构建脚本设置 MUSICXX_EXT_BUILD_CONSOLE_CP=65001) 时强制按 UTF-8 解码。
if (XX_IS_WIN_D AND XX_IS_MSVC_D AND CMAKE_GENERATOR MATCHES "Visual Studio")
  file(WRITE "${CMAKE_BINARY_DIR}/Directory.Build.targets"
"<Project>\n"
"  <!-- musicxx_extern_plugin: 强制 MSBuild CustomBuild 任务按 UTF-8 解码子进程输出 (配合构建脚本的 UTF-8 控制台) -->\n"
"  <Target Name=\"MusicxxExt_ForceUtf8CustomBuildOutput\" BeforeTargets=\"CustomBuild\" Condition=\"'$(MusicxxExtBuildConsoleCP)' == '65001'\">\n"
"    <ItemGroup>\n"
"      <CustomBuild>\n"
"        <StdOutEncoding>UTF-8</StdOutEncoding>\n"
"        <StdErrEncoding>UTF-8</StdErrEncoding>\n"
"      </CustomBuild>\n"
"    </ItemGroup>\n"
"  </Target>\n"
"</Project>\n"
  )
endif ()

# ===== 目录布局 =====
# third_party: 依赖子模块源码 (commit 由仓库 gitlink 记录)
# 安装目录  : 依赖与插件框架产物统一装到这里 (位于构建目录内, 因此 Release/Debug 天然隔离)
set(MUSICXX_EXTERN_PLUGIN_THIRD_PARTY_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/")
set(MUSICXX_EXTERN_PLUGIN_INSTALL_DIR
    "${CMAKE_BINARY_DIR}/musicxx-extern-plugin-install"
    CACHE PATH "依赖与插件框架产物的安装目录 (find_package 的来源)")
set(XX_INSTALL_DIR "${MUSICXX_EXTERN_PLUGIN_INSTALL_DIR}")

option(MUSICXX_EXTERN_PLUGIN_BUILD_HOST  "构建插件框架库/示例插件/原生测试 (关闭则只构建依赖)" ON)
option(MUSICXX_EXTERN_PLUGIN_BUILD_EXAMPLE "构建示例插件 (插件框架工程 plugins/ 下的 demo 与对照示例)" ON)
option(MUSICXX_EXTERN_PLUGIN_BUILD_TESTS "构建原生测试" ON)

# ===== 插件 ABI 代次 =====
# cxx_pluginxx 里的默认值是 1 (该库被多个主程序共用, 默认值不跟随某一个主程序), 主程序
# 构建依赖时**必须**显式覆盖, 才能保证插件框架库、插件框架工程与插件看到同一个值。
#
# 只有这一个变量, 同时下发给：
#   - PLUGINXX_API_VERSION     : 当前契约代次 (插件按它决定用哪套写法);
#   - PLUGINXX_MIN_API_VERSION : 框架接受的最低代次 (低于它的插件在加载阶段被拒)。
# 两者现在相同 (框架只接受与当前代次相同的插件)。将来若要放低最低接受版本, 再单独加一个变量。
#
# 5 = 能力与广播只剩一份声明 (capabilities.def.json)：插件侧 hook 词汇、C ABI 的 hook_* 符号与
#     `musicxx.hooks` 表全部删掉, 改成 capability / 实现链。
# 4 = 通用表 capabilities 换成 v4 (声明 + 多实现行)、events 换成 broadcasts v1。
# 6 = 接口表 IID 从 `pluginxx.<表名>` 改成 `<应用名>.<表名>` (本工程拼出 `musicxx.<表名>`)。
#     代次 5 的插件按旧 IID 查询拿不到表又不会当场报错, 所以抬一档让它在扫描阶段就被拒。
# 7 = 广播只保留读与订阅: 广播接口表换成 v2 (`subscribe_broadcast` 多一个 `options_json`,
#     每个订阅方自己声明通知频率), 声明字段 `writable` 改名 `publish`,
#     原来的值频道（读 / 写 / 回执 / 变动推送那一整套）删除，广播只剩读与订阅。
# 8 = 能力注册 / 注销 / 自省改成异步操作契约 (`musicxx.capabilities` 表 v8)。
# 9 = `PluginxxCapabilitySpec.sync` 删除: 处理器只有一种形态 (受理后给完成通知),
#     前链 / 后链不再要求同步处理器。
# 10 = C ABI 改成"提交返回 requestId + 结果事件" (业务接口表 v9)。
# 11 = 界面模型改成按 kind 拆分的子类 (Item 基类 + ItemPtr, 见 cxx_pluginxx_ui 的
#      tools/gen_ui.dart): build:: 与 kit 返回 ItemPtr, Document::blocks 改 std::vector<ItemPtr>,
#      resolveItem 返回 ItemPtr。原生插件需重编; JSON 协议一个字段都没变 (JS 插件不受影响)。
# 改这个值等于改插件 ABI: 要同步示例插件清单的 api_version、
# Dart 侧 `kExternPluginMinApiVersion` / `ExternPluginStore.hostMinApiVersion` 与文档。
set(MUSICXX_EXTERN_PLUGIN_MIN_API_VERSION "11" CACHE STRING "插件 ABI 代次 (同时下发给 PLUGINXX_API_VERSION 与 PLUGINXX_MIN_API_VERSION)")

# ===== 对外标识: 产品名 + 发布版本号 =====
# cxx_utilxx_base 与 cxx_utilxx 把这两个值写进插件网络请求的 User-Agent 与内置 HTTP 服务的
# Server 头。它们是编译期常量, 使用方必须在 configure 时声明 (两个库都没有默认值, 不声明
# 直接失败), 并由 cxx_utilxx_base 的导出目标以 PUBLIC 编译定义传给整条依赖链 —— 所以这里
# 传一次, 依赖库 / 插件框架库 / 示例插件看到的是同一个值。
# 产品名只允许 RFC 9110 token 字符 (字母数字与 !#$%&'*+.^_`|~-); 版本号只允许字母数字与 . + -。
set(MUSICXX_EXTERN_PLUGIN_PRODUCT_NAME "musicxx" CACHE STRING
    "对外标识的产品名 (HTTP Server / User-Agent), 只允许 RFC 9110 token 字符")
# 版本号默认取插件框架版本 (从 C 头读, 不再第二处维护); 要让对外标识报成别的版本
# (例如主程序自己的发布版本) 时用这个变量覆盖, 留空就用插件框架版本
set(MUSICXX_EXTERN_PLUGIN_PRODUCT_VERSION "" CACHE STRING
    "对外标识的发布版本号 (HTTP Server / User-Agent); 留空 = 插件框架版本")
# 插件框架版本: 唯一来源是 C 头 (另两处是 lib/src/version.dart 与 pubspec.yaml,
# 由包内 test/version_test.dart 校验一致)
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/include/musicxx_extern_plugin_api.h"
     _musicxx_ext_version_line REGEX "^#define MUSICXX_EXTERN_PLUGIN_VERSION ")
string(REGEX REPLACE "^#define MUSICXX_EXTERN_PLUGIN_VERSION \"([^\"]+)\".*$" "\\1"
       MUSICXX_EXTERN_PLUGIN_VERSION "${_musicxx_ext_version_line}")
unset(_musicxx_ext_version_line)
if (NOT MUSICXX_EXTERN_PLUGIN_VERSION)
  message(FATAL_ERROR
    "[musicxx_ext] 无法从 src/include/musicxx_extern_plugin_api.h 读出 MUSICXX_EXTERN_PLUGIN_VERSION")
endif ()
if (MUSICXX_EXTERN_PLUGIN_PRODUCT_VERSION STREQUAL "")
  set(MUSICXX_EXTERN_PLUGIN_PRODUCT_VERSION "${MUSICXX_EXTERN_PLUGIN_VERSION}")
endif ()
message("[musicxx_ext] 对外标识: ${MUSICXX_EXTERN_PLUGIN_PRODUCT_NAME}/${MUSICXX_EXTERN_PLUGIN_PRODUCT_VERSION}")

# ===== Boost (仅头文件) =====
# 插件框架与 cxx_utilxx_base 用 find_package(Boost CONFIG) 且只取头文件根 (Boost_INCLUDE_DIRS):
# 源码写 <asio/...> 时靠 <头文件根>/boost/ 命中 Boost.Asio; 不链接任何 Boost 编译库。
#
# 头文件来源 (优先级):
#   1) -DMUSICXX_EXTERN_PLUGIN_BOOST_INCLUDE=<含 boost/ 的目录>  (tools/build_native.ps1 传入)
#   2) src/third_party/boost/include   (本机内置的 Boost 头文件)
#   3) .native/boost/boost_<版本>/      (构建脚本按固定版本下载解包后的缓存)
# 分工: 脚本负责"获取头文件"(下载/解包/校验), 本文件负责"生成 BoostConfig.cmake + 校验版本"。
if (NOT MUSICXX_EXTERN_PLUGIN_BOOST_INCLUDE)
  set(_musicxx_ext_boost_candidates "${CMAKE_CURRENT_SOURCE_DIR}/third_party/boost/include")
  file(GLOB _musicxx_ext_boost_cached "${CMAKE_CURRENT_SOURCE_DIR}/../.native/boost/boost_*")
  list(APPEND _musicxx_ext_boost_candidates ${_musicxx_ext_boost_cached})
  foreach (_cand ${_musicxx_ext_boost_candidates})
    if (EXISTS "${_cand}/boost/version.hpp")
      set(MUSICXX_EXTERN_PLUGIN_BOOST_INCLUDE "${_cand}")
      break()
    endif ()
  endforeach ()
  unset(_musicxx_ext_boost_candidates)
  unset(_musicxx_ext_boost_cached)
endif ()

if (NOT MUSICXX_EXTERN_PLUGIN_BOOST_INCLUDE)
  message(FATAL_ERROR
    "[musicxx_ext] 缺少 Boost 头文件 (本框架只用头文件, 不链接 Boost 编译库)\n"
    "  请先执行: pwsh -NoProfile -File tools/build_native.ps1   (会按固定版本下载/解包 Boost)\n"
    "  或显式指定: -DMUSICXX_EXTERN_PLUGIN_BOOST_INCLUDE=<含 boost/ 的目录>")
elseif (NOT EXISTS "${MUSICXX_EXTERN_PLUGIN_BOOST_INCLUDE}/boost/version.hpp")
  message(FATAL_ERROR
    "[musicxx_ext] ${MUSICXX_EXTERN_PLUGIN_BOOST_INCLUDE} 下没有 boost/version.hpp")
endif ()
file(TO_CMAKE_PATH "${MUSICXX_EXTERN_PLUGIN_BOOST_INCLUDE}" MUSICXX_EXTERN_PLUGIN_BOOST_INCLUDE)

# 从 boost/version.hpp 读出版本号 (BOOST_VERSION 形如 109200 = 1.92.0), 作为唯一版本来源
file(STRINGS "${MUSICXX_EXTERN_PLUGIN_BOOST_INCLUDE}/boost/version.hpp" _musicxx_ext_boost_ver_line
     REGEX "^#define BOOST_VERSION ")
string(REGEX MATCH "[0-9]+" _musicxx_ext_boost_code "${_musicxx_ext_boost_ver_line}")
if (NOT _musicxx_ext_boost_code)
  message(FATAL_ERROR
    "[musicxx_ext] 无法从 ${MUSICXX_EXTERN_PLUGIN_BOOST_INCLUDE}/boost/version.hpp 读出 BOOST_VERSION")
endif ()
math(EXPR _musicxx_ext_boost_major "${_musicxx_ext_boost_code} / 100000")
math(EXPR _musicxx_ext_boost_minor "(${_musicxx_ext_boost_code} / 100) % 1000")
math(EXPR _musicxx_ext_boost_patch "${_musicxx_ext_boost_code} % 100")
set(MUSICXX_EXTERN_PLUGIN_BOOST_VERSION
    "${_musicxx_ext_boost_major}.${_musicxx_ext_boost_minor}.${_musicxx_ext_boost_patch}")
unset(_musicxx_ext_boost_ver_line)
unset(_musicxx_ext_boost_code)
unset(_musicxx_ext_boost_major)
unset(_musicxx_ext_boost_minor)
unset(_musicxx_ext_boost_patch)

message("[musicxx_ext] Boost 头文件: ${MUSICXX_EXTERN_PLUGIN_BOOST_INCLUDE} (版本 ${MUSICXX_EXTERN_PLUGIN_BOOST_VERSION})")

# ===== OpenSSL (客户端 TLS: https / wss) =====
# 插件网络能力的**客户端**要能连 https / wss; 服务端仍然只有 http / ws (插件自己监听时不排 TLS).
# 静态链接 (做法与 agentxx 一致): 插件框架库里自带 OpenSSL, 应用包里不需要多带 libssl/libcrypto.
#
# **TLS 是插件框架的必备能力, 不是可选项**: 这里找不到就 FATAL_ERROR, 不会编一个功能残缺的库。
# 各平台功能应当统一, 只有"系统本身提供不了"的情况才允许差异 (TLS 不属于这类)。
#
# 安装树来源 (优先级):
#   1) -DMUSICXX_EXTERN_PLUGIN_OPENSSL_ROOT=<安装树>   (tools/build_native.ps1 / build_native.sh 传入)
#   2) resource/libs/<平台>/openssl                    (手工放进来、随包分发的安装树)
#   3) .native/openssl/<目标平台>-<架构|abi>           (构建脚本下载/编译出来的缓存)
# 目录里要有 include/openssl/ssl.h 与静态库 (Windows: lib/VC/<arch>/MD{,d}/libssl_static.lib;
# 其它平台: lib/libssl.a 或 lib64/libssl.a).
#
# 候选目录**按目标平台给**, 不混用不同平台的安装树: Windows 的 .lib 拿到 Android 上时
# 头文件找得到、可链接的静态库却不存在, 嵌套工程 find_package(OpenSSL) 会直接失败.

# 目标平台的静态库位置 (文件名与布局跟 tools/deps_openssl.ps1 的判定一致)
if (WIN32)
  set(_musicxx_ext_openssl_lib_globs
    "lib/VC/*/MD/libssl_static.lib" "lib/VC/*/MDd/libssl_static.lib"
    "lib/libssl.lib" "libssl.lib")
else ()
  set(_musicxx_ext_openssl_lib_globs "lib/libssl.a" "lib64/libssl.a")
endif ()

# 一棵安装树可用吗: 头文件 + 当前目标平台的静态库
function(_musicxx_ext_openssl_root_usable out path)
  set(${out} OFF PARENT_SCOPE)
  if (NOT path OR NOT EXISTS "${path}/include/openssl/ssl.h")
    return()
  endif ()
  foreach (_lib_glob ${_musicxx_ext_openssl_lib_globs})
    file(GLOB _musicxx_ext_lib_hits "${path}/${_lib_glob}")
    if (_musicxx_ext_lib_hits)
      set(${out} ON PARENT_SCOPE)
      return()
    endif ()
  endforeach ()
endfunction()

if (NOT MUSICXX_EXTERN_PLUGIN_OPENSSL_ROOT)
  # 平台标签 (与 tools/deps_openssl.ps1 / build_native.sh 的缓存目录同名)
  if (ANDROID)
    set(_musicxx_ext_openssl_target android-${ANDROID_ABI})
  elseif (IOS)
    # 只构建设备产物 (arm64): 插件框架不再产出 iOS 模拟器的安装树
    set(_musicxx_ext_openssl_target ios-arm64)
  elseif (APPLE)
    set(_musicxx_ext_openssl_target macos-${CMAKE_SYSTEM_PROCESSOR})
  elseif (WIN32)
    set(_musicxx_ext_openssl_target windows-${CMAKE_SYSTEM_PROCESSOR})
  else ()
    set(_musicxx_ext_openssl_target linux-${CMAKE_SYSTEM_PROCESSOR})
  endif ()

  # 候选目录 (优先级): 随包目录 → 构建脚本的本地缓存
  #
  # 随包目录是"自己编好 OpenSSL 后放进来"的位置 (不随仓库分发, .gitignore 已忽略):
  #   resource/libs/android/<abi>/       内含 include/ 与 lib/   例: resource/libs/android/arm64-v8a
  #   resource/libs/windows/<arch>/      例: resource/libs/windows/x64
  #   resource/libs/linux/<arch>/ / resource/libs/macos/<arch>/
  # 也接受把安装树放到上一层的 openssl/ 子目录 (resource/libs/android/<abi>/openssl/),
  # 以及平台与架构写成一个目录名的形式 (android-arm64-v8a)。
  # 缓存目录是构建脚本自己下载/编译出来的位置: .native/openssl/<目标标签>。
  if (ANDROID)
    set(_musicxx_ext_pkg_dirs "android/${ANDROID_ABI}" "android-${ANDROID_ABI}")
  elseif (IOS)
    set(_musicxx_ext_pkg_dirs "ios/arm64" "ios-arm64")
  elseif (APPLE)
    set(_musicxx_ext_pkg_dirs "macos/${CMAKE_SYSTEM_PROCESSOR}" "macos-${CMAKE_SYSTEM_PROCESSOR}")
  elseif (WIN32)
    set(_musicxx_ext_pkg_dirs "windows/${CMAKE_SYSTEM_PROCESSOR}" "windows-${CMAKE_SYSTEM_PROCESSOR}")
  else ()
    set(_musicxx_ext_pkg_dirs "linux/${CMAKE_SYSTEM_PROCESSOR}" "linux-${CMAKE_SYSTEM_PROCESSOR}")
  endif ()

  set(_musicxx_ext_openssl_candidates "")
  foreach (_pkg_dir ${_musicxx_ext_pkg_dirs})
    # 直接把安装树摆到 <平台>/<变体>/ (里面有 lib/ 与 include/), 或放到它的 openssl/ 子目录
    list(APPEND _musicxx_ext_openssl_candidates
      "${CMAKE_CURRENT_SOURCE_DIR}/../resource/libs/${_pkg_dir}"
      "${CMAKE_CURRENT_SOURCE_DIR}/../resource/libs/${_pkg_dir}/openssl")
  endforeach ()
  list(APPEND _musicxx_ext_openssl_candidates
    "${CMAKE_CURRENT_SOURCE_DIR}/../.native/openssl/${_musicxx_ext_openssl_target}")
  unset(_musicxx_ext_pkg_dirs)
  unset(_pkg_dir)

  foreach (_cand ${_musicxx_ext_openssl_candidates})
    _musicxx_ext_openssl_root_usable(_musicxx_ext_cand_ok "${_cand}")
    if (_musicxx_ext_cand_ok)
      set(MUSICXX_EXTERN_PLUGIN_OPENSSL_ROOT "${_cand}")
      break()
    endif ()
  endforeach ()
  unset(_musicxx_ext_cand_ok)
  unset(_musicxx_ext_openssl_candidates)
  unset(_musicxx_ext_openssl_target)
endif ()

if (NOT MUSICXX_EXTERN_PLUGIN_OPENSSL_ROOT)
  message(FATAL_ERROR
    "[musicxx_ext] 找不到 OpenSSL 安装树 (客户端 TLS 是必备能力)"
    " (目标 ${CMAKE_SYSTEM_NAME}, ${CMAKE_SYSTEM_PROCESSOR})\n"
    "  需要的目录内容: include/openssl/ssl.h + 本目标平台的静态库\n"
    "  Windows:  pwsh -NoProfile -File tools/setup_native_env.ps1 (自动下载 slproweb 预编译包)\n"
    "  Android:  自己编好 OpenSSL 静态库后放到"
    " resource/libs/android/<abi>/openssl/ (内含 include/ 与 lib/libssl.a)\n"
    "  其它平台: tools/build_native.sh 会自动从源码编到 .native/openssl/\n"
    "  或显式指定: -DMUSICXX_EXTERN_PLUGIN_OPENSSL_ROOT=<OpenSSL 安装目录>")
elseif (NOT EXISTS "${MUSICXX_EXTERN_PLUGIN_OPENSSL_ROOT}/include/openssl/ssl.h")
  message(FATAL_ERROR
    "[musicxx_ext] ${MUSICXX_EXTERN_PLUGIN_OPENSSL_ROOT} 下没有 include/openssl/ssl.h")
endif ()
file(TO_CMAKE_PATH "${MUSICXX_EXTERN_PLUGIN_OPENSSL_ROOT}" MUSICXX_EXTERN_PLUGIN_OPENSSL_ROOT)
message("[musicxx_ext] OpenSSL (客户端 TLS): ${MUSICXX_EXTERN_PLUGIN_OPENSSL_ROOT}")
unset(_musicxx_ext_openssl_lib_globs)

# 生成 BoostConfig.cmake: b2 生成的那套配置用不上 (我们只要头文件根), 而且预生成的配置会把
# 绝对路径烘焙进导出目标 (曾因此把别的 Boost 安装目录带进下游编译)。
set(BOOST_INCLUDE_DIR "${MUSICXX_EXTERN_PLUGIN_BOOST_INCLUDE}")
set(BOOST_VERSION "${MUSICXX_EXTERN_PLUGIN_BOOST_VERSION}")
set(_musicxx_ext_boost_cfg_dir
    "${MUSICXX_EXTERN_PLUGIN_INSTALL_DIR}/lib/cmake/Boost-${BOOST_VERSION}")
file(MAKE_DIRECTORY "${_musicxx_ext_boost_cfg_dir}")
configure_file("${CMAKE_CURRENT_SOURCE_DIR}/../tools/cmake/BoostConfig.cmake.in"
               "${_musicxx_ext_boost_cfg_dir}/BoostConfig.cmake" @ONLY)
unset(_musicxx_ext_boost_cfg_dir)

# 依赖与插件框架工程都从安装目录取依赖
list(PREPEND CMAKE_PREFIX_PATH "${MUSICXX_EXTERN_PLUGIN_INSTALL_DIR}")

# 交叉编译: 隔离搜索, 避免引用开发机的库
if (CMAKE_CROSSCOMPILING)
  set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY "ONLY")
  set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE "ONLY")
  set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE "ONLY")
  list(PREPEND CMAKE_FIND_ROOT_PATH "${MUSICXX_EXTERN_PLUGIN_INSTALL_DIR}")
  list(APPEND CMAKE_FIND_ROOT_PATH "${MUSICXX_EXTERN_PLUGIN_BOOST_INCLUDE}")
endif ()
# OpenSSL 在交叉编译时也要能被嵌套工程找得到 (FIND_ROOT_PATH_MODE_LIBRARY=ONLY 时
# 它不会被 OPENSSL_ROOT_DIR 直接命中)
if (MUSICXX_EXTERN_PLUGIN_OPENSSL_ROOT)
  list(APPEND CMAKE_FIND_ROOT_PATH "${MUSICXX_EXTERN_PLUGIN_OPENSSL_ROOT}")
endif ()

# ===== 嵌套构建公共参数 (对应 agentxx 的 _AGENTXX_COMMON_CMAKE_*_ARGS) =====
# 嵌套构建是独立的 cmake configure, 不继承本工程的变量, 因此编译器/启动器/链接参数/
# 运行时库/平台宏/安装目录必须显式传下去, 否则依赖库与插件框架库的 ABI 与运行库会不一致。
#
# 注意: 值里带分号的 (列表型: CMAKE_PREFIX_PATH / CMAKE_FIND_ROOT_PATH) 只能放
# CMAKE_CACHE_ARGS (会写进嵌套构建的 initial cache 文件, 分号不会丢);
# CMAKE_ARGS 是命令行参数, 值里的分号会被当成列表分隔符拆开, 传给嵌套 cmake 就变成
# 多个杂散参数 (曾出现 "Ignoring extra path from command line: RelWithDebInfo")。
function(_musicxx_ext_add_arg var_name value)
  if (NOT "${value}" STREQUAL "")
    list(APPEND ${var_name} "${value}")
    set(${var_name} "${${var_name}}" PARENT_SCOPE)
  endif ()
endfunction()

set(_COMMON_CMAKE_CACHE_ARGS
    "-DCMAKE_INSTALL_PREFIX:PATH=${MUSICXX_EXTERN_PLUGIN_INSTALL_DIR}"
    "-DCMAKE_PREFIX_PATH:STRING=${CMAKE_PREFIX_PATH}"
    "-DBOOST_ROOT:PATH=${MUSICXX_EXTERN_PLUGIN_BOOST_INCLUDE}"
    "-DBoost_ROOT:PATH=${MUSICXX_EXTERN_PLUGIN_BOOST_INCLUDE}"
    "-DBoost_INCLUDE_DIR:PATH=${MUSICXX_EXTERN_PLUGIN_BOOST_INCLUDE}"
    "-DMUSICXX_EXTERN_PLUGIN_BOOST_INCLUDE:PATH=${MUSICXX_EXTERN_PLUGIN_BOOST_INCLUDE}"
)
# OpenSSL 只给插件框架工程用 (依赖库不需要它): 用 cache 变量传, find_package 会直接拿这个目录
list(APPEND _COMMON_CMAKE_CACHE_ARGS
  "-DMUSICXX_EXTERN_PLUGIN_OPENSSL_ROOT:PATH=${MUSICXX_EXTERN_PLUGIN_OPENSSL_ROOT}"
  "-DOPENSSL_ROOT_DIR:PATH=${MUSICXX_EXTERN_PLUGIN_OPENSSL_ROOT}"
  "-DOPENSSL_USE_STATIC_LIBS:BOOL=ON"
)
_musicxx_ext_add_arg(_COMMON_CMAKE_ARGS "-DMUSICXX_EXTERN_PLUGIN_OPENSSL_ROOT=${MUSICXX_EXTERN_PLUGIN_OPENSSL_ROOT}")
_musicxx_ext_add_arg(_COMMON_CMAKE_ARGS "-DOPENSSL_ROOT_DIR=${MUSICXX_EXTERN_PLUGIN_OPENSSL_ROOT}")
list(APPEND _COMMON_CMAKE_ARGS -DOPENSSL_USE_STATIC_LIBS=ON)
# 配置类型不往嵌套构建传:
# - 嵌套 cmake 的编译器探测固定用 Debug 配置生成测试工程, 若把可用配置收窄成 Release,
#   探测会因为找不到 Debug 而失败 ("Check for working C compiler ... broken");
# - 嵌套构建保留全部配置也无害: 构建时由 ExternalProject 自动带上 `--config <顶层配置>`,
#   安装进前缀的只有本次配置的产物。
_musicxx_ext_add_arg(_COMMON_CMAKE_CACHE_ARGS "-DCMAKE_FIND_ROOT_PATH:STRING=${CMAKE_FIND_ROOT_PATH}")

set(_COMMON_CMAKE_ARGS
    # 安装与工程布局
    "-DCMAKE_INSTALL_PREFIX=${MUSICXX_EXTERN_PLUGIN_INSTALL_DIR}"
    "-DMUSICXX_EXTERN_PLUGIN_DEP_PREFIX=${MUSICXX_EXTERN_PLUGIN_INSTALL_DIR}"
    "-DXX_INSTALL_DIR=${XX_INSTALL_DIR}"
    "-DMUSICXX_EXTERN_PLUGIN_BOOST_INCLUDE=${MUSICXX_EXTERN_PLUGIN_BOOST_INCLUDE}"
    "-DMUSICXX_EXTERN_PLUGIN_BOOST_VERSION=${MUSICXX_EXTERN_PLUGIN_BOOST_VERSION}"

    # 对外标识 (cxx_utilxx_base / cxx_utilxx 的必需项)
    "-DXX_PRODUCT_NAME=${MUSICXX_EXTERN_PLUGIN_PRODUCT_NAME}"
    "-DXX_VERSION_STRING=${MUSICXX_EXTERN_PLUGIN_PRODUCT_VERSION}"

    # 配置类型 (单值)
    "-DCMAKE_BUILD_TYPE=${CMAKE_BUILD_TYPE}"

    # 交叉编译 / 工具链
    "-DCMAKE_CROSSCOMPILING=${CMAKE_CROSSCOMPILING}"
    "-DCMAKE_SYSTEM_NAME=${CMAKE_SYSTEM_NAME}"
    "-DCMAKE_SYSTEM_PROCESSOR=${CMAKE_SYSTEM_PROCESSOR}"
    "-DCMAKE_GENERATOR_PLATFORM=${CMAKE_GENERATOR_PLATFORM}"

    # 编译器
    "-DCMAKE_C_COMPILER=${CMAKE_C_COMPILER}"
    "-DCMAKE_CXX_COMPILER=${CMAKE_CXX_COMPILER}"

    # 链接与编译参数 (嵌套工程需要与顶层一致, 例如 MSVC 的 /machine:x64)
    "-DCMAKE_EXE_LINKER_FLAGS=${CMAKE_EXE_LINKER_FLAGS}"
    "-DCMAKE_SHARED_LINKER_FLAGS=${CMAKE_SHARED_LINKER_FLAGS}"
    "-DCMAKE_EXE_LINKER_FLAGS_DEBUG=${CMAKE_EXE_LINKER_FLAGS_DEBUG}"
    "-DCMAKE_SHARED_LINKER_FLAGS_DEBUG=${CMAKE_SHARED_LINKER_FLAGS_DEBUG}"
    "-DCMAKE_EXE_LINKER_FLAGS_RELEASE=${CMAKE_EXE_LINKER_FLAGS_RELEASE}"
    "-DCMAKE_SHARED_LINKER_FLAGS_RELEASE=${CMAKE_SHARED_LINKER_FLAGS_RELEASE}"
    "-DCMAKE_C_FLAGS=${CMAKE_C_FLAGS}"
    "-DCMAKE_CXX_FLAGS=${CMAKE_CXX_FLAGS}"
    "-DCMAKE_C_FLAGS_RELEASE=${CMAKE_C_FLAGS_RELEASE}"
    "-DCMAKE_CXX_FLAGS_RELEASE=${CMAKE_CXX_FLAGS_RELEASE}"
    "-DCMAKE_C_FLAGS_DEBUG=${CMAKE_C_FLAGS_DEBUG}"
    "-DCMAKE_CXX_FLAGS_DEBUG=${CMAKE_CXX_FLAGS_DEBUG}"
    "-DCMAKE_C_FLAGS_RELWITHDEBINFO=${CMAKE_C_FLAGS_RELWITHDEBINFO}"
    "-DCMAKE_CXX_FLAGS_RELWITHDEBINFO=${CMAKE_CXX_FLAGS_RELWITHDEBINFO}"
    "-DCMAKE_C_FLAGS_MINSIZEREL=${CMAKE_C_FLAGS_MINSIZEREL}"
    "-DCMAKE_CXX_FLAGS_MINSIZEREL=${CMAKE_CXX_FLAGS_MINSIZEREL}"
    -DCMAKE_POSITION_INDEPENDENT_CODE=ON
    -DCMAKE_EXPORT_COMPILE_COMMANDS=${CMAKE_EXPORT_COMPILE_COMMANDS}

    # MSVC 运行时库 (插件框架库与依赖库必须一致)
    "-DCMAKE_MSVC_RUNTIME_LIBRARY=${CMAKE_MSVC_RUNTIME_LIBRARY}"

    # 策略 (嵌套工程里同样生效)
    -DCMAKE_POLICY_DEFAULT_CMP0074=NEW
    -DCMAKE_POLICY_DEFAULT_CMP0091=NEW
    -DCMAKE_POLICY_DEFAULT_CMP0144=NEW
    -DCMAKE_POLICY_DEFAULT_CMP0167=OLD

    # 平台/编译器宏 (依赖库的 cmake/xx_platform_macros.cmake 会沿用上层判定)
    -DXX_IS_DEBUG_D=${XX_IS_DEBUG_D}
    -DXX_IS_RELEASE_D=${XX_IS_RELEASE_D}
    -DXX_IS_LINUX_D=${XX_IS_LINUX_D}
    -DXX_IS_WIN_D=${XX_IS_WIN_D}
    -DXX_IS_MACOS_D=${XX_IS_MACOS_D}
    -DXX_IS_ANDROID_D=${XX_IS_ANDROID_D}
    -DXX_IS_IOS_D=${XX_IS_IOS_D}
    -DXX_IS_MINGW_D=${XX_IS_MINGW_D}
    -DXX_IS_MSVC_D=${XX_IS_MSVC_D}
    -DXX_IS_GCC_D=${XX_IS_GCC_D}
    -DXX_IS_CLANG_D=${XX_IS_CLANG_D}

    # 插件框架工程开关
    -DMUSICXX_EXTERN_PLUGIN_BUILD_EXAMPLE=${MUSICXX_EXTERN_PLUGIN_BUILD_EXAMPLE}
    -DMUSICXX_EXTERN_PLUGIN_BUILD_TESTS=${MUSICXX_EXTERN_PLUGIN_BUILD_TESTS}

    # AddressSanitizer: 依赖库只看编译开关 (上面已经带上), 插件框架工程还要知道它 ——
    # 它要把 ASan 运行时库复制到测试可执行文件旁边
    -DMUSICXX_EXTERN_PLUGIN_ENABLE_ASAN=${MUSICXX_EXTERN_PLUGIN_ENABLE_ASAN}
)

# 只在有值时传递 (空值传下去会覆盖嵌套构建里的默认值, 徒增噪音与歧义)
_musicxx_ext_add_arg(_COMMON_CMAKE_ARGS "-DCMAKE_TOOLCHAIN_FILE:PATH=${CMAKE_TOOLCHAIN_FILE}")
_musicxx_ext_add_arg(_COMMON_CMAKE_ARGS "-DCMAKE_C_COMPILER_LAUNCHER=${CMAKE_C_COMPILER_LAUNCHER}")
_musicxx_ext_add_arg(_COMMON_CMAKE_ARGS "-DCMAKE_CXX_COMPILER_LAUNCHER=${CMAKE_CXX_COMPILER_LAUNCHER}")
_musicxx_ext_add_arg(_COMMON_CMAKE_ARGS "-DCMAKE_MSVC_DEBUG_INFORMATION_FORMAT=${CMAKE_MSVC_DEBUG_INFORMATION_FORMAT}")
if (CMAKE_FIND_ROOT_PATH_MODE_LIBRARY)
  list(APPEND _COMMON_CMAKE_ARGS -DCMAKE_FIND_ROOT_PATH_MODE_LIBRARY=${CMAKE_FIND_ROOT_PATH_MODE_LIBRARY})
endif ()
if (CMAKE_FIND_ROOT_PATH_MODE_INCLUDE)
  list(APPEND _COMMON_CMAKE_ARGS -DCMAKE_FIND_ROOT_PATH_MODE_INCLUDE=${CMAKE_FIND_ROOT_PATH_MODE_INCLUDE})
endif ()
if (CMAKE_FIND_ROOT_PATH_MODE_PACKAGE)
  list(APPEND _COMMON_CMAKE_ARGS -DCMAKE_FIND_ROOT_PATH_MODE_PACKAGE=${CMAKE_FIND_ROOT_PATH_MODE_PACKAGE})
endif ()
if (ANDROID_PLATFORM)
  list(APPEND _COMMON_CMAKE_ARGS
      "-DCMAKE_SYSTEM_NAME=${CMAKE_SYSTEM_NAME}"
      -DANDROID_ABI=${ANDROID_ABI}
      -DANDROID_PLATFORM=${ANDROID_PLATFORM}
      -DANDROID_STL=${ANDROID_STL}
  )
endif ()

# ===== Apple 的 iOS (含模拟器) / macOS =====
# sysroot / 架构 / 最低版本必须原样传给嵌套构建: 拿不到 CMAKE_OSX_* 时 CMake 会退回默认值 ——
# iOS 退回 sysroot=iphoneos、架构=开发机架构, 模拟器目标就会编出架构不符的依赖库 (加载时报错);
# macOS 退回"构建机当前的系统版本", 依赖库与插件框架库就只能在同样新的系统上加载。
# 架构可能是多值 (分号分隔), 因此走 CMAKE_CACHE_ARGS (值写进 initial cache, 分号不会丢);
# 空值不传 (见 _musicxx_ext_add_arg), 免得覆盖嵌套构建自己的默认值。
if (APPLE)
  _musicxx_ext_add_arg(_COMMON_CMAKE_ARGS "-DCMAKE_SYSTEM_PROCESSOR=${CMAKE_SYSTEM_PROCESSOR}")
  _musicxx_ext_add_arg(_COMMON_CMAKE_ARGS "-DCMAKE_OSX_SYSROOT=${CMAKE_OSX_SYSROOT}")
  _musicxx_ext_add_arg(_COMMON_CMAKE_ARGS "-DCMAKE_OSX_DEPLOYMENT_TARGET=${CMAKE_OSX_DEPLOYMENT_TARGET}")
  _musicxx_ext_add_arg(_COMMON_CMAKE_CACHE_ARGS "-DCMAKE_OSX_ARCHITECTURES:STRING=${CMAKE_OSX_ARCHITECTURES}")
endif ()

message("[musicxx_ext] _COMMON_CMAKE_ARGS: ${_COMMON_CMAKE_ARGS}")
message("[musicxx_ext] _COMMON_CMAKE_CACHE_ARGS: ${_COMMON_CMAKE_CACHE_ARGS}")
message("[musicxx_ext] 安装目录: ${MUSICXX_EXTERN_PLUGIN_INSTALL_DIR}")

# ===== 依赖库: 源码全部来自 third_party, 统一 ExternalProject_Add =====
#
# 嵌套构建目录刻意用短路径 (<构建目录>/e/<短名>):
# ExternalProject 默认布局是 <项目名>-prefix/src/<项目名>-build, 叠加 CMake 探测编译器时
# 生成的 CMakeFiles/CMakeScratch/TryCompile-xxxxxx/cmTC_xxx.dir/Debug/.../*.tlog 会超过
# Windows 的 MAX_PATH(260), 触发 MSBuild FileTracker 的 "FTK1011: could not create the new
# file tracking log file" (本包位于较深的目录, 更容易命中)。
include(ExternalProject)
set(MUSICXX_EXTERN_PLUGIN_BUILD_ROOT "${CMAKE_BINARY_DIR}/e")

# 追加给依赖库的编译选项:
# - /utf-8: 这两个库的源码里有中文且是 UTF-8 无 BOM, MSVC 默认按系统代码页 (936) 读会报 C2001/C4819;
# - /bigobj: cxx_utilxx 模板展开多, 默认节数上限会报 C1128。
# 必须把 `${CMAKE_CXX_FLAGS}` 一起带上: -DCMAKE_CXX_FLAGS 是整体覆盖而不是追加, 只写新增项会把
# MSVC 默认的 /EHsc 一并去掉 (boost 因此判定没开异常, 链接时报缺 boost::throw_exception)。
set(_DEPS_CXX_FLAGS "${CMAKE_CXX_FLAGS}")
set(_DEPS_CXX_FLAGS_BIGOBJ "${CMAKE_CXX_FLAGS}")
if (XX_IS_MSVC_D)
  string(APPEND _DEPS_CXX_FLAGS " /utf-8")
  string(APPEND _DEPS_CXX_FLAGS_BIGOBJ " /utf-8 /bigobj")
endif ()

# fmt
ExternalProject_Add(
  fmt_repo
  SOURCE_DIR "${MUSICXX_EXTERN_PLUGIN_THIRD_PARTY_DIR}/fmt/"
  BINARY_DIR "${MUSICXX_EXTERN_PLUGIN_BUILD_ROOT}/fmt"
  INSTALL_DIR "${MUSICXX_EXTERN_PLUGIN_INSTALL_DIR}"
  CMAKE_ARGS
    ${_COMMON_CMAKE_ARGS}
    -DFMT_INSTALL=ON
    -DFMT_DOC=OFF
    -DFMT_TEST=OFF
    -DBUILD_SHARED_LIBS=OFF
  CMAKE_CACHE_ARGS
    ${_COMMON_CMAKE_CACHE_ARGS}
  TEST_COMMAND ""
)

# yaml-cpp (plugin.yaml 清单解析)
ExternalProject_Add(
  yaml_cpp_repo
  SOURCE_DIR "${MUSICXX_EXTERN_PLUGIN_THIRD_PARTY_DIR}/yaml-cpp/"
  BINARY_DIR "${MUSICXX_EXTERN_PLUGIN_BUILD_ROOT}/yaml-cpp"
  INSTALL_DIR "${MUSICXX_EXTERN_PLUGIN_INSTALL_DIR}"
  CMAKE_ARGS
    ${_COMMON_CMAKE_ARGS}
    -DYAML_CPP_BUILD_CONTRIB=OFF
    -DYAML_CPP_BUILD_TOOLS=OFF
    -DYAML_CPP_BUILD_TESTS=OFF
    -DYAML_CPP_INSTALL=ON
    -DYAML_ENABLE_PIC=ON
    -DBUILD_SHARED_LIBS=OFF
  CMAKE_CACHE_ARGS
    ${_COMMON_CMAKE_CACHE_ARGS}
  TEST_COMMAND ""
)

# simdjson (cxx_utilxx_base 的 JSON 后端)
ExternalProject_Add(
  simdjson_repo
  SOURCE_DIR "${MUSICXX_EXTERN_PLUGIN_THIRD_PARTY_DIR}/simdjson/"
  BINARY_DIR "${MUSICXX_EXTERN_PLUGIN_BUILD_ROOT}/simdjson"
  INSTALL_DIR "${MUSICXX_EXTERN_PLUGIN_INSTALL_DIR}"
  CMAKE_ARGS
    ${_COMMON_CMAKE_ARGS}
    -DSIMDJSON_JUST_LIBRARY=ON
    -DSIMDJSON_BUILD_STATIC=ON
    -DSIMDJSON_DEVELOPER_MODE=OFF
    -DSIMDJSON_ENABLE_THREADS=OFF
    -DBUILD_SHARED_LIBS=OFF
  CMAKE_CACHE_ARGS
    ${_COMMON_CMAKE_CACHE_ARGS}
  TEST_COMMAND ""
)

# libiconv (C, 提供 iconv.h 与 iconvConfig.cmake; cxx_utilxx_base 的字符集转换必需)
ExternalProject_Add(
  libiconv_repo
  SOURCE_DIR "${MUSICXX_EXTERN_PLUGIN_THIRD_PARTY_DIR}/libiconv-native/"
  BINARY_DIR "${MUSICXX_EXTERN_PLUGIN_BUILD_ROOT}/libiconv"
  INSTALL_DIR "${MUSICXX_EXTERN_PLUGIN_INSTALL_DIR}"
  CMAKE_ARGS
    ${_COMMON_CMAKE_ARGS}
    -DICONV_ENABLE_EXTRA=OFF
    -DICONV_EMBED_MODE=OFF
    -DBUILD_SHARED_LIBS=OFF
  CMAKE_CACHE_ARGS
    ${_COMMON_CMAKE_CACHE_ARGS}
  TEST_COMMAND ""
)

# uchardet (字符集探测; 命令行工具依赖 Windows 没有的 getopt.h, 故 BUILD_BINARY=OFF)
ExternalProject_Add(
  uchardet_repo
  SOURCE_DIR "${MUSICXX_EXTERN_PLUGIN_THIRD_PARTY_DIR}/uchardet/"
  BINARY_DIR "${MUSICXX_EXTERN_PLUGIN_BUILD_ROOT}/uchardet"
  INSTALL_DIR "${MUSICXX_EXTERN_PLUGIN_INSTALL_DIR}"
  CMAKE_ARGS
    ${_COMMON_CMAKE_ARGS}
    -DCHECK_SSE2=ON
    -DBUILD_BINARY=OFF
    -DBUILD_SHARED_LIBS=OFF
  CMAKE_CACHE_ARGS
    ${_COMMON_CMAKE_CACHE_ARGS}
  TEST_COMMAND ""
)

# cxx_utilxx_base (日志/JSON/字符串/取消令牌/系统探测)
# - 字符集开关固定 ON: 该库的 string_util 无条件使用 <iconv.h> 与 uchardet
# - BUILD_ALWAYS/INSTALL_ALWAYS: 本仓维护的依赖, 源码改动后重新构建并安装
ExternalProject_Add(
  cxx_utilxx_base_repo
  DEPENDS
    fmt_repo
    simdjson_repo
    libiconv_repo
    uchardet_repo
  SOURCE_DIR "${MUSICXX_EXTERN_PLUGIN_THIRD_PARTY_DIR}/cxx_utilxx_base/"
  BINARY_DIR "${MUSICXX_EXTERN_PLUGIN_BUILD_ROOT}/utilxx_base"
  INSTALL_DIR "${MUSICXX_EXTERN_PLUGIN_INSTALL_DIR}"
  BUILD_ALWAYS TRUE
  INSTALL_ALWAYS TRUE
  CMAKE_ARGS
    ${_COMMON_CMAKE_ARGS}
    -DCXX_UTILXX_BASE_ENABLE_CHARSET=ON
    -DCXX_UTILXX_BASE_USE_BOOST_ASIO=ON
    -DCXX_UTILXX_BASE_LINUX_IO_URING_SUPPORTED=OFF
    -DCXX_UTILXX_BASE_ENABLE_HYPERSCAN=OFF
  CMAKE_CACHE_ARGS
    ${_COMMON_CMAKE_CACHE_ARGS}
  TEST_COMMAND ""
)

# html2md (cxx_utilxx 的依赖: HTML → Markdown)
# - 只构建静态库; 可执行文件 / 文档 / 测试 / Python 绑定都不需要
ExternalProject_Add(
  html2md_repo
  SOURCE_DIR "${MUSICXX_EXTERN_PLUGIN_THIRD_PARTY_DIR}/html2md/"
  BINARY_DIR "${MUSICXX_EXTERN_PLUGIN_BUILD_ROOT}/html2md"
  INSTALL_DIR "${MUSICXX_EXTERN_PLUGIN_INSTALL_DIR}"
  BUILD_ALWAYS TRUE
  INSTALL_ALWAYS TRUE
  CMAKE_ARGS
    ${_COMMON_CMAKE_ARGS}
    -DBUILD_EXE=OFF
    -DBUILD_DOC=OFF
    -DBUILD_TEST=OFF
    -DPYTHON_BINDINGS=OFF
    "-DCMAKE_CXX_FLAGS:STRING=${_DEPS_CXX_FLAGS}"
  CMAKE_CACHE_ARGS
    ${_COMMON_CMAKE_CACHE_ARGS}
  TEST_COMMAND ""
)

# cxx_pluginxx (插件框架)
ExternalProject_Add(
  cxx_pluginxx_repo
  DEPENDS
    cxx_utilxx_base_repo
    fmt_repo
    yaml_cpp_repo
  SOURCE_DIR "${MUSICXX_EXTERN_PLUGIN_THIRD_PARTY_DIR}/cxx_pluginxx/"
  BINARY_DIR "${MUSICXX_EXTERN_PLUGIN_BUILD_ROOT}/pluginxx"
  INSTALL_DIR "${MUSICXX_EXTERN_PLUGIN_INSTALL_DIR}"
  BUILD_ALWAYS TRUE
  INSTALL_ALWAYS TRUE
  CMAKE_ARGS
    ${_COMMON_CMAKE_ARGS}
    # 插件 API 契约版本: cxx_pluginxx 的默认值是 1 (该库被多个主程序共用), 主程序必须覆盖
    # (见文件上方「插件 ABI 代次」)。
    "-DPLUGINXX_API_VERSION:STRING=${MUSICXX_EXTERN_PLUGIN_MIN_API_VERSION}"
    "-DPLUGINXX_MIN_API_VERSION:STRING=${MUSICXX_EXTERN_PLUGIN_MIN_API_VERSION}"
    # 应用名: 通用表 IID 与官方标识的前缀 (本工程拼出 `musicxx.log` / `musicxx.capabilities`)
    "-DPLUGINXX_APP_NAME:STRING=musicxx"
  CMAKE_CACHE_ARGS
    ${_COMMON_CMAKE_CACHE_ARGS}
  TEST_COMMAND ""
)

# cxx_utilxx (网络与通用工具: HTTP 客户端/服务端、WebSocket、路由、加密、正则)
# - **只给插件框架库用**: 插件 SDK 不依赖它, 插件编译时只有普通接口表与 op 名常量
ExternalProject_Add(
  cxx_utilxx_repo
  DEPENDS
    cxx_utilxx_base_repo
    fmt_repo
    html2md_repo
    # 插件网络宿主的公开头包含 pluginxx/api/net.h: 头文件要先装好
    cxx_pluginxx_repo
  SOURCE_DIR "${MUSICXX_EXTERN_PLUGIN_THIRD_PARTY_DIR}/cxx_utilxx/"
  BINARY_DIR "${MUSICXX_EXTERN_PLUGIN_BUILD_ROOT}/utilxx"
  INSTALL_DIR "${MUSICXX_EXTERN_PLUGIN_INSTALL_DIR}"
  BUILD_ALWAYS TRUE
  INSTALL_ALWAYS TRUE
  CMAKE_ARGS
    ${_COMMON_CMAKE_ARGS}
    "-DCMAKE_CXX_FLAGS:STRING=${_DEPS_CXX_FLAGS_BIGOBJ}"
  CMAKE_CACHE_ARGS
    ${_COMMON_CMAKE_CACHE_ARGS}
  TEST_COMMAND ""
)

# cxx_pluginxx_ui (插件界面描述层: 模型/解析/适配/文本降级/kit)
# - 库本体只依赖 cxx_utilxx_base (JSON) 与 fmt; 自带单元测试, 这里只构建库
# - 另外要在 cxx_pluginxx 装好之后再 configure: 它的主程序衔接层 (cxx_pluginxx_ui_host)
#   靠 find_package(cxx_pluginxx) 决定建不建, 而 cxx_pluginxx 每次构建都会重新安装,
#   不等它就会在它重写期间查找失败, 宿主工程随后报「缺少 cxx_pluginxx_ui_host」
ExternalProject_Add(
  cxx_pluginxx_ui_repo
  DEPENDS
    cxx_utilxx_base_repo
    fmt_repo
    cxx_pluginxx_repo
  SOURCE_DIR "${MUSICXX_EXTERN_PLUGIN_THIRD_PARTY_DIR}/cxx_pluginxx_ui/"
  BINARY_DIR "${MUSICXX_EXTERN_PLUGIN_BUILD_ROOT}/pluginxx_ui"
  INSTALL_DIR "${MUSICXX_EXTERN_PLUGIN_INSTALL_DIR}"
  BUILD_ALWAYS TRUE
  INSTALL_ALWAYS TRUE
  CMAKE_ARGS
    ${_COMMON_CMAKE_ARGS}
    -DCXX_PLUGINXX_UI_BUILD_TESTS=OFF
  CMAKE_CACHE_ARGS
    ${_COMMON_CMAKE_CACHE_ARGS}
  TEST_COMMAND ""
)

# ===== 插件框架工程 (嵌套构建, 内部用 find_package 取上面的依赖) =====
if (MUSICXX_EXTERN_PLUGIN_BUILD_HOST)
  ExternalProject_Add(
    musicxx_extern_plugin_host_repo
    DEPENDS
      cxx_pluginxx_repo
      cxx_pluginxx_ui_repo
      cxx_utilxx_repo
      fmt_repo
      yaml_cpp_repo
    SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/host/"
    BINARY_DIR "${MUSICXX_EXTERN_PLUGIN_BUILD_ROOT}/host"
    INSTALL_DIR "${MUSICXX_EXTERN_PLUGIN_INSTALL_DIR}"
    BUILD_ALWAYS TRUE
    INSTALL_ALWAYS TRUE
    CMAKE_ARGS
      ${_COMMON_CMAKE_ARGS}
      # 插件框架工程自己的那两个缓存变量 (下发到插件框架库 / 插件 SDK / 示例插件)
      "-DMUSICXX_EXTERN_PLUGIN_MIN_API_VERSION:STRING=${MUSICXX_EXTERN_PLUGIN_MIN_API_VERSION}"
      
    CMAKE_CACHE_ARGS
      ${_COMMON_CMAKE_CACHE_ARGS}
    TEST_COMMAND ""
  )
else ()
  message("[musicxx_ext] MUSICXX_EXTERN_PLUGIN_BUILD_HOST=OFF: 只构建依赖库")
endif ()
