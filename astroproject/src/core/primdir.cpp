// P4-A13 主限方向（Primary Directions）——PD-1a + PD-1b 切片实现。
// 忠实移植 golden newChart.h 的 calcZodAscMC / toZodAscMC / calcInterPlanetary /
// toPlanets / toPlanet / calcArcWithSM / getZodMDSA / getvars / getDiff /
// create / calcTime / qsort1 / PrintPrimDirToText。
// 输出：`@0617` 机读块标记 + 表体；表体行逐字节对齐 golden `-pd`
//（PlacidianSemiArc / Ptolemy key）。PD-1a 含 Moon 的 Secondary Motion 修正
//（golden pdsecmotion 默认 TRUE，经 calcZodSM 迭代；见 toZodAscMC）；
// PD-1b 互行星合相（默认 zodpromsigasps[1]=FALSE ⇒ 仅合相）经 calcArcWithSM 迭代。
#include "../../include/core/primdir.h"
#include "../../include/utils/utils.h"   // Mod, Deg2Rad, Rad2Deg, CoorXform, swe_revjul, swe_julday, decToDeg
#include "../../include/models/settings.h"   // IS, US
#include "../../include/models/chart_data.h" // CP, CI
#include "../../include/core/planet.h"       // oSun..oSoNode 等 objects_t
#include "../../include/core/options.h"      // Options
#include "../../include/core/domain.h"        // astro::AppendFmt（全仓唯一宽字符格式化封装）
#include "../../swe/swisseph/swephexp.h"      // SE_MOON / SEFLG_SWIEPH / SEFLG_SPEED / swe_calc_ut
#include <cmath>
#include <cwchar>
#include <cstring>
#include <string>
#include <vector>

/* 宽串定宽填充（绕过 MinGW swprintf 的 %s 宽窄串歧义：本机 swprintf 把 %s 当成
 * char*，传入 wchar_t* 会在首个宽字符的第二字节(0x00)处截断，导致 "Ptolemy"→"P"、
 * "MC"→"M"、右对齐单字字段看似空白）。故所有宽串定宽列改用手写 wpad，绝不走 %s。
 * align>0 右对齐（前补空格）、align<0 左对齐（后补空格）；超出截断、不足补空格。 */
static void wpad(wchar_t* out, int width, const wchar_t* s, int align)
{
	int n = (int)wcslen(s);
	if (width > 0 && n > width) n = width;   // width<=0 ⇒ 不截断
	int pad = width - n;                      // width<=0 时为负，下面循环自然不执行
	int k = 0;
	if (align > 0 && pad > 0) for (int i = 0; i < pad; i++) out[k++] = L' ';
	for (int i = 0; i < n; i++) out[k++] = s[i];
	if (align < 0 && pad > 0) for (int i = 0; i < pad; i++) out[k++] = L' ';
	out[k] = L'\0';
}

/* ── golden 常量（与 newChart.h 同义）──────────────────────────────────── */
static const int PLACIDIANSEMIARC = 0;
static const int ZODIACAL = 1;
static const int MUNDANE  = 0;
static const int BOTH     = 2;
static const int DIRECT   = 0;
static const int CONVERSE = 1;

static const int CONJUNCTIO = 0, SEMISEXTIL = 1, SEMIQUADRAT = 2, SEXTIL = 3,
                 QUINTILE = 4, QUADRAT = 5, TRIGON = 6, SESQUIQUADRAT = 7,
                 BIQUINTILE = 8, QUINQUNX = 9, OPPOSITIO = 10;
static const int PARALLEL = 11, CONTRAPARALLEL = 12, RAPTPAR = 13, RAPTCONTRAPAR = 14, MIDPOINT = 15;
static const int NONE = -1;
static const int SIGN_DEG = 30;

// 注：SE_SUN/SE_MOON/SE_PLUTO/SE_TRUE_NODE 由 swe swephexp.h 以宏定义（0/1/9/11），
// 此处不再重声明，直接沿用宏，避免与 swephexp.h 的 #define 冲突。
static const int OFFSANGLES = SE_TRUE_NODE + 1;   // 12
static const int ASC12 = 12, DESC13 = 13, MC14 = 14, IC15 = 15;
static const int TERM = 59;
static const int LOFP = 24, SYZP = 25, CUSTOMER2P = 26;

/* staticData[pdkeys][deg,min,sec,coeff] */
static const double kStaticData[3][4] = { {0,59,8,1.01456164}, {0,59,12,1.0135135}, {1,0,0,1.0} };

/* 打印用名表（与 golden PrintPrimDirToText 完全对应） */
static const wchar_t* kAspectNames[16] = {
	L"     Conjunctio", L"     Semisextil", L"    Semiquadrat", L"         Sextil",
	L"       Quintile", L"        Quadrat", L"         Trigon", L"  Sesquiquadrat",
	L"     Biquintile", L"       Quinqunx", L"      Oppositio", L"       Parallel",
	L" Contraparallel", L"   RaptParallel", L"   RaptParallel", L"       MidPoint"
};
static const wchar_t* kBodyNames[27] = {
	L"Sun", L"Moon", L"Mercury", L"Venus", L"Mars", L"Jupiter", L"Saturn",
	L"Uranus", L"Neptune", L"Pluto", L"AscNode", L"DescNode", L"Asc", L"Desc",
	L"MC", L"IC", L"HC2", L"HC3", L"HC5", L"HC6", L"HC8", L"HC9", L"HC11", L"HC12",
	L"LoF", L"Syzygy", L"Customer2"
};
static const wchar_t* kSignNames[12] = { L"(Aries)", L"(Taurus)", L"(Gemini)", L"(Cancer)", L"(Leo)", L"(Virgo)",
	L"(Libra)", L"(Scorpio)", L"(Sagittarius)", L"(Capricornus)", L"(Aquarius)", L"(Pisces)" };
