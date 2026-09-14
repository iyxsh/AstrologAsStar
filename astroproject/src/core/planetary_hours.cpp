// P3-A 行星时段（对齐 golden ChartPlanetaryHours，2026-09-08）。
// 严格移植自 golden/src/astrolog.cpp:38812；算法要点见 planetary_hours.h 注释。
#include "../../include/core/planetary_hours.h"
#include "../../include/core/domain.h"      /* L1：GeoOf / PlanetAbbr（唯一事实源） */
#include "../../include/core/ephemeris.h"   /* SetEphemerisPath（主链同款路径） */
#include "../../include/utils/utils.h"       /* DegMin2DecDeg / DayOfWeek */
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

/* 星历档位：优先真实星历，缺 .se1 时回退 Moshier（与 eclipses/主链同策略）。 */
static int EphFlag(void)
{
	static int cached = -2;
	if (cached == -2)
	{
		double x[6];
		char serr[260];
		double jd = 2451545.0;
		EnsureSwe();
		cached = (swe_calc(jd + swe_deltat(jd), SE_SUN, SEFLG_SWIEPH, x, serr) >= 0)
			? SEFLG_SWIEPH : SEFLG_MOSEPH;
	}
	return cached;
}

/* 行星缩写统一经 L1 astro::PlanetAbbr（见 core/domain.h），本文件不另行定义。 */

/* PHs[k][i]：Gregorian（日出起算）24 行星时主宰；k = 0(周一)..6(周日)。
 * PHs 值 p → 行星 object(p+1)：0=Sun 1=Moon 2=Mer 3=Ven 4=Mars 5=Jup 6=Sat。
 * 逐行与 golden/src/astrolog.cpp:39057 PHs 表一致。 */
static const int PHs[7][24] = {
	{1, 6, 5, 4, 0, 3, 2, 1, 6, 5, 4, 0, 3, 2, 1, 6, 5, 4, 0, 3, 2, 1, 6, 5},   /* Mon */
	{4, 0, 3, 2, 1, 6, 5, 4, 0, 3, 2, 1, 6, 5, 4, 0, 3, 2, 1, 6, 5, 4, 0, 3},   /* Tue */
	{2, 1, 6, 5, 4, 0, 3, 2, 1, 6, 5, 4, 0, 3, 2, 1, 6, 5, 4, 0, 3, 2, 1, 6},   /* Wed */
	{5, 4, 0, 3, 2, 1, 6, 5, 4, 0, 3, 2, 1, 6, 5, 4, 0, 3, 2, 1, 6, 5, 4, 0},   /* Thu */
	{3, 2, 1, 6, 5, 4, 0, 3, 2, 1, 6, 5, 4, 0, 3, 2, 1, 6, 5, 4, 0, 3, 2, 1},   /* Fri */
	{6, 5, 4, 0, 3, 2, 1, 6, 5, 4, 0, 3, 2, 1, 6, 5, 4, 0, 3, 2, 1, 6, 5, 4},   /* Sat */
	{0, 3, 2, 1, 6, 5, 4, 0, 3, 2, 1, 6, 5, 4, 0, 3, 2, 1, 6, 5, 4, 0, 3, 2}    /* Sun */
};

/* PHsC[k][i]：Chaldean（日落起算）序，暂未暴露。 */
static const int PHsC[7][24] = {
	{5, 4, 0, 3, 2, 1, 6, 5, 4, 0, 3, 2, 1, 6, 5, 4, 0, 3, 2, 1, 6, 5, 4, 0},
	{3, 2, 1, 6, 5, 4, 0, 3, 2, 1, 6, 5, 4, 0, 3, 2, 1, 6, 5, 4, 0, 3, 2, 1},
	{6, 5, 4, 0, 3, 2, 1, 6, 5, 4, 0, 3, 2, 1, 6, 5, 4, 0, 3, 2, 1, 6, 5, 4},
	{0, 3, 2, 1, 6, 5, 4, 0, 3, 2, 1, 6, 5, 4, 0, 3, 2, 1, 6, 5, 4, 0, 3, 2},
	{1, 6, 5, 4, 0, 3, 2, 1, 6, 5, 4, 0, 3, 2, 1, 6, 5, 4, 0, 3, 2, 1, 6, 5},
	{4, 0, 3, 2, 1, 6, 5, 4, 0, 3, 2, 1, 6, 5, 4, 0, 3, 2, 1, 6, 5, 4, 0, 3},
	{2, 1, 6, 5, 4, 0, 3, 2, 1, 6, 5, 4, 0, 3, 2, 1, 6, 5, 4, 0, 3, 2, 1, 6}
};

