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

---

## 7. 结构治理（2026-10-03 增补· 正交维度）

> **定位说明**：本文 §0–§6 是**功能移植**路线图（能力对齐，已完成 P0–P3）。
> §1.4 已识别「基础设施重复实现」问题；**本节补上它没覆盖的另一面：实现面堆积**。
> 二者正交：§1.4 是「同一逻辑写了多遍」，本节是「不同逻辑堆在一个文件里」。
> 数据全部来自 2026-10-03 实测（§7.6 可复现）。

### 7.1 核心诊断（一句话）

**接口面是清晰的（49 个按域分层的头文件），实现面是堆积的（98 个函数塞在 1 个 6194 行文件里）。**

`include/` 已按 `core/ data/ models/ utils/` 分域（49 个头文件，分类清楚），
但 `src/astrolog.cpp` 把 **39 个 API 门面函数 + 60 个计算逻辑函数交错**在一起：

```
门面函数（Get*/Build*/Out*/Cast*）行号区间：636 – 6189
计算/其他逻辑函数行号区间：              438 – 5684
两者在前 2064 行内交错，门面函数仅2 个
```

⇒ **不能靠「切一段出去」拆分**，必须按依赖关系做。

### 7.2 量化基线

| 层 | 文件数 | 行数 | 均值 |
|---|---|---|---|
| **自研合计** | 134 | **30292** | 226 |
| ├ `src/` | 43 | 17407 | 404 |
| ├ `include/` | 49 | 4569 | 93 |
| ├ `cli/main.cpp` | 1 | 1306 | 1306 |
| └ `test/` | 41 | 7010 | 170 |
| 第三方 `swe/`（submodule） | 80 | 64756 | 809 |
| 仓库总计 | 214 | 95048 | 444 |

**★ 核心失衡**：

```
src/astrolog.cpp          6194 行  ← 1 个文件
其余全部 src/core/*.cpp   约 4400 行  ← 10 个文件
                          ─────────
比例                       1 : 0.71
```

`astrolog.cpp` 一个文件比**其余所有 core 模块加起来还多 40%**。

### 7.3 函数级溯源（与原版 A32_V3_51_Proj 对比）

> ⚠️ **原版 `astrolog.cpp` 是 UTF-16-LE + BOM**（首字节 `FF FE`）。
> 我第一次用 utf-8 读，得到「原版 0 个函数」的荒谬结论，整轮分析作废后重做。
> ⇒ **教训：对比历史/外部代码前必须先探编码**（看首字节 + 试解码）。

| 指标 | 原版 | 重构仓 | 占比 |
|---|---|---|---|
| 行数 | 84291 | 6194 | **7%** |
| 函数数 | 610 | 98 | 16% |
| 与原版同名 | — | 48 | **49%** ← 移植痕迹 |
| 仅重构仓有 | — | 50 | 51% ← 本仓新增（`Get*JSON`/`Get*MachineText` 门面风格） |
| 仅原版有 | 562 | — | 尚未移植的能力面（本节不涉及，属 §3–§5 范畴） |

**判读**：6194 行 = **移植的计算逻辑** + **本仓新增的 API 门面** 混合。
门面是本仓为「跨平台静态库 API」形态新加的一层（`astrolog_lib.h` 的 4 个公开 API 背后），
逻辑是原版移植。**两者同文件交错，是结构债的根源。**

### 7.4 §1.4 重复实现的现状复核（2026-10-03 实测）

顺手复核 §1.4 列的问题，**结论是「一半已修、一半恶化」**：

| 项 | §1.4 的判断 | 2026-10-03 实测 | 判定 |
|---|---|---|---|
| `kRuler` 星座守护星表 | "profection 各自内联" | **仅 `core/domain.cpp` 1 文件 2 处** | ✅ 已收敛 |
| `SignOf()` 落座计算 | "profection 内联" | **0 处** | ✅ 已消除 |
| `MdytszToJulian` | 4 个文件重复 | **7 文件 17 处**（`astrolog.cpp` 7 / `domain.cpp` 5 / `profection` / `progressions` / `synastry`…） | ⚠️ 恶化 |
| `DegMin2DecDeg` | 6 个文件重复 | **18 文件 82 处**（`astrolog.cpp` 25 / `chart.cpp` 9 / `decennial` / `daybirth`…） | ⚠️ 恶化 |

