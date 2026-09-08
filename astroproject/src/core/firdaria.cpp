// P3-D 法达 Firdaria（对齐 golden newChart.h:4853 Firdaria 类，2026-09-08）。
// 算法要点见 include/core/firdaria.h 顶部注释（单一事实源，勿在此重复）。
#include "../../include/core/firdaria.h"
#include "../../include/core/domain.h"      /* astro::GeoOf / JulianUTOf */
#include "../../include/core/ephemeris.h"   /* SetEphemerisPath */
#include "../../include/utils/utils.h"       /* DegMin2DecDeg / Mod */
#include "../../include/astrolog.h"          /* RParseSz / pm* */
#include "../../swe/swisseph/swephexp.h"
#include <math.h>
#include <string>
#include <vector>

/* Firdaria 内部行星码 → 缩写（与 golden OD 表同序：0=Sat 1=Jup 2=Mar 3=Sun
 * 4=Ven 5=Mer 6=Moo 7=ANode 8=DNode）。与 astro::PlanetAbbr(0=Sun..6=Sat) 不同，
 * 本表为法达专用，禁止混用。 */
static const char* kFirdariaPlanet[9] = {
	"Sat", "Jup", "Mar", "Sun", "Ven", "Mer", "Moo", "NNode", "SNode"
};

const char* FirdariaPlanetAbbr(int code)
{
	if (code < 0 || code > 8) return "?";
	return kFirdariaPlanet[code];
}

/* Julian/Gregorian 切换点：1582-10-15（Papal bull 最后一 Julian 日 = 1582-10-04）。
 * 与 golden newChart.h SWITCH_YEAR/MONTH/DAY 一致。 */
static bool IsGregorian(int y, int m, int d)
{
	if (y < 1582) return false;
	if (y > 1582) return true;
	if (m < 10) return false;
	if (m > 10) return true;
	return d >= 15;   /* 1582-10：d>=15 为 Gregorian */
}

static double YmdToJD(int y, int m, int d, bool greg)
{
	return swe_julday(y, m, d, 0.0, greg ? SE_GREG_CAL : SE_JUL_CAL);
}

static void JDToYmd(double jd, bool greg, int& y, int& m, int& d, double& frac)
{
	swe_revjul(jd, greg ? SE_GREG_CAL : SE_JUL_CAL, &y, &m, &d, &frac);
}

/* 昼夜判定（自洽，复刻 chart.cpp 的 swe_rise_trans + 时区校正口径）。 */
static bool IsDayBirth(const ChartInput& c)
{
	astro::Geo geo = astro::GeoOf(c);
	double lonEast = geo.lonEastDeg;
	double lat = geo.latDeg;
	bool greg = IsGregorian(c.yea, c.mon, c.day);
	SetEphemerisPath();

	double tjd = swe_julday(c.yea, c.mon, c.day, 0.0, greg ? SE_GREG_CAL : SE_JUL_CAL);
	double dt = lonEast / 360.0;
	tjd = tjd - dt;

	double datm[2] = { 1013.25, 15.0 };
	double geopos[3] = { lonEast, lat, 0.0 };
	char serr[256];
	double trise = 0, tset = 0;
	swe_rise_trans(tjd, SE_SUN, (char*)"", SEFLG_SWIEPH,
		SE_CALC_RISE | SE_BIT_HINDU_RISING, geopos, datm[0], datm[1], &trise, serr);
	swe_rise_trans(tjd, SE_SUN, (char*)"", SEFLG_SWIEPH,
		SE_CALC_SET | SE_BIT_DISC_CENTER | SE_BIT_NO_REFRACTION,
		geopos, datm[0], datm[1], &tset, serr);

	/* 校正回本地时（zon 西正：北京 -8 → 减 -8/24 = 加 8h）。 */
	trise = trise - c.zon / 24.0;
	tset = tset - c.zon / 24.0;

	double jh, jh2;
	int jy, jm, jd, jy2, jm2, jd2;
	swe_revjul(trise, trise >= 2299171.0, &jy, &jm, &jd, &jh);
	swe_revjul(tset, tset >= 2299171.0, &jy2, &jm2, &jd2, &jh2);

	double d_hour = DegMin2DecDeg(c.tim) - c.dst;
	return (d_hour >= jh && d_hour < jh2);
}

