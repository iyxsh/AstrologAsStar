# AstrologAsStar

Astrolog32 重构项目 - 基于 Swiss Ephemeris 的星盘计算引擎

## 项目简介

AstrologAsStar 是对经典 Astrolog32（基线 Astrolog32 v3.51）的重构项目：保留其核心计算能力，使用现代 C++ 重写，并集成 Swiss Ephemeris（瑞士星历表）提供高精度天体位置计算。

当前已按 [`docs/REFACTOR-ALIGN-PLAN.md`](docs/REFACTOR-ALIGN-PLAN.md) 完成 **P0–P3 全部对齐** —— 本命盘与配置层、动态盘、关系盘、时间主星族、表类，以及城市 Atlas 与历史时区；全程以「原版金样对拍 + 独立星历交叉 + 自产 oracle 单测」三重验收。

## 项目结构

```
AstrologAsStar/
├── astroproject/                 # 引擎与库主体
│   ├── include/
│   │   ├── astrolog.h            # 引擎主头文件
│   │   ├── astrolog_lib.h        # 库接口（ChartInput + Get*MachineText / Get*JSON）
│   │   ├── core/                 # 30 个计算模块头（见「核心功能」）
│   │   ├── data/signs.h          # 星座数据
│   │   ├── models/               # 数据模型（chart_data / settings / arabic_parts / version）
│   │   └── utils/                # 工具（TransU / formatter / parser / utils）
│   ├── src/
│   │   ├── astrolog.cpp          # 引擎主体（@0203 机器行式单源写行器 + 各 Get* API）
│   │   ├── core/                 # 30 个计算模块实现（同名 .cpp）
│   │   └── utils/                # 工具实现
│   ├── cli/main.cpp              # 命令行入口 astrolog32-cli
│   ├── data/                     # 数据资产
│   │   ├── ephe/                 #   瑞士星历数据（DE431 .se1 等）
│   │   ├── tz/                   #   内置 IANA 历史时区库
│   │   ├── atlas/                #   城市 Atlas（26707 城）
│   │   └── houselord_prose.json  #   宫主星 144 段中文解释文案（数据资产）
│   ├── swe/                      # Swiss Ephemeris（源码 + 侧时工具）
│   ├── vendor/date/              # vendored 第三方库（Howard Hinnant date）
│   ├── test/unit/                # ctest 单元 / 对拍用例（30 个 unit_*.cpp）
│   └── CMakeLists.txt
├── test/                         # 金样与对拍网（仓库级）
│   ├── golden/                   #   原版引擎金样（@0203 等）
│   ├── verify_cli.py             #   相对契约：383 份金样对拍
│   ├── verify_abs.py             #   绝对精度：与业界标杆对账
│   ├── verify_{progress,arabic,grands}.py   # 独立星历 / 分项交叉对拍
│   └── gen_*_goldens.py          #   金样生成器
├── docker/                       # CI 构建器镜像 Dockerfile（8 平台 + cnb 变体）
├── scripts/                      # 构建 / CI 辅助脚本（gen-gitlab-ci.py 等）
├── docs/                         # 重构对齐方案与精度基线文档
├── README.md · README.en.md
└── LICENSE · NOTICE
```

## 核心功能

### 本命盘与基础计算
- 十大行星 + 交点（真 / 平交点）+ 莉莉丝 + 五小行星（凯龙 / 灶神 / 智神 / 婚神 / 谷神）
- 恒星位置计算（固定星表已启用）
- 多种宫位系统（Placidus、Koch、Regiomontanus、Campanus 等；宫位系矩阵已固化为 CI 金样）
- 阿拉伯点（177 条表）
- 精确星历：瑞士星历 DE431 数据随包部署，默认档位达业界标杆 0.001″ 级

### 相位与格局
- 全部行星相位 + 容许度计算
- 相位屏蔽配置（按对象 / 相位过滤）
- 格局识别 API
- 互容 / 接纳 Reception（含擢升表）

