cmake_minimum_required(VERSION 3.12)
project(Astrolog32 VERSION 0.1)

# 线程库：timezone 模块用 std::mutex 保护 IANA 数据表的一次性初始化；
# 显式链接 Threads::Threads，避免在 Alpine(musl)/旧 glibc 上出现弱符号近空实现。
set(THREADS_PREFER_PTHREAD_FLAG ON)
find_package(Threads REQUIRED)

# 设置C++标准
set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# 设置默认构建类型（单配置生成器）
if (NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Debug)
endif()

# Debug 模式配置 - 分别针对不同编译器设置调试信息选项
if(MSVC)
    set(CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG} /Zi /RTC1")
    set(CMAKE_C_FLAGS_DEBUG "${CMAKE_C_FLAGS_DEBUG} /Zi /RTC1")
else()
    set(CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG} -g -ggdb")
    set(CMAKE_C_FLAGS_DEBUG "${CMAKE_C_FLAGS_DEBUG} -g -ggdb")
endif()

# Release 模式配置
if(MSVC)
    set(CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} /O2")
    set(CMAKE_C_FLAGS_RELEASE "${CMAKE_C_FLAGS_RELEASE} /O2")
else()
    set(CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} -O3")
    set(CMAKE_C_FLAGS_RELEASE "${CMAKE_C_FLAGS_RELEASE} -O3")
endif()

# 平台相关定义
if(WIN32)
    add_definitions(-DWIN32 -D_WINDOWS)
    add_compile_options("$<$<C_COMPILER_ID:MSVC>:/utf-8>")
    add_compile_options("$<$<CXX_COMPILER_ID:MSVC>:/utf-8>")
    
    # 添加MSVC特定的编译选项
    if(MSVC)
        # 启用运行时库检查和安全增强
        add_compile_options(/W3)           # 警告级别3
        add_compile_options(/EHsc)         # 启用C++异常处理
        
        # 链接器选项
        set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} /MANIFEST:NO")
        set(CMAKE_SHARED_LINKER_FLAGS "${CMAKE_SHARED_LINKER_FLAGS} /MANIFEST:NO")
        set(CMAKE_MODULE_LINKER_FLAGS "${CMAKE_MODULE_LINKER_FLAGS} /MANIFEST:NO")
    endif()
    
    set(PLATFORM_DIR "windows")
    # 强制使用x86架构
    set(SWE_ARCH_DIR "x86")
elseif(APPLE)
    add_definitions(-DMACOS)
    set(PLATFORM_DIR "macos")
elseif(UNIX AND NOT APPLE)
    if(CMAKE_SYSTEM_NAME MATCHES "Android")
        add_definitions(-DANDROID)
        set(PLATFORM_DIR "android")
    elseif(CMAKE_SYSTEM_NAME MATCHES "FreeBSD")
        add_definitions(-DFREEBSD)
        set(PLATFORM_DIR "FreeBSD")
    else()
        add_definitions(-DLINUX)
        # GCC/Clang 编译器：指定输入和执行编码
        add_compile_options(-finput-charset=UTF-8)
        add_compile_options(-fexec-charset=UTF-8)
        set(PLATFORM_DIR "linux")
    endif()
endif()

# 设置库文件输出目录
set(LIB_OUTPUT_DIR ${CMAKE_CURRENT_SOURCE_DIR}/lib/${PLATFORM_DIR})
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${LIB_OUTPUT_DIR})
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY_DEBUG ${LIB_OUTPUT_DIR}/Debug)
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY_RELEASE ${LIB_OUTPUT_DIR}/Release)

# 设置可执行文件输出目录
set(EXEC_OUTPUT_DIR ${CMAKE_CURRENT_SOURCE_DIR}/bin/${PLATFORM_DIR})
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${EXEC_OUTPUT_DIR})
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_DEBUG ${EXEC_OUTPUT_DIR}/Debug)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_RELEASE ${EXEC_OUTPUT_DIR}/Release)

# ============================================================
# 星历数据文件随包部署（data/ephe → 各 exe 输出目录旁的 ephe/）
# ------------------------------------------------------------
# 无这些数据文件时 Swiss Ephemeris 会静默回退内置 Moshier 档（行星优于
# 0.1"、月亮约 3"）；部署 DE431 文件制后达业界标杆 0.001"。
# 运行时由 SetEphemerisPath()/ResolveDataFile() 按
# "CWD → CWD/ephe → exe 目录 → exe 目录/ephe" 顺序定位，故任意 CWD 可用。
# 详见 docs/ACCURACY-BASELINE.md。
set(EPHE_DATA_SRC "${CMAKE_CURRENT_SOURCE_DIR}/data/ephe")
if(EXISTS "${EPHE_DATA_SRC}")
  add_custom_target(ephe_data ALL
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${EPHE_DATA_SRC}" "${EXEC_OUTPUT_DIR}/ephe"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${EPHE_DATA_SRC}" "${EXEC_OUTPUT_DIR}/Debug/ephe"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${EPHE_DATA_SRC}" "${EXEC_OUTPUT_DIR}/Release/ephe"
    COMMENT "Deploying Swiss Ephemeris data files (.se1 / sefstars.txt)")
  install(DIRECTORY "${EPHE_DATA_SRC}/" DESTINATION ephe)