/* 把本地民用 JD 分解为 HH:MM:SS（swe_revjul 第 6 参返回 decimal HOURS，与
 * 本仓 utils.cpp decToDeg / golden decToDeg(jh) 同口径，切勿再 ×24）。 */
static void fmtHMS(double jd, char* out)
{
	int y, m, d; double hh;
	swe_revjul(jd, jd >= 2299171.0, &y, &m, &d, &hh);
	int h = (int)hh;
	int mn = (int)((hh - h) * 60.0);
	int ss = (int)((((hh - h) * 60.0) - mn) * 60.0);
	if (ss >= 60) { ss = 0; mn++; }
	if (mn >= 60) { mn = 0; h++; }
	/* 归一化后再格式化：hh 来自浮点分解，理论上可能越界（负/≥24），越界值
	 * 会让 %02d 最多写出 11 字节，GCC -Wformat-truncation 对 16 字节缓冲
	 * 告警（pipeline #98 警告）。夹到合法区间：既消除告警，也避免异常输入
	 * 下写出 "2147483647:-1:-1" 之类的乱码（正常取值不受影响）。 */
	if (h < 0) h = 0; else if (h > 99) h = 99;
	if (mn < 0) mn = 0; else if (mn > 59) mn = 59;
	if (ss < 0) ss = 0; else if (ss > 59) ss = 59;
	snprintf(out, 16, "%02d:%02d:%02d", h, mn, ss);
}

