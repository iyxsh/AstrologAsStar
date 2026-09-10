#ifndef DAYBIRTH_H
#define DAYBIRTH_H

/* 昼夜判定（sect）共享实现 — L2 纯函数，供时间主星族复用（2026-09-10 从
 * firdaria.cpp 收敛而来）。
 *
 * 背景：法达(P3-D)、十年主星(P3-C)等时间主星族算法都按「昼生/夜生」取不同的
 * 行星序列，昼夜判定是它们的共同前置。此前该逻辑以 static 形式内联在
 * firdaria.cpp 内，P3-C 若照抄即产生第二份副本（违反 L1/L2 单一事实源原则，
 * 且 AppendFmt 已因同类重复引发过 CI 构建事故）。故提为本模块。
 *
 * 判定口径（严格复刻 golden chart.cpp，勿改）：
 *   以出生当日该地点的太阳出/没时刻为界——
 *     tjd = 出生日 0h 的 UT 儒略日 − lonEast/360（即**本地午夜对应的 UT**）
 *     swe_rise_trans(tjd, SE_SUN, ...) 分别求日出/日落（UT）
 *     trise/tset 各减 zon/24 校正回**本地时**（zon 西正：北京 −8 → 加 8h）
 *   出生本地时 ∈ [日出, 日落) 判为昼生。
 *   注：swe_revjul 的 greg 参数沿用原版 `jd >= 2299171.0` 判据，勿"修正"。
 */

#include "../astrolog_lib.h"

namespace astro {

/* Julian/Gregorian 切换点：1582-10-15（最后一日 Julian 为 1582-10-04）。
 * 与 golden newChart.h SWITCH_YEAR/MONTH/DAY 一致。 */
bool IsGregorianDate(int y, int m, int d);

/* 昼生返回 true（本地时落在当日日出—日落之间）。 */
bool IsDayBirth(const ChartInput& c);

} /* namespace astro */

#endif // DAYBIRTH_H
