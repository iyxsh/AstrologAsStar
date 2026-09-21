// P2 次级盘型第二片 —— 地平方位/高度表（对齐 golden astrolog.cpp:40433
// ChartHorizon，2026-09-21）。算法要点 / 行选条件 / 已知怪癖见
// include/core/horizon.h 顶部注释（单一事实源），本文件只放实现。
#include "../../include/core/horizon.h"
#include "../../include/core/planet.h"        /* tObjName / ignore1 / NUMBER_OBJECTS / objects_t */
#include "../../include/models/chart_data.h"  /* CP / CI */
#include "../../include/models/settings.h"    /* US / IS */
#include "../../include/utils/utils.h"        /* CoorXform / Mod / Deg2Rad / Rad2Deg /
                                               * rPi / rPiHalf / RFract / RSgn2 / cLastMoving */

#include <math.h>
#include <stdio.h>
#include <string.h>

/* 引擎全局态（同 core/orbit.cpp 的取用方式）。 */
extern CP  cp0;             /* cp0.longitude / cp0.latitude：主盘黄经/黄纬（度） */
extern CI  ciMain;          /* ciMain.lon（西正）/ ciMain.lat（北正）：度 */
extern US  us;
extern IS  is;
extern byte ignore1[];      /* 原版 ignore[]（core/planet.cpp:27） */
extern byte fEquator;       /* golden 裸全局（golden:2089 / 本仓 fixed_stars.cpp:178），恒 0 */
extern byte PolarMCflip;    /* astrolog.cpp:376 */
extern int  hRevers;        /* astrolog.cpp:375 */
extern int  starname[];     /* fixed_stars.cpp:16（仅 us.nStar != 0 时被读） */

/* 原版 #define chDeg1 ((unsigned char) 0xb0) —— 即 '°'。 */
#define kChDeg1 ((wchar_t)0xb0)

/* ── 对象名 → 8 字符定宽 ────────────────────────────────────────────────
 * 等价原版 `%-8.8s`（tObjName 前 8 字符，不足补空格）。按**实长**填充，
 * 绝不越界读串尾（见 SKILL §4.19；"North Node"→"North No"、
 * "Part Fortune"→"Part For"、"Ascendant"→"Ascendan"、"Midheaven"→"Midheave"）。 */
void HorizonObjName8(int obj, wchar_t out[9])
{
	const char* nm = (obj >= 0 && obj < NUMBER_OBJECTS) ? tObjName[obj] : "";
	int len = 0;
	while (nm && nm[len])
		len++;
	for (int i = 0; i < 8; i++)
		out[i] = (i < len) ? (wchar_t)(unsigned char)nm[i] : L' ';
	out[8] = 0;
}

/* ── 格式化：等价原版 SzAltitude（astrolog.cpp:45915）──────────────────
 * golden 的 szAlt 是**函数静态缓冲**（非可重入）；本实现改为调用方提供缓冲。 */
static void SzAltitude(double deg, wchar_t* out, int n, bool fSeconds, int nDegForm)
{
	if (nDegForm == 2) {
		/* 十进制度（MinGW 宽 printf：`%lc` 才是 wchar_t） */
		swprintf(out, (size_t)n, fSeconds ? L"%lc%9.6f" : L"%lc%6.3f",
			(wint_t)(deg < 0.0 ? L'-' : L'+'), fabs(deg));
		return;
	}
	int f = (deg < 0.0);
	deg = fabs(deg) + (fSeconds ? 0.5 / 60.0 / 60.0 : 0.5 / 60.0);
	int d = (int)deg;
	int m = (int)(RFract(deg) * 60.0);
	/* wi.chs（CJK 模式）在本仓**恒 false**（唯一赋值点被注释，src/astrolog.cpp:5166/5180）
	 * ⇒ 只实现非 chs 支；golden 的 chs 支（"%s%2d%c%02d'" + " -"/" +"）不可达。 */
	swprintf(out, (size_t)n, L"%lc%2d%lc%02d'",
		(wint_t)(f ? L'-' : L'+'), d, (wint_t)kChDeg1, m);
	if (fSeconds) {
		double s = RFract(deg) * 60.0;
		s = RFract(s) * 60.0;
		wchar_t tmp[8];
		swprintf(tmp, 8, L"%02d\"", (int)s);
		wcscat(out, tmp);   /* golden 写 &szAlt[7]（=== 串尾）⇒ 等价 */
	}
}

/* ── 格式化：等价原版 SzDegree（astrolog.cpp:45954）───────────────────
 * 宽 3 的整数度 + '°' + 2 位弧分，如 "  2°21'" / "283°42'"。 */
