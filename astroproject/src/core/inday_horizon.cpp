// P2 次级盘型第七片 —— 日内地平升落搜索 / In-Day Horizon（对齐 golden astrolog.cpp:44347
// ChartInDayHorizon，2026-09-24）。算法要点 / 行选 / DegMin 陷阱 / 双排序 / MAXINDAY
// 全部见 include/core/inday_horizon.h 顶部注释（单一事实源），本文件只放实现。
#include "../../include/core/inday_horizon.h"
#include "../../include/core/planet.h"       /* tObjName / ignore1 / cObj / oMC */
#include "../../include/core/chart.h"        /* CastChart */
#include "../../include/core/sector.h"       /* SectorEclToHorizon（= EclToHorizon） */
#include "../../include/models/chart_data.h" /* CP / CI */
#include "../../include/models/settings.h"   /* US / IS */
#include "../../include/utils/utils.h"       /* CoorXform / Mod / Deg2Rad / Rad2Deg /
                                              * DegMin2DecDeg / DecDeg2DegMin / FThing /
                                              * RSgn / MinDifference / MinDistance /
                                              * NUMBER_OBJECTS / rPi */

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <vector>
#include <algorithm>

/* 引擎全局态（同 core/astrograph.cpp / core/sector.cpp 的取用方式）。 */
extern CP  cp0, cp1, cp2;     /* cp0.longitude/latitude/vel_longitude：主盘坐标（度） */
extern CI  ciMain;            /* ciMain.lon（DegMin 编码，西正） */
extern CI  ciCore;            /* CastChart 作用的 chart */
extern CI  ciTwin;            /* 原版保存/恢复 ciTwin */
extern US  us;
extern IS  is;
extern byte ignore1[];         /* 原版 ignore[]（core/planet.cpp） */
extern int  hRevers;          /* 极区 MC 翻转相关（原版 :375） */
extern byte PolarMCflip;      /* 极区 MC 翻转开关（astrolog.cpp:376） */

#ifndef MAXINDAY
#define MAXINDAY 400          /* 仅数组尺寸；≥ 实际一日事件数即可（golden 同义 450） */
#endif

