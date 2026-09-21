// P2 次级盘型第三片 —— Gauquelin 36 扇区表（对齐 golden astrolog.cpp:40655
// `ChartSector` + :21039 `CastSectors` + :43155 `EclToHorizon`，2026-09-21）。
// 算法/怪癖见 include/core/sector.h 顶部注释（单一事实源）。本文件只放实现。
//
// ★ 与 -S/-Z 不同：本模块**不是纯函数**，它驱动引擎（默认 192× CastChart）
//   并临时改写全局 cp0 / cp1 / cp2 / ciCore / ignore1[] / us.*，退出前全部还原
//   （等价原版末尾 `CastChart(TRUE)` + ignore 快照还原）。
#include "../../include/core/sector.h"
#include "../../include/core/planet.h"        /* tObjShortName / ignore1 / NUMBER_OBJECTS / o* */
#include "../../include/core/houses.h"        /* cHousePlacidus */
#include "../../include/models/chart_data.h"  /* CP / CI */
#include "../../include/models/settings.h"    /* US / IS */
#include "../../include/utils/utils.h"        /* CoorXform / Mod / Deg2Rad / Rad2Deg /
                                               * rPi / rPiHalf / FThing / FIgnore / FObject /
                                               * MinDifference / MinDistance / DegMin2DecDeg /
                                               * DecDeg2DegMin / cObj / uranLo / uranHi */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>

/* 引擎全局态（同 core/orbit.cpp / horizon.cpp 的取用方式）。 */
extern CP  cp0, cp1, cp2;     /* cp0.longitude/latitude/vel_longitude/house_no：主盘 */
extern CI  ciMain, ciCore;   /* ciMain.lon/lat/tim 为 DegMin 编码（西正/北正/小时） */
extern US  us;
extern IS  is;
extern byte ignore1[];       /* 原版 ignore[]（core/planet.cpp） */
extern byte PolarMCflip;     /* astrolog.cpp:376 */
extern const char* tObjShortName[];
extern double CastChart(bool fDate);

#ifndef MAXINDAY
#define MAXINDAY 400         /* 仅数组尺寸；≥ 实际一日事件数即可（golden 同义） */
#endif
#ifndef SwapN
#define SwapN(n1, n2) do { int _t = (n1); (n1) = (n2); (n2) = _t; } while (0)
#endif
#ifndef SwapR
#define SwapR(a, b)  do { double _t = (a); (a) = (b); (b) = _t; } while (0)
#endif

/* 原版 pluszone[]（astrolog.cpp:1807-1810），下标 1..36，zonePlus[0] 未用。 */
static const int g_pluszone[SECTOR_COUNT + 1] = { 0,
	1, 1, 1, 0, 0, 0, 0, 0, 1, 1, 1, 1, 0, 0, 0, 0, 0, 1,
	1, 1, 0, 0, 0, 0, 0, 0, 1, 1, 1, 0, 0, 0, 0, 0, 0, 1 };

/* ── 对象名 → 4 字符（遇嵌入 NUL 即截断；长度不足补空格，绝不越界读串尾）──
 * 等价原版 `%c%c%c%c`（tObjShortName 前 4 字符）。例：45→"Zeta"、117→"10"。 */
void SectorObjName4(int obj, wchar_t out[6], bool& fTruncated)
{
	const char* nm = (obj >= 0 && obj < NUMBER_OBJECTS) ? tObjShortName[obj] : "";
	int len = 0;
	while (nm && nm[len])
		len++;
	fTruncated = (len < 4);
	for (int i = 0; i < 4; i++)
		out[i] = (i < len) ? (wchar_t)(unsigned char)nm[i] : L' ';
	out[4] = 0;
}

const int* SectorPlusZoneTable(void) { return g_pluszone; }

/* ── EclToHorizon（复刻 golden astrolog.cpp:43155）────────────────────────
 * 黄道 →（EclToEqu=CoorXform(.,is.rObliquity)）赤道
 *      → 归算到「相对 MC + 地理经纬」的地平坐标，输出方位角(0..360)与高度(±90)。
 * 参数单位：obj/objalt = 度；lon/lat/mc = **弧度**（golden 内部 mc 经 Deg2Rad 后传入）。 */
