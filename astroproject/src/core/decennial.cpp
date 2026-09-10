// P3-C 十年主星 Decennial（对齐 golden newChart.h:22608 class Decennial
// + astrolog.cpp:39750 ChartDecennials，2026-09-10）。
// 算法要点见 include/core/decennial.h 顶部注释（单一事实源，此处不复述）。
#include "../../include/core/decennial.h"
#include "../../include/core/daybirth.h"     /* astro::IsDayBirth / IsGregorianDate */
#include "../../include/core/domain.h"       /* astro::AppendFmt / JulianUTOf */
#include "../../include/core/ephemeris.h"    /* SetEphemerisPath */
#include "../../include/utils/utils.h"       /* DegMin2DecDeg */
#include "../../swe/swisseph/swephexp.h"
#include <math.h>
#include <stdio.h>
#include <string>
#include <vector>

/* AppendFmt 已收敛至 L1 域层 astro::AppendFmt（2026-09-08 修复 CI 构建事故时
 * 统一；各 L2 模块禁止再自带副本）。 */
using astro::AppendFmt;

/* 主周期推进步长（天）= 129 年 × 30 天/年；原版硬编码，勿改。 */
#define DEC_MAJOR_STEP_DAYS 3870.0

static const char* kDecPlanet[8] = {
	"?", "Sun", "Moo", "Mer", "Ven", "Mar", "Jup", "Sat"
};

const char* DecennialPlanetAbbr(int obj)
{
	if (obj < 1 || obj > 7) return "?";
	return kDecPlanet[obj];
}

DecennialResult ComputeDecennial(const ChartInput& natal, int planetOrder, int startWith)
{
	DecennialResult res;
	res.planetOrder = planetOrder;
	res.startWith = startWith;
	res.birthYear = natal.yea;
	res.birthMon = natal.mon;
	res.birthDay = natal.day;
	for (int i = 0; i < 7; i++) res.order[i] = 0;

	res.isDay = astro::IsDayBirth(natal);
	SetEphemerisPath();

	/* 七政年限（×30 天/年）：1=Sun 2=Moo 3=Mer 4=Ven 5=Mar 6=Jup 7=Sat */
	int daysO[7];
	daysO[0] = 19 * 30;   /* Sun */
	daysO[1] = 25 * 30;   /* Moon */
	daysO[2] = 20 * 30;   /* Mercury */
	daysO[3] =  8 * 30;   /* Venus */
	daysO[4] = 15 * 30;   /* Mars */
	daysO[5] = 12 * 30;   /* Jupiter */
	daysO[6] = 30 * 30;   /* Saturn */

	int days[7];
	int objorder[7];

	if (res.isDay) {
		/* 昼生：Sun→Ven→Mer→Moo→Sat→Jup→Mar */
		days[0] = 19 * 30; days[1] =  8 * 30; days[2] = 20 * 30; days[3] = 25 * 30;
		days[4] = 30 * 30; days[5] = 12 * 30; days[6] = 15 * 30;
	} else {
		/* 夜生：Moo→Sat→Jup→Mar→Sun→Ven→Mer */
		days[0] = 25 * 30; days[1] = 30 * 30; days[2] = 12 * 30; days[3] = 15 * 30;
		days[4] = 19 * 30; days[5] =  8 * 30; days[6] = 20 * 30;
	}

	if (planetOrder == DEC_CHALDEAN) {
		if (res.isDay) {
			int o[7] = { 1, 4, 3, 2, 7, 6, 5 };   /* Sun Ven Mer Moo Sat Jup Mar */
			for (int i = 0; i < 7; i++) objorder[i] = o[i];
		} else {
			int o[7] = { 2, 7, 6, 5, 1, 4, 3 };   /* Moo Sat Jup Mar Sun Ven Mer */
			for (int i = 0; i < 7; i++) objorder[i] = o[i];
		}
	} else {
		/* 黄道序：按本命七政黄经升序排列，从 startWith（0=自动：昼 Sun / 夜 Moon）
		 * 开始轮转；原版 CompareContent2 为经度升序，此处等价实现。 */
		double lon[8];
		double jd = astro::JulianUTOf(natal);
		double jde = jd + swe_deltat(jd);
		char serr[256];
		for (int i = 1; i <= 7; i++) {
			double x[6] = { 0 };
			/* astrolog 对象号 i → SE 对象号 i-1（SE_SUN=0 .. SE_SATURN=6） */
			if (swe_calc(jde, i - 1, SEFLG_SWIEPH, x, serr) >= 0)
				lon[i] = x[0];
			else
				lon[i] = 0.0;
		}
		int idx[7] = { 1, 2, 3, 4, 5, 6, 7 };
		for (int a = 0; a < 7; a++)
			for (int b = a + 1; b < 7; b++)
				if (lon[idx[b]] < lon[idx[a]]) { int t = idx[a]; idx[a] = idx[b]; idx[b] = t; }

		int search = startWith ? startWith : (res.isDay ? 1 : 2);
		int start = 0;
		for (int i = 0; i < 7; i++) if (idx[i] == search) { start = i; break; }
		for (int i = 0; i < 7; i++) {
			int ii = start + i;
			if (ii > 6) ii -= 7;
			objorder[i] = idx[ii];
		}
		/* 黄道序下按实际序列重排各段天数 */
		for (int i = 0; i < 7; i++) days[i] = daysO[objorder[i] - 1];
	}

	for (int i = 0; i < 7; i++) res.order[i] = objorder[i];

	/* 出生时分（原版 jut = DegMin2DecDeg(tim) + 0.5/3600 后取整） */
	double jut = DegMin2DecDeg(natal.tim) + 0.5 / 3600.0;
	int bHour = (int)jut;
	int bMin  = (int)fmod(jut * 60.0, 60.0);

	int cy = natal.yea, cm = natal.mon, cd = natal.day;

	for (int i = 0; i < 7; i++) {
		/* 主周期（L1） */
		DecennialPeriod p;
		p.planet = objorder[i];
		p.level = 1;
		p.y = cy; p.m = cm; p.d = cd;
		p.hour = bHour; p.min = bMin;
		res.periods.push_back(p);

		/* 子周期（L2）：从主周期起点依次累加 days[0..5] */
		int sy = cy, sm = cm, sd = cd;
		for (int j = 0; j < 6; j++) {
			double diff = (double)days[j];
			bool greg = astro::IsGregorianDate(sy, sm, sd);
			double t1 = 0;
			double d1 = swe_julday(sy, sm, sd, 0.0, greg ? SE_GREG_CAL : SE_JUL_CAL) + diff;
			swe_revjul(d1, greg ? SE_GREG_CAL : SE_JUL_CAL, &sy, &sm, &sd, &t1);

			int a = i + j + 1;
			while (a > 6) a -= 7;

			DecennialPeriod sp;
			sp.planet = objorder[a];
			sp.level = 2;
			sp.y = sy; sp.m = sm; sp.d = sd;
			sp.hour = bHour; sp.min = bMin;
			res.periods.push_back(sp);
		}

		/* 主周期推进固定 3870 天 */
		bool greg = astro::IsGregorianDate(cy, cm, cd);
		double t1 = 0;
		double d1 = swe_julday(cy, cm, cd, 0.0, greg ? SE_GREG_CAL : SE_JUL_CAL)
			+ DEC_MAJOR_STEP_DAYS;
		swe_revjul(d1, greg ? SE_GREG_CAL : SE_JUL_CAL, &cy, &cm, &cd, &t1);
	}

	return res;
}

