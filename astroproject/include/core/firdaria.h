#ifndef FIRDARIA_H
#define FIRDARIA_H

/* P3-D 法达 Firdaria（对齐 golden newChart.h:4853 Firdaria 类，2026-09-08）。
 *
 * 算法严格移植自 golden/src/newChart.h 的 Firdaria 类（printFirdaria /
 * displaySubPeriods / nextIndex / isNode），三套「行星-年限」表：
 *   - 昼生（Diurnal）：   Sun10 Ven8 Mer13 Moo9 Sat11 Jup12 Mar7 NNode3 SNode2 = 75 年
 *   - 夜生 Al-Biruni：    Moo9 Sat11 Jup12 Mar7 Sun10 Ven8 Mer13 NNode3 SNode2 = 75 年
 *   - 夜生 Bonatti：      Moo9 Sat11 Jup12 Mar7 NNode3 SNode2 Sun10 Ven8 Mer13 = 75 年
 *
 * 主周期 12 段（aindex = index%9，覆盖到 ~106 岁，与原版 `for index<9+3` 一致）；
 * 每段再均分 7 子周期（子周期 0 行星 = 主周期行星，其后 6 段顺次取下一行星），
 * 节点主周期（NNode/SNode）无子周期（displaySubPeriods 对 isNode 提前返回）。
 *
 * 昼夜判定自洽：复用本仓 chart.cpp 的日出/日落法（swe_rise_trans + 时区校正），
 * 不再依赖全局 isDayBirth，符合 L2 纯函数契约。
 *
 * 与行星时段(P3-A)/小限(P3-B)同理：原版法达表为 GDI 渲染、-os 不落盘，且 CLI
 * `-YY34` 双位数开关不可达 → 不走文本金样，改走「标准占星事实 + 自洽」oracle
 * （unit_firdaria.cpp）锁定 75 年周期表与昼夜 sect。
 *
 * 行星内部编码（与 golden 一致，勿与 astro::PlanetAbbr 的 0=Sun..6=Sat 混淆）：
 *   0=Saturn 1=Jupiter 2=Mars 3=Sun 4=Venus 5=Mercury 6=Moon 7=ANode 8=DNode
 */

#include "../astrolog_lib.h"
#include <vector>
#include <string>

/* 法达变体：
 *   FD_AUTO    — 昼生→Diurnal 表，夜生→Al-Biruni 表（标准默认）
 *   FD_DIURNAL — 强制昼生表
 *   FD_ALBIRUNI— 强制夜生 Al-Biruni 表
 *   FD_BONATTI — 强制夜生 Bonatti 表（仅影响夜生；昼生恒为 Diurnal）
 */
enum FirdariaVariant {
	FD_AUTO = 0,
	FD_DIURNAL = 1,
	FD_ALBIRUNI = 2,
	FD_BONATTI = 3
};

struct FirdariaSub {
	int planet;   /* Firdaria 内部行星码 0..8 */
	int y, m, d;  /* 起始日期 */
};

struct FirdariaPeriod {
	int planet;                 /* Firdaria 内部行星码 0..8 */
	int years;                  /* 该主周期年数 */
	int sy, sm, sd;             /* 起始 年月日 */
	int ey, em, ed;             /* 结束 年月日（含尾日 = 下一周期起始 - 1 天）*/
	std::vector<FirdariaSub> subs;  /* 7 子周期（节点主周期为空）*/
};

struct FirdariaResult {
	bool isDay;                  /* 出生昼/夜 */
	int  variant;                /* 解析后的变体（FD_*）*/
	int  birthYear, birthMon, birthDay;
	std::vector<FirdariaPeriod> periods;  /* 12 主周期 */
};

/* Firdaria 内部行星码 → 稳定缩写：Sat/Jup/Mar/Sun/Ven/Mer/Moo/NNode/SNode */
const char* FirdariaPlanetAbbr(int code);

/* 计算给定盘的法达周期（day/night 自动判定，或强制 variant）。 */
FirdariaResult ComputeFirdaria(const ChartInput& natal, int variant);

/* 机器文本 @0603（供 astrolog32-cli --firdaria 与回归对拍）。 */
std::wstring GetFirdariaMachineText(const ChartInput& natal, int variant);
std::string  GetFirdariaJSON(const ChartInput& natal, int variant);

#endif // FIRDARIA_H