**判读**：`domain.cpp`（Phase 1 建的 L1 领域层）**方向正确但收口没完成** ——
它被创建了，但新功能仍在往各处内联复制。**这是「有共享层但没人往里放」的典型半途状态。**
⇒ 护栏必须**强制**新代码走 domain 层，否则重复会继续增长（这正是 §1.4 当初预判的踩坑根因）。

### 7.5 目标架构与分期

**目标目录形态**

```
astroproject/src/
├── core/                    # 计算层（已有，保持）
├── domain/                  # ★ Phase 1 已建但未收口：强制新代码的共享层
├── facade/                  # ★ 新增：API 门面层（从 astrolog.cpp 剥离）
│   ├── chart_json.cpp       # GetChartJSON / BuildChartJSON
│   ├── chart_text.cpp       # GetChartMachineText / OutStrChart
│   ├── chart_cast.cpp       # CastCompositeChart / CastMidpointChart / CastSynastryGrid
│   ├── special_charts.cpp# GetHarmonic/Navamsa/SolarReturn/LunarReturn/Transit
│   ├── grid.cpp             # SynastryGrid 系列
│   └── facade.h
├── legacy.cpp               # ★ 保留：移植的 60 个计算逻辑（原astrolog.cpp 剩余）
└── astrolog.cpp              # 拆分完成后移除
```

**分层硬约束**

| 层 | 允许 | 禁止 |
|---|---|---|
| `core/` | `core/` 内部互依 | 反向依赖 `facade/` |
| `domain/` | 被所有层依赖 | — |
| `facade/` | 依赖 `core/` + `domain/` + `astrolog_lib.h` | **不得含任何天文算法**（纯编排：取数 → 调 core → 格式化） |
| `cli/main.cpp` | 依赖 `astrolog_lib.h` | 直接 include `core/` 内部头 |

**判据**：`facade/` 里出现数值计算/星历公式 ⇒ 越界。

**分期（每阶段独立可交付、可回滚；每阶段结束 CI 必须绿）**

| 阶段 | 内容 | 风险 | 前置 |
|---|---|---|---|
| **G1 护栏先行** | 建 `check_code_scale.py`（单文件 >1500 行 WARN / >2500 行 FAIL）+ `check_layering.py`（`facade/` 不得 include `core/*.cpp`；`cli/` 不得直接 include `core/` 内部头）；**护栏接进 CI 的 `lint` 档（需改 `gen-gitlab-ci.py`）** | **低**（不碰实现） | 无|
| **G2 收口 domain 层** | 按 §7.4 把 `MdytszToJulian` / `DegMin2DecDeg` 收敛进 `domain/`，机械替换 82 处调用 | 中 | G1 |
| **G3 剥离门面层** | 39 个门面函数从 `astrolog.cpp` 移到 `facade/*.cpp`，**纯机械搬运、函数体逐字搬不改一行逻辑**；叶→根顺序（chart_json → chart_text → chart_cast → special_charts → grid），每组立即跑 CI | **中高** | G1 |
| **G4 legacy 收口** | `astrolog.cpp` 剩余改名 `legacy.cpp` + 文件头说明（来源=原版 3.51 移植、含 GPL 声明、为何不重写）+ 护栏白名单显式登记 + 补 `docs/ARCHITECTURE.md` | 低 | G3 |
| **G5 CLI 拆分** | `cli/main.cpp` 1306 行按命令族拆 `cli/commands/*.cpp` | 低 | G4 |

**为什么 legacy 不重写**：它是**已验证正确的**计算逻辑（49% 与原版同名，数值经金样 9 位小数验证）。
重写 = 把已经对的东西重新弄错。**结构治理的目标是「让新功能不再堆进来」，不是「把旧功能重写一遍」。**

**有利条件**：`CMakeLists.txt:233` 用 `file(GLOB_RECURSE SOURCES "src/*.cpp")`
⇒ **新增 .cpp 自动纳入构建，G3/G5 不需要改CMakeLists**。

### 7.6 风险与复现

