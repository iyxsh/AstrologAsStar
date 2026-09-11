// P2 分盘族第一片 —— 映点 / 反映点 / 十二分盘
// （对齐 golden newChart.h:3755-3965 Antiscion / Antiscia 类，2026-09-11）。
// 算法要点、槽位映射与「原版 -obl 符号」分析见 include/core/antiscia.h 顶部
// 注释（单一事实源，此处不复述）。
#include "../../include/core/antiscia.h"
#include "../../include/core/domain.h"        /* astro::*（L1 唯一事实源） */
#include "../../include/core/planet.h"        /* CalculatePlanetSE / objects_t */
#include "../../include/core/daybirth.h"      /* astro::IsDayBirth（LoF 昼夜反转） */
#include "../../swe/swisseph/swephexp.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <string>

using astro::Norm360;
using astro::AppendFmt;

/* 槽位 0..11 → 本仓对象枚举（oNoNode/oSoNode 对应 golden 的平/真节点槽） */
static const int kSlotObj[12] = {
	oSun, oMoo, oMer, oVen, oMar, oJup, oSat, oUra, oNep, oPlu,
	oNoNode, oSoNode
};

/* ------------------------------------------------------------------ */
/* 三个纯函数                                                          */
/* ------------------------------------------------------------------ */

double AntiscionOf(double lon)
{
	/* 忠实保留 golden 的四段结构（四段数学上等价于 Mod(180 − lon)，
	 * 但保留分段可避免浮点边界与金样产生偏差）。 */
	const double CANCER0 = 90.0, CAPRICORN0 = 270.0;
	double ant = 0.0;

	if (lon == CANCER0 || lon == CAPRICORN0)
		ant = lon;
	else if (lon > CANCER0 && lon < CAPRICORN0)
		ant = Norm360(CAPRICORN0 + (CAPRICORN0 - lon));
	else if (lon < CANCER0)
		ant = Norm360(CANCER0 + (CANCER0 - lon));
	else if (lon > CAPRICORN0)
		ant = Norm360(CAPRICORN0 - (lon - CAPRICORN0));

	return ant;
}

double ContraAntiscionOf(double lon)
{
	return Norm360(AntiscionOf(lon) + 180.0);
}

double DodecatemoriaOf(double lon)
{
	double z = Norm360(lon);
	int sign = (int)(z / 30.0);          /* golden getSign：0=Ari */
	if (sign > 11) sign = 11;
	double rel = z - 30.0 * sign;        /* golden getRelativeLon */
	return Norm360(30.0 * sign + 12.0 * rel);
}

/* 黄道 (lon, lat, 1.0) → 赤道 (ra, decl)。
 *
 * ★ swe_cotrans 的 eps **符号决定方向：负 eps = 黄道→赤道，正 eps = 赤道→黄道**。
 *   这是实测定论（勿凭直觉改）：Sun 映点位于黄经 77.68°、lat≈0，其赤纬真值应为
 *   +22.87°（sin δ = sin ε·sin λ），传 **+eps 得 −22.87**（符号全反）。
 *   golden 正是传 `-obl`（obl 为**正**的真黄赤交角）——原版写法正确，本实现照抄。
 *   同理 golden 2432 行做「赤道→黄道」时传 `+obl`，两处自洽。 */
static void EclToEqu(double lon, double lat, double obl, double* ra, double* decl)
{
	double xpo[3] = { lon, lat, 1.0 };
	double xpn[3] = { 0.0, 0.0, 0.0 };
	swe_cotrans(xpo, xpn, -obl);
	if (ra)   *ra   = xpn[0];
	if (decl) *decl = xpn[1];
}

/* ------------------------------------------------------------------ */
/* 全量计算                                                            */
/* ------------------------------------------------------------------ */

