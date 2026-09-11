#ifndef ANTISCIA_H
#define ANTISCIA_H

/* P2 分盘族第一片 —— 映点 / 反映点 / 十二分盘
 * （对齐 golden newChart.h:3755-3965 的 Antiscion / Antiscia 类，2026-09-11）
 *
 * ── 一次计算得到三类派生位置 ─────────────────────────────────────────
 * golden 的 AntisciaInit() 对同一批对象同时产出三组：
 *
 *   ① 映点 Antiscion（ANTISCION=0）
 *        关于 0°Cancer / 0°Capricorn 轴（90°—270°）的镜像。原版分段实现：
 *            lon == 90 或 270    → ant = lon
 *            90 < lon < 270      → ant = Mod(270 + (270 − lon)) = Mod(540 − lon)
 *            lon < 90            → ant = Mod(90  + (90  − lon)) = Mod(180 − lon)
 *            lon > 270           → ant = Mod(270 − (lon − 270)) = Mod(540 − lon)
 *        四段在数学上等价于单一式 Mod(180 − lon)（各段相差 360，Mod 后归一）。
 *        本实现**保留分段结构**以免浮点边界行为与金样产生偏差。
 *        古典校验：Ari↔Lib、Tau↔Vir、Gem↔Leo、Cnc/Cap 自映射。
 *
 *   ② 反映点 Contra-antiscion（CONTRAANT=1）
 *        cant = Mod(ant + 180)，即关于 0°Aries / 0°Libra 轴的镜像。
 *
 *   ③ 十二分盘 Dodecatemoria（DODECATEMORIA=2）
 *        dodec = KeepInZodiac(30·sign + 12·relativeLon)
 *        ★ 注意：这是「星座内度数 ×12」的变体，**不等于**经典 12·lon。
 *          例如 lon=40（Tau 10°）：本式 = 30 + 120 = 150（Vir 0°），
 *          而经典 12·lon = 480 → 120（Leo 0°）。忠实移植，勿"修正"。
 *
 * ── 对象集与槽位 ─────────────────────────────────────────────────────
 * golden 的 planets[] 按 **Swiss Eph SE_* 编号**索引（pls.planets[SE_MOON]），
 * PLANETS_NUM=12 → SE_SUN(0)…SE_PLUTO(9)、SE_MEAN_NODE(10)、SE_TRUE_NODE(11)；
 * 另有 LOF = SE_TRUE_NODE+1 = 12、ASC = 13、MC = 14。共 15 槽。
 *
 * 本仓对象枚举不同（oSun=1…oPlu=10、oNoNode=16、oSoNode=17），故按槽位固定映射：
 *     0..9  = oSun..oPlu（Sun..Pluto）
 *     10    = oNoNode（北交/真节点，对应 golden SE_MEAN_NODE 槽）
 *     11    = oSoNode（南交，对应 golden SE_TRUE_NODE 槽）
 *     12    = oFor（Lot of Fortune）
 *     13    = ASC    14 = MC
 * ⚠ 南北交两槽与 golden 的「平/真节点」语义不完全等同（本仓 A3 为真节点），
 *   属已知差异，已记入 RE-ARCHITECTURE-PLAN.md §6.4。
 *
 * ── RA / Decl 的坐标变换（★实测定论，勿凭直觉改）─────────────────────
 * golden 用自己的包装 swe_cotrans2(lon, lat, 1.0, −obl, &ra, &decl, &dist)
 * （newChart.h:166，内部即 swe_cotrans(xpo, xpn, eps)）。
 *
 * **swe_cotrans 的 eps 符号决定方向：负 = 黄道→赤道，正 = 赤道→黄道。**
 * 实测锚点：Sun 映点位于黄经 77.68°、lat≈0，赤纬真值 = +22.87°
 * （sin δ = sin ε·sin λ = 0.3977×0.9770）；传 **+eps 得到 −22.87**，符号全反。
 * golden 传 `-obl`（obl 为**正**真黄赤交角）→ 原版写法正确，本实现照抄；
 * 其 2432 行做「赤道→黄道」时传 `+obl`，两处自洽。
 * obl 取 swe_calc(SE_ECL_NUT) 的 x[0]（true obliquity，约 23.44°）。
 *
 * ── 可达性（三步法，同 P3-C / P3-G / P1-H）─────────────────────────────
 * us.fAnti / us.fAnti2 / us.f12parts2 的置位点只有两处：ProcessState() 的
 * switch(wi.nMode)（astrolog.cpp:23894-23906）与 GUI 菜单 case cmdShowAntiscia /
 * cmdShowContraAnti / cmdShowDode3（:25368-25414）；wi.nMode = gAnti 等
 * **只来自菜单命令** → CLI 不可达，**无原版文本金样** → 走 oracle（unit_antiscia）。
 */

