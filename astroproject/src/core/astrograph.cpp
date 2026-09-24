// P2 次级盘型第六片 —— 星体关系图 / Astro-Graph（对齐 golden astrolog.cpp:40830
// ChartAstroGraph，2026-09-24）。算法要点 / 行选 / NUL 截断怪癖 / `-L0` 挂账
// 全部见 include/core/astrograph.h 顶部注释（单一事实源），本文件只放实现。
#include "../../include/core/astrograph.h"
#include "../../include/core/planet.h"       /* tObjShortName / ignore1 / objects_t */
#include "../../include/models/chart_data.h" /* CP / CI */
#include "../../include/models/settings.h"   /* US / IS */
#include "../../include/utils/utils.h"       /* CoorXform / Mod / Deg2Rad / Rad2Deg /
                                              * rPi / rLarge / FThing / Tropical /
                                              * DegMin2DecDeg / NUMBER_OBJECTS */

#include <math.h>
#include <stdio.h>
#include <string.h>

/* 引擎全局态（同 core/horizon.cpp 的取用方式）。 */
extern CP  cp0;             /* cp0.longitude / cp0.latitude：主盘黄经/黄纬（度） */
extern CI  ciMain;          /* ciMain.lon（DegMin 编码，西正） */
extern US  us;
extern IS  is;
extern byte ignore1[];      /* 原版 ignore[]（core/planet.cpp:27） */

/* ── 短名 → 数组，语义等价原版 `%c%c%c`（含 NUL 截断怪癖）───────────────
 * ★★ `_swprintf(sz, L"  %c%c%c", chObj3(i))` 在短名不足 3 字符时，第 3 个
 *    `%c` 取到的是字符串结尾的 `L'\0'` —— 该 NUL 被**当作字符写进缓冲**，
 *    于是输出串在此提前终止：实际只有 **4 字符**（2 空格 + 2 字符），而不是
 *    5 字符。默认态第 27 列对象 117 的短名恰好是 `"10"` ⇒ 表头该列输出
 *    `"  10"`（golden 实测，2026-09-24）。
 * 注意 `"###"` 行不受影响（那是固定字面量），列数仍按对象数计。 */
void AstrographObjName3(int obj, wchar_t out[4])
{
	const char* nm = (obj >= 0 && obj < NUMBER_OBJECTS) ? tObjShortName[obj] : "";
	int n = 0;
	while (n < 3 && nm[n] != '\0')
		n++;
	for (int i = 0; i < n; i++)
		out[i] = (wchar_t)(unsigned char)nm[i];
	out[n] = 0;
}

