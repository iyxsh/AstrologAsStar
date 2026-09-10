#ifndef DECENNIAL_H
#define DECENNIAL_H

/* P3-C 十年主星 Decennial（对齐 golden newChart.h:22608 class Decennial
 * + astrolog.cpp:39750 ChartDecennials，2026-09-10）。
 *
 * ── 算法（严格移植自原版，勿"修正"）────────────────────────────────
 * 1) 七政年限（年 × 30 天/年，原版以「天」为单位累加）：
 *      Sun 19、Moon 25、Mercury 20、Venus 8、Mars 15、Jupiter 12、Saturn 30
 *    （合计 129；30 天/月 是原版 daysO/days 的口径，非 365.25）
 * 2) 行星序列 objorder[7]（决定主周期先后）：
 *    - Chaldean 序：昼生 Sun→Ven→Mer→Moo→Sat→Jup→Mar (1,4,3,2,7,6,5)
 *                   夜生 Moo→Sat→Jup→Mar→Sun→Ven→Mer (2,7,6,5,1,4,3)
 *    - 黄道序（planetOrder=1）：按本命七政黄经升序排列，起点为
 *      startWith（0=自动：昼生日、夜生月），其后再按 daysO 重排 days[]
 * 3) 主周期 7 段：每段固定推进 **3870 天**（=129 年 ×30 天/年 ≈ 10.6 年，
 *    即 "Decennial/十年" 之名的由来）。每段起始日为本条记录的日期。
 * 4) 每段含 **6 个子周期**：子周期长度取 days[0..5]（依次累加，用
 *    swe_julday/swe_revjul 推进，1582-10-15 前后自动切 Julian/Gregorian）；
 *    子周期行星 = objorder[(i+j+1) mod 7]（i=主序号, j=0..5）。
 *    → 总条数 = 7 × (1 主 + 6 子) = **49**。
 * 5) 原版 Decennial 类里 `daysperyear`(360/365.25, options.zregyptian) 与
 *    局部 planper[]（含 options.zr27cap 的 27/30 开关）在 calc() 中**未被使用**
 *    （死变量，源自 ZodRelL1 复制演化），本实现不移植。
 *
 * ── 与 P3-G 的关系（侦察结论，2026-09-10）──────────────────────────
 * 原版 newChart.h 中 class ZodRelL1(:22374) 与 class Decennial(:22608) 是同源
 * 复制演化体（同含 zrs zrsA[120] / sign1=options.ZodRelsign / period1=
 * options.ZodRelperiod / printZodRel()）。二者共用「周期族」结构，但
 * Decennial 的主周期恒为 3870 天、只有 2 层（L1/L2），而 ZodRelL1 走多层级
 * Valens 释放 → **P3-C 可独立交付**，P3-G 另切。
 *
 * ── 验收方式 ──────────────────────────────────────────────────────
 * 原版该表仅由菜单命令 cmdDece(41314) → wi.nMode=gDecennials(56) 触发，
 * **无任何 CLI 开关可达**（已穷举 CLI 开关字母：us.fDecennials 的唯一置位点
 * 在 ProcessState() 的 switch(wi.nMode) 分支，而 wi.nMode=56 只由菜单赋值；
 * 对比日历可达是因为 -K 直接 SwitchF(us.fCalendar)）。故**无原版文本金样**，
 * 走 Feathers 自产审批基线：unit_decennial 的「标准占星事实 + 自洽」oracle。
 *
 * 行星编号沿用 golden 对象号：1=Sun 2=Moon 3=Mercury 4=Venus 5=Mars
 * 6=Jupiter 7=Saturn（勿与 astro::PlanetAbbr 的 0=Sun..6=Sat 混用）。
 */

#include "../astrolog_lib.h"
#include <vector>
#include <string>

/* 行星序列口径 */
enum DecennialOrder {
	DEC_CHALDEAN = 0,   /* 迦勒底序（原版 options.PlanetOrder==0，默认） */
	DEC_ZODIACAL = 1    /* 黄道序（按本命七政黄经升序） */
};

struct DecennialPeriod {
	int planet;      /* golden 对象号 1..7 */
	int level;       /* 1 = 主周期(L1)，2 = 子周期(L2) */
	int y, m, d;     /* 该周期起始日期（本地日历日） */
	int hour, min;   /* 起始时刻（沿用出生时分，原版不推进时分） */
};

struct DecennialResult {
	bool isDay;               /* 昼生 true */
	int  planetOrder;         /* DEC_CHALDEAN / DEC_ZODIACAL */
	int  startWith;           /* 黄道序起点（0=自动：昼 Sun / 夜 Moon） */
	int  order[7];            /* 主周期行星序列（golden 对象号） */
	int  birthYear, birthMon, birthDay;
	std::vector<DecennialPeriod> periods;   /* 49 条：7 主 + 42 子 */
};

/* 计算十年主星。natal = 本命盘（昼夜自判）；planetOrder 见 DecennialOrder；
 * startWith 仅对黄道序生效（0=自动）。 */
DecennialResult ComputeDecennial(const ChartInput& natal,
	int planetOrder = DEC_CHALDEAN, int startWith = 0);

/* golden 对象号 → 缩写（"Sun"/"Moo"/"Mer"/"Ven"/"Mar"/"Jup"/"Sat"） */
const char* DecennialPlanetAbbr(int obj);

#endif // DECENNIAL_H