static void SzDegree(double deg, wchar_t* out, int n, bool fSeconds)
{
	deg = fabs(deg) + (fSeconds ? 0.5 / 60.0 / 60.0 : 0.5 / 60.0);
	int d = (int)deg;
	int m = (int)(RFract(deg) * 60.0);
	swprintf(out, (size_t)n, L"%3d%lc%02d'", d, (wint_t)kChDeg1, m);
	if (fSeconds) {
		double s = RFract(deg) * 60.0;
		s = RFract(s) * 60.0;
		wchar_t tmp[8];
		swprintf(tmp, 8, L"%02d\"", (int)s);
		wcscat(out, tmp);   /* golden 写 &szPos[7]（=== 串尾）⇒ 等价 */
	}
}

/* ── 纯函数核心 ──────────────────────────────────────────────────────── */
HorizonResult ComputeHorizon(const int* objs, int nObj,
	const double* lons, const double* lats, const HorizonParams& p)
{
	HorizonResult r;
	r.prime  = p.prime;
	r.nesw   = p.nesw;
	r.center = p.center;
	if (!objs || nObj <= 0 || !lons || !lats)
		return r;

	double lonz[NUMBER_OBJECTS], latz[NUMBER_OBJECTS];
	double azi[NUMBER_OBJECTS],  alt[NUMBER_OBJECTS];
	bool   prepped[NUMBER_OBJECTS], located[NUMBER_OBJECTS];
	for (int i = 0; i < NUMBER_OBJECTS; i++)
		prepped[i] = located[i] = false;

	/* ① 天顶坐标：黄道 → 赤道。golden 对整个 [0..tot] 做（仅 !ignore[i] 者）；
	 *    本实现只对**需要**的对象做（objs ∪ {oSun, oMoo, oMC}）——结果等价。 */
	auto prep = [&](int i) {
		if (i < 0 || i >= NUMBER_OBJECTS || prepped[i])
			return;
		prepped[i] = true;
		if (p.useEquator) {
			lonz[i] = Deg2Rad(lons[i]);
			latz[i] = Deg2Rad(lats[i]);
		} else {
			/* 等价 utils.h 的 Tropical 宏：(deg - is.rSid + us.rSiderealCorrection) */
			lonz[i] = Deg2Rad(lons[i] - p.sidOffsetDeg + p.sidCorrDeg);
			latz[i] = Deg2Rad(lats[i]);
			CoorXform(&lonz[i], &latz[i], p.obliquityRad);   /* = EclToEqu 宏 */
		}
	};

	for (int k = 0; k < nObj; k++)
		prep(objs[k]);
	prep(oSun);
	prep(oMoo);
	prep(oMC);

	/* ② MC 参考经度（golden 对**弧度**调 Mod —— 见头文件 §4；默认不触发）。 */
	double lonMC = p.mcFlip ? Mod(lonz[oMC] + rPi) : lonz[oMC];

	/* ③ 赤道 → 地平（EquToLocal 宏），再取方位/高度（度）。
	 *    对**所有已 prep 的对象**做（含 Sun/Moon，供矢量块使用）。 */
	const double latRad = Deg2Rad(p.geoLatDeg);
	for (int i = 0; i < NUMBER_OBJECTS; i++) {
		if (!prepped[i] || located[i])
			continue;
		located[i] = true;
		lonz[i] = Deg2Rad(Mod(Rad2Deg(lonMC - lonz[i] + rPiHalf)));
		if (!p.equatorLocal)
			CoorXform(&lonz[i], &latz[i], rPiHalf - latRad);   /* = EquToLocal 宏 */
		azi[i] = 360.0 - Rad2Deg(lonz[i]);
		alt[i] = Rad2Deg(latz[i]);
	}

	/* ④ -Z0：高度/方位 → 主垂圈坐标（golden 跳过 oMC）。 */
	if (p.prime) {
		for (int k = 0; k < nObj; k++) {
			int i = objs[k];
			if (i == oMC)
				continue;
			double a = Deg2Rad(azi[i]);
			double b = Deg2Rad(alt[i]);
			CoorXform(&a, &b, rPiHalf);
			azi[i] = Rad2Deg(a);
			alt[i] = Rad2Deg(b);
		}
	}

	/* ⑤ 组装行（顺序 = 传入 objs 顺序 = 原版 k 序）。 */
	r.rows.reserve((size_t)nObj);
	for (int k = 0; k < nObj; k++) {
		int i = objs[k];
		HorizonRow row;
		row.obj = i;
		row.alt = alt[i];
		row.azi = azi[i];

		/* 方位矢量：cos/sin(azi) 取绝对值小者归一（golden 40554-40569）。 */
		double sx = cos(Deg2Rad(azi[i]));
		double sy = sin(Deg2Rad(azi[i]));
		if (fabs(sx) < fabs(sy)) {
			row.vx = fabs(sx / sy);
			row.vy = 1.0;
		} else {
			row.vy = fabs(sy / sx);
			row.vx = 1.0;
		}
		row.vyDir = (sy < 0.0) ? (p.prime ? L'u' : L's') : (p.prime ? L'd' : L'n');
		row.vxDir = (sx > 0.0) ? L'e' : L'w';

		/* 相对太阳(1)/月亮(2)的矢量：方位差按 ±180 折返，高度差直减。 */
		double dSun = azi[oSun] - azi[i];
		double dMoo = azi[oMoo] - azi[i];
		row.dSunAzi = (fabs(dSun) < 180.0) ? dSun : RSgn2(dSun) * (360.0 - fabs(dSun));
		row.dSunAlt = alt[oSun] - alt[i];
		row.dMooAzi = (fabs(dMoo) < 180.0) ? dMoo : RSgn2(dMoo) * (360.0 - fabs(dMoo));
		row.dMooAlt = alt[oMoo] - alt[i];

		r.rows.push_back(row);
	}
	return r;
}

