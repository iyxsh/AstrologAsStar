#ifndef RECEPTION_H
#define RECEPTION_H

/* P1-R 互容 / 接纳 Reception（对齐 golden astrolog.cpp:8761 Reception()
 * + :8765 rulesT[] 入庙表 + :8766 rulesT2[] 擢升表，2026-09-10）。
 *
 * ── 算法（严格移植自原版，勿"修正"）────────────────────────────────
 * 1) 入庙表 rulesT（1 基星座 → 1 基对象号）
 *      Ari Tau Gem Cnc Leo Vir Lib Sco Sgr Cap Aqr Psc
 *      Mar Ven Mer Moo Sun Mer Ven Mar Jup Sat Sat Jup
 *    即「传统七政守护」，已收口为 L1 astro::SignTraditionalRuler（唯一事实源）。
 * 2) 擢升表 rulesT2（同上，0=无擢升）
 *      Ari Tau Gem Cnc Leo Vir Lib Sco Sgr Cap Aqr Psc
 *      Sun Moo  -  Jup  -  Mer Sat  -   -  Mar  -  Ven
 *    已收口为 L1 astro::SignExaltationRuler（本次新增，原重构仓缺失该表）。
 * 3) 对七政两两星对 (i > j)：
 *      j1 = 星 j 落座之主宰；i1 = 星 i 落座之主宰
 *      j1 == i → 「j 被 i 接纳」；i1 == j → 「i 被 j 接纳」
 *      二者同时成立 → 「i 与 j 互容」
 *    擢升表同法再判一遍（同一星对可同时有入庙接纳与擢升接纳两条记录）。
 * 4) 原版只在**存在相位**的星对上判定（Reception() 挂在 ChartAspect 的
 *    grid 扫描循环里，靠 `if (k = tempgrid.n[j][i])` 过滤）。这是实现耦合而
 *    非古典定义——传统上互容是「主宰关系」，与是否成相无关。故本实现保留
 *    gridIn 参数：传 nullptr = 判定全部 21 对（可测、古典口径）；
 *    传 CLI 的 FCreateGrid 结果 = 忠实原版只取有相位对。
 * 5) 输出序：原版按相位力量 p = rAspInf[k]·√(ppower1[i]·ppower1[j])·
 *    (1 − |orb|/60/orb) 降序（fSortAspectsByOrbs 时改按 |orb| 升序）。
 *    本实现在 gridIn 为空时退化为 (i, j) 扫描序（i 升序、j 升序），
 *    单测断言**集合**而非顺序。
 *
 * ── 可达性（三步法，同 P3-C/P3-G）──────────────────────────────────
 * disReception 唯一置位点在 GUI 对话框（astrolog.cpp:54014
 * GetCheck(IDC_CHECK1)），无任何 CLI 开关 → **无原版文本金样**，
 * 走 Feathers 自产 oracle（unit_reception）。
 *
 * 对象号 1=Sun .. 7=Saturn（oSun..oSat）；星座 0=Ari .. 11=Psc。
 */

#include "../astrolog_lib.h"
#include "../models/chart_data.h"   /* GridInfo */
#include <vector>
#include <string>

/* 接纳类型（即 golden Reception() 的两段判定） */
enum {
	RECP_DOMICILE   = 1,   /* 入庙（rulesT） */
	RECP_EXALTATION = 2    /* 擢升（rulesT2） */
};

struct ReceptionRow {
	int  rank;       /* 输出序（0 起） */
	int  kind;       /* RECP_DOMICILE / RECP_EXALTATION */
	int  a, b;       /* 星对对象号（1..7，a > b，与原版 ihi/jhi 同义） */
	int  received;   /* 被接纳者对象号 */
	int  receiver;   /* 接纳者对象号 */
	bool mutual;     /* 互容（双向接纳） */
	int  aspect;     /* 相位号（0 = 未做相位筛选） */
};

struct ReceptionResult {
	bool requireAspect;                 /* true = 传入了 grid，仅判有相位对 */
	std::vector<ReceptionRow> rows;
};

/* 计算互容/接纳。
 *   natal  : 本命盘输入
 *   gridIn : 相位网格；nullptr → 判定全部 21 对；非 nullptr → 只判 n[j][i]!=0 的对
 *   lons   : 可选的七政黄经 lons[1..7]（nullptr → 内部按 natal 现算）
 * 注：传 gridIn 时输出序按原版相位力量降序；否则按 (i,j) 扫描序。 */
ReceptionResult ComputeReception(const ChartInput& natal,
	const GridInfo* gridIn = nullptr, const double* lons = nullptr);

/* 接纳类型 → 稳定标识串（"domicile" / "exaltation"） */
const char* ReceptionKindName(int kind);

#endif // RECEPTION_H