FirdariaResult ComputeFirdaria(const ChartInput& natal, int variant)
{
	FirdariaResult res;
	res.birthYear = natal.yea; res.birthMon = natal.mon; res.birthDay = natal.day;
	res.isDay = IsDayBirth(natal);

	int resolved = variant;
	if (variant == FD_AUTO) resolved = res.isDay ? FD_DIURNAL : FD_ALBIRUNI;
	res.variant = resolved;

	/* 行星-年限表（内部码：0=Sat 1=Jup 2=Mar 3=Sun 4=Ven 5=Mer 6=Moo 7=ANode 8=DNode） */
	int daily[9][2]    = { {3,10},{4,8},{5,13},{6,9},{0,11},{1,12},{2,7},{7,3},{8,2} };
	int albiruni[9][2] = { {6,9},{0,11},{1,12},{2,7},{3,10},{4,8},{5,13},{7,3},{8,2} };
	int bonatti[9][2]  = { {6,9},{0,11},{1,12},{2,7},{7,3},{8,2},{3,10},{4,8},{5,13} };

	const int (*table)[2] = (resolved == FD_BONATTI) ? bonatti
		: (resolved == FD_ALBIRUNI) ? albiruni : daily;

	bool isdaily = (resolved == FD_DIURNAL);
	bool isBonatti = (resolved == FD_BONATTI);

	/* isNode / nextIndex 严格复刻 golden Firdaria 类逻辑。 */
	auto isNode = [&](int index) -> bool {
		if (isdaily) return index == 7 || index == 8;
		if (isBonatti) return index == 4 || index == 5;
		return index == 7 || index == 8;
	};
	auto nextIndex = [&](int index) -> int {
		index = index + 1;
		if (isdaily) {
			if (isNode(index) || index > 8) return 0;
		} else if (isBonatti) {
			if (isNode(index)) return 6;       /* 跳过节点到 Sun(索引6) */
			else if (index > 8) return 0;
		} else {
			if (isNode(index) || index > 8) return 0;
		}
		return index;
	};

	int cy = natal.yea, cm = natal.mon, cd = natal.day;   /* 当前周期起始日期 */
	for (int index = 0; index < 12; index++) {            /* 原版 for index<9+3 */
		int aindex = index % 9;
		int planet = table[aindex][0];
		int years = table[aindex][1];

		/* 主周期结束 = 起始 + years（同日）；显示尾日 = 下一周期起始 - 1 天。 */
		int ey = cy + years, em = cm, ed = cd;
		bool gregEnd = IsGregorian(ey, em, ed);
		double endJD = YmdToJD(ey, em, ed, gregEnd) - 1.0;
		int ry, rm, rd; double rfrac;
		JDToYmd(endJD, gregEnd, ry, rm, rd, rfrac);

		FirdariaPeriod p;
		p.planet = planet; p.years = years;
		p.sy = cy; p.sm = cm; p.sd = cd;
		p.ey = ry; p.em = rm; p.ed = rd;

		/* 子周期：把主周期均分 7 段（除节点主周期外）。displaySubPeriods 用
		 * 起始日期的日历标记 revjul，故 calStart 由 (cy,cm,cd) 决定一次。 */
		if (!isNode(aindex)) {
			bool gregStart = IsGregorian(cy, cm, cd);
			double start = YmdToJD(cy, cm, cd, gregStart);
			bool gregEnd2 = IsGregorian(ey, em, ed);
			double eJD = YmdToJD(ey, em, ed, gregEnd2);
			double diff = (eJD - start) / 7.0;
			int sidx = aindex;
			double s = start;
			for (int i = 0; i < 7; i++) {
				int splanet = table[sidx][0];
				int jy, jm, jd; double jfrac;
				JDToYmd(s, gregStart, jy, jm, jd, jfrac);
				FirdariaSub sub;
				sub.planet = splanet; sub.y = jy; sub.m = jm; sub.d = jd;
				p.subs.push_back(sub);
				sidx = nextIndex(sidx);
				s += diff;
			}
		}

		res.periods.push_back(p);

		/* 推进到下一周期起始（原版 `starting = ending`：下一周期起始 = 本周期起始 + years，
		 * 显示尾日已在上文 -1 天处理；此处直接用 raw 下一起始日，不再 +1）。 */
		cy = ey; cm = em; cd = ed;
	}
	return res;
}

