// P3-B 小限 Profection（对齐 golden newChart.h:1300 ProfectionsInit
// + :1596 calcProfPos + astrolog.cpp:4516 DlgProfection 循环，2026-09-08）。
// 算法要点见 include/core/profection.h 顶部注释（单一事实源，勿在此重复）。
#include "../../include/core/profection.h"
#include "../../include/utils/utils.h"       /* Mod */
#include "../../include/astrolog.h"          /* RParseSz / pmTim */
#include <math.h>
#include <string.h>
#include <stdio.h>
#include <string>
#include "../../include/core/domain.h"   /* astro::AppendFmt */

/* 星历路径初始化、宫位计算、时间换算、守护星表与落座算法已全部上收至
 * L1 共享领域层（include/core/domain.h，astro::*）。本文件不再自建副本，
 * 也不再直接调用 swe_houses / MdytszToJulian / DegMin2DecDeg。 */

/* 星座 → 传统守护星、星座/行星缩写、落座计算一律走 L1 领域层 astro::*
 * （唯一事实源，见 include/core/domain.h）。本文件不再内联任何副本。 */

/* 缩写统一经 L1 astro::PlanetAbbr / astro::SignAbbr（见 core/domain.h），本文件不另行定义。 */

ProfectionResult ComputeProfection(const ChartInput& natal,
	int tgtMon, int tgtDay, int tgtYea, const char* tgtTim,
	double tgtDst, double tgtZon, int monthSteps, int houseSys)
{
	ProfectionResult r;
	memset(&r, 0, sizeof(r));

	/* 本命/目标 UT 儒略日：走 L1 领域层唯一入口（tim 为本地时，
	 * zon/dst 西正，内部按 UT = local + zon - dst 归一）。 */
	r.jdNatal = astro::JulianUTOf(natal);
	r.jdTarget = astro::JulianUT(tgtMon, tgtDay, tgtYea,
		RParseSz(tgtTim, pmTim), tgtDst, tgtZon);

	/* 推进量：offs = Mod(ΔJD / 12.17474)，即每年 30°。 */
	double diffjd = r.jdTarget - r.jdNatal;
	r.offs = Mod(diffjd / PROF_DAYS_PER_DEG);
	r.age = diffjd / PROF_TROPICAL_YEAR;

	/* 本命 ASC/MC/宫头：全仓唯一一次算宫位，走 L1 BuildContext
	 * （内部已处理「ChartInput.lon 西正 → swe_houses 东正」的符号翻转，
	 *  与 SwissHouse 内 `lon = -lon` 同口径）。 */
	astro::ChartContext ctx = astro::BuildContext(natal, houseSys);
	r.natalAsc = ctx.asc;
	r.natalMc = ctx.mc;
	for (int i = 1; i <= 12; i++)
		r.natalCusps[i] = ctx.cusp[i];

	/* 推进（calcProfPos）：宫头/ASC/MC 各 += offs（行星不动）。 */
	r.profAsc = Mod(r.natalAsc + r.offs);
	r.profMc = Mod(r.natalMc + r.offs);
	for (int i = 1; i <= 12; i++)
		r.profCusps[i] = Mod(r.natalCusps[i] + r.offs);

	r.natalSign = astro::SignIndexOf(r.natalAsc);
	r.profSign = astro::SignIndexOf(r.profAsc);
	r.yearLord = astro::SignTraditionalRuler(r.profSign);

	/* 月限：年推进量按 12/13 步等分（原版 30.4368492 / 28.0955531 天步长）。 */
	r.monthCount = (monthSteps == 13) ? 13 : 12;
	double stepDays = (r.monthCount == 13) ? PROF_MONTH_STEP_13 : PROF_MONTH_STEP_12;
	for (int m = 0; m < r.monthCount; m++)
	{
		double mOffs = Mod((diffjd + m * stepDays) / PROF_DAYS_PER_DEG);
		r.monthOffs.push_back(mOffs);
		r.monthSign.push_back(astro::SignIndexOf(Mod(r.natalAsc + mOffs)));
		r.monthLord.push_back(astro::SignTraditionalRuler(r.monthSign.back()));
	}
	return r;
}