static const wchar_t* kAngleNames[4] = { L"Asc", L"Dsc", L"MC", L"IC" };
static const wchar_t* kHCNames[8] = { L"HC2", L"HC3", L"HC5", L"HC6", L"HC8", L"HC9", L"HC11", L"HC12" };
static const wchar_t* kKeyStat[4] = { L"Naibod", L"Cardan", L"Ptolemy", L"Customer" };

/* ── 主限方向记录 ─────────────────────────────────────────────────────── */
struct PrimDir
{
	bool  mundane;
	int   prom, prom2, sig, promasp, sigasp;
	double arc;
	bool  direct;
	int   parallelaxis;
	double time, age;
};

struct PrimDirEngine
{
	const PrimDirParams* p;
	const PrimDirChartData* c;

	double ramc, raic, aoasc, dodesc;
	int    pdrange = 0;
	int    direction = DIRECT;
	const double LIMIT = 130.0;
	double Ranges[6][2] = { {0,25}, {0,50}, {0,75}, {0,100}, {0,130}, {0,360} };

	// 注意：原版用 PrimDir pds[65536] 静态数组，但作为 PrimDirEngine 成员在栈上
	// 分配约 4MB，会在 Windows 默认 2MB 栈上溢出导致进程崩溃（PD 文本尚未写出即死）。
	// 改为 std::vector 堆分配，容量按需增长（PD-1a 仅约百行，远小于 65536）。
	std::vector<PrimDir> pds;
	int PDNum = 0;

	/* 黄道→赤道（弧度入，弧度出）。CoorXform 等价于 swe_cotrans(..., -obl)。 */
	void EclToEqu(double lonDeg, double latDeg, double* raDeg, double* declDeg)
	{
		double a = Deg2Rad(lonDeg);
		double b = Deg2Rad(latDeg);
		CoorXform(&a, &b, c->oblRad);
		*raDeg = Rad2Deg(a);
		*declDeg = Rad2Deg(b);
	}

	void calcTime(double arc, bool direct, double* time, double* age)
	{
		*age = 0.0;
		if (p->pdkeydyn)
		{
			// 1a 仅静态 key（Ptolemy），动态 key 路径暂未移植
			*age = arc * kStaticData[p->pdkeys][3];
		}
		else
		{
			if (p->pdkeys == 3)  // CUSTOMER
			{
				double val = (p->pdkeydeg + p->pdkeymin / 60.0 + p->pdkeysec / 3600.0);
				if (val != 0.0)
					*age = arc * (1.0 / val);
			}
			else
				*age = arc * kStaticData[p->pdkeys][3];
		}
		*time = c->jd + (*age) * 365.2421904;
	}

	void create(bool mundane, int prom, int prom2, int sig, int promasp, int sigasp, double arc, int parallelaxis = 0)
	{
		double lim = 0, age, time;
		bool direct;
		// RADIX 分支
		if (arc <= -360.0) arc += 360.0;
		if (arc >= 360.0)  arc -= 360.0;
		direct = true;
		if (arc < 0.0) { arc = -arc; direct = false; }
		if (arc > 180.0) { arc = 360.0 - arc; direct = !direct; }
		lim = LIMIT;

		if ((arc >= lim || arc <= -lim) || (direction == DIRECT && !direct) || (direction == CONVERSE && direct))
			return;

		calcTime(arc, direct, &time, &age);
		if (age < Ranges[pdrange][0] || age >= Ranges[pdrange][1])
			return;

		PrimDir pd;
		pd.mundane = mundane;
		pd.prom = prom;
		pd.prom2 = prom2;
		pd.sig = sig;
		pd.promasp = promasp;
		pd.sigasp = sigasp;
		pd.arc = arc;
		pd.direct = direct;
		pd.parallelaxis = parallelaxis;
		pd.time = time;
		pd.age = age;
		pds.push_back(pd);
		PDNum++;
	}

	/* calcZodSM：Secondary Motion 修正（golden newChart.h:18386）。
	 * 仅对 Moon（i==SE_MOON）在 pdsecmotion 开启时调用：按主限弧 arc（度，带方向）把
	 * chart 时间推进对应「恒星时→UT」小时数，重算该行星黄经/黄纬，再投影回黄道→赤道
	 * 得新的 rapl/adlat。iter 次数由 pdsecmotioniter 控制（默认 2 ⇒ 3 次）。
	 * 与 golden 一致：subzodiacal 关（默认）时 latprom=0；topocentric 关时 geocentric。 */
	void calcZodSM(int idp, int j, double aspectus, double arc, bool* ok, double* rapl1, double* adlat1)
	{
		const double ST2UTCONV = 0.997269566;
		bool direct = true;
		double a = arc;
		if (a < 0.0) { a = -a; direct = false; }
		if (a > 180.0) { a = 360.0 - a; direct = !direct; }
		if (!direct && a > 0.0) a = -a;

		double rate = a / 15.0;
		double ut = rate * ST2UTCONV;            // 小时
		double tjd_ut = c->jd + ut / 24.0;       // c->jd 即 chart UT JD（与 golden 同源）

		int flag = SEFLG_SWIEPH | SEFLG_SPEED;
		if (p->topocentric) flag |= SEFLG_TOPOCTR;
		double data[6];
		char serr[256] = { 0 };
		swe_calc_ut(tjd_ut, idp, flag, data, serr);
		double pllon = data[0];
		double pllat = data[1];

		double lon = pllon + aspectus;
		lon = fmod(lon, 360.0);
		if (lon < 0.0) lon += 360.0;

		double latprom = 0.0;
		if (p->subzodiacal != 0) latprom = pllat;   // SZPROMISSOR/SZBOTH ⇒ 用真纬

		double rapl = 0.0, declpl = 0.0, dist = 0.0;
		EclToEqu(lon, latprom, &rapl, &declpl);
		double val = tan(Deg2Rad(c->geoLatDeg)) * tan(Deg2Rad(declpl));
		if (fabs(val) > 1.0)
		{
			*ok = false;
			*rapl1 = 0.0;
			*adlat1 = 0.0;
			return;
		}
		*ok = true;
		*rapl1 = rapl;
		*adlat1 = Rad2Deg(asin(val));
	}

