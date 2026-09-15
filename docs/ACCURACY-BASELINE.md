# 绝对精度基准与业界对账（ACCURACY BASELINE）

> 定位：本文档回答 **「本仓算得准不准」**，`docs/REFACTOR-ALIGN-PLAN.md` 回答
> **「本仓跟原版 3.51 像不像」**。两者是**两条独立的防线**，不能互相替代。

---

## 1. 为什么需要这份文档

既有回归网（`test/verify_cli.py`，383 份金样 + tz/atlas 结构化断言，`ctest` 33 项）全部是**相对契约**：
本仓输出 vs 原版 `astrolog32-golden.exe` 输出，逐字节比对。

这证明了「重构忠实于原版」，但**没有证明「原版=业界真值」**。事实上：

* 原版 golden 在本机生成金样时，工作目录下**没有任何 `.se1` 星历文件**；
* Swiss Ephemeris 此时自动回退内置的 **Moshier** 解析近似理论；
* 因此 **383 份金样锁定的全部是 Moshier 档的输出**。

换言之，本仓「与原版逐位一致」与「与 astro.com 一致」曾是**两回事**。
本文档量化这之间的差距，并给出判定阈值与修复路径。

> **★ 当前状态（2026-09-15 校准）**：**方案 A 已落地**（见 §6）——星历/星表数据
> 文件已入库 `astroproject/data/ephe/`，**383 份金样全部重生成到 DE431 档**，
> 默认档位即业界标杆（`--ephe-info` 实测报 `DE431_FILE`）。Moshier 现仅作为
> 「数据文件缺失时的静默回退」存在，由 §4 误差表量化其代价、由 CI 档位哨兵
> 守护其不被误触发。**本节上文及 §2–§4 保留方案 A 之前的对照基线**（记录的是
> 当时状态），其中的「本仓现状／本仓」若指回退档，请勿据此判断现网默认行为。

---

## 2. 业界基准（联网查证，含来源）

| 档位 | 提供方 | 精度（官方口径） | 数据文件 | 来源 |
|---|---|---|---|---|
| **JPL DE431 原始** | NASA JPL | 最高（亚毫角秒） | 2.8 GB | astro.com/swisseph |
| **Swiss Ephemeris 文件制** | Astrodienst（DE431 压缩） | **0.001″**（1 毫角秒） | 97 MB（.se1） | `astro.com/swisseph/swephinfo_g.htm` |
| **Moshier（内置回退）** | Steve Moshier 解析理论 | 行星 **优于 0.1″**、月亮约 **3″** | 无 | 同上 |
| 商业产品实质 | astro.com / Solar Fire / Kepler / Astro-Seek / Kerykeion | = 其所用 SWE 档位 | — | 均基于 Swiss Ephemeris |

权威原文（Astrodienst）：

> "The compressed ephemeris reproduces the JPL data with **0.001 arcseconds** precision."
> "Even without any stored ephemeris files, using the Moshier model, planetary positions
> with better than **0.1 seconds of arc** precision are available (**3 arcsec for the Moon**)."

**结论：业界事实标准 = DE431 文件制，0.001″。Moshier 是「没有数据文件时的降级档」。**

同业能力面（用于功能对账）：

| 能力 | 商业产品 | 本仓 |
|---|---|---|
| 星历档位 | DE431 文件制（默认） | ✅ **DE431 文件制**（`data/ephe/` 随包，`--ephe-info` = `DE431_FILE`） |
| 宫位系 | 22–23 种（Astro-Seek / Kerykeion；astro.com 更多） | ✅ **16 种**（原版全集，48 样本金样矩阵守护） |
| Ayanamsa | 48 种（Kerykeion） | SWE 全量（走 `swe_set_sid_mode`） |
| 历史时区 | **IANA tzdata 完整历史规则** | ✅ 已闭合（方案 A：vendor date v3.0.1 + 捆绑 tzdata 2026d + `--geozone`/`--autozone`，见 REFACTOR-ALIGN-PLAN.md §10.7；1900 前自动 LMT） |
| 城市 Atlas | 内置数十万条 | ✅ **26 707 城**（`data/atlas/` 随包；`--city`/`--autocity`/`--geozone` 城市最近邻，见 REFACTOR-ALIGN-PLAN.md §10.9） |
| 固定星 | 带**自行**修正的星表 | ✅ **`sefstars.txt` 随包**（走 SWE 星表路径，含自行修正；缺文件时退回内置 `rStarData`，仅 50″/yr 统一岁差） |