endif()

# ============================================================
# IANA tzdata（历史时区库）—— AstrologAsStar 绝对精度配套
# ------------------------------------------------------------
# 与 ephe_data 同源动机：数据文件必须与可执行文件同生共死（pipeline #98 教训）。
# 干净构建下若 bin/<plat>/<cfg>/tz/ 缺失，ResolveZone* 会回退 LMT 或抛异常，
# 而非静默给出错误偏移。故也挂为 ALL 目标并加入下方可执行依赖循环。
set(TZ_DATA_SRC "${CMAKE_CURRENT_SOURCE_DIR}/data/tz")
if(EXISTS "${TZ_DATA_SRC}")
  add_custom_target(tz_data ALL
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${TZ_DATA_SRC}" "${EXEC_OUTPUT_DIR}/tz"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${TZ_DATA_SRC}" "${EXEC_OUTPUT_DIR}/Debug/tz"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${TZ_DATA_SRC}" "${EXEC_OUTPUT_DIR}/Release/tz"
    COMMENT "Deploying IANA tzdata (africa/asia/.../zone1970.tab, version 2026d)")
  install(DIRECTORY "${TZ_DATA_SRC}/" DESTINATION tz)
endif()

# ------------------------------------------------------------
# 城市 Atlas 数据部署（golden 原版内建表抽取，见 scripts/extract-atlas.py）。
# 与 tz_data 同源动机：data/atlas/ 缺失时 --city/--autocity 退化为无结果，
# --autozone 也退回 zone1970.tab 的 403 个代表点（北京会被判成 Asia/Pyongyang）。
# 故同样挂为 ALL 目标并加入下方可执行依赖循环。
set(ATLAS_DATA_SRC "${CMAKE_CURRENT_SOURCE_DIR}/data/atlas")
if(EXISTS "${ATLAS_DATA_SRC}")
  add_custom_target(atlas_data ALL
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${ATLAS_DATA_SRC}" "${EXEC_OUTPUT_DIR}/atlas"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${ATLAS_DATA_SRC}" "${EXEC_OUTPUT_DIR}/Debug/atlas"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${ATLAS_DATA_SRC}" "${EXEC_OUTPUT_DIR}/Release/atlas"
    COMMENT "Deploying city atlas (atlas.txt + regions.txt, 26707 cities from golden atlas.h)")
  install(DIRECTORY "${ATLAS_DATA_SRC}/" DESTINATION atlas)
endif()

