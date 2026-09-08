// P0/Ephemeris — 星历表（对齐 golden astrolog.cpp:44578 ChartEphemeris，
// 2026-09-08）。算法要点见 include/core/ephemtable.h 顶部注释（单一事实源）。
#include "../../include/core/ephemtable.h"
#include "../../include/core/calendar.h"    /* DayInMonth / AddDay */
#include "../../include/core/domain.h"      /* astro::JulianUT */
#include "../../include/core/planet.h"      /* CalculatePlanetSE */
#include "../../swe/swisseph/swephexp.h"     /* swe_deltat */
#include <math.h>
#include <stdio.h>
#include <string>
#include <vector>

/* golden ephemeris.cpp:75 主链实际列（详见头文件注释）。 */
static const int kEphemObjs[] = {
	oSun, oMoo, oMer, oVen, oMar, oJup, oSat, oUra, oNep, oPlu, oNoNode
};
static const int kEphemObjCount = (int)(sizeof(kEphemObjs) / sizeof(kEphemObjs[0]));

const char* EphemSignAbbr(int sign)
{
	static const char* ab[13] = {
		"??", "Ar", "Ta", "Ge", "Cn", "Le", "Vi",
		"Li", "Sc", "Sg", "Cp", "Aq", "Pi"
	};
	return (sign >= 1 && sign <= 12) ? ab[sign] : ab[0];
}

EphemerisTable ComputeEphemeris(const ChartInput& ci, int years)
{
	EphemerisTable t;
	if (years > 0) {
		t.yea1 = ci.yea;
		t.yea2 = ci.yea + years - 1;
		t.mon1 = 1;
		t.mon2 = 12;
	} else {
		t.yea1 = t.yea2 = ci.yea;
		t.mon1 = t.mon2 = ci.mon;
	}
	for (int i = 0; i < kEphemObjCount; i++)
		t.objs.push_back(kEphemObjs[i]);

	for (int yea = t.yea1; yea <= t.yea2; yea++) {
		for (int mon = t.mon1; mon <= t.mon2; mon++) {
			int daysiz = DayInMonth(mon, yea);
			for (int d = 1; d <= daysiz; d = AddDay(mon, d, yea, 1)) {
				/* 每天同一钟点：golden SetCI(mon, i, yea, ciMain.tim, ...)。 */
				double jd = astro::JulianUT(mon, d, yea, ci.tim, ci.dst, ci.zon);
				double jde = jd + swe_deltat(jd);

				EphemRow row;
				row.yea = yea; row.mon = mon; row.day = d;
				for (int k = 0; k < kEphemObjCount; k++) {
					double co[6];
					EphemEntry e;
					e.obj = kEphemObjs[k];
					if (CalculatePlanetSE(e.obj, jde, false, co)) {
						double lon = co[0];
						while (lon < 0.0)   lon += 360.0;
						while (lon >= 360.0) lon -= 360.0;
						e.lon   = lon;
						e.sign  = (int)(lon / 30.0) + 1;
						if (e.sign > 12) e.sign = 12;
						e.deg    = (int)lon - (e.sign - 1) * 30;
						e.minute = (int)((lon - floor(lon)) * 60.0);
						/* golden：cp0.vel_longitude = Deg2Rad(speed)，符号一致。 */
						e.retro  = (co[3] < 0.0);
					}
					row.entries.push_back(e);
				}
				t.rows.push_back(row);
			}
		}
	}
	return t;
}

/* ---------- 文本渲染（对齐 golden 布局） ---------- */

/* AppendFmt 已收敛至 L1 域层 astro::AppendFmt。
 * 历史教训：此处曾有 5 份完全相同的副本且各自漏带 <stdarg.h>，
 * MinGW 因传递包含掩盖、GCC/Linux 直接编译失败（流水线 #55~#61）。
 * 详见 include/core/domain.h 注释——需要格式化一律用 astro::AppendFmt。 */
using astro::AppendFmt;

/* 列头：golden `  %s%c%c%c%c` + PrintTab(' ',1) → 每列固定 7 字符
 * （2 空格 + 4 字符名 + 1 空格），与数据列 7 字符同宽，便于定宽切片对拍。
 * 名称取 tObjShortName 前 4 字符 → Sun/Moon/Merc/.../NoNo。 */
static void AppendObjName(std::wstring& s, int obj)
{
	const char* nm = tObjShortName[obj];   /* planet.h 已 extern 声明 */
	wchar_t four[5] = { L' ', L' ', L' ', L' ', 0 };
	for (int i = 0; i < 4 && nm[i]; i++)
		four[i] = (wchar_t)nm[i];
	s += L"  ";
	s += std::wstring(four, 4);
	s += L' ';
}

std::wstring GetEphemerisText(const ChartInput& ci, int years)
{
	EphemerisTable t = ComputeEphemeris(ci, years);
	std::wstring s;
	int lastYea = -1, lastMon = -1;
	for (size_t r = 0; r < t.rows.size(); r++) {
		const EphemRow& row = t.rows[r];
		if (row.yea != lastYea || row.mon != lastMon) {
			s += L"Mo/Dy/Yr";
			for (int k = 0; k < (int)t.objs.size(); k++)
				AppendObjName(s, t.objs[k]);
			s += L'\n';
			lastYea = row.yea; lastMon = row.mon;
		}
		AppendFmt(s, L"%2d/%2d/%02d ", row.mon, row.day, row.yea % 100);
		for (size_t k = 0; k < row.entries.size(); k++) {
			const EphemEntry& e = row.entries[k];
			AppendFmt(s, L"%2d", e.deg);
			{   /* 2 字符星座缩写：手工转宽字符，避免 %hs 平台差异 */
				const char* ab = EphemSignAbbr(e.sign);
				s += (wchar_t)ab[0];
				s += (wchar_t)ab[1];
			}
			AppendFmt(s, L"%02d", e.minute);
			s += e.retro ? L'.' : L' ';
		}
		s += L'\n';
	}
	return s;
}

std::string GetEphemerisJSON(const ChartInput& ci, int years)
{
	EphemerisTable t = ComputeEphemeris(ci, years);
	char buf[256];
	std::string out = "{\"ephemeris\":{";
	snprintf(buf, sizeof(buf),
		"\"from\":{\"y\":%d,\"m\":%d},\"to\":{\"y\":%d,\"m\":%d},\"rows\":[",
		t.yea1, t.mon1, t.yea2, t.mon2);
	out += buf;
	for (size_t r = 0; r < t.rows.size(); r++) {
		const EphemRow& row = t.rows[r];
		snprintf(buf, sizeof(buf),
			"%s{\"date\":\"%d-%02d-%02d\",\"pos\":[",
			(r ? "," : ""), row.yea, row.mon, row.day);
		out += buf;
		for (size_t k = 0; k < row.entries.size(); k++) {
			const EphemEntry& e = row.entries[k];
			snprintf(buf, sizeof(buf),
				"%s{\"obj\":%d,\"lon\":%.6f,\"sign\":%d,\"deg\":%d,\"min\":%d,"
				"\"retro\":%s}",
				(k ? "," : ""), e.obj, e.lon, e.sign, e.deg, e.minute,
				e.retro ? "true" : "false");
			out += buf;
		}
		out += "]}";
	}
	out += "]}}";
	return out;
}