---

## 3. 本仓计算口径清单（实测确认）

| 项 | 现状 | 评价 |
|---|---|---|
| 星历 | SWE 2.10.03 源码内置；`eepp=-1` → 无 EPHMASK → SWE 自动选档；`data/ephe/*.se1` 随包 ⇒ **DE431 文件制** | ✅ 标杆档（文件缺失时静默回退 Moshier，由档位哨兵守护） |
| 搜索路径 | `CWD → CWD/ephe → exeDir/ephe → exeDir → ../ephemeris`；`SE_EPHE_PATH` 优先级最高 | ✅ 认 exe 目录（原版从未实现，见 §6②） |
| Delta T | `swe_deltat()`（官方实现） | ✅ |
| 宫位 | `swe_houses()` / `SwissHouse()`（官方 + 自研并存） | ⚠️ 双实现需一致性守卫 |
| 月节点 / 莉莉丝 | `SE_TRUE_NODE`/`SE_MEAN_NODE`/`SE_MEAN_APOG`/`SE_OSCU_APOG` | ✅ 业界标准 |
| 恒星年 | `swe_set_sid_mode()` + `swe_get_ayanamsa()` | ✅ 官方 |
| 时区 | `UT = local + zon − dst`（`zon` 西正），已收口为唯一入口 | ✅ 口径正确 + **IANA tzdata 历史库已捆绑**（见 REFACTOR-ALIGN-PLAN.md §10.7） |
| 小行星 / 假想体 | `seas_18.se1` / `seorbel.txt` 随包；`sefstars.txt`（恒星表）亦随包 | ✅ 全部可用（`RESTRICT_GAP` 已清零） |

---

## 4. 实测误差表（回退档 Moshier vs 标杆档 DE431）

> 下表量化的是**两档之差** = 「数据文件缺失、SWE 静默回退 Moshier」时会引入的
> 误差。方案 A 落地后**默认档已是 DE431**（与标杆一致），本表用于评估回退风险，
> 而非描述现网默认精度。

工具：`python test/verify_abs.py`（A 档 = `SE_EPHE_PATH` 指空目录强制 Moshier；
B 档 = 随包 `data/ephe` → DE431）。场景：`test/golden/` 的 8 个主场景。单位：**角秒**。

| 场景 | 最大偏差对象 | 偏差 |
|---|---|---|
| arctic-2020 | Moon | +0.518″ |
| bj-1958-1204 | Pluto | +0.541″ |
| la-1969-negzone | Pluto | +0.336″ |
| lon-1900 | Pluto | −0.398″ |
| **lon-2100** | **Neptune −2.255″ / Pluto +1.708″** | ⚠️ 超阈值 |
| ny-2000-dst | Moon | +0.586″ |
| shanghai-1988 | Moon | +0.725″ |
| **syd-1999-dst** | **Moon −1.108″** | ⚠️ 超阈值 |

逐对象最大偏差（跨 8 场景）：

```
Nep  2.255"   Plu  1.708"   Moo  1.108"   Jup  0.401"   Ura  0.370"
Sat  0.219"   Mar  0.217"   Mer  0.064"   Ven  0.054"   Sun  0.035"
```

**判读**：

1. 1900–2020 常态：内行星 ≤0.06″、外行星 0.2–0.55″、月亮 0.5–1.1″。
   对绝大多数占星用途（含返照、次限）**不可感知**，但对标 astro.com 会有可见差异。
2. **远离 J2000 的日期误差放大 4–5 倍**（2100 年 Neptune 2.26″），
   因为 Moshier 基于 DE404 且外行星解析理论随历元距离退化。
3. 与业界标杆（0.001″）相比，外行星相差约 **500 倍**，月亮相差约 **1000 倍**。

判定阈值（写入 `verify_abs.py`）：

| 档 | 阈值 | 含义 |
|---|---|---|
| PASS | ≤ 0.01″ | 已达 DE431 档 |
| WARN | 0.01″–1.0″ | Moshier 常态，可用但非标杆 |
| FAIL | > 1.0″ | 必须部署 `.se1` |

---

## 5. 问题清单与状态

