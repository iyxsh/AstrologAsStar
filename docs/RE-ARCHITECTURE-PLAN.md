# 重构架构重规划（Re-Architecture Plan）

> **owner 文档**：本轮「重新深入分析原项目 + 当前项目 + 联网调研」的全部结论与后续架构决策只此一份。
> 其它文档（`REFACTOR-ALIGN-PLAN.md`、记忆、技能）只放指针，**禁止复制内容**（多份拷贝是本项目历次漂移的根因）。
> 创建：2026-09-08

---

## 0. 一句话结论

**当前 `AstrologAsStar` 不是「Astrolog 3.51 的重构」，而是一次覆盖率约 21%（按图表模式）/ 8%（按函数数）的部分重写，且各 feature 模块各自重复实现时间/经度/宫位基础设施，没有共享领域层。**
正确路线不是继续一片片加 feature，而是：**先建 L1 共享领域层 + 扩展特征测试网，再按模式优先级逐个绞杀（strangler）移植。**

---

## 1. 侦察结论（硬数据）

### 1.1 原项目 vs golden：golden 是可信的转码版（不是裁剪版）

| 项 | `E:\IT\astrolog\A32_V3_51_Proj`（原始） | `E:\data\astrolog_golden\src`（一直用的 golden） |
|---|---|---|
| `astrolog.cpp` | 4,742,640 B / 84,507 行 / **1,140** 顶层函数 | 2,396,833 B / 84,284 行 / — |
| `newChart.h` | 621,583 B / 22,986 行 | 599,486 B / 22,986 行 |
| `atlas.h` | 2,180,804 B | 1,077,206 B |
| `dbmanage.h` | 610,720 B | 312,469 B |
| `resources_en.rc` | 571,864 B | 281,194 B |

- 原始文件是 **UTF-16LE + CRLF**（BOM `FF FE`），golden 是 **UTF-8 + LF**（部分中文转义后略大）。2 倍字节差 = 编码，**不是内容裁剪**。
- 归一化（UTF-16→UTF-8 + 去 CR）后 `astrolog.cpp` 仍差 3,399 行，定性：**绝大多数是 `_stprintf` → `_swprintf` 的 MinGW 兼容机械改名**（`_stprintf` 在 MinGW 不存在），语义零变化。
- `newChart.h` 仅差 164 行（同规模量级，属中文串编码与个别声明微调）。

> **定论：golden 是原始项目的忠实转码 + MinGW 移植补丁版，继续作为算法与金样的权威来源，无需回切原始目录。**
> 但原始目录价值在于：① 完整 VS 工程/资源（可作 UI 期参考）；② `astrolog - noautorun.cpp`（4.78MB，2024-09）与 `A32_V3_51_Proj_2022`（含 CHINESE/CZECH/FRENCH/ITALIAN 多语言与字体）——**多语言资源尚未纳入**，是后续 i18n 的真身。

### 1.2 原项目功能面（行为契约的规模）

- **58 种图表/图形模式**（`gWheel=1 … gEmptyASP=58`）
- **116 个功能开关**（`us.f*`）
- **406 条菜单命令**（`cmd*`）
- 依赖：`sqlite3/`（数据库）、`cJSON`、`xmlParser`、`dbmanage.h`(610KB)、`atlas.h`(2.18MB 地名录)

### 1.3 当前项目实况

| 维度 | 当前 | 原始 | 覆盖率 |
|---|---|---|---|
| 顶层函数 | 96 | 1,140 | **8%** |
| `src/astrolog.cpp` | 5,852 行 | 84,507 行 | 7% |
| core 模块 | 17 个（共 ~4,000 行） | — | — |
| CLI 开关 | 13 个 | — | — |
| 图表模式（有对应 API） | ~12 | 58 | **~21%** |
| 单测 | 14 个 unit + `golden_diff` | — | — |

已覆盖模式（对应 `astrolog_lib.h` 公共 API）：
`gWheel/gHouse/gGrid`(@0203) · `gAspect=15` · `gMidpoint=16`(composite/midpoint/synastry-grid) ·
`gArabic=17` · `gTraTra*`/`gTraNat*`(29–32, 行运) · `gPlanetaryHours=35` · `gPrimDirs`(太阳弧) ·
`gProfection=40` · `gSolarEclipse=45` · `gLunarEclipse=46` · 太阳回归。