std::wstring GetDecennialMachineText(const ChartInput& natal, int planetOrder, int startWith)
{
	DecennialResult r = ComputeDecennial(natal, planetOrder, startWith);
	const char* orderName = (r.planetOrder == DEC_ZODIACAL) ? "zodiacal" : "chaldean";

	std::wstring s;
	s += L"@0605\n";
	AppendFmt(s, L"# mode: decennial\n");
	AppendFmt(s, L"# is_day=%d order=%hs start_with=%d birth=%04d.%02d.%02d\n",
		r.isDay ? 1 : 0, orderName, r.startWith, r.birthYear, r.birthMon, r.birthDay);
	AppendFmt(s, L"# seq=%hs,%hs,%hs,%hs,%hs,%hs,%hs\n",
		DecennialPlanetAbbr(r.order[0]), DecennialPlanetAbbr(r.order[1]),
		DecennialPlanetAbbr(r.order[2]), DecennialPlanetAbbr(r.order[3]),
		DecennialPlanetAbbr(r.order[4]), DecennialPlanetAbbr(r.order[5]),
		DecennialPlanetAbbr(r.order[6]));
	for (size_t i = 0; i < r.periods.size(); i++) {
		const DecennialPeriod& p = r.periods[i];
		AppendFmt(s, L"%hs %d planet=%hs date=%04d.%02d.%02d\n",
			(p.level == 1 ? "P" : "S"), (int)i,
			DecennialPlanetAbbr(p.planet), p.y, p.m, p.d);
	}
	return s;
}

std::string GetDecennialJSON(const ChartInput& natal, int planetOrder, int startWith)
{
	DecennialResult r = ComputeDecennial(natal, planetOrder, startWith);
	const char* orderName = (r.planetOrder == DEC_ZODIACAL) ? "zodiacal" : "chaldean";

	char buf[512];
	std::string out = "{\"decennial\":{";
	snprintf(buf, sizeof(buf),
		"\"is_day\":%s,\"order\":\"%s\",\"start_with\":%d,\"birth\":\"%04d.%02d.%02d\",",
		r.isDay ? "true" : "false", orderName, r.startWith,
		r.birthYear, r.birthMon, r.birthDay);
	out += buf;

	out += "\"sequence\":[";
	for (int i = 0; i < 7; i++) {
		snprintf(buf, sizeof(buf), "%s\"%s\"", i ? "," : "", DecennialPlanetAbbr(r.order[i]));
		out += buf;
	}
	out += "],\"periods\":[";

	for (size_t i = 0; i < r.periods.size(); i++) {
		const DecennialPeriod& p = r.periods[i];
		snprintf(buf, sizeof(buf),
			"%s{\"index\":%d,\"level\":%d,\"planet\":\"%s\",\"date\":\"%04d.%02d.%02d\"}",
			i ? "," : "", (int)i, p.level, DecennialPlanetAbbr(p.planet),
			p.y, p.m, p.d);
		out += buf;
	}
	out += "]}}";
	return out;
}