	/* ── PD-1b 互行星公共辅助（golden newChart.h:12705/12779/12727）──────────── */

	/* getDiff：带方向的差值归约（|diff|>180 翻转方向）。 */
	double getDiff(double diff)
	{
		bool direct = true;
		if (diff < 0.0) { diff = -diff; direct = false; }
		if (diff > 180.0) { diff = 360.0 - diff; direct = !direct; }
		if (!direct) diff = -diff;
		return diff;
	}

	/* getvars：由地平上下/东西象限得 t/v/ra（golden 12779）。 */
	void getvars(bool abovehorizon, bool eastern, double* t, double* v, double* ra)
	{
		*t = -1.0;
		if ((eastern && !abovehorizon) || (!eastern && abovehorizon))
			*t = 1.0;
		*v = 1.0;
		*ra = this->ramc;
		if (!abovehorizon)
		{
			*v = -1.0;
			*ra = this->raic;
		}
	}

	/* getZodMDSA：黄道点的 md/sa/地平象限（golden 12727）。
	 * PD-1b 仅以 lat=0 调用（subzodiacal 默认路径）；PD-1c 将扩展纬度路径。
	 * 注：golden 在 |tan(lat)tan(decl)|>1 时置 ok=FALSE 但**不返回**（后续 asin
	 * 产出 NaN，调用方凭 ok 丢弃）；此处提前返回，数值语义等价。 */
	void getZodMDSA(double lon, double lat, bool* ok, double* mdsig, double* sasig,
	                bool* abovehorizon, bool* eastern)
	{
		double ra = 0.0, decl = 0.0;
		EclToEqu(lon, lat, &ra, &decl);

		*eastern = true;
		if (this->ramc > this->raic)
		{
			if (ra > this->raic && ra < this->ramc)
				*eastern = false;
		}
		else
		{
			if ((ra > this->raic && ra < 360.0) || (ra < this->ramc && ra > 0.0))
				*eastern = false;
		}

		double med = fabs(this->ramc - ra);
		if (med > 180.0) med = 360.0 - med;
		double icd = fabs(this->raic - ra);
		if (icd > 180.0) icd = 360.0 - icd;

		double md = med;
		double val = tan(Deg2Rad(c->geoLatDeg)) * tan(Deg2Rad(decl));
		if (fabs(val) > 1.0)
		{
			*ok = false; *mdsig = 0.0; *sasig = 0.0;
			*abovehorizon = false; *eastern = false;
			return;
		}
		double adlat = Rad2Deg(asin(val));

		double dsa = 90.0 + adlat;
		double nsa = 90.0 - adlat;

		*abovehorizon = true;
		if (med > dsa)
			*abovehorizon = false;

		double sa = dsa;
		if (!*abovehorizon)
		{
			sa = nsa;
			md = icd;
		}
		*ok = true; *mdsig = md; *sasig = sa;
	}

	/* calcArcWithSM：互行星 Moon promissor 的 SecMotion 迭代步（golden 12567，
	 * PLACIDIANSEMIARC zodiacal 无纬度分支）。按当前弧 arc1 推进时间重算 promissor
	 * 位置（复用 calcZodSM 简化路径，aspectus=0——promissor 为行星本体，significator
	 * 侧的 aspect 不加在 promissor 上），再重算 significator 侧 md/sa 并重建弧。 */
	void calcArcWithSM(int idprom, int sig, int sigasp, double aspect, double arc1, bool* ok, double* arc)
	{
		double raprom = 0.0, adprom = 0.0;
		this->calcZodSM(idprom, 0, 0.0, arc1, ok, &raprom, &adprom);
		if (!*ok)
		{
			*arc = 0.0;
			return;
		}

		double t = 0.0, v = 0.0, ra = 0.0, mdpersasig = 0.0;
		double lonsig = c->plon[sig] + aspect;
		lonsig = fmod(lonsig, 360.0);
		if (lonsig < 0.0) lonsig += 360.0;

		bool ok1 = false, abovehorizon = false, eastern = false;
		double mdsig = 0.0, sasig = 0.0;
		this->getZodMDSA(lonsig, 0.0, &ok1, &mdsig, &sasig, &abovehorizon, &eastern);
		if (!ok1)
		{
			*ok = false; *arc = 0.0;
			return;
		}
		this->getvars(abovehorizon, eastern, &t, &v, &ra);
		mdpersasig = mdsig / sasig;

		*arc = this->getDiff(raprom - ra) + t * (90.0 + v * adprom) * mdpersasig;
		*ok = true;
	}

