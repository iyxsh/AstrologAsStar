#ifndef ZODREL_H
#define ZODREL_H

/* P3-G 黄道释放 Zodiacal Releasing（对齐 golden newChart.h:22374 class ZodRelL1
 * + astrolog.cpp:39708 ChartZodRel，2026-09-10）。
 *
 * ── 算法（严格移植自原版，勿"修正"）────────────────────────────────
 * 1) 星座年限表 planper[12] = {15, 8, 20, 25, 19, 20, 8, 15, 12, 30, 30, 12}
 *    = 按**星座守护星**分配七政年限（Sat30 占 Cap/Aqu 两宫、Jup12 占 Sag/Psc、
 *      Mar15 占 Ari/Sco、Ven8 占 Tau/Lib、Mer20 占 Gem/Vir、Moo25 占 Cnc、
 *      Sun19 占 Leo），合计 214。
 * 2) 年长 daysperyear = 365.25（默认）或 360（options.zregyptian 埃及年）；
 *    options.zr27cap → planper[9] = 27（土星 27 年上限变体），否则 30。
 * 3) L1 段（level=1）：从 options.ZodRelsign 起共 options.ZodRelperiod 段（默认 6），
 *    第 n 段星座 = (sign + n) mod 12，段长 = daysperyear × planper[sign_n] 天。
 * 4) L2 段（level=2）：每段 L1 内自本段星座起逐星座细分，步长
 *    (daysperyear/12) × planper[signsub]；累计 months，当 months/12 > planper[sign1]
 *    （即 L2 累计 ≥ L1 段长）停止。
 * 5) LB（Lord Bound，原版显示 " --- LB"）：L2 序列下一星座回到 L1 段首星座且本段
 *    尚未 LB 过 → 跳**对宫**(signsub+6 mod 12)，每段最多一次。
 * 6) 起算日 = 本命 yea/mon/day（原版取 time1.orig*，未经时区换算）；时分沿用
 *    出生时分、不推进。日期推进用 swe_julday/swe_revjul，1582-10-15 前后自动切
 *    Julian/Gregorian（共享 astro::IsGregorianDate）。
 * 7) 原版 zrsA[120] 为固定数组；极端配置（sign=9/10 单段 ~45 条 × 6 段）会越界写。
 *    本实现用 std::vector 存储但**保留原终止条件**，仅加 num>=120 安全护栏。
 *
 * ── 与 P3-C Decennial 的边界 ──────────────────────────────────────
 * 二者是 newChart.h 中的同源复制演化体（同含 zrs zrsA[120]、sign1=
 * options.ZodRelsign、period1=options.ZodRelperiod、printZodRel()），但：
 *   - Decennial = **七政**时段（迦勒底/黄道序 + 昼夜 sect，主周期恒 3870 天）；
 *   - ZodRelL1 = **星座**时段（无昼夜、不看本命七政，只有 L1/L2 两层）。
 * Decennial 里的 sign1 是复制残留（未参与输出），本模块不用它。
 *
 * ── 验收方式 ──────────────────────────────────────────────────────
 * 原版该表仅由菜单命令 cmdZodRel2 → wi.nMode=gZodRel(55) 触发，**无任何 CLI
 * 开关可达**（us.fZodRel 唯一置位点在 ProcessState() 的 switch(wi.nMode)；
 * wi.nMode=55 只由菜单赋值；CLI 开关字母已穷举排除）。故**无原版文本金样**，
 * 走 Feathers 自产审批基线：unit_zodrel 的「算法自洽 + 标准占星事实」oracle。
 *
 * 星座编号 0=Ari .. 11=Psc（与 astro:: 域层一致）。
 */

#include "../astrolog_lib.h"
#include <vector>
#include <string>

struct ZodRelPeriod {
	int sign;        /* 0..11 */
	int level;       /* 1 = L1 段，2 = L2 子段 */
	int y, m, d;     /* 该段起始日期（本地日历日） */
	int hour, min;   /* 起始时刻（沿用出生时分，原版不推进） */
	bool lb;         /* Lord Bound 标记（仅 L2 有意义） */
};

struct ZodRelResult {
	int  startSign;   /* options.ZodRelsign：L1 起始星座 0..11 */
	int  periods1;    /* options.ZodRelperiod：L1 段数（默认 6） */
	bool egyptian;    /* options.zregyptian → 年长 360（否则 365.25） */
	bool cap27;       /* options.zr27cap → planper[9] = 27（否则 30） */
	int  birthYear, birthMon, birthDay;
	std::vector<ZodRelPeriod> periods;   /* L1 + 其下 L2，按生成顺序 */
};

/* 计算黄道释放表。sign=起始星座(0..11)，period=L1 段数(>0)，
 * egyptian=埃及年(360)，cap27=土星 27 年上限变体。 */
ZodRelResult ComputeZodRel(const ChartInput& natal,
	int sign = 0, int period = 6, bool egyptian = false, bool cap27 = false);

/* 星座编号 → 缩写（"Ari"/"Tau"/.../"Psc"） */
const char* ZodRelSignAbbr(int sign);

#endif // ZODREL_H