**未覆盖（节选，按价值排序）**：`gBiorhythm=14`(生物节律) · `gZodRel=55`(黄道释放) ·
`gDecennials=56`(十年主星) · `gFirdaria=34`(法达) · `gJyotish=41` · `gCalendar=7`(日历/月历) ·
`gEphemeris=10`(星历表) · `gDisposit=8`(互容) · `gRising=28` · `gAlmts*`(37/38) ·
`g12parts*`(50/51) · `gAnti*`(52/53) · `gNavamsa=54` · `gHouseLord=57` · `gEmptyASP=58` ·
`gConstel=21`(星座) · `gGlobe=12`/`gWorldMap=11`(地图) · `gAstroGraph=9` · `gSphere=49` 等。

### 1.4 结构性缺陷（这是"重构可能有问题"的真正所在）

**基础设施在多个 feature 模块中被各自重复实现，无共享领域层：**

| 基础设施 | 重复出现在 | 危害 |
|---|---|---|
| `MdytszToJulian`（本地时→UT） | `profection` `progressions` `synastry` `transits` | 时区/夏令时口径一旦漂移，4 处同时错 |
| `DegMin2DecDeg`（度分→十进制度） | `chart` `planetary_hours` `profection` `progressions` `synastry` `transits` | 同上 |
| `swe_houses` + 经度取负（西正→东正） | `houses` `profection` | 已发生过符号事故 |
| 星座守护星表 `kRuler[12]` | `profection`（各自内联） | 后续每个新 mode 都要再抄一遍 |
| `SignOf()` 落座计算 | `profection`（内联） | 同上 |

**这正是 P3-A/P3-B 连续踩坑（zon 符号、默认参数重复定义、角度容差）的根因**——每个新 feature 都从零重造轮子，没有唯一事实源可依赖。

---

## 2. 业界最佳方案（联网调研）

来源：Michael Feathers《Working Effectively with Legacy Code》、Martin Fowler（Strangler Fig）、
Sourcegraph《Legacy Code Modernization: A Practical Guide》、Mikado Method、Approval Testing。

| 步骤 | 业界做法 | 本项目落地 |
|---|---|---|
| ① 清点与发现 | 先回答「我们有什么、怎么连」；用代码与运行时验证，不靠记忆 | §1 已完成：58 模式 / 116 开关 / 覆盖率表 |
| ② 风险与影响分析 | 业务关键性 × 技术状况 2×2 | §4 模式优先级表 |
| ③ **先补特征测试** | Feathers：**无测试就重构 = 赌博**。特征测试锁定「当前实际行为（含 bug）」；golden master / approval testing 捕获输出基线 | **现有 `golden_diff`（64 样本 / 单一 @0203）远远不够** → 扩成「模式 × 参数矩阵」 |
| ④ 增量绞杀 | Strangler Fig：新代码贴着旧的建，逐块接管，全程可回滚；Mikado Method 处理依赖图 | §3 分层架构，逐 mode 移植 |
| ⑤ 可度量进度 | 追踪「旧路径收缩 / 新路径接管」的硬指标 | §4 覆盖率表每阶段更新 |

**关键判定：不要 big-bang 重写。** 当前项目的 8% 覆盖正是「无意中做了一次 big-bang 的部分重写」的结果——它既没继承原项目的完整行为，也没把原项目作为可回滚的旧路径保留。正确做法是把它降格为「L2/L3 新实现」，并**重新建立与原项目的可执行行为对照**（golden exe）。

---

## 3. 目标架构（L0–L5）

