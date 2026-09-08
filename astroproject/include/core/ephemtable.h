#ifndef ASTRO_CORE_EPHEMTABLE_H
#define ASTRO_CORE_EPHEMTABLE_H

/* P0/Ephemeris — 星历表（忠实移植 golden astrolog.cpp:44578 ChartEphemeris）。
 *
 * 算法要点（单一事实源，勿在别处复制）：
 *   - 范围：`us.nEphemYears` 为 0 → 单月（ci.mon）；>=1 → 从 ci.yea 起连续
 *     n 年，每年 1..12 月（golden `-E` 单月 / `-Ey` 1 年 / `-EY<n>` n 年）。
 *   - 逐日 `SetCI(&ciCore, mon, i, yea, ciMain.tim, dst, zon, lon, lat, loc)`
 *     后 CastChart，即**每天同一钟点**（取本命 tim/dst/zon）。
 *   - 输出列：日期 `MM/DD/YY` + 每星体 `%2d%s%02d`（度、2 字符星座缩写、分），
 *     后随逆行标记：vel>=0 为空格、vel<0 为 '.'（golden PrintCh 三分支）。
 *
 * 星体集合：golden 主链 `ComputeWithSwissEphemeris`(ephemeris.cpp:75) 跳过
 * `(ignore1[i] && i > oMoo)` 与 `FBetween(i, oFor, cuspHi)`，故默认实际列 =
 * Sun..Pluto(1..10) + NoNode(16) 共 11 列；Chiron/四小行星/南交/莉莉丝被
 * ignore1 屏蔽，Fortune~12 宫头被区间屏蔽。原版输出尾部的恒星列（Zeta/Alcy…
 * 共 75 个）在金样环境中因未加载 sefstars.txt 恒为 ` 0Ar00`（环境相关、非算法），
 * **不纳入本模块移植范围**，故不产出也不比对。
 *
 * 与法达/生物节律不同：原版 `-E` 开关**可达**，故星历走 **真·原版金样**
 * （gen_orig_calendar_goldens.py 跑原版 exe 落盘），而非自产审批基线。
 */

#include "../astrolog_lib.h"
#include <vector>
#include <string>

struct EphemEntry {
	int    obj;       /* 星体索引（planet.h 枚举） */
	double lon;       /* 黄经 [0,360) */
	int    sign;      /* 1..12 */
	int    deg;       /* 星座内度数 0..29 */
	int    minute;    /* 星座内分 0..59 */
	bool   retro;     /* 逆行（vel_longitude < 0） */
	EphemEntry() : obj(0), lon(0.0), sign(1), deg(0), minute(0), retro(false) {}
};

struct EphemRow {
	int yea, mon, day;
	std::vector<EphemEntry> entries;
	EphemRow() : yea(0), mon(0), day(0) {}
};

struct EphemerisTable {
	int yea1, mon1, yea2, mon2;     /* 范围（含端点） */
	std::vector<int>       objs;    /* 列顺序：Sun..Pluto + NoNode */
	std::vector<EphemRow>  rows;    /* 每月 1..daysiz 行 */
	EphemerisTable() : yea1(0), mon1(0), yea2(0), mon2(0) {}
};

/* L2 计算体：years=0 → 单月；years>=1 → 从本命年起连续 years 年。 */
EphemerisTable ComputeEphemeris(const ChartInput& ci, int years);

/* 文本渲染（对齐 golden ChartEphemeris 布局，供 --ephemeris 与金样对拍）。 */
std::wstring GetEphemerisText(const ChartInput& ci, int years);
std::string  GetEphemerisJSON(const ChartInput& ci, int years);

/* 2 字符星座缩写：Ar Ta Ge Cn Le Vi Li Sc Sg Cp Aq Pi（golden tSignAbbrev）。 */
const char* EphemSignAbbr(int sign);

#endif /* ASTRO_CORE_EPHEMTABLE_H */
