// P2 次级盘型第五片 —— 行星影响力（golden -j / -j0，@0614）。
// 算法 / 怪癖 / 范围裁剪的**单一事实源**在 include/core/influence.h；本文件只放实现。
//
// 对齐 golden astrolog.cpp:48335 `ChartInfluence()`（Part A/B/C）+
// :47415 `SortRank` / :47449 `SortRank2` + :47484 `PlanetPPower()`。
#include "../../include/core/influence.h"
#include "../../include/core/planet.h"       /* ignore1/2/3 / tObjName / rAspInf /
                                              * PlanetPPower / oEar / oLil / cObj */
#include "../../include/core/chart.h"        /* ppower1 */
#include "../../include/core/aspects.h"      /* FCreateGrid / grid / FAcceptAspect / a* */
#include "../../include/core/synastry.h"     /* rcDual / rcTransit / rcProgress / rcProgTran */
#include "../../include/core/options.h"      /* wi */
#include "../../include/models/chart_data.h" /* CP */
#include "../../include/models/settings.h"   /* US / IS */
#include "../../include/data/signs.h"        /* NUMBER_OF_SIGNS */
#include "../../include/utils/utils.h"       /* MinDistance / Z2Sign / FThing / FCusp /
                                              * GetOrb / cLastMoving / NUMBER_OF_SIGNS */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>
#include <string>

/* ── 引擎全局态（同 core/sector.cpp / orbit.cpp / horizon.cpp 的取用方式）──── */
extern CP  cp0;
extern US  us;
extern IS  is;
extern WI  wi;
extern byte ignore1[];       /* 原版 ignore[]（core/planet.cpp:27） */
extern byte ignore2[];
extern byte ignore3[];
extern char rules[];         /* planet.cpp 守护星表（1 基星座 → 1 基对象号） */
extern double rHouseInf[];   /* planet.cpp 宫位本征力量表（NUMBER_OF_SIGNS+3 项） */
extern double rAspAngle[];   /* aspects.cpp 相位角度表（index = aspects_t） */
extern bool isSolarReturn;   /* astrolog.cpp:3472 */
extern bool isLunarReturn;   /* astrolog.cpp:3473 */
/* ★ planet.h:89 `#define cuspHi (cuspLo+cSign-1)` 依赖本全局 —— FCusp 宏展开需要它。
 *   cSign 是**运行时 int 变量**（astrolog.cpp:457 `int cSign = 12;`），不是宏，
 *   故各 .cpp 按需 `extern int cSign;`（同 houses.cpp / aspects.cpp / planet.cpp）。 */
extern int cSign;

/* ── golden FProper2 / FProper2I（astrolog.cpp:3705 / :46617）─────────────
 * 只用于 SortRank / SortRank2 的「参与排名」判定。单盘（us.nRel == rcNone）
 * 时退化为 `!ignore1[i] && i != us.objCenter`。 */
#define INFL_FPROPER2(i)                                                        \
	(!(us.nRel == rcProgress ? ignore3[i]                                          \
		 : (((us.nRel == rcTransit) || isSolarReturn || isLunarReturn             \
			 || us.nRel == rcProgTran)                                            \
				? ignore2[i] : ignore1[i]))                                        \
	 && (i) != us.objCenter)

#define INFL_FPROPER2I(i)                                                       \
	(!(us.nRel == rcProgress ? ignore3[i]                                          \
		 : (((us.nRel == rcTransit) || isSolarReturn || isLunarReturn)            \
				? ignore2[i] : ignore1[i])))

/* ── golden SortRank（astrolog.cpp:47415）：忠实照抄 ───────────────────────
 * ★ 副作用：`value[0] = -1000.0`（**改写调用方数组**）——golden 亦如此，勿"修正"。
 *   相等值取**首个**（内层 `value[j] > value[k]` 为严格大于，`k` 保留最早的最大者）。
 *   `rank[]` 中被跳过的槽位保持 -1。 */
static void SortRank(double* value, int* rank, int size)
{
	int h, i, j, k;

	value[0] = -1000.0;
	for (i = 1; i <= size; i++)
		rank[i] = -1;
	for (h = 1, i = 0; h <= size; h++)
	{
		if (size != NUMBER_OF_SIGNS && (!INFL_FPROPER2(h)))
			continue;
		i++;
		k = 0;
		for (j = 1; j <= size; j++)
		{
			if (size != NUMBER_OF_SIGNS && (!INFL_FPROPER2(j)))
				continue;
			if (value[j] > value[k] && rank[j] < 0)
				k = j;
		}
		rank[k] = i;
	}
}

