# astroproject — 引擎与库主体

本目录是 AstrologAsStar（Astrolog32 重构项目）的**引擎与库实现主体**。

> **完整项目文档**（功能矩阵 / CLI 开关 / API 用法 / 验收体系 / 编译与 CI）见仓库根
> [`README.md`](../README.md)（中文）与 [`README.en.md`](../README.en.md)（English）。
> 对齐方案见 [`docs/REFACTOR-ALIGN-PLAN.md`](../docs/REFACTOR-ALIGN-PLAN.md)，
> 精度基线见 [`docs/ACCURACY-BASELINE.md`](../docs/ACCURACY-BASELINE.md)。

## 目录职责

| 路径 | 说明 |
|---|---|
| `include/` | 公共头文件 |
| &nbsp;&nbsp;`astrolog.h` | 引擎主头 |
| &nbsp;&nbsp;`astrolog_lib.h` | 库对外接口（`ChartInput` + `ChartResult` + 30 余组 `Get*MachineText` / `Get*JSON`）|
| &nbsp;&nbsp;`core/` | **30 个计算模块头**（planet / houses / aspects / fixed_stars / lunar_nodes / progressions / transits / returns / synastry / antiscia / decennial / firdaria / profection / planetary_hours / zodrel / biorhythm / eclipses / atlas / timezone …）|
| &nbsp;&nbsp;`data/signs.h` | 星座数据 |
| &nbsp;&nbsp;`models/` | 数据模型（`chart_data` / `settings` / `arabic_parts` / `version`）|
| &nbsp;&nbsp;`utils/` | 工具（`TransU` / `formatter` / `parser` / `utils`）|
| `src/` | 实现文件 |
| &nbsp;&nbsp;`astrolog.cpp` | 引擎主体（`@XXXX` 机器行式单源写行器 + 各 `Get*` API）|
| &nbsp;&nbsp;`core/` | 30 个计算模块实现（与 `include/core/` 同名 `.cpp`）|
| &nbsp;&nbsp;`utils/` | 工具实现 |
| `cli/main.cpp` | 命令行入口 `astrolog32-cli`（40+ 开关，见根 README）|
| `data/` | 数据资产：`ephe/`（瑞士星历数据）、`tz/`（内置 IANA 历史时区库）、`atlas/`（城市 Atlas 26707 城）、`houselord_prose.json`（宫主星中文解释文案）|
| `swe/` | Swiss Ephemeris（源码 `swisseph/` + 侧时工具 `swe_sidtime_args.*`）|
| `vendor/date/` | vendored 第三方库（Howard Hinnant `date`）|
| `test/` | `unit/`（ctest 单测 / 对拍用例）；`oldmain.cpp` / `apimainchart.cpp` / `apichart2.cpp`（早期烟囱入口）|
| `CMakeLists.txt` | 构建定义（库 + CLI + 数据部署 + 测试）|

> 数值金样与对拍网在**仓库级** [`../test/`](../test/)（`golden/` + `verify_*.py`），
> 不随本目录迁移。

## 构建与测试

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release   # 配置
cmake --build build -j                            # 编译（库 + astrolog32-cli）
ctest --test-dir build                            # 单元 / 对拍测试
```

★ **新增 `src/core/*.cpp` 后必须重跑 `cmake -S . -B build`**（源文件列表由 CMake 静态枚举）。

验收三件套（相对契约金样 / 绝对精度 / 独立星历交叉）的运行方式见
[`../test/golden/README.md`](../test/golden/README.md) 与根 README。