/* ── 纯函数核心 ──────────────────────────────────────────────────────── */
AstrographResult ComputeAstrograph(const int* objs, int nObj,
	const double* lonDeg, const double* latDeg, const AstrographParams& p)
{
	AstrographResult r;
	if (!objs || nObj <= 0 || !lonDeg || !latDeg)
		return r;
	if (p.step <= 0)
		return r;

	/* ① 黄道 → 赤道（Tropical 岁差修正 + EclToEqu），与 orbital 同款。
	 *    golden 对整个 [0..tot] 中 `!ignore[i] || i == oMC` 者做；本实现只对
	 *    **需要**的对象做（objs ∪ {oMC}），结果等价。 */
	double planet1[NUMBER_OBJECTS], planet2[NUMBER_OBJECTS];
	bool   prepped[NUMBER_OBJECTS];
	for (int i = 0; i < NUMBER_OBJECTS; i++)
		prepped[i] = false;

	auto prep = [&](int i) {
		if (i < 0 || i >= NUMBER_OBJECTS || prepped[i])
			return;
		prepped[i] = true;
		double lon = (i == oMC) ? p.mcLongitudeDeg : lonDeg[i];
		/* 等价 utils.h 的 Tropical 宏：(deg − is.rSid + us.rSiderealCorrection) */
		planet1[i] = Deg2Rad(lon - p.sidOffsetDeg + p.sidCorrDeg);
		planet2[i] = Deg2Rad(latDeg[i]);
		CoorXform(&planet1[i], &planet2[i], p.obliquityRad);   /* = EclToEqu 宏 */
	};

	for (int k = 0; k < nObj; k++)
		prep(objs[k]);
	prep(oMC);          /* oMC 可能不在列里（FThing 为假），但线位计算需要它 */

	/* ② 地理基经度归一（原版 `if (lo < 0.0) lo += 360.0;`）。 */
	double lo = p.geoWestLonDeg;
	if (lo < 0.0)
		lo += 360.0;

	/* ③ 三条线位（MC / IC / Zenith）。 */
	r.cols.reserve((size_t)nObj);
	for (int k = 0; k < nObj; k++) {
		int i = objs[k];
		AstrographCol c;
		c.obj = i;

		double x = 0.0;
		if (prepped[oMC] && prepped[i]) {
			x = planet1[oMC] - planet1[i];
			if (x < 0.0)     x += 2.0 * rPi;
			if (x > rPi)     x -= 2.0 * rPi;
		}
		double z = lo + Rad2Deg(x);
		if (z > 180.0)
			z -= 360.0;
		c.mc = z;

		z = c.mc + 180.0;
		if (z > 180.0)
			z -= 360.0;
		c.ic = z;

		c.zenith = Rad2Deg(planet2[i]);
		r.cols.push_back(c);
	}

	/* ④ 纬度扫描：j = +80 .. −80，步长 step；每个 j 出 Asc/Dsc 两行。 */
	double longm = 0.0;
	if (prepped[oMC])
		longm = Deg2Rad(Mod(Rad2Deg(planet1[oMC]) + lo));

	/* 直角 = utils.h 的 rPiHalf 宏（= rPi/2.0），直接用宏，勿声明同名局部量。 */
	for (int j = 80; j >= -80; j -= p.step) {
		AstrographLatRow row;
		row.lat = j;
		row.asc.assign((size_t)nObj, rLarge);
		row.dsc.assign((size_t)nObj, rLarge);

		double adSave[NUMBER_OBJECTS];   /* 原版借用 cp2.vel_longitude 存 ad */
		for (int i = 0; i < NUMBER_OBJECTS; i++)
			adSave[i] = rLarge;

		const double jRad = Deg2Rad((double)j);
		for (int k = 0; k < nObj; k++) {
			int i = objs[k];
			if (!prepped[i])
				continue;
			double ad = tan(planet2[i]) * tan(jRad);
			if (ad * ad > 1.0) {
				/* 原版：`as1[i] = ds1[i] = cp2.vel_longitude[i] = rLarge;`
				 * 该对象本行两处都打 " --- "。 */
				row.asc[(size_t)k] = rLarge;
				row.dsc[(size_t)k] = rLarge;
				adSave[i] = rLarge;
				continue;
			}
			ad = asin(ad);
			double oa = planet1[i] - ad;
			if (oa < 0.0)
				oa += 2.0 * rPi;
			double am = oa - rPiHalf;
			if (am < 0.0)
				am += 2.0 * rPi;
			double z = longm - am;
			if (z < 0.0)
				z += 2.0 * rPi;
			if (z > rPi)
				z -= 2.0 * rPi;
			row.asc[(size_t)k] = Rad2Deg(z);
			adSave[i] = ad;          /* 供 Dsc 行复用 */
		}

		for (int k = 0; k < nObj; k++) {
			int i = objs[k];
			if (!prepped[i])
				continue;
			double ad = adSave[i];
			if (ad == rLarge) {
				row.dsc[(size_t)k] = rLarge;
				continue;
			}
			double od = planet1[i] + ad;
			double dm = od + rPiHalf;
			double z = longm - dm;
			if (z < 0.0)
				z += 2.0 * rPi;
			if (z > rPi)
				z -= 2.0 * rPi;
			row.dsc[(size_t)k] = Rad2Deg(z);
		}
		r.lats.push_back(row);
	}
	return r;
}