const char* AntisciaSlotName(int slot)
{
	static const char* kName[ANT_SLOTS] = {
		"Sun", "Moon", "Mercury", "Venus", "Mars", "Jupiter",
		"Saturn", "Uranus", "Neptune", "Pluto",
		"NoNode", "SoNode", "Fortune", "Asc", "Mc"
	};
	if (slot < 0 || slot >= ANT_SLOTS) return "?";
	return kName[slot];
}

AntisciaResult ComputeAntiscia(const ChartInput& natal,
	int houseSys, const double* lons, const double* lats)
{
	AntisciaResult r;
	r.valid = false;
	r.oblDeg = 0.0;

	const double jd = astro::JulianUTOf(natal);
	const astro::ChartContext ctx = astro::BuildContext(natal, houseSys);
	if (!ctx.valid)
		return r;

	/* 真黄赤交角（度） */
	double obl = 0.0;
	{
		double x[6];
		char serr[256];
		memset(x, 0, sizeof(x));
		if (swe_calc(jd, SE_ECL_NUT, 0, x, serr) >= 0)
			obl = x[0];
		r.oblDeg = obl;
	}

	double L[ANT_SLOTS], B[ANT_SLOTS];
	for (int i = 0; i < ANT_SLOTS; i++) { L[i] = 0.0; B[i] = 0.0; }

	if (lons) {
		/* 注入模式（单测/复用已算好的盘）：直接使用调用方数据 */
		for (int i = 0; i < ANT_SLOTS; i++) {
			L[i] = Norm360(lons[i]);
			B[i] = lats ? lats[i] : 0.0;
		}
	} else {
		/* 12 星体（含黄纬） */
		for (int s = 0; s < 12; s++) {
			double x[6];
			memset(x, 0, sizeof(x));
			if (CalculatePlanetSE(kSlotObj[s], jd, false, x)) {
				L[s] = Norm360(x[0]);
				B[s] = x[1];
			} else {
				L[s] = NAN;
				B[s] = 0.0;
			}
		}
		/* 南节点：CalculatePlanetSE 对 oSoNode 不一定支持（实测返回失败 → NaN）。
		 * 南北交严格相差 180°，故失败时由北交导出，保证 15 槽无空洞。 */
		if (!(L[ANT_SLOT_SONODE] == L[ANT_SLOT_SONODE]) &&
		      (L[ANT_SLOT_NONODE] == L[ANT_SLOT_NONODE])) {
			L[ANT_SLOT_SONODE] = Norm360(L[ANT_SLOT_NONODE] + 180.0);
			B[ANT_SLOT_SONODE] = 0.0;
		}

		/* Lot of Fortune：golden 用盘内已算好的 fortune[LON]；本仓为保持模块
		 * 独立，按主链 chart.cpp:296-315 同一公式现算（复用 L1 昼夜判定）。
		 *
		 * ★「invert night」语义**反直觉，勿按字面写**：
		 *     基准 j = Moon − Sun；**仅夜生**取反（即夜生 j = Sun − Moon）。
		 *     昼生**不**反转（us.nArabicNight==0 默认口径）。
		 * 随后折返：j = |j| < 90 ? j : j − sgn(j)·360；Fortune = Mod(j + Asc)。
		 * 实测锚点：北京 1958-07-04（主链 For = 16 Sco 38.25 = 226.638°）
		 * ——若把昼夜写反会得到 313.75°，差恰为一个反转量。 */
		const bool day = astro::IsDayBirth(natal);
		double j = L[ANT_SLOT_SUN + 1] - L[ANT_SLOT_SUN];   /* Moon − Sun */
		if (!day)
			j = -j;                                          /* 夜生反转 */
		if (!(fabs(j) < 90.0))
			j -= (j > 0.0 ? 1.0 : -1.0) * 360.0;
		L[ANT_SLOT_LOF] = Norm360(j + ctx.asc);
		B[ANT_SLOT_LOF] = 0.0;

		L[ANT_SLOT_ASC] = ctx.asc;  B[ANT_SLOT_ASC] = 0.0;
		L[ANT_SLOT_MC]  = ctx.mc;   B[ANT_SLOT_MC]  = 0.0;
	}

	/* 三组派生位置 */
	r.antiscia.clear();
	r.contra.clear();
	r.dodec.clear();
	for (int s = 0; s < ANT_SLOTS; s++) {
		AntiscionPoint p;
		double ra = 0.0, decl = 0.0;

		/* ① 映点 */
		p.slot = s;
		p.lon  = AntiscionOf(L[s]);
		p.lat  = B[s];
		EclToEqu(p.lon, p.lat, obl, &ra, &decl);
		p.ra = ra; p.decl = decl;
		r.antiscia.push_back(p);

		/* ② 反映点 */
		p.lon = ContraAntiscionOf(L[s]);
		EclToEqu(p.lon, p.lat, obl, &ra, &decl);
		p.ra = ra; p.decl = decl;
		r.contra.push_back(p);

		/* ③ 十二分盘
		 * 注：golden 在 ascmcdodec[1]（:3913）与 lofdodec（:3882）处把 lon 存为
		 * dodec 却用 antmc / cant 去算 ra/decl，属原版笔误（lon 与 ra 不自洽）。
		 * 本实现统一用 dodec 自身算 ra/decl，保证「lon 与 ra/decl 描述同一点」。 */
		p.lon = DodecatemoriaOf(L[s]);
		EclToEqu(p.lon, p.lat, obl, &ra, &decl);
		p.ra = ra; p.decl = decl;
		r.dodec.push_back(p);
	}

	r.valid = true;
	return r;
}

