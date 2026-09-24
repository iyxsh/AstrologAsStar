#ifndef ASTROGRAPH_H
#define ASTROGRAPH_H

/* P2 次级盘型第六片 —— 星体关系图 / Astro-Graph 表（对齐 golden
 * astrolog.cpp:40830 `ChartAstroGraph`，2026-09-24）。
 *
 * ── 原版实现要点（忠实照抄，勿"修正"）────────────────────────────────
 * 1. 数据源 = 当前盘的**黄经/黄纬**（cp0.longitude/latitude），先做
 *    `Tropical()` 岁差修正，再 `EclToEqu`（黄道→赤道）：
 *      planet1[i] = Deg2Rad(i == oMC ? is.MC : cp0.longitude[i])
 *      planet2[i] = Deg2Rad(cp0.latitude[i])
 *      EclToEqu(&planet1[i], &planet2[i])     // = CoorXform(z, l, is.rObliquity)
 *    ⇒ **零新算法**，直接复用本仓既有 `CoorXform`（utils.cpp，与原版逐字节同）。
 * 2. 地理基经度 `lo = DegMin2DecDeg(ciMain.lon)`，随后 `if (lo < 0) lo += 360`。
 *    ★ 与 core/horizon.cpp 同坑：`ciMain.lon` 是 **DegMin 编码**，必须
 *      `DegMin2DecDeg()`（golden 亦然），**绝不可**当度直接使用。
 * 3. 三行「线位」表：
 *      mc[i] = 归一(lo + Rad2Deg(planet1[oMC] − planet1[i]))      → (−180, 180]
 *      ic[i] = mc[i] + 180，> 180 则 −360
 *      zenith[i] = Rad2Deg(planet2[i])
 * 4. 每行只打印 `%3.0f%c `（**整数度**，无分秒）：方位字母取 `z < 0 ? 'e' : 'w'`
 *    （**e = 负 = 东经、w = 正 = 西经**，与原版一致，勿按"东为正"改）；纬度字母
 *    `y < 0 ? 's' : 'n'`。
 * 5. 纬度扫描：`j` 从 **+80 递减到 −80**，步长 = `nAstroGraphStep`
 *    （`FValidAstrograph(n) = (n > 0 && 160 % n == 0)` ⇒ 合法值 1,2,4,5,8,10,
 *     16,20,32,40,80,160；**实测默认 = 5**，见下「可达性」）。
 *    每个 j 打两行：`Asc@%2d%c: ` 与 `\nDsc@%2d%c: `（后者自带换行前缀），
 *    两行值均为 `%3.0f%c `；`ad*ad > 1.0` 时该对象打 `" --- "`（5 字符）并置
 *    `as1/ds1/ad-save = rLarge`。
 *    参考角 `longm = Deg2Rad(Mod(Rad2Deg(planet1[oMC]) + lo))` 在扫描前算一次。
 * 6. 行选条件（**表头与数据行一致**）：`for (i = 1; i <= cObj (117); i++)
 *    if (!ignore[i] && FThing(i))`，`FThing(o) = (o <= cThing(18) || o >= uranLo(34))`。
 *    ⇒ 默认 `ignore1[]` 下恰好 **27 列**（1..10 行星 + 16 北交点 + 16 颗恒星），
 *      其中 `oMC(31)` 因 `FThing` 为假**不占列**，但 `planet1[oMC]` 仍被算出
 *      （原版 `if (!ignore[i] || i == oMC)` 那个 `||` 就是为它准备的）。
 *    ★ 列宽：非 CJK 支为 `"  %c%c%c"`（2 空格 + 短名前 3 字符），CJK 支
 *      `" %c%c"`。本仓 `wi.chs` 恒 false ⇒ 只实现非 CJK 支。
 * 7. ★★ **短名不足 3 字符的 NUL 截断怪癖（必须照抄）**：`%c%c%c` 会把字符串
 *    结尾的 `L'\0'` 当作第 3 个字符写进缓冲 ⇒ `_swprintf` 提前终止，实际只输出
 *    **4 字符**而非 5。默认态第 27 列对象 117 的短名是 `"10"`（2 字符）⇒
 *    表头该列输出 `"  10"`、`"-------:"` 行仍是 `"  ###"`（不短）。详见 .cpp。
 * 8. 表头整行的拼装顺序（原版无额外换行，全靠串内 `\n`）：
 *      "Object :"  → 各列 5 字符 → "\n-------:" → 各列 "  ###"
 *      → "\nMidheav: " → mc 值 → "\nNadir  : " → ic 值
 *      → "\nZenith : " → zenith 值 → PrintL2()（"\n\n"）→ 纬度行…
 *    资源串原文（golden resources_en.rc:3714-3727）：
 *      sObject="Object :"  sMidheav="\nMidheav: "  sNadir="\nNadir  : "
 *      sZenith="\nZenith : "  sAscendant="Ascendant "  sDescendant="Descendant"
 * 9. 输出是**追加式**：原版 `PrintChart` 里 `if (us.fAstroGraph) { if
 *    (is.fMult) PrintL2(); ChartAstroGraph(); }`，与 -Z/-l/-j 同构（前有分隔空行）。

 * ── 可达性（2026-09-24 实测定论）──────────────────────────────────────
 * `case 'L':` 在**顶层 CLI switch**（astrolog.cpp:22027 区块）：
 *      if (ch1 == '0') SwitchF(us.fLatitudeCross);       // -L0（本片**未移植**）
 *      if (argc > 1 && (i = atoi(argv[1]))) { … us.nAstroGraphStep = i; }  // 步长
 *      SwitchF(us.fAstroGraph);
 * ⇒ `-L` 与 `-L <n>` **CLI 可达** ⇒ **真·原版金样**（golden exe `-L -os <file>`）。
 * ★ 实测（golden 3.51 变体，2026-09-24）：
 *      `-L`        → 纬度行 80,75,…,−80（步长 **5**）；源码里 `nAstroGraphStep`
 *                    无任何默认赋值点，**默认值只能实测确定**（=5）。
 *      `-L 20`     → 纬度行 80,60,40,20,0,−20,−40,−60,−80（步长 20 生效）。
 *    ★ 步长是**独立 argv**（`-L 20`），不是 `-L20`；`-L0` 是特例（ch1=='0'）。
 *
 * ── ★★ 本片挂账：`-L0`（纬度交叉表）**未移植**，原因 = 金样不可复现 ──────
 * 原版 `-L0` 在表体之后另打一段 "BODY Ascendant/Descendant crosses BODY
 * Midheaven/Nadir at …" 交叉表。**实测（2026-09-24，golden 裸 exe）该表的对象集
 * 与其自身的表头对象集矛盾**：
 *   · 同一函数、同一 `ignore[]`、同一次调用 —— 表头 27 列（守卫
 *     `!ignore[i] && FThing(i)`），而交叉表却引用了**被表头排除**的对象：
 *     `Jun`(14)、`SoN`(17)、`Lil`(18)、`For`(19)、`EaP`(21)、`5th`(26 宫头)、
 *     `12t`(33 宫头)、`Ach`(43)、`Cap`(48) …（`b 1958` 主样本实测 612 行交叉）。
 *   · 交叉收集循环的守卫（astrolog.cpp:41064/41068）与表头**逐字相同**
 *     （`!ignore[l] && FThing(l)` / `ignore[k] || !FThing(k) → continue`），
 *     源码层面**不可能**产出上述集合 ⇒ 金样与源码守卫不一致（同类"上游怪癖"，
 *     参照 influence 片的越界 UB 处置）。
 *   · 对照实验：`-R0 -L0`（全 ignore）→ 表头空 **且交叉表 0 行**（说明交叉段
 *     确实依赖 `ignore[]`）；`-Ru -L0`（冥王星族翻可见）→ 交叉行涨到
 *     **749 = MAXCROSS(750) − 1 饱和**。
 *   · 结论：`-L0` 的**真值不可自源码推出**，须先按 influence 片的老办法
 *     「从 src 重建 exe + 逐位对拍」定位差异后再移植。**本模块只发 `-L` 主表**，
 *     不发任何交叉表数据（宁可缺，不给错）。

 * ── 输出通道 ─────────────────────────────────────────────────────────
 * `GetAstrographMachineText(step)` → `@0615` 机读块：`@0615` + `#` 元数据行
 *   + **逐字节等于 golden `-L -os`** 的表体行（含表头/短横/三线位/纬度行）。
 * `GetAstrographJSON(step)` → 结构化 JSON（列 + 纬度行，`undef` 用 `null`）。
 */