| 风险 | 概率 | 影响 | 对策 |
|---|---|---|---|
| **与 P4 功能开发同期，两边都变形** | **高** | 高 | **硬约束：G3 与 P4 推进不能同期**。建议**现在只做 G1**（护栏不碰实现，零风险且立刻有收益），G3 等 P4 收口后 |
| 搬运时误改逻辑 | 中 | 金样漂移 | 纯机械搬运；每组单独提交；金样 9 位小数**逐字比对** |
| 门面与 core 存在隐藏循环依赖 | 中 | 编译失败 | G3 前先出依赖图；若发现循环，按「先抽接口再搬实现」处理，**不强行拆** |
| GLOB 漏文件 | 低 | 链接错误 | G3 验收用 `nm` 对比 `libastrolog32.a` 符号表，确保无丢失 |
| 护栏误报阻塞 CI | 中 | 阻塞开发 | 白名单显式化且带理由；先以 WARN 上线一轮再升 FAIL |
| 护栏在 AAS 自身上就报红 | **确定会发生** | — | **这是设计意图**：护栏必须先报出 `astrolog.cpp` 超限，证明它真能抓问题；`legacy.cpp` 在 G4 后进白名单 |

**数据复现**

```bash
# 1. 上帝文件识别
wc -l astroproject/src/astrolog.cpp astroproject/src/core/*.cpp | tail -1

# 2. GLOB 确认（决定拆分要不要改CMake）
grep -n 'file(GLOB_RECURSE' astroproject/CMakeLists.txt

# 3. ★ 必须探编码：原版是 UTF-16-LE+BOM
python3 -c "print(open(r'E:/IT/astrolog/A32_V3_51_Proj/astrolog.cpp','rb').read()[:2])"
#   → b'\xff\xfe' ⇒ 用 utf-16-le 读，否则「0 个函数」

# 4. 重复实现现状（§7.4）
grep -rc 'DegMin2DecDeg' astroproject/src/ | grep -v ':0'
```

### 7.7 需拍板三点

1. **节奏**：是否接受「**现在只做 G1（护栏）**，G3 门面拆分等 P4 收口后」？
2. **legacy 层定位**：接受「保留移植计算逻辑、不重写」吗？
3. **护栏阈值**：单文件 **1500 行 WARN / 2500 行 FAIL**，是否合尺度？

---

## 7.9 G2 诊断勘误（E114，2026-10-03）

> **本节纠正 §1.4 与 §7.4/§7.5 中关于 `MdytszToJulian` / `DegMin2DecDeg`
> 「重复实现」的诊断。那个诊断是错的，G2 按原描述执行会做82 处无意义替换。**

### 7.9.1 错在哪：把「调用点数」当成了「重复实现数」

E112（§7.4/§7.5 表格）与 §1.4 都写：

| 符号 | §1.4 判断 | §7.4 判断 | **实测真相** |
|---|---|---|---|
| `MdytszToJulian` | 4 个文件重复 | 7 文件 17 处「恶化」 | **定义 1 处**（`utils.cpp:52`），调用 6 处 / 2 文件 |
| `DegMin2DecDeg` | 6 个文件重复 | 18 文件 82 处「恶化」 | **定义 1 处**（`utils.cpp:213`），调用 39 处 / 13 文件 |

统计方法错误：用 `grep -c '符号'` 命中数当成了「重复实现数」。
但 82 处里**只有 1 处是定义**，其余 81 处是**调用点**。
源码里没有第二个 `DegMin2DecDeg` 的函数体。

> ★ **通则（第二次栽在同类地方）**：
> E112 拿 Markdown 字节数当内容量（正确判据是要点数），
> E114 拿 grep 命中数当实现数（正确判据是**函数体计数**）。
> **凡是「N 处重复」这类判断，必须先问：这 N 处里有几处是 `定义`？**
> 判据：**函数体计数**（带 `{` 的定义 vs 带 `(` 的调用），
> 且必须**先剥注释**—— 注释里的提及会虚增命中数（本例 92 处里有 54 处在注释）。

### 7.9.2 utils 层是健康的，不需要收口

`utils.{h,cpp}`（261/ 488 行，42 个声明）的共享度实测：

| 符号 | 跨文件共享 | 判读 |
|---|---|---|
| `Mod` | **18 文件 / 94 处** | 典型共享基础件，位置正确 |
| `DegMin2DecDeg` | 15 文件 / 65 处 | 同上 |
| `MinDistance` | 7 文件 / 21 处 | 同上 |
| `CoorXform` | 7 文件 / 22 处 | 同上 |