/* ------------------------------------------------------------------ */
/* L3 输出层 —— 机器文本 @0609 + JSON                                  */
/* ------------------------------------------------------------------ */

std::wstring GetAntisciaMachineText(const ChartInput& natal, int houseSys)
{
	AntisciaResult r = ComputeAntiscia(natal, houseSys);

	std::wstring s;
	s += L"@0609\n";
	AppendFmt(s, L"# mode: antiscia\n");
	AppendFmt(s, L"# hsys=%c valid=%d obl=%.6f\n",
		houseSys, r.valid ? 1 : 0, r.oblDeg);
	AppendFmt(s, L"# slot name anti contra dodec ra decl\n");
	for (int i = 0; i < ANT_SLOTS && (size_t)i < r.antiscia.size(); i++) {
		const AntiscionPoint& a = r.antiscia[i];
		AppendFmt(s, L"A %2d %-8hs anti=%.6f contra=%.6f dodec=%.6f ra=%.6f decl=%.6f\n",
			i, AntisciaSlotName(i),
			a.lon, r.contra[i].lon, r.dodec[i].lon, a.ra, a.decl);
	}
	return s;
}

std::string GetAntisciaJSON(const ChartInput& natal, int houseSys)
{
	AntisciaResult r = ComputeAntiscia(natal, houseSys);

	char buf[512];
	std::string out = "{\"antiscia\":{";
	snprintf(buf, sizeof(buf),
		"\"hsys\":\"%c\",\"valid\":%s,\"obl\":%.6f,",
		houseSys, r.valid ? "true" : "false", r.oblDeg);
	out += buf;

	static const char* kKey[3] = { "antiscia", "contra", "dodecatemoria" };
	for (int k = 0; k < 3; k++) {
		const std::vector<AntiscionPoint>& v =
			(k == 0) ? r.antiscia : (k == 1) ? r.contra : r.dodec;
		out += "\"";
		out += kKey[k];
		out += "\":[";
		for (size_t i = 0; i < v.size(); i++) {
			snprintf(buf, sizeof(buf),
				"%s{\"slot\":%d,\"name\":\"%s\",\"lon\":%.6f,\"lat\":%.6f,"
				"\"ra\":%.6f,\"decl\":%.6f}",
				i ? "," : "", v[i].slot, AntisciaSlotName((int)i),
				v[i].lon, v[i].lat, v[i].ra, v[i].decl);
			out += buf;
		}
		out += "]";
		if (k < 2) out += ",";
	}
	out += "}}";
	return out;
}