# ---- HowardHinnant/date 库（vendored，仅 tz 部分，C++17）----
add_library(astrolog_tz STATIC ${CMAKE_CURRENT_SOURCE_DIR}/vendor/date/src/tz.cpp)
set_target_properties(astrolog_tz PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
target_include_directories(astrolog_tz PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/vendor/date/include)
# ★ 跨平台锁定「离线 + 捆绑 IANA 源文本」模式（PUBLIC 传播到所有消费者）：
#   USE_OS_TZDB=0   所有平台都解析 data/tz 下的 IANA **源码文本**（而非读系统
#                   /usr/share/zoneinfo），保证 Windows/Linux/容器 三端用同一份
#                   tzdata 2026d，结果可复现。Windows 下该值本就是 0，显式写死。
#   HAS_REMOTE_API=0  date 库在非 Windows 下默认 =1，会 #include <curl/curl.h>
#                   并尝试联网下载 —— 而 CI builder 镜像只装 cmake/make/g++，
#                   无 libcurl-dev，**Linux 构建会直接编译失败**；同时联网也
#                   破坏封闭性。故显式关掉（curl 代码全部在该宏守卫内）。
target_compile_definitions(astrolog_tz PUBLIC USE_OS_TZDB=0 HAS_REMOTE_API=0)
target_link_libraries(astrolog_tz PUBLIC Threads::Threads)
if(WIN32)
  # tz.cpp 在 Windows 下用到 COM API（CoTaskMemFree 等）
  target_link_libraries(astrolog_tz PUBLIC ole32)
endif()

# ---- 本仓时区解析模块（C++17，依赖 date 库 + 核心库 GetExecutableDirectory 等）----
add_library(astro_timezone STATIC ${CMAKE_CURRENT_SOURCE_DIR}/src/core/timezone.cpp)
set_target_properties(astro_timezone PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
target_include_directories(astro_timezone PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/vendor/date/include)
target_link_libraries(astro_timezone PUBLIC astrolog_tz astrolog32)

# ---- 城市 Atlas 模块（C++17；依赖 astro_timezone 做 zone 解析）----
# 与 timezone.cpp 同样从 SOURCES glob 中摘出：它依赖 C++17 的 astro_timezone，
# 若编进 C++11 的 astrolog32 会形成「astrolog32 ↔ astro_timezone」循环链接。
add_library(astro_atlas STATIC ${CMAKE_CURRENT_SOURCE_DIR}/src/core/atlas.cpp)
set_target_properties(astro_atlas PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
target_include_directories(astro_atlas PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/vendor/date/include)
target_link_libraries(astro_atlas PUBLIC astro_timezone)

# 设置DLL文件输出目录
set(DLL_OUTPUT_DIR ${CMAKE_CURRENT_SOURCE_DIR}/bin/${PLATFORM_DIR})
set(DLL_OUTPUT_DIR_DEBUG ${DLL_OUTPUT_DIR}/Debug)
set(DLL_OUTPUT_DIR_RELEASE ${DLL_OUTPUT_DIR}/Release)
# ============================================================
# SWE (Swiss Ephemeris) —— 源码构建（替代预编译 libswe.a）
# ------------------------------------------------------------
# SWE 以 git submodule 引入（astroproject/swe/swisseph，GitHub 官方原版）。
# 不再依赖预编译库：源码随仓库构建，避免平台/ABI 不匹配
# （此前预编译库在 musl 下缺 fseeko64 符号即为此类问题）。
# 官方 Makefile 的 SWEOBJ 即为下列 9 个源文件。
# ============================================================
set(SWE_SOURCE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/swe/swisseph)

set(SWE_LIB_SRCS
    ${SWE_SOURCE_DIR}/swedate.c
    ${SWE_SOURCE_DIR}/swehouse.c
    ${SWE_SOURCE_DIR}/swejpl.c
    ${SWE_SOURCE_DIR}/swemmoon.c
    ${SWE_SOURCE_DIR}/swemplan.c
    ${SWE_SOURCE_DIR}/sweph.c
    ${SWE_SOURCE_DIR}/swephlib.c
    ${SWE_SOURCE_DIR}/swecl.c
    ${SWE_SOURCE_DIR}/swehel.c
)

# SWE 静态库（源码构建）
add_library(swe STATIC ${SWE_LIB_SRCS})
target_include_directories(swe PUBLIC ${SWE_SOURCE_DIR})

if(WIN32)
    # MSVC 下 SWE 需 MSDOS 宏以启用 _fseeki64（见 swejpl.c）
    target_compile_definitions(swe PRIVATE MSDOS)
else()
    # Unix 系：64 位文件偏移（swejpl.c 亦自带 _FILE_OFFSET_BITS 64）
    target_compile_definitions(swe PRIVATE _FILE_OFFSET_BITS=64)
endif()

# 官方 Makefile: LIBS = -lm -ldl (Linux)
if(UNIX AND NOT APPLE)
    target_link_libraries(swe PUBLIC m)
    find_library(SWE_DL_LIB dl)
    if(SWE_DL_LIB)
        target_link_libraries(swe PUBLIC ${SWE_DL_LIB})
    endif()
endif()

# ============================================================
# 项目静态库 astrolog32
# ============================================================
include_directories(include)
include_directories(include/core)
include_directories(include/models)
include_directories(include/data)
include_directories(include/utils)
include_directories(swe)                   # 自定义补丁头（swe_sidtime_args.h）
include_directories(${SWE_SOURCE_DIR})      # SWE 官方源码头文件

# 查找所有源文件
file(GLOB_RECURSE SOURCES "src/*.cpp")
# timezone.cpp 单独以 C++17 编译（依赖 HowardHinnant/date 库），放 astro_timezone
# 静态库，避免与全局 C++11 标准冲突，也避免被 astrolog32 重复编译。
list(REMOVE_ITEM SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/src/core/timezone.cpp")
# atlas.cpp 同类：它依赖 C++17 的 astro_timezone，编进 C++11 的 astrolog32 会
# 形成循环链接，故同样摘出，由 astro_atlas 静态库单独编译。
list(REMOVE_ITEM SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/src/core/atlas.cpp")

# 创建静态库（含 SWE 自定义补丁 swe_sidtime_args.c）
add_library(astrolog32 STATIC ${SOURCES}
    ${CMAKE_CURRENT_SOURCE_DIR}/swe/swe_sidtime_args.c)

# 设置包含目录
target_include_directories(astrolog32 PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/swe
    ${SWE_SOURCE_DIR}
)

# 添加预处理器定义，表示我们正在构建静态库
target_compile_definitions(astrolog32 PUBLIC ASTROLOG32_STATIC_LIB)

# 链接 SWE（PUBLIC 传递到可执行文件）
target_link_libraries(astrolog32 PUBLIC swe)

# ============================================================
# 测试可执行文件
# ============================================================
add_executable(astrolog32_oldmain test/oldmain.cpp)
target_link_libraries(astrolog32_oldmain astrolog32)

if(WIN32 AND MSVC)
    target_compile_definitions(astrolog32_oldmain PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

add_executable(astrolog32_apimainchart test/apimainchart.cpp)
target_link_libraries(astrolog32_apimainchart astrolog32)

if(WIN32 AND MSVC)
    target_compile_definitions(astrolog32_apimainchart PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

add_executable(astrolog32_apichart2 test/apichart2.cpp)
target_link_libraries(astrolog32_apichart2 astrolog32)

if(WIN32 AND MSVC)
    target_compile_definitions(astrolog32_apichart2 PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

# ============================================================
# P0.3 — astrolog32-cli (real command-line interface)
# ============================================================
add_executable(astrolog32-cli cli/main.cpp)
target_link_libraries(astrolog32-cli astrolog32 astro_timezone astro_atlas)

if(WIN32 AND MSVC)
    target_compile_definitions(astrolog32-cli PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

# ============================================================
# P0.4 — CTest：API 冒烟单测 + 金样 diff（run CLI → diff golden）
# ============================================================
enable_testing()

# 单元冒烟测试（无 gtest 依赖，断言失败返回非零）
add_executable(astrolog32_unit test/unit/unit_smoke.cpp)
target_link_libraries(astrolog32_unit astrolog32)
if(WIN32 AND MSVC)
    target_compile_definitions(astrolog32_unit PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
add_test(NAME unit_smoke COMMAND astrolog32_unit)

# P1.1 — 配置层（原版 dat 格式开关解释器）单测
add_executable(astrolog32_unit_config test/unit/unit_config.cpp)
target_link_libraries(astrolog32_unit_config astrolog32)
if(WIN32 AND MSVC)
    target_compile_definitions(astrolog32_unit_config PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
add_test(NAME unit_config COMMAND astrolog32_unit_config)

# P1.5/A5 — 阿拉伯点 177 引擎单测（福点/精神点 == CastChart 内联 + golden 锚点）
add_executable(astrolog32_unit_arabic test/unit/unit_arabic.cpp)
target_link_libraries(astrolog32_unit_arabic astrolog32)
if(WIN32 AND MSVC)
    target_compile_definitions(astrolog32_unit_arabic PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
add_test(NAME unit_arabic COMMAND astrolog32_unit_arabic)

# A7 — 格局识别 API（DetectGrands）合成网格单测
add_executable(astrolog32_unit_grands test/unit/unit_grands.cpp)
target_link_libraries(astrolog32_unit_grands astrolog32)
if(WIN32 AND MSVC)
    target_compile_definitions(astrolog32_unit_grands PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
add_test(NAME unit_grands COMMAND astrolog32_unit_grands)

# P2/A8 — 次限推进链单测（delta=0 golden 恒等 + 前向 sanity）
add_executable(astrolog32_unit_progress test/unit/unit_progress.cpp)
target_link_libraries(astrolog32_unit_progress astrolog32)
if(WIN32 AND MSVC)
    target_compile_definitions(astrolog32_unit_progress PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
add_test(NAME unit_progress COMMAND astrolog32_unit_progress)

# P2/A8-1 — 行运盘单测（rcTransit == 目标盘 → 金样继承）
add_executable(astrolog32_unit_transit test/unit/unit_transit.cpp)
target_link_libraries(astrolog32_unit_transit astrolog32)
if(WIN32 AND MSVC)
    target_compile_definitions(astrolog32_unit_transit PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
add_test(NAME unit_transit COMMAND astrolog32_unit_transit)

# P2/A8-2 — 太阳/月亮弧方向单测（构造恒等 + delta0）
add_executable(astrolog32_unit_solararc test/unit/unit_solararc.cpp)
target_link_libraries(astrolog32_unit_solararc astrolog32)
if(WIN32 AND MSVC)
    target_compile_definitions(astrolog32_unit_solararc PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
add_test(NAME unit_solararc COMMAND astrolog32_unit_solararc)

# P2/A9-0 — 太阳返照解算单测（天文定义：moment Sun == natal Sun）
add_executable(astrolog32_unit_returns test/unit/unit_returns.cpp)
target_link_libraries(astrolog32_unit_returns astrolog32)
if(WIN32 AND MSVC)
    target_compile_definitions(astrolog32_unit_returns PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
add_test(NAME unit_returns COMMAND astrolog32_unit_returns)

# P2/A10-1 — 合成盘单测（恒等自反 + 中点公式 + 宫头 180 校正 + 全局泄漏回归）
add_executable(astrolog32_unit_composite test/unit/unit_composite.cpp)
target_link_libraries(astrolog32_unit_composite astrolog32)
if(WIN32 AND MSVC)
    target_compile_definitions(astrolog32_unit_composite PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
add_test(NAME unit_composite COMMAND astrolog32_unit_composite)

# P2/A10-2 — 时空中点单测（自反==本命 + 对称 A↔B + 时空中点 Oracle + 全局泄漏回归）
add_executable(astrolog32_unit_midpoint test/unit/unit_midpoint.cpp)
target_link_libraries(astrolog32_unit_midpoint astrolog32)
if(WIN32 AND MSVC)
    target_compile_definitions(astrolog32_unit_midpoint PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
add_test(NAME unit_midpoint COMMAND astrolog32_unit_midpoint)

# P2/A10-3 — 关系网格单测（对称 A↔B + 角度自洽 + asp 合法 token + 全局泄漏 + JSON 一致）
add_executable(astrolog32_unit_synastry test/unit/unit_synastry.cpp)
target_link_libraries(astrolog32_unit_synastry astrolog32)
if(WIN32 AND MSVC)
    target_compile_definitions(astrolog32_unit_synastry PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
add_test(NAME unit_synastry COMMAND astrolog32_unit_synastry)

# P2/A15 — 日月食表单测（@0503/@0504 头标记 + 条数/升序 + 极大时刻距角极值自洽
#           + 2026 已知食锚定 + JSON 一致 + 全局泄漏回归）
add_executable(astrolog32_unit_eclipse test/unit/unit_eclipse.cpp)
target_link_libraries(astrolog32_unit_eclipse astrolog32)
if(WIN32 AND MSVC)
    target_compile_definitions(astrolog32_unit_eclipse PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
add_test(NAME unit_eclipse COMMAND astrolog32_unit_eclipse)

# P3-A — 行星时段单测（@0601 头标记 + 周首日主宰 + 24 时 Chaldean 周期 + 昼/夜均分
#           + 当前时 containment + 移植 PHs 表 == golden 护栏）
add_executable(astrolog32_unit_planetary_hours test/unit/unit_planetary_hours.cpp)
target_link_libraries(astrolog32_unit_planetary_hours astrolog32)
if(WIN32 AND MSVC)
    target_compile_definitions(astrolog32_unit_planetary_hours PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
add_test(NAME unit_planetary_hours COMMAND astrolog32_unit_planetary_hours)

# L1 共享领域层契约测试（经度符号 / 时区口径 / 守护星表唯一事实源）
add_executable(astrolog32_unit_domain test/unit/unit_domain.cpp)
target_link_libraries(astrolog32_unit_domain astrolog32)
if(WIN32 AND MSVC)
    target_compile_definitions(astrolog32_unit_domain PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
add_test(NAME unit_domain COMMAND astrolog32_unit_domain)

# P3-B 小限 Profection 单测（oracle：标准占星事实 + 自洽）
add_executable(astrolog32_unit_profection test/unit/unit_profection.cpp)
target_link_libraries(astrolog32_unit_profection astrolog32)
if(WIN32 AND MSVC)
    target_compile_definitions(astrolog32_unit_profection PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
add_test(NAME unit_profection COMMAND astrolog32_unit_profection)

# P3-D 法达 Firdaria 单测（oracle：75 年周期表 + 昼夜 sect + 子周期均分 + 边界）
add_executable(astrolog32_unit_firdaria test/unit/unit_firdaria.cpp)
target_link_libraries(astrolog32_unit_firdaria astrolog32)
if(WIN32 AND MSVC)
    target_compile_definitions(astrolog32_unit_firdaria PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
add_test(NAME unit_firdaria COMMAND astrolog32_unit_firdaria)

# P0 生物节律 Biorhythm 单测（oracle：标准正弦公式 + 奇偶对称 + 窗口语义）
add_executable(astrolog32_unit_biorhythm test/unit/unit_biorhythm.cpp)
target_link_libraries(astrolog32_unit_biorhythm astrolog32)
if(WIN32 AND MSVC)
    target_compile_definitions(astrolog32_unit_biorhythm PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
add_test(NAME unit_biorhythm COMMAND astrolog32_unit_biorhythm)

# P2/A8-A9 动态盘 JSON 通道单测（envelope + 身份恒等：次限/行运/太阳弧 delta=0、
# 太阳返照/月亮返照关键体回本命；补齐此前仅 @0203 文本缺 JSON 变体的 5 个 API）
add_executable(astrolog32_unit_dynamic_json test/unit/unit_dynamic_json.cpp)
target_link_libraries(astrolog32_unit_dynamic_json astrolog32)
if(WIN32 AND MSVC)
    target_compile_definitions(astrolog32_unit_dynamic_json PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
add_test(NAME unit_dynamic_json COMMAND astrolog32_unit_dynamic_json)

# P3-C 十年主星 Decennial 单测（oracle：迦勒底/黄道序 + 3870 天主周期步长
# + 子周期长度与行星序 + 49 条结构 + @0605 机器文本；原版无 CLI 开关→无金样）
add_executable(astrolog32_unit_decennial test/unit/unit_decennial.cpp)
target_link_libraries(astrolog32_unit_decennial astrolog32)
if(WIN32 AND MSVC)
    target_compile_definitions(astrolog32_unit_decennial PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
add_test(NAME unit_decennial COMMAND astrolog32_unit_decennial)

# 历史时区库单测（IANA tzdata + LMT 回退；无金样，纯 oracle 校验约定自洽）
# 链接 astro_timezone（C++17，含 date 库 + astrolog32 核心库 GetExecutableDirectory 等）。
add_executable(astrolog32_unit_timezone test/unit/unit_timezone.cpp)
set_target_properties(astrolog32_unit_timezone PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
target_link_libraries(astrolog32_unit_timezone astro_timezone)
if(WIN32 AND MSVC)
    target_compile_definitions(astrolog32_unit_timezone PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
add_test(NAME unit_timezone COMMAND astrolog32_unit_timezone)

# 城市 Atlas 单测（golden 内建表抽取；无金样，纯 oracle：表内容/检索/区域名/最近邻）
add_executable(astrolog32_unit_atlas test/unit/unit_atlas.cpp)
set_target_properties(astrolog32_unit_atlas PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
target_link_libraries(astrolog32_unit_atlas astro_atlas)
if(WIN32 AND MSVC)
    target_compile_definitions(astrolog32_unit_atlas PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
add_test(NAME unit_atlas COMMAND astrolog32_unit_atlas)

# P3-G 黄道释放 Zodiacal Releasing 单测（oracle：L1/L2 段长 = 星座年限×年长
# + LB 触发条件与对宫跳转 + 埃及年/27cap 开关 + @0606 机器文本；同 P3-C 无金样）
add_executable(astrolog32_unit_zodrel test/unit/unit_zodrel.cpp)
target_link_libraries(astrolog32_unit_zodrel astrolog32)
if(WIN32 AND MSVC)
    target_compile_definitions(astrolog32_unit_zodrel PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
add_test(NAME unit_zodrel COMMAND astrolog32_unit_zodrel)

# P1-R 互容/接纳 Reception 单测（oracle：入庙表 = golden rulesT、擢升表 =
# golden rulesT2 + 入庙/擢升单向与互容判定 + @0607 机器文本；GUI-only → 无金样）
add_executable(astrolog32_unit_reception test/unit/unit_reception.cpp)
target_link_libraries(astrolog32_unit_reception astrolog32)
if(WIN32 AND MSVC)
    target_compile_definitions(astrolog32_unit_reception PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
add_test(NAME unit_reception COMMAND astrolog32_unit_reception)

# P1-H 宫主星 House Lords 单测（oracle：逐宫 lord = 宫头落座传统守护星 +
# lordHouse 落宫 + proseIndex 扁平下标 + 命主星一致 + @0608 机器文本；无金样）
add_executable(astrolog32_unit_houselord test/unit/unit_houselord.cpp)
target_link_libraries(astrolog32_unit_houselord astrolog32)
target_compile_definitions(astrolog32_unit_houselord PRIVATE
    HOUSELORD_PROSE_JSON="${CMAKE_CURRENT_SOURCE_DIR}/data/houselord_prose.json")
if(WIN32 AND MSVC)
    target_compile_definitions(astrolog32_unit_houselord PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
add_test(NAME unit_houselord COMMAND astrolog32_unit_houselord)

# P2 分盘族「映点 / 反映点 / 十二分盘」Antiscia 单测
# （oracle：古典轴映射 + 对合性 + golden 12 分变体 ≠ 经典 12·lon +
#   球面天文 sin(decl) 交叉 + @0609 机器文本/JSON；CLI 不可达故无金样）
add_executable(astrolog32_unit_antiscia test/unit/unit_antiscia.cpp)
target_link_libraries(astrolog32_unit_antiscia astrolog32)
if(WIN32 AND MSVC)
    target_compile_definitions(astrolog32_unit_antiscia PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
add_test(NAME unit_antiscia COMMAND astrolog32_unit_antiscia)

# P2 次级盘型「3D 轨道坐标表」Orbit 单测
# （真金样锚点：原版 -S 顶层 CLI 可达 → test/gen_orig_orbit_goldens.py 8 场景
#   + verify_cli 的 orbit 模式；另锁纯函数 len==sqrt(x²+y²+z²) / 定宽 4 字符名 /
#   默认 11 行 / 太阳 |r|≈1 AU 与月亮 |r|<0.01 AU / JSON 结构）
add_executable(astrolog32_unit_orbit test/unit/unit_orbit.cpp)
target_link_libraries(astrolog32_unit_orbit astrolog32)
if(WIN32 AND MSVC)
    target_compile_definitions(astrolog32_unit_orbit PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
add_test(NAME unit_orbit COMMAND astrolog32_unit_orbit)

# P2 次级盘型「地平方位/高度表」Horizon 单测（-Z / -Z0）
# （真金样锚点：原版 -Z/-Z0 顶层 CLI 可达 → test/gen_orig_horizon_goldens.py
#   8 场景 × 2 形态 + verify_cli 的 horizon / horizon-prime 模式；另锁纯函数
#   结构不变量 / 定宽 8 字符名 / 默认 14 行（含 For/Asc/MC）/ 北京盘金样锚点
#   （兼作 DegMin 编码回归护栏）/ JSON 结构）
add_executable(astrolog32_unit_horizon test/unit/unit_horizon.cpp)
target_link_libraries(astrolog32_unit_horizon astrolog32)
if(WIN32 AND MSVC)
    target_compile_definitions(astrolog32_unit_horizon PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
add_test(NAME unit_horizon COMMAND astrolog32_unit_horizon)

# P2 次级盘型「Gauquelin 36 扇区表」Sector 单测（-l / -l0）
# （真金样锚点：原版 -l/-l0 顶层 CLI 可达 → test/gen_orig_sector_goldens.py
#   8 场景 × 2 形态 + verify_cli 的 sector / sector-approx 模式；另锁纯函数
#   sec==(360-lon)/10+1 / pluszone 之和恒 14 / pctPlus≈38.89 / 默认 27 行 /
#   北京盘锚点（Sun=9 Moon=24 等）/ domal 翻转护栏 / JSON 结构）
add_executable(astrolog32_unit_sector test/unit/unit_sector.cpp)
target_link_libraries(astrolog32_unit_sector astrolog32)
if(WIN32 AND MSVC)
    target_compile_definitions(astrolog32_unit_sector PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
add_test(NAME unit_sector COMMAND astrolog32_unit_sector)

# P2 次级盘型「行星影响力」Influence 单测（-j / -j0，@0614）
# （真金样锚点：原版 -j/-j0 顶层 CLI 可达 → test/gen_orig_influence_goldens.py
#   8 场景 × 2 形态 + verify_cli 的 influence / influence-planets 模式；另锁
#   Part A/B/C 三族行数（14/12/12/14）、四族 rank 排列、合计自洽、pct 归一、
#   北京盘锚点（Sun/Mars/Moon + S/H/C 关键行）、`-j0`=仅 Part A 且 Part A 逐位
#   相同（Part B/C 纯追加）、连跑两次逐字节稳定、关系盘守卫。★ golden Part C 含
#   越界 UB ⇒ verify_cli 用自洽豁免，本单测只对未污染行取锚点）
add_executable(astrolog32_unit_influence test/unit/unit_influence.cpp)
target_link_libraries(astrolog32_unit_influence astrolog32)
if(WIN32 AND MSVC)
    target_compile_definitions(astrolog32_unit_influence PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
add_test(NAME unit_influence COMMAND astrolog32_unit_influence)

# P2 次级盘型「星体关系图表」Astro-Graph 单测（-L，@0615）
# （真金样锚点：原版 -L / -L<n> 顶层 CLI 可达 → test/gen_orig_astrograph_goldens.py
#   8 场景 × 默认步长 5 + 3 场景 × 步长 20/40 + verify_cli 的 astrograph 模式；另锁
#   AstrographObjName3 的 NUL 截断怪癖、lats 数公式 160/step+1、IC≡MC+180、
#   北京盘线位锚点（兼作 DegMin 编码回归护栏）、表头逐字节（第 27 列 "10" 仅 4 字符）、
#   表体 72 行、JSON 结构。★ 本片不含 `-L0`（交叉表金样不可复现，挂账））
add_executable(astrolog32_unit_astrograph test/unit/unit_astrograph.cpp)
target_link_libraries(astrolog32_unit_astrograph astrolog32)
if(WIN32 AND MSVC)
    target_compile_definitions(astrolog32_unit_astrograph PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
add_test(NAME unit_astrograph COMMAND astrolog32_unit_astrograph)

# P2 第七片「日内地平升落搜索」In-Day Horizon 单测（-Zd，@0616）
# （真金样锚点：原版 -Zd 顶层 CLI 可达 → test/gen_orig_inday_horizon_goldens.py
#   8 场景 + verify_cli 的 inday-horizon 模式；另锁 @0616 结构 / 值域 / 双排序 /
#   确定性 / Sun 恰 4 事件{rise,set,culmup,culmlo}（兼 DegMin 回归护栏））
add_executable(astrolog32_unit_inday_horizon test/unit/unit_inday_horizon.cpp)
target_link_libraries(astrolog32_unit_inday_horizon astrolog32)
if(WIN32 AND MSVC)
    target_compile_definitions(astrolog32_unit_inday_horizon PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
add_test(NAME unit_inday_horizon COMMAND astrolog32_unit_inday_horizon)

# P4-A13「主限方向」Primary Directions PD-1a 单测（--primdir，@0617）
# （派生金样：原版 astrolog32 3.51 console 变体 -pd 全表 → 过滤派生角度方向子集（26 行）
#   → verify_cli 的 primdir 模式；另锁 @0617 结构 / 值域 / arc 升序 / 确定性 /
#   ★锚点兼 Secondary Motion 回归护栏：Trigon Moon→Asc=14.181、Quinqunx Moon→MC=11.028
#   —— 若 pdsecmotion 被关会退回 13.551 / 10.611，断言立刻红）
add_executable(astrolog32_unit_primdir test/unit/unit_primdir.cpp)
target_link_libraries(astrolog32_unit_primdir astrolog32)
if(WIN32 AND MSVC)
    target_compile_definitions(astrolog32_unit_primdir PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
add_test(NAME unit_primdir COMMAND astrolog32_unit_primdir)

# P2 分盘族「九分盘 D9 / gNavamsa=54」单测
# （真金样锚点：原版 --o0 + -9 可达 → 纯函数 Navamsa() 逐位对拍；
#   另锁 unit 保留 / 值域 / ≠ 经典 12·lon 变体 / 星座起点映射表）
add_executable(astrolog32_unit_navamsa test/unit/unit_navamsa.cpp)
target_link_libraries(astrolog32_unit_navamsa astrolog32)
if(WIN32 AND MSVC)
    target_compile_definitions(astrolog32_unit_navamsa PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
add_test(NAME unit_navamsa COMMAND astrolog32_unit_navamsa)

# -R 对象可见性族（-R/-R0/-R1/-RC/-Ru/-RU/-RT + 对象名/数字索引/多对象）单测
#  ① AstroParseObjectName：原版 NParseSz(pmObjectEn) 文法（去空白 / "IC" 补空格 /
#     长度≥3 走名表前三字符匹配 / 否则 atoi 回退）
#  ② ConfigProcessTokens 的 case 'R'：子开关只认 {0,1,C,u,U}；无子开关时按
#     「下一参数能否解析为对象」决定是否先做裸 -R 默认翻转（oChi..oVesta +
#     oLil..oEP）再消费对象序列；-RT 改作用 ignore2；越界对象报错。
#  （真金样锚点见 test/golden/*.R*.golden.txt，mode=restrict）
add_executable(astrolog32_unit_restrict test/unit/unit_restrict.cpp)
target_link_libraries(astrolog32_unit_restrict astrolog32)
if(WIN32 AND MSVC)
    target_compile_definitions(astrolog32_unit_restrict PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
add_test(NAME unit_restrict COMMAND astrolog32_unit_restrict)

# P2/A11 泛音盘 Harmonic 单测（真金样：原版 `-x N` 可达 → lon'=Mod(lon×N) +
#   宫头 quirk IC/5th/6th/Des/8th/9th 不变 + N==1 恒等 + 真金样锚点 N=3/36）
add_executable(astrolog32_unit_harmonic test/unit/unit_harmonic.cpp)
target_link_libraries(astrolog32_unit_harmonic astrolog32)
if(WIN32 AND MSVC)
    target_compile_definitions(astrolog32_unit_harmonic PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
add_test(NAME unit_harmonic COMMAND astrolog32_unit_harmonic)

# P0 公历日历 Calendar 单测（oracle：星期/闰年/1582 换历/月历与年历网格）
add_executable(astrolog32_unit_calendar test/unit/unit_calendar.cpp)
target_link_libraries(astrolog32_unit_calendar astrolog32)
if(WIN32 AND MSVC)
    target_compile_definitions(astrolog32_unit_calendar PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
add_test(NAME unit_calendar COMMAND astrolog32_unit_calendar)

# P0 星历表 Ephemeris 单测（oracle：列集合/行数/值域/天文锚/整年模式）
add_executable(astrolog32_unit_ephemtable test/unit/unit_ephemtable.cpp)
target_link_libraries(astrolog32_unit_ephemtable astrolog32)
if(WIN32 AND MSVC)
    target_compile_definitions(astrolog32_unit_ephemtable PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
add_test(NAME unit_ephemtable COMMAND astrolog32_unit_ephemtable)

# P2 第八片 — 印度占星 Jyotish 单测（gJyotish=41 菜单专属 → oracle：
# Graha 映射 + Rashi/Nakshatra 数学 + 对冲 + 19 档分盘表 + 幂等 + 双通道同源）
add_executable(astrolog32_unit_jyotish test/unit/unit_jyotish.cpp)
target_link_libraries(astrolog32_unit_jyotish astrolog32)
if(WIN32 AND MSVC)
    target_compile_definitions(astrolog32_unit_jyotish PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
add_test(NAME unit_jyotish COMMAND astrolog32_unit_jyotish)

# 金样对拍：运行 astrolog32-cli → 与 test/golden/*.golden.txt 逐字段 diff
# （需要 Python3 解释器；未找到时跳过注册，可手动跑 test/verify_cli.py）
find_package(Python3 COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND)
    add_test(NAME golden_diff
        COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/../test/verify_cli.py
            $<TARGET_FILE:astrolog32-cli>)
    # P1.5/A5 — 阿拉伯点二次 oracle：python 独立解码公式 DSL → 与引擎逐点对拍
    add_test(NAME arabic_oracle
        COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/../test/verify_arabic.py
            $<TARGET_FILE:astrolog32-cli>
            $<TARGET_FILE:astrolog32_unit_arabic>)
    # A7① — 真实盘格局计数：本地 --grands 与 golden -g0 计数 fixture 对拍
    add_test(NAME grands_oracle
        COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/../test/verify_grands.py
            $<TARGET_FILE:astrolog32-cli>)
endif()

# 安装规则
install(TARGETS astrolog32
    ARCHIVE DESTINATION lib/${PLATFORM_DIR}
    LIBRARY DESTINATION lib/${PLATFORM_DIR}
)
install(DIRECTORY include/ DESTINATION include)

# ============================================================
# 星历数据必须与可执行文件同生共死（2026-09-15 修复）
# ------------------------------------------------------------
# ephe_data 是独立的 ALL 目标，因此 `cmake --build --target <某个 exe>`
# **不会**顺带构建它 —— CI 的 golden_diff_* 正是这么调的，结果干净构建下
# bin/<platform>/<Config>/ephe/ 从未生成，SWE 静默回退内置 Moshier 档，
# 而 383 份金样已是 DE431 档 ⇒ 248 项对拍失败（pipeline #98）。
# 给每个可执行目标挂上依赖后，无论以何种方式构建任一 exe，数据必然到位。
if(TARGET ephe_data OR TARGET tz_data OR TARGET atlas_data)
    get_property(_all_targets DIRECTORY . PROPERTY BUILDSYSTEM_TARGETS)
    foreach(_t IN LISTS _all_targets)
        get_target_property(_type ${_t} TYPE)
        if(_type STREQUAL "EXECUTABLE")
            if(TARGET ephe_data)
                add_dependencies(${_t} ephe_data)
            endif()
            if(TARGET tz_data)
                add_dependencies(${_t} tz_data)
            endif()
            if(TARGET atlas_data)
                add_dependencies(${_t} atlas_data)
            endif()
        endif()
    endforeach()
    unset(_all_targets)
endif()
