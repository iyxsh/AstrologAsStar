// P1-R 互容 / 接纳 Reception（对齐 golden astrolog.cpp:8761 Reception()，2026-09-10）。
// 算法要点见 include/core/reception.h 顶部注释（单一事实源，此处不复述）。
#include "../../include/core/reception.h"
#include "../../include/core/domain.h"       /* astro::* */
#include "../../include/core/chart.h"        /* ppower1 */
#include "../../include/core/planet.h"       /* rAspInf */
#include "../../include/utils/utils.h"       /* GetOrb */
#include "../../include/core/aspects.h"      /* extern US us（GetOrb/ppower 同路径） */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <string>

using astro::SignIndexOf;
using astro::SignTraditionalRuler;
using astro::SignExaltationRuler;
using astro::PlanetAbbr;
using astro::AppendFmt;

/* 对象号 1..7 → 缩写（Sun..Sat） */
static const char* ObjAbbr(int obj)
{
	return (obj >= 1 && obj <= 7) ? PlanetAbbr(obj - 1) : "?";
}

const char* ReceptionKindName(int kind)
{
	return kind == RECP_EXALTATION ? "exaltation" : "domicile";
}

/* 七政下标上限（oSun..oSat）；原版循环是 0..7（含 oEar），但 oEar 默认在
 * 忽略集内、且七政守护/擢升表不涉地球，故本实现取 1..7 并在头文件注明。 */
#define RECP_OBJ_HI 7

ReceptionResult ComputeReception(const ChartInput& natal,
	const GridInfo* gridIn, const double* lons)
{
	ReceptionResult res;
	res.requireAspect = (gridIn != nullptr);

	double tmp[8];
	if (!lons) {
		if (!astro::TraditionalPlanetLons(astro::JulianUTOf(natal), tmp))
			return res;
		lons = tmp;
	}

	/* 落座（0..11）与原版 Z2Sign 1 基等价，只是索引基不同 */
	int sgn[8];
	for (int p = 1; p <= RECP_OBJ_HI; p++)
		sgn[p] = SignIndexOf(lons[p]);

	/* 原版：先按 (i,j) 全扫描收集，再按力量降序逐个输出。
	 * 这里先收集，最后统一排序（gridIn 为空时保持扫描序）。 */
	struct Cand {
		int i, j, kind, received, receiver, mutual, aspect;
		double p;
	};
	std::vector<Cand> cands;

	for (int i = 1; i <= RECP_OBJ_HI; i++) {
		for (int j = 1; j < i; j++) {
			int k = 0;
			if (gridIn) {
				k = gridIn->n[j][i];
				if (!k) continue;                     /* 无相位 → 原版跳过 */
			}

			/* 入庙 */
			{
				int j1 = SignTraditionalRuler(sgn[j]) + 1;   /* → 1..7 对象号 */
				int i1 = SignTraditionalRuler(sgn[i]) + 1;
				bool byI = (j1 == i);      /* i 主宰 j 的落座 → j 被 i 接纳 */
				bool byJ = (i1 == j);      /* j 主宰 i 的落座 → i 被 j 接纳 */
				if (byI || byJ) {
					Cand c;
					c.i = i; c.j = j; c.kind = RECP_DOMICILE;
					c.mutual = (byI && byJ) ? 1 : 0;
					/* 原版：互容时统一输出 (ihi, jhi) 序；单向时输出被接纳者在前 */
					c.received = byI ? j : i;
					c.receiver = byI ? i : j;
					c.aspect = k;
					c.p = 0.0;
					if (k) {
						double ip = ppower1[i], jp = ppower1[j];
						int orb = gridIn->v[j][i];
						double o = GetOrb(i, j, k);
						c.p = rAspInf[k] * sqrt(ip * jp) * (1.0 - fabs((double)orb) / 60.0 / o);
					}
					cands.push_back(c);
				}
			}

			/* 擢升 */
			{
				int ej = SignExaltationRuler(sgn[j]);
				int ei = SignExaltationRuler(sgn[i]);
				bool byI = (ej >= 0 && (ej + 1) == i);
				bool byJ = (ei >= 0 && (ei + 1) == j);
				if (byI || byJ) {
					Cand c;
					c.i = i; c.j = j; c.kind = RECP_EXALTATION;
					c.mutual = (byI && byJ) ? 1 : 0;
					c.received = byI ? j : i;
					c.receiver = byI ? i : j;
					c.aspect = k;
					c.p = 0.0;
					if (k) {
						double ip = ppower1[i], jp = ppower1[j];
						int orb = gridIn->v[j][i];
						double o = GetOrb(i, j, k);
						c.p = rAspInf[k] * sqrt(ip * jp) * (1.0 - fabs((double)orb) / 60.0 / o);
					}
					cands.push_back(c);
				}
			}
		}
	}

	/* 原版按力量降序（同分按扫描序稳定）；无 grid 时 p 恒 0 → 稳定保持扫描序 */
	if (gridIn) {
		for (size_t a = 1; a < cands.size(); a++) {
			Cand key = cands[a];
			size_t b = a;
			while (b > 0 && cands[b - 1].p < key.p) { cands[b] = cands[b - 1]; b--; }
			cands[b] = key;
		}
	}

	for (size_t t = 0; t < cands.size(); t++) {
		ReceptionRow r;
		r.rank = (int)t;
		r.kind = cands[t].kind;
		r.a = cands[t].i;
		r.b = cands[t].j;
		r.received = cands[t].received;
		r.receiver = cands[t].receiver;
		r.mutual = cands[t].mutual != 0;
		r.aspect = cands[t].aspect;
		res.rows.push_back(r);
	}
	return res;
}

/* ---------------- 机器文本 @0607 / JSON ---------------- */

std::wstring GetReceptionMachineText(const ChartInput& natal, const GridInfo* gridIn)
{
	ReceptionResult r = ComputeReception(natal, gridIn, nullptr);

	std::wstring s;
	s += L"@0607\n";
	AppendFmt(s, L"# mode: reception\n");
	AppendFmt(s, L"# require_aspect=%d count=%d\n",
		r.requireAspect ? 1 : 0, (int)r.rows.size());
	for (size_t i = 0; i < r.rows.size(); i++) {
		const ReceptionRow& w = r.rows[i];
		AppendFmt(s, L"R %d kind=%hs %hs<-%hs%s%s\n",
			w.rank, ReceptionKindName(w.kind),
			ObjAbbr(w.received), ObjAbbr(w.receiver),
			w.mutual ? " MUTUAL" : "", w.aspect ? "" : "");
	}
	return s;
}

std::string GetReceptionJSON(const ChartInput& natal, const GridInfo* gridIn)
{
	ReceptionResult r = ComputeReception(natal, gridIn, nullptr);

	char buf[512];
	std::string out = "{\"reception\":{";
	snprintf(buf, sizeof(buf), "\"require_aspect\":%s,\"count\":%d,",
		r.requireAspect ? "true" : "false", (int)r.rows.size());
	out += buf;

	out += "\"rows\":[";
	for (size_t i = 0; i < r.rows.size(); i++) {
		const ReceptionRow& w = r.rows[i];
		snprintf(buf, sizeof(buf),
			"%s{\"rank\":%d,\"kind\":\"%s\",\"received\":\"%s\",\"receiver\":\"%s\","
			"\"mutual\":%s,\"aspect\":%d}",
			i ? "," : "", w.rank, ReceptionKindName(w.kind),
			ObjAbbr(w.received), ObjAbbr(w.receiver),
			w.mutual ? "true" : "false", w.aspect);
		out += buf;
	}
	out += "]}}";
	return out;
}
