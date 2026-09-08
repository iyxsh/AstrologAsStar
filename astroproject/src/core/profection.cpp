// P3-B 小限 Profection（对齐 golden newChart.h:1300 ProfectionsInit
// + :1596 calcProfPos + astrolog.cpp:4516 DlgProfection 循环，2026-09-08）。
// 算法要点见 include/core/profection.h 顶部注释（单一事实源，勿在此重复）。
#include "../../include/core/profection.h"
#include "../../include/core/ephemeris.h"   /* SetEphemerisPath（主链同款路径） */
#include "../../include/utils/utils.h"       /* DegMin2DecDeg / Mod */
#include "../../include/astrolog.h"          /* MdytszToJulian / RParseSz / pmTim */
#include "../../swe/swisseph/swephexp.h"
#include <math.h>
#include <string.h>
#include <stdio.h>
#include <string>

static void EnsureSwe(void)
{
	static int done = 0;
	if (!done) { SetEphemerisPath(); done = 1; }
}

/* 星座 → 传统守护星（7 星制，行星索引 0=Sun..6=Saturn，与 PlanetHourAbbr 同序）
 * Ari Tau Gem Cnc Leo Vir Lib Sco Sgr Cap Aqr Psc
 * Mar Ven Mer Moo Sun Mer Ven Mar Jup Sat Sat Jup */
int SignTraditionalRuler(int sign)
{
	static const int kRuler[12] = { 4, 3, 2, 1, 0, 2, 3, 4, 5, 6, 6, 5 };
	sign = ((sign % 12) + 12) % 12;
	return kRuler[sign];
}

const char* ProfectionLordAbbr(int lord)
{
	static const char* kAbbr[7] = { "Sun", "Moon", "Mer", "Ven", "Mar", "Jup", "Sat" };
	if (lord < 0 || lord > 6) return "???";
	return kAbbr[lord];
}

const char* ProfectionSignAbbr(int sign)
{
	static const char* kAbbr[12] = {
		"Ari", "Tau", "Gem", "Cnc", "Leo", "Vir",
		"Lib", "Sco", "Sgr", "Cap", "Aqr", "Psc" };
	sign = ((sign % 12) + 12) % 12;
	return kAbbr[sign];
}

static int SignOf(double lon)
{
	int s = (int)floor(Mod(lon) / 30.0);
	return ((s % 12) + 12) % 12;
}

ProfectionResult ComputeProfection(const ChartInput& natal,
	int tgtMon, int tgtDay, int tgtYea, const char* tgtTim,
	double tgtDst, double tgtZon, int monthSteps, int houseSys)
{
	ProfectionResult r;
	memset(&r, 0, sizeof(r));
	EnsureSwe();

	/* 本命/目标 UT 儒略日（引擎同款 MdytszToJulian；tim 为本地时，
	 * zon/dst 西正，内部按 UT = local + zon - dst 归一）。 */
	r.jdNatal = MdytszToJulian(natal.mon, natal.day, natal.yea,
		natal.tim, natal.dst, natal.zon);
	r.jdTarget = MdytszToJulian(tgtMon, tgtDay, tgtYea,
		RParseSz(tgtTim, pmTim), tgtDst, tgtZon);

	/* 推进量：offs = Mod(ΔJD / 12.17474)，即每年 30°。 */
	double diffjd = r.jdTarget - r.jdNatal;
	r.offs = Mod(diffjd / PROF_DAYS_PER_DEG);
	r.age = diffjd / PROF_TROPICAL_YEAR;

	/* 本命 ASC/MC/宫头：swe_houses 需东正经度，而引擎 ChartInput.lon 为西正
	 * （与 SwissHouse 内 `lon = -lon` 同口径），故取负。 */
	double latDeg = DegMin2DecDeg(natal.lat);
	double lonEast = -DegMin2DecDeg(natal.lon);
	double cusp[13], ascmc[10];
	memset(cusp, 0, sizeof(cusp));
	memset(ascmc, 0, sizeof(ascmc));
	if (swe_houses(r.jdNatal, latDeg, lonEast, houseSys, cusp, ascmc) >= 0 || ascmc[0] != 0.0)
	{
		r.natalAsc = Mod(ascmc[0]);
		r.natalMc = Mod(ascmc[1]);
		for (int i = 1; i <= 12; i++)
			r.natalCusps[i] = Mod(cusp[i]);
	}

	/* 推进（calcProfPos）：宫头/ASC/MC 各 += offs（行星不动）。 */
	r.profAsc = Mod(r.natalAsc + r.offs);
	r.profMc = Mod(r.natalMc + r.offs);
	for (int i = 1; i <= 12; i++)
		r.profCusps[i] = Mod(r.natalCusps[i] + r.offs);

	r.natalSign = SignOf(r.natalAsc);
	r.profSign = SignOf(r.profAsc);
	r.yearLord = SignTraditionalRuler(r.profSign);

	/* 月限：年推进量按 12/13 步等分（原版 30.4368492 / 28.0955531 天步长）。 */
	r.monthCount = (monthSteps == 13) ? 13 : 12;
	double stepDays = (r.monthCount == 13) ? PROF_MONTH_STEP_13 : PROF_MONTH_STEP_12;
	for (int m = 0; m < r.monthCount; m++)
	{
		double mOffs = Mod((diffjd + m * stepDays) / PROF_DAYS_PER_DEG);
		r.monthOffs.push_back(mOffs);
		r.monthSign.push_back(SignOf(Mod(r.natalAsc + mOffs)));
		r.monthLord.push_back(SignTraditionalRuler(r.monthSign.back()));
	}
	return r;
}

/* ---------------- 机器文本 @0602 / JSON ---------------- */

static void AppendFmt(std::wstring& s, const wchar_t* fmt, ...)
{
	wchar_t buf[512];
	va_list ap;
	va_start(ap, fmt);
	vswprintf(buf, sizeof(buf) / sizeof(wchar_t), fmt, ap);
	va_end(ap);
	s += buf;
}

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
		ProfectionSignAbbr(r.natalSign), ProfectionSignAbbr(r.profSign),
		ProfectionLordAbbr(r.yearLord));
	for (int i = 1; i <= 12; i++)
		AppendFmt(s, L"C %2d %.9f\n", i, r.profCusps[i]);
	for (int m = 0; m < (int)r.monthOffs.size(); m++)
		AppendFmt(s, L"M %2d %.9f %hs %hs\n", m, r.monthOffs[m],
			ProfectionSignAbbr(r.monthSign[m]), ProfectionLordAbbr(r.monthLord[m]));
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
		ProfectionSignAbbr(r.natalSign), ProfectionSignAbbr(r.profSign),
		ProfectionLordAbbr(r.yearLord));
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
			ProfectionSignAbbr(r.monthSign[m]), ProfectionLordAbbr(r.monthLord[m]));
		out += buf;
	}
	out += "]}}";
	return out;
}
