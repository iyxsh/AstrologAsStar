// 昼夜判定（sect）共享实现。算法口径见 include/core/daybirth.h 顶部注释
// （单一事实源，此处不复述）。2026-09-10 自 firdaria.cpp 收敛。
#include "../../include/core/daybirth.h"
#include "../../include/core/domain.h"      /* astro::GeoOf */
#include "../../include/core/ephemeris.h"   /* SetEphemerisPath */
#include "../../include/utils/utils.h"      /* DegMin2DecDeg */
#include "../../swe/swisseph/swephexp.h"
#include <math.h>

namespace astro {

bool IsGregorianDate(int y, int m, int d)
{
	if (y < 1582) return false;
	if (y > 1582) return true;
	if (m < 10) return false;
	if (m > 10) return true;
	return d >= 15;   /* 1582-10：d>=15 为 Gregorian */
}

bool IsDayBirth(const ChartInput& c)
{
	astro::Geo geo = astro::GeoOf(c);
	double lonEast = geo.lonEastDeg;
	double lat = geo.latDeg;
	bool greg = IsGregorianDate(c.yea, c.mon, c.day);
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

} /* namespace astro */
