/* L1 共享领域层 —— 时间 / 经度 / 角度 / 星座 / 盘上下文的**唯一事实源**。
 *
 * 背景与铁律见 docs/RE-ARCHITECTURE-PLAN.md §3（架构 owner，勿在别处复制）。
 *
 * 铁律（违反即漂移）：
 *   1. L2 各计算体（mode）**禁止**直接调用 swe_julday / DegMin2DecDeg /
 *      swe_houses，也禁止自行内联守护星表与落座算法——一律走本层。
 *   2. 时区口径：UT = local + zon − dst，zon 与 lon 同为**西正**
 *      （东八区 zon=-8、东经传负经度如北京 -116:23）；lonEastDeg 才是东正。
 *   3. ChartContext 是唯一调用 swe_houses 的地方，供所有 mode 复用。
 */
#ifndef ASTRO_CORE_DOMAIN_H
#define ASTRO_CORE_DOMAIN_H

#include "../astrolog_lib.h"   /* ChartInput */
#include <string.h>
#include <string>

namespace astro {

/* ---------------- 角度 ---------------- */

/* 归一到 [0,360)。引擎 utils.h 的 Mod 即此语义，此处收口为唯一入口。 */
double Norm360(double deg);

/* 两角之间的最小夹角，返回 [0,180]。 */
double AngDiff(double a, double b);

/* 黄经 → 星座索引：0=Ari .. 11=Psc（自动归一）。 */
int    SignIndexOf(double lon);

/* 星座索引归一到 [0,12)。 */
int    NormSign(int sign);

/* ---------------- 星座 / 星体 ---------------- */

/* 星座索引 → 稳定缩写：Ari/Tau/Gem/Cnc/Leo/Vir/Lib/Sco/Sgr/Cap/Aqr/Psc */
const char* SignAbbr(int sign);

/* 行星索引 → 稳定缩写：Sun/Moon/Mer/Ven/Mar/Jup/Sat（0=Sun .. 6=Saturn） */
const char* PlanetAbbr(int planet);

/* 星座 → 传统 7 星守护（返回 0=Sun .. 6=Saturn，与 PlanetAbbr 同序）
 *   Ari  Tau  Gem  Cnc  Leo  Vir  Lib  Sco  Sgr  Cap  Aqr  Psc
 *   Mar  Ven  Mer  Moo  Sun  Mer  Ven  Mar  Jup  Sat  Sat  Jup */
int    SignTraditionalRuler(int sign);

/* 星座 → 传统 7 星擢升（返回 0=Sun .. 6=Saturn，与 PlanetAbbr 同序；-1 = 无擢升）
 *   Ari  Tau  Gem  Cnc  Leo  Vir  Lib  Sco  Sgr  Cap  Aqr  Psc
 *   Sun  Moo   -   Jup   -   Mer  Sat   -    -   Mar   -   Ven
 * 对齐 golden astrolog.cpp:8766 rulesT2[]（Reception 擢升接纳的唯一事实源）。
 * 注意 golden 的 Z2Sign 为 **1 基**（1=Ari），而本域层星座索引为 **0 基**。 */
int    SignExaltationRuler(int sign);

/* 黄经 → 落宫（1..12）。cusp[1..12] 为已归一的宫头黄经（顺时针升序）。
 * 判定：自第 1 宫起，lon 落在 [cusp[h], cusp[h+1]) 区间即第 h 宫（跨 0 点回绕）。
 * 全区间不匹配（异常/未算宫位）返回 0。 */
int    HouseIndexOf(double lon, const double cusp[13]);

/* 传统七政黄经：out[1..7] = Sun..Saturn 的视黄经（已归一 [0,360)）。
 * 失败返回 false（out 置 NAN）。星历路径与主链同款（SetEphemerisPath）。
 * 供互容/宫主等只涉七政的模块取星，避免各模块各自 swe_calc 副本。 */
bool   TraditionalPlanetLons(double jdUT, double out[8]);

/* ---------------- 地理 ---------------- */

struct Geo {
	double latDeg;      /* 北纬为正 */
	double lonEastDeg;  /* 东经为正（由 ChartInput.lon 西正取负而来） */
	Geo() : latDeg(0.0), lonEastDeg(0.0) {}
};

/* ChartInput → Geo（唯一入口，保证经度符号只在一处翻转）。 */
Geo    GeoOf(const ChartInput& c);

/* ---------------- 时间 ---------------- */

/* 本地民用时 → UT 儒略日。tim/dst/zon 均为「度分」格式的十进制小时，
 * zon 西正。语义等价于 utils.h 的 MdytszToJulian，此处收口为唯一入口。 */
double JulianUT(int mon, int day, int yea, double tim, double dst, double zon);

/* ChartInput → UT 儒略日（本命盘/目标盘通用）。 */
double JulianUTOf(const ChartInput& c);

/* ---------------- 盘上下文 ---------------- */

struct ChartContext {
	double jdUT;        /* UT 儒略日（= JulianUTOf） */
	Geo    geo;         /* 纬度 / 东正经度 */
	double cusp[13];    /* 1..12 宫头，已归一 [0,360) */
	double ascmc[10];   /* Swiss Eph ascmc 原样 */
	double asc;         /* 归一后的上升 */
	double mc;          /* 归一后的天顶 */
	bool   valid;       /* swe_houses 是否成功 */

	ChartContext() : jdUT(0.0), asc(0.0), mc(0.0), valid(false)
	{
		memset(cusp, 0, sizeof(cusp));
		memset(ascmc, 0, sizeof(ascmc));
	}
};

/* 由本命盘构建上下文——**全仓唯一调用 swe_houses 的位置**（houseSys 为
 * Swiss Eph 宫位系字符，如 'P'=Placidus）。所有需要 cusps/ASC/MC 的 mode
 * 都应复用本函数结果，禁止各自重算。 */
ChartContext BuildContext(const ChartInput& c, int houseSys);

/* ---------------- 文本格式化 ---------------- */

/* 把 printf 风格的宽字符格式化结果追加到 s（vswprintf 封装）。
 *
 * ★ 全仓**唯一**实现——各 L2 计算体（mode）**禁止**再复制一份 AppendFmt。
 *   历史教训（2026-09-08）：biorhythm/calendar/ephemtable/firdaria/profection
 *   各自复制了同一份 AppendFmt 却都没带 <stdarg.h>，MinGW 因传递包含掩盖了
 *   问题，GCC/Linux 直接报 "'va_start' was not declared in this scope"，
 *   导致 6 个 Linux 构建 + golden_diff_prod 连续 7 条流水线失败（#55~#61）。
 *   复制即漂移——需要格式化一律调用本函数。 */
void   AppendFmt(std::wstring& s, const wchar_t* fmt, ...);

} /* namespace astro */

#endif /* ASTRO_CORE_DOMAIN_H */
