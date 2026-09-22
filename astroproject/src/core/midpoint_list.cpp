// P2 次级盘型第四片 —— 中点列表（golden -m，@0613）。实现见 include/core/midpoint_list.h。
//
// 与 -S/-Z/-l 不同：本模块是**纯读取**主盘 cp0.longitude[]，不驱动引擎、不改写全局态
// （golden ChartMidpoint 也不改盘，仅读 cp0 + 用预填的 aspect grid 取中点黄经；本实现
// 直接用公式算中点，等价但不依赖 grid）。退出无任何副作用。
#include "../../include/core/midpoint_list.h"
#include "../../include/core/planet.h"        /* cObj / ignore1 / oLil / oEar / NUMBER_OBJECTS */
#include "../../include/models/chart_data.h"  /* CP */
#include "../../include/models/settings.h"    /* US */
#include "../../include/utils/utils.h"        /* Mod / Midpoint / MinDistance / Z2Sign /
                                               * RSgn / FIgnore / cObj 等 */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>
#include <string>
#include <vector>
#include <algorithm>

/* 引擎全局态（同 core/sector.cpp / orbit.cpp / horizon.cpp）。 */
extern CP  cp0;
extern US  us;             /* FIgnore 宏展开引用 us.objCenter，必须可见 */

struct MidRow
{
	int    count;     /* 输出序号（1-based，按黄经升序） */
	double mid;       /* 中点黄经，度 [0,360) */
	int    obj1, obj2;
	int    sign1, sign2;   /* Z2Sign(lon)+1，1..12 */
	int    ret1, ret2;     /* RSgn(vel) 符号：>0 顺行 / <0 逆行 / 0 无速度 */
	int    span;      /* MinDistance(lon1,lon2)*60，弧分（**截断**，非四舍五入） */
};

/* 计算整张盘的中点列表（黄金公式 + 升序排序）。 */
static void computeMidpoints(std::vector<MidRow>& out)
{
	out.clear();
	std::vector<std::pair<int, int>> pairs;
	/* ★ golden ChartMidpoint @astrolog.cpp:38657 的过滤口径：只判 !FIgnore，
	 *   无 FThing 检查；i 上界为 cObj（不含），j 上界为 cObj（含）。
	 *   注意：golden 用外层循环 i<cObj、内层 j=i+1..cObj，与本循环等价
	 *   （i==cObj 时内层不执行，pair 集合一致）。 */
	for (int i = 0; i < cObj; i++) {
		if (FIgnore(i))
			continue;
		for (int j = i + 1; j <= cObj; j++) {
			if (FIgnore(j))
				continue;
			pairs.push_back({ i, j });
		}
	}
	for (const auto& pr : pairs) {
		int i = pr.first, j = pr.second;
		/* ★ golden FCreateGridRelation(TRUE) 的中点存储公式（精确复刻，勿 round 改写）：
		 *   l = Mod(Midpoint(cp2.long[j], cp1.long[i]));  单盘 cp1==cp2==cp0
		 *   k = int(l); n = k/30+1; v = int((l - (k/30)*30)*60);
		 *   m = (n-1)*1800 + v;  可证 m == floor(l*60)。 */
		double l = Mod(Midpoint(cp0.longitude[j], cp0.longitude[i]));
		int k = (int)l;
		int n = k / 30 + 1;
		int v = (int)((l - (double)(k / 30) * 30.0) * 60.0);
		int m = (n - 1) * 1800 + v;
		double mid = m / 60.0;
		/* ★ golden 跨度 m = (int)(MinDistance(...)*60.0) 是**截断**，非四舍五入。 */
		double span = MinDistance(cp0.longitude[i], cp0.longitude[j]) * 60.0;
		int spanI = (int)span;
		MidRow r;
		r.count = 0;
		r.mid = mid;
		r.obj1 = i;  r.obj2 = j;
		r.sign1 = Z2Sign(cp0.longitude[i]);
		r.sign2 = Z2Sign(cp0.longitude[j]);
		r.ret1 = (int)RSgn(cp0.vel_longitude[i]);
		r.ret2 = (int)RSgn(cp0.vel_longitude[j]);
		r.span = spanI;
		out.push_back(r);
	}
	/* 排序 == golden 迭代选择：先按 m_arcmin 升序，相等按 (obj1, obj2) 升序。
	 * golden 每轮取剩余最小 m、ties 取嵌套 (i,j) 扫描首个 ⇒ 与 (obj1,obj2) 升序等价。 */
	std::sort(out.begin(), out.end(), [](const MidRow& a, const MidRow& b) {
		int ma = (int)(a.mid * 60.0 + 0.5);
		int mb = (int)(b.mid * 60.0 + 0.5);
		if (ma != mb) return ma < mb;
		if (a.obj1 != b.obj1) return a.obj1 < b.obj1;
		return a.obj2 < b.obj2;
	});
	for (size_t k = 0; k < out.size(); k++)
		out[k].count = (int)(k + 1);
}

ASTROLOG32_API std::wstring GetMidpointListMachineText()
{
	std::vector<MidRow> rows;
	computeMidpoints(rows);
	std::wstring w;
	wchar_t wb[512];

	/* ── @0613 机读块（供 verify_cli 与 golden -m 对拍）──
	 * TSV：count mid_deg obj1 obj2 sign1 sign2 ret1 ret2 span_arcmin。
	 * verify_cli 解析 golden 人类 -m 表的（中点黄经, 跨度）数值与 @0613 块逐行对拍，
	 * 规避对象名/括号等人类格式脆弱性。 */
	w += L"@0613\n";
	w += L"# midpoint list (golden -m; every object pair midpoint)\n";
	swprintf(wb, sizeof(wb) / sizeof(wb[0]), L"# rows=%d\n", (int)rows.size());
	w += wb;
	w += L"# count\tmid_deg\tobj1\tobj2\tsign1\tsign2\tret1\tret2\tspan_arcmin\n";
	for (const MidRow& r : rows) {
		swprintf(wb, sizeof(wb) / sizeof(wb[0]),
		         L"%d\t%.6f\t%d\t%d\t%d\t%d\t%d\t%d\t%d\n",
		         r.count, r.mid, r.obj1, r.obj2,
		         r.sign1, r.sign2, r.ret1, r.ret2, r.span);
		w += wb;
	}
	return w;
}