/* ── 纯函数核心（忠实照抄 golden ChartInDayHorizon 主循环）────────────────── */
InDayHorizonResult InDayHorizonFromEngine(void)
{
	InDayHorizonResult res;

	/* ① 保存并强制「热带黄道 + 赤道坐标 + 非极区」计算态（golden 同款）。
	 * ★ 恒星（starLo..cObj）：原版 -Zd 默认**不计算**恒星（us.nStar=FALSE）⇒ 恒星槽
	 *   保持 CastChart 初始化的缺省态「黄经 0 + vel_longitude=+1.0('Direct until we
	 *   say otherwise')」，即 sign=Ari、fRet=+2（retro='(' 顺行）。本仓恒星缺省态在
	 *   chart.cpp 已补齐同款 vel=1.0（见该处注释），故此处无需强开 us.fAllStar。 */
	int  fT = us.fSidereal;  us.fSidereal = FALSE;
	int  EquT = us.fEquator; us.fEquator = FALSE;
	byte MCpolarT = PolarMCflip; PolarMCflip = FALSE;
	CI   ciT = ciTwin;

	/* ② 地点：ciMain.lon/lat 是 DegMin 编码 → 十进制度 → 弧度（与 -L/-Z 同款陷阱）。 */
	double lon = Deg2Rad(Mod(DegMin2DecDeg(ciMain.lon)));
	double lat = Deg2Rad(DegMin2DecDeg(ciMain.lat));
	/* ③ 一天分段数：us.nDivision 默认 48 ⇒ 192 段（golden 同款）。 */
	int division = us.nDivision * 4;

	/* ④ 起点：ciCore = ciMain，tim=0 算一次取 MC 赤经，作为第一段下端点。 */
	ciCore = ciMain;
	ciCore.tim = 0.0;
	CastChart(TRUE);
	double mc2 = Deg2Rad(cp0.longitude[oMC]);
	double k   = Deg2Rad(cp0.latitude[oMC]);
	CoorXform(&mc2, &k, is.rObliquity);     /* = golden EclToEqu 宏（黄道→赤道） */

	std::vector<double> rgalt2(NUMBER_OBJECTS + 1, 0.0);
	cp2 = cp0;
	for (int i = 1; i <= cObj; i++)
		rgalt2[i] = cp0.latitude[i];

	int occurcount = 0;
	for (int div = 1; div <= division && occurcount < MAXINDAY; div++)
	{
		/* 上一段端点 → 本段下端点；重算本段上端点。 */
		double mc1 = mc2;
		ciCore = ciMain;
		ciCore.tim = DecDeg2DegMin(24.0 * (double)div / (double)division);
		CastChart(TRUE);
		mc2 = Deg2Rad(cp0.longitude[oMC]);
		k   = Deg2Rad(cp0.latitude[oMC]);
		CoorXform(&mc2, &k, is.rObliquity);

		CP cp1save = cp2;          /* 上一段快照 = 旧 cp2 */
		cp2 = cp0;                /* 本段 = 新 cp0 */
		std::vector<double> rgalt1 = rgalt2;   /* 上一段纬度 */
		for (int i = 1; i <= cObj; i++)
			rgalt2[i] = cp0.latitude[i];        /* 本段纬度 */

		for (int i = 1; i <= cObj && occurcount < MAXINDAY; i++)
		{
			if (ignore1[i])
				continue;
			if (!FThing(i))
				continue;

			double azi1, alt1, azi2, alt2;
			SectorEclToHorizon(&azi1, &alt1, cp1save.longitude[i], rgalt1[i], lon, lat, mc1);
			SectorEclToHorizon(&azi2, &alt2, cp2.longitude[i], rgalt2[i], lon, lat, mc2);

			int   j = 0;
			double d = 0.0;
			double kk = 0.0;
			if ((alt1 > 0.0) != (alt2 > 0.0))
			{
				/* 地平过境：升/落。 */
				d  = fabs(alt1) / (fabs(alt1) + fabs(alt2));
				kk = Mod(azi1 + d * MinDifference(azi1, azi2));
				j  = 1 + 2 * (MinDistance(kk, 180.0) < 90.0);
			}
			else if (RSgn(MinDifference(azi1, 90.0)) != RSgn(MinDifference(azi2, 90.0)))
			{
				/* 子午线过境：上/下中天。 */
				j  = 2 + 2 * (MinDistance(azi1, 90.0) < 90.0);
				d  = fabs(azi1 - (j > 2 ? 90.0 : 270.0)) / MinDistance(azi1, azi2);
				kk = alt1 + d * (alt2 - alt1);
				if (MCpolarT && hRevers)
					j = 2 + 2 * (MinDistance(azi1, 90.0) > 90.0);
			}
			if (j && occurcount < MAXINDAY)
			{
				/* ignorez[] 默认全 0 ⇒ 无事件类型门控（与 golden 默认一致）。 */
				InDayHorizonEvent ev;
				ev.obj      = i;
				ev.type     = j;
				ev.timeMin  = 24.0 * ((double)(div - 1) + d) / (double)division * 60.0;
				ev.sign     = (int)Mod(cp1save.longitude[i] +
				                     d * MinDifference(cp1save.longitude[i], cp2.longitude[i])) / 30 + 1;
				/* retro = 原版 fRet 符号三态（与 -Zd 括号语义严格一致）：
				 *   fRet = RSgn(v1) + RSgn(v2) ∈ {-2,-1,0,1,2}
				 *   '(' = 顺行主导(+1)   '[' = 逆行主导(-1)   '<' = 驻留/混合(0)
				 * ★ 不可做 /2（整除以致 fRet=±1→0，丢失顺/逆判定）。 */
				int fRet    = (int)RSgn(cp1save.vel_longitude[i]) + (int)RSgn(cp2.vel_longitude[i]);
				ev.retro    = (fRet > 0) ? 1 : (fRet < 0 ? -1 : 0);
				ev.azialtDeg = kk;          /* 升落=方位角（度）；中天=高度（度） */
				res.events.push_back(ev);
				occurcount++;
			}
		}
	}

	/* ⑤ 双插入排序：先 time 升序，再 source(obj) 升序（golden 两段插入排序等效）。 */
	std::stable_sort(res.events.begin(), res.events.end(),
		[](const InDayHorizonEvent& a, const InDayHorizonEvent& b) { return a.timeMin < b.timeMin; });
	std::stable_sort(res.events.begin(), res.events.end(),
		[](const InDayHorizonEvent& a, const InDayHorizonEvent& b) { return a.obj < b.obj; });

	/* ⑥ 还原引擎 chart 态（ciCore/ciTwin/us 标志/PolarMCflip），重算主盘。 */
	ciCore = ciMain;
	ciTwin = ciT;
	us.fSidereal = fT;
	us.fEquator  = EquT;
	PolarMCflip  = MCpolarT;
	CastChart(TRUE);

	return res;
}

