// P2 次级盘型第八片 —— 印度占星 Jyotish（golden gJyotish=41，@0618）。
// 实现与侦察档案见 include/core/jyotish.h。
//
// 与 --midpoint-list 同口径：纯读取主盘 cp0.longitude / vel_longitude，
// 不驱动引擎、不改写全局态，退出无任何副作用。
#include "../../include/core/jyotish.h"
#include "../../include/core/planet.h"        /* oAsc / oSun..oSat / oNoNode / oSoNode */
#include "../../include/core/domain.h"        /* astro::AppendFmt（全仓唯一实现） */
#include "../../include/models/chart_data.h"  /* CP */
#include "../../include/models/settings.h"    /* US / IS */
#include "../../include/utils/utils.h"        /* Mod / RFract / AppendFmt */
#include <math.h>
#include <stdio.h>
#include <string>
#include <vector>

using astro::AppendFmt;

/* 引擎全局态（同 core/midpoint_list.cpp）。 */
extern CP  cp0;
extern US  us;
extern IS  is;

namespace {

/* ── golden 名表（逐字照抄 astrolog.cpp:33866-33872，勿改拼写）── */
const wchar_t* kRashiNames[12] = {
	L"Mesha", L"Vrishabha", L"Mithuna", L"Karka", L"Simha", L"Kanya",
	L"Tula", L"Vrishchika", L"Dhanur", L"Makar", L"Kumbha", L"Mina"
};
const wchar_t* kNakshNames[27] = {
	L"Ashvini", L"Bharani", L"Krittika", L"Rohini", L"Mrigasira", L"Ardra",
	L"Punarvasu", L"Pushya", L"Ashlesha", L"Magha", L"Purva Phalguni",
	L"Uttara Phalguni", L"Hasta", L"Chitra", L"Swati", L"Vishakha",
	L"Anuradha", L"Jyeshta", L"Mula", L"Purvashadha", L"Uttarashadha",
	L"Shravana", L"Dhanishta", L"Shatabishak", L"Purva Bhadra",
	L"Uttara Bhadra", L"Revati"
};
const wchar_t* kGrahaNames[10] = {
	L"Lagna", L"Surya", L"Chandra", L"Mangala", L"Budha",
	L"Gulu", L"Shukra", L"Shani", L"Rahu", L"Ketu"
};

/* 19 档分盘（golden astrolog.cpp:521）+ 分盘名（DisplayJyotish 标题分支）。 */
const int kDivs[19] = { 1,2,3,4,7,9,10,12,16,20,24,27,30,40,45,60,1,1,1 };
const wchar_t* kOrdinalNames[19] = {
	L"Janma", L"Hora", L"Drekkana", L"Chaturthamsha", L"Saptamsha",
	L"Navamsha", L"Dasamsha", L"Dvadasamsha", L"Shodasamsha", L"Vimshamsha",
	L"Siddhamsha", L"Bhamsha", L"Trimshamsha", L"Khavedamsha", L"Akshvedamsha",
	L"Shashtiamsha", L"Chalit", L"ChandraLagna", L"SuryaLagna"
};

/* golden 对象号：七政 + 节点（slot → cp0 对象）。 */
int grahaObj(int slot)
{
	switch (slot) {
	case 0: return oAsc;
	case 1: return 1;  /* oSun */
	case 2: return 2;  /* oMoo */
	case 3: return 5;  /* oMar —— slot 3..6 按古典七政序重排 */
	case 4: return 3;  /* oMer */
	case 5: return 6;  /* oJup */
	case 6: return 4;  /* oVen */
	case 7: return 7;  /* oSat */
	case 8: return oNoNode;  /* 16，Rahu = North Node */
	case 9: return oSoNode;  /* 17，Ketu = South Node */
	}
	return oAsc;
}

} /* namespace */

