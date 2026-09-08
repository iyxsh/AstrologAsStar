/* L1 共享领域层契约测试（见 docs/RE-ARCHITECTURE-PLAN.md §3.1 铁律）。
 *
 * 目的：把全仓最容易漂移的三件事钉死为可执行契约——
 *   ① 经度符号：ChartInput.lon 西正 → GeoOf 给出东正；
 *   ② 时区口径：UT = local + zon − dst（zon 西正）；
 *   ③ 传统 7 星守护表与落座算法只有一份（astro:: 而非各 mode 内联）。
 * 任何一处被改动而破坏契约，本测试立即失败。
 */
#include "../../include/core/domain.h"
#include "../../include/utils/utils.h"
#include "../../swe/swisseph/swephexp.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

static int gFail = 0;
#define CHECK(cond) do { if (!(cond)) { \
	printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); gFail++; } } while (0)

static void SetBeijing(ChartInput& ci)
{
	memset(&ci, 0, sizeof(ci));
	ci.mon = 7; ci.day = 4; ci.yea = 1958;
	ci.tim = 12.01;          /* 12:01（度分格式 → 12.016667h） */
	ci.dst = 0.0;
	ci.zon = -8.0;           /* 东八区，西正 */
	ci.lon = -116.23;        /* 北京西经记法（西正） */
	ci.lat = 39.54;          /* 北纬 39:54 */
}

int main()
{
	/* ---------- ① 角度 ---------- */
	CHECK(fabs(astro::Norm360(-30.0) - 330.0) < 1e-9);
	CHECK(fabs(astro::Norm360(725.0) - 5.0) < 1e-9);
	CHECK(fabs(astro::AngDiff(350.0, 10.0) - 20.0) < 1e-9);
	CHECK(fabs(astro::AngDiff(0.0, 180.0) - 180.0) < 1e-9);

	CHECK(astro::SignIndexOf(0.0) == 0);      /* Ari */
	CHECK(astro::SignIndexOf(29.99) == 0);
	CHECK(astro::SignIndexOf(30.0) == 1);     /* Tau */
	CHECK(astro::SignIndexOf(359.9) == 11);   /* Psc */
	CHECK(astro::SignIndexOf(-10.0) == 11);   /* 350° → Psc */
	CHECK(astro::NormSign(-1) == 11);
	CHECK(astro::NormSign(12) == 0);

	/* ---------- ③ 守护星表 / 缩写 ---------- */
	CHECK(astro::SignTraditionalRuler(0) == 4);  /* Ari → Mars */
	CHECK(astro::SignTraditionalRuler(1) == 3);  /* Tau → Venus */
	CHECK(astro::SignTraditionalRuler(2) == 2);  /* Gem → Mercury */
	CHECK(astro::SignTraditionalRuler(3) == 1);  /* Cnc → Moon */
	CHECK(astro::SignTraditionalRuler(4) == 0);  /* Leo → Sun */
	CHECK(astro::SignTraditionalRuler(9) == 6);  /* Cap → Saturn */
	CHECK(astro::SignTraditionalRuler(10) == 6); /* Aqr → Saturn */
	CHECK(astro::SignTraditionalRuler(11) == 5); /* Psc → Jupiter */
	/* 落座守护闭环：任一黄经的落座之主星必须稳定 */
	for (double lon = 0.0; lon < 360.0; lon += 7.5)
		CHECK(astro::SignTraditionalRuler(astro::SignIndexOf(lon)) ==
			astro::SignTraditionalRuler(astro::SignIndexOf(lon + 360.0)));

	CHECK(strcmp(astro::PlanetAbbr(0), "Sun") == 0);
	CHECK(strcmp(astro::PlanetAbbr(6), "Sat") == 0);
	CHECK(strcmp(astro::SignAbbr(0), "Ari") == 0);
	CHECK(strcmp(astro::SignAbbr(11), "Psc") == 0);

	/* ---------- ①② 地理 / 时区 ---------- */
	ChartInput ci;
	SetBeijing(ci);

	astro::Geo g = astro::GeoOf(ci);
	CHECK(fabs(g.lonEastDeg - 116.3833333) < 1e-4);  /* 西正 -116:23 → 东正 +116.3833 */
	CHECK(fabs(g.latDeg - 39.9) < 1e-4);

	/* UT = local + zon − dst = 12:01 + (−8) − 0 = 04:01 UT */
	double jd = astro::JulianUTOf(ci);
	int y, m, d; double hh;
	swe_revjul(jd, 1, &y, &m, &d, &hh);
	CHECK(y == 1958 && m == 7 && d == 4);
	CHECK(fabs(hh - 4.0166667) < 1e-4);
	/* 与 JulianUT 显式参数形式必须完全一致 */
	CHECK(fabs(astro::JulianUT(ci.mon, ci.day, ci.yea, ci.tim, ci.dst, ci.zon) - jd) < 1e-12);

	/* ---------- 盘上下文（唯一 swe_houses 出口） ---------- */
	astro::ChartContext ctx = astro::BuildContext(ci, 'P');
	CHECK(ctx.valid);
	CHECK(fabs(ctx.jdUT - jd) < 1e-12);
	CHECK(fabs(ctx.geo.lonEastDeg - g.lonEastDeg) < 1e-12);
	CHECK(ctx.asc >= 0.0 && ctx.asc < 360.0);
	CHECK(ctx.mc >= 0.0 && ctx.mc < 360.0);
	for (int i = 1; i <= 12; i++)
		CHECK(ctx.cusp[i] >= 0.0 && ctx.cusp[i] < 360.0);
	/* 上升必须与 ascmc[0] 归一后一致 */
	CHECK(fabs(ctx.asc - astro::Norm360(ctx.ascmc[0])) < 1e-12);

	if (gFail == 0) { printf("unit_domain: ALL CHECKS PASSED\n"); return 0; }
	printf("unit_domain: %d CHECK(S) FAILED\n", gFail);
	return 1;
}
