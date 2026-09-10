// P3-G 黄道释放 Zodiacal Releasing（对齐 golden newChart.h:22374 class ZodRelL1
// + astrolog.cpp:39708 ChartZodRel，2026-09-10）。
// 算法要点见 include/core/zodrel.h 顶部注释（单一事实源，此处不复述）。
#include "../../include/core/zodrel.h"
#include "../../include/core/daybirth.h"     /* astro::IsGregorianDate */
#include "../../include/core/domain.h"       /* astro::AppendFmt */
#include "../../include/utils/utils.h"       /* DegMin2DecDeg */
#include "../../swe/swisseph/swephexp.h"
#include <math.h>
#include <stdio.h>
#include <string>
#include <vector>

/* AppendFmt 已收敛至 L1 域层 astro::AppendFmt（2026-09-08 修复 CI 构建事故时
 * 统一；各 L2 模块禁止再自带副本）。 */
using astro::AppendFmt;

/* 原版 zrsA[120] 固定数组上限。本实现用 vector 存储，此处仅作安全护栏
 * （不是算法的一部分）：极端配置（如起始 Cap/Aqu，单段 ~45 条 L2）在原版
 * 会越界写。达到上限即停，避免 UB。 */
#define ZODREL_MAX_ROWS 120

static const char* kZodSign[12] = {
	"Ari", "Tau", "Gem", "Cnc", "Leo", "Vir",
	"Lib", "Sco", "Sgr", "Cap", "Aqr", "Psc"
};

const char* ZodRelSignAbbr(int sign)
{
	if (sign < 0 || sign > 11) return "?";
	return kZodSign[sign];
}

ZodRelResult ComputeZodRel(const ChartInput& natal, int sign, int period,
	bool egyptian, bool cap27)
{
	ZodRelResult res;
	res.startSign = ((sign % 12) + 12) % 12;   /* options.ZodRelsign */
	res.periods1 = period;                      /* options.ZodRelperiod */
	res.egyptian = egyptian;
	res.cap27 = cap27;
	res.birthYear = natal.yea;
	res.birthMon = natal.mon;
	res.birthDay = natal.day;

	/* 年长：埃及年 360 / 回归年 365.25（options.zregyptian） */
	const double daysperyear = egyptian ? 360.0 : 365.25;

	/* 星座年限（= 星座守护星的七政年限）；zr27cap → 土星 27 年上限变体 */
	int planper[12] = { 15, 8, 20, 25, 19, 20, 8, 15, 12, 30, 30, 12 };
	planper[9] = cap27 ? 27 : 30;

	/* 出生时分（原版 jut = DegMin2DecDeg(tim) + 0.5/3600 后取整） */
	double jut = DegMin2DecDeg(natal.tim) + 0.5 / 3600.0;
	int bHour = (int)jut;
	int bMin  = (int)fmod(jut * 60.0, 60.0);

	int sign1 = res.startSign;
	int cy = natal.yea, cm = natal.mon, cd = natal.day;

	int period2 = 0;
	bool go = true;
	while (go) {
		/* 达到 L1 段数即止（原版：ZodRelperiod == period2 → break） */
		if (res.periods1 == period2) break;

		/* ── L1 段 ── */
		ZodRelPeriod p;
		p.sign = sign1; p.level = 1;
		p.y = cy; p.m = cm; p.d = cd;
		p.hour = bHour; p.min = bMin; p.lb = false;
		res.periods.push_back(p);

		/* ── L2 子段：自本段起点重新推进 ── */
		int sy = cy, sm = cm, sd = cd;
		int signsub = sign1;
		bool gosub = true, lb = false, waslb = false;
		int months = 0;

		while (gosub) {
			double diff = (daysperyear / 12.0) * (double)planper[signsub];
			bool greg = astro::IsGregorianDate(sy, sm, sd);
			double t1 = 0;
			double d1 = swe_julday(sy, sm, sd, 0.0, greg ? SE_GREG_CAL : SE_JUL_CAL) + diff;
			swe_revjul(d1, greg ? SE_GREG_CAL : SE_JUL_CAL, &sy, &sm, &sd, &t1);

			months += planper[signsub];
			if (months / 12.0 > (double)planper[sign1]) break;   /* 覆盖满 L1 段长即停 */

			int signsubid = signsub + 1;
			if (signsubid > 11) signsubid = 0;

			if (!waslb && sign1 == signsubid) {
				/* LB（Lord Bound）：回到段首星座 → 跳对宫，每段最多一次 */
				signsub += 6;
				if (signsub >= 12) signsub -= 12;
				lb = true;
				signsubid = signsub + 1;
				/* 护栏：原版此处未回绕（signsub=11 → signsubid=12 越界，UB），
				 * 例如起始 Libra 段会触发。这里按 mod 12 取确定值。 */
				if (signsubid > 11) signsubid -= 12;
				waslb = true;
			} else {
				lb = false;
			}

			ZodRelPeriod sp;
			sp.sign = signsubid; sp.level = 2;
			sp.y = sy; sp.m = sm; sp.d = sd;
			sp.hour = bHour; sp.min = bMin; sp.lb = lb;
			res.periods.push_back(sp);

			if ((int)res.periods.size() >= ZODREL_MAX_ROWS) { gosub = false; go = false; break; }

			signsub = signsub + 1;
			if (signsub > 11) signsub = 0;
		}

		/* ── L1 推进：段长 = daysperyear × planper[sign1] ── */
		period2 += 1;
		double diff = daysperyear * (double)planper[sign1];
		bool greg = astro::IsGregorianDate(cy, cm, cd);
		double t1 = 0;
		double d1 = swe_julday(cy, cm, cd, 0.0, greg ? SE_GREG_CAL : SE_JUL_CAL) + diff;
		swe_revjul(d1, greg ? SE_GREG_CAL : SE_JUL_CAL, &cy, &cm, &cd, &t1);

		if (cy - natal.yea > 10000) go = false;   /* 原版安全护栏，防死循环 */
		waslb = false;

		sign1 = sign1 + 1;
		if (sign1 > 11) sign1 = 0;
	}

	return res;
}