/* ── 行选：忠实照抄原版打印循环 `i = 1..cObj; if (!ignore[i] && FThing(i))` ── */
static void CollectAstrographObjs(std::vector<int>& objs)
{
	for (int i = 1; i <= cObj; i++) {
		if (ignore1[i])
			continue;
		if (!FThing(i))
			continue;
		objs.push_back(i);
	}
}

/* 取当前盘参数 + 列集合（算盘后调用）。 */
static AstrographResult AstrographFromEngineImpl(int step)
{
	std::vector<int> objs;
	CollectAstrographObjs(objs);

	AstrographParams p;
	p.step           = step;
	p.obliquityRad   = is.rObliquity;
	p.sidOffsetDeg   = is.rSid;
	p.sidCorrDeg     = us.rSiderealCorrection;
	p.mcLongitudeDeg = is.MC;
	/* ★ ciMain.lon 是 **DegMin 编码**（整数部=度、小数部×100=分），与原版
	 *   `ConsoleInput`→`ciMain` 同构（core/horizon.cpp 同款处置）。 */
	p.geoWestLonDeg  = DegMin2DecDeg(ciMain.lon);

	return ComputeAstrograph(objs.empty() ? nullptr : &objs[0], (int)objs.size(),
		cp0.longitude, cp0.latitude, p);
}

AstrographResult AstrographFromEngine(int step)
{
	return AstrographFromEngineImpl(step);
}

/* ── 机器文本 @0615（供 astrolog32-cli --astrograph 与金样对拍）────────────
 * 表体**逐字节等于** golden `-L -os` 的输出行；本仓额外加 `@0615` 与 `#`
 * 元数据行（对拍器按 `#` 剥除，不影响逐行比对）。 */
ASTROLOG32_API std::wstring GetAstrographMachineText(int step)
{
	AstrographResult r = AstrographFromEngineImpl(step);
	wchar_t wb[256];
	std::wstring w;

	w += L"@0615\n";
	w += L"# astro-graph (MC/IC/Zenith + Asc/Dsc latitude lines; golden -L)\n";
	swprintf(wb, sizeof(wb) / sizeof(wb[0]),
		L"# step=%d cols=%d lat_rows=%d\n",
		step, (int)r.cols.size(), (int)r.lats.size());
	w += wb;

	/* 表头：Object : + 各列（"  " + 至多 3 字符，含 NUL 截断/2 字符名 4 列宽）。 */
	w += L"Object :";
	for (size_t k = 0; k < r.cols.size(); k++) {
		wchar_t nm[4];
		AstrographObjName3(r.cols[k].obj, nm);
		w += L"  ";
		w += nm;
	}
	w += L"\n-------:";
	for (size_t k = 0; k < r.cols.size(); k++)
		w += L"  ###";

	/* 三线位行；格式 `%3.0f%c `（整数度 + e/w | s/n）。 */
	w += L"\nMidheav: ";
	for (size_t k = 0; k < r.cols.size(); k++)
	{
		double z = r.cols[k].mc;
		swprintf(wb, sizeof(wb) / sizeof(wb[0]), L"%3.0f%lc ",
			fabs(z), (wint_t)(z < 0.0 ? L'e' : L'w'));
		w += wb;
	}
	w += L"\nNadir  : ";
	for (size_t k = 0; k < r.cols.size(); k++)
	{
		double z = r.cols[k].ic;
		swprintf(wb, sizeof(wb) / sizeof(wb[0]), L"%3.0f%lc ",
			fabs(z), (wint_t)(z < 0.0 ? L'e' : L'w'));
		w += wb;
	}
	w += L"\nZenith : ";
	for (size_t k = 0; k < r.cols.size(); k++)
	{
		double y = r.cols[k].zenith;
		swprintf(wb, sizeof(wb) / sizeof(wb[0]), L"%3.0f%lc ",
			fabs(y), (wint_t)(y < 0.0 ? L's' : L'n'));
		w += wb;
	}
	w += L"\n\n";          /* 原版 PrintL2() */

	/* 纬度行：每 j 一行 Asc + 一行 Dsc（Dsc 行自带前置换行）。 */
	for (size_t j = 0; j < r.lats.size(); j++) {
		const AstrographLatRow& row = r.lats[j];
		wchar_t lb[32];
		swprintf(lb, sizeof(lb) / sizeof(lb[0]), L"Asc@%2d%lc: ",
			row.lat >= 0 ? row.lat : -row.lat,
			(wint_t)(row.lat < 0 ? L's' : L'n'));
		w += lb;
		for (size_t k = 0; k < row.asc.size(); k++) {
			if (row.asc[k] == rLarge)
				w += L" --- ";
			else
			{
				swprintf(wb, sizeof(wb) / sizeof(wb[0]), L"%3.0f%lc ",
					fabs(row.asc[k]), (wint_t)(row.asc[k] < 0.0 ? L'e' : L'w'));
				w += wb;
			}
		}
		swprintf(lb, sizeof(lb) / sizeof(lb[0]), L"\nDsc@%2d%lc: ",
			row.lat >= 0 ? row.lat : -row.lat,
			(wint_t)(row.lat < 0 ? L's' : L'n'));
		w += lb;
		for (size_t k = 0; k < row.dsc.size(); k++) {
			if (row.dsc[k] == rLarge)
				w += L" --- ";
			else
			{
				swprintf(wb, sizeof(wb) / sizeof(wb[0]), L"%3.0f%lc ",
					fabs(row.dsc[k]), (wint_t)(row.dsc[k] < 0.0 ? L'e' : L'w'));
				w += wb;
			}
		}
		w += L"\n";        /* 原版 PrintL() */
	}
	return w;
}

