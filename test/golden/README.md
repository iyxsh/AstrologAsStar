# test/golden — Astrolog32 v3.51 数值金样（P0.2）

本目录存放对齐验收用的**数值金样**：由原版 Astrolog32 v3.51（CANON 工程
`A32_V3_51_Proj`）源码的 console 变体产出，作为 `astrolog32-cli` 逐项 diff 的行为锚点。

## 文件约定

- 每份金样 = `# golden:`（中文场景说明）+ `# cmd:`（复现命令）+ `@0203` 位置表主体。
- 格式：UTF-8、LF、无 BOM、无行尾空白、无空行（`gen_goldens.py` 归一化产物）。
- 主体是机器可读 **@0203 position table（9 位小数）**，优于文本 listing 的角分精度，
  且不携带文本排版头（规避 PrintHeader 宽字符 cosmetic 截断）。

## 金样档位：DE431 文件制（2026-09-15 起）

本目录 383 份金样由原版 `astrolog32-golden.exe` 生成。自 2026-09-15 起，原版
工具链工作目录与本仓 `astroproject/data/ephe/` 部署了同一套星历数据文件，因此
金样锁定的是 **DE431 文件制档（业界标杆 0.001″）**，而非早期无数据文件时静默
回退的 Moshier 档。

* 金样仍属**相对契约**：证明「重构 == 原版 3.51」；
* **绝对精度**由 `test/verify_abs.py` 单独把关（与 DE431 业界标杆对账，现为 PASS）；
* 数据文件清单、部署/搜索链、回滚方式见 **`docs/ACCURACY-BASELINE.md` §6**。

### 重生成（档位变化或原版行为变化后）

```bash
python test/gen_natal_goldens.py                    # natal 族 64 份（基础/-U/宫位系矩阵）
python test/gen_navamsa_goldens.py
python test/gen_harmonic_goldens.py
python test/gen_orig_calendar_goldens.py
python test/gen_restrict_goldens.py
python test/gen_mode_goldens.py <cli.exe>           # 其余模式 + 全部 json-* 基线
```

★ **两端必须同档**：原版 exe 的档位由 `E:/data/astrolog_golden/run/` 下是否存在
数据文件决定；本仓 exe 由 exe 目录旁的 `ephe/`（CMake 自动部署）决定。

★ **自校验**（确认重建逻辑未失真）：把原版工作目录的数据文件移走即回到 Moshier
档，此时重跑 `gen_natal_goldens.py` 应与仓库中旧金样**逐字节一致**（`git diff`
为空），确认无误后再在 DE431 档正式写入。

## 来源与复现（宿主，不入仓库）

生成器在宿主 `E:\data\astrolog_golden\`（mingw32 console 变体 `astrolog32-golden.exe`
+ `gen_goldens.py`），详见其 README。重建 8 份金样：

```bash
cd E:\data\astrolog_golden
python gen_goldens.py E:/data/gitCode/AstrologAsStar/test/golden o0
```

命令行语法实证（供 CLI 对拍复用）：`-qb M D Y T dst zon lon lat` 全参（lon 西正东负、
zon 东正西负）；`-os <file>` 落文本（UTF-16LE）；数值走 golden_main 自有 `--o0 <path>`。

## 场景覆盖（8 份）

| 文件 | 场景 | 覆盖点 |
|---|---|---|
| bj-1958-1204 | 北京 1958-07-04 12:01 CST(+8) | 东经/北半球/正时区 |
| ny-2000-dst | 纽约 2000-06-15 EDT(-4) | 夏令时 dst=1 |
| lon-1900 / lon-2100 | 格林尼治 1900 / 2100 | ±100 年历元边界 |
| syd-1999-dst | 悉尼 1999 夏令时 | 南半球 + 夏令时 |
| arctic-2020 | 北极圈 78N | 近两极（宫位语义需 CLI 复核） |
| shanghai-1988 | 上海 1988 | 东经代表性 |
| la-1969-negzone | 洛杉矶 1969 负时区 | zon<0（西八区 PST） |

## 真实金样矩阵（原版 exe 可达，共 204 份）

上表 8 个场景各自展开为多个**通道**（同一命令行加不同原版开关），合计 204 份：

| 后缀 | 原版开关 | 覆盖点 | 份数 |
|---|---|---|---|
| （无） | — | `@0203` 基准盘 | 8 |
| `.U` | `-U` | 扩展对象集（槽位 45/46/47/52… 的 Uranian/Hamburg 等启用，基准盘恒为 `0Ari`） | 8 |
| `.hs00`…`.hs15` | `-c <n>` | 16 宫位系矩阵（bj / la / syd 三场景 × 16） | 48 |
| `.navamsa` | `-9` | **九分盘 D9（`gNavamsa=54` / `us.fNavamsa`）**，2026-09-12 新增 | 8 |

> `.navamsa` 与其余模式段的差别：它**不是**独立机器号，而是把 `@0203` 表里的
> `cp0.longitude[]` 全体换成 `Navamsa()` 结果（`cusp_pos[]` 不动），故对拍复用
> `cmp_natal`（`verify_cli.py` 的 `# mode: navamsa`）。生成器 =
> `test/gen_navamsa_goldens.py`（走 golden_main 自有 `--o0` 通道拿 9 位小数，
> 与 `-os` 的角分精度区分）。原版开关可达性是本模式能拿真金样的根据：
> `us.fNavamsa` 经 `-9` 置位（见 REFACTOR-ALIGN-PLAN §5.4），而 `fAnti*`/`f12parts*`
> 只由 GUI 菜单置位 → 那三族只能走 oracle。