	/* calcArcWithSM2：aspected promissor 的 Moon SecMotion 迭代步（golden 12108，
	 * PLACIDIANSEMIARC zodiacal 无纬度分支）。与 calcArcWithSM 唯一差别：promissor
	 * 经度多 +paspect（由 calcZodSM 的 aspectus 参数承载）。用于 PD-1c 中 Moon 作
	 * promissor 且带非合相相位名的方向（golden toPlanet 的 paspect!=NONE 分支）。 */
	void calcArcWithSM2(int idprom, int psidx, int sig, double paspect, double arc1, bool* ok, double* arc)
	{
		double raprom = 0.0, adprom = 0.0;
		this->calcZodSM(idprom, 0, paspect, arc1, ok, &raprom, &adprom);
		if (!*ok)
		{
			*arc = 0.0;
			return;
		}

		double t = 0.0, v = 0.0, ra = 0.0, mdpersasig = 0.0;
		double lonsig = c->plon[sig];   // sigasp=CONJUNCTIO ⇒ 不加 aspect
		lonsig = fmod(lonsig, 360.0);
		if (lonsig < 0.0) lonsig += 360.0;

		bool ok1 = false, abovehorizon = false, eastern = false;
		double mdsig = 0.0, sasig = 0.0;
		this->getZodMDSA(lonsig, 0.0, &ok1, &mdsig, &sasig, &abovehorizon, &eastern);
		if (!ok1)
		{
			*ok = false; *arc = 0.0;
			return;
		}
		this->getvars(abovehorizon, eastern, &t, &v, &ra);
		mdpersasig = mdsig / sasig;

		*arc = this->getDiff(raprom - ra) + t * (90.0 + v * adprom) * mdpersasig;
		*ok = true;
	}

	/* calcInterPlanetary：互行星方向主循环（golden 11352，mundane=false）。
	 * promissor 位置：subzodiacal≠SZPROMISSOR/SZBOTH ⇒ 由 plon（lat=0）重算
	 * RA/adlat（golden swe_cotrans2 同义）。 */
	void calcInterPlanetary()
	{
		for (int idprom = 0; idprom < c->nPlanets; idprom++)
		{
			if (!p->promplanets[idprom]) continue;

			double raprom = 0.0, declprom = 0.0;
			EclToEqu(c->plon[idprom], 0.0, &raprom, &declprom);
			double val = tan(Deg2Rad(c->geoLatDeg)) * tan(Deg2Rad(declprom));
			if (fabs(val) > 1.0) continue;
			double adprom = Rad2Deg(asin(val));

			toPlanets(idprom, raprom, adprom);
		}
	}

	/* toPlanets：promissor → 各 significator 及其相位点（golden 11409）。
	 * 默认 zodpromsigasps[PROMSTOSIGASPS=1]=FALSE ⇒ asidx>0 全跳过 ⇒ 仅合相。 */
	void toPlanets(int idprom, double raprom, double adprom)
	{
		for (int s = 0; s < 12; s++)
		{
			if (!p->sigplanets[s]) continue;

			// 排除 AscNode↔DescNode 互向（golden: SE_MEAN_NODE↔SE_TRUE_NODE）
			if ((idprom == 10 && s == 11) || (idprom == 11 && s == 10))
				continue;

			for (int asidx = 0; asidx <= OPPOSITIO; asidx++)
			{
				if (!p->pdaspects[asidx] || (idprom == s && asidx == CONJUNCTIO))
					continue;
				if (!p->zodpromsigasps[1] && asidx > CONJUNCTIO)
					continue;
				// 节点 significator 只对合相做方向
				if (s > 9 && asidx > CONJUNCTIO)
					break;

				toPlanet(idprom, NONE, raprom, adprom, CONJUNCTIO, s, asidx);
			}
		}
	}

	/* toPlanet：单 (promissor, significator 相位点) 方向弧（golden 11960，
	 * zodiacal 无纬度分支；mundane / SZSIGNIFICATOR / SZBOTH 分支属后续宫位系切片）。
	 * 返回经 create() 落表（promasp=CONJUNCTIO，sigasp=asidx）。 */
	void toPlanet(int idprom, int idprom2, double raprom, double adprom, int promasp, int sig, int sigasp, double paspect = 0.0)
	{
		double aspect = kAspectDeg(sigasp);

		for (int k = 0; k < 2; k++)
		{
			if (k == 1)
			{
				if (sigasp == CONJUNCTIO || sigasp == OPPOSITIO)
					break;
				aspect = -aspect;
			}

			double t = 0.0, v = 0.0, ra = 0.0, mdpersasig = 0.0;
			{
				double lonsig = c->plon[sig] + aspect;
				lonsig = fmod(lonsig, 360.0);
				if (lonsig < 0.0) lonsig += 360.0;

				bool ok1 = false, abovehorizon = false, eastern = false;
				double mdsig = 0.0, sasig = 0.0;
				this->getZodMDSA(lonsig, 0.0, &ok1, &mdsig, &sasig, &abovehorizon, &eastern);
				if (!ok1) continue;

				this->getvars(abovehorizon, eastern, &t, &v, &ra);
				mdpersasig = mdsig / sasig;
			}

			double arc = this->getDiff(raprom - ra) + t * (90.0 + v * adprom) * mdpersasig;
			bool ok = true;

		if (idprom == SE_MOON && idprom2 == NONE && p->pdsecmotion)
		{
			if (paspect == 0.0)
			{
				// paspect==NONE 分支（golden 12080）：calcArcWithSM 迭代
				for (int itera = 0; itera < p->pdsecmotioniter + 1; itera++)
				{
					double arc1 = arc;
					this->calcArcWithSM(idprom, sig, sigasp, aspect, arc1, &ok, &arc);
					if (!ok) break;
				}
			}
			else
			{
				// paspect!=NONE 分支（golden 12090）：calcArcWithSM2 迭代（aspected promissor）
				for (int itera = 0; itera < p->pdsecmotioniter + 1; itera++)
				{
					double arc1 = arc;
					this->calcArcWithSM2(idprom, promasp, sig, paspect, arc1, &ok, &arc);
					if (!ok) break;
				}
			}
		}

			if (ok)
				create(false, idprom, idprom2, sig, promasp, sigasp, arc);
		}
	}