/* ---------------- 机器文本 @0603 / JSON ---------------- */

/* AppendFmt 已收敛至 L1 域层 astro::AppendFmt。
 * 历史教训：此处曾有 5 份完全相同的副本且各自漏带 <stdarg.h>，
 * MinGW 因传递包含掩盖、GCC/Linux 直接编译失败（流水线 #55~#61）。
 * 详见 include/core/domain.h 注释——需要格式化一律用 astro::AppendFmt。 */
using astro::AppendFmt;

std::wstring GetFirdariaMachineText(const ChartInput& natal, int variant)
{
	FirdariaResult r = ComputeFirdaria(natal, variant);

	const char* variantName =
		(r.variant == FD_DIURNAL) ? "diurnal" :
		(r.variant == FD_ALBIRUNI) ? "albiruni" :
		(r.variant == FD_BONATTI) ? "bonatti" : "diurnal";

	std::wstring s;
	s += L"@0603\n";
	AppendFmt(s, L"# mode: firdaria\n");
	AppendFmt(s, L"# is_day=%d variant=%hs birth=%04d.%02d.%02d\n",
		r.isDay ? 1 : 0, variantName, r.birthYear, r.birthMon, r.birthDay);
	for (size_t i = 0; i < r.periods.size(); i++) {
		const FirdariaPeriod& p = r.periods[i];
		AppendFmt(s, L"P %d planet=%hs years=%d start=%04d.%02d.%02d end=%04d.%02d.%02d\n",
			(int)i, FirdariaPlanetAbbr(p.planet), p.years,
			p.sy, p.sm, p.sd, p.ey, p.em, p.ed);
		for (size_t k = 0; k < p.subs.size(); k++) {
			const FirdariaSub& sub = p.subs[k];
			AppendFmt(s, L"S %d planet=%hs start=%04d.%02d.%02d\n",
				(int)k, FirdariaPlanetAbbr(sub.planet), sub.y, sub.m, sub.d);
		}
	}
	return s;
}

std::string GetFirdariaJSON(const ChartInput& natal, int variant)
{
	FirdariaResult r = ComputeFirdaria(natal, variant);
	const char* variantName =
		(r.variant == FD_DIURNAL) ? "diurnal" :
		(r.variant == FD_ALBIRUNI) ? "albiruni" :
		(r.variant == FD_BONATTI) ? "bonatti" : "diurnal";

	char buf[512];
	std::string out = "{\"firdaria\":{";
	snprintf(buf, sizeof(buf),
		"\"is_day\":%s,\"variant\":\"%s\",\"birth\":\"%04d.%02d.%02d\",\"periods\":[",
		r.isDay ? "true" : "false", variantName, r.birthYear, r.birthMon, r.birthDay);
	out += buf;
	for (size_t i = 0; i < r.periods.size(); i++) {
		const FirdariaPeriod& p = r.periods[i];
		snprintf(buf, sizeof(buf),
			"%s{\"planet\":\"%s\",\"years\":%d,\"start\":\"%04d.%02d.%02d\","
			"\"end\":\"%04d.%02d.%02d\",\"subs\":[",
			(i ? "," : ""), FirdariaPlanetAbbr(p.planet), p.years,
			p.sy, p.sm, p.sd, p.ey, p.em, p.ed);
		out += buf;
		for (size_t k = 0; k < p.subs.size(); k++) {
			const FirdariaSub& sub = p.subs[k];
			snprintf(buf, sizeof(buf),
				"%s{\"planet\":\"%s\",\"start\":\"%04d.%02d.%02d\"}",
				(k ? "," : ""), FirdariaPlanetAbbr(sub.planet),
				sub.y, sub.m, sub.d);
			out += buf;
		}
		out += "]}";
	}
	out += "]}}";
	return out;
}