## -R 对象可见性族（真金样，共 88 份，2026-09-14 新增）

上表 8 个场景各再展开 11 个 `-R` 形态，命名 `<scenario>.R*.golden.txt`，
`# mode: restrict`（对拍复用 `cmp_natal`，见 `verify_cli.py` 的 `cmp_restrict`）。
生成器 = `test/gen_restrict_goldens.py`（走原版 `--o0` 通道拿 9 位小数）。

| 后缀 | 原版开关 | 覆盖点 |
|---|---|---|
| `.R` | `-R` | 裸翻转：`oChi..oVesta` + `oLil..oEP` |
| `.R0` / `.R1` | `-R0` / `-R1` | 全隐 / 全显（后者兼启用 `us.fAllStar`） |
| `.RC` | `-RC` | 翻转 12 宫头可见性 |
| `.Rur` | `-Ru` | 翻转天王星族 34..42 |
| `.Rst` | `-RU` | 翻转恒星 43..117 |
| `.RT` | `-RT` | 作用 `ignore2[]`（不扰动 `@0203`，故与基准盘同表） |
| `.R11` | `-R 11` | 数字索引（`atoi` 回退 → `oChi`） |
| `.RSun` | `-R Sun` | 对象名（前三字符匹配） |
| `.R1112` | `-R 11 12` | 多对象消费 |
| `.Rstar` | `-R Ach` | **恒星名** → `starLo=43` 可见（40 → 41 行） |

> ★ **Windows 文件名大小写不敏感**：`-Ru`/`-RU` 若直接用 `Ru`/`RU` 作后缀会落到
> 同一文件（后者覆盖前者），故后缀必须**大小写不敏感唯一** → 用 `Rur`/`Rst`。
> ★ `.Rstar` 专门锁定「`szObjShortNameEnglish[]` 必须与原版一样是 118 项」——
> 该表若截断到 `oProserpina=42`，`NParseSz(pmObjectEn)` 走全表即越界读（SIGSEGV）。

## P2 次级盘型族（真金样，2026-09-21 ~ 09-24 新增，共 94 份）

| 后缀 | 机器号 | 原版开关 | 生成器 |
|---|---|---|---|
| `.orbit` | `@0610` | `-S` | `gen_orig_orbit_goldens.py` |
| `.horizon` / `.horizonprime` | `@0611` | `-Z` / `-Z -Z` | `gen_orig_horizon_goldens.py` |
| `.sector` / `.sectorapprox` | `@0612` | `-l` / `-la` | `gen_orig_sector_goldens.py` |
| `.midpoint-list` | `@0613` | `-m` | `gen_orig_midpoint_goldens.py` |
| `.influence` / `.influenceplanets` | `@0614` | `-j` / `-j0` | `gen_orig_influence_goldens.py` |
| `.astrograph` / `-s20` / `-s40` | `@0615` | `-L` / `-L 20` / `-L 40` | `gen_orig_astrograph_goldens.py` |
| `.inday-horizon` | `@0616` | `-Zd` | `gen_orig_inday_horizon_goldens.py` |
| `.astrograph-cross` | `@0615`（**追加段**，不占新号） | `-L0`（AAS：`--astrograph-cross`） | `gen_orig_astrograph_goldens.py` |