JyotishResult ComputeJyotish(int ordinal)
{
	JyotishResult r;
	r.valid = false;
	r.ordinal = ordinal;
	r.division = 0;
	r.ordinalName = L"";
	for (int i = 0; i < 10; i++) {
		r.grahas[i].slot = i;
		r.grahas[i].lon = 0.0;
		r.grahas[i].ret = 0;
		r.grahas[i].rashiIndex = 0;
		r.grahas[i].degInSign = 0;
		r.grahas[i].arcmin = 0;
		r.grahas[i].nakshatraIndex = 0;
	}

	if (ordinal < 0 || ordinal > 18)
		return r;   /* 防御性空返回（合法输入行为不变） */
	r.division = kDivs[ordinal];
	r.ordinalName = kOrdinalNames[ordinal];

	/* posio 填充（golden :60128-60170 单源收敛）。
	 * slot 1..7 先直拷再重排 3..6（原版两步的净效果），ret 同步。 */
	for (int slot = 0; slot < 10; slot++) {
		int obj = grahaObj(slot);
		JyotishGraha& g = r.grahas[slot];
		g.lon = cp0.longitude[obj];
		g.ret = (slot == 0) ? 0 : (cp0.vel_longitude[obj] < 0.0 ? 1 : 0);

		/* 显示舍入（golden 33900，与 astrolog.cpp:930 同款）。 */
		double d = g.lon;
		double deg = Mod(d + (is.fSeconds ? 0.5 / 60.0 / 60.0 : 0.5 / 60.0));
		int sign = (int)deg / 30;
		g.rashiIndex = sign % 12;
		g.degInSign = (int)deg - sign * 30;
		g.arcmin = (int)(RFract(deg) * 60.0);

		/* Nakshatra 用原始 d 截断（d/13°20'）。 */
		int nak = (int)((d * 3.0) / 40.0);
		if (nak < 0) nak = 0;
		if (nak > 26) nak = 26;
		g.nakshatraIndex = nak;
	}

	r.valid = true;
	return r;
}

/* ── @0618 机读块 ──────────────────────────────────────────────────
 * TSV：slot name lon rashi_idx rashi_name deg_in_sign arcmin ret nak_idx nak_name
 * 显示标记三态（slot/ret → R/D/空白）走 ret_kind 列（0=空白 1=R 2=D），
 * 机读不打印装饰列；形态由 unit_jyotish 锁。 */
ASTROLOG32_API std::wstring GetJyotishMachineText(int ordinal)
{
	JyotishResult r = ComputeJyotish(ordinal);
	std::wstring w;
	w += L"@0618\n";
	w += L"# jyotish (golden gJyotish=41; 10 graha x rashi x nakshatra)\n";
	AppendFmt(w, L"# ordinal=%d division=%d name=%ls rows=%d\n",
	          r.ordinal, r.division, r.valid ? r.ordinalName : L"invalid",
	          r.valid ? 10 : 0);
	if (!r.valid)
		return w;
	w += L"# slot\tname\tlon\trashi_idx\trashi_name\tdeg_in_sign\tarcmin\tret\tnak_idx\tnak_name\n";
	for (int i = 0; i < 10; i++) {
		const JyotishGraha& g = r.grahas[i];
		AppendFmt(w, L"%d\t%ls\t%.9f\t%d\t%ls\t%d\t%d\t%d\t%d\t%ls\n",
		          g.slot, kGrahaNames[g.slot], g.lon,
		          g.rashiIndex, kRashiNames[g.rashiIndex],
		          g.degInSign, g.arcmin, g.ret,
		          g.nakshatraIndex, kNakshNames[g.nakshatraIndex]);
	}
	return w;
}

ASTROLOG32_API std::string GetJyotishJSON(int ordinal)
{
	JyotishResult r = ComputeJyotish(ordinal);
	std::string out = "{\"jyotish\":{";
	if (!r.valid) {
		out += "\"valid\":false}}";
		return out;
	}
	char buf[512];
	snprintf(buf, sizeof(buf), "\"valid\":true,\"ordinal\":%d,\"division\":%d,"
		"\"name\":\"%ls\",\"grahas\":[", r.ordinal, r.division, r.ordinalName);
	out += buf;
	for (int i = 0; i < 10; i++) {
		const JyotishGraha& g = r.grahas[i];
		/* 名表全 ASCII，直接窄化拼接（无 UTF-8 转换风险）。 */
		char name[32], rashi[32], nak[64];
		size_t j = 0;
		for (; j < sizeof(name) - 1 && kGrahaNames[g.slot][j]; j++) name[j] = (char)kGrahaNames[g.slot][j];
		name[j] = 0;
		for (j = 0; j < sizeof(rashi) - 1 && kRashiNames[g.rashiIndex][j]; j++) rashi[j] = (char)kRashiNames[g.rashiIndex][j];
		rashi[j] = 0;
		for (j = 0; j < sizeof(nak) - 1 && kNakshNames[g.nakshatraIndex][j]; j++) nak[j] = (char)kNakshNames[g.nakshatraIndex][j];
		nak[j] = 0;
		snprintf(buf, sizeof(buf),
			"%s{\"slot\":%d,\"name\":\"%s\",\"lon\":%.9f,\"rashiIndex\":%d,"
			"\"rashi\":\"%s\",\"degInSign\":%d,\"arcmin\":%d,\"retro\":%s,"
			"\"nakshatraIndex\":%d,\"nakshatra\":\"%s\"}",
			i ? "," : "", g.slot, name, g.lon, g.rashiIndex, rashi,
			g.degInSign, g.arcmin, g.ret ? "true" : "false",
			g.nakshatraIndex, nak);
		out += buf;
	}
	out += "]}}";
	return out;
}