### 动态盘（P2）
- 次限推进 Progressions — `--progto`
- 行运盘 Transits — `--transit`
- 太阳弧 / 月亮弧 Solar / Lunar Arc — `--solararc`
- 太阳返回 / 月亮返回 Solar / Lunar Return — `--solarto` / `--lunarto`
- 九分盘 Navamsa（D9）— `--navamsa`
- 泛音盘 Harmonic — `--harmonic N`

### 关系盘（P2/A10）
- 合盘（关系网格）Synastry — `--synastry`
- 合成盘 Composite — `--composite`
- 时空中点 Midpoint — `--midpoint`
- 映点 / 反映点 / 十二分盘 Antiscia — `--antiscia`

### 时间主星族（P3）
- 行星时段 Planetary Hours — `--phours`
- 小限 Profection — `--profto`
- 十年主星 Decennial — `--decennial`
- 法达 Firdaria — `--firdaria`
- 黄道释放 Zodiacal Releasing — `--zodrel`
- 生物节律 Biorhythm — `--biorhythm`

### 表类
- 日食 / 月食表 — `--eclipse`
- 公历月历 / 年历 — `--calendar` / `--calendar-year`
- 星历表 — `--ephemeris`
- 宫主星 House Lords — `--houselord`

### 数据输出与工具
- 文本星盘输出
- 机器可读行式（`@XXXX`，9 位小数；金样对拍锚点）
- JSON 输出 — `--json`
- 城市 Atlas（26707 城）— `--city` / `--autocity`
- 历史时区（IANA tzdata）— `--geozone` / `--autozone`

## 编译说明

### 环境要求

- C++ 编译器 (MSVC, GCC, Clang)
- CMake 3.10+
- Windows/Linux 操作系统

### 基本编译步骤

```bash
# 创建构建目录
mkdir build
cd build

# 配置项目
cmake ..

# 编译
cmake --build .
```

### Windows 平台编译

项目已配置好 Visual Studio 解决方案，可以直接用 Visual Studio 打开编译，或使用 CMake 生成解决方案：

```bash
cmake -G "Visual Studio 17 2022" -A Win32 ..
```

### 调试和发布模式

#### 调试模式（默认）
```bash
cmake -DCMAKE_BUILD_TYPE=Debug ..
```

#### 发布模式
```bash
cmake -DCMAKE_BUILD_TYPE=Release ..
```

### 输出文件

编译完成后，可执行文件和库文件位于：

- **Debug 模式**: `astroproject/bin/windows/Debug/`
- **Release 模式**: `astroproject/bin/windows/Release/`
- **库文件**: `astroproject/lib/windows/Debug/` 或 `Release/`

## 库接口

项目提供库接口支持，可作为动态库或静态库使用：

### 静态库
- `astrolog32.lib` - 静态链接库

### 动态库
- `swedll32.dll` - Swiss Ephemeris 运行时 DLL

### API 示例

所有能力均以 `ChartInput`（本命盘 / 目标日期）+ `Get*MachineText`（`@XXXX` 机器行式）/ `Get*JSON` 成对暴露。

> ★ 符号约定（跨模块通用，务必遵守）：`zon` 与 `lon` **同为西正** —— 东八区传 `-8`、东经传负值（北京 `-116.4`），`UT = local + zon`。

```cpp
#include "astrolog_lib.h"

// ① 组装本命盘输入（字段：yea / mon / day / tim / dst / zon / lon / lat）
ChartInput ci{};
ci.yea = 1958; ci.mon = 7; ci.day = 4;
ci.tim = 12.01;   // 本地钟面时间（小时）
ci.dst = 0;       // 夏令时偏移
ci.zon = -8.0;    // 时区（西正：东八区 = -8）
ci.lon = -116.38; // 经度（西正：东经 = 负）
ci.lat = 39.9;    // 纬度（北正）

// ② 本命盘：机器行式（@0203，9 位小数，供金样对拍）/ JSON
std::wstring machine = GetChartMachineText(ci);
std::string  json    = GetChartJSON(ci);

// ③ 动态盘 / 关系盘 / 时间主星族（示例，全部成对提供 ...MachineText / ...JSON）
std::wstring prog = GetProgressedMachineText(ci, 1, 15, 2030, "12:00", 0, -8.0); // 次限推进
std::wstring sr   = GetSolarReturnMachineText(ci, 2026);                          // 太阳返照
std::wstring comp = GetCompositeMachineText(ci, ciOther);                         // 合成盘（两盘）
std::wstring dec  = GetDecennialMachineText(ci, /*planetOrder=*/0, /*startWith=*/0); // 十年主星

// ④ 表类
std::wstring ecl  = GetSolarEclipseTableText(ci);                                 // 日食表 @0503
```