| # | 级别 | 问题 | 影响 | 状态 |
|---|---|---|---|---|
| A1 | **P0** | 仓库不含 `sepl_18.se1` / `semo_18.se1` ⇒ 恒走 Moshier | 外行星 0.5″、2100 年海王星 2.26″ | ✅ **已闭合**（方案 A，见 §6） |
| A2 | **P0** | `st[75]` 只初始化 **41 项**，且**星名与坐标表不同套** | 用户提供 `sefstars.txt` 时 `strcpy(NULL)` **必崩 SIGSEGV**；恒星名与 `rStarData` 错位 | ✅ **已修复** |
| A3 | **P1** | 无 `seas_18.se1` | Chiron/Ceres/Pallas/Juno/Vesta 缺失（金样 `RESTRICT_GAP` 跳过） | ✅ **已闭合**（`seas_18.se1` 随包） |
| A4 | **P1** | 无 `seorbel.txt` | Proserpina 等假想体 `rc=-1`（`no elements for fictitious body`） | ✅ **已闭合**（`seorbel.txt` 随包） |
| A5 | **P1** | 无 `sefstars.txt` | 恒星**无自行修正**，仅 50″/yr 统一岁差 | ✅ **已闭合**（`sefstars.txt` 随包；实测有/无该文件两档恒星黄经 148 行中 146 行不同） |
| A6 | **P1** | 无历史时区库 | 历史日期（如 1949 前中国五时区）需人工折算，易错 | ✅ 已闭合（2026-09-15，方案 A 落地，详见 REFACTOR-ALIGN-PLAN.md §10.7；现代政治时区最近邻近似为已知限制） |
| A7 | **P2** | 无城市 Atlas | 必须手输经纬度 | ✅ **已闭合**（2026-09-15；原版内建表抽取 26 707 城入库，见 REFACTOR-ALIGN-PLAN.md §10.9） |
| A8 | **P2** | 宫位系少于业界 22+ | 功能面偏窄 | 🟡 **部分改善**（`NUMBER_OF_HOUSE_SYSTEMS`=**16**，原版全集已齐 + 48 样本矩阵金样守护；仍少于业界 22+） |
| A9 | **P2** | `FileFind` 星历/星表只按 CWD 查找 | 不认 exe 目录，部署不便 | ✅ **已修复**（`GetExecutableDirectory()` + `ResolveDataFile()`，见 §6②） |

### A2 详解（本轮已修）

* 现象：把业界标配 `sefstars.txt` 放到工作目录后，任何 `-U` / `-R1` 调用 **SIGSEGV**；
  原版 golden 同条件 **不崩** ⇒ 判定为重构引入缺陷。
* 根因（`src/core/fixed_stars.cpp`）：
  * 原版声明 `char st[75][20]`（**75 项全填**）；本仓移植为 `const char* st[75]`
    却只填了 **41 项**（以 `Algenib` 起始），`st[41..74]` 静默为 `NULL`；
  * `ComputeStars()` 循环 `i=1..cStar(75)`，命中 `sefstars.txt` 后调用
    `CalculateStarSE(i,...)` → `strcpy(iobj, st[ind-1])` ⇒ `i≥42` 时 **NULL 解引用**。
  * 且这 41 项**并非原版那套**：`szStarConName[1]="alEri"` 对应 **Achernar（α Eri）**，
    而本仓 `st[0]="Algenib"` —— 星名与 `rStarData[]` 赤经赤纬**整体错位**。
  * 无 `sefstars.txt` 时 `HaveStarFile=false`，该表根本不被使用 ⇒ **缺陷被 383 金样完全掩盖**。
* 修复：按原版 `astrolog.cpp:19946` 逐项镜像还原 **75 项**；并在 `CalculateStarSE`
  入口加 `ind` 越界 / `NULL` / 空串防御，对 `MEM_CCPY` 无逗号返回加 `pos<=0` 保护。
* 验证：修复后含 `sefstars.txt` 环境 `-U` 退出码 0；383 金样 **383/383 无回归**。

### 关键可行性结论（支撑 A1/A3/A4/A5 一并解决）

在**完整数据文件环境**（`sepl_18.se1` + `semo_18.se1` + `seas_18.se1`
+ `sefstars.txt` + `seorbel.txt` + `seleapsec.txt`）下实测本仓 vs 原版 golden：

| 形态 | 修复前 max 偏差 | 修复后 max 偏差 |
|---|---|---|
| `base`（40 行） | 8.5e-10 deg | 8.5e-10 deg |
| `-U` | 8.5e-10 deg | 8.5e-10 deg |
| **`-R1`（117 行全对象）** | **1.788e+02 deg**（≈170°） | **2.0e-09 deg** |