/* ── 行选：忠实照抄原版打印循环 ─────────────────────────────────────────
 * ★ 与 -S 轨道盘**不同**：这里**不判 FThing(i)**（原版该条件被注释掉），
 *   仅判 ignore[i] ⇒ oFor(19)/oAsc(22)/oMC(31) 照样出现（默认 14 行）。
 * 对象序：for (k=1..tot) i = (k<=cLastMoving) ? k : cLastMoving+starname[k-cLastMoving]；
 * tot = us.nStar ? cObj : cLastMoving（默认 us.nStar=0 ⇒ 42）。 */
static void CollectHorizonObjs(std::vector<int>& objs)
{
	int tot = us.nStar ? cObj : cLastMoving;
	for (int k = 1; k <= tot; k++) {
		int i = (k <= cLastMoving) ? k : (cLastMoving + starname[k - cLastMoving]);
		if (i < 0 || i >= NUMBER_OBJECTS)
			continue;
		if (ignore1[i])
			continue;
		objs.push_back(i);
	}
}

/* 取当前盘的参数 + 行集合（算盘后调用）。`prime` = CLI 的 -Z0 开关。 */
static HorizonResult HorizonFromEngine(bool prime)
{
	std::vector<int> objs;
	CollectHorizonObjs(objs);

	HorizonParams p;
	/* ★ ciMain.lon/lat 是 **DegMin 编码**（整数部分=度、小数部分×100=分），与原版
	 *   `ConsoleInput`→`ciMain` 同构（本仓 core/chart.cpp:88/89/249/250 同样先
	 *   DegMin2DecDeg）；golden 亦为 `DegMin2DecDeg(ciMain.lon/lat)`。勿直接当度用！ */
	p.geoLonDeg   = DegMin2DecDeg(ciMain.lon);
	p.geoLatDeg   = DegMin2DecDeg(ciMain.lat);
	p.obliquityRad= is.rObliquity;
	p.sidOffsetDeg= is.rSid;
	p.sidCorrDeg  = us.rSiderealCorrection;
	p.useEquator  = (us.fEquator != 0);
	p.prime       = prime || (us.fPrimeVert != 0);
	p.nesw        = false;                 /* fNESW：golden 裸全局，CLI 不可达，恒 0 */
	p.equatorLocal= (fEquator != 0);       /* 裸全局，恒 0 */
	p.mcFlip      = (PolarMCflip != 0) && (hRevers != 0);
	p.center      = us.objCenter;

	return ComputeHorizon(objs.empty() ? nullptr : &objs[0], (int)objs.size(),
		cp0.longitude, cp0.latitude, p);
}

/* ── 机器文本 @0611（供 astrolog32-cli --horizon / --horizon-prime 与金样对拍）
 * 表头与数据行**逐字节等于** golden `-Z -os`（或 `-Z0 -os`）的输出行；
 * 本仓额外加 `@0611` 与 `#` 元数据行（对拍器按 `#` 剥除，不影响逐行比对）。 */