void SectorEclToHorizon(double* azi, double* alt, double obj, double objalt,
                        double lon, double lat, double mc)
{
	double lonz = Deg2Rad(obj);
	double latz = Deg2Rad(objalt);
	CoorXform(&lonz, &latz, is.rObliquity);                 /* EclToEqu */
	lonz = Deg2Rad(Mod(Rad2Deg(mc - lonz + lon)));
	lonz = Deg2Rad(Mod(Rad2Deg(lonz - lon + rPiHalf)));
	CoorXform(&lonz, &latz, rPiHalf - lat);                 /* EquToLocal */
	*azi = 360.0 - Rad2Deg(lonz);
	*alt = Rad2Deg(latz);
}

/* ── 纯函数层：注入数组算整表（供 oracle 单测；引擎层 SectorFromEngine 不经此）── */
SectorResult ComputeSectorRows(const int* objs, int nObj,
                               const double* secLon,
                               const double* lonT, const double* latT,
                               const char* houseT,
                               const double* velT, const bool* hasVel)
{
	SectorResult r;
	r.sectorCount = SECTOR_COUNT;
	r.plusZones = 0; r.planetsInPlus = 0; r.objCount = 0;
	for (int i = 0; i <= SECTOR_COUNT; i++) { r.count[i] = 0; r.zonePlus[i] = 0; }
	for (int i = 1; i <= SECTOR_COUNT; i++) {
		r.zonePlus[i] = g_pluszone[i];
		r.plusZones += g_pluszone[i];
	}
	/* 防御：任一注入数组为空或 nObj<=0 ⇒ 直接返回空表（plusZones 仍为常量和 14）。
	 * golden 路径永不为空 ⇒ 此分支不改变任何合法输入的行为，仅防越界崩溃。 */
	if (!objs || !secLon || !lonT || !latT || !houseT || !velT || !hasVel || nObj <= 0)
		return r;
	for (int k = 0; k < nObj; k++) {
		int i = objs[k];
		double rsec = (360.0 - secLon[i]) / 10.0;
		int sec = (int)rsec + 1;
		bool plus = g_pluszone[sec] != 0;
		SectorRow row;
		row.obj = i;
		row.sec = sec;
		row.plus = plus;
		row.house = houseT[i];
		row.lon = lonT[i];
		row.lat = latT[i];
		row.retro = velT[i] < 0.0;
		row.vel = velT[i];
		row.hasVel = hasVel[i];
		row.div18 = (sec - 1) / 2 + 1;
		row.div12 = (sec - 1) / 3 + 1;
		r.rows.push_back(row);
		r.count[sec]++;
		r.planetsInPlus += plus ? 1 : 0;
		r.objCount++;
	}
	return r;
}

/* ── CastSectors（复刻 golden astrolog.cpp:21039-21212）──────────────────
 * 形式路径（-l）：36h 窗口按 division=us.nDivision*4（默认 192）分段，每段一次
 *   CastChart() 全盘重算，用 EclToHorizon 检测每对象地平高度翻转，插值出升/落时刻，
 *   再用「图表时刻夹在最近升落之间」的比例换算 0..360 扇区黄经，覆写 cp0.longitude[]。
 * 近似路径（-l0）：房制切 Placidus + 翻转一次 CastChart()，扇区直接用黄经映射。
 * ★ 忠实复刻 golden 怪癖：经纬度/时间用 DegMin 编码值当十进制（不 DegMin2DecDeg）。 */
