// astrolog32_unit_harmonic — P2/A11 泛音盘（Harmonic chart / 原版 `-x N`）单测
// （no gtest）。
//
// 验收纪律：本模式是**有原版真金样**的一类（原版 `-x N` 命令行可达，CastChart 内
// 做 lon' = Mod(lon×N)），故此处锁死四类断言：
//   1) N==1 恒等：GetHarmonicJSON(ci,1.0) 与 GetChartJSON(ci) **逐字节一致**。
//   2) 变换语义：lon' == Mod(lon×N) 逐对象吻合（星体 + 非 quirk 宫头）。
//   3) 宫头 quirk：IC/5th/6th/Des/8th/9th 六项**保持不变**（@0203/JSON 写行器对
//      对象索引 25..30 读 cp0.cusp_pos[]，而泛音只乘 cp0.longitude[]）。
//   4) 真金样锚点：bj-1958 N=3 的 Sun/Moo/Asc/Mid 黄经与 golden 逐位吻合。
// 附加：值域 [0,360)；调用后不泄漏（后续普通盘与本命基准仍逐字节一致）。
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <cmath>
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

/* 从 BuildChartJSON 输出取某对象黄经（对象名 3 字母，如 "Sun"/"IC "）。 */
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

static double mod360(double x)
{
    double r = std::fmod(x, 360.0);
    return r < 0.0 ? r + 360.0 : r;
}

int main(void)
{
    SetSilent(true);
    initEnv();

    ChartInput nat = mkci(1958, 7, 4, "12:01", "0", "-8", "-116:23", "39:54");
    std::string base = GetChartJSON(nat);

    /* ---- 1) N==1 恒等（--harmonic 1 == 默认盘，逐字节）---- */
    std::string h1 = GetHarmonicJSON(nat, 1.0);
    CHECK(h1 == base);

    /* ---- 2) 变换语义 lon' == Mod(lon×N)（星体 + 非 quirk 宫头）---- */
    const double N = 3.0;
    std::string h3 = GetHarmonicJSON(nat, N);
    const char* tr[] = { "Sun", "Moo", "Mer", "Ven", "Mar", "Jup", "Sat", "Ura",
                         "Nep", "Plu", "NoN", "For", "Asc", "2nd", "3rd",
                         "Mid", "11t", "12t" };
    for (unsigned k = 0; k < sizeof(tr) / sizeof(tr[0]); k++) {
        double b = jsonLon(base, tr[k]);
        double h = jsonLon(h3, tr[k]);
        CHECK(b > -1e8 && h > -1e8);
        CHECK(std::fabs(h - mod360(b * N)) < 5e-8);    /* 模 360 逐对象恒等 */
        CHECK(h >= 0.0 && h < 360.0);                  /* 值域 */
    }

    /* ---- 3) 宫头 quirk：索引 25..30 读 cusp_pos，泛音下**不变** ---- */
    const char* quirk[] = { "IC ", "5th", "6th", "Des", "8th", "9th" };
    for (unsigned k = 0; k < sizeof(quirk) / sizeof(quirk[0]); k++) {
        double b = jsonLon(base, quirk[k]);
        double h = jsonLon(h3, quirk[k]);
        CHECK(b > -1e8 && h > -1e8);
        CHECK(std::fabs(h - b) < 1e-9);                /* 完全不变（非 ×N） */
    }

    /* ---- 4) 真金样锚点（bj-1958-1204 `--o0 + -x 3`，9 位小数）---- */
    /* golden（DE431 文件制档，data/ephe 部署后）：
     *   Sun 5Aqu2.804940294 / Moo 22Sco20.282163769 /
     *   Asc 19Lib54.350075720 / Mid 22Cap51.699551382
     * ★ Moshier 档旧值 Sun 2.804467417 / Moo 20.285487911（见 ACCURACY-BASELINE §6）；
     *   Asc/Mid/IC 由恒星时决定，与行星星历无关，故两档不变。 */
    CHECK(std::fabs(jsonLon(h3, "Sun") - (300.0 + 5.0 + 2.804940294 / 60.0)) < 1e-6);
    CHECK(std::fabs(jsonLon(h3, "Moo") - (210.0 + 22.0 + 20.282163769 / 60.0)) < 1e-6);
    CHECK(std::fabs(jsonLon(h3, "Asc") - (180.0 + 19.0 + 54.350075720 / 60.0)) < 1e-6);
    CHECK(std::fabs(jsonLon(h3, "Mid") - (270.0 + 22.0 + 51.699551382 / 60.0)) < 1e-6);
    /* IC（quirk 槽）golden 与基准盘同值：7Cap37.233183794 */
    CHECK(std::fabs(jsonLon(h3, "IC ") - (270.0 + 7.0 + 37.233183794 / 60.0)) < 1e-6);

    /* ---- 5) 高阶 N 值域 + 高阶真金样锚点（N=36：Sun 0Gem33.659283525）---- */
    std::string h36 = GetHarmonicJSON(nat, 36.0);
    for (unsigned k = 0; k < sizeof(tr) / sizeof(tr[0]); k++) {
        double h = jsonLon(h36, tr[k]);
        CHECK(h >= 0.0 && h < 360.0);
    }
    CHECK(std::fabs(jsonLon(h36, "Sun") - (60.0 + 0.0 + 33.659283525 / 60.0)) < 1e-5);

    /* ---- 6) 不泄漏：泛音调用后普通盘仍与本命基准逐字节一致 ---- */
    CHECK(GetChartJSON(nat) == base);

    if (g_fail)
        fprintf(stderr, "unit_harmonic: FAILED\n");
    else
        fprintf(stderr, "unit_harmonic: all checks passed\n");
    return g_fail ? 1 : 0;
}