（94 = 64（前五族 8 份 × 8 形态）+ 14（astrograph：8 默认步长 + 3 场景 × 步长 20/40）
+ 8（inday-horizon：8 场景 × `-Zd`）+ 8（astrograph-cross：8 场景 × `-L0`）；
其余 383 份为基准盘族。477 = 383 + 94；再加 P4-A13 主限方向 PD-1a **1 份**
（`.primdir`，派生金样，见下节）⇒ **478**，与 `verify_cli.py` 的计数一致。）

★ `.astrograph` 的步长是**独立 argv**（`-L 20`），不是 `-L20`；合法值
`FValidAstrograph(n) = (n > 0 && 160 % n == 0)` ⇒ {1,2,4,5,8,10,16,20,32,40,80,160}。
★ 原版 `us.nAstroGraphStep` **无任何默认赋值点** ⇒ 默认值只能实测定为 **5**。

★ `-j` / `-j0` 语义反直觉：`us.fInfluenceSign` **默认 TRUE**，而原版 `SwitchF` 是取反
⇒ `-j` = Part A（行星）+ B（星座/宫位）+ C（和谐表）全表；`-j0` = **仅 Part A**
（`-j0` 是"减"不是"加"）。故 `.influenceplanets`（`-j0`）的金样只有 Part A 一段。

### ★★ influence 族的例外：生成器是「去 UB 构建」

`-j`/`-j0` 的 16 份金样**不是**原始 `astrolog32-golden.exe` 的产物，而由**去 UB 全精度
构建** `astrolog32-golden-prec.exe`（宿主 `E:/data/astrolog_golden/src_prec/`）生成。

原因：原版 `ChartInfluence()` 把 `power*[]/Harmon[]/Tension[]/AspectSum[]/Conjunct[]`
按 `cLastMoving+1`(=43) 分配却用 `i <= cObj`(=117) 索引 ⇒ **真实越界 UB**
（`ignore[]` 在 43..117 段实测有 16 个 0，越界实际发生），把 Part C 多行
（Moon/Mercury/Venus/…）的打印值整体"归零"、并出现 `aspsum = 0.0 < conj = 17.9`
这类不可能组合；Part A 的 `power2[jo]`（jo = j±6 ≤ 48，数组仅 43 项）同样越界写。
⇒ **原始 exe 的打印值不可作金样**（详见 `astroproject/include/core/influence.h` 裁剪 e）。

`src_prec` 相对原版**算法零改动**，仅两处机械修改：

1. 上述数组尺寸 `cLastMoving+1` → `NUMBER_OBJECTS`（消除越界）；
2. `ChartInfluence` 的 14 处数值格式串 `%6.1f`/`%7.1f` → `%.9f`。

第 2 项顺带消除了另一个伪差源：原型 `%6.1f` 的 halfway 舍入与 C 的 round-half-even
不一致（实测 `17.25` 被打印成 `17.3`）⇒ 1 位小数金样会持续制造显示粒度误报。

**星历档 = 默认 `.se1` 档**（与其余 383 份金样同一口径）。旧版曾强制 Moshier 档，
导致 ny-2000-dst / arctic-2020 的 `AT`/`A` 段出现 0.0215 / 0.0337 的伪差 —— 这正是
历史上该两例误报的根因，已随档位统一消除。

实测：本仓 CLI 与该构建在默认档下 8 场景 × 2 形态一致到 **≤1e-9**（非 pct 列）
⇒ `verify_cli.py` 对 A/B/C 四段一律 **9 位小数严格对拍**（无 UB 豁免、无启发式恒等式）。

重建：

