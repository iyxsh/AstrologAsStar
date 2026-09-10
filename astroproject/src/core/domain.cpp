/* L1 共享领域层实现。契约与铁律见 include/core/domain.h 与
 * docs/RE-ARCHITECTURE-PLAN.md §3（架构 owner）。
 *
 * 本文件的职责边界：**只提供原语**，不含任何具体占星技法的业务规则。
 * 具体技法（小限/行星时段/法达/…）一律在各自 core/<mode>.cpp 中实现。
 */
#include "../../include/core/domain.h"
#include "../../include/core/ephemeris.h"   /* SetEphemerisPath */
#include "../../include/utils/utils.h"      /* DegMin2DecDeg / Mod / MdytszToJulian */
#include "../../swe/swisseph/swephexp.h"
#include <math.h>
#include <stdarg.h>     /* va_list / va_start / va_end —— AppendFmt 依赖 */
#include <stdio.h>      /* vswprintf */
#include <string.h>

namespace astro {

/* ---------------- 角度 ---------------- */

double Norm360(double deg)
{
	return Mod(deg);
}

double AngDiff(double a, double b)
{
	double d = fabs(Mod(a) - Mod(b));
	return d > 180.0 ? 360.0 - d : d;
}

int SignIndexOf(double lon)
{
	int s = (int)floor(Mod(lon) / 30.0);
	return ((s % 12) + 12) % 12;
}

int NormSign(int sign)
{
	return ((sign % 12) + 12) % 12;
}

/* ---------------- 星座 / 星体 ---------------- */

const char* SignAbbr(int sign)
{
	static const char* kAbbr[12] = {
		"Ari", "Tau", "Gem", "Cnc", "Leo", "Vir",
		"Lib", "Sco", "Sgr", "Cap", "Aqr", "Psc" };
	return kAbbr[NormSign(sign)];
}

const char* PlanetAbbr(int planet)
{
	static const char* kAbbr[7] = { "Sun", "Moon", "Mer", "Ven", "Mar", "Jup", "Sat" };
	if (planet < 0 || planet > 6) return "?";
	return kAbbr[planet];
}

int SignTraditionalRuler(int sign)
{
	static const int kRuler[12] = { 4, 3, 2, 1, 0, 2, 3, 4, 5, 6, 6, 5 };
	return kRuler[NormSign(sign)];
}

/* 星历路径只初始化一次（定义在本文件末尾，此处前置声明供上方函数使用） */
static void EnsureSwe(void);

/* 擢升：golden astrolog.cpp:8766
 *   rulesT2[] = {0, 1, 2, 0, 6, 0, 3, 7, 0, 0, 5, 0, 4}（1 基星座 → 1 基对象号
 *   1=Sun..7=Saturn，0=无）。转 0 基星座 / 0 基行星后即下表。 */
int SignExaltationRuler(int sign)
{
	static const int kExalt[12] = { 0, 1, -1, 5, -1, 2, 6, -1, -1, 4, -1, 3 };
	return kExalt[NormSign(sign)];
}

int HouseIndexOf(double lon, const double cusp[13])
{
	double d = Mod(lon);
	for (int h = 1; h <= 12; h++) {
		double a = Mod(cusp[h]);
		double b = Mod(cusp[h == 12 ? 1 : h + 1]);
		if (a < b) {                       /* 常规：不跨 0 点 */
			if (d >= a && d < b) return h;
		} else {                           /* 跨 0 点：区间 [a,360)∪[0,b) */
			if (d >= a || d < b) return h;
		}
	}
	return 0;
}

bool TraditionalPlanetLons(double jdUT, double out[8])
{
	EnsureSwe();
	static const int kSeBody[7] = {
		SE_SUN, SE_MOON, SE_MERCURY, SE_VENUS, SE_MARS, SE_JUPITER, SE_SATURN
	};
	for (int i = 0; i < 8; i++) out[i] = NAN;

	double jde = jdUT + swe_deltat(jdUT);
	int flag = SEFLG_SPEED;
	for (int p = 1; p <= 7; p++) {
		double x[6];
		char serr[256];
		if (swe_calc(jde, kSeBody[p - 1], flag, x, serr) < 0) {
			if (swe_calc(jde, kSeBody[p - 1], SEFLG_MOSEPH | SEFLG_SPEED, x, serr) < 0)
				return false;
		}
		out[p] = Mod(x[0]);
	}
	return true;
}

/* ---------------- 地理 ---------------- */

Geo GeoOf(const ChartInput& c)
{
	Geo g;
	g.latDeg = DegMin2DecDeg(c.lat);
	g.lonEastDeg = -DegMin2DecDeg(c.lon);   /* ChartInput.lon 西正 → 东正 */
	return g;
}

/* ---------------- 时间 ---------------- */

/* ★ 关键陷阱（2026-09-08 实测确认，勿删）
 *
 * utils 的 MdyToJulian() 返回 **正午锚定** 的整数 JD：
 *     MdyToJulian = floor(swe_julday(y,m,d,12.0) + 0.5) = (当日 0h UT 的 JD) + 0.5
 * 即 MdytszToJulian() 的结果比「真 UT 儒略日」**大 0.5 天（+12 小时）**。
 *
 * 引擎主链之所以不出错，是因为它内部用 `(is.JD + tim/24 - 2415020.5)` 换算 T，
 * 那个 -2415020.5 恰好把 +0.5 抵消掉了；golden 在真正做天文计算处也显式写
 * `MdytszToJulian(...) - 0.5`（golden astrolog.cpp:6817）。
 *
 * 结论：**凡是要把 JD 交给 swe_houses / swe_calc / swe_rise_trans 等 Swiss Eph
 * 接口的，必须用「真 UT 儒略日」= MdytszToJulian(...) - 0.5。**
 * 本层统一做这个补偿，L2 各 mode 拿到的 jdUT 可直接喂给 swe_*。
 * （未补偿前实测：北京 1958-07-04 12:01 的 ASC 算出 14.906°，
 *   与引擎主盘 @0203 的 186.635° 相差 171.7° —— 正是 12 小时自转的量级。）
 */
double JulianUT(int mon, int day, int yea, double tim, double dst, double zon)
{
	/* 语义：UT = local + zon − dst（zon 西正），与引擎主链同口径；
	 * 再 −0.5 把「正午锚定」还原为「0h 锚定」的真 UT 儒略日。 */
	return MdytszToJulian(mon, day, yea, tim, dst, zon) - 0.5;
}

double JulianUTOf(const ChartInput& c)
{
	return JulianUT(c.mon, c.day, c.yea, c.tim, c.dst, c.zon);
}

/* ---------------- 盘上下文 ---------------- */

static void EnsureSwe(void)
{
	static int done = 0;
	if (!done) { SetEphemerisPath(); done = 1; }
}

ChartContext BuildContext(const ChartInput& c, int houseSys)
{
	ChartContext ctx;
	EnsureSwe();

	ctx.jdUT = JulianUTOf(c);
	ctx.geo = GeoOf(c);

	double cusp[13], ascmc[10];
	memset(cusp, 0, sizeof(cusp));
	memset(ascmc, 0, sizeof(ascmc));

	/* swe_houses 需东正经度；ctx.geo.lonEastDeg 已由 GeoOf 保证。 */
	if (swe_houses(ctx.jdUT, ctx.geo.latDeg, ctx.geo.lonEastDeg,
		houseSys, cusp, ascmc) >= 0 || ascmc[0] != 0.0)
	{
		ctx.asc = Mod(ascmc[0]);
		ctx.mc = Mod(ascmc[1]);
		for (int i = 1; i <= 12; i++)
			ctx.cusp[i] = Mod(cusp[i]);
		ctx.valid = true;
	}
	memcpy(ctx.ascmc, ascmc, sizeof(ascmc));
	return ctx;
}

/* ---------------- 文本格式化 ---------------- */

void AppendFmt(std::wstring& s, const wchar_t* fmt, ...)
{
	wchar_t buf[512];
	va_list ap;
	va_start(ap, fmt);
	vswprintf(buf, sizeof(buf) / sizeof(wchar_t), fmt, ap);
	va_end(ap);
	s += buf;
}

} /* namespace astro */