即：**一旦补齐数据文件，小行星族与 Proserpina 从「完全错误」变为「与原版逐位一致」**，
`verify_cli.py` 里的 `RESTRICT_GAP`（Chi/Cer/Pal/Jun/Ves/Pro 跳过数值）可随之**清空**。
且 `base`/`-U` 在两档星历下**同样逐位一致**，说明切换档位**不破坏 golden 契约**。

---

## 6. 决策与实施：部署 `.se1` 数据文件（**方案 A，2026-09-15 已落地**）

| 方案 | 内容 | 收益 | 代价 |
|---|---|---|---|
| **A（已采用）** 入库 + 重生成金样 | 数据文件入 `astroproject/data/ephe/`（≈2.1 MB，覆盖 1800–2399 CE）；修正 `FileFind`/`SetEphemerisPath` 定位 exe 相对目录；**重生成全部 383 金样**（DE431 档） | 精度达业界标杆 0.001″；`RESTRICT_GAP` 清零；小行星/假想体/恒星全部可用 | 2.1 MB 二进制入库；383 金样重生成；默认档位改变 |
| B 仅修 bug + 文档 | 保留 Moshier 默认，`verify_abs.py` 作为可选项 | 零风险 | 精度停留在 Moshier（§4 误差表） |
| C 折衷 | 数据文件入库但不改默认（显式开关启用） | 兼容两者 | 用户默认仍不精确，心智负担 |

### 实施记录

**① 数据文件随包部署** —— `astroproject/data/ephe/` 新增
`sepl_18.se1` / `semo_18.se1` / `seas_18.se1` / `sefstars.txt` / `seorbel.txt` /
`seleapsec.txt`（合计 2.1 MB）。来源均为本机已有副本、**无需联网**：前三者取自
`E:/data/astrolog_golden/run/ephemeris/`，`sefstars.txt`/`seorbel.txt` 取自
`E:/data/gitCode/sweph/src/`，`seleapsec.txt` 取自 SWE 源码树（官方 stub，仅含
`20081231`，其余年份由 SWE 内置表覆盖）。CMake 新增 `ephe_data` 目标，构建时
拷贝到各 exe 输出目录旁的 `ephe/`（`bin/` 已被 .gitignore 排除，不入库）。

**② 修好「可执行文件目录发现」** —— 原版 `dirs.executable.dir` 恒为空字符串，
即星历数据只能靠 CWD 命中；随包数据放在 exe 旁时**在任意 CWD 下都读不到**，
SWE 静默回退 Moshier。现由 `GetExecutableDirectory()`（Windows
`GetModuleFileNameA` / POSIX `readlink /proc/self/exe`）在运行时填充，
`SetEphemerisPath()` 搜索链改为
`CWD → CWD/ephe → exe 目录/ephe → exe 目录 → ../ephemeris`；
并新增 `ResolveDataFile()` 供 `FileFind()` 复用（顺带修掉其硬编码 Windows
反斜杠拼接导致的非 Windows 平台失效）。环境变量 `SE_EPHE_PATH` 优先级最高，
可整体覆盖（CI/自定义部署用）。

**③ 383 份金样重生成到 DE431 档** —— 原版工具链工作目录
`E:/data/astrolog_golden/run/` 同步部署同一套数据文件后，各 `gen_*_goldens.py`
（navamsa / harmonic / calendar-ephemeris / restrict / mode）**无需改动**即产出
DE431 档。natal 族（64 份 = 8 基础 + 8 `-U` + 48 宫位系矩阵）的生成器历史上
未入库，由新增的 `test/gen_natal_goldens.py` 重建，并经过**自校验**：先把原版
工作目录的数据文件移走回到 Moshier 档重跑，结果与仓库中旧金样**逐字节一致
（git diff 为空）**，确认重建逻辑无误后，才在 DE431 档正式写入。

**④ `RESTRICT_GAP` 清零** —— Chi/Cer/Pal/Jun/Ves/Pro 6 个对象随 `seas_18.se1`
+ `seorbel.txt` 到位后可由 SwissEph 正常计算并与原版逐位一致；`verify_cli.py`
中该跳过集合清空。保留为空集作**回归哨兵**：数据文件一旦缺失导致
`swe_calc` 再返回 `rc=-1`，此处会立即 FAIL 而非静默降级为 0。

### 验收（2026-09-15）

