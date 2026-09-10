// P1-H 宫主星 House Lords（对齐 golden astrolog.cpp:40325-40344 计算核心，2026-09-10）。
// 算法要点与「为何不移植 144 段文案」见 include/core/houselord.h 顶部注释（单一事实源）。
#include "../../include/core/houselord.h"
#include "../../include/core/domain.h"       /* astro::* */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <string>

using astro::SignIndexOf;
using astro::SignTraditionalRuler;
using astro::SignAbbr;
using astro::PlanetAbbr;
using astro::AppendFmt;

/* 对象号 1..7 → 缩写（Sun..Sat） */
static const char* ObjAbbr(int obj)
{
	return (obj >= 1 && obj <= 7) ? PlanetAbbr(obj - 1) : "?";
}

HouseLordResult ComputeHouseLords(const ChartInput& natal,
	int houseSys, const double* lons)
{
	HouseLordResult res;
	res.houseSys = houseSys;
	res.lifeLord = 0;
	res.lifeLordHouse = 0;
	res.lifeLordHouseCuspSign = -1;
	res.valid = false;

	double tmp[8];
	if (!lons) {
		if (!astro::TraditionalPlanetLons(astro::JulianUTOf(natal), tmp))
			return res;
		lons = tmp;
	}

	astro::ChartContext ctx = astro::BuildContext(natal, houseSys);
	if (!ctx.valid) return res;

	for (int h = 1; h <= 12; h++) {
		HouseLordRow row;
		row.house = h;
		row.cuspSign = SignIndexOf(ctx.cusp[h]);
		row.lord = SignTraditionalRuler(row.cuspSign) + 1;    /* → 1..7 对象号 */
		row.lordHouse = astro::HouseIndexOf(lons[row.lord], ctx.cusp);
		/* 原版 exprastion[c-1][i]：c=lordHouse，i=h-1（0 基宫序）。
		 * c==0 时原版下标 -1 越界 → 这里置 -1 表示"无文案可引"。 */
		row.proseIndex = (row.lordHouse >= 1) ? ((row.lordHouse - 1) * 12 + (h - 1)) : -1;
		res.rows.push_back(row);
	}

	if (!res.rows.empty()) {
		res.lifeLord = res.rows[0].lord;
		res.lifeLordHouse = res.rows[0].lordHouse;
		if (res.lifeLordHouse >= 1)
			res.lifeLordHouseCuspSign = SignIndexOf(ctx.cusp[res.lifeLordHouse]);
	}
	res.valid = true;
	return res;
}

/* ---------------- 机器文本 @0608 / JSON ---------------- */

std::wstring GetHouseLordMachineText(const ChartInput& natal, int houseSys)
{
	HouseLordResult r = ComputeHouseLords(natal, houseSys, nullptr);

	std::wstring s;
	s += L"@0608\n";
	AppendFmt(s, L"# mode: houselord\n");
	AppendFmt(s, L"# hsys=%c valid=%d lifelord=%hs lifelord_house=%d lifelord_house_sign=%hs\n",
		r.houseSys, r.valid ? 1 : 0, ObjAbbr(r.lifeLord), r.lifeLordHouse,
		r.lifeLordHouseCuspSign >= 0 ? astro::SignAbbr(r.lifeLordHouseCuspSign) : "-");
	for (size_t i = 0; i < r.rows.size(); i++) {
		const HouseLordRow& w = r.rows[i];
		AppendFmt(s, L"H %2d cusp=%hs lord=%hs lord_house=%2d prose=%d\n",
			w.house, astro::SignAbbr(w.cuspSign), ObjAbbr(w.lord),
			w.lordHouse, w.proseIndex);
	}
	return s;
}

std::string GetHouseLordJSON(const ChartInput& natal, int houseSys)
{
	HouseLordResult r = ComputeHouseLords(natal, houseSys, nullptr);

	char buf[512];
	std::string out = "{\"houselord\":{";
	snprintf(buf, sizeof(buf),
		"\"hsys\":\"%c\",\"valid\":%s,\"lifelord\":\"%s\",\"lifelord_house\":%d,"
		"\"lifelord_house_sign\":\"%s\",",
		r.houseSys, r.valid ? "true" : "false", ObjAbbr(r.lifeLord), r.lifeLordHouse,
		r.lifeLordHouseCuspSign >= 0 ? astro::SignAbbr(r.lifeLordHouseCuspSign) : "");
	out += buf;

	out += "\"rows\":[";
	for (size_t i = 0; i < r.rows.size(); i++) {
		const HouseLordRow& w = r.rows[i];
		snprintf(buf, sizeof(buf),
			"%s{\"house\":%d,\"cusp_sign\":%d,\"cusp_abbr\":\"%s\",\"lord\":\"%s\","
			"\"lord_house\":%d,\"prose_index\":%d}",
			i ? "," : "", w.house, w.cuspSign, astro::SignAbbr(w.cuspSign),
			ObjAbbr(w.lord), w.lordHouse, w.proseIndex);
		out += buf;
	}
	out += "]}}";
	return out;
}