**纯数学换算函数放在 `utils` 是正确的**——它不含任何星盘领域概念。
「收口进 domain/」反而会让 domain 依赖 utils，是**把层放反**。

### 7.9.3 真正的缺口：domain.h 的铁律 #1 是一句无人执行的空话

`include/core/domain.h` 开头明文立了铁律：

>铁律（违反即漂移）：
>   1. L2 各计算体（mode）**禁止**直接调用 `swe_julday` / `DegMin2DecDeg` /
>      `swe_houses`，也禁止自行内联守护星表与落座算法——一律走本层。

**实测违反面（剥注释后按调用点统计）**：

| 文件 | DegMin2DecDeg | swe_julday | swe_houses |
|---|---|---|---|
| `astrolog.cpp` | 25 | 10 | — |
| `chart.cpp` | 9 | 1 | — |
| `planetary_hours.cpp` | 7 | 2 | — |
| `primdir.cpp` | 4 | — | — |
| `horizon.cpp` | 3 | — | — |
| `decennial` / `zodrel` / `inday_horizon` / `progressions` / `synastry` / `transits` | 各 2 | 各 2 | — |
| `returns.cpp` | — | 3 | — |
| `eclipses.cpp` | — | 2 | — |
| `houses.cpp` | — | — | **1** |
| `daybirth` / `firdaria` / `astrograph` / `sector` | 各 1 | 各 1 | — |

**合计 18 个文件、88 个调用点直接绕过 domain 层。**
（`houses.cpp` 直接调`swe_houses` 尤其严重——domain.h 铁律 #3 明写
「ChartContext 是唯一调用 `swe_houses` 的地方」，而它没走 ChartContext。）

这才是 G2 该解决的真问题：**不是「函数有重复实现」，而是「唯一入口的铁律没有护栏，
新功能持续绕过 domain 层直接调底层」。**

### 7.9.4 G2 重新定义：从「收口调用」改为「立护栏 + 分类处置」

原 G2（机械替换 82 处调用）**取消** —— 那82 处调用**都是正确的**（调唯一实现），
替换过去只是给正确代码换个地方写，反而增加一次大范围改动风险。

新 G2 分两步，**都在护栏侧而非实现侧**：

| 步 | 动作 | 风险 | 收益 |
|---|---|---|---|
| **G2a** | 新增 `check_domain_gate.py`：按 `domain.h` 铁律 #1 机械检测「L2 绕过 domain 直接调`swe_julday`/`DegMin2DecDeg`/`swe_houses`」，先**只报不改**（WARN），建基线台账 | 零（不碰实现） | 让88 处违规**可见**，为后续分类处置提供判据 |
| **G2b** | 按调用性质**分类**，而非一刀切替换：<br>· **`swe_houses`**（1 处，`houses.cpp`）→ 真违规，必须改走 `BuildContext`，**FAIL 阻断**<br>· **`DegMin2DecDeg`**（65 处）→ 纯数学工具，**改判为「允许直接调用」**（原铁律措辞过严，应只禁「自行内联换算」而非「调用工具函数」），护栏同步放宽<br>· **`swe_julday`**（22 处）→ 真违规（星历库直调，绕过 `JulianUT`），**WARN → 逐个收口** | 中| 铁律与实际分层对齐，不做无意义改写 |

**判据「是否真违规」的标准**：不是「谁在调」，而是「调的是不是**领域决策**」。
- `DegMin2DecDeg`：纯度分换算，**无领域决策** ⇒ utils 层是对的，不算违规
- `swe_julday`：**儒略日 = 时间基准决策**（含 UT 与真 UT 的 0.5 天口径，见 `domain.cpp:130-146`）⇒ 绕过即会漂移
- `swe_houses`：**分 house 边界决策**（ cusp 数组填充）⇒ 绕过即与 ChartContext 不一致

### 7.9.5 教训

> **结构治理的第一步永远是「先量准，再动手」。**
> 我用 `grep -c` 得出「18 文件 82 处重复实现」、据此写下 G2 计划，
> 而真实施工前逐处核实才发现只有 1 个定义。
> 若直接执行，G2 会变成**82 处无意义改写**——把正确代码换个地方写，
> 引入88 处改动风险，零收益。
>
> **判据**：任何「重复 / N 处 / 恶化」的结论，必须附**函数体计数**证据，
> 并剥掉注释后再数——注释里的提及是最容易虚增计数的地方。