```bash
bash E:/data/astrolog_golden/src_prec/build_golden.sh   # → src_prec/../run/astrolog32-golden-prec.exe
python test/gen_orig_influence_goldens.py
```

★ `build_golden.sh` / `build_prec_fast.sh` 内**必须** `unset LIBRARY_PATH`：宿主若预设
`LIBRARY_PATH=D:\MSYS2\mingw64\lib`，GCC 的 startfile 查找会优先命中 64 位 mingw64 的
`crt2.o` 并喂给 32 位 ld（报 `file format not recognized`）。

### `-L0` 纬度交叉表：**曾挂账，2026-09-24 撤销并移植**

原版 `-L0` 在 Astro-Graph 主表之后另打一段 "BODY Ascendant/Descendant crosses
BODY Midheaven/Nadir at …" 交叉表。曾据「该表的对象集与其自身表头矛盾」把此子模式
**挂账不发数据**（宁可缺，不给错）。**2026-09-24 重侦察撤销挂账**——所谓矛盾是
**打印端索引怪癖**，源数据完全合法、且**非 UB、确定性可复现**：

* 交叉收集循环的守卫（`astrolog.cpp:41064/41068`）与表头（27 列，`!ignore[i] && FThing(i)`）
  **逐字相同**，索引**全部合法**；
* 「幻名」源自**打印端**：`astrolog.cpp:41142` 名字索引 `j = abs(obj2 - (obj2<50 ? 0 : 100))`
  的 `50` 阈值**假定 `cObj<50`**，而本版 `cObj=117` ⇒ obj2∈[50,99] 的 MC/Nadir 交叉被解成
  `100−obj2` ⇒ 打出 `Jun`(14)←k114 / `SoN`(17)←k117 / `Lil`(18)←k82 / `For`(19)←k81 /
  `EaP`(21)←k79 / `5th`(26)←k74 / `12t`(33)←k67 / `Ach`(43)←k57 / `Cap`(48)←k52——k **全在表头列集**内；
* 证据：golden 交叉表 **obj1 名 100% 在表头集、仅 obj2 出幻名**；单样本连跑 **5 次 md5 逐字节相同**
  （确定性，非 UB）。对照实验仍成立：`-R0 -L0` → 交叉 0 行；`-Ru -L0` → **749 = MAXCROSS(750) − 1** 饱和。

移植**照抄**解码式 / `50` 阈值 / 交叉插值**恒用 5.0**（与真实 `nAstroGraphStep` 无关）/
名字单元 **NUL 截断**（短名<3 时第 3 个 `%c` 取串尾 `L'\0'`，**不补**尾随空格，对象 117 `"10"` ⇒ `10Ascendant`）。
唯一无法逐位一致处：近刀锋交叉靠亚度级 `RSgn(z−x)` 符号，libm 末位差异经 `tan(纬度)` 放大可翻转
极少数（实测每场景**恰 1 条**，均在纬度网格边缘 lat≈79°25′–79°53′）⇒ 对拍器仅豁免**纬度网格边缘**
（`|lat−grid| < 0.75`）的 ≤2 条增删，其余 500+ 条逐字断言。
详见 `astroproject/include/core/astrograph.h` 顶部注释。

## P4-A13 主限方向 PD-1a + PD-1b（**派生金样**，1 份，2026-09-25 新增 / 2026-09-30 扩表）

| 后缀 | 机器号 | 原版开关 | 生成/来源 |
|---|---|---|---|
| `.primdir` | `@0617` | `-pd`（AAS：`--primdir`） | `gen_orig_primdir_golden.py`（原版 `-pd` 全表**过滤派生**，非原版 exe 直出） |

`bj-1958-1204.primdir.golden.txt` = 原版 `-pd`（`PrintPrimDirToText`，Class PrimDirs）
全表 **过滤到 PD-1a+PD-1b 子集**：
- **PD-1a**（2026-09-25）：zodiacal 主限方向 **至角度 significator**{`MC`,`Asc`,`Dsc`,`IC`}
  + terms 边界；