/* ── golden SortRank2（astrolog.cpp:47449）：中心体非 Earth 时先与 [0] 换位 ── */
static void SortRank2(double* value, int* rank, int size)
{
	int h, i, j, k;
	double tempval;

	tempval = value[us.objCenter];
	value[us.objCenter] = value[0];
	value[0] = -1000.0;
	for (i = 1; i <= size; i++)
		rank[i] = -1;
	for (h = 1, i = 0; h <= size; h++)
	{
		if (size != NUMBER_OF_SIGNS && (!INFL_FPROPER2I(h)))
			continue;
		i++;
		k = 0;
		for (j = 1; j <= size; j++)
		{
			if (size != NUMBER_OF_SIGNS && (!INFL_FPROPER2I(j)))
				continue;
			if (value[j] > value[k] && rank[j] < 0)
				k = j;
		}
		rank[k] = i;
	}
	rank[0] = rank[us.objCenter];
	value[0] = value[us.objCenter];
	value[us.objCenter] = tempval;
}

/* ── 对象号 → 截断 11 字符名（等价原版 `%11.11s` 的**截断**部分）──────────
 * 不补空格：机读块用 tab 分隔，对拍器两侧 strip 后比较，避免尾随空白歧义。 */
static void ObjName11(int obj, wchar_t out[12])
{
	const char* nm = (obj >= 0 && obj < NUMBER_OBJECTS) ? tObjName[obj] : "";
	int n = 0;
	while (nm[n] && n < 11)
	{
		out[n] = (wchar_t)(unsigned char)nm[n];
		n++;
	}
	out[n] = 0;
}

