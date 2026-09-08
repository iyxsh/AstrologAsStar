#ifndef PLANETARY_HOURS_H
#define PLANETARY_HOURS_H

/* P3-A 行星时段（对齐 golden ChartPlanetaryHours，2026-09-08）。
 *
 * 算法严格移植自 golden/src/astrolog.cpp:38812 ChartPlanetaryHours：
 *   - 日出/日落由 swe_rise_trans 求（今日/昨日/明日），再按盘时区 zon 校正为本地时；
 *   - 24 行星时 = 12 昼时(日出→日落) + 12 夜时(日落→次日日出)，各均分；
 *   - 行星主宰按 PHs[7][24] 表（Gregorian 日出起算序），weekday 索引
 *     k = DayOfWeek(m,d,y); if(k==0) k=7; k--  → 0=周一..6=周日；
 *     PHs 值 p → 行星 object(p+1)：0=Sun 1=Moon 2=Mercury 3=Venus
 *     4=Mars 5=Jupiter 6=Saturn。该映射经校验复现标准 Chaldean 周期
 *     （周日首时=Sun、周一=Mon…逐一核对无误）。
 *   - 仅白天出生(k 不变)；日出前出生(k--)取前一日主宰集（原版同款）。
 *   - Chaldean（日落起算）序 PHsC 暂未暴露（CLI 默认 Gregorian 日出序）。
 *
 * 与日月食(A15)同理：原版行星时表为 GDI TextOut 渲染、-os 文本不落盘，故本特性
 * 不依赖原版文本金样，改走 unit_planetary_hours 的「标准占星事实 + 自洽」oracle。
 */

#include "../astrolog_lib.h"
#include <vector>
#include <string>

struct PlanetHour {
	int    index;     /* 0..23（0..11 昼，12..23 夜） */
	int    ruler;     /* 行星索引 0..6（0=Sun..6=Sat，见 PlanetHourAbbr） */
	bool   isDay;     /* true=昼时 false=夜时 */
	double startJD;   /* 本地民用 JD（已时区校正） */
	double endJD;
};

struct PlanetaryHoursResult {
	int    weekday;       /* 0=周一..6=周日 */
	double riseTime;      /* 本地民用 JD：今日日出 */
	double setTime;       /* 今日日落 */
	double ySetTime;      /* 昨日日落 */
	double nRiseTime;     /* 次日日出 */
	bool   daytime;       /* 出生时刻是否在日出~日落之间 */
	bool   isMorning;     /* 出生在日出之前 */
	int    currentHour;   /* 出生时刻所在行星时序号 0..23（-1 表示未落入任何时） */
	int    currentRuler;  /* 当前时主宰行星 0..6（-1 未定） */
	std::vector<PlanetHour> hours;  /* 24 项 */
};

/* 行星索引 → 稳定缩写（机器文本与 JSON 共用）：Sun/Moon/Mer/Ven/Mar/Jup/Sat */
const char* PlanetHourAbbr(int ruler);

/* 计算给定盘（日期/时刻/地点/时区/经纬度）的行星时段。 */
PlanetaryHoursResult ComputePlanetaryHours(const ChartInput& chart);

/* 机器文本 @0601（供 astrolog32-cli --phours 与回归对拍）。 */
std::wstring GetPlanetaryHoursMachineText(const ChartInput& chart);
std::string  GetPlanetaryHoursJSON(const ChartInput& chart);

#endif // PLANETARY_HOURS_H