	/* calcZodPromAspsInterPlanetary：互行星相位方向（promissor 带非合相相位名），
	 * golden newChart.h:17156。promissor 行星 p（排除节点）按 11 相位 × sinister/dexter
	 * 投射，定向到各 significator 行星 s（golden toPlanet 末参 paspect=aspect≠NONE ⇒
	 * Moon promissor 走 calcArcWithSM2）。PD-1c 金样范围（金样另含 PD-1a/PD-1b）。 */
	void calcZodPromAspsInterPlanetary()
	{
		const int NODES = 2;
		const int DEXTER = 1;
		for (int idprom = 0; idprom < c->nPlanets - NODES; idprom++)
		{
			if (!p->promplanets[idprom]) continue;
			double pllon = c->plon[idprom];

			for (int psidx = CONJUNCTIO + 1; psidx < OPPOSITIO + 1; psidx++)
			{
				if (!p->pdaspects[psidx]) continue;
				double baseAspect = kAspectDeg(psidx);

				for (int k = 0; k < DEXTER + 1; k++)
				{
					double aspect = baseAspect;
					if (k == DEXTER)
					{
						if (psidx == OPPOSITIO) break;
						aspect = -aspect;
					}
					double lon = pllon + aspect;
					lon = fmod(lon, 360.0);
					if (lon < 0.0) lon += 360.0;

					double raprom = 0.0, declprom = 0.0;
					EclToEqu(lon, 0.0, &raprom, &declprom);
					double val = tan(Deg2Rad(c->geoLatDeg)) * tan(Deg2Rad(declprom));
					if (fabs(val) > 1.0) continue;
					double adprom = Rad2Deg(asin(val));

					for (int s = 0; s < c->nPlanets; s++)
					{
						if (!p->sigplanets[s]) continue;
						toPlanet(idprom, NONE, raprom, adprom, psidx, s, CONJUNCTIO, aspect);
					}
				}
			}
		}
	}

	/* toZodAscMC：单行星/角度 → 至 Asc/MC 的黄道主限方向（含 11 个相位 × sinister/dexter） */
	void toZodAscMC(double pllon, double pllat, int i, int ioffs)
	{
		const int SINISTER = 0, DEXTER = 1;
		for (int j = 0; j <= OPPOSITIO; j++)
		{
			if (!p->pdaspects[j]) continue;
			if (!p->zodpromsigasps[0] && j > CONJUNCTIO) continue;
			/* 节点及更外的对象只对合相做方向 */
			if (i > SE_PLUTO && j > CONJUNCTIO) break;

			double aspectus = 0.0;
			for (int k = 0; k <= DEXTER; k++)
			{
				double lon = 0.0;
				if (k == SINISTER)
				{
					lon = pllon + kAspectDeg(j);
					if (lon >= 360.0) lon -= 360.0;
					aspectus = kAspectDeg(j);
				}
				else
				{
					if (j == CONJUNCTIO || j == OPPOSITIO) continue;
					lon = pllon - kAspectDeg(j);
					if (lon < 0.0) lon += 360.0;
					aspectus = -kAspectDeg(j);
				}
				double rapl = 0.0, adlat = 0.0;
				{
					double declpl = 0.0, dist = 0.0;
					EclToEqu(lon, 0.0, &rapl, &declpl);
					double val = tan(Deg2Rad(c->geoLatDeg)) * tan(Deg2Rad(declpl));
					if (fabs(val) > 1.0) continue;
					adlat = Rad2Deg(asin(val));
				}

			// MC
			if (p->sigascmc[1])
			{
				bool ok = true;
				if (i == SE_MOON && ioffs == 0 && p->pdsecmotion)
				{
					for (int itera = 0; itera < p->pdsecmotioniter + 1; itera++)
						this->calcZodSM(i, j, aspectus, rapl - this->ramc, &ok, &rapl, &adlat);
				}
				if (ok)
					create(false, i + ioffs, NONE, MC14, j, CONJUNCTIO, rapl - this->ramc);
				// IC（golden 仅在 (!pdaspects[10] || !zodpromsigasps[0]) && j==0 时）
				if ((!p->pdaspects[10] || !p->zodpromsigasps[0]) && j == CONJUNCTIO)
				{
					ok = true;
					if (i == SE_MOON && ioffs == 0 && p->pdsecmotion)
					{
						for (int itera = 0; itera < p->pdsecmotioniter + 1; itera++)
							this->calcZodSM(i, j, aspectus, rapl - this->raic, &ok, &rapl, &adlat);
					}
					if (ok)
						create(false, i + ioffs, NONE, IC15, j, CONJUNCTIO, rapl - this->raic);
				}
			}
			// Asc
			if (p->sigascmc[0])
			{
				double aopl = rapl - adlat;
				bool ok = true;
				if (i == SE_MOON && ioffs == 0 && p->pdsecmotion)
				{
					for (int itera = 0; itera < p->pdsecmotioniter + 1; itera++)
					{
						this->calcZodSM(i, j, aspectus, aopl - this->aoasc, &ok, &rapl, &adlat);
						aopl = rapl - adlat;
					}
				}
				if (ok)
					create(false, i + ioffs, NONE, ASC12, j, CONJUNCTIO, aopl - this->aoasc);
				// Desc（同样 obscure 条件）
				if ((!p->pdaspects[OPPOSITIO] || !p->zodpromsigasps[0]) && j == CONJUNCTIO)
				{
					double dopl = rapl + adlat;
					ok = true;
					if (i == SE_MOON && ioffs == 0 && p->pdsecmotion)
					{
						for (int itera = 0; itera < p->pdsecmotioniter + 1; itera++)
						{
							this->calcZodSM(i, j, aspectus, dopl - this->dodesc, &ok, &rapl, &adlat);
							dopl = rapl + adlat;
						}
					}
					if (ok)
						create(false, i + ioffs, NONE, DESC13, j, CONJUNCTIO, dopl - this->dodesc);
				}
			}
			}
		}
	}

