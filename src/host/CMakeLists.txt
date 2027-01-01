# musicxx_extern_plugin 插件框架工程 (嵌套构建)
#
# 由顶层 src/CMakeLists.txt 的 ExternalProject_Add(musicxx_extern_plugin_host_repo) 调用,
# 依赖全部经 find_package 从顶层准备好的安装前缀取 (依赖库由顶层 ExternalProject 先构建安装)。
# 产物: 插件框架库 musicxx_extern_plugin / 插件 SDK(头文件接口) / 示例插件 / 原生测试。
cmake_minimum_required(VERSION 3.20)
# find_package 使用 <PackageName>_ROOT 变量
cmake_policy(SET CMP0074 NEW)
cmake_policy(SET CMP0091 NEW)
cmake_policy(SET CMP0144 NEW)
# 统一走 BoostConfig.cmake (由顶层 superbuild 生成)
cmake_policy(SET CMP0167 OLD)

project(musicxx_extern_plugin_host LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 26)
set(CMAKE_CXX_STANDARD_REQUIRED OFF)
set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)

option(MUSICXX_EXTERN_PLUGIN_BUILD_EXAMPLE "构建示例插件" ON)
option(MUSICXX_EXTERN_PLUGIN_BUILD_TESTS   "构建原生测试" ON)
# JS插件运行时 (QuickJS): 关闭后插件框架只支持动态库插件 (插件框架与 Dart C ABI 不受影响)
option(MUSICXX_EXTERN_PLUGIN_ENABLE_JS     "构建 JS插件运行时 (QuickJS)" ON)
# AddressSanitizer: 编译开关由顶层 superbuild 传进来 (它会把开关加进 CMAKE_*_FLAGS);
# 本工程读这个变量只为一件事 —— 把 ASan 运行时库复制到测试可执行文件旁边 (见文件末尾)。
option(MUSICXX_EXTERN_PLUGIN_ENABLE_ASAN   "AddressSanitizer (由顶层 superbuild 传入)" OFF)

# ===== 依赖前缀 =====
# 顶层 superbuild 通过 -DMUSICXX_EXTERN_PLUGIN_DEP_PREFIX / -DXX_INSTALL_DIR 传入;
# 手工单独构建本工程时也可以显式指定 (但依赖必须先构建好, 见 README)。
if (NOT MUSICXX_EXTERN_PLUGIN_DEP_PREFIX)
  if (XX_INSTALL_DIR)
    set(MUSICXX_EXTERN_PLUGIN_DEP_PREFIX "${XX_INSTALL_DIR}")
  else ()
    message(FATAL_ERROR
      "[musicxx_ext] 未指定依赖前缀 (找不到 cxx_pluginxx / cxx_pluginxx_ui / fmt / yaml-cpp / Boost)\n"
      "  请用顶层工程构建: pwsh -NoProfile -File tools/build_native.ps1\n"
      "  或显式指定: -DMUSICXX_EXTERN_PLUGIN_DEP_PREFIX=<依赖安装前缀>")
  endif ()
endif ()
list(APPEND CMAKE_PREFIX_PATH "${MUSICXX_EXTERN_PLUGIN_DEP_PREFIX}")
message(STATUS "[musicxx_ext] 插件框架工程依赖前缀: ${MUSICXX_EXTERN_PLUGIN_DEP_PREFIX}")

# 依赖全部来自上面的前缀: 找不到时直接提示"先跑构建脚本", 不要让人去猜
set(_musicxx_ext_missing "")
find_package(cxx_pluginxx CONFIG QUIET)
if (NOT cxx_pluginxx_FOUND)
  list(APPEND _musicxx_ext_missing "cxx_pluginxx")
endif ()
# 插件界面描述层 (模型/解析/适配/文本降级/kit; 插件框架与插件 SDK 都用它)
find_package(cxx_pluginxx_ui CONFIG QUIET)
if (NOT cxx_pluginxx_ui_FOUND)
  list(APPEND _musicxx_ext_missing "cxx_pluginxx_ui")
endif ()
# 网络实现 (HTTP / TCP / WebSocket / UDP 的插件网络宿主 `utilxx::PluginNetHub`)
find_package(cxx_utilxx CONFIG QUIET)
if (NOT cxx_utilxx_FOUND)
  list(APPEND _musicxx_ext_missing "cxx_utilxx")
