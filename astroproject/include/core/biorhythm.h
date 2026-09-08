#ifndef BIORHYTHM_H
#define BIORHYTHM_H

/* P0/Biorhythm — 生物节律（对齐 golden astrolog.cpp:3494 RBiorhythm + :748
 * brPhy/brEmo/brInt + :43420 DisplayBiorhythm 循环）。
 *
 * 算法严格移植自 golden：三套标准周期
 *   - 生理 Physical  = 23 天
 *   - 情绪 Emotional = 28 天
 *   - 智力 Intellectual = 33 天
 * 第 d 天（自出生起的整数存活天数）的读数：
 *   value(cycle) = sin(2π · d / cycle) · 100   （百分比，[-100,100]）
 *
 * 中心日 = round(JD_target − JD_birth)（golden DisplayBiorhythm 先
 * `is.JD = floor(is.JD+0.5)` 取整再 ±nBioday/2 循环，nBioday=BIODAYS=14 →
 * 窗口 ±7 天）。窗口两侧仅依赖整数存活天数，故输出确定、可审批对拍。
 *
 * 与行星时段(P3-A)/小限(P3-B)/法达(P3-D)同理：原版生物节律为 GDI/图形渲染，
 * -os 文本通道不产出该表，且 CLI `-Yb`/`gBiorhythm=14` 开关无法靠原版 exe 取真
 * 金样 → 不走文本金样，改走「标准正弦公式」oracle（unit_biorhythm.cpp）锁定
 * 23/28/33 周期与窗口语义。审批基线由 gen_mode_goldens.py 以 CLI 当前输出落盘。
 */

#include "../astrolog_lib.h"
#include <vector>

struct BiorhythmRow {
	int    dayOffset;     /* 相对中心日的偏移：-window .. +window */
	double physical;      /* 生理读数 % */
	double emotional;     /* 情绪读数 % */
	double intellectual;  /* 智力读数 % */
};

struct BiorhythmResult {
	double                 birthJD;    /* 出生盘 UT 儒略日（astro::JulianUTOf） */
	double                 targetJD;   /* 目标盘 UT 儒略日 */
	long                   centerDay;  /* round(targetJD − birthJD) */
	std::vector<BiorhythmRow> rows;   /* 2·window+1 行 */
};

/* L2 计算体：给定出生盘 + 目标盘，计算生物节律窗口（默认 ±7 天）。 */
BiorhythmResult ComputeBiorhythm(const ChartInput& natal,
								 const ChartInput& target, int window = 7);

/* 机器文本 @0604（供 astrolog32-cli --biorhythm 与回归对拍）。 */
std::wstring GetBiorhythmMachineText(const ChartInput& natal,
									 const ChartInput& target, int window);
std::string  GetBiorhythmJSON(const ChartInput& natal,
							  const ChartInput& target, int window);

#endif // BIORHYTHM_H