```
L0  vendor/swe              Swiss Ephemeris（源码构建，已就绪）
L1  core/domain     ★新增★  共享领域原语（唯一事实源）
      angle      Norm360 / AngDiff / SignIndexOf / DegMin2DecDeg 归一入口
      signs      SignAbbr / PlanetAbbr / SignTraditionalRuler（传统 7 星）
      time       JulianUT(ChartInput)  ← UT = local + zon − dst（zon 西正）唯一实现
      geo        GeoOf(ChartInput)     ← latDeg / lonEastDeg（西正→东正）唯一实现
      context    BuildContext(ChartInput, houseSys) ← 唯一调用 swe_houses 的地方
                 产出 ChartContext{jdUT, lat, lonEast, cusp[13], ascmc[10], asc, mc}
L2  core/engines            计算体（纯函数）
      houses aspects planet arabic_parts fixed_stars lunar_nodes eclipses
      progressions returns transits synastry
      planetary_hours profection firdaria decennials zodrel biorhythm …
      ★ 契约：Compute*(const ChartContext&, params) → Result struct
L3  api  astrolog_lib.h     输出层：MachineText（@02xx/@05xx/@06xx 编号表）+ JSON
L4  cli  main.cpp           开关解析 → 调 L3
L5  tests                   characterization(golden) + oracle(标准占星事实) + property
```

### 3.1 架构铁律（违反即漂移）

1. **时间/经度/角度换算只走 L1**——L2 各 mode **禁止**直接调 `swe_julday` / `DegMin2DecDeg` / `swe_houses` / 自己写 `Mod` 与守护星表。
2. **`ChartContext` 唯一**——任何 mode 需要的本命盘数据由 `BuildContext()` 一次产出并复用，禁止各 mode 自行算宫位/轴。
3. **每个 mode = 纯函数 + 独立 Result struct**，禁止在 mode 内 `PrintSzW`；格式化统一归 L3。
4. **机器文本编号集中登记**（`@0203` 本命 / `@0503/@0504` 相位 / `@0601` 行星时段 / `@0602` 小限 / `@0603` 法达 / …），禁止散落硬编码。
5. **每个新 mode 必须带测试**：能取到 golden 文本 → characterization；取不到 → 标准占星事实 oracle（P3-A/P3-B 已验证可行）。
6. **新知识只写一处**（本文件为架构 owner；算法细节仍归 `REFACTOR-ALIGN-PLAN.md` 与各模块头注释）。

---

## 4. 模式优先级与进度看板（industry step ⑤ 的可度量指标）

优先级 = 计算确定性（能否强验收） × 依赖复杂度（是否需要 GUI/数据库） × 用户价值。

| 档 | 模式 | 依赖 | 验收方式 | 状态 |
|---|---|---|---|---|
| **P0** | `gFirdaria=34` 法达 | 纯周期表 + 昼夜 sect | 业界共识表（75 年，Abu Ma'shar/Dykes）+ oracle | ✅ 已完成（2026-09-08，L1+契约+oracle，见下） |
| **P0** | `gBiorhythm=14` 生物节律 | 纯正弦公式（23/28/33） | 标准公式 oracle | ✅ 已完成（2026-09-08，@0604 + unit_biorhythm） |
| **P0** | `gCalendar=7` / `gEphemeris=10` 日历·星历表 | 纯历法算术 + SWE 逐日 | **原版 exe 真金样**（`-K`/`-E`，11 列逐字符一致）+ oracle | ✅ 已完成（2026-09-08，见下） |
| **P1** | `gDecennials=56` 十年主星 | 小年限 + 黄道序行星 | oracle（49 条主/子周期，迦勒底/黄道双序） | ✅ 已完成（2026-09-10，`cecf353`，@0605） |
| **P1** | `gZodRel=55` 黄道释放 | Lot of Fortune/Spirit + 4 层 | oracle + 分部特征测试 | ✅ 已完成（2026-09-10，`c38f476`） |
| **P1** | `gDisposit=8` 互容 / `gHouseLord=57` 宫主 | 本命盘派生 | characterization | ✅ 已完成（2026-09-11，`7ec3823`，@0607/@0608） |
| **P2** | `gAnti*`(52/53) 映点·反映点 / `g12parts*`(50/51) 十二分盘 | 本命盘派生（纯几何镜像） | oracle（CLI 不可达，见 §6.4） | ✅ 已完成（2026-09-11，`core/antiscia` + @0609 + `unit_antiscia`，ctest 28/28） |
| **P2** | `gNavamsa=54` 九分盘 | 星座九分变换（`Navamsa()` 换星座、保留星座内度数） | **原版真金样**（`-9` 开关可达） | ✅ 已完成（2026-09-12，`--navamsa` + `-9` 真金样 8 份 + `unit_navamsa`，ctest 29/29） |
| **P2** | `gJyotish=41` 印度占星 | 分盘 + 27 宿 | oracle | ✅ 已完成（2026-10-02，`core/jyotish` + `--jyotish`/`--jyotish-ord` @0618 + `unit_jyotish`；文本出口 = 10 Graha×Rashi×Nakshatra 表，19 档分盘仅元数据） |
| **P3** | `gConstel=21` / `gAstroGraph=9` / `gSphere=49` / `gGlobe=12` / `gWorldMap=11` | 图形/资源 | 需先立图形抽象 | 暂缓 |
| **P3** | `sqlite3` / `dbmanage.h` / `xmlParser` / `cJSON` 数据层 | 数据库 | 需先立数据层抽象 | 暂缓 |