PlanetaryHoursResult ComputePlanetaryHours(const ChartInput& chart)
{
	PlanetaryHoursResult r;
	r.weekday = 0;
	r.daytime = false; r.isMorning = false;
	r.currentHour = -1; r.currentRuler = -1;

	int yea = chart.yea, mon = chart.mon, day = chart.day;
	double timDec = DegMin2DecDeg(chart.tim);
	double dstDec = DegMin2DecDeg(chart.dst);
	double zonDec = DegMin2DecDeg(chart.zon);
	/* 经度/纬度取 L1 领域层统一结果（ChartInput.lon 西正 → lonEast 东正）。 */
	astro::Geo geo = astro::GeoOf(chart);
	double lonDec = geo.lonEastDeg;
	double latDec = geo.latDeg;
	double alt = chart.alt;

	bool gregflag = (yea * 10000L + mon * 100L + day < 15821015L) ? false : true;
	double JD = swe_julday(yea, mon, day, timDec, gregflag);

	long whicheph = EphFlag();
	double geopos[3] = { lonDec, latDec, alt };
	char serr[260] = { "" };
	double datm[2] = { 1013.25, 15.0 };

	/* tjd：本地 0h UT（减经度/360 把本地午夜对齐到 UT 搜索窗）。 */
	double tjd = swe_julday(yea, mon, day, 0, gregflag) - lonDec / 360.0;

	double yrisetime, risetime, settime, ysettime, trisetime, tsettime;
	char phStar[1] = "";   /* swe_rise_trans 的 starname 对行星(ipl!=SE_FIXSTAR)被忽略；
	                       * 用非 const 缓冲规避 -Wwrite-strings（原版传 "" 字面量）。 */
	swe_rise_trans(tjd,     SE_SUN, phStar, whicheph, SE_CALC_RISE | SE_BIT_HINDU_RISING,                        geopos, datm[0], datm[1], &risetime,  serr);
	swe_rise_trans(tjd,     SE_SUN, phStar, whicheph, SE_CALC_SET  | SE_BIT_DISC_CENTER | SE_BIT_NO_REFRACTION,  geopos, datm[0], datm[1], &settime,   serr);
	swe_rise_trans(tjd - 1, SE_SUN, phStar, whicheph, SE_CALC_RISE | SE_BIT_HINDU_RISING,                        geopos, datm[0], datm[1], &yrisetime, serr);
	swe_rise_trans(tjd - 1, SE_SUN, phStar, whicheph, SE_CALC_SET  | SE_BIT_DISC_CENTER | SE_BIT_NO_REFRACTION,  geopos, datm[0], datm[1], &ysettime,  serr);
	swe_rise_trans(tjd + 1, SE_SUN, phStar, whicheph, SE_CALC_RISE | SE_BIT_HINDU_RISING,                        geopos, datm[0], datm[1], &trisetime, serr);
	swe_rise_trans(tjd + 1, SE_SUN, phStar, whicheph, SE_CALC_SET  | SE_BIT_DISC_CENTER | SE_BIT_NO_REFRACTION,  geopos, datm[0], datm[1], &tsettime,  serr);

	/* 时区校正：UT→本地时（引擎 zon 西正，UT=local+zon-dst）。 */
	yrisetime -= zonDec / 24.0;
	risetime  -= zonDec / 24.0;
	trisetime -= zonDec / 24.0;
	settime   -= zonDec / 24.0;
	tsettime  -= zonDec / 24.0;
	ysettime  -= zonDec / 24.0;

	double jdlocal = JD - dstDec / 24.0;

	r.riseTime = risetime;
	r.setTime = settime;
	r.ySetTime = ysettime;
	r.nRiseTime = trisetime;

	r.daytime = (jdlocal >= risetime && jdlocal < settime);
	r.isMorning = (!r.daytime) ? (jdlocal < risetime) : false;

	/* weekday k：0=周一..6=周日（DayOfWeek 0=周日 → 7 → 6）。 */
	int wd = DayOfWeek(mon, day, yea);
	if (wd == 0) wd = 7;
	wd--;
	r.weekday = wd;
	int k = wd;
	if (r.isMorning && !r.daytime) { k--; if (k < 0) k = 6; }

	/* 默认 Gregorian 日出起算序（Chaldean 未暴露）。 */
	bool isChaldean = false;

	double begtime, hrlen;
	if (isChaldean) {
		/* 暂未暴露：占位保持结构对称 */
		hrlen = (settime - risetime) / 12.0; begtime = risetime;
	} else {
		if (!r.daytime && r.isMorning) { hrlen = (ysettime - yrisetime) / 12.0; begtime = yrisetime; }
		else                            { hrlen = (settime - risetime) / 12.0; begtime = risetime; }
	}

	for (int i = 0; i < 24; i++) {
		if (i == 12) {
			if (isChaldean) {
				hrlen = (settime - risetime) / 12.0; begtime = risetime;
			} else {
				if (!r.daytime && r.isMorning) { hrlen = (risetime - ysettime) / 12.0; begtime = ysettime; }
				else                          { hrlen = (trisetime - settime) / 12.0; begtime = settime; }
			}
		}
		double endtime = begtime + hrlen;
		PlanetHour h;
		h.index = i;
		h.ruler = PHs[k][i];
		h.isDay = (i < 12);
		h.startJD = begtime;
		h.endJD = endtime;
		r.hours.push_back(h);
		if (jdlocal >= begtime && jdlocal <= endtime) {
			r.currentHour = i;
			r.currentRuler = h.ruler;
		}
		begtime = endtime;   /* 下一时起点 = 本时终点（golden: begtime=endtime） */
	}
	return r;
}

/* 本地民用 JD → ISO 本地时 HH:MM:SS 字符串。 */
static std::string LocalHMS(double jd)
{
	char b[16]; fmtHMS(jd, b); return std::string(b);
}