	/* calcZodAscMC：行星循环 + terms 边界（1a 全量；不含 LoF/平行；互行星见 calcInterPlanetary） */
	void calcZodAscMC()
	{
		int num = c->nPlanets;
		for (int i = 0; i < num; i++)
		{
			if (!p->promplanets[i]) continue;
			toZodAscMC(c->plon[i], c->plat[i], i, 0);
		}
		// Terms
		if (p->pdterms && (p->sigascmc[0] || p->sigascmc[1]))
		{
			int num = 12, subnum = 5;
			for (int i = 0; i < num; i++)
			{
				int summa = 0;
				for (int j = 0; j < subnum; j++)
				{
					double lonterm = i * SIGN_DEG + summa;
					double raterm = 0.0, declterm = 0.0, dist = 0.0;
					EclToEqu(lonterm, 0.0, &raterm, &declterm);
					double val = tan(Deg2Rad(c->geoLatDeg)) * tan(Deg2Rad(declterm));
					if (fabs(val) > 1.0) continue;
					double adlat = Rad2Deg(asin(val));
					int ruler = p->terms[p->selterm][i][j][0];
					if (p->sigascmc[1])
					{
						create(false, TERM + i, ruler, MC14, CONJUNCTIO, CONJUNCTIO, raterm - this->ramc);
						create(false, TERM + i, ruler, IC15, CONJUNCTIO, CONJUNCTIO, raterm - this->raic);
					}
					if (p->sigascmc[0])
					{
						double aoterm = raterm - adlat;
						create(false, TERM + i, ruler, ASC12, CONJUNCTIO, CONJUNCTIO, aoterm - this->aoasc);
						double doterm = raterm + adlat;
						create(false, TERM + i, ruler, DESC13, CONJUNCTIO, CONJUNCTIO, doterm - this->dodesc);
					}
					summa += p->terms[p->selterm][i][j][1];
				}
			}
		}
	}

	static double kAspectDeg(int j)
	{
		static const double A[11] = { 0,30,45,60,72,90,120,135,144,150,180 };
		return A[j];
	}

	void qsortByArc()
	{
		// 简单插入排序（golden 用 qsort + CompareContent，效果等价）
		for (int i = 1; i < PDNum; i++)
		{
			PrimDir key = pds[i];
			int j = i - 1;
			while (j >= 0 && pds[j].arc > key.arc) { pds[j + 1] = pds[j]; j--; }
			pds[j + 1] = key;
		}
	}