#include "../astrolog_lib.h"
#include <vector>

/* 槽位总数：12 星体 + LoF + ASC + MC */
#define ANT_SLOTS 15

/* 槽位索引（与 golden 的 0 基编号一致：LOF=12、ASC=13、MC=14） */
enum {
	ANT_SLOT_SUN = 0,   /* 0..9 = Sun..Pluto */
	ANT_SLOT_PLUTO = 9,
	ANT_SLOT_NONODE = 10,
	ANT_SLOT_SONODE = 11,
	ANT_SLOT_LOF = 12,
	ANT_SLOT_ASC = 13,
	ANT_SLOT_MC = 14
};

/* 派生类型（对应 golden ANTISCION / CONTRAANT / DODECATEMORIA） */
enum {
	ANT_KIND_ANTISCION = 0,
	ANT_KIND_CONTRA = 1,
	ANT_KIND_DODEC = 2
};

struct AntiscionPoint {
	int    slot;   /* 0..14 */
	double lon;    /* 派生黄经，已归一 [0,360) */
	double lat;    /* 黄纬（原样带过，golden 对 ASC/MC/LoF 传 0） */
	double ra;     /* 赤经（度） */
	double decl;   /* 赤纬（度） */
};

struct AntisciaResult {
	bool   valid;             /* 盘/星体/交角是否都算成功 */
	double oblDeg;            /* 所用黄赤交角（度，true obliquity） */
	std::vector<AntiscionPoint> antiscia;        /* ① 映点 */
	std::vector<AntiscionPoint> contra;          /* ② 反映点 */
	std::vector<AntiscionPoint> dodec;           /* ③ 十二分盘 */
};

/* ── 三个纯函数：不依赖盘，可直接单测几何性质 ───────────────────────── */

/* 映点：关于 0°Cancer / 0°Capricorn 轴镜像。 */
double AntiscionOf(double lon);

/* 反映点：Mod(映点 + 180)，关于 0°Aries / 0°Libra 轴镜像。 */
double ContraAntiscionOf(double lon);

/* 十二分盘：30·sign + 12·(星座内度数)，★非经典 12·lon。 */
double DodecatemoriaOf(double lon);

/* ── 全量计算 ───────────────────────────────────────────────────────── */

/* 计算 15 槽的三类派生位置。
 *   natal    : 本命盘输入
 *   houseSys : swe 宫位系字符码（默认 'P' = Placidus）
 *   lons/lats: 可选注入槽位黄经/黄纬（各 15 个）；nullptr → 内部按 natal 现算
 *              （LoF 用 L1 昼夜判定 + ASC±(Sun−Moon)，星体走 CalculatePlanetSE）
 */
AntisciaResult ComputeAntiscia(const ChartInput& natal,
	int houseSys = 'P',
	const double* lons = nullptr,
	const double* lats = nullptr);

/* 槽位 → 稳定英文标识（"Sun".."Pluto"/"NoNode"/"SoNode"/"Fortune"/"Asc"/"Mc"） */
const char* AntisciaSlotName(int slot);

#endif // ANTISCIA_H