ASTROLOG32_API std::wstring GetHorizonMachineText(bool prime)
{
	HorizonResult r = HorizonFromEngine(prime);
	wchar_t wb[512];
	wchar_t altbuf[40], azibuf[40];
	std::wstring w;
	const wchar_t* zf = is.fSeconds ? L" " : L"";   /* 原版 szFormat */

	w += L"@0611\n";
	w += L"# horizon (local altitude/azimuth table; golden -Z)\n";
	swprintf(wb, sizeof(wb) / sizeof(wb[0]),
		L"# prime=%d nesw=%d center=%d rows=%d\n",
		r.prime ? 1 : 0, r.nesw ? 1 : 0, r.center, (int)r.rows.size());
	w += wb;

	/* 表头 = sHorizonHdr/sHorizonHdr2（8 个 %s = szFormat，无 \n）与 sVector
	 * （"%s Vector%s%s    Moon Vector\n"）首尾相接成一行。
	 * ★ MinGW(C99) 宽 printf：`%s` 取 **char***、`%ls` 才取 wchar_t*（写 `%s` 传
	 *   wchar_t* 会只读首字节 → "Sun"→"S"）。故此处一律用 `%ls`。 */
	swprintf(wb, sizeof(wb) / sizeof(wb[0]),
		r.prime ? L"Body   %ls%lsAmplitude%ls %ls%lsPrm-Vrt%ls%ls  Azi. Vector%ls    "
		        : L"Body    %ls%lsAltitude%ls %ls%lsAzimuth%ls%ls  Azi. Vector%ls    ",
		zf, zf, zf, zf, zf, zf, zf, zf);
	w += wb;
	swprintf(wb, sizeof(wb) / sizeof(wb[0]),
		L"%ls Vector%ls%ls    Moon Vector\n",
		(r.center != oSun) ? L"Sun" : L"Earth", zf, zf);
	w += wb;

	int j = 1 + (is.fSeconds ? 1 : 0);   /* 原版 j = 1 + is.fSeconds */
	for (size_t k = 0; k < r.rows.size(); k++) {
		const HorizonRow& o = r.rows[k];
		wchar_t nm[9];
		HorizonObjName8(o.obj, nm);
		w += nm;
		w += L": ";

		SzAltitude(o.alt, altbuf, 40, is.fSeconds, us.nDegForm);
		w += altbuf;
		SzDegree(o.azi, azibuf, 40, is.fSeconds);

		swprintf(wb, sizeof(wb) / sizeof(wb[0]), L" %ls", azibuf);
		w += wb;

		swprintf(wb, sizeof(wb) / sizeof(wb[0]),
			is.fSeconds ? L" (%.3f%lc" : L" (%.2f%lc", o.vy, (wint_t)o.vyDir);
		w += wb;
		swprintf(wb, sizeof(wb) / sizeof(wb[0]),
			is.fSeconds ? L" %.2f%lc)" : L" %.2f%lc)", o.vx, (wint_t)o.vxDir);
		w += wb;

		swprintf(wb, sizeof(wb) / sizeof(wb[0]),
			L" [%*.1f%*.1f] [%*.1f%*.1f]",
			j + 5, o.dSunAzi, j + 5, o.dSunAlt, j + 5, o.dMooAzi, j + 5, o.dMooAlt);
		w += wb;
		w += L"\n";
	}
	return w;
}

/* ── JSON 通道 ──────────────────────────────────────────────────────── */
ASTROLOG32_API std::string GetHorizonJSON(bool prime)
{
	HorizonResult r = HorizonFromEngine(prime);
	char buf[1024];
	std::string s;

	s += "{\"horizon\":{";
	snprintf(buf, sizeof(buf), "\"prime\":%s,\"center\":%d,\"rows\":[",
		r.prime ? "true" : "false", r.center);
	s += buf;

	for (size_t k = 0; k < r.rows.size(); k++) {
		const HorizonRow& o = r.rows[k];
		wchar_t wn[9];
		char nm[9];
		HorizonObjName8(o.obj, wn);
		for (int i = 0; i < 8; i++)
			nm[i] = (wn[i] >= 32 && wn[i] < 127) ? (char)wn[i] : ' ';
		int end = 8;
		while (end > 0 && nm[end - 1] == ' ')
			end--;
		nm[end] = 0;

		snprintf(buf, sizeof(buf),
			"%s{\"obj\":%d,\"name\":\"%s\",\"alt\":%.9f,\"azi\":%.9f,"
			"\"v_y\":%.9f,\"v_x\":%.9f,\"v_y_dir\":\"%c\",\"v_x_dir\":\"%c\","
			"\"sun_azi\":%.9f,\"sun_alt\":%.9f,\"moo_azi\":%.9f,\"moo_alt\":%.9f}",
			(k ? "," : ""), o.obj, nm, o.alt, o.azi,
			o.vy, o.vx, (char)o.vyDir, (char)o.vxDir,
			o.dSunAzi, o.dSunAlt, o.dMooAzi, o.dMooAlt);
		s += buf;
	}
	s += "]}}";
	return s;
}
