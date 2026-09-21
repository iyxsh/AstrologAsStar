// P2 次级盘型第一片 —— 3D 轨道坐标表（对齐 golden astrolog.cpp:40598 ChartOrbit，
// 2026-09-21）。算法要点 / 行选条件 / 已知怪癖见 include/core/orbit.h 顶部注释
// （单一事实源），本文件只放实现。
#include "../../include/core/orbit.h"
#include "../../include/core/planet.h"        /* tObjShortName / ignore1 / NUMBER_OBJECTS */
#include "../../include/core/chart.h"
#include "../../include/models/chart_data.h"  /* CP */
#include "../../include/models/settings.h"    /* US */
#include "../../include/utils/utils.h"        /* FThing / cLastMoving */

#include <math.h>
#include <stdio.h>
#include <string.h>

/* 引擎全局态（同 core/planet.cpp 的取用方式）：spacex/y/z 由算盘阶段
 * （core/ephemeris.cpp:263 SphToRec）填充，cp0.longitude 为主盘黄经。 */
extern double spacex[];
extern double spacey[];
extern double spacez[];
extern CP cp0;
extern US us;

/* ── 对象名 → 4 字符定宽 ────────────────────────────────────────────────
 * 口径与 core/ephemtable.cpp 的 AppendObjName 一致：取 tObjShortName 前 4
 * 字符，不足补空格。golden 是 chObj3(i) 三字符 + tObjShortName[i][3] 拼成
 * 4 个 %c，与本函数逐字节等价。越界 ⇒ 全空格。 */
void OrbitObjName4(int obj, wchar_t out[4])
{
	const char* nm = (obj >= 0 && obj < NUMBER_OBJECTS) ? tObjShortName[obj] : "";
	int len = 0;
	while (nm && nm[len])
		len++;
	/* ★ 按实长填充：绝不读取超出串尾的字节（空串 "" 仅 1 字节，
	 *   旧写法 nm[i](i>=1) 会越界读到相邻字面量 ⇒ 非空格垃圾）。 */
	for (int i = 0; i < 4; i++)
		out[i] = (i < len) ? (wchar_t)(unsigned char)nm[i] : L' ';
}

/* ── 纯函数核心 ──────────────────────────────────────────────────────── */
OrbitResult ComputeOrbit(const int* objs, int nObj,
	const double* lons, const double* sx, const double* sy, const double* sz,
	int center)
{
	OrbitResult r;
	r.center = center;
	if (!objs || nObj <= 0 || !lons || !sx || !sy || !sz)
		return r;

	r.rows.reserve((size_t)nObj);
	for (int k = 0; k < nObj; k++) {
		int i = objs[k];
		if (i < 0 || i > cLastMoving)
			continue;
		OrbitRow row;
		row.obj = i;
		row.lon = lons[i];
		row.x   = sx[i];
		row.y   = sy[i];
		row.z   = sz[i];
		row.len = sqrt(row.x * row.x + row.y * row.y + row.z * row.z);
		r.rows.push_back(row);
	}
	return r;
}

/* ── 行选：忠实照抄原版 `i<=cLastMoving && !ignore[i] && FThing(i)` ────
 * 本仓 ignore1[] 即原版 ignore[]（默认值逐字节一致，见 core/planet.cpp:27）。
 * ⚠ 勿"优化"成固定对象表：与 -R 组合时行集合必须随之变化（同源条件）。 */
static void CollectOrbitObjs(std::vector<int>& objs)
{
	for (int i = 0; i <= cLastMoving; i++) {
		if (ignore1[i] || !FThing(i))
			continue;
		objs.push_back(i);
	}
}

/* 取当前盘的行集合（算盘后调用）。 */
static OrbitResult OrbitFromEngine()
{
	std::vector<int> objs;
	CollectOrbitObjs(objs);
	return ComputeOrbit(objs.empty() ? nullptr : &objs[0], (int)objs.size(),
		cp0.longitude, spacex, spacey, spacez, us.objCenter);
}

/* ── 机器文本 @0610（供 astrolog32-cli --orbit 与金样/回归对拍）─────────
 * 表头与数据行**逐字节等于** golden `-S -os` 的输出行；本仓额外加 `@0610`
 * 与 `#` 元数据行（对拍器按 `#` 行剥除，不影响逐行比对）。 */
ASTROLOG32_API std::wstring GetOrbitMachineText()
{
	OrbitResult r = OrbitFromEngine();
	wchar_t wb[256];
	std::wstring w;

	w += L"@0610\n";
	w += L"# orbit (3D rectangular coordinates, AU; origin = objCenter)\n";
	swprintf(wb, sizeof(wb) / sizeof(wb[0]),
		L"# center=%d rows=%d\n", r.center, (int)r.rows.size());
	w += wb;

	/* 表头：golden sBodyAngle + sAxis 两条资源串拼接后的**同一行**（见头文件注释）。 */
	w += L"Body    Angle    X axis    Y axis    Z axis    Length\n";

	for (size_t k = 0; k < r.rows.size(); k++) {
		const OrbitRow& o = r.rows[k];
		wchar_t nm[4];
		OrbitObjName4(o.obj, nm);
		swprintf(wb, sizeof(wb) / sizeof(wb[0]),
			L"%c%c%c%c: [%7.3f] [%7.3f] [%7.3f] [%7.3f] [%7.3f]\n",
			nm[0], nm[1], nm[2], nm[3], o.lon, o.x, o.y, o.z, o.len);
		w += wb;
	}
	return w;
}

/* ── JSON 通道 ──────────────────────────────────────────────────────── */
ASTROLOG32_API std::string GetOrbitJSON()
{
	OrbitResult r = OrbitFromEngine();
	char buf[512];
	std::string s;

	s += "{\"orbit\":{";
	snprintf(buf, sizeof(buf), "\"center\":%d,\"rows\":[", r.center);
	s += buf;

	for (size_t k = 0; k < r.rows.size(); k++) {
		const OrbitRow& o = r.rows[k];
		wchar_t wn[4];
		char nm[5];
		OrbitObjName4(o.obj, wn);
		for (int i = 0; i < 4; i++)
			nm[i] = (wn[i] >= 32 && wn[i] < 127) ? (char)wn[i] : ' ';
		/* 去尾空格：JSON 里 "Sun"/"Moon"/"Merc"… 更可读（TEXT 侧保持 4 字符定宽）。 */
		int end = 4;
		while (end > 0 && nm[end - 1] == ' ')
			end--;
		nm[end] = 0;

		snprintf(buf, sizeof(buf),
			"%s{\"obj\":%d,\"name\":\"%s\",\"lon\":%.9f,\"x\":%.9f,"
			"\"y\":%.9f,\"z\":%.9f,\"len\":%.9f}",
			(k ? "," : ""), o.obj, nm, o.lon, o.x, o.y, o.z, o.len);
		s += buf;
	}
	s += "]}}";
	return s;
}
