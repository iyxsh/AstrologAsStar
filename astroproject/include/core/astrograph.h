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
 * ── ★★ `-L0`（纬度交叉表）—— 曾挂账；2026-09-24 重侦察定论：**可移植，照抄** ──
 * 原版 `-L0` 在表体之后另打交叉表 "BODY Asc/Desc crosses BODY MC/IC at …"。
 * 曾因「交叉表对象集与自身表头矛盾」被挂账。**重侦察结论：不是矛盾，是上游一处
 * 确定性解码怪癖，100% 可自源码推出**：
 *   · 交叉收集循环（astrolog.cpp:41060-41108）守卫与表头**逐字相同**；存进
 *     `CrossInfo.obj1/obj2` 的**索引本身全部合法**（obj1=±l，obj2=±k 或 100±k，
 *     k/l 均属表头列集）。
 *   · 打印时（:41142）求名索引 = `j = abs(obj2 − (obj2 < 50 ? 0 : 100))` ——
 *     该 `50` 哨兵**假定 cObj < 50**，而本版 cObj=117 ⇒ 凡 **obj2 ∈ [50,99] 的
 *     MC/Nadir 交叉**（及 obj2=100−k、k>50 的 Desc 交叉）被解成 `100−obj2`，
 *     于是打印出**不在表头里的名字**（幻名）：
 *     `Jun`(14)←k114、`SoN`(17)←k117、`Lil`(18)←k82、`For`(19)←k81、`EaP`(21)←k79、
 *     `5th`(26)←k74、`12t`(33)←k67、`Ach`(43)←k57、`Cap`(48)←k52。
 *     这些 k 全部落在表头列集 {1..10,16,45,46,47,52,57,67,74,79,81,82,93,96,99,104,114,117}。
 *   · **决定性证据**：golden 交叉表 **obj1 名 100% 在表头集**，仅 obj2 出现幻名；
 *     单样本连跑 5 次 **md5 逐字节相同** ⇒ 确定性，**非 UB**（有别于 influence 片）。
 *   · 对照实验自洽：`-R0 -L0` 全 ignore ⇒ 表头空且交叉 0 行（交叉确依赖 `ignore[]`）；
 *     `-Ru -L0` ⇒ 交叉涨到 **749 = MAXCROSS(750) − 1 饱和**（量大触顶，非越界）。
 * ⇒ **移植策略：忠实照抄解码表达式与 `50` 阈值（勿"修正"）**，即与原版逐字一致。
 *   另须照抄两处上游怪癖：① 交叉插值**恒用 5.0**（与真实步长无关，:41084/41098/41100）；
 *   ② 交叉循环内**借用并覆写** `cp2.vel_longitude[i]`（本实现以本地 adSave 等价替代，
 *   不外泄全局态）。对象短名/索引用 `core/planet.h` 的 `tObjShortName`（0-based）。

 * ── 输出通道 ─────────────────────────────────────────────────────────
 * `GetAstrographMachineText(step, latitudeCross)` → `@0615` 机读块：`@0615` + `#`
 *   元数据行 + **逐字节等于 golden `-L -os`** 的表体行（表头/短横/三线位/纬度行）；
 *   `latitudeCross=true`（原版 `-L0`）时再追加交叉表行（同 golden `-L0` 逐字节）。
 * `GetAstrographJSON(step, latitudeCross)` → 结构化 JSON（列 + 纬度行 + 交叉，
 *   `undef` 用 `null`）。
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
	bool   latitudeCross;    /* 原版 -L0：额外算并打「纬度交叉表」 */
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

/* 一条纬度交叉（原版 CrossInfo 一行，忠实保留**带符号原始索引**，勿归一）：
 *   obj1 = n ? -l : l  —— 符号 + = Ascendant、− = Descendant（l 为对象索引）
 *   obj2 = m ? -k : k              （MC/Nadir 支）或 100 + (m ? -k : k)（Asc/Desc 支）
 *   lon = 交叉经度（度，west 正）；lat = 交叉纬度（度，north 正）
 * ★ 打印时的解码怪癖（`abs(obj2 - (obj2<50?0:100))`）在 GetAstrographMachineText 中
 *   照抄；本结构只存原始值。 */
struct AstrographCross
{
	int    obj1;
	int    obj2;
	double lon;
	double lat;
};

struct AstrographResult
{
	std::vector<AstrographCol>    cols;
	std::vector<AstrographLatRow> lats;
	std::vector<AstrographCross>  crosses;   /* 仅当 latitudeCross=true 时非空 */
};

/* 短名 → 至多 3 字符的宽串（out 容量 4）。等价原版 `%c%c%c` 的取值语义，
 * **含「短名 < 3 字符时第 3 位为 NUL」的怪癖**（详见 .cpp）。 */
void AstrographObjName3(int obj, wchar_t out[4]);

/* 纯函数核心：objs 为可见列（升序 = 原版 i 序），lon/lat 为黄经/黄纬（度）。 */
AstrographResult ComputeAstrograph(const int* objs, int nObj,
	const double* lonDeg, const double* latDeg, const AstrographParams& p);

/* 引擎胶水：从 cp0/ciMain/is/us/ignore1 取参并算列（算盘后调用）。
 * latitudeCross=true ⇒ 追加纬度交叉表（原版 -L0）。 */
AstrographResult AstrographFromEngine(int step, bool latitudeCross = false);

/* `@0615` 机读块（UTF-16 宽串；对拍器按 `#` 剥元数据）。
 * （latitudeCross 默认值在 astrolog_lib.h 声明处给，避免重复默认实参。） */
ASTROLOG32_API std::wstring GetAstrographMachineText(int step, bool latitudeCross);

/* JSON 通道（同一参数集）。 */
ASTROLOG32_API std::string GetAstrographJSON(int step, bool latitudeCross);

#endif /* ASTROGRAPH_H */