endif ()
find_package(fmt CONFIG QUIET)
if (NOT fmt_FOUND)
  list(APPEND _musicxx_ext_missing "fmt")
endif ()
find_package(yaml-cpp CONFIG QUIET)
if (NOT yaml-cpp_FOUND)
  list(APPEND _musicxx_ext_missing "yaml-cpp")
endif ()
find_package(Boost CONFIG QUIET)
if (NOT Boost_FOUND)
  list(APPEND _musicxx_ext_missing "Boost")
endif ()
if (_musicxx_ext_missing)
  string(REPLACE ";" ", " _musicxx_ext_missing_text "${_musicxx_ext_missing}")
  message(FATAL_ERROR
    "[musicxx_ext] 缺少依赖包: ${_musicxx_ext_missing_text}\n"
    "  依赖前缀: ${MUSICXX_EXTERN_PLUGIN_DEP_PREFIX}\n"
    "  请先运行: pwsh -NoProfile -File tools/build_native.ps1")
endif ()
unset(_musicxx_ext_missing)

# ==================== 插件 API 契约版本 ====================
# cxx_pluginxx 的 PLUGINXX_API_VERSION 默认值是 1 (该库被多个主程序共用, 默认值不跟随
# 某一个主程序), 主程序构建时必须覆盖。顶层 superbuild 会把同一个值同时传给
# cxx_pluginxx 与这里; 单独构建本工程时用这两个缓存变量覆盖, 但依赖库必须按同一个值构建
# (否则插件框架库与插件看到的契约代次不一致)。
#
# 这里下发到自己的目标 (插件框架库 / 插件 SDK / 示例插件 / 原生测试), 保证插件框架库与
# 它加载的插件看到同一个值: 插件按 PLUGINXX_API_VERSION 决定用哪套写法
# (例如 events 订阅是否带作用域引用), 两侧不一致时是 ABI 不兼容。
set(MUSICXX_EXTERN_PLUGIN_MIN_API_VERSION "11" CACHE STRING "插件 ABI 代次 (同时下发给 PLUGINXX_API_VERSION 与 PLUGINXX_MIN_API_VERSION)")

# 应用名: 通用表 IID 与官方标识的前缀。单独构建本工程时也要与 cxx_pluginxx 一致
# (`-DPLUGINXX_APP_NAME=musicxx`), 否则插件按 `<表名>` 查询时对不上。
set(MUSICXX_EXTERN_PLUGIN_APP_NAME "musicxx" CACHE STRING "应用名 (接口表 IID 与官方标识的前缀)")


# ==================== OpenSSL (客户端 TLS) ====================
# https / wss 由 cxx_utilxx 的插件网络宿主完成 (实现里用 OpenSSL), 静态链接进插件框架库
# (应用包里不需要多带 libssl/libcrypto)。安装树由顶层 superbuild 通过 -DOPENSSL_ROOT_DIR /
# -DMUSICXX_EXTERN_PLUGIN_OPENSSL_ROOT 传入。
#
# TLS 是必备能力 (不是可选项): 找不到就失败, 不会编出一个没有 https / wss 的库。
# 交叉编译时 (CMAKE_FIND_ROOT_PATH_MODE_LIBRARY=ONLY) OpenSSL 只在 FIND_ROOT_PATH 里找,
# 所以顶层除了 OPENSSL_ROOT_DIR 还会把它追加进 CMAKE_FIND_ROOT_PATH。
find_package(OpenSSL REQUIRED)
message(STATUS "[musicxx_ext] OpenSSL: ${OPENSSL_VERSION} (静态: ${OPENSSL_USE_STATIC_LIBS})")