---

## 7.10 G2b 亦不可机械执行（E115勘误，2026-10-03）

> §7.9.4 把 G2b 定为「对 `swe_julday`（22 处）逐个收口到 `domain::JulianUT`」。
> **动手前逐处核实，22 处没有一处能机械替换。本节取消该计划。**

### 7.10.1 硬证据：两类 JD 是不同的量，不是同一口径的两种写法

`domain::JulianUT(mon, day, yea, tim, dst, zon)` 算的是**出生时刻的真UT 儒略日**：

```
UT = local + zon − dst        （zon 西正）→ MdytszToJulian(...) − 0.5
```

而 22 处 `swe_julday` 调用的第 4 实参（hour）实测分布：

| hour 实参 | 处数 | 语义 |
|---|---|---|
| `0` / `0.0` | 20 | **某日历日的 0h UT 锚点**（区间起点、几何比较、日期反查）|
| `timDec` 等已算好的钟面小时 | 2 | **UTC 钟面小时**（`planetary_hours.cpp`），与 `JulianUT` 的**本地**钟面 `tim` 不同 |

`hour=0` 的一类**根本没传 tim/dst/zon** —— 它们要的不是「某时刻的 UT」，
而是「某日的 0 点」这个**日期锚点**。`JulianUT` 无法产出它（`tim=0` 会额外叠加 `zon−dst`，
把日期锚点偏移几小时）。

### 7.10.2 三处代表性用法的实际去向

| 位置 | 实际用途 | 换JulianUT 的后果 |
|---|---|---|
| `chart.cpp:103` | `swe_rise_trans(tjd, ...)` 做**日出日落**，且先做 `tjd -= geo_longitude/360` 的经度校正 | 偏移 `zon−dst` 小时 ⇒ 日出日落时刻错几小时（对 12h 级的盘足够翻盘）|
| `firdaria.cpp:27` | `YmdToJD()` 是**日期反查**的逆运算，供 `swe_revjul` 互转 | 引入 `zon−dst` ⇒ YMD↔JD 往返不自洽 |
| `eclipses.cpp:101` | 食的**搜索区间起点**（`swe_sol_eclipse_when_glob` 的 tjd0）| 区间起点偏移几小时 ⇒ 可能漏掉临界食相 |

### 7.10.3 结论：这些调用**不该**走 domain，而是该有一层自己的名字

它们要的能力是**「日历日 0h UT 锚点」+「历法标志」**，与 domain的
「出生时刻真 UT」是两个不同能力。当前直接调 `swe_julday` 是**正确的**
（无重复实现、无口径漂移风险）——和 §7.9 里 `DegMin2DecDeg` 的情况一样。

**真正缺的只是「这个能力有没有一个属于本仓的名字」**。可选处置（本轮不做，
因涉及 22 处改动的收益/风险需重新评估）：

| 选项 | 内容 | 风险 | 收益 |
|---|---|---|---|
| **b1** | 在 `utils` 加 `YmdToJD(y,m,d,greg)` 薄封装（内部仍调 `swe_julday`），22 处改为调它 | 低（纯机械、不改数值） | 能力有名字、可被护栏守护；但**不解决分层**（仍在 utils）|
| **b2** | 在 `domain` 加 `DayAnchorJD(y,m,d,greg)` 明示「这是日期锚点，不是时刻 UT」，与 `JulianUT` 并列 | 中 | 分层正确、护栏可同时守两者；需逐处确认调用方语义 |
| **b3** | 维持现状，只在 `domain.h` 铁律里**豁免这类调用**并写明理由 | 零 | 文档与实际对齐；但护栏需支持按调用点豁免的粒度 |

> **我今天连续三次差点基于错误前提动手**（G2 的 82 处、G2b 的 22 处，
> 以及早前把「退化文件字节数」当内容量）。
> **共同模式：拿"grep 命中数"当"应治理对象数"，没先问「这些命中各自是什么语义」。**
> **纪律：任何"改 N 处"型重构，先逐处分类（有几类语义 / 每类该如何处理），
> 分类结果若不支持"统一机械改写"，就必须停下重新设计，不能硬做。**