- **PD-1b**（2026-09-30 扩表）：**互行星合相**（promissor 首词 = `Conjunctio` 且
  significator ∈ 行星名；默认 `zodpromsigasps[1]=FALSE` ⇒ 互行星仅合相，见
  newChart.h:11429）——新增 3 行：`Conjunctio AscNode→Jupiter` / `Conjunctio DescNode→Mars`
  / `Conjunctio Mercury→Sun`；
- 全程**非平行**（剔除 `Parallel`/`Contraparallel`）。
主样本北京 1958-07-04 12:01 CST(+8) 得 **29 行**（26 + 3）。

**★ 为何是「派生金样」**：原版 `-pd` 只出**整表**（该盘 122 数据行，含互行星 / 平行 /
次限），其顶层 CLI **不可单独导出切片子集**；本实现（PD-1a/1b 切片）只覆上述子集，
故金样由原版整表按上述判据**机械过滤**得到 —— 这是继 influence 族之后**第二类
「非原版 exe 直出」金样**。派生判据（角度/行星 significator + 合相 promissor + 非平行）
可在生成脚本复现。

**★★ SecMotion（Secondary Motion）定论**：原版 `options.pdsecmotion` **默认 TRUE**
（`OptionsInit`），故 `toZodAscMC` 对 **Moon**（`i==SE_MOON && ioffs==0`）在
`pdsecmotioniter+1`(=3) 次迭代内调 `calcZodSM`：按当前主限弧把 chart 时间推进
`arc/15·0.997269566` 小时、以 `swe_calc_ut` 重算月球黄经黄纬，再投影回赤道得新
`rapl/adlat`，构成不动点迭代。**AAS 若关掉 SecMotion，两条月球方向整体偏移**：
`Trigon Moon→Asc` 13.551（应为 **14.181**，1972.09.07）、`Quinqunx Moon→MC`
10.611（应为 **11.028**，1969.07.14）。`unit_primdir` 以此为回归护栏。
PD-1b 互行星链（`calcInterPlanetary→toPlanet`）对 **Moon promissor** 走同一
SecMotion 机制（`calcArcWithSM`，golden 12567；promissor 为行星本体 ⇒ `aspectus=0`，
significator 侧 aspect 不加在 promissor 上），AAS 复用 `calcZodSM` 简化路径实现。

**口径**：`c.jd` 须取本命盘真实铸造 JD（`MdyToJulian − 0.5 + (tim+zon−dst)/24`，
与 golden `ChartInit` 同源）；`%40.40s` 右对齐 / `%-30.30s` 左对齐 / `%3.3f` 弧角 /
`%d.%02d.%02d - %02d:%02d:%02d` 日期。★ 表体**逐字节**对齐 golden；AAS 仅前置
`@0617` 块标记（对拍器剥标记后严格字符串比对，见 `verify_cli.py:cmp_primdir`）。
★ 对拍注意：CLI 走 **stdout** 时 Windows 文本模式会把 `\r\n` 翻成 `\r\r\n`，解析前
须先剥 `\r`（`-o` 二进制落盘则无此问题）。

## 对拍用法（P0.4 CI 接线）

`astrolog32-cli`（或原生 CLI 变体）以 `# cmd` 行同输入运行 → 归一化到同一约定 →
`diff` 金样。注意：sweph 历元须对齐（金样用原版内嵌 2.10.03 的 .se1 区段 1900–2100）。

## 正确性验证（金样可信度）

金样本质是**原版 `astrolog.cpp` 直接 `#include` 编译**的 console 变体产物——计算代码
（星历 / 宫位 / 坐标）与原版 100% 同源，仅 I/O 入口壳不同。因此"金样 = 原版行为"在源码
层面成立。围绕它做了三层验证：

1. **printf 语义 artifact 修复（关键）**：初版 mingw 构建因 `swprintf` 窄串语义，把
   `@0203  ; A chart positions.`、星座 `C` 等宽串截成首字符。已通过源码级
   `_stprintf`→`_swprintf`（1690 处）修正为 MSVC 宽串语义，应用名 `Astrolog32` / 星座
   `Can` 已与原版一致。
