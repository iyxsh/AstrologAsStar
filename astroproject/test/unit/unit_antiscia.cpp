// astrolog32_unit_antiscia — P2 分盘族「映点/反映点/十二分盘」单测（no gtest）。
//
// 验证纪律（Feathers 自产 oracle）：golden 的 us.fAnti / us.fAnti2 /
// us.f12parts2 只在 ProcessState() 的 switch(wi.nMode)（astrolog.cpp:23894-23906）
// 与 GUI 菜单 case cmdShowAntiscia / cmdShowContraAnti / cmdShowDode3
// （:25368-25414）置位，wi.nMode 只来自菜单 → **CLI 不可达、无原版文本金样**，
// 走「古典定义 + 几何恒等式 + 球面天文交叉」三重 oracle。
//
// 断言：
//   1) 映点古典轴映射：Ari↔Lib、Tau↔Vir、Gem↔Leo、Cnc/Cap 自映射。
//   2) 对合性：AntiscionOf(AntiscionOf(x)) == x（镜像两次回原值）。
//   3) 反映点 == Norm(映点 + 180)，且同样满足对合性。
//   4) 十二分盘 = golden 变体 30·sign + 12·rel（**非**经典 12·lon）：
//      lon=10 → 120（Leo 0），lon=40 → 150（Vir 0）（经典式会给 120，故可区分）。
//   5) 真实盘 15 槽：valid、三组各 15 条、contra == Norm(anti+180)、obl∈[22,25]。
//   6) 球面天文交叉：sin(decl) == sin(lat)cos(eps) + cos(lat)sin(eps)sin(lon)。
//      —— 独立于实现验证 RA/Decl 的符号与量纲正确（原版 -obl 约定存疑之锚）。
//   7) @0609 机器文本头 + 15 行 A；JSON 含 antiscia/contra/dodecatemoria 三组。
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <cmath>
#include "../../include/astrolog_lib.h"
#include "../../include/core/antiscia.h"
#include "../../include/core/domain.h"
#include "../../include/core/daybirth.h"     /* astro::IsDayBirth（Fortune 交叉验证） */

static int g_fail = 0;
#define CHECK(cond) do { \
    if (!(cond)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); g_fail = 1; } \
    } while (0)

static double Deg2Rad_(double d) { return d * 3.14159265358979323846 / 180.0; }

static bool Near(double a, double b, double eps)
{
    return std::fabs(a - b) <= eps;
}

/* 归一到 [0,360) 后比较（避免 359.9999999 vs 0） */
static bool NearAng(double a, double b, double eps)
{
    double d = std::fabs(a - b);
    if (d > 180.0) d = 360.0 - d;
    return d <= eps;
}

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