static void CastSectors()
{
	int source[MAXINDAY], type[MAXINDAY], occurcount, division, div, i, j, s1, s2, ihouse, fT;
	double time[MAXINDAY], rgalt1[NUMBER_OBJECTS], rgalt2[NUMBER_OBJECTS];
	double azi1, azi2, alt1, alt2, lon, lat, mc1, mc2, d, k;
	byte EquT, MCpolarT;

	if (us.fSectorApprox) {
		ihouse = us.nHouseSystem;
		us.nHouseSystem = cHousePlacidus;
		bool flipWas = us.fFlip;
		us.fFlip = !us.fFlip;            /* 对齐 golden inv(us.fFlip) */
		CastChart(true);
		bool flipOn = us.fFlip;          /* AAS 的 CastChart 不接 fFlip ⇒ 手动补 domal 翻转 */
		us.fFlip = flipWas;
		us.nHouseSystem = ihouse;
		/* ★ golden calc.cpp:1502 的 -f「domal」翻转：行星与宫位互换。
		 *   行星新黄经 = ZFromS(原宫号) + 行星在「原宫」内占比*30。
		 *   AAS 的 fFlip 仅用于相位网格，未接入 CastChart，故此处手动施加；
		 *   golden ChartSector 用 GFromO=(360-lon)/10 反推扇区，宫头重算环路不影响
		 *   扇区结果（仅 planet[] 被 GFromO 消费，house 列用 T 快照），故略去。 */
		if (flipOn)
			for (int q = 0; q <= cObj; q++) {
				if (FIgnore(q) || !FThing(q))
					continue;
				int k = cp0.house_no[q];
				if (k < 1 || k > 12) k = 1;
				double span = MinDistance(cp0.cusp_pos[k],
				                          cp0.cusp_pos[Mod12(k + 1)]);
				double frac = span > 0.0
					? MinDistance(cp0.cusp_pos[k], cp0.longitude[q]) / span
					: 0.0;
				cp0.longitude[q] = ZFromS(k) + frac * 30.0;
			}
		return;
	}

	fT = us.fSidereal;
	us.fSidereal = false;
	EquT = us.fEquator;
	us.fEquator = false;
	MCpolarT = PolarMCflip;
	PolarMCflip = 0;
	lon = Deg2Rad(Mod(ciMain.lon));     /* ★ 无 DegMin2DecDeg（怪癖2，忠实复刻） */
	lat = Deg2Rad(ciMain.lat);
	division = us.nDivision * 4;
	occurcount = 0;

	ciCore = ciMain;
	ciCore.tim -= 18.0;
	if (ciCore.tim < 0.0) { ciCore.tim += 24.0; ciCore.day--; }
	CastChart(true);
	mc2 = Deg2Rad(cp0.longitude[oMC]);
	k = Deg2Rad(cp0.latitude[oMC]);
	CoorXform(&mc2, &k, is.rObliquity);   /* EclToEqu */
	cp2 = cp0;
	for (i = 1; i <= cObj; i++)
		rgalt2[i] = cp0.latitude[i];

	for (div = 1; div <= division; div++) {
		ciCore = ciMain;
		ciCore.tim = DegMin2DecDeg(ciCore.tim) - 18.0 + 36.0 * (double)div / (double)division;
		if (ciCore.tim < 0.0) { ciCore.tim += 24.0; ciCore.day--; }
		else if (ciCore.tim >= 24.0) { ciCore.tim -= 24.0; ciCore.day++; }
		ciCore.tim = DecDeg2DegMin(ciCore.tim);
		CastChart(true);
		mc1 = mc2;
		mc2 = Deg2Rad(cp0.longitude[oMC]);
		k = Deg2Rad(cp0.latitude[oMC]);
		CoorXform(&mc2, &k, is.rObliquity);
		cp1 = cp2;
		cp2 = cp0;
		for (i = 1; i <= cObj; i++) {
			rgalt1[i] = rgalt2[i];
			rgalt2[i] = cp0.latitude[i];
		}
		for (i = 0; i <= cObj; i++)
			if (!FIgnore(i) && FThing(i)) {
				SectorEclToHorizon(&azi1, &alt1, cp1.longitude[i], rgalt1[i], lon, lat, mc1);
				SectorEclToHorizon(&azi2, &alt2, cp2.longitude[i], rgalt2[i], lon, lat, mc2);
				j = 0;
				if ((alt1 > 0.0) != (alt2 > 0.0)) {
					d = fabs(alt1) / (fabs(alt1) + fabs(alt2));
					k = Mod(azi1 + d * MinDifference(azi1, azi2));
					j = 1 + (MinDistance(k, 180.0) < 90.0);
				}
				if (j && occurcount < MAXINDAY) {
					source[occurcount] = i;
					type[occurcount] = j;
					time[occurcount] = 36.0 * ((double)(div - 1) + d) / (double)division * 60.0;
					occurcount++;
				}
			}
	}

	/* 事件按时间排序 */
	for (i = 1; i < occurcount; i++) {
		j = i - 1;
		while (j >= 0 && time[j] > time[j + 1]) {
			SwapN(source[j], source[j + 1]);
			SwapN(type[j], type[j + 1]);
			SwapR(time[j], time[j + 1]);
			j--;
		}
	}

	/* 填充 cp0.longitude 为扇区黄经；找不到升落夹逼者就地隐藏 */
	for (i = 1; i <= cObj; i++) {
		if (!ignore1[i] && FThing(i)) {
			cp0.longitude[i] = 0.0;
			for (s2 = 0; s2 < occurcount && source[s2] != i; s2++)
				;
			if (s2 == occurcount) {
			  LFail:
				ignore1[i] = TRUE;
				continue;
			}
		  LRetry:
			s1 = s2;
			for (s2 = s1 + 1; s2 < occurcount && source[s2] != i; s2++)
				;
			if (s2 == occurcount)
				goto LFail;
			if (type[s2] == type[s1] || time[s1] > 18.0 * 60.0 || time[s2] < 18.0 * 60.0)
				goto LRetry;
			cp0.longitude[i] = (18.0 * 60.0 - time[s1]) / (time[s2] - time[s1]) * 180.0;
			if (type[s1] == 2)
				cp0.longitude[i] += 180.0;
			cp0.longitude[i] = Mod(360.0 - cp0.longitude[i]);
		}
	}

	cp2 = cp0;
	ciCore = ciMain;
	us.fSidereal = fT;
	us.fEquator = EquT;
	PolarMCflip = MCpolarT;
}

