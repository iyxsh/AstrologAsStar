#ifndef PRIMDIR_H
#define PRIMDIR_H

/* P4-A13 主限方向（Primary Directions）——PD-1a + PD-1b 切片：
 * PD-1a：zodiacal 黄道主限方向至 Asc/MC（+ terms 边界）；
 * PD-1b：互行星合相方向（calcInterPlanetary/toPlanets/toPlanet/calcArcWithSM；
 *        默认 zodpromsigasps[1]=FALSE ⇒ 互行星仅合相；Moon 含 SecMotion 修正）。
 * 忠实移植 golden newChart.h 的 calcZodAscMC / toZodAscMC / calcInterPlanetary /
 * create / calcTime / qsort1 / PrintPrimDirToText。
 *
 * 本模块内部统一使用 golden 的对象索引约定（与 AAS objects_t 不同）：
 *   0..11 = Sun..DescNode, 12=Asc 13=Dsc 14=MC 15=IC, 59+i = 第 i 宫 term 边界。
 * AAS 引擎态 → 这些输入的映射在 GetPrimDirMachineText() 内完成。
 *
 * 行格式逐字节对齐 golden `-pd`（PlacidianSemiArc / Ptolemy key），包括 CRLF、
 * %40.40s / %-30.30s 对齐、%3.3f 弧角、%d.%02d.%02d - %02d:%02d:%02d 日期。
 */

#include <string>
#include <vector>

struct PrimDirParams
{
	/* 与 golden Options 对应的 PD 子集；GetPrimDirMachineText 直接读 AAS options。 */
	int  primarydir = 0;        // PLACIDIANSEMIARC
	int  subzodiacal = 0;       // SZNEITHER（默认 latprom=0）
	bool bianchini = false;
	bool sigascmc[2] = { true, true };          // [0]=Asc [1]=MC
	bool pdaspects[11] = { true, true, false, true, false, true, true, false, false, true, true };
	bool promplanets[16] = { true, true, true, true, true, true, true,
	                         false, false, false, true, true, true, true, true, true };
	bool sigplanets[12] = { true, true, true, true, true, true, true,
	                        false, false, false, true, true };   // PD-1b significator 白名单
	bool pdparallels[2] = { false, false };    // PD-1a 暂不含平行
	bool pdsecmotion = false;                  // 默认跟随 options.pdsecmotion（golden 默认 TRUE）
	int  pdsecmotioniter = 2;
	bool topocentric = false;                  // 影响 SecMotion 重算行星的位置基准
	bool zodpromsigasps[2] = { true, false };
	bool pdterms = true;
	bool pdkeydyn = false;
	int  pdkeyd = 0;
	int  pdkeys = 2;            // Ptolemy
	int  pdkeydeg = 0;
	int  pdkeymin = 0;
	int  pdkeysec = 0;
	int  selterm = 0;
	int  terms[2][12][5][2];   // 由 options.terms 拷贝
};

struct PrimDirChartData
{
	double jd = 0;              // 算盘后 chart Julian day（含时分）
	double geoLatDeg = 0;      // 出生地纬度（北正）
	double oblRad = 0;         // 黄赤交角（弧度）
	double mcLonDeg = 0;       // MC 黄经（度）
	int    nPlanets = 12;      // plon/plat 有效长度
	double plon[12] = { 0 };   // 行星黄经（golden 序 0..11）
	double plat[12] = { 0 };   // 行星黄纬
};

/* 计算 zodiacal 主限方向（至 Asc/MC + terms + 互行星合相）并返回机器文本（UTF-16）。
 * chart 须为 RADIX。 */
std::wstring ComputePrimDirMachineText(const PrimDirParams& p, const PrimDirChartData& c);

/* 从 AAS 引擎全局态取数并调用上式（CLI / 库 API 入口）。 */
std::wstring GetPrimDirMachineText();

#endif // PRIMDIR_H