/* ---------------- 机器文本 @0602 / JSON ---------------- */

/* AppendFmt 已收敛至 L1 域层 astro::AppendFmt。
 * 历史教训：此处曾有 5 份完全相同的副本且各自漏带 <stdarg.h>，
 * MinGW 因传递包含掩盖、GCC/Linux 直接编译失败（流水线 #55~#61）。
 * 详见 include/core/domain.h 注释——需要格式化一律用 astro::AppendFmt。 */
using astro::AppendFmt;

std::wstring GetProfectionMachineText(const ChartInput& natal,
	int tgtMon, int tgtDay, int tgtYea, const char* tgtTim,
	double tgtDst, double tgtZon, int monthSteps)
{
	ProfectionResult r = ComputeProfection(natal, tgtMon, tgtDay, tgtYea,
		tgtTim, tgtDst, tgtZon, monthSteps);

	std::wstring s;
	s += L"@0602\n";
	AppendFmt(s, L"# profection natal_jd=%.9f target_jd=%.9f offs=%.9f age=%.6f\n",
		r.jdNatal, r.jdTarget, r.offs, r.age);
	AppendFmt(s, L"# natal_asc=%.9f natal_mc=%.9f prof_asc=%.9f prof_mc=%.9f\n",
		r.natalAsc, r.natalMc, r.profAsc, r.profMc);
	AppendFmt(s, L"# natal_sign=%hs prof_sign=%hs year_lord=%hs\n",
		astro::SignAbbr(r.natalSign), astro::SignAbbr(r.profSign),
		astro::PlanetAbbr(r.yearLord));
	for (int i = 1; i <= 12; i++)
		AppendFmt(s, L"C %2d %.9f\n", i, r.profCusps[i]);
	for (int m = 0; m < (int)r.monthOffs.size(); m++)
		AppendFmt(s, L"M %2d %.9f %hs %hs\n", m, r.monthOffs[m],
			astro::SignAbbr(r.monthSign[m]), astro::PlanetAbbr(r.monthLord[m]));
	return s;
}

std::string GetProfectionJSON(const ChartInput& natal,
	int tgtMon, int tgtDay, int tgtYea, const char* tgtTim,
	double tgtDst, double tgtZon, int monthSteps)
{
	ProfectionResult r = ComputeProfection(natal, tgtMon, tgtDay, tgtYea,
		tgtTim, tgtDst, tgtZon, monthSteps);

	char buf[512];
	std::string out = "{\"profection\":{";
	snprintf(buf, sizeof(buf), "\"natal_jd\":%.9f,\"target_jd\":%.9f,\"offs\":%.9f,\"age\":%.6f,",
		r.jdNatal, r.jdTarget, r.offs, r.age);
	out += buf;
	snprintf(buf, sizeof(buf), "\"natal_asc\":%.9f,\"natal_mc\":%.9f,\"prof_asc\":%.9f,\"prof_mc\":%.9f,",
		r.natalAsc, r.natalMc, r.profAsc, r.profMc);
	out += buf;
	snprintf(buf, sizeof(buf), "\"natal_sign\":\"%s\",\"prof_sign\":\"%s\",\"year_lord\":\"%s\",",
		astro::SignAbbr(r.natalSign), astro::SignAbbr(r.profSign),
		astro::PlanetAbbr(r.yearLord));
	out += buf;
	out += "\"cusps\":[";
	for (int i = 1; i <= 12; i++)
	{
		snprintf(buf, sizeof(buf), "%s%.9f", (i > 1 ? "," : ""), r.profCusps[i]);
		out += buf;
	}
	out += "],\"months\":[";
	for (int m = 0; m < (int)r.monthOffs.size(); m++)
	{
		snprintf(buf, sizeof(buf),
			"%s{\"index\":%d,\"offs\":%.9f,\"sign\":\"%s\",\"lord\":\"%s\"}",
			(m ? "," : ""), m, r.monthOffs[m],
			astro::SignAbbr(r.monthSign[m]), astro::PlanetAbbr(r.monthLord[m]));
		out += buf;
	}
	out += "]}}";
	return out;
}