/* ── SectorFromEngine（复刻 golden ChartSector，astrolog.cpp:40655-40825）──
 * approx=false → -l 形式；true → -l0 近似。返回前已还原全局态。 */
SectorResult SectorFromEngine(bool approx)
{
	SectorResult r;
	r.sectorCount = SECTOR_COUNT;
	r.plusZones = 0; r.planetsInPlus = 0; r.objCount = 0;
	for (int i = 0; i <= SECTOR_COUNT; i++) { r.count[i] = 0; r.zonePlus[i] = 0; }
	for (int i = 1; i <= SECTOR_COUNT; i++) {
		r.zonePlus[i] = g_pluszone[i];
		r.plusZones += g_pluszone[i];
	}

	byte ignoreT[NUMBER_OBJECTS + 1];
	for (int i = 1; i <= NUMBER_OBJECTS; i++)
		ignoreT[i] = ignore1[i];

	CP cp = cp0;                 /* T 快照（CastSectors 会覆写 cp0） */
	CP cp2T = cp2;               /* 同上：形式路径末尾会写 cp2 */
	bool approxT = us.fSectorApprox;
	us.fSectorApprox = approx;
	CastSectors();

	for (int i = 0; i <= cObj; i++) {
		if (FIgnore(i) || !FThing(i))
			continue;
		r.objCount++;
		double rsec = (360.0 - cp0.longitude[i]) / 10.0;
		int sec = (int)rsec + 1;
		bool plus = g_pluszone[sec] != 0;
		r.count[sec]++;
		r.planetsInPlus += plus ? 1 : 0;
		SectorRow row;
		row.obj = i;
		row.sec = sec;
		row.plus = plus;
		row.house = cp.house_no[i];
		row.lon = cp.longitude[i];          /* T 快照黄经 */
		row.lat = cp.latitude[i];           /* T 快照纬 */
		row.retro = cp.vel_longitude[i] < 0.0;  /* T 快照速度决定逆行符 */
		/* ★ 速度列单位对齐 golden：golden 用 Rad2Deg(|cp0.vel_longitude|)（度/日）。
		 *   固定恒星在 golden 里恒显 57.30（=RADDEG，占位常量），原版 Star 的
		 *   vel_longitude 经扫描后保持 1.0 弧度 ⇒ Rad2Deg(1.0)=57.2958；AAS 扫描后
		 *   恒星 vel_longitude=0，故对恒星特判为 rDegRad 以忠实复刻 57.30。 */
		bool isStar = FStar(i);
		double vrad = cp0.vel_longitude[i];   /* 扫描后（T+18h 形式 / T 近似）速度，弧度/日 */
		row.vel = isStar ? rDegRad : Rad2Deg(vrad);
		row.hasVel = FObject(i) || (i == oNoNode) || (i == oLil);
		row.div18 = (sec - 1) / 2 + 1;
		row.div12 = (sec - 1) / 3 + 1;
		r.rows.push_back(row);
	}

	for (int i = 1; i <= NUMBER_OBJECTS; i++)
		ignore1[i] = ignoreT[i];
	us.fSectorApprox = approxT;
	/* ★ 精确还原调用前的盘面（替换原先的 CastChart(true)「重算式」还原）。
	 * 重算盘 ≠ 调用前盘面：固定恒星黄经在重算后由 0 变为真实值（171.70 等），
	 * 于是同一进程内连续调用两种模式时，第二次的 T 快照取自被改过的盘，
	 * 扇区号随之漂移（Zeta 19→2）。整体放回快照可保证幂等；行数/扇区在还原前
	 * 已算完，故此改动不影响任何输出，也不触碰 golden 保真。 */
	cp0 = cp;
	cp2 = cp2T;
	return r;
}

/* ── 机器文本 @0612（供 astrolog32-cli --sector / --sector-approx 与金样对拍）──
 * TSV：每行 `obj name sec plus house lon lat retro vel div18 div12`；
 * 行序 == golden 遍历序（i=0..cObj 过滤 FIgnore||!FThing），对拍器按行序配对。 */
