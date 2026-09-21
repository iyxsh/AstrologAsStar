#ifndef ORBIT_H
#define ORBIT_H

/* P2 次级盘型第一片 —— 3D 轨道坐标表（对齐 golden astrolog.cpp:40598 ChartOrbit，
 * 2026-09-21）。
 *
 * ── 原版实现：零几何计算，纯打印 ─────────────────────────────────────
 * golden 的 ChartOrbit() 自身**不含任何坐标计算**。原版注释原文：
 *   "These values were already determined when calculating the cp0.longitude
 *    positions themselves, so this procedure is basically just a loop."
 * 它只把算盘阶段（ComputePlanets / ComputeWithSwissEphemeris；本仓见
 * core/ephemeris.cpp:263 的 SphToRec 填充）已写好的全局 spacex/spacey/spacez
 * 打印出来。⇒ 本模块**零新算法**，全部原语（SphToRec / RecToPol /
 * CoorXform）本仓既有。
 *
 * 列定义（--seconds 关闭档）：
 *     Body    Angle    X axis    Y axis    Z axis    Length
 *     Sun : [101.682] [ -0.206] [  0.996] [  0.000] [  1.017]
 * 即 [中心化黄经 cp0.longitude] [x] [y] [z] [sqrt(x*x+y*y+z*z)]，宽度 %7.3f。
 * 坐标以 us.objCenter 为原点（默认 oEar 0 ⇒ Sun 的 |r| 约 1 AU、Moon 约 0.003 AU）。
 *
 * ★ 表头是 golden 两条资源串拼成的**一行**（resources_en.rc:3172-3173）：
 *     sBodyAngle = "Body%s    Angle%s%s%s%s    "            （注意：无 \n）
 *     sAxis      = "%sX axis%s%s%s    %sY axis%s%s%s    %sZ axis%s%s%s    %sLength\n"
 * --seconds 关闭时 szFormat 为空串，两次 PrintSzW 首尾相接 ⇒ 合起来正好一行。
 * 本实现直接输出合并后的那一行（逐字节等价，且不引入资源表依赖）。
 *
 * ★ 对象名 = tObjShortName[i] 前 4 字符（不足补空格）→ "Sun " / "Moon" / "Merc"
 *   / ... / "NoNo"，与 -S 金样逐字节一致（口径同 core/ephemtable.cpp 的
 *   AppendObjName）。
 *
 * ── 可达性（三步法，2026-09-21 定论）─────────────────────────────────
 * us.fOrbit 的置位点含**顶层 CLI switch**：astrolog.cpp:22011
 *     case 'S': SwitchF(us.fOrbit); break;
 * 无子开关、纯 toggle ⇒ **CLI 可达** ⇒ 可取**真·原版金样**
 * （golden exe `-S -os <file>`，落盘为 UTF-16LE + BOM）。
 * 渲染时机：主渲染链 astrolog.cpp:41654（Midpoint → Horizon → Orbit →
 * Sector → Influence → AstroGraph），块间以 PrintL2() 分隔。
 *
 * ── 行选条件（忠实照抄）──────────────────────────────────────────────
 * 原版：for (i = 0; i <= cLastMoving; i++) if (ignore[i] || !FThing(i)) continue;
 * 本仓 ignore1[] 即原版 ignore[]（默认值逐字节一致，定义见 core/planet.cpp:27）；
 * cLastMoving = 42（utils.h:38）。默认态下恰好选出 11 个对象
 * （Sun..Pluto + NoNode），与金样行数一致；用 -R 打开 Chiron / Lilith /
 * Uranian 时会自然多出行（条件同源，无需特判）。
 *
 * ── 已知怪癖（照搬勿"修正"）──────────────────────────────────────────
 * 1. oFor / oVtx / oEP(19..21) 与 12 宫头(22..33) 因 FThing 为假而**永不出现**，
 *    即便 ignore1 中它们是 0（如 ignore1[oFor] 实为 0）。
 * 2. Uranian(34..42) 满足 FThing，但 ignore1 默认为 1 ⇒ 默认不显示。
 * 3. Earth(oEar=0) 恒被 ignore1[0]=1 排除。
 * 4. 中心体自身坐标恒 0（算盘时被显式清零），若被 ignore 关闭则不出现在表内。
 */

#include "../astrolog_lib.h"
#include <vector>
#include <string>

struct OrbitRow {
	int    obj;   /* 对象号（objects_t 枚举，0=Earth..42=Proserpina） */
	double lon;   /* cp0.longitude[obj]：中心化黄经（度） */
	double x;     /* spacex[obj]：X 轴（AU） */
	double y;     /* spacey[obj]：Y 轴（AU） */
	double z;     /* spacez[obj]：Z 轴（AU） */
	double len;   /* sqrt(x*x + y*y + z*z)（AU） */
};

struct OrbitResult {
	int center;                  /* us.objCenter：坐标原点对象号 */
	std::vector<OrbitRow> rows;  /* 按对象号升序 */
};

/* ── 纯函数核心（可注入数组 ⇒ oracle 单测不必依赖引擎全局态）──────────
 *   objs    : 要输出的对象号表（调用方已按 ignore1 / FThing 过滤）
 *   nObj    : objs 长度
 *   lons    : 黄经表（按对象号索引）
 *   sx/sy/sz: 3D 直角坐标表（同上）
 *   center  : 坐标原点对象号（仅作记录，不参与行值计算）
 * 任一指为 nullptr 或 nObj <= 0 ⇒ 返回空 rows。 */
OrbitResult ComputeOrbit(const int* objs, int nObj,
	const double* lons, const double* sx, const double* sy, const double* sz,
	int center);

/* 对象号 → 4 字符定宽对象名（tObjShortName 前 4 字符，不足补空格）。
 * 独立暴露以便单测与渲染复用（口径同 core/ephemtable.cpp）。越界 ⇒ 全空格。 */
void OrbitObjName4(int obj, wchar_t out[4]);

/* ── 公开 API（实现于 src/core/orbit.cpp；声明亦见 astrolog_lib.h）────
 * 数据取自当前引擎全局态（同 --aspects 的 GetChartAspectMachineText 口径），
 * 故**不收 ChartInput**：调用前须已算盘（spacex/y/z + cp0 就绪）。 */
std::wstring GetOrbitMachineText();
std::string  GetOrbitJSON();

#endif // ORBIT_H