ASTROLOG32_API std::wstring GetPlanetaryHoursMachineText(const ChartInput& chart)
{
	PlanetaryHoursResult r = ComputePlanetaryHours(chart);
	char buf[256];
	std::string s;
	s += "@0601\n";
	snprintf(buf, sizeof(buf),
		"# planetary hours (Gregorian day-from-sunrise) zon=%.4f dst=%.4f lon=%.4f lat=%.4f\n",
		DegMin2DecDeg(chart.zon), DegMin2DecDeg(chart.dst),
		DegMin2DecDeg(chart.lon), DegMin2DecDeg(chart.lat));
	s += buf;
	snprintf(buf, sizeof(buf), "# rise %s set %s yset %s nrise %s\n",
		LocalHMS(r.riseTime).c_str(), LocalHMS(r.setTime).c_str(),
		LocalHMS(r.ySetTime).c_str(), LocalHMS(r.nRiseTime).c_str());
	s += buf;
	snprintf(buf, sizeof(buf), "# weekday=%d daytime=%d isMorning=%d\n",
		r.weekday, r.daytime ? 1 : 0, r.isMorning ? 1 : 0);
	s += buf;
	s += "# H  ruler start      end        D/N\n";
	for (size_t i = 0; i < r.hours.size(); i++) {
		const PlanetHour& h = r.hours[i];
		snprintf(buf, sizeof(buf), "%2d  %-5s %s  %s  %c\n",
			h.index, astro::PlanetAbbr(h.ruler),
			LocalHMS(h.startJD).c_str(), LocalHMS(h.endJD).c_str(),
			h.isDay ? 'D' : 'N');
		s += buf;
	}
	if (r.currentHour >= 0)
		snprintf(buf, sizeof(buf), "# current %d %s\n", r.currentHour, astro::PlanetAbbr(r.currentRuler));
	else
		snprintf(buf, sizeof(buf), "# current -\n");
	s += buf;

	std::wstring w;
	for (size_t i = 0; i < s.size(); i++) w += (wchar_t)(unsigned char)s[i];
	return w;
}

ASTROLOG32_API std::string GetPlanetaryHoursJSON(const ChartInput& chart)
{
	PlanetaryHoursResult r = ComputePlanetaryHours(chart);
	char buf[384];
	std::string s;
	s += "{\"planetary_hours\":{";
	snprintf(buf, sizeof(buf),
		"\"weekday\":%d,\"daytime\":%s,\"isMorning\":%s,",
		r.weekday, r.daytime ? "true" : "false", r.isMorning ? "true" : "false");
	s += buf;
	snprintf(buf, sizeof(buf),
		"\"rise\":\"%s\",\"set\":\"%s\",\"yset\":\"%s\",\"nrise\":\"%s\",",
		LocalHMS(r.riseTime).c_str(), LocalHMS(r.setTime).c_str(),
		LocalHMS(r.ySetTime).c_str(), LocalHMS(r.nRiseTime).c_str());
	s += buf;
	if (r.currentHour >= 0)
		snprintf(buf, sizeof(buf), "\"current\":{\"index\":%d,\"ruler\":\"%s\"},",
			r.currentHour, astro::PlanetAbbr(r.currentRuler));
	else
		s += "\"current\":null,";
	s += buf;
	s += "\"hours\":[";
	for (size_t i = 0; i < r.hours.size(); i++) {
		const PlanetHour& h = r.hours[i];
		if (i) s += ",";
		snprintf(buf, sizeof(buf),
			"{\"index\":%d,\"ruler\":%d,\"rulerAbbr\":\"%s\",\"isDay\":%s,"
			"\"start\":\"%s\",\"end\":\"%s\"}",
			h.index, h.ruler, astro::PlanetAbbr(h.ruler),
			h.isDay ? "true" : "false",
			LocalHMS(h.startJD).c_str(), LocalHMS(h.endJD).c_str());
		s += buf;
	}
	s += "]}}";
	return s;
}