#include "../astrolog_lib.h"
#include <vector>
#include <string>

/* 参数：全部为「已从引擎取出」的原始量，便于单测脱离引擎全局态。 */
struct AstrographParams
{
	int    step;             /* 纬度步长（FValidAstrograph：n>0 && 160%n==0） */
	double obliquityRad;     /* is.rObliquity（EclToEqu 用） */
	double sidOffsetDeg;     /* is.rSid（Tropical 用） */
	double sidCorrDeg;       /* us.rSiderealCorrection（Tropical 用） */
	double mcLongitudeDeg;   /* is.MC —— 仅 oMC(31) 用它，其余用 cp0.longitude */
	double geoWestLonDeg;    /* DegMin2DecDeg(ciMain.lon)，调用方负责已归一 */
};

/* 一列 = 一个可见对象在三条线位上的值（度，west 正、南负）。 */
struct AstrographCol
{
	int    obj;
	double mc;
	double ic;
	double zenith;
};

/* 一个纬度行（Asc 与 Dsc 各一组；rLarge 表示原版 " --- " 不可达）。 */
struct AstrographLatRow
{
	int lat;
	std::vector<double> asc;
	std::vector<double> dsc;
};

struct AstrographResult
{
	std::vector<AstrographCol>    cols;
	std::vector<AstrographLatRow> lats;
};

/* 短名 → 至多 3 字符的宽串（out 容量 4）。等价原版 `%c%c%c` 的取值语义，
 * **含「短名 < 3 字符时第 3 位为 NUL」的怪癖**（详见 .cpp）。 */
void AstrographObjName3(int obj, wchar_t out[4]);

/* 纯函数核心：objs 为可见列（升序 = 原版 i 序），lon/lat 为黄经/黄纬（度）。 */
AstrographResult ComputeAstrograph(const int* objs, int nObj,
	const double* lonDeg, const double* latDeg, const AstrographParams& p);

/* 引擎胶水：从 cp0/ciMain/is/us/ignore1 取参并算列（算盘后调用）。 */
AstrographResult AstrographFromEngine(int step);

/* `@0615` 机读块（UTF-16 宽串；对拍器按 `#` 剥元数据）。 */
ASTROLOG32_API std::wstring GetAstrographMachineText(int step);

/* JSON 通道（同一参数集）。 */
ASTROLOG32_API std::string GetAstrographJSON(int step);

#endif /* ASTROGRAPH_H */
