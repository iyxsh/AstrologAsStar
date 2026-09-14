// astrolog32_unit_dynamic_json — P2/A8-A9 动态盘 JSON 通道单测（no gtest）。
//
// 覆盖 5 个此前只有 @0203 文本、缺 JSON 变体的动态盘 API：
//   GetProgressedJSON / GetTransitJSON / GetSolarArcJSON /
//   GetSolarReturnJSON / GetLunarReturnJSON
// 校验两条：
//   1) 封套有效：返回以 {"app": 起、含 "objects":[ 与 "houses":{（与 BuildChartJSON 同构）。
//   2) 身份恒等：动态盘在 delta=0 / 返照 边界上，关键体（Sun/Moo）黄经与本命一致
//      （误差阈值按 A8/A9 文档给定的解算精度：太阳返照 ~5e-4°，月亮返照 ~1.5e-3°，
//       此处留 10× 余量判定通道未引入漂移）。
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <string>
#include "../../include/astrolog_lib.h"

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
    wcsncpy(c.nam, L"bj-1958", 255);
    wcsncpy(c.loc, L"Beijing", 255);
    return c;
}

/* 从 BuildChartJSON 输出取某对象黄经（对象名 3 字母，如 "Sun"/"Moo"）。 */
static double jsonLon(const std::string& j, const char* name)
{
    char pat[32]; snprintf(pat, sizeof(pat), "\"name\":\"%s\"", name);
    size_t p = j.find(pat);
    if (p == std::string::npos) return -1e9;
    size_t l = j.find("\"longitude\":", p);
    if (l == std::string::npos) return -1e9;
    l += strlen("\"longitude\":");
    return atof(j.c_str() + l);
}

/* 封套有效性：与 BuildChartJSON 结构一致。 */
static bool envelope(const std::string& j)
{
    return j.size() > 10
        && j.compare(0, 7, "{\"app\":") == 0
        && j.find("\"objects\":[") != std::string::npos
        && j.find("\"houses\":{") != std::string::npos;
}

static double circ(double a, double b)   /* a-b 最短环距（度） */
{
    double d = a - b;
    while (d > 180.0) d -= 360.0;
    while (d < -180.0) d += 360.0;
    return d;
}

int main(void)
{
    SetSilent(true);
    initEnv();

    ChartInput nat = mkci(1958, 7, 4, "12:01", "0", "-8", "-116:23", "39:54");

    /* 本命基准（JSON 通道） */
    std::string natJ = GetChartJSON(nat);
    CHECK(envelope(natJ));
    double sunNat = jsonLon(natJ, "Sun");
    double mooNat = jsonLon(natJ, "Moo");
    CHECK(sunNat > -1e8 && mooNat > -1e8);

    /* 1) 次限 JSON：delta=0 恒等（推进目标 == 本命自身 → Sun/Moo 恒等） */
    {
        std::string j = GetProgressedJSON(nat, 7, 4, 1958, "12:01", nat.dst, nat.zon);
        CHECK(envelope(j));
        double s = jsonLon(j, "Sun"), m = jsonLon(j, "Moo");
        CHECK(s > -1e8 && m > -1e8);
        CHECK(fabs(circ(s, sunNat)) < 1e-6);
        CHECK(fabs(circ(m, mooNat)) < 1e-6);
        fprintf(stderr, "  progressed(delta0): Sun circ=%.2e Moo circ=%.2e\n",
            circ(s, sunNat), circ(m, mooNat));
    }

    /* 2) 行运 JSON：对 natal 时刻行运 ≡ 本命（Sun/Moo 恒等） */
    {
        std::string j = GetTransitJSON(nat);
        CHECK(envelope(j));
        double s = jsonLon(j, "Sun"), m = jsonLon(j, "Moo");
        CHECK(s > -1e8 && m > -1e8);
        CHECK(fabs(circ(s, sunNat)) < 1e-6);
        CHECK(fabs(circ(m, mooNat)) < 1e-6);
    }

    /* 3) 太阳弧 JSON：mode=2 到本命日期 → 弧≈0 → Sun/Moo 恒等 */
    {
        std::string j = GetSolarArcJSON(nat, 7, 4, 1958, "12:01", 2, nat.dst, nat.zon);
        CHECK(envelope(j));
        double s = jsonLon(j, "Sun"), m = jsonLon(j, "Moo");
        CHECK(s > -1e8 && m > -1e8);
        CHECK(fabs(circ(s, sunNat)) < 1e-6);
        CHECK(fabs(circ(m, mooNat)) < 1e-6);
    }

    /* 4) 太阳返照 JSON：2026 返照盘 Sun == 本命 Sun（身份恒等，5e-4° 解算精度留余量） */
    {
        std::string j = GetSolarReturnJSON(nat, 2026);
        CHECK(envelope(j));
        double s = jsonLon(j, "Sun");
        CHECK(s > -1e8);
        double d = fabs(circ(s, sunNat));
        CHECK(d < 5e-3);
        fprintf(stderr, "  solar-return Sun circ=%.6f deg (nat=%.4f ret=%.4f)\n",
            d, sunNat, s);
    }

    /* 5) 月亮返照 JSON：2026-07（双月返月）返照盘 Moo == 本命 Moo（1.4e-3° 解算精度留余量） */
    {
        std::string j = GetLunarReturnJSON(nat, 2026, 7);
        CHECK(envelope(j));
        double m = jsonLon(j, "Moo");
        CHECK(m > -1e8);
        double d = fabs(circ(m, mooNat));
        CHECK(d < 2e-2);
        fprintf(stderr, "  lunar-return Moo circ=%.6f deg (nat=%.4f ret=%.4f)\n",
            d, mooNat, m);
    }

    if (g_fail) {
        fprintf(stderr, "FAIL unit_dynamic_json\n");
        return 1;
    }
    fprintf(stderr, "PASS unit_dynamic_json: 5 dynamic-chart JSON channels (envelope + identity)\n");
    return 0;
}