| 项 | 结果 |
|---|---|
| `verify_cli.py` | **383/383 passed**（DE431 档；`RESTRICT_GAP` 清零后数值全字段严格） |
| `verify_abs.py` | **PASS** —— 档位对账正常（A=Moshier vs B=DE431，max **2.255″ @ lon-2100**）；两档须可观测不同，否则判 FAIL（防静默回退） |
| `ctest` | **31/31 passed**（当时口径；2026-09-15 追加 `unit_timezone`/`unit_atlas` 后为 **33/33**） |
| 覆盖提升 | 小行星 Chi/Cer/Pal/Jun/Ves、假想体 Proserpina、真实恒星（`sefstars.txt`）由「算不出/崩溃」转为可精确计算并与原版逐位一致 |

### 回滚方式

若需回到 Moshier 档：删除/移走 `data/ephe/*` 并重新构建（CMake 会停止部署），
然后 `git checkout` 任一历史版本的 `test/golden/`。原版工具链的档位由
`E:/data/astrolog_golden/run/` 下同名文件是否存在决定。

### 6.1 CI 部署陷阱与三道防线（2026-09-15，pipeline #98 事故）

**事故现象**：`golden_diff_prod` 报 **135/383**，248 份金样逐一 FAIL，误差
1e-5~1e-4 度（月亮纬度差到 3.4e-4）。单看 diff 极易误判为「计算回归」。

**根因**：`ephe_data` 是独立的 `add_custom_target(... ALL ...)`，而 CI 的
`golden_diff_*` 用 `cmake --build --target astrolog32-cli` —— **显式指定目标时
ALL 目标不会被执行**，干净构建下 `bin/linux/Debug/ephe/` 从未生成，SWE 静默
回退 Moshier，与 DE431 金样对不上。本地之所以全绿，是因为本地走默认 `all`。

**这道坑的本质**：数据缺失不会报错，只会让精度掉 ~500 倍 —— 属于**静默降级**，
必须靠显式断言拦住。已布三道防线：

| # | 防线 | 位置 | 作用 |
|---|---|---|---|
| 1 | 构建依赖 | `CMakeLists.txt` 末尾：所有 `EXECUTABLE` 目标 `add_dependencies(<t> ephe_data)` | 任何方式构建任一 exe 都必然带出 `ephe/` |
| 2 | CI 显式 | `gen-gitlab-ci.py`：`--target ephe_data --target astrolog32-cli` | 与 ① 互为双保险，且在日志中可见 |
| 3 | 运行哨兵 | `test/verify_cli.py::check_ephe_data()` | 对拍前先断言 `.se1` 可达，缺失立即报可操作错误；`ALLOW_MOSEPH=1` 可显式降级为告警 |

配套：发布制品（`*.tar.gz`）现已包含 `ephe/`（原仅 `lib include MANIFEST`），
`verify_*` 门禁新增「制品必须含 `*.se1`」校验，MANIFEST 增加 `EPHE=` 字段。

> 教训固化：凡是「静默回退」型依赖（数据文件、时区库、字体），都要在**最接近
> 失败点**的地方断言，而不是等下游 383 行 diff 来间接暴露。

---

## 7. 对账工具用法

```bash
# 相对契约（本仓 vs 原版 golden）—— 383 份 + tz/atlas 断言
python test/verify_cli.py astroproject/bin/windows/Debug/astrolog32-cli.exe

# 档位对账（回退档 Moshier vs 标杆档 DE431）—— 防静默回退哨兵
python test/verify_abs.py
```

凡用 `--dir-a/--dir-b` 覆盖的运行目录必须是**真实 Windows 路径**（Git Bash 的
`/tmp` 是 MSYS 虚拟路径，原生 exe 无法识别，会静默写不出文件）；不带参数时脚本
会自动创建真实临时目录。A 档由 `--ephe-a`（默认 `test/.ephe_none` 空目录）经
`SE_EPHE_PATH` 强制回退 Moshier。

---

## 8. 引用

* Astrodienst, *Swiss Ephemeris — for 8000 years and more*：
  <https://www.astro.com/swisseph/swephinfo_g.htm>
* Astrodienst, *Swiss Ephemeris Programming Documentation*（`swisseph.htm`，档位与精度）
* NASA JPL Horizons API：<https://ssd.jpl.nasa.gov/api/horizons.api>（本沙箱网络不可达，未采用）
* Kerykeion, *Astrology Software Development: Architecture and Key Decisions*
  （宫位系/ayanamsa/tzdata 同业基线）