	std::wstring print()
	{
		std::wstring out;
		wchar_t sz[260];

		/* @0617 机读块标记（与 inday-horizon 的 @0616 同款约定：本仓 CLI 追加
		 * @06xx 块，金样 fixture 存原版 -pd 裸表；对拍器凭标记兼容两态）。
		 * 其后的表格行仍逐字节对齐 golden -pd。 */
		out += L"@0617\n";
		out += L"PlacidianSemiArc\r\n";
		out += L"StaticKey:\r\n";
		int deg = kStaticData[p->pdkeys][0], minu = kStaticData[p->pdkeys][1], sec = kStaticData[p->pdkeys][2];
		if (p->pdkeys == 3)
		{
			deg = p->pdkeydeg; minu = p->pdkeymin; sec = p->pdkeysec;
		}
		/* ★ 格式化一律走 astro::AppendFmt（vswprintf 封装）。
		 * 绝不直接用 swprintf：glibc/GCC 的 swprintf 是 C99 三参形式
		 * （buf, n, fmt, ...），MinGW 接受两参 ⇒ Windows 绿、6 个 Linux 构建全红。
		 * 与 2026-09-08 的 AppendFmt 复制漂移事故同类（流水线 #55~#61）。 */
		std::wstring keystr;
		wpad(sz, 0, kKeyStat[p->pdkeys], -1);
		keystr = sz; keystr += L" ";
		astro::AppendFmt(keystr, L"%ddeg %02dmin %02dsec", deg, minu, sec);
		out += keystr; out += L"\r\n";

		for (size_t i = 0; i < pds.size(); i++)
		{
			wchar_t mtxt[2]; wcscpy(mtxt, L"M");
			if (!pds[i].mundane) wcscpy(mtxt, L"Z");
			wchar_t dirtxt[2]; wcscpy(dirtxt, L"D");
			if (!pds[i].direct) wcscpy(dirtxt, L"C");

			int hour, minute, second;
			int y, m, d; double h;
			swe_revjul(pds[i].time, pds[i].time >= 2299171.0, &y, &m, &d, &h);
			decToDeg(h, &hour, &minute, &second);

			wchar_t tuptxt[1200] = { 0 };
			wcscat(tuptxt, mtxt); wcscat(tuptxt, L" ");

			wchar_t first[256] = { 0 };
			if (pds[i].promasp == MIDPOINT || pds[i].sigasp == RAPTPAR || pds[i].sigasp == RAPTCONTRAPAR)
			{
				wpad(sz, 10, kBodyNames[pds[i].prom], 1); wcscat(first, sz); wcscat(first, L" ");
				wpad(sz, 10, kBodyNames[pds[i].prom2], 1); wcscat(first, sz); wcscat(first, L" ");
			}
			else if (pds[i].prom >= 27 && pds[i].prom < 59)
			{
				if (pds[i].promasp != CONJUNCTIO) { wcscat(first, kAspectNames[pds[i].promasp]); wcscat(first, L" "); }
				wchar_t anttxt[20] = L"Antiscion ";
				if (pds[i].prom >= 43) wcscpy(anttxt, L"Contraantiscion ");
				wcscat(first, anttxt);
				wchar_t promtxt[120] = { 0 };
				int antoffs = 27; if (pds[i].prom >= 43) antoffs = 43;
				if (pds[i].prom == 40 || pds[i].prom == 56) wcscpy(promtxt, kBodyNames[pds[i].prom - antoffs]);
				else if (pds[i].prom == 41 || pds[i].prom == 57) wcscpy(promtxt, L"Asc");
				else if (pds[i].prom == 42 || pds[i].prom == 58) wcscpy(promtxt, L"MC");
				else wcscpy(promtxt, kBodyNames[pds[i].prom - antoffs]);
				wcscat(first, promtxt); wcscat(first, L" ");
			}
			else if (pds[i].prom >= 59 && pds[i].prom < 72)
			{
				wcscat(first, kSignNames[pds[i].prom - 59]); wcscat(first, L" ");
				wcscat(first, kBodyNames[pds[i].prom2]); wcscat(first, L" ");
			}
			else if (pds[i].prom >= 72)
			{
				wcscat(first, kBodyNames[pds[i].prom - 72]); wcscat(first, L" ");
			}
			else if (pds[i].prom == LOFP) { wcscat(first, kBodyNames[pds[i].prom]); wcscat(first, L" "); }
			else if (pds[i].prom == CUSTOMER2P) { wcscat(first, L"User2 "); }
			else if (pds[i].prom == ASC12 || pds[i].prom == MC14)
			{
				if (pds[i].promasp != CONJUNCTIO) { wcscat(first, kAspectNames[pds[i].promasp]); wcscat(first, L" "); }
				wchar_t atxt[4] = L"Asc"; if (pds[i].prom == MC14) wcscpy(atxt, L"MC");
				wcscat(first, atxt); wcscat(first, L" ");
			}
			else if (pds[i].prom >= 16 && pds[i].prom < 24)
			{
				wchar_t htxt[120]; wcscpy(htxt, kHCNames[pds[i].prom - 16]);
				wcscat(first, htxt); wcscat(first, L" ");
			}
			else
			{
				// 与 golden newChart.h:7431 一致：行星类 promissor 始终带相位名前缀
				// （含 Conjunctio → "     Conjunctio"），不可按 !CONJUNCTIO 跳过，
				// 否则 conjunctio 方向（如 "Conjunctio Sun"）会比 golden 少一段前缀。
				wcscat(first, kAspectNames[pds[i].promasp]); wcscat(first, L" ");
				wcscat(first, kBodyNames[pds[i].prom]); wcscat(first, L" ");
			}
			wpad(sz, 40, first, 1); wcscat(tuptxt, sz);

			wcscat(tuptxt, L"  "); wcscat(tuptxt, dirtxt); wcscat(tuptxt, L" -->   ");

			wcscpy(first, L"");
			if (pds[i].sigasp == PARALLEL || pds[i].sigasp == CONTRAPARALLEL)
			{
				wchar_t partxt[20] = L"Parallel";
				if (pds[i].parallelaxis == 0 && pds[i].sigasp == CONTRAPARALLEL) wcscpy(partxt, L"Contraparallel");
				wcscat(first, partxt); wcscat(first, L" ");
				wcscat(first, kBodyNames[pds[i].sig]); wcscat(first, L" ");
				if (pds[i].parallelaxis != 0)
				{
					wchar_t angles[4][6] = { L"(Asc)", L"(Dsc)", L"(MC)", L"(IC)" };
					wcscat(first, angles[pds[i].parallelaxis - 12]); wcscat(first, L" ");
				}
			}
			else if (pds[i].sigasp == RAPTPAR || pds[i].sigasp == RAPTCONTRAPAR)
			{
				wcscat(first, L"RaptParallel ");
				wchar_t angles[4][6] = { L"(Asc)", L"(Dsc)", L"(MC)", L"(IC)" };
				wcscat(first, angles[pds[i].parallelaxis - 12]); wcscat(first, L" ");
			}
			else if (pds[i].sig == LOFP) { wcscat(first, L"LoF "); }
			else if (pds[i].sig == SYZP) { wcscat(first, kBodyNames[pds[i].sig]); wcscat(first, L" "); }
			else if (pds[i].sig == CUSTOMER2P) { wcscat(first, L"User2 "); }
			else if (pds[i].sig >= 12 && pds[i].sig < 24)
			{
				wchar_t stxt[120] = { 0 };
				if (pds[i].sig <= 15) wcscpy(stxt, kAngleNames[pds[i].sig - 12]);
				else wcscpy(stxt, kHCNames[pds[i].sig - 16]);
				wcscat(first, stxt); wcscat(first, L" ");
			}
			else
			{
				if (pds[i].sigasp != CONJUNCTIO) { wcscat(first, kAspectNames[pds[i].sigasp]); wcscat(first, L" "); }
				wcscat(first, kBodyNames[pds[i].sig]); wcscat(first, L" ");
			}
			wpad(sz, 30, first, -1); wcscat(tuptxt, sz);

			std::wstring arcstr;
			astro::AppendFmt(arcstr, L"%3.3f \t", pds[i].arc); wcscat(tuptxt, arcstr.c_str());
			std::wstring datestr;
			astro::AppendFmt(datestr, L"%d.%02d.%02d - %02d:%02d:%02d", y, m, d, hour, minute, second);
			wcscat(tuptxt, datestr.c_str());
			wcscat(tuptxt, L"\r\n");
			out += tuptxt;
		}
		return out;
	}