/* ── 机器文本 @0614（供 astrolog32-cli --influence / --influence-planets 与金样对拍）── */
ASTROLOG32_API std::wstring GetInfluenceMachineText(bool signTables)
{
	/* ★★ 数组尺寸 = `cObj + 1`（**不是** golden 的 `cLastMoving + 1`）：
	 * golden `ChartInfluence` 把 `power/power1/power2/power3/Harmon/Tension/
	 * AspectSum/Conjunct` 全部按 `cLastMoving + 1`(43) 分配，但 Part C 的
	 * `for (i = 0; i <= cObj; i++)` 与 `for (j = 0; j <= cObj; j++)` 索引到 117
	 * ⇒ **越界读写**。而 `ignore[]` 表在 43..117 段确有 16 个 0（实测
	 * `open>42=16`，`-YR` 表原样）⇒ 越界是**实际发生**的，不是理论问题。
	 * 后果（bj 盘 golden `-j` 输出实测）：`Moon/（Mercury/ Venus/）Neptune/
	 * Midheaven` 等行被"归零"覆写，出现 `aspsum(0.0) < conj(17.9)` 这种
	 * 数学上不可能的组合 —— 即 golden Part C 自身被 UB 污染。
	 * 本实现按 `cObj + 1` 分配 ⇒ 循环全程在界内、结果确定可复现；
	 * 详见 include/core/influence.h「范围裁剪 (e)」。 */
	double power[cObj + 1], power1[cObj + 1], power2[cObj + 1];
	double power3[cObj + 1], Harmon[cObj + 1], Tension[cObj + 1];
	double AspectSum[cObj + 1], Conjunct[cObj + 1];
	double total, total1, total2, total3, total4, total5, valt, m, ll, lll, ip, jp;
	int rank[cObj + 1], rank1[cObj + 1], rank2[cObj + 1];
	int rank3[cObj + 1], i, j, k, l, jo, kk, ssmart;
	byte saveflag;
	wchar_t nm[12];
	wchar_t wb[512];

	/* 未初始化槽位显式清零：`power[i]` 等只对 `!ignore[i]` 累加，越界段
	 * （43..117）本实现不再越界，但仍可能被读取（合计循环）⇒ 先整体清零。 */
	for (i = 0; i <= cObj; i++)
		power[i] = power1[i] = power2[i] = power3[i] = 0.0;
	for (i = 0; i <= cObj; i++)
		Harmon[i] = Tension[i] = AspectSum[i] = Conjunct[i] = 0.0;
	for (i = 0; i <= cObj; i++)
		rank[i] = rank1[i] = rank2[i] = rank3[i] = 0;

	std::wstring w;
	w += L"@0614\n";
	w += L"# influence (golden -j / -j0)\n";

	/* 关系盘 DualInfluence 段（golden L48776-48868）未移植（无真金样覆盖）：
	 * 显式发 unsupported 标记 + 零数据行，**不静默给错数**（见 influence.h 裁剪 a）。 */
	if (us.nRel == rcDual || us.nRel == rcTransit || us.nRel == rcProgress
		|| us.nRel == rcProgTran || isSolarReturn || isLunarReturn)
	{
		w += L"# unsupported: relationship chart (golden DualInfluence not ported)\n";
		swprintf(wb, sizeof(wb) / sizeof(wb[0]), L"# sign_tables=%d rows=0\n",
			signTables ? 1 : 0);
		w += wb;
		return w;
	}

	saveflag = us.fParallel;
	us.fParallel = 0;

	for (i = 0; i <= cLastMoving; i++)
		power2[i] = power3[i] = 0.0;
	total = total1 = total2 = total3 = 0.0;

	/* ★ golden 只调 PlanetPPower()（computeInfluence 被注释，L48359/48360）。 */
	PlanetPPower(wi.chs);

	for (i = 0; i <= cLastMoving; i++)
	{
		power1[i] = ppower1[i];
		/* golden 此处同时写全局 ppowerTotal[i]；本仓无该全局（仅解释器消费，
		 * 单次 CLI 调用无后续读者）⇒ 不写（见 influence.h 裁剪 c）。 */
	}

	/* ── Part A 第二段：相位力量（power2）───────────────────────────────── */
	if (!FCreateGrid(FALSE))
	{
		us.fParallel = saveflag;   /* golden 此路径会泄漏 fParallel，本实现还原 */
		return w;                  /* 忠实：FCreateGrid 失败即不输出数据（见裁剪 d） */
	}
	for (j = 0; j <= cLastMoving; j++)
	{
		if (!ignore1[j] && j != us.objCenter)
		{
			for (i = 0; i <= cLastMoving; i++)
			{
				if (!ignore1[i] && i != j && i != us.objCenter)
				{
					k = grid->n[Min(i, j)][Max(i, j)];
					if (FCusp(i) && FCusp(j))
						continue;
					if (k)
					{
						l = grid->v[Min(i, j)][Max(i, j)];
						power2[j] +=
							rAspInf[k] * sqrt(power1[i] * power1[j]) *
							0.5 * (1.0 - fabs((double)l) / 60.0 / GetOrb(i, j, k));

						/* Even in case of SmartCusps, give additional power to opposite
						 * cusp. But cp0.longitude has influence only from one cusp!!! */
						if (us.fSmartAspects && FCusp(j))
						{
							us.fSmartAspects = false;
							if (j >= oAsc && j < oDes)
								jo = j + 6;
							else
								jo = j - 6;

							lll = MinDistance(cp0.longitude[i], cp0.longitude[jo]);
							for (kk = cAspect; kk >= 1; kk--)
							{
								if (!FAcceptAspect(i, kk, jo))
									continue;
								m = lll - rAspAngle[kk];
								if (fabs(m) < GetOrb(i, jo, kk))
								{
									power2[jo] +=
										rAspInf[kk] * sqrt(power1[i] * power1[jo]) *
										0.5 * (1.0 - fabs((double)l) / 60.0 / GetOrb(i, jo, kk));
								}
							}
							us.fSmartAspects = true;
						}
					}
				}
			}
		}
	}

	/* ── Part A 第三段：平行/反平行力量（power3）────────────────────────── */
	us.fParallel = 1;
	if (!FCreateGrid(FALSE))
	{
		us.fParallel = saveflag;
		return w;
	}
	for (j = 0; j <= oCore; j++)
	{
		if (!ignore1[j] && FThing(j) && j != us.objCenter)
		{
			for (i = 0; i <= oCore; i++)
			{
				if (!ignore1[i] && FThing(i) && i != j && i != us.objCenter)
				{
					k = grid->n[Min(i, j)][Max(i, j)];
					if (k)
					{
						l = grid->v[Min(i, j)][Max(i, j)];
						power3[j] +=
							rAspInf[k] * sqrt(power1[i] * power1[j]) *
							0.05 * (1.0 - fabs((double)l) / 60.0 / GetOrb(i, j, k));
					}
				}
			}
		}
	}
	us.fParallel = saveflag;

	/* ── 合计 ───────────────────────────────────────────────────────────── */
	for (i = 0; i <= cLastMoving; i++)
	{
		power[i] = power1[i] + power2[i] + power3[i];
		if (!ignore1[i])
		{
			total1 += power1[i];
			total2 += power2[i];
			total3 += power3[i];
		}
	}
	total = total1 + total2 + total3;

	if (us.objCenter)
	{
		SortRank2(power1, rank1, cLastMoving);
		SortRank2(power2, rank2, cLastMoving);
		SortRank2(power3, rank3, cLastMoving);
		SortRank2(power, rank, cLastMoving);
	}
	else
	{
		SortRank(power1, rank1, cLastMoving);
		SortRank(power2, rank2, cLastMoving);
		SortRank(power3, rank3, cLastMoving);
		SortRank(power, rank, cLastMoving);
	}

	/* ── Part A 输出：P 行 + PT 合计行 ──────────────────────────────────── */
	{
		int rows = 0;
		for (i = 0; i <= cLastMoving; i++)
			if (!ignore1[i] && i != us.objCenter)
				rows++;
		swprintf(wb, sizeof(wb) / sizeof(wb[0]), L"# sign_tables=%d rows=%d\n",
			signTables ? 1 : 0, rows);
		w += wb;
	}
	w += L"# obj\tname\tpow1\trk1\tpow2\trk2\tpow3\trk3\tpow\trk\tpct\n";

	for (i = 0; i <= cLastMoving; i++)
	{
		if (!ignore1[i] && i != us.objCenter)
		{
			ObjName11(i, nm);
			swprintf(wb, sizeof(wb) / sizeof(wb[0]),
				L"P\t%d\t%ls\t%.9f\t%d\t%.9f\t%d\t%.9f\t%d\t%.9f\t%d\t%.9f\n",
				i, nm, power1[i], rank1[i], power2[i], rank2[i], power3[i], rank3[i],
				power[i], rank[i], total != 0.0 ? power[i] / total * 100.0 : 0.0);
			w += wb;
		}
	}
	swprintf(wb, sizeof(wb) / sizeof(wb[0]), L"PT\t%.9f\t%.9f\t%.9f\t%.9f\n",
		total1, total2, total3, total);
	w += wb;

	/* ★ `-j0`（signTables=false）在此返回：golden L48523 `if (!us.fInfluenceSign) return;` */
	if (!signTables)
		return w;

	/* ── Part B：星座力量（power1 复用为 12 星座力量）───────────────────── */
	for (i = 1; i <= NUMBER_OF_SIGNS; i++)
		power1[i] = power[(int)rules[i]];

	for (i = 1; i <= cLastMoving; i++)
	{
		if (!ignore1[i])
		{
			if (FThing(i))
				power1[Z2Sign(cp0.longitude[i])] += power[i];
			else
				power1[Z2Sign(cp0.longitude[i])] += power[i] / 3.0;
		}
	}

	total1 = 0.0;
	for (i = 1; i <= NUMBER_OF_SIGNS; i++)
		total1 += power1[i];
	for (i = 1; i <= NUMBER_OF_SIGNS; i++)
		power1[i] *= total / total1;
	total1 = total;

	SortRank(power1, rank1, NUMBER_OF_SIGNS);

	w += L"# sign\tpow\trk\tpct\n";
	for (i = 1; i <= NUMBER_OF_SIGNS; i++)
	{
		swprintf(wb, sizeof(wb) / sizeof(wb[0]), L"S\t%d\t%.9f\t%d\t%.9f\n",
			i, power1[i], rank1[i], total1 != 0.0 ? power1[i] / total1 * 100.0 : 0.0);
		w += wb;
	}
	swprintf(wb, sizeof(wb) / sizeof(wb[0]), L"ST\t%.9f\n", total1);
	w += wb;

	/* ── Part B 续：宫位力量（power1 复用为 12 宫位力量）────────────────── */
	for (i = 1; i <= NUMBER_OF_SIGNS; i++)
	{
		power1[i] = rHouseInf[i];
		power1[i] += power[cuspLo + i - 1];
		power1[i] += power[(int)rules[i]] / 2.0;
		power1[i] += power[(int)rules[Z2Sign(cp0.cusp_pos[i])]] / 2.0;
	}

	for (i = 1; i <= cLastMoving; i++)
		if (!ignore1[i] && !FCusp(i))
			power1[cp0.house_no[i]] += power[i];

	total1 = 0.0;
	for (i = 1; i <= NUMBER_OF_SIGNS; i++)
		total1 += power1[i];
	for (i = 1; i <= NUMBER_OF_SIGNS; i++)
		power1[i] *= total / total1;
	total1 = total;

	SortRank(power1, rank1, NUMBER_OF_SIGNS);

	w += L"# house\tpow\trk\tpct\n";
	for (i = 1; i <= NUMBER_OF_SIGNS; i++)
	{
		swprintf(wb, sizeof(wb) / sizeof(wb[0]), L"H\t%d\t%.9f\t%d\t%.9f\n",
			i, power1[i], rank1[i], total1 != 0.0 ? power1[i] / total1 * 100.0 : 0.0);
		w += wb;
	}
	swprintf(wb, sizeof(wb) / sizeof(wb[0]), L"HT\t%.9f\n", total1);
	w += wb;

	/* ── Part C：和谐/紧张/合相表 ───────────────────────────────────────── */
#ifdef INFL_DEBUG
	/* 诊断开关（构建时 -DINFL_DEBUG）：报告 ignore 在 cLastMoving 两侧的开启数。
	 * 实测默认盘 `open<=42=14 open>42=16` ⇒ golden Part C 的 `i<=cObj` 循环
	 * 确实会越界（见函数头注释）。 */
	{
		int z1 = 0, z2 = 0;
		for (i = 0; i <= cObj; i++)
			if (!ignore1[i]) { if (i > cLastMoving) z1++; else z2++; }
		swprintf(wb, sizeof(wb) / sizeof(wb[0]),
			L"# dbg open<=42=%d open>42=%d nStar=%d objCenter=%d cObj=%d\n",
			z2, z1, (int)us.nStar, us.objCenter, cObj);
		w += wb;
	}
#endif
	ssmart = us.fSmartAspects;
	for (i = 0; i <= cObj; i++)
	{
		if (!ignore1[i] && i != us.objCenter)
		{
			Tension[i] = Harmon[i] = power3[i] = AspectSum[i] = Conjunct[i] = 0.0;
			for (j = 0; j <= cObj; j++)
			{
				if (!ignore1[j] && i != j && j != us.objCenter)
				{
					if (FCusp(i) && FCusp(j))
						continue;
					if (FCusp(i))
						us.fSmartAspects = false;
					ll = MinDistance(cp0.longitude[i], cp0.longitude[j]);
					for (k = 1; k <= cAspect; k++)
					{
						m = fabs(ll - rAspAngle[k]);
						if (m < GetOrb(i, j, k) && FAcceptAspect(i, k, j))
						{
							valt = sqrt(ppower1[i] * ppower1[j]) * rAspInf[k] *
								(1.0 - m / GetOrb(i, j, k));
							if (k == aOpp || k == aSqu || k == aSSq || k == aSes)
								Tension[i] -= valt;
							if (k == aTri || k == aSex || k == aSSx || k == aInc)
								Harmon[i] += valt;
							if (k == aCon)
								Conjunct[i] += valt;
							AspectSum[i] += valt;
						}
					}
					us.fSmartAspects = ssmart;
				}
			}
			power3[i] = Tension[i] + Harmon[i];
		}
	}
	total4 = total1 = total2 = total3 = total5 = 0.0;
	for (i = 0; i <= cObj; i++)
	{
		if (!ignore1[i] && i != us.objCenter)
		{
			total1 += Harmon[i];
			total2 += Tension[i];
			total3 += power3[i];
			total4 += AspectSum[i];
			total5 += Conjunct[i];
		}
	}

	if (us.objCenter)
	{
		SortRank2(power3, rank1, cLastMoving);
		SortRank2(Conjunct, rank2, cLastMoving);
		SortRank2(AspectSum, rank, cLastMoving);
	}
	else
	{
		SortRank(power3, rank1, cLastMoving);
		SortRank(Conjunct, rank2, cLastMoving);
		SortRank(AspectSum, rank, cLastMoving);
	}

	w += L"# obj\tname\tharm\ttens\tsum\trk1\tconj\trk2\taspsum\trk\n";
	for (i = 0; i <= cLastMoving; i++)
	{
		if (!ignore1[i] && i != us.objCenter)
		{
			ObjName11(i, nm);
			swprintf(wb, sizeof(wb) / sizeof(wb[0]),
				L"C\t%d\t%ls\t%.9f\t%.9f\t%.9f\t%d\t%.9f\t%d\t%.9f\t%d\n",
				i, nm, Harmon[i], Tension[i], power3[i], rank1[i],
				Conjunct[i], rank2[i], AspectSum[i], rank[i]);
			w += wb;
		}
	}
	swprintf(wb, sizeof(wb) / sizeof(wb[0]), L"CT\t%.9f\t%.9f\t%.9f\t%.9f\t%.9f\n",
		total1, total2, total3, total5, total4);
	w += wb;

	return w;
}
