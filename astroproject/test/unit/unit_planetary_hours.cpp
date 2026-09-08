// astrolog32_unit_planetary_hours — P3-A 行星时段单测（no gtest）。
//
// 验证（原版行星时表为 GDI 渲染、-os 不落盘，故走「标准占星事实 + 自洽」oracle，
// 同 P2/A15 eclipse 纪律）：
//   1) 头标记 @0601；JSON 含 "planetary_hours" 与 24 条 hours。
//   2) 周首日主宰：昼生(k 不变)时 hours[0].ruler == 该星期标准主宰
//      （Mon=Moon, Tue=Mars, Wed=Mercury, Thu=Jupiter, Fri=Venus, Sat=Saturn, Sun=Sun）。
//   3) 24 时主宰构成标准 Chaldean 周期：ruler[i+1] == chaldeanNext[ruler[i]]（非循环校验）。
//   4) 昼/夜各 12 时（0..11 昼、12..23 夜），且昼/夜均分：
//      set-rise ≈ 12×昼长、nrise-set ≈ 12×夜长。
//   5) 当前行星时 containment：出生本地时落在 hours[current] 区间。
//   6) 移植 PHs 表逐字节 == golden PHs（回归护栏）。
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <cmath>
#include "../../include/astrolog_lib.h"
#include "../../include/core/planetary_hours.h"
#include "../../swe/swisseph/swephexp.h"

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

// 标准占星：行星索引 0=Sun 1=Moon 2=Mer 3=Ven 4=Mars 5=Jup 6=Sat
// 星期主宰（weekday 0=周一..6=周日）
static const int dayRuler[7] = { 1, 4, 2, 5, 3, 6, 0 };  // Mon Moon, Tue Mars, Wed Mer, Thu Jup, Fri Ven, Sat Sat, Sun Sun

// Chaldean 前进序：Sun(0)→Ven(3)→Mer(2)→Moon(1)→Sat(6)→Jup(5)→Mars(4)→Sun(0)
static const int chaldeanNext[7] = { 3, 6, 1, 2, 0, 4, 5 };

// golden PHs[7][24]（与 planetary_hours.cpp 内嵌表一致，作为回归护栏）
static const int goldenPHs[7][24] = {
    {1,6,5,4,0,3,2,1,6,5,4,0,3,2,1,6,5,4,0,3,2,1,6,5},
    {4,0,3,2,1,6,5,4,0,3,2,1,6,5,4,0,3,2,1,6,5,4,0,3},
    {2,1,6,5,4,0,3,2,1,6,5,4,0,3,2,1,6,5,4,0,3,2,1,6},
    {5,4,0,3,2,1,6,5,4,0,3,2,1,6,5,4,0,3,2,1,6,5,4,0},
    {3,2,1,6,5,4,0,3,2,1,6,5,4,0,3,2,1,6,5,4,0,3,2,1},
    {6,5,4,0,3,2,1,6,5,4,0,3,2,1,6,5,4,0,3,2,1,6,5,4},
    {0,3,2,1,6,5,4,0,3,2,1,6,5,4,0,3,2,1,6,5,4,0,3,2}
};

// 复刻 ComputePlanetaryHours 的 jdlocal：UT JD - dst/24
static double computeLocalJD(int yea, int mon, int day, double timDec, double dstDec)
{
    bool greg = (yea * 10000L + mon * 100L + day < 15821015L) ? false : true;
    double jd = swe_julday(yea, mon, day, timDec, greg);
    return jd - dstDec / 24.0;
}

