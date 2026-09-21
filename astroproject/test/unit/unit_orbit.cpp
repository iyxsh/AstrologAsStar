// astrolog32_unit_orbit — P2 3D 轨道坐标表单测（no gtest）。
//
// 本特性有**真·原版金样**（原版 `-S` 顶层 CLI 可达；生成器
// test/gen_orig_orbit_goldens.py，比对走 verify_cli 的 orbit 模式）⇒ 单测只做
// **独立于金样**的几何/结构自洽，构成第二道防线：
//   A. 纯函数层（不依赖引擎全局态）
//      1) CompareOrbit 注入数组：行序保持、len == sqrt(x²+y²+z²)、空/非法输入 → 空
//      2) OrbitObjName4 定宽 4 字符名（Sun_/Moon/NoNo/越界→全空格）
//   B. 引擎层（算盘后，同 CLI 路径）
//      3) @0610 头标记 + golden 表头行**逐字节** + 默认可见集 11 行
//      4) 物理自洽：太阳 |r|≈1 AU、月亮 |r|<0.01 AU（地月 0.00257）
//      5) 恒等式 len == sqrt(x²+y²+z²) 逐行 + 黄经 ∈[0,360)
//      6) JSON 结构：{"orbit":{...,"rows":[…]}}，11 条
#include <cstdio>
#include <cstring>
#include <string>
#include <cmath>
#include "../../include/astrolog_lib.h"
#include "../../include/core/orbit.h"
#include "../../include/core/planet.h"
#include "../../include/utils/utils.h"

static int g_fail = 0;
#define CHECK(cond) do { \
    if (!(cond)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); g_fail = 1; } \
} while (0)

static ChartInput mkci(int yea, int mon, int day, const char* tim,
    const char* dst, const char* zon, const char* lon, const char* lat)
{
    ChartInput c = { 0 };
    c.yea = yea; c.mon = mon; c.day = day;
    c.tim = RParseSz(tim, pmTim);
    c.dst = RParseSz(dst, pmDst);
    c.zon = RParseSz(zon, pmZon);
    c.lon = RParseSz(lon, pmLon);
    c.lat = RParseSz(lat, pmLat);
    wcsncpy(c.nam, L"c", 255);
    wcsncpy(c.loc, L"c", 255);
    return c;
}

static std::string narrow(const std::wstring& w)
{
    std::string s;
    for (wchar_t c : w) s += (char)(c < 128 ? c : '?');
    return s;
}

// 抽取机器文本里 "<4字符名>: [a] [b] [c] [d] [e]" 的 5 个数值。
static bool extractRow(const std::string& s, const char* name4, double v[5])
{
    std::string key = std::string(name4) + ": [";
    size_t p = s.find(key);
    if (p == std::string::npos) return false;
    p += key.size() - 1;   /* 停在第一个 '[' */
    return sscanf(s.c_str() + p, "[%lf] [%lf] [%lf] [%lf] [%lf]",
                  &v[0], &v[1], &v[2], &v[3], &v[4]) == 5;
}

// 统计数据行数（形如 "????: [" 开头）。
static int countRows(const std::string& s)
{
    int n = 0;
    size_t pos = 0;
    while (pos < s.size()) {
        size_t e = s.find('\n', pos);
        if (e == std::string::npos) e = s.size();
        std::string ln = s.substr(pos, e - pos);
        if (ln.size() > 7 && ln[4] == ':' && ln[5] == ' ' && ln[6] == '[') n++;
        pos = e + 1;
    }
    return n;
}

