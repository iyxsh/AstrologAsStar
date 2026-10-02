// astrolog32-cli — P0.3 CLI for the refactored Astrolog32 library.
//
// Mirrors a subset of the original Astrolog command-line switches:
//   -qb M D Y T dst zon lon lat   natal chart
//                                  (lon: west positive / east negative;
//                                   zon: west positive / east negative too —
//                                   UT = local + zon − dst, e.g. 北京 zon=-8)
//   --json | --text               output format (default: --text = @0203)
//   -n <name> -l <location>       chart name / location
//   -o <file> | --o0 <file>       write output to file instead of stdout
//   -h | --help
//   --cfg <file>                  load an astrolog32.dat-format config file
//   ...engine switches...         P1.1 config passthrough, e.g. -c 6 -Yn -P 20
//                                 (-s -sr -sm <n> -h <n> -Pz -YL ...)
//
// The --text (@0203) output reproduces the original-engine machine format
// (9-decimal positions) and is intended to be diffed against the golden
// samples in test/golden/.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include "../include/astrolog_lib.h"
#include "../include/utils/utils.h"
#include "../include/utils/TransU.h"
#include "../include/core/config.h"
#include "../include/core/ephemeris.h"   /* GetEphemerisSearchPath/IsFileBasedEphemeris（--ephe-info） */
#include "../include/core/timezone.h"    /* IANA tzdata 历史时区解析（--geozone / --autozone） */
#include "../include/core/atlas.h"       /* 城市 Atlas（--city / --autocity，golden 内建表） */
#include "../include/core/aspects.h"   /* FCreateGrid/DetectGrands/grid（--grands） */

static std::string w2u(const std::wstring& w)
{
	std::string out;
	for (wchar_t wc : w) {
		if (wc < 0x80) out.push_back((char)wc);
		else if (wc < 0x800) {
			out.push_back((char)(0xC0 | (wc >> 6)));
			out.push_back((char)(0x80 | (wc & 0x3F)));
		}
		else {
			out.push_back((char)(0xE0 | (wc >> 12)));
			out.push_back((char)(0x80 | ((wc >> 6) & 0x3F)));
			out.push_back((char)(0x80 | (wc & 0x3F)));
		}
	}
	return out;
}

/* argv → UTF-8 规整（仅用于与 UTF-8 数据表比较的参数，如城市名）。
 *
 * 背景：Windows 下 main(int,char**) 的 argv 由 CRT 从**宽字符命令行**转成**本地 ANSI
 * 代码页**（中文系统 = CP936/GBK），而 data/atlas 表内城市名为 UTF-8。两者直接比较
 * 必然失败——实测 `--city 北京` 收到的是 GBK 字节 B1 B1 BE A9，报「未找到 '±±¾©'」。
 * 这里把它按 ACP → 宽 → UTF-8 走一遍（复用 w2u）；纯 ASCII 与非 Windows 原样返回，
 * 故 Linux CI（UTF-8 locale）行为不变。 */
static std::string argvUtf8(const char* s)
{
	std::string a(s ? s : "");
	bool ascii = true;
	for (size_t i = 0; i < a.size(); ++i)
		if ((unsigned char)a[i] >= 0x80) { ascii = false; break; }
	if (ascii) return a;
#if defined(_WIN32)
	int wn = MultiByteToWideChar(CP_ACP, 0, a.c_str(), (int)a.size(), NULL, 0);
	if (wn <= 0) return a;
	std::wstring w((size_t)wn, L'\0');
	MultiByteToWideChar(CP_ACP, 0, a.c_str(), (int)a.size(), &w[0], wn);
	return w2u(w);
#else
	return a;   /* 非 Windows：argv 本身就是 UTF-8 */
#endif
}

/* 追加落盘辅助：outFile 非空则 append，否则写 stdout。
 * 供 JSON 侧「追加块」族（phours/profto/.../eclipse）与 TEXT 侧同源使用。 */
static void emitStr(const std::string& s, const std::string& outFile)
{
	if (!outFile.empty()) {
		FILE* f = fopen(outFile.c_str(), "ab");
		if (f) { fputs(s.c_str(), f); fclose(f); }
	} else {
		fputs(s.c_str(), stdout);
	}
}