int main()
{
    // 1) 头标记 + JSON 结构
    {
        ChartInput c = mkci(2024, 1, 1, "12:00", "0", "-8", "-116:23", "39:54");
        std::wstring w = GetPlanetaryHoursMachineText(c);
        std::string s;
        for (wchar_t ch : w) s += (char)(ch < 128 ? ch : '?');
        CHECK(s.compare(0, 6, "@0601\n") == 0);
        std::string j = GetPlanetaryHoursJSON(c);
        CHECK(j.find("\"planetary_hours\"") != std::string::npos);
        // 数 hours 数组中的 "rulerAbbr" 出现次数（24；仅 hour 条目含此键）
        int cnt = 0; size_t p = 0;
        while ((p = j.find("\"rulerAbbr\"", p)) != std::string::npos) { cnt++; p++; }
        CHECK(cnt == 24);
    }

    // 2)+3)+4)+5)+6) 逐星期（日期 2024-01-01..01-07 = 周一..周日），正午昼生
    struct WD { int yea, mon, day; const char* name; } wds[7] = {
        {2024,1,1,"Mon"}, {2024,1,2,"Tue"}, {2024,1,3,"Wed"},
        {2024,1,4,"Thu"}, {2024,1,5,"Fri"}, {2024,1,6,"Sat"}, {2024,1,7,"Sun"}
    };
    for (int w = 0; w < 7; w++) {
        ChartInput c = mkci(wds[w].yea, wds[w].mon, wds[w].day, "12:00", "0", "-8", "-116:23", "39:54");
        PlanetaryHoursResult r = ComputePlanetaryHours(c);

        // 2) 周首日主宰（昼生 k==weekday，hours[0] 即该星期主宰）
        CHECK(r.weekday == w);
        CHECK(r.hours.size() == 24);
        CHECK(r.hours[0].ruler == dayRuler[w]);

        // 6) 移植 PHs 表 == golden
        for (int i = 0; i < 24; i++)
            CHECK(r.hours[i].ruler == goldenPHs[w][i]);

        // 3) Chaldean 周期（24 时连续推进）
        for (int i = 0; i < 23; i++)
            CHECK(r.hours[i + 1].ruler == chaldeanNext[r.hours[i].ruler]);

        // 4) 昼/夜各 12 时 + 均分
        for (int i = 0; i < 12; i++) CHECK(r.hours[i].isDay == true);
        for (int i = 12; i < 24; i++) CHECK(r.hours[i].isDay == false);
        double daySpan = r.setTime - r.riseTime;
        double nightSpan = r.nRiseTime - r.setTime;
        CHECK(r.riseTime < r.setTime);
        CHECK(r.setTime < r.nRiseTime);
        double dayLen = r.hours[0].endJD - r.hours[0].startJD;
        double nightLen = r.hours[12].endJD - r.hours[12].startJD;
        CHECK(fabs(daySpan - 12.0 * dayLen) < 1e-6);
        CHECK(fabs(nightSpan - 12.0 * nightLen) < 1e-6);

        // 5) 当前行星时 containment（正午出生应落入昼时区间）
        double dstDec = RParseSz("0", pmDst);
        double timDec = RParseSz("12:00", pmTim);
        double jdlocal = computeLocalJD(wds[w].yea, wds[w].mon, wds[w].day, timDec, dstDec);
        CHECK(r.currentHour >= 0 && r.currentHour < 24);
        CHECK(jdlocal >= r.hours[r.currentHour].startJD - 1e-9);
        CHECK(jdlocal <= r.hours[r.currentHour].endJD + 1e-9);
        CHECK(r.currentRuler == r.hours[r.currentHour].ruler);
    }

    // 日出前 / 日落后分支：Chaldean 周期与当前时仍自洽（北京 2024-01-01）
    {
        ChartInput morn = mkci(2024, 1, 1, "05:00", "0", "-8", "-116:23", "39:54");
        PlanetaryHoursResult r = ComputePlanetaryHours(morn);
        for (int i = 0; i < 23; i++)
            CHECK(r.hours[i + 1].ruler == chaldeanNext[r.hours[i].ruler]);
        double dstDec = RParseSz("0", pmDst);
        double timDec = RParseSz("05:00", pmTim);
        double jdlocal = computeLocalJD(2024, 1, 1, timDec, dstDec);
        CHECK(r.currentHour >= 0 && r.currentHour < 24);
        CHECK(jdlocal >= r.hours[r.currentHour].startJD - 1e-9);
        CHECK(jdlocal <= r.hours[r.currentHour].endJD + 1e-9);
        // 日出前出生：isMorning 应真、daytime 假
        CHECK(r.isMorning == true);
        CHECK(r.daytime == false);
    }
    {
        ChartInput eve = mkci(2024, 1, 1, "22:00", "0", "-8", "-116:23", "39:54");
        PlanetaryHoursResult r = ComputePlanetaryHours(eve);
        for (int i = 0; i < 23; i++)
            CHECK(r.hours[i + 1].ruler == chaldeanNext[r.hours[i].ruler]);
        double dstDec = RParseSz("0", pmDst);
        double timDec = RParseSz("22:00", pmTim);
        double jdlocal = computeLocalJD(2024, 1, 1, timDec, dstDec);
        CHECK(r.currentHour >= 0 && r.currentHour < 24);
        CHECK(jdlocal >= r.hours[r.currentHour].startJD - 1e-9);
        CHECK(jdlocal <= r.hours[r.currentHour].endJD + 1e-9);
        CHECK(r.isMorning == false);
    }

    if (g_fail == 0)
        printf("unit_planetary_hours: ALL CHECKS PASSED\n");
    else
        printf("unit_planetary_hours: FAILURES PRESENT\n");
    return g_fail ? 1 : 0;
}