**看板口径**：`已移植模式数 / 58`，每完成一片更新本表作为进度信号。

---

## 5. 分期路线

- **Phase 1（本轮）**：建 L1 `core/domain`（angle/signs/time/geo/context），迁移 `profection` + `planetary_hours` 两个既有模块消除重复；ctest 全绿。
- **Phase 2（✅ 已完成，2026-09-08）**：扩特征测试网——`verify_cli.py` 改造为**模式感知**（按 fixture `# mode:` 分派 natal/prog/aspects/phours/profto 解析器），golden 样本从「64 × 单一 @0203」扩到 **92 = 64 本命 + 28 扩展**（aspects×8 / phours×8 / profto×6 / progto×6）。其中 @0203 是**原版 exe 真金样**（9 位小数强对齐），其余 4 模式是**重构 CLI 自产审批基线**（Feathers 特征测试标准做法——原版 exe 不认重构新机器文本格式，正确性由 `unit_*` oracle 兜底）。newfixture 由新增 `test/gen_mode_goldens.py` 一键重生。boundary：无 CLI 开关的模式（midpoint/composite/synastry-grid、arabic、transits、solar arc、eclipse、solar return）仍只靠 `unit_*` oracle，需后续加 CLI 开关才能进 golden 网。
- **Phase 3**：按 §4 优先级移植 P0（法达 / 生物节律 / 日历星历），全部走 L1 + 契约。**✅ 已全部完成（2026-09-08）：法达(P3-D) + 生物节律(P0) + 日历/星历(P0)**。
  - **P3-D 法达 Firdaria ✅ 已完成（2026-09-08）**：`core/firdaria.{h,cpp}` 忠实移植 golden `newChart.h:4853 Firdaria` 类（三套 75 年周期表 Diurnal/AlBiruni/Bonatti + 12 主周期均分 7 子周期 + 节点主周期无子周期）；昼夜判定自洽（swe_rise_trans + 时区校正，不复用全局）；`GetFirdariaMachineText/@0603` + `GetFirdariaJSON`；CLI `--firdaria`/`--firdaria-bonatti`；oracle `unit_firdaria.cpp` 锁 75 年表+昼夜 sect+子周期+边界；golden 网 +12 firdaria fixture（104/104 通过）。双位数 `-YY34` 不可达 → 走 oracle（与计划 §6.3 一致）。
  - **P0 日历 / 星历 ✅ 已完成（2026-09-08）—— P0 档首个「真·原版金样」**：
    - `core/calendar.{h,cpp}` 移植 golden `ChartCalendarMonth:43172` / `ChartCalendarYear:43236` / `DayInMonth:44842` / `DaysInMonth:44863` / `DayOfWeek:44874` / `AddDay:44886`；`core/ephemtable.{h,cpp}` 移植 `ChartEphemeris:44578`。
    - **关键侦察结论（修正既有认知）**：`gCalendar=7`/`gEphemeris=10` 在原版 CLI 上经 **`-K` / `-E` / `-Ey` / `-EY<n>` 可达**（`-YY` 双位数限制只作用于法达/生物节律一类），故这两项**不必**退化为自产审批基线，可直接拿原版输出做真金样。
    - 星历列集合 = golden 主链实际可算的 11 列（Sun..Pluto + NoNode）；原版尾部的 75 个恒星列在金样环境中因未加载 sefstars.txt 恒为 ` 0Ar00`（**环境相关、非算法**）→ 明确**不纳入移植范围**，生成器按名剔除。
    - 对拍采用与渲染同构的**定宽切片**（表头列起于 8、宽 7；数据列起于 9、宽 7 含 1 字符逆行标记）——注意 ` 3Aq30.29Aq17.` 这类列会**粘连**，空白分词会误判，必须定宽。
    - 新增 `test/gen_orig_calendar_goldens.py`（跑原版 exe 落盘；注意原版 `-os` 输出为 **UTF-16LE+BOM**，须按 BOM 解码）；`verify_cli.py` 增 `calendar-year`/`ephemeris` 解析器（先跳到首个月份标题行 / `Mo/Dy/Yr` 行，以跳过 CLI 先行的 @0203 块）。
    - oracle：`unit_calendar.cpp`（星期/闰年/世纪年/1582-10 跳日/月历与年历网格）、`unit_ephemtable.cpp`（列集合/行数/值域/太阳单调不逆行/北交全程逆行/整年模式）。
    - **验证**：golden 样本 114 → **124**（+6 日历 +4 星历），**124/124 通过**；ctest 20 → **22/22 全通过**。1582-10 真金样显示 `-- 1 2 3 4 15 16`（跳过 5–14），换历逻辑经原版交叉验证。
