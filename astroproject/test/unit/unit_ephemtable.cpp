// astrolog32_unit_ephemtable — P0 星历表 Ephemeris 单测（no gtest）。
//
// 星历已有**原版 exe 真金样**（test/golden/eph-*.ephemeris.golden.txt，原版
// `-E`/`-Ey` 落盘，11 列逐字符一致），故本单测聚焦金样覆盖不到的结构 oracle：
//   1) 列集合：golden 主链实际可算列 = Sun..Pluto + NoNode（11 列）；
//      恒星列（环境相关 0Ar00）不纳入（见 core/ephemtable.h 注释）。
//   2) 行数：单月 = DayInMonth；全年 = 12 个月之和（含闰月）。
//   3) 值域：sign ∈ [1,12]、deg ∈ [0,29]、minute ∈ [0,59]；retro 由速度符号定。
//   4) 天文锚：2026-09-23 前后太阳进入天秤（秋分），逐日黄经单调递增（太阳不逆行）。
//   5) 范围切换：years=0 单月 vs years=1 整年（1..12 月、365/366 行）。
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <string>
#include <vector>
#include "../../include/astrolog_lib.h"
#include "../../include/core/ephemtable.h"
#include "../../include/core/calendar.h"
#include "../../include/core/domain.h"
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

int main()
{
    ChartInput bj = mkci(2026, 9, 8, "12:00", "0", "-8", "-116:23", "39:54");

    /* ---- 1) 列集合 ---- */
    {
        EphemerisTable t = ComputeEphemeris(bj, 0);
        CHECK((int)t.objs.size() == 11);
        CHECK(t.objs[0] == oSun);
        CHECK(t.objs[9] == oPlu);
        CHECK(t.objs[10] == oNoNode);
    }

    /* ---- 2) 行数：单月 9 月 = 30 天 ---- */
    {
        EphemerisTable t = ComputeEphemeris(bj, 0);
        CHECK(t.yea1 == 2026 && t.mon1 == 9 && t.yea2 == 2026 && t.mon2 == 9);
        CHECK((int)t.rows.size() == 30);
        CHECK(t.rows[0].day == 1 && t.rows[0].mon == 9);
        CHECK(t.rows[29].day == 30);
    }

    /* ---- 3) 值域 + 太阳天文锚 ---- */
    {
        EphemerisTable t = ComputeEphemeris(bj, 0);
        double prevSun = -1.0;
        int sunRetro = 0;
        for (size_t i = 0; i < t.rows.size(); i++) {
            const EphemRow& r = t.rows[i];
            CHECK((int)r.entries.size() == 11);
            for (size_t k = 0; k < r.entries.size(); k++) {
                const EphemEntry& e = r.entries[k];
                CHECK(e.sign >= 1 && e.sign <= 12);
                CHECK(e.deg >= 0 && e.deg <= 29);
                CHECK(e.minute >= 0 && e.minute <= 59);
            }
            const EphemEntry& sun = r.entries[0];
            if (sun.retro) sunRetro++;
            if (prevSun >= 0.0) CHECK(sun.lon > prevSun);   /* 太阳不逆行 */
            prevSun = sun.lon;
        }
        CHECK(sunRetro == 0);
        /* 2026-09-01 太阳在处女 8°（与真金样一致）→ 9 月末进入天秤 */
        CHECK(t.rows[0].entries[0].sign == 6);      /* sVir = 6 */
        CHECK(t.rows[0].entries[0].deg == 8);
        CHECK(t.rows[0].entries[0].minute == 45);
    }

    /* ---- 4) 北交逆行（真北交常年退行）---- */
    {
        EphemerisTable t = ComputeEphemeris(bj, 0);
        int retro = 0;
        for (size_t i = 0; i < t.rows.size(); i++)
            if (t.rows[i].entries[10].retro) retro++;
        CHECK(retro == (int)t.rows.size());         /* NoNode 全程逆行 */
    }

    /* ---- 5) 整年模式 ---- */
    {
        EphemerisTable t = ComputeEphemeris(bj, 1);
        CHECK(t.yea1 == 2026 && t.mon1 == 1 && t.yea2 == 2026 && t.mon2 == 12);
        int expect = 0;
        for (int m = 1; m <= 12; m++) expect += DayInMonth(m, 2026);
        CHECK(expect == 365);
        CHECK((int)t.rows.size() == expect);
        CHECK(t.rows[0].mon == 1 && t.rows[0].day == 1);
        CHECK(t.rows[expect - 1].mon == 12 && t.rows[expect - 1].day == 31);
    }

    /* ---- 6) 闰年 2024-02 = 29 行 ---- */
    {
        ChartInput leap = mkci(2024, 2, 29, "12:00", "0", "-8", "-116:23", "39:54");
        EphemerisTable t = ComputeEphemeris(leap, 0);
        CHECK((int)t.rows.size() == 29);
    }

    /* ---- 7) 机器文本：行数 = 表头 + 数据行 ---- */
    {
        std::wstring w = GetEphemerisText(bj, 0);
        int nl = 0;
        for (size_t i = 0; i < w.size(); i++)
            if (w[i] == L'\n') nl++;
        CHECK(nl == 31);                            /* 1 表头 + 30 数据 */
        std::string j = GetEphemerisJSON(bj, 0);
        CHECK(j.find("\"ephemeris\"") != std::string::npos);
        CHECK(j.find("\"obj\":0") == std::string::npos);   /* 无 Earth 列 */
    }

    if (g_fail) {
        fprintf(stderr, "unit_ephemtable: FAILED\n");
        return 1;
    }
    printf("unit_ephemtable: OK\n");
    return 0;
}