/* 窄字符串 → 宽字符串（规避 %S 的平台差异）。 */
static std::wstring toW(const char* s)
{
	std::wstring r;
	if (s) while (*s) r += (wchar_t)(unsigned char)(*s++);
	return r;
}

/* ── 机器文本 @0616（供 astrolog32-cli --inday-horizon 与金样对拍）────────────
 * 每行：<objName8> <typeName> <timeMin> <signInt> <retro> <azialtDeg>
 * 排序与 golden 一致（obj 升序、time 升序）；对象名截到 8 字符、strip，对齐
 * golden `%8.8s tObjName` 打印（规避长星名差异）。verify_cli 按 (obj 首现序, type)
 * 位置化比对，不依赖名称本身。 */
ASTROLOG32_API std::wstring GetInDayHorizonMachineText(void)
{
	InDayHorizonResult res = InDayHorizonFromEngine();
	wchar_t wb[256];
	std::wstring w;

	w += L"@0616\n";
	w += L"# in-day horizon rise/set/culmination (golden -Zd)\n";
	swprintf(wb, sizeof(wb) / sizeof(wb[0]), L"# nEvents=%d\n", (int)res.events.size());
	w += wb;
	w += L"# objName type timeMin sign retro azialtDeg\n";

	for (const auto& ev : res.events)
	{
		const char* nm = (ev.obj >= 0 && ev.obj < NUMBER_OBJECTS) ? tObjName[ev.obj] : "?";
		const char* tn = ev.type == 1 ? "rise" : ev.type == 2 ? "culmup"
		              : ev.type == 3 ? "set"  : "culmlo";
		/* 截断到 8 字符（对齐 golden `%8.8s`），strip 由解析端处理。 */
		char nm8[16];
		int n = 0;
		while (nm[n] && n < 8) { nm8[n] = nm[n]; n++; }
		nm8[n] = 0;

		swprintf(wb, sizeof(wb) / sizeof(wb[0]),
			L"%.9f %d %d %.9f\n", ev.timeMin, ev.sign, ev.retro, ev.azialtDeg);
		w += toW(nm8);
		w += L' ';
		w += toW(tn);
		w += L' ';
		w += wb;
	}
	return w;
}

/* ── JSON 通道（可选，便于外部消费）──────────────────────────────────────── */
ASTROLOG32_API std::string GetInDayHorizonJSON(void)
{
	InDayHorizonResult res = InDayHorizonFromEngine();
	char buf[256];
	std::string s;
	s += "{\"inday_horizon\":{\"nEvents\":";
	snprintf(buf, sizeof(buf), "%d", (int)res.events.size());
	s += buf;
	s += ",\"events\":[";
	for (size_t e = 0; e < res.events.size(); e++)
	{
		const InDayHorizonEvent& ev = res.events[e];
		const char* nm = (ev.obj >= 0 && ev.obj < NUMBER_OBJECTS) ? tObjName[ev.obj] : "?";
		const char* tn = ev.type == 1 ? "rise" : ev.type == 2 ? "culmup"
		              : ev.type == 3 ? "set"  : "culmlo";
		snprintf(buf, sizeof(buf),
			"%s{\"obj\":%d,\"name\":\"%s\",\"type\":%d,\"typeName\":\"%s\","
			"\"timeMin\":%.9f,\"sign\":%d,\"retro\":%d,\"azialtDeg\":%.9f}",
			(e ? "," : ""), ev.obj, nm, ev.type, tn,
			ev.timeMin, ev.sign, ev.retro, ev.azialtDeg);
		s += buf;
	}
	s += "]}}";
	return s;
}
