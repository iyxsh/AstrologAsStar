#ifndef PROFECTION_H
#define PROFECTION_H

/* P3-B 小限 Profection（对齐 golden newChart.h:1300 ProfectionsInit
 * + :1596 calcProfPos + astrolog.cpp:4516 DlgProfection 表格循环，2026-09-08）。
 *
 * 算法（严格移植自原版）：
 *   1) 推进量：以「黄道小限（zodprof）」口径为准
 *        offs = Mod( (JD_target - JD_natal) / 12.17474 )
 *      12.17474 = 365.2421904/30（天/度），即 **每年推进 1 星座 = 30°**。
 *      原版 ProfectionsInit 内部先算 rotdeg=diffjd/12.17474，再去掉整数圈
 *      （degintcyc）取 Mod——与本式等价（Mod 已含去圈）。
 *      注：原版 ProfectionsChart 在 zodprof 分支显式 `cyc=0`，由目标日期本身
 *      承载差值，不存在「cyc 与日期双计」；本实现同此口径。
 *   2) 应用（calcProfPos）：
 *        cusps[1..12] += offs, ASC += offs, MC += offs（均 Mod 360）
 *        **行星不动**——只转宫位/轴，这正是小限的传统含义（轮转的是整张盘，
 *        行星留守，从而让不同星座/宫位逐年「经过」ASC）。
 *      ascmc[2..7]（ARMC/Vertex 等）原版不变，本实现同样不动。
 *   3) 年主星（时间主星）= 推进后 ASC 所落星座之传统守护星
 *      （7 星制：Aries=Mar Taurus=Ven Gem=Mer Can=Moon Leo=Sun Vir=Mer
 *        Lib=Ven Sco=Mar Sag=Jup Cap=Sat Aqu=Sat Pis=Jup）。
 *   4) 月限（Monthly Profection）：年推进量按 12 或 13 步细分，
 *      步长 30.4368492 天（12 步）/ 28.0955531 天（13 步，原版 step12 关闭时）。
 *
 * 与行星时段(P3-A)同理：原版小限表由 GUI ListView 填充后经 LVM_GETITEMTEXTW
 * 读取再拼文本（astrolog.cpp:4791），-os 文本通道不会产生该表 → **无文本金样
 * 可对拍**，正确性改由 unit_profection 的「标准占星事实 + 自洽」oracle 锁定：
 *   ① 整数年：age=N 时 offs ≈ N*30°（容差由 12.17474 常数精度决定）；
 *   ② 推进 ASC = 本命 ASC + offs（Mod 360）；
 *   ③ 年主星 = 推进 ASC 落座的传统守护星；
 *   ④ 月限 12 步累计 = 年推进量、各步等分；
 *   ⑤ cyc=0（目标=本命时刻）时 offs≈0，推进 ASC≈本命 ASC。
 */

#include "../astrolog_lib.h"
#include <vector>
#include <string>

/* 小限推进常数（原版硬编码值，勿改——改动即与原版失配） */
#define PROF_DAYS_PER_DEG  12.17474        /* 365.2421904/30 */
#define PROF_TROPICAL_YEAR 365.2421904
#define PROF_MONTH_STEP_12 30.4368492      /* 12 步月限 */
#define PROF_MONTH_STEP_13 28.0955531      /* 13 步月限 */

struct ProfectionResult {
	double jdNatal;      /* 本命 UT 儒略日 */
	double jdTarget;     /* 目标 UT 儒略日 */
	double offs;         /* 推进偏移量（度，0..360） */
	double age;          /* (jdTarget-jdNatal)/365.2421904，可为小数 */
	double natalAsc, natalMc;
	double profAsc, profMc;      /* 推进后 ASC/MC（度） */
	double natalCusps[13];       /* 1..12 本命宫头 */
	double profCusps[13];        /* 1..12 推进宫头 */
	int    natalSign;            /* 本命 ASC 落座 0=Aries..11=Pisces */
	int    profSign;             /* 推进 ASC 落座 */
	int    yearLord;             /* 年主星 0=Sun..6=Saturn（见 ProfectionLordAbbr） */
	int    monthCount;           /* 12 或 13 */
	std::vector<double> monthOffs;   /* 各月累计推进量（度） */
	std::vector<int>    monthSign;   /* 各月推进 ASC 落座 */
	std::vector<int>    monthLord;   /* 各月月主星 */
};

/* 行星索引 → 稳定缩写：Sun/Moon/Mer/Ven/Mar/Jup/Sat（与 PlanetHourAbbr 同序） */
const char* ProfectionLordAbbr(int lord);
/* 星座索引 → 稳定缩写：Ari/Tau/Gem/Cnc/Leo/Vir/Lib/Sco/Sgr/Cap/Aqr/Psc */
const char* ProfectionSignAbbr(int sign);
/* 星座 → 传统守护星（7 星制） */
int          SignTraditionalRuler(int sign);

/* 计算小限。natal=本命；tgtMon/Day/Yea/tgtTim=目标日期时刻（本地时，tz 由
 * tgtZon/tgtDst 给出，西正同引擎惯例）；monthSteps=12（默认）或 13。
 * houseSys 为 Swiss Eph 宫位系字符（默认 'P'=Placidus，与引擎默认一致）。 */
ProfectionResult ComputeProfection(const ChartInput& natal,
	int tgtMon, int tgtDay, int tgtYea, const char* tgtTim,
	double tgtDst, double tgtZon, int monthSteps = 12, int houseSys = 'P');

/* 机器文本 @0602 / JSON（供 astrolog32-cli --profection 与回归对拍）。
 * 公共声明见 ../astrolog_lib.h（单一处，避免默认参数重复定义）。 */

#endif // PROFECTION_H