/* ── JSON 通道 ──────────────────────────────────────────────────────── */
ASTROLOG32_API std::string GetAstrographJSON(int step)
{
	AstrographResult r = AstrographFromEngineImpl(step);
	char buf[512];
	std::string s;

	s += "{\"astrograph\":{";
	snprintf(buf, sizeof(buf), "\"step\":%d,\"ncols\":%d,\"nrows\":%d,\"cols\":[",
		step, (int)r.cols.size(), (int)r.lats.size());
	s += buf;

	for (size_t k = 0; k < r.cols.size(); k++) {
		const AstrographCol& c = r.cols[k];
		wchar_t wn[4];
		char nm[4];
		AstrographObjName3(c.obj, wn);
		int n = 0;
		while (wn[n] != 0 && n < 3) {
			nm[n] = (wn[n] >= 32 && wn[n] < 127) ? (char)wn[n] : ' ';
			n++;
		}
		nm[n] = 0;
		snprintf(buf, sizeof(buf),
			"%s{\"obj\":%d,\"name\":\"%s\",\"mc\":%.9f,\"ic\":%.9f,\"zenith\":%.9f}",
			(k ? "," : ""), c.obj, nm, c.mc, c.ic, c.zenith);
		s += buf;
	}
	s += "],\"lats\":[";
	for (size_t j = 0; j < r.lats.size(); j++) {
		const AstrographLatRow& row = r.lats[j];
		snprintf(buf, sizeof(buf), "%s{\"lat\":%d,\"asc\":[", (j ? "," : ""), row.lat);
		s += buf;
		for (size_t k = 0; k < row.asc.size(); k++) {
			if (row.asc[k] == rLarge)
				snprintf(buf, sizeof(buf), "%snull", (k ? "," : ""));
			else
				snprintf(buf, sizeof(buf), "%s%.9f", (k ? "," : ""), row.asc[k]);
			s += buf;
		}
		s += "],\"dsc\":[";
		for (size_t k = 0; k < row.dsc.size(); k++) {
			if (row.dsc[k] == rLarge)
				snprintf(buf, sizeof(buf), "%snull", (k ? "," : ""));
			else
				snprintf(buf, sizeof(buf), "%s%.9f", (k ? "," : ""), row.dsc[k]);
			s += buf;
		}
		s += "]}";
	}
	s += "]}}";
	return s;
}