	void run()
	{
		// ramc = RA(MC)；aoasc = ramc+90；dodesc = raic+90（golden 同义）
		EclToEqu(c->mcLonDeg, 0.0, &ramc, &raic /*reuse as decl, 忽略*/);
		raic = ramc + 180.0;
		aoasc = ramc + 90.0;
		dodesc = raic + 90.0;
		calcZodAscMC();
		calcInterPlanetary();   // PD-1b 互行星（golden calcZodPDs 8324 分支）
		calcZodPromAspsInterPlanetary();   // PD-1c 互行星相位方向（prom 带非合相相位名；golden calcZodPDs 8353 分支）
		qsortByArc();
	}
};

std::wstring ComputePrimDirMachineText(const PrimDirParams& p, const PrimDirChartData& c)
{
	PrimDirEngine e;
	e.p = &p;
	e.c = &c;
	e.run();
	return e.print();
}

/* ── AAS 引擎胶水：读全局态 → PrimDirChartData/Params ─────────────────── */
extern CP  cp0;
extern CI  ciMain;
extern IS  is;
extern US  us;
extern Options options;

std::wstring GetPrimDirMachineText()
{
	PrimDirParams p;
	PrimDirChartData c;

	// AAS 的 options 全局默认未被 OptionsInit() 初始化（仅声明、无默认成员初始化器，
	// 且 OptionsInit 全仓未被调用），故 PD 路径必须先显式初始化，否则 promplanets/
	// pdaspects/sigascmc/terms/pdkeys 等全为假/零 → PD 表 0 行。golden 侧 options
	// 由 OptionsInit() 赋默认值；此处对齐同一份默认值。
	options.OptionsInit();

	// 选项映射（直接读 AAS options，其默认值已对齐 golden）
	p.primarydir = options.primarydir;
	p.subzodiacal = options.subzodiacal;
	p.bianchini = options.bianchini;
	for (int i = 0; i < 2; i++) p.sigascmc[i] = options.sigascmc[i];
	for (int i = 0; i < 11; i++) p.pdaspects[i] = options.pdaspects[i];
	for (int i = 0; i < 16; i++) p.promplanets[i] = options.promplanets[i];
	for (int i = 0; i < 12; i++) p.sigplanets[i] = options.sigplanets[i];   // PD-1b
	for (int i = 0; i < 2; i++) p.pdparallels[i] = options.pdparallels[i];
	p.pdsecmotion = options.pdsecmotion;
	p.pdsecmotioniter = options.pdsecmotioniter;
	p.topocentric = options.topocentric;
	for (int i = 0; i < 2; i++) p.zodpromsigasps[i] = options.zodpromsigasps[i];
	p.pdterms = options.pdterms;
	p.pdkeydyn = options.pdkeydyn;
	p.pdkeyd = options.pdkeyd;
	p.pdkeys = options.pdkeys;
	p.selterm = options.selterm;
	memcpy(p.terms, options.terms, sizeof(p.terms));

	// PD-1a 范围：不含平行（SecMotion 对 Moon 已随 options.pdsecmotion 开启，对齐 golden 默认）
	p.pdparallels[0] = p.pdparallels[1] = false;

	// chart 数据
	// c.jd = 本命盘真实铸造 JD，须与 golden PrimDirs ctor 重建盘所用 JD 完全一致
	//（@0203 行星位置已逐位对齐可证），否则 PD 日期 = c.jd + arc*365.2421904 整体偏移。
	// 关键两点（前两次试错已实证）：
	//  (1) MdyToJulian 为「正午锚定」整数 JD（= 当日 0h JD + 0.5），故先 −0.5 还原 0h 基准；
	//  (2) golden 的 ChartInit 对钟面时间施加了时区/夏令时：UT = 本地时间 + zon − dst，
	//      故时间项须按 (tim + zon − dst) 折算小时，而非裸 tim/24。
	// 实测：2436389.0 − 0.5 + (12.0167 − 8)/24 = 2436388.6674 = golden 的 chart jd。
	double tHours = DegMin2DecDeg(ciMain.tim) + DegMin2DecDeg(ciMain.zon) - DegMin2DecDeg(ciMain.dst);
	c.jd = (double)MdyToJulian(ciMain.mon, ciMain.day, ciMain.yea) - 0.5 + tHours / 24.0;
	c.geoLatDeg = DegMin2DecDeg(ciMain.lat);
	c.oblRad = is.rObliquity;
	c.mcLonDeg = is.MC;
	c.nPlanets = 12;

	static const int kAasToGolden[12] = {
		oSun, oMoo, oMer, oVen, oMar, oJup, oSat, oUra, oNep, oPlu, oNoNode, oSoNode
	};
	for (int g = 0; g < 12; g++)
	{
		int a = kAasToGolden[g];
		c.plon[g] = cp0.longitude[a];
		c.plat[g] = cp0.latitude[a];
	}
	// 角度仅作 significator（经 ASC12/MC14/DESC13/IC15 常量传入 create），
	// 不作 promissor；golden calcZodAscMC 仅 i=0..11 行星/TERM+i terms 调 toZodAscMC，
	// 故此处不写 c.plon[12..15]（plon/plat 仅 [12]，越界 UB）。

	return ComputePrimDirMachineText(p, c);
}