2. **数值稳定性**：修复前后 160 个浮点 token 逐位一致；同输入双跑字节一致。
3. **独立 oracle（pymeeus，纯 Python 第二实现）交叉验证**：对 8 个场景各 10 主行星做
   "星座归属一致性" sanity check，**8/8 场景 sign_mismatch=0**，确认无错配 / 乱码 /
   数量级错误。（pymeeus 返回 J2000/mean 黄经，与金样 of-date tropical/true 存在岁差
   ~0.6° + Moon/行星 mean-vs-true 差异，度数不逐位相等属预期，非金样错误。）

**精确 oracle = 原版 exe**：原版 GUI 二进制 `A32_V3_51_Proj/int/main/astrolog32.exe`
本身支持 `-o0 <file>` 开关（写 @0203 位置表），在**有显示会话**中运行即可逐位比对：

```bash
astrolog32.exe -qb 7 4 1958 12:01 0 -8 -116:23 39:54 -o0 out.txt
# 对比 out.txt 与 bj-1958-1204.golden.txt 的 @0203 主体
```

（headless 下原版 GUI 进消息循环挂起，无法自动化；本目录 `../oracle_check.py` 为
 pymeeus 独立 sanity 验证脚本，依赖 `pip install pymeeus`。）

**★ cmd 时区约定（2026-09-05 重生成定论）**：`# cmd:` 的 zon/lon 遵循引擎「西正」约定
（UT = local + zon − dst；golden astrolog.cpp:50540 MdytszToJulian 与本地端口径逐字一致，
经原版 console 变体实测：北京 zon=-8 → Sun 101.68°=地方正午真值 101.71°）。**东时区传负
（北京/上海 -8）、西时区传正（纽约 +5、洛杉矶 +8）、悉尼 AEST -10、15E 高纬 -1**；dst 表
"输入已含夏令时、引擎先扣 dst"。2026-09-05 已把全部 64 份金样 + 8 份 grands.json 的 cmd
从旧「东正」写法重生成修正——此前北京样例实际落在 UT≈20:01（非北京正午），现为天文正确的
时刻。oracle_check.py 的 ut_epoch 已同步此语义。详见 REFACTOR-ALIGN-PLAN A15 段。

---

## 自产审批基线模式（Feathers approval baseline）

除上文的原版 @0203 金样外，本目录还存放一批**拿不到原版金样**的模式的自产基线：
这些模式在原版里只有 GUI 菜单/对话框入口（三步法判定：flag 唯一置位点在
`ProcessState()` 的 `switch(wi.nMode)` 内，而 `wi.nMode` 只来自菜单命令 → CLI 不可达），
故改用 Feathers 特征测试标准做法——**以重构 CLI 当前输出作为已提交审批基线**，
行为任何漂移都会被 `verify_cli.py` 捕获；正确性另有 `astroproject/test/unit/unit_*.cpp`
的 oracle 断言兜底。

| 模式 | 机器号 | 基线来源 | 变体 |
|---|---|---|---|
| aspects | — | 自产 | — |
| phours | `@0601` | 自产 | — |
| profto | `@0602` | 自产 | — |
| progto | —（@0203 次限盘） | 自产 | — |
| firdaria | `@0603` | 自产 | `firdaria-bonatti` |
| biorhythm | `@0604` | 自产 | — |
| decennial | `@0605` | 自产 | `decennial-zodiacal` |
| zodrel | `@0606` | 自产 | `zodrel-egyptian` / `zodrel-27cap` |
| reception | `@0607` | 自产 | `reception-aspected`（忠实原版口径） |
| houselord | `@0608` | 自产 | — |

重新生成（改了行为后需重跑并提交）：

```bash
python test/gen_mode_goldens.py            # 自动定位最新 astrolog32-cli
python test/verify_cli.py astroproject/bin/windows/Debug/astrolog32-cli.exe
```

**注意**：`gen_mode_goldens.py` 会重写全部模式基线，提交前务必用
`git status test/golden` 确认**只有预期文件变化**——若旧 fixture 被动到，说明发生了
行为漂移，必须先查清再提交，不能直接刷新了事。

`verify_cli.py` 对新模式走**结构化严格比对**（行/字段全等，无需浮点容差），
并用机器号标记（如 `@0607`）区分两种"0 行"：有标记但 0 行 = 合法空结果
（如某盘本就无互容），无标记 = 模式段缺失/格式漂移 → 报错。