# 上层源码目录 (C ABI 头 / 插件 SDK / 示例插件 / 原生测试)
get_filename_component(MUSICXX_EXTERN_PLUGIN_SRC_DIR  "${CMAKE_CURRENT_SOURCE_DIR}/.."      ABSOLUTE)
get_filename_component(MUSICXX_EXTERN_PLUGIN_ROOT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../.."   ABSOLUTE)

# ==================== 插件框架库 ====================

# JS插件运行时: QuickJS 以 add_subdirectory 直接编入插件框架库,
# 不链接它的命令行/标准库模块 (qjs-libc 不参与链接), 也不开 JIT。
set(MUSICXX_EXTERN_PLUGIN_QUICKJS_DIR "${MUSICXX_EXTERN_PLUGIN_SRC_DIR}/third_party/quickjs")
set(MUSICXX_EXTERN_PLUGIN_JS_AVAILABLE OFF)
if (MUSICXX_EXTERN_PLUGIN_ENABLE_JS)
  if (EXISTS "${MUSICXX_EXTERN_PLUGIN_QUICKJS_DIR}/CMakeLists.txt")
    set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
    set(QJS_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(QJS_BUILD_CLI_STATIC OFF CACHE BOOL "" FORCE)
    set(QJS_BUILD_WERROR OFF CACHE BOOL "" FORCE)
    set(QJS_BUILD_LIBC OFF CACHE BOOL "" FORCE)
    set(QJS_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
    # EXCLUDE_FROM_ALL: QuickJS 自带的命令行工具/测试可执行文件不参与默认构建
    # (qjs 静态库仍会作为本库的依赖被构建)
    add_subdirectory("${MUSICXX_EXTERN_PLUGIN_QUICKJS_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/quickjs" EXCLUDE_FROM_ALL)
    set(MUSICXX_EXTERN_PLUGIN_JS_AVAILABLE ON)
    message(STATUS "[musicxx_ext] JS插件运行时: QuickJS (${MUSICXX_EXTERN_PLUGIN_QUICKJS_DIR})")
  else ()
    message(WARNING
      "[musicxx_ext] 找不到 QuickJS 子模块 (${MUSICXX_EXTERN_PLUGIN_QUICKJS_DIR}); "
      "本次构建不含 JS插件运行时 (请执行 git submodule update --init --recursive)")
  endif ()
endif ()

set(MUSICXX_EXTERN_PLUGIN_HOST_SOURCES
  musicxx_host.cpp
  musicxx_host_tables.cpp
  musicxx_host_ui.cpp
  host_inspect.cpp
  host_manifest.cpp
  musicxx_extern_plugin_api.cpp
  js/js_engine.cpp
)

add_library(musicxx_extern_plugin SHARED ${MUSICXX_EXTERN_PLUGIN_HOST_SOURCES})
add_library(musicxx_extern_plugin::host ALIAS musicxx_extern_plugin)

target_include_directories(musicxx_extern_plugin
  PUBLIC  "${MUSICXX_EXTERN_PLUGIN_SRC_DIR}/include"
  PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
          "${MUSICXX_EXTERN_PLUGIN_SRC_DIR}/sdk/include"
)

target_compile_definitions(musicxx_extern_plugin PRIVATE MUSICXX_EXTERN_PLUGIN_BUILD=1)

# 插件 API 契约版本与应用名: PUBLIC 下发到所有链接本库的目标 (原生测试), 与插件 SDK / 插件一致
target_compile_definitions(musicxx_extern_plugin PUBLIC
  PLUGINXX_API_VERSION=${MUSICXX_EXTERN_PLUGIN_MIN_API_VERSION}
  PLUGINXX_MIN_API_VERSION=${MUSICXX_EXTERN_PLUGIN_MIN_API_VERSION}
  PLUGINXX_APP_NAME="${MUSICXX_EXTERN_PLUGIN_APP_NAME}"
)

if (MUSICXX_EXTERN_PLUGIN_JS_AVAILABLE)
  target_compile_definitions(musicxx_extern_plugin PRIVATE MUSICXX_EXTERN_PLUGIN_HAS_JS=1)
  target_link_libraries(musicxx_extern_plugin PRIVATE qjs)
endif ()

# 源码与头文件都是 UTF-8 (含中文注释); MSVC 默认按系统代码页(936)解析会吃掉换行导致语法错误
if (MSVC)
  target_compile_options(musicxx_extern_plugin PRIVATE /utf-8)
endif ()

# 内容运行时需要共享的主程序衔接层 (cxx_pluginxx_ui_host): 缺了就是依赖没跟着升级,
# 直接报错而不是等编译时找不到头文件
if (NOT TARGET cxx_pluginxx_ui_host)
  message(FATAL_ERROR
    "[musicxx_ext] 缺少 cxx_pluginxx_ui_host（内容主程序衔接层）\n"
    "  请升级 src/third_party/cxx_pluginxx_ui 后重新构建依赖: pwsh -NoProfile -File tools/build_native.ps1")
endif ()

target_link_libraries(musicxx_extern_plugin
  PRIVATE cxx_pluginxx_static cxx_pluginxx_ui_static cxx_pluginxx_ui_host cxx_utilxx_static fmt::fmt
          yaml-cpp::yaml-cpp
)

# 客户端 TLS: 静态链接 OpenSSL。Windows 静态库还依赖系统库 (socket / 证书库 /
# 加密原语), MSVC 下不会由 FindOpenSSL 自带, 这里显式列上。
target_link_libraries(musicxx_extern_plugin PRIVATE OpenSSL::SSL OpenSSL::Crypto)
if (WIN32)
  target_link_libraries(musicxx_extern_plugin PRIVATE ws2_32 crypt32 advapi32 user32 bcrypt)
endif ()

# 导出面: 只导出 musicxx_extern_plugin_* (Windows 靠 __declspec(dllexport) 显式声明;
# 其它平台默认隐藏符号, 只留标注过导出宏的入口)
if (NOT MSVC)
  set_target_properties(musicxx_extern_plugin PROPERTIES
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON
  )
endif ()

# 导出符号只保留 `musicxx_extern_plugin_*`（清单在 `src/exports.map`，一份可读清单）
# - GNU/Clang (Linux/Android): 用清单生成 version script 把其余符号全部本地化 —— 只靠
#   `CXX_VISIBILITY_PRESET hidden` 挡不住静态库带进来的 `STB_GNU_UNIQUE` 符号
#   (实测 Boost.Asio 的 error category 实例会以 GNU unique 符号出现在动态符号表里);
# - Apple: 不做额外处理 —— hidden visibility 本身就等价于"导出符号表"
#   (`__attribute__((visibility("default")))` 之外一律不导出), 而 ld64 的
#   `-exported_symbols_list` 只接受字面量符号名, 无法用通配符表达这里的导出面;
# - MSVC: 不需要, 导出宏已经限定了导出面。
#
# 为什么不用通配符 `musicxx_extern_plugin_*`: 通配符挡不住"头里没声明却真的被导出"的
# 符号, 也让"到底导出了什么"没有可读答案。清单与头文件的一致性由
# `tools/check_exports.ps1` 核对 (头里声明 / 清单里缺、清单里多都失败)。
if (UNIX AND NOT APPLE)
  set(MUSICXX_EXTERN_PLUGIN_EXPORT_LIST "${CMAKE_CURRENT_SOURCE_DIR}/../exports.map")
  if (NOT EXISTS "${MUSICXX_EXTERN_PLUGIN_EXPORT_LIST}")
    message(FATAL_ERROR "[musicxx_ext] 缺导出清单: ${MUSICXX_EXTERN_PLUGIN_EXPORT_LIST}")
  endif ()
  # 清单是配置期读进来的: 改清单后自动重新配置, 否则要等别人动 CMakeLists 才会重新生成
  # version script, 新加的符号会一直不导出。
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${MUSICXX_EXTERN_PLUGIN_EXPORT_LIST}")
  # `ENCODING UTF-8` 必须显式写: 有的 CMake 版本 (实测 4.3.0-rc1) 在没写编码时会把
  # 中文注释当成切行点, 切出 `Linux / Android` / `lookup` / `Dart` 这样的碎片; 碎片
  # 不以 `#` 开头, 于是原样写进 version script, 链接期报
  # "`;` expected, but got `/`" 直接失败。
  file(STRINGS "${MUSICXX_EXTERN_PLUGIN_EXPORT_LIST}" _mx_export_lines ENCODING UTF-8)
  set(_mx_export_globals "")
  foreach (_mx_line IN LISTS _mx_export_lines)
    string(STRIP "${_mx_line}" _mx_line)
    if (_mx_line STREQUAL "" OR _mx_line MATCHES "^#")
      continue()
    endif ()
    # 清单只放符号名 (`*` / `?` 留给 ld 的通配符写法): 注释以外的杂行在这里就报错,
    # 不要等到链接器给出看不懂的 version script 语法错误。
    if (NOT _mx_line MATCHES "^[A-Za-z_][A-Za-z0-9_*?]*$")
      message(FATAL_ERROR
        "[musicxx_ext] 导出清单里不是符号名的行: `${_mx_line}`\n"
        "  清单: ${MUSICXX_EXTERN_PLUGIN_EXPORT_LIST}")
    endif ()
    string(APPEND _mx_export_globals "    ${_mx_line};\n")
  endforeach ()
  set(MUSICXX_EXTERN_PLUGIN_EXPORT_MAP "${CMAKE_CURRENT_BINARY_DIR}/musicxx_extern_plugin.map")
  file(WRITE "${MUSICXX_EXTERN_PLUGIN_EXPORT_MAP}"
    "{\n  global:\n${_mx_export_globals}  local:\n    *;\n};\n")
  target_link_options(musicxx_extern_plugin PRIVATE
    "-Wl,--version-script=${MUSICXX_EXTERN_PLUGIN_EXPORT_MAP}")
endif ()

if (WIN32)
  target_compile_definitions(musicxx_extern_plugin PRIVATE _WIN32_WINNT=0x0A00)
endif ()

# ==================== 插件 SDK (header-only 接口) ====================
#
# 示例插件与外部插件作者只需头文件 (插件框架 kit 是 header-only); 这里把所需 include
# 目录与平台宏集中到一个 INTERFACE 目标, 避免每个插件各自猜路径。
add_library(musicxx_extern_plugin_sdk INTERFACE)
target_include_directories(musicxx_extern_plugin_sdk INTERFACE
  "${MUSICXX_EXTERN_PLUGIN_SRC_DIR}/include"
  "${MUSICXX_EXTERN_PLUGIN_SRC_DIR}/sdk/include"
  "${MUSICXX_EXTERN_PLUGIN_DEP_PREFIX}/include"
)
foreach (_sdkInc "${MUSICXX_EXTERN_PLUGIN_DEP_PREFIX}/include/boost" "${Boost_INCLUDE_DIRS}")
  if (_sdkInc AND EXISTS "${_sdkInc}")
    target_include_directories(musicxx_extern_plugin_sdk INTERFACE "${_sdkInc}")
  endif ()
endforeach ()
# 插件可以直接用界面描述层（pluginxx::ui 与 pluginxx_ui::kit）:
# 头文件来自依赖前缀, 实现在静态库里 (kit 展开与解析都在里面)。
target_link_libraries(musicxx_extern_plugin_sdk INTERFACE cxx_pluginxx_ui_static)

target_compile_definitions(musicxx_extern_plugin_sdk INTERFACE
  BOOST_ASIO_STANDALONE=1
  ASIO_STANDALONE=1
  UTILXX_USE_BOOST_ASIO=1
  # 插件与插件框架库必须看到同一个契约版本与应用名 (cxx_pluginxx 只在 MSVC 分支下发契约版本)
  PLUGINXX_API_VERSION=${MUSICXX_EXTERN_PLUGIN_MIN_API_VERSION}
  PLUGINXX_MIN_API_VERSION=${MUSICXX_EXTERN_PLUGIN_MIN_API_VERSION}
  PLUGINXX_APP_NAME="${MUSICXX_EXTERN_PLUGIN_APP_NAME}"
)
if (MSVC)
  target_compile_options(musicxx_extern_plugin_sdk INTERFACE /utf-8)
endif ()
unset(_sdkInc)

# ==================== 官方插件 (含示例) ====================
#
# 源码目录 `plugins/` 放官方实现与示例插件: **每个子目录一个插件**, 目录名 = 插件 id =
# 清单 `name`, 因此构建产物里的插件集合与源码目录一一对应。
#   - 动态库插件在该目录自己的 CMakeLists.txt 里建目标 (用 SDK 构建助手, 或像
#     example_native_bad_entry 那样手工建库), 这里只做 add_subdirectory 与安装;
#   - JS插件是纯脚本, 只做安装复制 (shader bundle 之类的资源直接放在插件目录里)。
#
# 示例分两类:
#   - 演示示例: 插件作者可以直接照抄 (能力 / 广播 / UI / 多脚本 / 背景与插槽渲染);
#   - 对照示例: 故意做出问题行为 (脚本语法错误、处理器总是失败、缺入口符号、异步裁决改值),
#     用来演示与验证插件框架的保护机制 (加载失败回滚 / 失败只记统计 / 入口符号约定 / 异步裁决),
#     也让作者看清"写坏了会怎样"。它们只跟原生测试一起构建。
set(MUSICXX_EXTERN_PLUGIN_DEMO_NATIVE example_native example_native_multi)
set(MUSICXX_EXTERN_PLUGIN_DEMO_JS
  example_js
  example_js_playing_bg
  example_js_playing_slots
  example_js_slot_provider
  example_js_slot_consumer
  example_js_broadcast
  example_js_font
  example_js_net
  example_override_media_source
  example_ftp_source
)
set(MUSICXX_EXTERN_PLUGIN_TEST_NATIVE example_native_fail example_native_bad_entry)
set(MUSICXX_EXTERN_PLUGIN_TEST_JS example_js_async example_js_broken)

set(MUSICXX_EXTERN_PLUGIN_NATIVE_PLUGINS "")
set(MUSICXX_EXTERN_PLUGIN_JS_PLUGINS "")
if (MUSICXX_EXTERN_PLUGIN_BUILD_EXAMPLE)
  list(APPEND MUSICXX_EXTERN_PLUGIN_NATIVE_PLUGINS ${MUSICXX_EXTERN_PLUGIN_DEMO_NATIVE})
  list(APPEND MUSICXX_EXTERN_PLUGIN_JS_PLUGINS ${MUSICXX_EXTERN_PLUGIN_DEMO_JS})
endif ()
if (MUSICXX_EXTERN_PLUGIN_BUILD_TESTS)
  list(APPEND MUSICXX_EXTERN_PLUGIN_NATIVE_PLUGINS ${MUSICXX_EXTERN_PLUGIN_TEST_NATIVE})
  list(APPEND MUSICXX_EXTERN_PLUGIN_JS_PLUGINS ${MUSICXX_EXTERN_PLUGIN_TEST_JS})
endif ()

foreach (_plugin ${MUSICXX_EXTERN_PLUGIN_NATIVE_PLUGINS})
  add_subdirectory("${MUSICXX_EXTERN_PLUGIN_ROOT_DIR}/plugins/${_plugin}"
                   "${CMAKE_CURRENT_BINARY_DIR}/plugins/${_plugin}")
endforeach ()
unset(_plugin)

# ==================== 原生测试 ====================

if (MUSICXX_EXTERN_PLUGIN_BUILD_TESTS)
  add_executable(musicxx_extern_plugin_test "${MUSICXX_EXTERN_PLUGIN_SRC_DIR}/tests/test_host.cpp")
  target_include_directories(musicxx_extern_plugin_test PRIVATE "${MUSICXX_EXTERN_PLUGIN_SRC_DIR}/include")
  # 头文件里 include 了返回码表 (`pluginxx/api/result.h`)，所以测试目标也要拿到 pluginxx 的 include
  target_link_libraries(musicxx_extern_plugin_test PRIVATE musicxx_extern_plugin cxx_pluginxx_static)
  # 内部小工具 (host_text.cpp) 的单元校验: 它不是导出符号 (Windows 上没导出就链不上),
  # 所以直接编进测试目标, 来源还是同一份源文件
  target_sources(musicxx_extern_plugin_test PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/host_text.cpp")
  target_include_directories(musicxx_extern_plugin_test PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}")
  if (MSVC)
    target_compile_options(musicxx_extern_plugin_test PRIVATE /utf-8)
  endif ()
  if (WIN32)
    target_compile_definitions(musicxx_extern_plugin_test PRIVATE _WIN32_WINNT=0x0A00)
  endif ()

  # iOS 默认把可执行文件当 .app 包 (MACOSX_BUNDLE): 测试是可执行文件, 打成包就没办法直接跑
  if (APPLE AND CMAKE_SYSTEM_NAME STREQUAL "iOS")
    set_target_properties(musicxx_extern_plugin_test PROPERTIES MACOSX_BUNDLE FALSE)
  endif ()

  # 共用库 (cxx_pluginxx) 自己的测试: 只链共用库, 不链插件框架。
  # 它的能力登记表 / 广播表 / 阶段链是多个主程序共用的一套执行模型, 换实现时
  # 必须有自己的回归, 不能只靠下面插件框架的原生测试间接验证。
  add_executable(musicxx_pluginxx_test "${MUSICXX_EXTERN_PLUGIN_SRC_DIR}/tests/test_pluginxx.cpp")
  target_include_directories(musicxx_pluginxx_test PRIVATE
    "${MUSICXX_EXTERN_PLUGIN_SRC_DIR}/sdk/include")
  target_link_libraries(musicxx_pluginxx_test PRIVATE cxx_pluginxx_static)
  if (MSVC)
    target_compile_options(musicxx_pluginxx_test PRIVATE /utf-8)
  endif ()
  if (WIN32)
    target_compile_definitions(musicxx_pluginxx_test PRIVATE _WIN32_WINNT=0x0A00)
  endif ()
  if (APPLE AND CMAKE_SYSTEM_NAME STREQUAL "iOS")
    set_target_properties(musicxx_pluginxx_test PROPERTIES MACOSX_BUNDLE FALSE)
  endif ()

  # 测试要用的对照示例插件 (example_native_fail / example_native_bad_entry) 与
  # JS 对照示例都在上面的示例插件一节里随本选项一起构建, 并安装到 plugins/<id>/。
endif ()

# ==================== AddressSanitizer 的运行时库 ====================
#
# MSVC 的 ASan 运行时是动态库 (clang_rt.asan*_dynamic-<arch>.dll, 跟着编译器装在它的 bin
# 目录里): 可执行文件旁边没有这份 DLL, 进程起不来 (0xC0000135 找不到 DLL)。这里把它复制到
# 测试可执行文件旁边, 安装时也装进 bin/ —— 跑测试不用再手工把编译器目录加进 PATH。
if (MUSICXX_EXTERN_PLUGIN_ENABLE_ASAN AND MSVC)
  get_filename_component(_musicxx_ext_compiler_dir "${CMAKE_CXX_COMPILER}" DIRECTORY)
  file(GLOB _musicxx_ext_asan_runtime_dlls
    "${_musicxx_ext_compiler_dir}/clang_rt.asan*_dynamic-*.dll")
  if (NOT _musicxx_ext_asan_runtime_dlls)
    message(FATAL_ERROR
      "[musicxx_ext] 找不到 ASan 运行时库: ${_musicxx_ext_compiler_dir}/clang_rt.asan*_dynamic-*.dll\n"
      "  关掉 MUSICXX_EXTERN_PLUGIN_ENABLE_ASAN, 或换一个带 AddressSanitizer 的 MSVC 工具集")
  endif ()
  foreach (_musicxx_ext_asan_target musicxx_extern_plugin_test musicxx_pluginxx_test
           musicxx_extern_plugin)
    if (TARGET ${_musicxx_ext_asan_target})
      add_custom_command(TARGET ${_musicxx_ext_asan_target} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different ${_musicxx_ext_asan_runtime_dlls}
                "$<TARGET_FILE_DIR:${_musicxx_ext_asan_target}>"
        VERBATIM)
    endif ()
  endforeach ()
  install(FILES ${_musicxx_ext_asan_runtime_dlls} DESTINATION bin)
  message(STATUS "[musicxx_ext] AddressSanitizer 运行时库: ${_musicxx_ext_asan_runtime_dlls}")
  unset(_musicxx_ext_compiler_dir)
endif ()

# ==================== 安装 ====================
#
# 统一装进依赖前缀 (即顶层 superbuild 的安装目录), 便于一次性取用:
#   bin/                        插件框架库 (及导入库) 与原生测试
#   include/                    Dart C ABI 头 + 插件 SDK 头
#   plugins/example_native/     示例插件 (库文件 + plugin.yaml, 可直接作为插件目录)
install(TARGETS musicxx_extern_plugin
  RUNTIME DESTINATION bin
  LIBRARY DESTINATION bin
  ARCHIVE DESTINATION lib
)
if (MUSICXX_EXTERN_PLUGIN_BUILD_TESTS)
  # 原生测试可执行文件装进 bin/, 由 tools/build_native.ps1 -RunTests 取用
  install(TARGETS musicxx_extern_plugin_test musicxx_pluginxx_test
    RUNTIME DESTINATION bin
  )
endif ()
install(FILES "${MUSICXX_EXTERN_PLUGIN_SRC_DIR}/include/musicxx_extern_plugin_api.h"
  DESTINATION include)
install(DIRECTORY "${MUSICXX_EXTERN_PLUGIN_SRC_DIR}/sdk/include/"
  DESTINATION include)

# 插件 SDK 的 find_package 配置 + 构建助手：
# 外部作者用 `find_package(musicxx_extern_plugin CONFIG)` 拿到 INTERFACE 目标与
# `musicxx_plugin_add_target(...)`，不必自己拼包含目录与导出符号控制。
set(MUSICXX_EXTERN_PLUGIN_SDK_INCLUDE_DIRS "${CMAKE_INSTALL_PREFIX}/include")
foreach (_sdkDep "${MUSICXX_EXTERN_PLUGIN_DEP_PREFIX}/include" ${Boost_INCLUDE_DIRS})
  if (_sdkDep AND EXISTS "${_sdkDep}")
    list(APPEND MUSICXX_EXTERN_PLUGIN_SDK_INCLUDE_DIRS "${_sdkDep}")
  endif ()
endforeach ()
list(REMOVE_DUPLICATES MUSICXX_EXTERN_PLUGIN_SDK_INCLUDE_DIRS)
configure_file(
  "${MUSICXX_EXTERN_PLUGIN_SRC_DIR}/sdk/cmake/musicxx_extern_pluginConfig.cmake.in"
  "${CMAKE_CURRENT_BINARY_DIR}/musicxx_extern_pluginConfig.cmake"
  @ONLY
)
install(FILES
  "${CMAKE_CURRENT_BINARY_DIR}/musicxx_extern_pluginConfig.cmake"
  "${MUSICXX_EXTERN_PLUGIN_SRC_DIR}/sdk/cmake/musicxx_plugin.cmake"
  DESTINATION "lib/cmake/musicxx_extern_plugin"
)
unset(_sdkDep)

# 插件安装规则: 统一装到 plugins/<插件 id>/, 与源码目录 `plugins/<插件 id>/` 一一对应
#   - 动态库插件: 库文件由各插件的 CMakeLists.txt 建目标, 这里装库 + 目录里的清单与资源
#     (源码与 CMakeLists 是构建输入, 不装);
#   - 多目标打包的插件 (musicxx_plugin_add_target 传了 TARGET_TAG): 库文件已经按
#     `lib/<系统>-<架构>/` 摆好, 清单与资源也在包目录里, 因此直接装整个包目录;
#   - JS插件: 整个目录 (脚本 + 清单 + 资源) 直接复制。
foreach (_plugin ${MUSICXX_EXTERN_PLUGIN_NATIVE_PLUGINS})
  if (TARGET ${_plugin})
    get_property(_package_dir GLOBAL PROPERTY
                 "musicxx_plugin_package_${_plugin}")
    if (_package_dir)
      install(DIRECTORY "${_package_dir}/" DESTINATION "plugins/${_plugin}")
      unset(_package_dir)
    else ()
      install(TARGETS ${_plugin}
        RUNTIME DESTINATION "plugins/${_plugin}"
        LIBRARY DESTINATION "plugins/${_plugin}")
      # 清单与随插件分发的资源（例如播放页背景用的 shader/）：插件目录内用相对路径引用，
      # 必须与库文件放在同一层（musicxx_plugin_add_target 的 ASSETS 会把它复制到构建产物旁）
      install(DIRECTORY "${MUSICXX_EXTERN_PLUGIN_ROOT_DIR}/plugins/${_plugin}/"
        DESTINATION "plugins/${_plugin}"
        PATTERN "CMakeLists.txt" EXCLUDE
        PATTERN "*.cpp" EXCLUDE
        PATTERN "*.cc" EXCLUDE
        PATTERN "*.h" EXCLUDE
        PATTERN "*.hpp" EXCLUDE)
    endif ()
  endif ()
endforeach ()
unset(_plugin)

foreach (_plugin ${MUSICXX_EXTERN_PLUGIN_JS_PLUGINS})
  if (EXISTS "${MUSICXX_EXTERN_PLUGIN_ROOT_DIR}/plugins/${_plugin}/plugin.yaml")
    install(DIRECTORY "${MUSICXX_EXTERN_PLUGIN_ROOT_DIR}/plugins/${_plugin}/"
      DESTINATION "plugins/${_plugin}")
  endif ()
endforeach ()
unset(_plugin)

# example_js_font 示例字体：若 resource/font/example-font.ttf 存在则打包进去，没有就算了
# （只在构建示例插件时安装：关掉 MUSICXX_EXTERN_PLUGIN_BUILD_EXAMPLE 的构建不该产出任何插件目录）
if (MUSICXX_EXTERN_PLUGIN_BUILD_EXAMPLE AND
    EXISTS "${MUSICXX_EXTERN_PLUGIN_ROOT_DIR}/resource/font/example-font.ttf")
  install(FILES "${MUSICXX_EXTERN_PLUGIN_ROOT_DIR}/resource/font/example-font.ttf"
    DESTINATION "plugins/example_js_font/resource/font")
endif ()

if (TARGET musicxx_extern_plugin_test)
  install(TARGETS musicxx_extern_plugin_test RUNTIME DESTINATION bin)
endif ()