int main()
{
    /* ---- 1) 映点古典轴映射 ---------------------------------------- */
    CHECK(NearAng(AntiscionOf(0.0),   180.0, 1e-9));   /* Ari 0 ↔ Lib 0 */
    CHECK(NearAng(AntiscionOf(180.0),   0.0, 1e-9));
    CHECK(NearAng(AntiscionOf(30.0),  150.0, 1e-9));   /* Tau 0 ↔ Vir 0 */
    CHECK(NearAng(AntiscionOf(150.0),  30.0, 1e-9));
    CHECK(NearAng(AntiscionOf(60.0),  120.0, 1e-9));   /* Gem 0 ↔ Leo 0 */
    CHECK(NearAng(AntiscionOf(120.0),  60.0, 1e-9));
    CHECK(NearAng(AntiscionOf(90.0),    90.0, 1e-9));  /* Cnc 0 自映射 */
    CHECK(NearAng(AntiscionOf(270.0),  270.0, 1e-9));  /* Cap 0 自映射 */

    /* ---- 2) 对合性 + 与单一式 Mod(180−lon) 等价 -------------------- */
    for (int d = 0; d < 360; d += 7) {
        double x = d + 0.37;                  /* 非整点，避开分段边界 */
        double a1 = AntiscionOf(x);
        CHECK(NearAng(AntiscionOf(a1), x, 1e-9));
        CHECK(NearAng(a1, astro::Norm360(180.0 - x), 1e-9));
    }

    /* ---- 3) 反映点 ------------------------------------------------- */
    for (int d = 0; d < 360; d += 11) {
        double x = d + 0.53;
        double c1 = ContraAntiscionOf(x);
        CHECK(NearAng(c1, astro::Norm360(AntiscionOf(x) + 180.0), 1e-9));
        CHECK(NearAng(ContraAntiscionOf(c1), x, 1e-9));   /* 同样对合 */
    }

    /* ---- 4) 十二分盘 = golden 变体（非经典 12·lon）----------------- */
    CHECK(NearAng(DodecatemoriaOf(10.0), 120.0, 1e-9));  /* Ari 10 → Leo 0 */
    CHECK(NearAng(DodecatemoriaOf(40.0), 150.0, 1e-9));  /* Tau 10 → Vir 0 */
    // 经典式 12·lon 在此会得 480→120（Leo 0），与 golden 变体 150 不同 → 可区分
    CHECK(!NearAng(DodecatemoriaOf(40.0), astro::Norm360(12.0 * 40.0), 1e-6));
    // 白羊座内（sign=0）时两式重合：30·0 + 12·rel == 12·lon；一出白羊即分叉
    CHECK(NearAng(DodecatemoriaOf(10.0), astro::Norm360(12.0 * 10.0), 1e-9));
    // 边界：星座末尾（rel→30）时 12·rel→360，落在同一星座的第 12 段
    CHECK(NearAng(DodecatemoriaOf(29.999), astro::Norm360(12.0 * 29.999), 1e-9));

    /* ---- 5) 真实盘全量（北京 1958-07-04 12:01，西正 zon=-8）-------- */
    ChartInput ci = mkci(1958, 7, 4, "12:01", "0:00", "-8:00", "-116:23", "39:54");
    AntisciaResult r = ComputeAntiscia(ci, 'P');
    CHECK(r.valid);
    CHECK(r.antiscia.size() == (size_t)ANT_SLOTS);
    CHECK(r.contra.size()   == (size_t)ANT_SLOTS);
    CHECK(r.dodec.size()    == (size_t)ANT_SLOTS);
    CHECK(r.oblDeg > 22.0 && r.oblDeg < 25.0);

    for (int s = 0; s < ANT_SLOTS; s++) {
        const AntiscionPoint& a = r.antiscia[s];
        CHECK(a.slot == s);
        CHECK(a.lon >= 0.0 && a.lon < 360.0);
        /* 反映点恒等于映点 + 180 */
        CHECK(NearAng(r.contra[s].lon, astro::Norm360(a.lon + 180.0), 1e-9));
        /* ra/decl 有限 */
        CHECK(std::isfinite(a.ra) && std::isfinite(a.decl));
        CHECK(a.decl > -90.0 && a.decl < 90.0);
        CHECK(a.ra >= 0.0 && a.ra < 360.0);

        /* ---- 5b) Fortune 交叉验证（锁死「invert night」别写反）------------
     * 独立复算主链 chart.cpp:296-315 公式：基准 j = Moon − Sun，**仅夜生**
     * 取反；再折返 |j|<90 ? j : j−sgn(j)·360；Fortune = Mod(j + Asc)。
     * 与 ComputeAntiscia 内部算出的 Fortune 映点比对。 */
    {
        double tp[8];
        CHECK(astro::TraditionalPlanetLons(astro::JulianUTOf(ci), tp));
        astro::ChartContext cx = astro::BuildContext(ci, 'P');
        const bool day = astro::IsDayBirth(ci);
        double j = tp[2] - tp[1];                 /* Moon − Sun */
        if (!day) j = -j;
        if (!(std::fabs(j) < 90.0)) j -= (j > 0.0 ? 1.0 : -1.0) * 360.0;
        /* 容差 0.05°：本断言用于捕获「昼夜反转写反」（误差量级 ~87°），
         * 不追求星历级一致——TraditionalPlanetLons 与模块内 CalculatePlanetSE
         * 走不同星历路径，实测有 ~0.01° 级差异，用 1e-6 会误报。 */
        const double expect = astro::Norm360(j + cx.asc);
        CHECK(NearAng(r.antiscia[ANT_SLOT_LOF].lon, AntiscionOf(expect), 0.05));
    }

    /* ---- 6) 球面天文交叉：黄道 (lon, lat) → 赤道 decl ---- */
        const double eps = Deg2Rad_(r.oblDeg);
        const double lon = Deg2Rad_(a.lon);
        const double lat = Deg2Rad_(a.lat);
        const double sinDecl = std::sin(lat) * std::cos(eps)
                             + std::cos(lat) * std::sin(eps) * std::sin(lon);
        CHECK(Near(std::sin(Deg2Rad_(a.decl)), sinDecl, 1e-9));
    }

    /* ---- 注入模式：端到端验证公式（不依赖星历）--------------------- */
    {
        double lons[ANT_SLOTS], lats[ANT_SLOTS];
        for (int i = 0; i < ANT_SLOTS; i++) { lons[i] = 15.0 * i + 3.25; lats[i] = 0.0; }
        AntisciaResult ri = ComputeAntiscia(ci, 'P', lons, lats);
        CHECK(ri.valid);
        for (int i = 0; i < ANT_SLOTS; i++) {
            CHECK(NearAng(ri.antiscia[i].lon,
                          astro::Norm360(180.0 - lons[i]), 1e-9));
            CHECK(NearAng(ri.contra[i].lon,
                          astro::Norm360(360.0 - lons[i]), 1e-9));
        }
    }

    /* ---- 7) 输出层：@0609 机器文本 + JSON -------------------------- */
    {
        std::wstring w = GetAntisciaMachineText(ci, 'P');
        CHECK(w.find(L"@0609") == 0);
        CHECK(w.find(L"# mode: antiscia") != std::wstring::npos);
        int lines = 0;
        for (size_t i = 0; i < w.size(); i++)
            if (w[i] == L'\n') lines++;
        CHECK(lines == 4 + ANT_SLOTS);   /* 头 4 行（@0609 + # mode + # hsys + # slot）+ 15 行 A */

        std::string j = GetAntisciaJSON(ci, 'P');
        CHECK(j.find("\"antiscia\":") != std::string::npos);
        CHECK(j.find("\"contra\":") != std::string::npos);
        CHECK(j.find("\"dodecatemoria\":") != std::string::npos);
        CHECK(j.find("\"obl\":") != std::string::npos);
    }

    if (g_fail == 0) fprintf(stderr, "unit_antiscia: ALL PASS\n");
    return g_fail;
}