int main(int argc, char* argv[])
{
	bool json = false;
	bool grands = false;        /* --grands：盘后追加格局检测行（A7① 真实盘对拍） */
	bool aspects = false;       /* --aspects：盘后追加 -a 相位表机器行（轴3 容许度金样） */
	bool haveProg = false;      /* --progto M D Y T：次限推进到目标日期（A8） */
	bool phours = false;        /* --phours：行星时段（P3-A） */
	bool haveProf = false;      /* --profto M D Y T：小限推进到目标日期（P3-B） */
	bool firdaria = false;       /* --firdaria：法达 @0603 机器文本（P3-D，自动昼夜） */
	bool firdariaBon = false;    /* --firdaria-bonatti：法达 Bonatti 夜生变体（P3-D） */
	bool decennial = false;      /* --decennial：十年主星 @0605 机器文本（P3-C） */
	int  decOrder = 0;           /* 十年主星序列口径：0=Chaldean（默认） 1=Zodiacal */
	int  decStartWith = 0;       /* 黄道序起点行星（0=自动：昼 Sun / 夜 Moon） */
	bool zodrel = false;         /* --zodrel：黄道释放 @0606 机器文本（P3-G） */
	int  zrSign = 0;             /* 黄道释放起始星座 0..11（默认 Aries） */
	int  zrPeriod = 6;           /* 黄道释放 L1 段数（默认 6） */
	bool zrEgyptian = false;     /* 埃及年 360 天（默认 365.25） */
	bool zrCap27 = false;        /* 土星 27 年上限变体（planper[9]=27） */
	bool biorhythm = false;      /* --biorhythm M D Y T：生物节律 @0604 机器文本（P0） */
	bool reception = false;      /* --reception：互容/接纳 @0607（P1-R） */
	bool recAspected = false;    /* --reception-aspected：只判有相位星对（忠实原版） */
	bool houselord = false;      /* --houselord：宫主星 @0608（P1-H） */
	bool antiscia = false;       /* --antiscia：映点/反映点/十二分盘 @0609（P2） */
	bool orbit = false;          /* --orbit：3D 轨道坐标表 @0610（P2，-S 真金样） */
	bool horizon = false;        /* --horizon：地平方位/高度表 @0611（P2，-Z 真金样） */
	bool horizonPrime = false;   /* --horizon-prime：主垂圈变体（原版 -Z0） */
	bool sector = false;         /* --sector：Gauquelin 36 扇区表 @0612（P2，-l 真金样） */
	bool sectorApprox = false;   /* --sector-approx：近似变体（原版 -l0，Placidus） */
	bool midpointList = false;   /* --midpoint-list：中点列表 @0613（P2，忠实原版 -m，真金样） */
	bool jyotish = false;        /* --jyotish：印度占星 10 Graha 表 @0618（P2，gJyotish 菜单专属 → oracle） */
	int  jyotishOrd = 0;         /* --jyotish-ord N：golden DIVISION_ORD（0..18，仅作元数据） */
	bool influence = false;      /* --influence：行星影响力 @0614（P2，忠实原版 -j，真金样） */
	bool influenceSign = true;   /* --influence-planets：原版 -j0（fInfluenceSign 默认 TRUE，
	                              * 故 -j0 是**去掉**星座/宫位/和谐表的变体） */
	bool navamsa = false;        /* --navamsa：九分盘 D9（gNavamsa=54，@0203 格式） */
	bool astrograph = false;     /* --astrograph：星体关系图表 @0615（P2，忠实原版 -L，真金样） */
	int  astrographStep = 5;     /* --astrograph-step N：纬度步长（原版 -L <n>；实测默认 5） */
	bool astrographCross = false;/* --astrograph-cross：追加纬度交叉表（原版 -L0） */
	bool indayHorizon = false;   /* --inday-horizon：日内地平升落搜索 @0616（P2，忠实原版 -Zd，真金样） */
	bool primdir = false;        /* --primdir：主限方向 PD-1a @0617（P4-A13，忠实原版 --pd，zodiacal Asc/MC+terms，真金样） */
	bool haveHarmonic = false;   /* --harmonic N：泛音盘（原版 -x N，A11，@0203 格式） */
	const char* hN = nullptr;    /* 泛音数 N（1..30000；1=恒等） */
	bool haveLunar = false;      /* --lunarto Y M：月亮返照盘（A9-1） */
	const char* lY = nullptr, * lM = nullptr;
	bool haveSolar = false;      /* --solarto Y：太阳返照盘（A9-0） */
	const char* sY = nullptr;
	bool haveTransit = false;    /* --transit M D Y T：行运盘（A8-1，地点沿用本命） */
	const char* rM = nullptr, * rD = nullptr, * rY = nullptr, * rT = nullptr;
	bool haveSolarArc = false;   /* --solararc M D Y T [mode]：太阳/月亮弧盘（A8-2） */
	const char* aM = nullptr, * aD = nullptr, * aY = nullptr, * aT = nullptr;
	int  saMode = 2;             /* 弧方向：1=naive 度/年 2=太阳弧（默认） 4=月亮弧 */
	bool eclipse = false;        /* --eclipse [lunar]：日月食表 @0503/@0504（A15） */
	bool eclipseLunar = false;   /* --eclipse lunar：输出月食表 */
	bool composite = false;      /* --composite：合成盘（A10-1，需 -qb2 第二盘） */
	bool midpoint = false;       /* --midpoint：时空中点盘（A10-2，需 -qb2） */
	bool synastry = false;       /* --synastry：关系网格 @0403（A10-3，需 -qb2） */
	bool calendar = false;       /* --calendar：月历（gCalendar=7，原版 CLI 不可达 → oracle） */
	bool calendarYear = false;   /* --calendar-year：年历 4×3（对齐原版 -K 真金样） */
	bool ephemeris = false;      /* --ephemeris [N]：星历表（对齐原版 -E/-Ey/-EY<N>） */
	int  ephemYears = 0;         /* 0=单月；>=1=连续 N 年 */
	const char* pM = nullptr, * pD = nullptr, * pY = nullptr, * pT = nullptr;
	const char* fM = nullptr, * fD = nullptr, * fY = nullptr, * fT = nullptr;
	std::string outFile;
	std::string cfgFile;
	std::vector<std::string> cfgToks;   /* engine-switch passthrough tokens */
	std::wstring name = L"";
	std::wstring loc = L"";
	bool haveQb = false;
	bool fAutoZone = false;   /* --autozone：用本盘 lon/lat 经 IANA tzdata 自动推导 zon/dst */
	std::string autoCity1, autoCity2;  /* --autocity / --autocity2：按城市名填 lon/lat + zone */
	int qbMon = 0, qbDay = 0, qbYea = 0;
	const char* qbTim = nullptr;
	const char* qbDst = nullptr;
	const char* qbZon = nullptr;
	const char* qbLon = nullptr;
	const char* qbLat = nullptr;
	/* 第二盘（A10 关系盘输入）：-qb2 M D Y T dst zon lon lat，语法与 -qb 同构。 */
	bool haveQb2 = false;
	int qb2Mon = 0, qb2Day = 0, qb2Yea = 0;
	const char* qb2Tim = nullptr;
	const char* qb2Dst = nullptr;
	const char* qb2Zon = nullptr;
	const char* qb2Lon = nullptr;
	const char* qb2Lat = nullptr;

	for (int k = 1; k < argc; k++) {
		std::string a = argv[k];
		/* --ephe-info：星历档位自报（2026-09-15，pipeline #98）。
		 * SWE 缺 .se1 会静默回退 Moshier，输出依然"正常"但精度掉 ~500 倍；
		 * 该开关在任何排盘之前短路返回，供部署自检与 test/verify_cli.py 的
		 * 前置哨兵判定实际档位。不参与任何金样输出，故不影响对拍。 */
		if (a == "--ephe-info") {
			printf("ephe_mode=%s\n", IsFileBasedEphemeris() ? "DE431_FILE" : "MOSEPH_FALLBACK");
			printf("ephe_search_path=%s\n", GetEphemerisSearchPath());
			return 0;
		}
		/* --geozone：历史时区查询（IANA tzdata）。短路返回，不参与排盘/金样。
		 *   --geozone <lat> <lon> [Y M D h m [s]]
		 *   --geozone <Zone/Name> [Y M D h m [s]]
		 * 缺省时间取 2000-01-01 12:00（仅影响 DST 段，会明确标注）。 */
		if (a == "--geozone") {
			/* --geozone 是短路命令（解析后直接 return），故可安全吞掉后续
			 * 全部参数——包括以 '-' 开头的负经度（如 -74.00），避免被当成
			 * 其它开关截断。格式：<lat> <lon> [Y M D h m [s]] 或
			 * <Zone/Name> [Y M D h m [s]]。 */
			std::vector<std::string> toks;
			int j = k + 1;
			while (j < argc) { toks.push_back(argv[j]); ++j; }
			k = argc - 1;
			if (toks.empty()) {
				fprintf(stderr, "error: --geozone requires <lat> <lon> or <Zone/Name> [Y M D h m [s]]\n");
				return 2;
			}
			double lat = 0, lon = 0;
			std::string name;
			size_t idx = 0;
			if (toks[0].find('/') != std::string::npos) {
				name = toks[0]; idx = 1;
			} else if (toks.size() >= 2) {
				lat = atof(toks[0].c_str());
				lon = atof(toks[1].c_str());
				idx = 2;
			} else {
				fprintf(stderr, "error: --geozone requires <lat> <lon> or <Zone/Name>\n");
				return 2;
			}
			int Y = 2000, M = 1, D = 1, hh = 12, mm = 0; double ss = 0;
			size_t rem = toks.size() - idx;
			if (rem == 5 || rem == 6) {
				Y  = atoi(toks[idx].c_str());
				M  = atoi(toks[idx + 1].c_str());
				D  = atoi(toks[idx + 2].c_str());
				hh = atoi(toks[idx + 3].c_str());
				mm = atoi(toks[idx + 4].c_str());
				if (rem == 6) ss = atof(toks[idx + 5].c_str());
			} else if (rem != 0) {
				fprintf(stderr, "error: --geozone time must be Y M D h m [s] (got %zu extra tokens)\n", rem);
				return 2;
			}
			astro::InitTimeZoneData();
			if (!name.empty()) {
				astro::ZoneInfo zi = astro::ResolveZoneByName(name, Y, M, D, hh, mm, ss);
				printf("%s", astro::FormatZoneInfo(zi, lat, lon, Y, M, D, hh, mm, ss).c_str());
				return 0;
			}
			/* 坐标查询：优先城市表（26707 点）最近邻，比 zone1970.tab 的 403 个代表点
			 * 密 66 倍，可避免代表点过稀挑错邻国时区（北京 (39.9,116.4) → 平壤 806km
			 * < 上海 1042km 是真实翻车）。命中则用 FormatCityInfo 一并给出城市名/区域。 */
			astro::CityEntry ce;
			astro::ZoneInfo zc = astro::ResolveZoneByCity(lon, lat, Y, M, D, hh, mm, ss, &ce);
			if (zc.resolved) { printf("%s", astro::FormatCityInfo(ce, &zc).c_str()); return 0; }
			astro::ZoneInfo zi = astro::ResolveZoneByCoord(lat, lon, Y, M, D, hh, mm, ss);
			printf("%s", astro::FormatZoneInfo(zi, lat, lon, Y, M, D, hh, mm, ss).c_str());
			return 0;
		}
		/* --city：城市 Atlas 查询（golden 原版内建表，26707 条）。短路返回，不参与排盘。
		 *   --city <名字> [Y M D h m [s]]
		 * 名字大小写不敏感、支持子串，并支持原版表内的中文条目（北京/天安门/海淀区…）。
		 * 名字含空格时建议加引号；末尾 5/6 个纯数值 token 会被自动识别为时间。 */
		if (a == "--city") {
			std::vector<std::string> toks;
			int j = k + 1;
			while (j < argc) { toks.push_back(argv[j]); ++j; }
			k = argc - 1;
			if (toks.empty()) {
				fprintf(stderr, "error: --city requires <name> [Y M D h m [s]]\n");
				return 2;
			}
			auto isNum = [](const std::string& s) -> bool {
				if (s.empty()) return false;
				size_t b = (s[0] == '-' || s[0] == '+') ? 1 : 0;
				if (b >= s.size()) return false;
				bool dot = false;
				for (size_t q = b; q < s.size(); ++q) {
					if (s[q] == '.') { if (dot) return false; dot = true; continue; }
					if (s[q] < '0' || s[q] > '9') return false;
				}
				return true;
			};
			/* 末尾 6 个纯数值 token 视为 Y M D h m s；否则试 5 个（无秒） */
			size_t ntime = 0;
			for (size_t nTry = 6; nTry >= 5 && ntime == 0; --nTry) {
				if (toks.size() < nTry) continue;
				bool all = true;
				for (size_t q = toks.size() - nTry; q < toks.size(); ++q)
					if (!isNum(toks[q])) { all = false; break; }
				if (all) ntime = nTry;
			}
			std::string qname;
			for (size_t q = 0; q + ntime < toks.size(); ++q) {
				if (!qname.empty()) qname += " ";
				qname += toks[q];
			}
			qname = argvUtf8(qname.c_str());   /* Windows argv 为本地代码页 → UTF-8（表内为 UTF-8） */
			int Y = 2000, M = 1, D = 1, hh = 12, mm = 0; double ss = 0;
			if (ntime >= 5) {
				size_t ti = toks.size() - ntime;
				Y  = atoi(toks[ti].c_str());
				M  = atoi(toks[ti + 1].c_str());
				D  = atoi(toks[ti + 2].c_str());
				hh = atoi(toks[ti + 3].c_str());
				mm = atoi(toks[ti + 4].c_str());
				if (ntime == 6) ss = atof(toks[ti + 5].c_str());
			}
			std::vector<astro::CityEntry> hits = astro::FindCity(qname, 10);
			if (hits.empty()) {
				fprintf(stderr, "error: --city 未找到 '%s'\n", qname.c_str());
				return 1;
			}
			astro::ZoneInfo zi;
			bool haveZi = false;
			if (!hits[0].zone.empty()) {
				zi = astro::ResolveZoneByName(hits[0].zone, Y, M, D, hh, mm, ss);
				haveZi = true;
			}
			printf("%s", astro::FormatCityInfo(hits[0], haveZi ? &zi : 0).c_str());
			if (hits.size() > 1) {
				printf("other matches (%zu shown):\n", hits.size() - 1);
				for (size_t q = 1; q < hits.size(); ++q)
					printf("  %s\t%s\tlat=%g lon=%g\t%s\n",
						hits[q].name.c_str(), astro::RegionName(hits[q]).c_str(),
						hits[q].lat, -hits[q].lon, hits[q].zone.c_str());
			}
			return 0;
		}
		if (a == "--autozone") {
			fAutoZone = true;
		}
		/* --autocity / --autocity2：按城市名把 Atlas 的 lon/lat（西正，与 ci.lon 同号）
		 * 写进本盘 / 第二盘。名字为单个 token（含空格请加引号）。 */
		if (a == "--autocity") {
			if (k + 1 >= argc) { fprintf(stderr, "error: --autocity requires <name>\n"); return 2; }
			autoCity1 = argvUtf8(argv[++k]);
		}
		if (a == "--autocity2") {
			if (k + 1 >= argc) { fprintf(stderr, "error: --autocity2 requires <name>\n"); return 2; }
			autoCity2 = argvUtf8(argv[++k]);
		}
		if (a == "-qb") {
			if (k + 8 >= argc) {
				fprintf(stderr, "error: -qb requires 8 args: M D Y T dst zon lon lat\n");
				return 2;
			}
			qbMon = atoi(argv[k + 1]);
			qbDay = atoi(argv[k + 2]);
			qbYea = atoi(argv[k + 3]);
			qbTim = argv[k + 4];
			qbDst = argv[k + 5];
			qbZon = argv[k + 6];
			qbLon = argv[k + 7];
			qbLat = argv[k + 8];
			k += 8;
			haveQb = true;
		} else if (a == "-qb2") {
			/* 第二盘（A10 关系盘输入），语法与 -qb 完全同构。 */
			if (k + 8 >= argc) {
				fprintf(stderr, "error: -qb2 requires 8 args: M D Y T dst zon lon lat\n");
				return 2;
			}
			qb2Mon = atoi(argv[k + 1]);
			qb2Day = atoi(argv[k + 2]);
			qb2Yea = atoi(argv[k + 3]);
			qb2Tim = argv[k + 4];
			qb2Dst = argv[k + 5];
			qb2Zon = argv[k + 6];
			qb2Lon = argv[k + 7];
			qb2Lat = argv[k + 8];
			k += 8;
			haveQb2 = true;
		} else if (a == "--json") {
			json = true;
		} else if (a == "--grands") {
			grands = true;   /* opt-in：输出格局检测行 GR <name> o1 o2 o3 o4 */
		} else if (a == "--aspects") {
			aspects = true;  /* opt-in：输出 -a 相位表机器行（轴3，需 FCreateGrid） */
		} else if (a == "--progto") {
			if (k + 4 >= argc) {
				fprintf(stderr, "error: --progto requires 4 args: M D Y T\n");
				return 2;
			}
			pM = argv[k + 1]; pD = argv[k + 2]; pY = argv[k + 3]; pT = argv[k + 4];
			k += 4;
			haveProg = true;
		} else if (a == "--phours") {
			phours = true;   /* opt-in：行星时段 @0601 机器文本（P3-A） */
		} else if (a == "--profto") {
			if (k + 4 >= argc) {
				fprintf(stderr, "error: --profto requires 4 args: M D Y T\n");
				return 2;
			}
			fM = argv[k + 1]; fD = argv[k + 2]; fY = argv[k + 3]; fT = argv[k + 4];
			k += 4;
			haveProf = true;  /* opt-in：小限 @0602 机器文本（P3-B） */
		} else if (a == "--firdaria") {
			firdaria = true;   /* opt-in：法达 @0603 机器文本（P3-D，自动昼夜） */
		} else if (a == "--firdaria-bonatti") {
			firdariaBon = true; /* opt-in：法达 Bonatti 夜生变体（P3-D） */
		} else if (a == "--decennial") {
			decennial = true;    /* opt-in：十年主星 @0605 机器文本（P3-C，迦勒底序） */
		} else if (a == "--decennial-zodiacal") {
			decennial = true;
			decOrder = 1;        /* opt-in：十年主星改用黄道序（本命七政黄经升序） */
		} else if (a == "--decennial-startwith") {
			if (k + 1 >= argc) {
				fprintf(stderr, "error: --decennial-startwith requires 1 arg: N\n");
				return 2;
			}
			decStartWith = atoi(argv[++k]);   /* 黄道序起点行星（golden 对象号 1..7） */
			decennial = true;
		} else if (a == "--zodrel") {
			zodrel = true;       /* opt-in：黄道释放 @0606 机器文本（P3-G，默认 Aries/6 段） */
		} else if (a == "--zodrel-sign") {
			if (k + 1 >= argc) {
				fprintf(stderr, "error: --zodrel-sign requires 1 arg: N (0..11)\n");
				return 2;
			}
			zrSign = atoi(argv[++k]);   /* 起始星座 0=Ari .. 11=Psc */
			zodrel = true;
		} else if (a == "--zodrel-period") {
			if (k + 1 >= argc) {
				fprintf(stderr, "error: --zodrel-period requires 1 arg: N\n");
				return 2;
			}
			zrPeriod = atoi(argv[++k]);  /* L1 段数（0 = 空表，忠实原版） */
			zodrel = true;
		} else if (a == "--zodrel-egyptian") {
			zrEgyptian = true;   /* 埃及年：年长 360（默认 365.25） */
			zodrel = true;
		} else if (a == "--zodrel-27cap") {
			zrCap27 = true;      /* 土星 27 年上限变体：planper[9]=27（默认 30） */
			zodrel = true;
		} else if (a == "--reception") {
			reception = true;    /* opt-in：互容/接纳 @0607（P1-R，全部 21 对） */
		} else if (a == "--reception-aspected") {
			reception = true;
			recAspected = true;  /* 忠实原版：只判存在相位的星对（需先 FCreateGrid） */
		} else if (a == "--houselord") {
			houselord = true;    /* opt-in：宫主星 @0608（P1-H，Placidus 默认） */
		} else if (a == "--antiscia") {
			antiscia = true;     /* opt-in：映点/反映点/十二分盘 @0609（P2，Placidus） */
		} else if (a == "--orbit") {
			orbit = true;        /* opt-in：3D 轨道坐标表 @0610（P2，忠实原版 -S） */
		} else if (a == "--horizon") {
			horizon = true;      /* opt-in：地平方位/高度表 @0611（P2，忠实原版 -Z） */
		} else if (a == "--horizon-prime") {
			horizon = true;      /* opt-in：主垂圈变体（原版 -Z0，改打 Amplitude/Prm-Vrt） */
			horizonPrime = true;
		} else if (a == "--sector") {
			sector = true;       /* opt-in：Gauquelin 36 扇区表 @0612（P2，忠实原版 -l） */
		} else if (a == "--sector-approx") {
			sector = true;       /* opt-in：近似变体（原版 -l0，Placidus，不覆写 longitude） */
			sectorApprox = true;
		} else if (a == "--midpoint-list") {
			midpointList = true; /* opt-in：中点列表 @0613（P2，忠实原版 -m，真金样） */
		} else if (a == "--jyotish") {
			jyotish = true;      /* opt-in：印度占星 10 Graha 表 @0618（P2，oracle） */
		} else if (a == "--jyotish-ord") {
			jyotish = true;      /* 隐含 opt-in；N = golden DIVISION_ORD（0..18） */
			if (k + 1 >= argc) {
				fprintf(stderr, "error: --jyotish-ord requires 1 arg: N (0..18)\n");
				return 2;
			}
			jyotishOrd = atoi(argv[++k]);
			if (jyotishOrd < 0 || jyotishOrd > 18) {
				fprintf(stderr, "error: --jyotish-ord N out of range (0..18): %d\n",
				        jyotishOrd);
				return 2;
			}
		} else if (a == "--influence") {
			influence = true;    /* opt-in：行星影响力 @0614（P2，忠实原版 -j，全表） */
		} else if (a == "--influence-planets") {
			influence = true;    /* opt-in：只发行星表（原版 -j0；fInfluenceSign 默认 TRUE
			                      * ⇒ -j0 翻转后**关闭**星座/宫位/和谐表） */
			influenceSign = false;
		} else if (a == "--astrograph") {
			astrograph = true;   /* opt-in：星体关系图表 @0615（P2，忠实原版 -L，步长默认 5） */
		} else if (a == "--astrograph-step") {
			if (k + 1 >= argc) {
				fprintf(stderr, "error: --astrograph-step requires 1 arg: N "
				                "(N > 0 && 160 %% N == 0, e.g. 5 10 20 40 80)\n");
				return 2;
			}
			astrographStep = atoi(argv[k + 1]);
			k += 1;
			/* 原版 FValidAstrograph(n) = (n > 0 && 160 % n == 0)，非法值原版报
			 * ErrorValN 后退出 ⇒ 本仓同口径拒绝，不静默取默认。 */
			if (!(astrographStep > 0 && 160 % astrographStep == 0)) {
				fprintf(stderr, "error: invalid astro-graph step %d "
				                "(must be > 0 and divide 160)\n", astrographStep);
				return 2;
			}
			astrograph = true;
		} else if (a == "--astrograph-cross") {
			astrograph = true;        /* 原版 -L0 隐含 -L */
			astrographCross = true;   /* 追加纬度交叉表（忠实照抄 50 阈值解码怪癖） */
		} else if (a == "--inday-horizon") {
			indayHorizon = true;   /* opt-in：日内地平升落搜索 @0616（P2，忠实原版 -Zd，真金样） */
		} else if (a == "--primdir") {
			primdir = true;        /* opt-in：主限方向 PD-1a @0617（P4-A13，忠实原版 --pd，zodiacal Asc/MC+terms） */
		} else if (a == "--navamsa") {
			navamsa = true;      /* opt-in：九分盘 D9（gNavamsa=54；镜像原版 -9） */
		} else if (a == "--harmonic") {
			if (k + 1 >= argc) {
				fprintf(stderr, "error: --harmonic requires 1 arg: N (1..30000)\n");
				return 2;
			}
			hN = argv[k + 1];
			k += 1;
			haveHarmonic = true; /* opt-in：泛音盘（原版 -x N，A11，替换默认盘） */
		} else if (a == "--lunarto") {
			if (k + 2 >= argc) {
				fprintf(stderr, "error: --lunarto requires 2 args: Y M\n");
				return 2;
			}
			lY = argv[k + 1]; lM = argv[k + 2];
			k += 2;
			haveLunar = true;  /* opt-in：月亮返照盘 @0203 机器文本（A9-1） */
		} else if (a == "--solarto") {
			if (k + 1 >= argc) {
				fprintf(stderr, "error: --solarto requires 1 arg: Y\n");
				return 2;
			}
			sY = argv[k + 1];
			k += 1;
			haveSolar = true;  /* opt-in：太阳返照盘 @0203 机器文本（A9-0） */
		} else if (a == "--transit") {
			if (k + 4 >= argc) {
				fprintf(stderr, "error: --transit requires 4 args: M D Y T\n");
				return 2;
			}
			rM = argv[k + 1]; rD = argv[k + 2]; rY = argv[k + 3]; rT = argv[k + 4];
			k += 4;
			haveTransit = true; /* opt-in：行运盘 @0203 机器文本（A8-1） */
		} else if (a == "--solararc") {
			if (k + 4 >= argc) {
				fprintf(stderr, "error: --solararc requires 4 args: M D Y T [mode]\n");
				return 2;
			}
			aM = argv[k + 1]; aD = argv[k + 2]; aY = argv[k + 3]; aT = argv[k + 4];
			k += 4;
			if (k + 1 < argc && argv[k + 1][0] >= '0' && argv[k + 1][0] <= '9') {
				saMode = atoi(argv[k + 1]);
				k += 1;
			}
			haveSolarArc = true; /* opt-in：太阳/月亮弧盘 @0203（A8-2，默认太阳弧） */
		} else if (a == "--eclipse") {
			eclipse = true;      /* opt-in：日月食表 @0503/@0504（A15） */
			if (k + 1 < argc && strcmp(argv[k + 1], "lunar") == 0) {
				eclipseLunar = true;
				k += 1;
			}
		} else if (a == "--composite") {
			composite = true;    /* opt-in：合成盘 @0203（A10-1，需 -qb2 第二盘） */
		} else if (a == "--midpoint") {
			midpoint = true;     /* opt-in：时空中点盘 @0203（A10-2，需 -qb2） */
		} else if (a == "--synastry") {
			synastry = true;     /* opt-in：关系网格 @0403（A10-3，需 -qb2） */
		} else if (a == "--biorhythm") {
			if (k + 4 >= argc) {
				fprintf(stderr, "error: --biorhythm requires 4 args: M D Y T\n");
				return 2;
			}
			pM = argv[k + 1]; pD = argv[k + 2]; pY = argv[k + 3]; pT = argv[k + 4];
			k += 4;
			biorhythm = true;  /* opt-in：生物节律 @0604 机器文本（P0） */
		} else if (a == "--calendar") {
			calendar = true;      /* opt-in：月历（gCalendar=7） */
		} else if (a == "--calendar-year") {
			calendarYear = true;  /* opt-in：年历 4×3（对齐原版 -K） */
		} else if (a == "--ephemeris") {
			ephemeris = true;     /* opt-in：星历表（对齐原版 -E） */
			if (k + 1 < argc && argv[k + 1][0] >= '0' && argv[k + 1][0] <= '9') {
				ephemYears = atoi(argv[k + 1]);
				k++;
			}
		} else if (a == "--text") {
			json = false;
		} else if (a == "-n") {
			if (k + 1 < argc) name = char_to_wchar(argv[++k]);
		} else if (a == "-l") {
			if (k + 1 < argc) loc = char_to_wchar(argv[++k]);
		} else if (a == "-o" || a == "--o0" || a == "--output") {
			if (k + 1 < argc) outFile = argv[++k];
		} else if (a == "--cfg" || a == "-cfg") {
			if (k + 1 < argc) cfgFile = argv[++k];
			else { fprintf(stderr, "error: --cfg requires a file path\n"); return 2; }
		} else if (a == "-h" || a == "--help") {
			/* -h 后跟数字 = 原版中心天体开关 -h <n>；否则为帮助 */
			bool numericNext = (k + 1 < argc) && argv[k + 1][0] != '\0' &&
				(strchr("-0123456789", argv[k + 1][0]) != NULL);
			if (numericNext) {
				cfgToks.push_back("-h");
				cfgToks.push_back(argv[++k]);
			} else {
				printf("astrolog32-cli - Astrolog32 refactor CLI\n");
				printf("Usage:\n");
				printf("  astrolog32-cli -qb M D Y T dst zon lon lat [--json|--text]\n");
				printf("                 [-n name] [-l location] [-o file] [--cfg file]\n");
				printf("  engine switches (P1.1): -c <house> -s [-sr|-sh|-sd|-sz] -sm <mode>\n");
				printf("    -h <center> -P <n>|-Pz|-Pn|-Pf|-P0 -Yn -YL -Yc -Yd -Yt -YC -YH\n");
				printf("    -RA/-RE <asp>.. -Ao/-Am/-Aa/-Ad <idx> <val> -U[znblp]\n");
				printf("  A7/A8/AX3 opt-in: --grands | --aspects | --progto M D Y T (次限)\n");
			printf("  A8-1/A8-2 opt-in: --transit M D Y T (行运) | --solararc M D Y T [1|2|4] (太阳/月亮弧)\n");
			printf("  A9 opt-in: --solarto Y (太阳返照) | --lunarto Y M (月亮返照)\n");
			printf("  A15 opt-in: --eclipse [lunar] (日/月食表 @0503/@0504)\n");
			printf("  A10 opt-in (需第二盘 -qb2 M D Y T dst zon lon lat):\n");
			printf("             --composite (合成盘 @0203) | --midpoint (时空中点 @0203)\n");
			printf("             --synastry (关系网格 @0403，盘A x 盘B 交叉相位)\n");
			printf("  P3 opt-in: --phours (行星时段 @0601) | --profto M D Y T (小限 @0602)\n");
			printf("  P3-D opt-in: --firdaria (法达 @0603，自动昼夜) | --firdaria-bonatti (夜生 Bonatti 变体)\n");
		printf("  P3-C opt-in: --decennial (十年主星 @0605，迦勒底序) | --decennial-zodiacal (黄道序)\n");
		printf("               --decennial-startwith N (黄道序起点行星 1..7，0=自动：昼日/夜月)\n");
		printf("  P3-G opt-in: --zodrel (黄道释放 @0606，默认 Aries/6 段) | --zodrel-sign N (0..11)\n");
		printf("               --zodrel-period N (L1 段数) | --zodrel-egyptian (年长 360) | --zodrel-27cap (土星 27)\n");
		printf("  P1 opt-in: --reception (互容/接纳 @0607，七政全部 21 对) | --reception-aspected (只判有相位对，忠实原版)\n");
		printf("             --houselord (宫主星 @0608，Placidus)\n");
		printf("  P2 opt-in: --antiscia (映点/反映点/十二分盘 @0609，Placidus)\n");
	printf("             --orbit (@0610 3D 轨道坐标表，忠实原版 -S，真金样)\n");
	printf("             --horizon (@0611 地平方位/高度表，忠实原版 -Z，真金样)\n");
	printf("             --horizon-prime (@0611 主垂圈变体，原版 -Z0)\n");
	printf("             --sector (@0612 Gauquelin 36 扇区表，忠实原版 -l，真金样)\n");
	printf("             --sector-approx (@0612 近似变体，原版 -l0，Placidus)\n");
	printf("             --midpoint-list (@0613 中点列表，忠实原版 -m，真金样)\n");
	printf("             --jyotish / --jyotish-ord N (@0618 印度占星 10 Graha 表，gJyotish 菜单专属 → oracle；N=0..18 分盘档)\n");
	printf("             --influence (@0614 行星影响力全表，忠实原版 -j，真金样)\n");
	printf("             --influence-planets (@0614 仅行星表，忠实原版 -j0)\n");
	printf("             --astrograph (@0615 星体关系图表，忠实原版 -L，真金样；步长 5)\n");
	printf("             --astrograph-step N (@0615 同上，纬度步长 N 且 N|160)\n");
	printf("             --astrograph-cross (@0615 追加纬度交叉表，忠实原版 -L0)\n");
	printf("             --inday-horizon (@0616 日内地平升落搜索，忠实原版 -Zd，真金样)\n");
	printf("             --primdir (@0617 主限方向 PD-1a，忠实原版 --pd，zodiacal Asc/MC+terms)\n");
	printf("             --navamsa (九分盘 D9 / gNavamsa=54，@0203 格式，真金样)\n");
	printf("             --harmonic N (泛音盘 -x N / A11，@0203 格式，真金样；N 1..30000)\n");
	printf("             --lunarto Y M (月亮返照盘 @0203，A9-1，复用 LunarReturnJulians)\n");
		printf("  P0 opt-in: --biorhythm M D Y T (生物节律 @0604，目标复用本命地点)\n");
	printf("  P0 opt-in: --calendar (月历) | --calendar-year (年历 4x3，对齐原版 -K) | --ephemeris [N] (星历表，对齐原版 -E/-Ey/-EY<N>)\n");
				printf("  --json: 纯 JSON 流（主盘/变换盘 JSON + 每个请求的追加块各出一个 JSON 文档）；\n");
				printf("          --text（默认）：@0203 机器文本流。两通道互斥、逐块一一对称。\n");
				printf("  lon/zon: west positive / east negative（zon 同西正，北京 -8）\n");
	printf("  历史时区（IANA tzdata）：\n");
	printf("    --geozone <lat> <lon> [Y M D h m [s]]   查询最近 IANA zone 的标准偏移/DST/LMT\n");
	printf("    --geozone <Zone/Name> [Y M D h m [s]]    按 zone 名查询（如 Asia/Shanghai）\n");
	printf("    --autozone                              -qb 时由本盘 lon/lat 自动推导 zon/dst\n");
	printf("                                          （1900 年前自动取 LMT，标准时区时代含历史 DST；\n");
	printf("                                           城市 Atlas 已部署时用 26707 城市最近邻定位 zone）\n");
	printf("  城市 Atlas（golden 原版内建表，26707 条，含中文条目）：\n");
	printf("    --city <名字> [Y M D h m [s]]          按城市名查经纬度/区域/时区（支持子串；\n");
	printf("                                           名字含空格请加引号，如 \"New York City\"）\n");
	printf("    --autocity <名字>                       -qb 时由城市名填本盘 lon/lat + zon/dst\n");
	printf("    --autocity2 <名字>                      -qb2 时填第二盘（同 --autocity）\n");
				return 0;
			}
		} else if ((a[0] == '-' || a[0] == '=' || a[0] == '_' || a[0] == ':') && a.size() >= 2) {
			/* 未保留的开关 → 引擎配置透传（原版开关子集，--cfg 之后应用）。
			 * 引擎开关可带**多 token 值块**：-A 族（-Ao Con Con 10 范围文法）、
			 * -RA/-RE 相位屏蔽列表、-c 6、-P 20 等。统一策略：消费该开关之后所有
			 * 非 '-' 开头 token（遇下一开关即停；-qb 的位置参数在 -qb 分支先行消费）。 */
			cfgToks.push_back(a);
			while (k + 1 < argc && argv[k + 1][0] != '-') {
				cfgToks.push_back(argv[++k]);
			}
		} else {
			fprintf(stderr, "warning: ignoring unknown argument '%s'\n", a.c_str());
		}
	}

	if (!haveQb) {
		fprintf(stderr, "error: missing -qb M D Y T dst zon lat\n");
		return 2;
	}

	SetSilent(true);   // suppress the initEnv version banner on stdout
	initEnv();

	/* P1.1 config 层：--cfg 文件先加载，CLI 引擎开关后覆盖（原版分层语义） */
	if (!cfgFile.empty()) {
		char err[256] = "";
		if (!ConfigLoadFile(cfgFile.c_str(), err, sizeof(err))) {
			fprintf(stderr, "error: --cfg: %s\n", err);
			return 2;
		}
	}
	if (!cfgToks.empty()) {
		std::vector<const char*> cv;
		cv.reserve(cfgToks.size());
		for (size_t i = 0; i < cfgToks.size(); i++) cv.push_back(cfgToks[i].c_str());
		char err[256] = "";
		if (!ConfigProcessTokens(&cv[0], (int)cv.size(), err, sizeof(err))) {
			fprintf(stderr, "error: engine switch: %s\n", err);
			return 2;
		}
	}

	ChartInput ci = {0};
	ci.mon = qbMon; ci.day = qbDay; ci.yea = qbYea;
	ci.tim = RParseSz(qbTim, pmTim);
	ci.dst = RParseSz(qbDst, pmDst);
	ci.zon = RParseSz(qbZon, pmZon);
	ci.lon = RParseSz(qbLon, pmLon);
	ci.lat = RParseSz(qbLat, pmLat);
	ci.alt = 0.0;
	wcsncpy(ci.nam, name.c_str(), 255);
	wcsncpy(ci.loc, loc.c_str(), 255);

	/* --autozone：用本盘 lon/lat 经 IANA tzdata 自动推导 zon/dst，覆盖 -qb 的
	 * zon/dst 位置参数（历史盘不再需要手填正确偏移，直接闭合「1900 年前盘会错」）。
	 * ci.lon/lat 为地理坐标（东正西负），与 ResolveZoneForChart 约定一致。 */
	if (fAutoZone) {
		double t = ci.tim;
		int hh = (int)t; double rem = (t - hh) * 60.0;
		int mm = (int)rem; double ss = (rem - mm) * 60.0;
		/* 优先用城市 Atlas（26707 点）做最近邻 zone 判定：比 zone1970.tab 的
		 * 403 个代表点密 66 倍，可避免代表点过稀挑错邻国时区（真实翻车：北京
		 * (39.9,116.4) 到 Asia/Pyongyang 806km < 到 Asia/Shanghai 1042km，
		 * 2000 年的北京盘被推成 UTC+9）。Atlas 未部署时退回 zone1970.tab 路径。 */
		astro::CityEntry hit;   /* 注意：不可命名 near —— 它是 <windows.h> 的遗留宏 */
		astro::ZoneInfo zi = astro::ResolveZoneByCity(-ci.lon, ci.lat,
			qbYea, qbMon, qbDay, hh, mm, ss, &hit);
		if (!zi.resolved)
			zi = astro::ResolveZoneForChart(ci.lon, ci.lat,
				qbYea, qbMon, qbDay, hh, mm, ss);
		ci.zon = zi.zon; ci.dst = zi.dst;
		fprintf(stderr, "[autozone] chart1 lon=%g lat=%g %d-%d-%d %02d:%02d -> zone=%s zon=%g dst=%g\n",
			ci.lon, ci.lat, qbYea, qbMon, qbDay, hh, mm, zi.iana.c_str(), zi.zon, zi.dst);
	}

	/* --autocity：城市名 → Atlas 的 lon/lat（西正，与 ci.lon 同号）+ 该城市自身
	 * 的 IANA zone，直接写入本盘。比 --autozone 的「坐标→最近邻」更精确（城市自身
	 * 即其最近邻，无需猜测）。放在 --autozone 之后，故二者同时给出时以本开关为准。 */
	if (!autoCity1.empty()) {
		astro::CityEntry ce;
		if (!astro::FindCityExact(autoCity1, ce)) {
			std::vector<astro::CityEntry> hits = astro::FindCity(autoCity1, 1);
			if (hits.empty()) {
				fprintf(stderr, "error: --autocity 未找到城市 '%s'（可用 --city 检索）\n",
					autoCity1.c_str());
				return 2;
			}
			ce = hits[0];
			fprintf(stderr, "[autocity] '%s' 无精确匹配，取最相近的 '%s'\n",
				autoCity1.c_str(), ce.name.c_str());
		}
		ci.lon = ce.lon; ci.lat = ce.lat;
		if (!ce.zone.empty()) {
			double t = ci.tim;
			int hh = (int)t; double rem = (t - hh) * 60.0;
			int mm = (int)rem; double ss = (rem - mm) * 60.0;
			astro::ZoneInfo zi = astro::ResolveZoneByName(ce.zone,
				qbYea, qbMon, qbDay, hh, mm, ss);
			ci.zon = zi.zon; ci.dst = zi.dst;
			fprintf(stderr, "[autocity] chart1 '%s' lon=%g lat=%g -> zone=%s zon=%g dst=%g\n",
				ce.name.c_str(), ce.lon, ce.lat, ce.zone.c_str(), zi.zon, zi.dst);
		} else {
			fprintf(stderr, "[autocity] chart1 '%s' lon=%g lat=%g（该条无 zone，可再给 --autozone）\n",
				ce.name.c_str(), ce.lon, ce.lat);
		}
	}

	/* 第二盘（A10 关系盘输入）：仅当给出 -qb2 时构造，否则留零。 */
	ChartInput ci2 = {0};
	if (haveQb2) {
		ci2.mon = qb2Mon; ci2.day = qb2Day; ci2.yea = qb2Yea;
		ci2.tim = RParseSz(qb2Tim, pmTim);
		ci2.dst = RParseSz(qb2Dst, pmDst);
		ci2.zon = RParseSz(qb2Zon, pmZon);
		ci2.lon = RParseSz(qb2Lon, pmLon);
		ci2.lat = RParseSz(qb2Lat, pmLat);
		ci2.alt = 0.0;
		wcsncpy(ci2.nam, name.c_str(), 255);
		wcsncpy(ci2.loc, loc.c_str(), 255);
		if (fAutoZone) {
			double t = ci2.tim;
			int hh = (int)t; double rem = (t - hh) * 60.0;
			int mm = (int)rem; double ss = (rem - mm) * 60.0;
			/* 同 chart1：走 ResolveZoneForChartAuto（atlas 优先，自动回退 tab 路径）。 */
			astro::CityEntry hit2;
			astro::ZoneInfo zi = astro::ResolveZoneForChartAuto(ci2.lon, ci2.lat,
				qb2Yea, qb2Mon, qb2Day, hh, mm, ss, &hit2);
			ci2.zon = zi.zon; ci2.dst = zi.dst;
			fprintf(stderr, "[autozone] chart2 lon=%g lat=%g %d-%d-%d %02d:%02d -> city=%s zone=%s zon=%g dst=%g\n",
				ci2.lon, ci2.lat, qb2Yea, qb2Mon, qb2Day, hh, mm,
				hit2.name.empty() ? "(tab)" : hit2.name.c_str(), zi.iana.c_str(), zi.zon, zi.dst);
		}
		/* --autocity2：同 --autocity，作用于第二盘。 */
		if (!autoCity2.empty()) {
			astro::CityEntry ce;
			if (!astro::FindCityExact(autoCity2, ce)) {
				std::vector<astro::CityEntry> hits = astro::FindCity(autoCity2, 1);
				if (hits.empty()) {
					fprintf(stderr, "error: --autocity2 未找到城市 '%s'（可用 --city 检索）\n",
						autoCity2.c_str());
					return 2;
				}
				ce = hits[0];
				fprintf(stderr, "[autocity] '%s' 无精确匹配，取最相近的 '%s'\n",
					autoCity2.c_str(), ce.name.c_str());
			}
			ci2.lon = ce.lon; ci2.lat = ce.lat;
			if (!ce.zone.empty()) {
				double t = ci2.tim;
				int hh = (int)t; double rem = (t - hh) * 60.0;
				int mm = (int)rem; double ss = (rem - mm) * 60.0;
				astro::ZoneInfo zi = astro::ResolveZoneByName(ce.zone,
					qb2Yea, qb2Mon, qb2Day, hh, mm, ss);
				ci2.zon = zi.zon; ci2.dst = zi.dst;
				fprintf(stderr, "[autocity] chart2 '%s' lon=%g lat=%g -> zone=%s zon=%g dst=%g\n",
					ce.name.c_str(), ce.lon, ce.lat, ce.zone.c_str(), zi.zon, zi.dst);
			} else {
				fprintf(stderr, "[autocity] chart2 '%s' lon=%g lat=%g（该条无 zone，可再给 --autozone）\n",
					ce.name.c_str(), ce.lon, ce.lat);
			}
		}
	}
	else if (!autoCity2.empty()) {
		fprintf(stderr, "error: --autocity2 requires -qb2 M D Y T dst zon lon lat (second chart)\n");
		return 2;
	}

	/* A10 关系盘（composite/midpoint/synastry）需第二盘；缺 -qb2 直接报错，
	 * 避免静默退化为单盘输出（比对拍/脚本是灾难）。 */
	if ((composite || midpoint || synastry) && !haveQb2) {
		fprintf(stderr, "error: --composite/--midpoint/--synastry requires "
			"-qb2 M D Y T dst zon lon lat (second chart)\n");
		return 2;
	}

	/* 「图表变换」类开关：均**替换**默认盘（非追加）。多者同时给出时按固定
	 * 优先级取首个（关系盘为双盘族，优先于单盘族；单盘族保持旧口径
	 * navamsa > prog > lunar，追加返照/行运/弧）。 */
	enum TfKind { TF_DEFAULT, TF_NAVAMSA, TF_PROG, TF_LUNAR, TF_SOLAR,
		TF_TRANSIT, TF_SOLARARC, TF_COMPOSITE, TF_MIDPOINT, TF_SYNASTRY,
		TF_HARMONIC };
	TfKind tf = TF_DEFAULT;
	if (composite)         tf = TF_COMPOSITE;
	else if (midpoint)     tf = TF_MIDPOINT;
	else if (synastry)     tf = TF_SYNASTRY;
	else if (navamsa)      tf = TF_NAVAMSA;
	else if (haveHarmonic) tf = TF_HARMONIC;
	else if (haveProg)     tf = TF_PROG;
	else if (haveLunar)    tf = TF_LUNAR;
	else if (haveSolar)    tf = TF_SOLAR;
	else if (haveTransit)  tf = TF_TRANSIT;
	else if (haveSolarArc) tf = TF_SOLARARC;

	/* 行运盘：目标时刻 + 本命地点（observer 固定，沿用 ci 的 dst/zon/lon/lat）。 */
	ChartInput tcTransit = ci;
	if (haveTransit) {
		tcTransit.mon = atoi(rM); tcTransit.day = atoi(rD); tcTransit.yea = atoi(rY);
		tcTransit.tim = RParseSz(rT, pmTim);
	}

	if (json) {
		/* 「图表变换」类（--navamsa/--progto/--lunarto/--solarto/--transit/
		 * --solararc）与 TEXT 侧同源：替换默认盘而非追加；此处走 JSON 通道。 */
		std::string j;
		switch (tf) {
		case TF_NAVAMSA:  j = GetNavamsaJSON(ci); break;
		case TF_HARMONIC: j = GetHarmonicJSON(ci, atof(hN)); break;
		case TF_PROG:     j = GetProgressedJSON(ci, atoi(pM), atoi(pD), atoi(pY),
			pT, ci.dst, ci.zon); break;
		case TF_LUNAR:    j = GetLunarReturnJSON(ci, atoi(lY), atoi(lM)); break;
		case TF_SOLAR:    j = GetSolarReturnJSON(ci, atoi(sY)); break;
		case TF_TRANSIT:  j = GetTransitJSON(tcTransit); break;
		case TF_SOLARARC: j = GetSolarArcJSON(ci, atoi(aM), atoi(aD), atoi(aY),
			aT, saMode, ci.dst, ci.zon); break;
		case TF_COMPOSITE: j = GetCompositeChartJSON(ci, ci2); break;
		case TF_MIDPOINT:  j = GetMidpointChartJSON(ci, ci2); break;
		case TF_SYNASTRY:  j = GetSynastryGridJSON(ci, ci2); break;
		default:          j = GetChartJSON(ci); break;
		}
		if (!outFile.empty()) {
			FILE* f = fopen(outFile.c_str(), "wb");
			if (f) { fputs(j.c_str(), f); fputc('\n', f); fclose(f); }
		} else {
			fputs(j.c_str(), stdout); fputc('\n', stdout);
		}
		/* P0：日历 / 星历 JSON（与文本侧同源，供程序化消费） */
		if (calendarYear) {
			std::string cj = GetCalendarJSON(ci.yea, ci.mon, ci.day);
			if (!outFile.empty()) {
				FILE* f = fopen(outFile.c_str(), "ab");
				if (f) { fputs(cj.c_str(), f); fputc('\n', f); fclose(f); }
			} else {
				fputs(cj.c_str(), stdout); fputc('\n', stdout);
			}
		}
		if (ephemeris) {
			std::string ej = GetEphemerisJSON(ci, ephemYears);
			if (!outFile.empty()) {
				FILE* f = fopen(outFile.c_str(), "ab");
				if (f) { fputs(ej.c_str(), f); fputc('\n', f); fclose(f); }
			} else {
				fputs(ej.c_str(), stdout); fputc('\n', stdout);
			}
		}
		/* 追加块族 JSON（与 TEXT 侧一一同源）：此前 --json 只覆盖主盘 +
		 * 日历 + 星历，10 类追加块（phours/profto/firdaria/decennial/zodrel/
		 * reception/houselord/antiscia/biorhythm/eclipse）会**静默丢失**。
		 * 各块 JSON API 早已实现并有单测，此处仅补齐 CLI 暴露。 */
		if (phours)
			emitStr(GetPlanetaryHoursJSON(ci) + "\n", outFile);
		if (haveProf)
			emitStr(GetProfectionJSON(ci, atoi(fM), atoi(fD), atoi(fY), fT,
				ci.dst, ci.zon) + "\n", outFile);
		if (firdaria)
			emitStr(GetFirdariaJSON(ci, 0 /* FD_AUTO */) + "\n", outFile);
		if (firdariaBon)
			emitStr(GetFirdariaJSON(ci, 3 /* FD_BONATTI */) + "\n", outFile);
		if (decennial)
			emitStr(GetDecennialJSON(ci, decOrder, decStartWith) + "\n", outFile);
		if (zodrel)
			emitStr(GetZodRelJSON(ci, zrSign, zrPeriod, zrEgyptian, zrCap27)
				+ "\n", outFile);
		if (reception) {
			if (recAspected) FCreateGrid(false);
			emitStr(GetReceptionJSON(ci, recAspected ? grid : nullptr) + "\n",
				outFile);
		}
		if (houselord)
			emitStr(GetHouseLordJSON(ci) + "\n", outFile);
		if (antiscia)
			emitStr(GetAntisciaJSON(ci) + "\n", outFile);
		if (orbit)
			emitStr(GetOrbitJSON() + "\n", outFile);
		if (horizon)
			emitStr(GetHorizonJSON(horizonPrime) + "\n", outFile);
		if (sector)
			emitStr(GetSectorJSON(sectorApprox) + "\n", outFile);
		if (astrograph)
			emitStr(GetAstrographJSON(astrographStep, astrographCross) + "\n", outFile);
		if (jyotish)
			emitStr(GetJyotishJSON(jyotishOrd) + "\n", outFile);
		if (biorhythm) {
			ChartInput tc = ci;
			tc.mon = atoi(pM); tc.day = atoi(pD); tc.yea = atoi(pY);
			tc.tim = RParseSz(pT, pmTim);
			emitStr(GetBiorhythmJSON(ci, tc) + "\n", outFile);
		}
		if (eclipse)
			emitStr((eclipseLunar ? GetLunarEclipseTableJSON(ci)
				: GetSolarEclipseTableJSON(ci)) + "\n", outFile);
	} else {
		/* TEXT 侧同源分派（目标地点一律沿用本命 dst/zon，同 --progto 口径）。 */
		std::wstring w;
		switch (tf) {
		case TF_NAVAMSA:  w = GetNavamsaMachineText(ci); break;
		case TF_HARMONIC: w = GetHarmonicMachineText(ci, atof(hN)); break;
		case TF_PROG:     w = GetProgressedMachineText(ci, atoi(pM), atoi(pD),
			atoi(pY), pT, ci.dst, ci.zon); break;
		case TF_LUNAR:    w = GetLunarReturnMachineText(ci, atoi(lY), atoi(lM)); break;
		case TF_SOLAR:    w = GetSolarReturnMachineText(ci, atoi(sY)); break;
		case TF_TRANSIT:  w = GetTransitMachineText(tcTransit); break;
		case TF_SOLARARC: w = GetSolarArcMachineText(ci, atoi(aM), atoi(aD),
			atoi(aY), aT, saMode, ci.dst, ci.zon); break;
		case TF_COMPOSITE: w = GetCompositeMachineText(ci, ci2); break;
		case TF_MIDPOINT:  w = GetMidpointMachineText(ci, ci2); break;
		case TF_SYNASTRY:  w = GetSynastryGridMachineText(ci, ci2); break;
		default:          w = GetChartMachineText(ci); break;
		}
		std::string u = w2u(w);
		if (!outFile.empty()) {
			FILE* f = fopen(outFile.c_str(), "wb");
			if (f) { fputs(u.c_str(), f); fclose(f); }
		} else {
			fputs(u.c_str(), stdout);
		}
	}

	/* ── 追加块（TEXT 通道）────────────────────────────────────────────
	 * 仅在 --text/默认模式输出；--json 模式下改由上方 JSON 分支输出纯
	 * JSON 流（避免「JSON + 文本」混排的双发）。 */
	if (!json) {

	/* --aspects（轴3）：原版 -a 相位表机器行。前置与 --grands 一致需
	 * FCreateGrid(false)（golden 同路径），随后 GetChartAspectMachineText 输出
	 * `<rank>: obj1(sign) ASP (sign)obj2 | orb°mm' app | power |`。 */
	if (aspects) {
		FCreateGrid(false);
		std::wstring aw = GetChartAspectMachineText();
		std::string au = w2u(aw);
		if (!outFile.empty()) {
			FILE* f = fopen(outFile.c_str(), "ab");
			if (f) { fputs(au.c_str(), f); fclose(f); }
		} else {
			fputs(au.c_str(), stdout);
		}
	}

	/* --grands（A7①）：真实盘格局检测行。FCreateGrid(false) 与 ChartAspect 前置
	 * 一致（golden 同路径），随后 DetectGrands 输出 GR <名> o1..o4。 */
	if (grands) {
		static const char* acname[9] = { "", "Stellium", "Grand Trine", "T-Square",
			"Yod", "Grand Cross", "Cradle", "Mystic Rect", "Kite" };
		static int as[30000][5];
		FCreateGrid(false);
		int n = DetectGrands(grid, as, 30000);
		for (int t = 0; t < n; t++) {
			int ac = as[t][0];
			printf("GR %s %d %d %d %d\n",
				ac >= 1 && ac <= 8 ? acname[ac] : "?",
				as[t][1], as[t][2], as[t][3], as[t][4]);
		}
	}

	/* --phours（P3-A）：行星时段 @0601 机器文本。与 --aspects/--grands 同款，
	 * 复用 outFile 追加落盘（若存在）。 */
	if (phours) {
		std::wstring pw = GetPlanetaryHoursMachineText(ci);
		std::string pu = w2u(pw);
		if (!outFile.empty()) {
			FILE* f = fopen(outFile.c_str(), "ab");
			if (f) { fputs(pu.c_str(), f); fclose(f); }
		} else {
			fputs(pu.c_str(), stdout);
		}
	}
	/* --profto（P3-B）：小限 @0602 机器文本。与 --phours 同款，复用 outFile
	 * 追加落盘（若存在）。目标地点沿用本命 dst/zon（同 --progto 口径）。 */
	if (haveProf) {
		std::wstring fw = GetProfectionMachineText(ci, atoi(fM), atoi(fD),
			atoi(fY), fT, ci.dst, ci.zon);
		std::string fu = w2u(fw);
		if (!outFile.empty()) {
			FILE* f = fopen(outFile.c_str(), "ab");
			if (f) { fputs(fu.c_str(), f); fclose(f); }
		} else {
			fputs(fu.c_str(), stdout);
		}
	}
	/* --firdaria（P3-D）：法达 @0603 机器文本。与 --phours/--profto 同款，复用
	 * outFile 追加落盘（若存在）。昼夜自动判定；--firdaria-bonatti 强制夜生 Bonatti 变体。 */
	if (firdaria) {
		std::wstring fw = GetFirdariaMachineText(ci, 0 /* FD_AUTO */);
		std::string fu = w2u(fw);
		if (!outFile.empty()) {
			FILE* f = fopen(outFile.c_str(), "ab");
			if (f) { fputs(fu.c_str(), f); fclose(f); }
		} else {
			fputs(fu.c_str(), stdout);
		}
	}
	if (firdariaBon) {
		std::wstring fw = GetFirdariaMachineText(ci, 3 /* FD_BONATTI */);
		std::string fu = w2u(fw);
		if (!outFile.empty()) {
			FILE* f = fopen(outFile.c_str(), "ab");
			if (f) { fputs(fu.c_str(), f); fclose(f); }
		} else {
			fputs(fu.c_str(), stdout);
		}
	}
	/* --decennial（P3-C）：十年主星 @0605 机器文本。序列口径 decOrder
	 * （0=Chaldean / 1=Zodiacal），黄道序起点 decStartWith。复用 outFile 追加落盘。 */
	if (decennial) {
		std::wstring dw = GetDecennialMachineText(ci, decOrder, decStartWith);
		std::string du = w2u(dw);
		if (!outFile.empty()) {
			FILE* f = fopen(outFile.c_str(), "ab");
			if (f) { fputs(du.c_str(), f); fclose(f); }
		} else {
			fputs(du.c_str(), stdout);
		}
	}
	/* --zodrel（P3-G）：黄道释放 @0606 机器文本。起始星座 zrSign、L1 段数
	 * zrPeriod、年长/年限开关 zrEgyptian/zrCap27。复用 outFile 追加落盘。 */
	if (zodrel) {
		std::wstring zw = GetZodRelMachineText(ci, zrSign, zrPeriod, zrEgyptian, zrCap27);
		std::string zu = w2u(zw);
		if (!outFile.empty()) {
			FILE* f = fopen(outFile.c_str(), "ab");
			if (f) { fputs(zu.c_str(), f); fclose(f); }
		} else {
			fputs(zu.c_str(), stdout);
		}
	}
	/* --reception（P1-R）：互容/接纳 @0607 机器文本。默认判七政全部 21 对；
	 * --reception-aspected 时先 FCreateGrid(false) 取全局 grid，只判有相位对
	 * （忠实 golden Reception() 挂在 grid 扫描循环里的实现耦合）。
	 * 复用 outFile 追加落盘。 */
	if (reception) {
		if (recAspected) FCreateGrid(false);
		std::wstring rw = GetReceptionMachineText(ci, recAspected ? grid : nullptr);
		std::string ru = w2u(rw);
		if (!outFile.empty()) {
			FILE* f = fopen(outFile.c_str(), "ab");
			if (f) { fputs(ru.c_str(), f); fclose(f); }
		} else {
			fputs(ru.c_str(), stdout);
		}
	}
	/* --houselord（P1-H）：宫主星 @0608 机器文本。逐宫输出宫头落座 / 传统
	 * 守护星 / 宫主落宫，并给出命主星。复用 outFile 追加落盘。 */
	if (houselord) {
		std::wstring hw = GetHouseLordMachineText(ci);
		std::string hu = w2u(hw);
		if (!outFile.empty()) {
			FILE* f = fopen(outFile.c_str(), "ab");
			if (f) { fputs(hu.c_str(), f); fclose(f); }
		} else {
			fputs(hu.c_str(), stdout);
		}
	}
	/* --antiscia（P2 分盘族）：映点 / 反映点 / 十二分盘 @0609 机器文本。
	 * golden 的 gAnti=52 / gAnti2=53 / g12parts2=51 只由 GUI 菜单置位，
	 * CLI 不可达 → 无原版金样，此处输出供自产特征测试与人工核对。 */
	if (antiscia) {
		std::wstring aw = GetAntisciaMachineText(ci);
		std::string au = w2u(aw);
		if (!outFile.empty()) {
			FILE* f = fopen(outFile.c_str(), "ab");
			if (f) { fputs(au.c_str(), f); fclose(f); }
		} else {
			fputs(au.c_str(), stdout);
		}
	}
	/* --orbit（P2 次级盘型第一片）：3D 轨道坐标表 @0610 机器文本。
	 * 原版 `-S` 在顶层 CLI switch 直接置位 us.fOrbit（astrolog.cpp:22011），
	 * **CLI 可达** ⇒ 有**真·原版金样**（golden `-S -os`）。数据取自算盘阶段
	 * 已填好的全局 spacex/spacey/spacez（原版该函数零几何计算，只是打印循环），
	 * 故本开关无需参数、也不改写 ChartInput（同 --aspects 口径）。 */
	if (orbit) {
		std::wstring ow = GetOrbitMachineText();
		std::string ou = w2u(ow);
		if (!outFile.empty()) {
			FILE* f = fopen(outFile.c_str(), "ab");
			if (f) { fputs(ou.c_str(), f); fclose(f); }
		} else {
			fputs(ou.c_str(), stdout);
		}
	}
	/* --horizon / --horizon-prime（P2 次级盘型第二片）：地平方位/高度表 @0611。
	 * 原版 `-Z`（顶层 CLI switch，us.fHorizon）**CLI 可达** ⇒ 真·原版金样
	 * （golden `-Z -os`）；`-Z0` 是其主垂圈变体。数据取自 cp0 + ciMain + is
	 * 全局态，故不收 ChartInput（同 --orbit 口径）。 */
	if (horizon) {
		std::wstring hw = GetHorizonMachineText(horizonPrime);
		std::string hu = w2u(hw);
		if (!outFile.empty()) {
			FILE* f = fopen(outFile.c_str(), "ab");
			if (f) { fputs(hu.c_str(), f); fclose(f); }
		} else {
			fputs(hu.c_str(), stdout);
		}
	}

	/* --sector / --sector-approx（P2 次级盘型第三片）：Gauquelin 36 扇区表 @0612。
	 * 原版 -l（-l0）在顶层 CLI switch 直接置位 us.fSector（us.fSectorApprox），
	 * CLI 可达 ⇒ 真·原版金样（golden -l -os）。数据取自引擎全局态，不收 ChartInput。 */
	if (sector) {
		std::wstring sw = GetSectorMachineText(sectorApprox);
		std::string su = w2u(sw);
		if (!outFile.empty()) {
			FILE* f = fopen(outFile.c_str(), "ab");
			if (f) { fputs(su.c_str(), f); fclose(f); }
		} else {
			fputs(su.c_str(), stdout);
		}
	}
	/* --midpoint-list（P2 次级盘型第四片）：中点列表 @0613 机器文本。
	 * 原版 -m（顶层 CLI switch，us.fMidpoints）**CLI 可达** ⇒ 真·原版金样
	 * （golden -m -os）。数据取自 cp0 全局态（每对可见对象中点），不收 ChartInput
	 * （同 --sector 口径）。输出仅 @0613 机读块。 */
	if (midpointList) {
		std::wstring mw = GetMidpointListMachineText();
		std::string mu = w2u(mw);
		if (!outFile.empty()) {
			FILE* f = fopen(outFile.c_str(), "ab");
			if (f) { fputs(mu.c_str(), f); fclose(f); }
		} else {
			fputs(mu.c_str(), stdout);
		}
	}
	/* --jyotish / --jyotish-ord（P2 次级盘型第八片）：印度占星 10 Graha 表 @0618。
	 * golden gJyotish=41 菜单专属（CLI 不可达）⇒ oracle 验收；数据取自 cp0 全局态
	 * （同 --midpoint-list 口径），文本表恒为 Janma 主盘值，division 仅元数据。 */
	if (jyotish) {
		std::wstring jw = GetJyotishMachineText(jyotishOrd);
		std::string ju = w2u(jw);
		if (!outFile.empty()) {
			FILE* f = fopen(outFile.c_str(), "ab");
			if (f) { fputs(ju.c_str(), f); fclose(f); }
		} else {
			fputs(ju.c_str(), stdout);
		}
	}
	/* --influence / --influence-planets（P2 次级盘型第五片）：行星影响力 @0614。
	 * 原版 -j（-j0）在顶层 CLI switch 直接置位 us.fInfluence（us.fInfluenceSign），
	 * CLI 可达 ⇒ 真·原版金样（golden -j -os）。
	 * ★ us.fInfluenceSign **默认为 TRUE**，`-j` 只翻 fInfluence ⇒ 全表；
	 *   `-j0` 另翻 fInfluenceSign ⇒ 只出行星表（故 --influence-planets 传 false）。 */
	if (influence) {
		std::wstring iw = GetInfluenceMachineText(influenceSign);
		std::string iu = w2u(iw);
		if (!outFile.empty()) {
			FILE* f = fopen(outFile.c_str(), "ab");
			if (f) { fputs(iu.c_str(), f); fclose(f); }
		} else {
			fputs(iu.c_str(), stdout);
		}
	}
	/* --astrograph / --astrograph-step（P2 次级盘型第六片）：星体关系图表 @0615。
	 * 原版 -L（顶层 CLI switch，us.fAstroGraph）**CLI 可达** ⇒ 真·原版金样
	 * （golden -L -os）；纬度步长是独立 argv（`-L 20`），合法值 n>0 且 n|160，
	 * **实测默认 5**（源码无默认赋值点）。数据取自 cp0 + ciMain + is 全局态，
	 * 不收 ChartInput（同 --horizon 口径）。
	 * ★ --astrograph-cross（原版 -L0）⇒ 追加纬度交叉表；忠实照抄原版 50 阈值解码
	 *   怪癖（详见 include/core/astrograph.h）。 */
	if (astrograph) {
		std::wstring aw = GetAstrographMachineText(astrographStep, astrographCross);
		std::string au = w2u(aw);
		if (!outFile.empty()) {
			FILE* f = fopen(outFile.c_str(), "ab");
			if (f) { fputs(au.c_str(), f); fclose(f); }
		} else {
			fputs(au.c_str(), stdout);
		}
	}
	/* --inday-horizon（P2 次级盘型第七片）：日内地平升落搜索 @0616。
	 * 原版 -Zd（顶层 CLI switch，us.fHorizonSearch）**CLI 可达** ⇒ 真·原版金样
	 * （golden -Zd -os）。数据取自 cp0 + ciMain + is 全局态，不收 ChartInput
	 * （同 --horizon 口径）；函数内部强制 fSidereal=fEquator=FALSE、PolarMCflip=0。 */
	if (indayHorizon) {
		std::wstring iw = GetInDayHorizonMachineText();
		std::string iu = w2u(iw);
		if (!outFile.empty()) {
			FILE* f = fopen(outFile.c_str(), "ab");
			if (f) { fputs(iu.c_str(), f); fclose(f); }
		} else {
			fputs(iu.c_str(), stdout);
		}
	}
	/* --primdir（P4-A13 主限方向）：zodiacal 主限方向至 Asc/MC + terms。
	 * 忠实原版 --pd（golden newChart.h class PrimDirs）。数据取自 cp0 + ciMain + is
	 * 全局态，不收 ChartInput（同 --horizon/--astrograph 口径）。PD-1a 范围：
	 * 函数内部强制 pdparallels=false（不含平行）；pdsecmotion 随 options 默认
	 * TRUE ⇒ 对 Moon 应用 Secondary Motion 修正（对齐 golden 默认输出）；
	 * 不含互行星（planet→planet）。 */
	if (primdir) {
		std::wstring pw = GetPrimDirMachineText();
		std::string pu = w2u(pw);
		if (!outFile.empty()) {
			FILE* f = fopen(outFile.c_str(), "ab");
			if (f) { fputs(pu.c_str(), f); fclose(f); }
		} else {
			fputs(pu.c_str(), stdout);
		}
	}
	/* --biorhythm（P0）：生物节律 @0604 机器文本。目标盘复用本命地点（dst/zon/
	 * lon/lat），仅以 --biorhythm 的 M D Y T 改写日期时间（与 --profto/--progto
	 * 同款口径）。复用 outFile 追加落盘（若存在）。 */
	if (biorhythm) {
		ChartInput tc = ci;
		tc.mon = atoi(pM); tc.day = atoi(pD); tc.yea = atoi(pY);
		tc.tim = RParseSz(pT, pmTim);
		std::wstring bw = GetBiorhythmMachineText(ci, tc);
		std::string bu = w2u(bw);
		if (!outFile.empty()) {
			FILE* f = fopen(outFile.c_str(), "ab");
			if (f) { fputs(bu.c_str(), f); fclose(f); }
		} else {
			fputs(bu.c_str(), stdout);
		}
	}
	/* --calendar / --calendar-year（P0，gCalendar=7）：公历日历。
	 * --calendar-year 布局对齐原版 `-K` 输出 → 可走**真·原版金样**；
	 * --calendar（月历）原版 CLI 不可达 → 仅 oracle 单测。
	 * JSON 侧统一输出年历结构。 */
	if (calendar) {
		std::wstring cw = GetCalendarMonthText(ci.yea, ci.mon, ci.mon, ci.day);
		std::string cu = w2u(cw);
		if (!outFile.empty()) {
			FILE* f = fopen(outFile.c_str(), "ab");
			if (f) { fputs(cu.c_str(), f); fclose(f); }
		} else {
			fputs(cu.c_str(), stdout);
		}
	}
	if (calendarYear) {
		std::wstring cw = GetCalendarYearText(ci.yea, ci.mon, ci.day);
		std::string cu = w2u(cw);
		if (!outFile.empty()) {
			FILE* f = fopen(outFile.c_str(), "ab");
			if (f) { fputs(cu.c_str(), f); fclose(f); }
		} else {
			fputs(cu.c_str(), stdout);
		}
	}
	/* --ephemeris [N]（P0，gEphemeris=10）：星历表，布局对齐原版 `-E`/`-Ey`/
	 * `-EY<N>` 输出 → 可走**真·原版金样**。 */
	if (ephemeris) {
		std::wstring ew = GetEphemerisText(ci, ephemYears);
		std::string eu = w2u(ew);
		if (!outFile.empty()) {
			FILE* f = fopen(outFile.c_str(), "ab");
			if (f) { fputs(eu.c_str(), f); fclose(f); }
		} else {
			fputs(eu.c_str(), stdout);
		}
	}
	/* --eclipse（A15）：日/月食表 @0503（日食，默认）/ @0504（月食，--eclipse lunar）。
	 * 以盘年份为窗口（Jan 1 00:00 UT 起循环至越年，≤10 条）；时刻按盘时区本地化。
	 * 机读性由 unit_eclipse（2026 已知食锚定 + 极大时刻即距角极值自洽）锁定。
	 * 与 --phours/--calendar 同款，复用 outFile 追加落盘（若存在）。 */
	if (eclipse) {
		std::wstring ew = eclipseLunar ? GetLunarEclipseTableText(ci)
			: GetSolarEclipseTableText(ci);
		std::string eu = w2u(ew);
		if (!outFile.empty()) {
			FILE* f = fopen(outFile.c_str(), "ab");
			if (f) { fputs(eu.c_str(), f); fclose(f); }
		} else {
			fputs(eu.c_str(), stdout);
		}
	}

	} /* !json：追加块 TEXT 通道结束 */

	return 0;
}