std::wstring GetZodRelMachineText(const ChartInput& natal, int sign, int period,
	bool egyptian, bool cap27)
{
	ZodRelResult r = ComputeZodRel(natal, sign, period, egyptian, cap27);

	std::wstring s;
	s += L"@0606\n";
	AppendFmt(s, L"# mode: zodrel\n");
	AppendFmt(s, L"# start_sign=%d(%hs) periods=%d yearlen=%hs cap27=%d birth=%04d.%02d.%02d\n",
		r.startSign, ZodRelSignAbbr(r.startSign), r.periods1,
		r.egyptian ? "360" : "365.25", r.cap27 ? 1 : 0,
		r.birthYear, r.birthMon, r.birthDay);
	for (size_t i = 0; i < r.periods.size(); i++) {
		const ZodRelPeriod& p = r.periods[i];
		AppendFmt(s, L"Z %d L%d sign=%hs date=%04d.%02d.%02d lb=%d\n",
			(int)i, p.level, ZodRelSignAbbr(p.sign), p.y, p.m, p.d, p.lb ? 1 : 0);
	}
	return s;
}

std::string GetZodRelJSON(const ChartInput& natal, int sign, int period,
	bool egyptian, bool cap27)
{
	ZodRelResult r = ComputeZodRel(natal, sign, period, egyptian, cap27);

	char buf[512];
	std::string out = "{\"zodrel\":{";
	snprintf(buf, sizeof(buf),
		"\"start_sign\":%d,\"start_sign_abbr\":\"%s\",\"periods\":%d,"
		"\"yearlen\":%s,\"egyptian\":%s,\"cap27\":%s,\"birth\":\"%04d.%02d.%02d\",",
		r.startSign, ZodRelSignAbbr(r.startSign), r.periods1,
		r.egyptian ? "360" : "365.25",
		r.egyptian ? "true" : "false", r.cap27 ? "true" : "false",
		r.birthYear, r.birthMon, r.birthDay);
	out += buf;

	out += "\"rows\":[";
	for (size_t i = 0; i < r.periods.size(); i++) {
		const ZodRelPeriod& p = r.periods[i];
		snprintf(buf, sizeof(buf),
			"%s{\"index\":%d,\"level\":%d,\"sign\":%d,\"abbr\":\"%s\","
			"\"date\":\"%04d.%02d.%02d\",\"lb\":%s}",
			i ? "," : "", (int)i, p.level, p.sign, ZodRelSignAbbr(p.sign),
			p.y, p.m, p.d, p.lb ? "true" : "false");
		out += buf;
	}
	out += "]}}";
	return out;
}