int main()
{
    /* ── A1. ComputeOrbit 纯函数 ─────────────────────────────────────── */
    {
        const int objs[2] = { oSun, oMoo };
        double lons[3] = { 0.0, 101.682, 317.446 };
        double sx[3]   = { 0.0, -0.206, 0.002 };
        double sy[3]   = { 0.0,  0.996, -0.002 };
        double sz[3]   = { 0.0,  0.000,  0.000 };

        OrbitResult r = ComputeOrbit(objs, 2, lons, sx, sy, sz, oEar);
        CHECK(r.center == oEar);
        CHECK(r.rows.size() == 2);
        CHECK(r.rows[0].obj == oSun);
        CHECK(r.rows[0].lon == 101.682);
        CHECK(r.rows[1].obj == oMoo);            /* 行序 = 输入序，不排序 */
        double expect = sqrt(0.206 * 0.206 + 0.996 * 0.996);
        CHECK(fabs(r.rows[0].len - expect) < 1e-12);
        CHECK(fabs(r.rows[1].len - sqrt(0.002 * 0.002 + 0.002 * 0.002)) < 1e-12);

        /* 非法输入 → 空 rows（防越界/崩溃） */
        CHECK(ComputeOrbit(nullptr, 0, lons, sx, sy, sz, oEar).rows.empty());
        CHECK(ComputeOrbit(objs, 2, nullptr, sx, sy, sz, oEar).rows.empty());
        CHECK(ComputeOrbit(objs, 2, lons, nullptr, sy, sz, oEar).rows.empty());
        CHECK(ComputeOrbit(objs, 0, lons, sx, sy, sz, oEar).rows.empty());
        /* 越界对象号被跳过（i > cLastMoving） */
        const int bad[1] = { cLastMoving + 5 };
        CHECK(ComputeOrbit(bad, 1, lons, sx, sy, sz, oEar).rows.empty());
    }

    /* ── A2. OrbitObjName4 定宽 4 字符名 ─────────────────────────────── */
    {
        wchar_t nm[4];
        OrbitObjName4(oSun, nm);
        CHECK(nm[0] == L'S' && nm[1] == L'u' && nm[2] == L'n' && nm[3] == L' ');
        OrbitObjName4(oMoo, nm);
        CHECK(nm[0] == L'M' && nm[1] == L'o' && nm[2] == L'o' && nm[3] == L'n');
        OrbitObjName4(oMer, nm);   /* "Mercury" → "Merc" */
        CHECK(nm[3] == L'c');
        OrbitObjName4(oNoNode, nm);
        CHECK(nm[0] == L'N' && nm[3] == L'o');
        OrbitObjName4(-1, nm);
        CHECK(nm[0] == L' ' && nm[3] == L' ');
        OrbitObjName4(NUMBER_OBJECTS + 9, nm);
        CHECK(nm[0] == L' ' && nm[3] == L' ');
    }

    /* ── B. 引擎层（算盘后，与 CLI 同路径）──────────────────────────── */
    ChartInput c = mkci(1958, 7, 4, "12:01", "0", "-8", "-116:23", "39:54");
    GetChartMachineText(c);                 /* 触发算盘 → 填 spacex/y/z + cp0 */
    std::string s = narrow(GetOrbitMachineText());

    /* 3) 头标记 + golden 表头逐字节（该表头 = 原版 sBodyAngle+sAxis 拼接行） */
    CHECK(s.compare(0, 6, "@0610\n") == 0);
    CHECK(s.find("Body    Angle    X axis    Y axis    Z axis    Length\n")
          != std::string::npos);
    CHECK(countRows(s) == 11);              /* 默认可见集：Sun..Pluto + NoNode */

    /* 4) 物理自洽 */
    double v[5];
    CHECK(extractRow(s, "Sun ", v));
    CHECK(v[4] > 0.9 && v[4] < 1.1);        /* 地球-日距离 ≈ 1 AU */
    CHECK(extractRow(s, "Moon", v));
    CHECK(v[4] < 0.01);                     /* 地月 0.00257 AU */
    CHECK(extractRow(s, "NoNo", v));

    /* 5) 恒等式与黄经范围（逐行用 JSON 侧的 9 位精度复核 TEXT 的 3 位） */
    const char* names[11] = { "Sun ", "Moon", "Merc", "Venu", "Mars",
                              "Jupi", "Satu", "Uran", "Nept", "Plut", "NoNo" };
    for (int i = 0; i < 11; i++) {
        CHECK(extractRow(s, names[i], v));
        double len = sqrt(v[1] * v[1] + v[2] * v[2] + v[3] * v[3]);
        CHECK(fabs(len - v[4]) < 1e-3);     /* %7.3f 打印精度内 */
        CHECK(v[0] >= 0.0 && v[0] < 360.0); /* 黄经已归一 */
    }

    /* 6) JSON 结构 */
    std::string j = GetOrbitJSON();
    CHECK(j.find("\"orbit\"") != std::string::npos);
    CHECK(j.find("\"center\":") != std::string::npos);
    CHECK(j.find("\"rows\"") != std::string::npos);
    int cnt = 0; size_t p = 0;
    while ((p = j.find("\"name\":\"", p)) != std::string::npos) { cnt++; p++; }
    CHECK(cnt == 11);

    if (g_fail == 0)
        printf("unit_orbit: ALL CHECKS PASSED\n");
    else
        printf("unit_orbit: FAILURES PRESENT\n");
    return g_fail ? 1 : 0;
}