- **Phase 4**：P1（十年主星 + 黄道释放）。**✅ 已完成（2026-09-10~11）**：`cecf353`(P3-C 十年主星) + `c38f476`(P3-G 黄道释放) + `7ec3823`(P1-R 互容接纳 / P1-H 宫主星) + `b7f8a4d`(四模式纳入特征测试网 +72 fixture)。至此 **P0 档 + P3 时间主星族 + P1 全部完成**。
- **Phase 5**：P2 分盘族；P3 图形/数据层视需要再评估。**🔄 进行中（2026-09-11 起）**：第一片 = 映点/反映点/十二分盘（golden `Antiscia` 类，一次算三类派生位置），CLI 不可达故走 oracle；第二片 = `gNavamsa=54`（`-9` 开关可达，走原版真金样，**已完成**）。

---

## 6. 本轮未决 / 挂账

1. **多语言资源**：原始 `A32_V3_51_Proj_2022` 含 CHINESE/CZECH/FRENCH/ITALIAN 目录与字体，golden 仅 `resources_en`。i18n 真身未纳入，挂账。
2. **`astrolog - noautorun.cpp`**（2024-09，4.78MB）与 `A32_V3_51_Proj_2022` 与当前 golden 三者的版本先后未核验，挂账。
3. **CLI 开关容量**：golden 的 `-YY<n>` 只取单数字（`astrolog.cpp:10587 i=ch1-'0'`），导致 `gFirdaria=34`、`gZodRel=55`、`gDecennials=56` 三个双位数模式**无法从命令行触发** → 这些模式取不到 golden 文本样本，只能走 oracle。挂账（若需真金样，需给 golden 打补丁扩展开关）。
4. **映点族同样 CLI 不可达（2026-09-11 判定）**：`us.fAnti` / `us.fAnti2` / `us.f12parts2` / `us.fNavamsas2` 的置位点只有两处——`ProcessState()` 的 `switch(wi.nMode)`（astrolog.cpp:23894-23906）与 GUI 菜单 `case cmdShowAntiscia:` / `cmdShowContraAnti:` / `cmdShowDode3:` / `cmdShowNavamsa:`（astrolog.cpp:25368-25414）；而 `wi.nMode = gAnti` 等**只来自菜单命令** → 按既有判定方法（唯一置位点在 ProcessState、模式号只由菜单赋值）**CLI 不可达**，只能走 oracle。
   - **例外**：`us.fNavamsa`（注意**无 s2**）经 **`-9` 开关可达**（astrolog.cpp:1069 注释 `/* -9 */`，21018 处把行星经度替换为 `Navamsa()` 结果）——这是九分盘唯一能拿**原版真金样**的入口，后续做 `gNavamsa=54` 时优先走它。二者语义不同：`fNavamsa` = 变换行星经度；`fNavamsas2` = 整个盘以 navamsa 模式呈现。