其余接口（`GetTransitMachineText` / `GetSolarArcMachineText` / `GetLunarReturnMachineText` /
`GetMidpointMachineText` / `GetSynastryGridMachineText` / `GetAntisciaMachineText` /
`GetPlanetaryHoursMachineText` / `GetProfectionMachineText` / `GetFirdariaMachineText` /
`GetZodRelMachineText` / `GetBiorhythmMachineText` / `GetCalendarMonthText` /
`GetEphemerisText` / `GetHouseLordMachineText` / `GetReceptionMachineText` / `GetNavamsa*` /
`GetHarmonic*` 等）见 [`astroproject/include/astrolog_lib.h`](astroproject/include/astrolog_lib.h) 头的逐条注释。

## 命令行工具

`astroproject/cli/main.cpp` 提供 `astrolog32-cli`，用 `-qb ...` 输入本命盘，`--json`/`--text` 选输出格式。主要开关：

| 类别 | 开关 |
|------|------|
| 本命盘 / 输出 | `--aspects` `--grands` `--json` `--text` `--o0` `--output` `--cfg` |
| 动态盘 | `--progto M D Y T` `--transit M D Y T` `--solararc M D Y T [1\|2\|4]` `--solarto Y` `--lunarto Y M` `--navamsa` `--harmonic N` |
| 关系盘 | `--synastry` `--composite` `--midpoint` `--antiscia` |
| 时间主星族 | `--phours` `--profto` `--decennial [--decennial-zodiacal --decennial-startwith N]` `--firdaria [--firdaria-bonatti]` `--zodrel [--zodrel-sign N --zodrel-period N --zodrel-egyptian --zodrel-27cap]` `--biorhythm` |
| 表类 | `--eclipse [lunar]` `--calendar` `--calendar-year` `--ephemeris` `--houselord` |
| 地理 / 时区 | `--city NAME` `--autocity` `--autocity2` `--geozone` `--autozone` |

## 行星与天体

项目支持计算以下天体：

| 天体 | 说明 |
|------|------|
| 太阳 | Sun |
| 月亮 | Moon |
| 水星 | Mercury |
| 金星 | Venus |
| 火星 | Mars |
| 木星 | Jupiter |
| 土星 | Saturn |
| 天王星 | Uranus |
| 海王星 | Neptune |
| 冥王星 | Pluto |
| 凯龙星 | Chiron |
| 灶神星 | Vesta |
| 智神星 | Pallas |
| 婚神星 | Juno |
| 谷神星 | Ceres |
| 月交点 | North Node, South Node |

## 依赖

- **Swiss Ephemeris**: 提供高精度的星历计算
- **C++ 标准库**: 标准模板库和字符串处理

## 许可证

本项目基于原始 Astrolog32 的许可证，具体请查看 LICENSE 文件。

## 贡献

欢迎提交 Issue 和 Pull Request。

## 参考

- [Swiss Ephemeris](https://www.astro.com/swisseph/)
- [Astrolog](https://www.astrolog.org/)
- 重构对齐方案与验收档案：[`docs/REFACTOR-ALIGN-PLAN.md`](docs/REFACTOR-ALIGN-PLAN.md) · 绝对精度基线：[`docs/ACCURACY-BASELINE.md`](docs/ACCURACY-BASELINE.md)
