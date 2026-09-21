// P2 次级盘型第三片 —— Gauquelin 36 扇区表（对齐 golden astrolog.cpp:40655
// `ChartSector` + :21039 `CastSectors`，2026-09-21）。
//
// ── 算法（★ 非「零新算法」，与 -S/-Z 不同）────────────────────────────────
// 原版两条路径，靠 us.fSectorApprox（-l0）切换：
//   · 形式路径（-l）：把「36 小时窗口」按 division = us.nDivision*4（默认 48*4=192）
//     分段，每段调一次 CastChart() 全盘重算，用 EclToHorizon 求各对象的地平高度
//     符号翻转（升/落），插值出发生时刻；再用「图表时刻夹在最近一次升与落之间」
//     的比例换算成 0..360 的**扇区黄经**，覆写 cp0.longitude[]。
//   · 近似路径（-l0）：只把房制切到 Placidus 并翻转一次 CastChart()，扇区直接用
//     行星黄经映射（不覆写 longitude）。
//
// ── 与 golden 逐项对齐的怪癖（勿"修正"，全部经原版 -l/-l0 实测复核）────────
// 1. ★ **只算 ignore1[] 除 `FThing` 的行，但遍历到 cObj(=117)**（含 75 个恒星槽）：
//    默认 ignore1[] 表（core/planet.cpp:27，与原版逐字节一致）恰好放行 16 颗恒星
//    （45/46/47/52/57/67/74/79/81/82/91/93/99/104/114/117），故默认 **27 行**。
// 2. ★ **`lon/lat` 直接用 `ciMain.lon/lat`（DegMin 编码）当十进制度**——原版此处
//    **没有** `DegMin2DecDeg`（与 ChartHorizon 不一致！）⇒ 北京盘纬度按 39.54°
//    而非 39.9° 参与变换。**忠实复刻**（勿修正），否则全部扇区号偏移。
// 3. ★ **`Veloc.` 列读扫描后的 `cp0.vel_longitude[]`**（= T+18h 盘），而
//    Sign/House/Latit 读**扫描前**的快照 `cp`（= T 盘）。两列不同源是原版设计。
// 4. ★ 对象名 `%c%c%c%c` 遇**嵌入 NUL 即截断**：tObjShortName[115..117]="4","7","10"
//    ⇒ 117 号打印为 `10`（其后的 ": " 落在 NUL 之后被吞）。行首因此无冒号。
// 5. 汇总行资源串无分隔符：`...= 38.89Planets in plus zones: ...`（首个无 `%`）。
// 6. 形式路径对**找不到升落夹逼**的对象置 `ignore[i]=TRUE`（原地隐藏），
//    退出时按 ignoreT[] 快照还原。
//
// ── 与 -S/-Z 的架构差异（重要）────────────────────────────────────────────
// 本模块**不是纯函数**：它驱动引擎（192× CastChart）并临时改写全局 cp0 / ignore1[] /
// ciCore / us.*，退出时全部还原（等价原版末尾 `CastChart(TRUE)`）。
// 纯函数部分抽出为 ComputeSectorRows()（可注入数组，供 oracle 单测）。
#ifndef SECTOR_H
#define SECTOR_H

#include "../astrolog_lib.h"  /* ASTROLOG32_API（与 horizon.h 一致） */

#include <string>
#include <vector>

/* 扇区数恒 36（原版 #define cSector 36）。 */
#define SECTOR_COUNT 36

/* 一行：一个可见对象在扇区表中的全部字段。 */
struct SectorRow
{
	int    obj;      /* 对象号 */
	int    sec;      /* 1..36 */
	bool   plus;     /* pluszone[sec] */
	int    house;    /* cp.house_no[obj]（T 快照） */
	double lon;      /* cp.longitude[obj]（T 快照，度） */
	double lat;      /* cp.latitude[obj]（T 快照，度） */
	bool   retro;    /* cp.vel_longitude[obj] < 0 */
	double vel;      /* cp0.vel_longitude[obj]（扫描后 = T+18h，度） */
	bool   hasVel;   /* FObject(obj) || obj==oNoNode || obj==oLil ⇒ 打印速度，否则 '_' 填充 */
	int    div18;    /* (sec-1)/2 + 1 */
	int    div12;    /* (sec-1)/3 + 1 */
};

/* 整表结果（含两条汇总统计 + 36 格计数）。 */
struct SectorResult
{
	std::vector<SectorRow> rows;
	int plusZones;      /* cpls：pluszone[1..36] 之和（默认 14） */
	int sectorCount;    /* = SECTOR_COUNT */
	int planetsInPlus;  /* cq：各行的 pluszone[sec] 之和 */
	int objCount;       /* co：行数 */
	int count[37];      /* c[1..36]：每扇区的对象数 */
	int zonePlus[37];   /* pluszone[1..36]（编译期常量表，原版 astrolog.cpp:1807） */
};

/* 纯函数层：给「扇区黄经 / T 快照 / 速度」注入数组，算出整表。供 oracle 单测。
 *   objs[nObj]        —— 已按 FIgnore/FThing 过滤后的对象号序列
 *   secLon[i]         —— 该对象的扇区黄经（形式=覆写后的 cp0.longitude；近似=原黄经）
 *   lonT/latT         —— cp（T 快照）的 longitude/latitude 数组
 *   houseT            —— cp（T 快照）的 house_no 数组（char[]）
 *   velT              —— cp0（扫描后=T+18h）的 vel_longitude 数组
 *   hasVel[i]         —— 是否打印速度列
 * 返回的 rows 顺序 == objs 顺序。 */
SectorResult ComputeSectorRows(const int* objs, int nObj,
                               const double* secLon,
                               const double* lonT, const double* latT,
                               const char* houseT,
                               const double* velT, const bool* hasVel);

/* 原版 pluszone[] 常量表（下标 1..36）；zonePlus[0] 未用。 */
const int* SectorPlusZoneTable(void);

/* 对象名 → 原版 `%c%c%c%c` 四字符（遇嵌入 NUL 截断；越界按实长填充）。
 * 例：45 → "Zeta"；117 → "10"（tObjShortName[117]="10"，第三字符即 NUL）。 */
void SectorObjName4(int obj, wchar_t out[6], bool& fTruncated);

/* 引擎层（★ 会临时改写全局态，返回前已还原）：approx=false → -l 形式；true → -l0 近似。 */
SectorResult SectorFromEngine(bool approx);

/* 机器文本（@0612 头 + 表 + 汇总）/ JSON。 */
std::wstring GetSectorMachineText(bool approx);
std::string  GetSectorJSON(bool approx);

/* 供单测/复用：原版 EclToHorizon（astrolog.cpp:43155）—— 黄道 →（EclToEqu）赤道
 * → 归算到「相对 MC + 地理经纬」的地平坐标，输出方位角(0..360)与高度(±90)。 */
void SectorEclToHorizon(double* azi, double* alt, double obj, double objalt,
                        double lon, double lat, double mc);

#endif /* SECTOR_H */