ASTROLOG32_API std::wstring GetSectorMachineText(bool approx)
{
	SectorResult r = SectorFromEngine(approx);
	std::wstring w;
	wchar_t wb[512];
	w += L"@0612\n";
	swprintf(wb, sizeof(wb) / sizeof(wb[0]),
		L"# sector (Gauquelin 36-sector; golden -l%s)\n", approx ? L"0" : L"");
	w += wb;
	swprintf(wb, sizeof(wb) / sizeof(wb[0]), L"# approx=%d rows=%d\n",
		approx ? 1 : 0, (int)r.rows.size());
	w += wb;
	w += L"# obj\tname\tsec\tplus\thouse\tlon\tlat\tretro\tvel\tdiv18\tdiv12\n";

	for (size_t k = 0; k < r.rows.size(); k++) {
		const SectorRow& o = r.rows[k];
		wchar_t nm[6]; bool trunc; SectorObjName4(o.obj, nm, trunc);
		swprintf(wb, sizeof(wb) / sizeof(wb[0]),
			L"%d\t%ls\t%d\t%c\t%d\t%.6f\t%.6f\t%c",
			o.obj, nm, o.sec, o.plus ? L'+' : L'-', o.house,
			o.lon, o.lat, o.retro ? L'-' : L' ');
		w += wb;
		if (o.hasVel) {
			swprintf(wb, sizeof(wb) / sizeof(wb[0]), L"\t%+.4f", o.vel);
		} else {
			wcscpy(wb, L"\t_");
		}
		w += wb;
		swprintf(wb, sizeof(wb) / sizeof(wb[0]), L"\t%d\t%d\n", o.div18, o.div12);
		w += wb;
	}

	double pctPlus = (double)r.plusZones / (double)SECTOR_COUNT * 100.0;
	double pctPP = r.objCount ? (double)r.planetsInPlus / (double)r.objCount * 100.0 : 0.0;
	swprintf(wb, sizeof(wb) / sizeof(wb[0]),
		L"SUMMARY\t%d\t%d\t%.2f\t%d\t%d\t%.2f\n",
		r.plusZones, SECTOR_COUNT, pctPlus, r.planetsInPlus, r.objCount, pctPP);
	w += wb;
	w += L"ZONE";
	for (int i = 1; i <= SECTOR_COUNT; i++) {
		swprintf(wb, sizeof(wb) / sizeof(wb[0]), L"\t%d", r.count[i]);
		w += wb;
	}
	w += L"\n";
	return w;
}

/* ── JSON 通道 ──────────────────────────────────────────────────────── */
ASTROLOG32_API std::string GetSectorJSON(bool approx)
{
	SectorResult r = SectorFromEngine(approx);
	char buf[1024];
	std::string s;
	s += "{\"sector\":{";
	snprintf(buf, sizeof(buf), "\"approx\":%s,\"rows\":[",
		approx ? "true" : "false");
	s += buf;
	for (size_t k = 0; k < r.rows.size(); k++) {
		const SectorRow& o = r.rows[k];
		wchar_t wn[6]; bool trunc; SectorObjName4(o.obj, wn, trunc);
		char nm[6];
		for (int i = 0; i < 4; i++)
			nm[i] = (wn[i] >= 32 && wn[i] < 127) ? (char)wn[i] : ' ';
		nm[4] = 0;
		char velbuf[40];
		if (o.hasVel) snprintf(velbuf, sizeof(velbuf), "%.9f", o.vel);
		else strcpy(velbuf, "null");
		snprintf(buf, sizeof(buf),
			"%s{\"obj\":%d,\"name\":\"%s\",\"sec\":%d,\"plus\":%s,\"house\":%d,"
			"\"lon\":%.9f,\"lat\":%.9f,\"retro\":%s,\"vel\":%s,\"div18\":%d,\"div12\":%d}",
			(k ? "," : ""), o.obj, nm, o.sec, o.plus ? "true" : "false", o.house,
			o.lon, o.lat, o.retro ? "true" : "false", velbuf,
			o.div18, o.div12);
		s += buf;
	}
	s += "],\"summary\":{";
	snprintf(buf, sizeof(buf),
		"\"plus_zones\":%d,\"sector_count\":%d,\"planets_in_plus\":%d,\"obj_count\":%d}",
		r.plusZones, SECTOR_COUNT, r.planetsInPlus, r.objCount);
	s += buf;
	s += "}}";
	return s;
}
