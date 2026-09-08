// astrolog32_unit_firdaria — P3-D 法达 Firdaria 单测（no gtest）。
//
// 验证（原版法达表为 GDI 渲染、-os 不落盘，且 CLI -YY34 双位数开关不可达 →
// 无文本金样可对拍，故走「标准占星事实 + 自洽」oracle，同 P3-A/P3-B 纪律）：
//   1) 昼夜 sect：昼生→Diurnal 表、夜生→Al-Biruni 表（FD_AUTO）。
//   2) 75 年周期表三套（Diurnal / AlBiruni / Bonatti）行星顺序与年限严格对齐
//      业界共识（Abu Ma'shar / Dykes）：9 主周期年限和 = 75。
//   3) 主周期 12 段（aindex=index%9，覆盖到 ~106 岁，与原版 `for index<9+3` 一致）。
//   4) 子周期：每段均分 7 子周期（子周期 0 行星 = 主周期行星，其后顺次取下一行星）；
//      节点主周期（NNode/SNode）无子周期。
//   5) 边界自洽：周期 0 起始 = 出生日；周期 1 起始 = 出生 + 周期0年数；
//      周期 9 回到 Sun（aindex 0）。
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <cmath>
#include "../../include/astrolog_lib.h"
#include "../../include/core/firdaria.h"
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

/* 取前 9 主周期的行星内部码序列（aindex 0..8）。 */
static std::vector<int> firstPlanets(const FirdariaResult& r)
{
    std::vector<int> v;
    for (int i = 0; i < 9 && i < (int)r.periods.size(); i++)
        v.push_back(r.periods[i].planet);
    return v;
}

static int sumYears(const FirdariaResult& r, int n)
{
    int s = 0;
    for (int i = 0; i < n && i < (int)r.periods.size(); i++)
        s += r.periods[i].years;
    return s;
}

int main()
{
    /* 北京 1958-07-04 12:01 CST(+8) —— 昼生 */
    ChartInput bj = mkci(1958, 7, 4, "12:01", "0", "-8", "-116:23", "39:54");
    /* 北京 1958-07-04 23:30 CST(+8) —— 夜生 */
    ChartInput bjNight = mkci(1958, 7, 4, "23:30", "0", "-8", "-116:23", "39:54");

    /* --- 昼夜 sect --- */
    FirdariaResult rd = ComputeFirdaria(bj, FD_AUTO);
    CHECK(rd.isDay == true);
    CHECK(rd.variant == FD_DIURNAL);

    FirdariaResult rn = ComputeFirdaria(bjNight, FD_AUTO);
    CHECK(rn.isDay == false);
    CHECK(rn.variant == FD_ALBIRUNI);

    /* --- Diurnal 75 年表（Abu Ma'shar/Dykes 共识）--- */
    std::vector<int> expDay = { 3, 4, 5, 6, 0, 1, 2, 7, 8 };  // Sun Ven Mer Moo Sat Jup Mar NNode SNode
    std::vector<int> gotDay = firstPlanets(rd);
    CHECK(gotDay == expDay);
    CHECK(sumYears(rd, 9) == 75);

    /* --- Al-Biruni 夜生 75 年表 --- */
    std::vector<int> expNoc = { 6, 0, 1, 2, 3, 4, 5, 7, 8 };  // Moo Sat Jup Mar Sun Ven Mer NNode SNode
    std::vector<int> gotNoc = firstPlanets(rn);
    CHECK(gotNoc == expNoc);
    CHECK(sumYears(rn, 9) == 75);

    /* --- Bonatti 夜生 75 年表（节点置于 Mars 之后、Sun 之前）--- */
    FirdariaResult rb = ComputeFirdaria(bjNight, FD_BONATTI);
    CHECK(rb.isDay == false);
    CHECK(rb.variant == FD_BONATTI);
    std::vector<int> expBon = { 6, 0, 1, 2, 7, 8, 3, 4, 5 };  // Moo Sat Jup Mar NNode SNode Sun Ven Mer
    std::vector<int> gotBon = firstPlanets(rb);
    CHECK(gotBon == expBon);
    CHECK(sumYears(rb, 9) == 75);

    /* --- 主周期 12 段（aindex=index%9，覆盖 ~106 岁）--- */
    CHECK(rd.periods.size() == 12);
    CHECK(rd.periods[9].planet == expDay[0]);   /* 周期 9 回到 Sun（昼生） */
    CHECK(rd.periods[10].planet == expDay[1]);  /* Venus */
    CHECK(rd.periods[11].planet == expDay[2]);  /* Mercury */

    /* --- 边界自洽：周期 0 起始 = 出生日；周期 1 起始 = 出生 + 周期0年数 --- */
    CHECK(rd.periods[0].sy == 1958 && rd.periods[0].sm == 7 && rd.periods[0].sd == 4);
    CHECK(rd.periods[1].sy == 1958 + 10);       /* 昼生 周期0=Sun(10y) */
    CHECK(rd.periods[1].sm == 7 && rd.periods[1].sd == 4);
    /* 周期 0 尾日 = 周期 1 起始 - 1 天（显示含尾日） */
    CHECK(rd.periods[0].ey == 1968 && rd.periods[0].em == 7 && rd.periods[0].ed == 3);

    /* --- 子周期：7 段均分，节点主周期无子周期 --- */
    CHECK(rd.periods[0].subs.size() == 7);
    /* 子周期 0 行星 = 主周期行星（Sun=3），其后顺次取下一行星（Diurnal 序） */
    std::vector<int> expSub0 = { 3, 4, 5, 6, 0, 1, 2 };  // Sun Ven Mer Moo Sat Jup Mar
    for (int k = 0; k < 7; k++)
        CHECK(rd.periods[0].subs[k].planet == expSub0[k]);
    /* 子周期 0 起始 = 主周期起始（出生日） */
    CHECK(rd.periods[0].subs[0].y == 1958 && rd.periods[0].subs[0].m == 7 &&
          rd.periods[0].subs[0].d == 4);
    /* 子周期单调推进（时间递增） */
    for (int k = 1; k < 7; k++) {
        int a = rd.periods[0].subs[k - 1].y * 10000 + rd.periods[0].subs[k - 1].m * 100 + rd.periods[0].subs[k - 1].d;
        int b = rd.periods[0].subs[k].y * 10000 + rd.periods[0].subs[k].m * 100 + rd.periods[0].subs[k].d;
        CHECK(b > a);
    }
    /* 节点主周期（NNode=索引7、SNode=索引8）无子周期 */
    CHECK(rd.periods[7].subs.size() == 0);
    CHECK(rd.periods[8].subs.size() == 0);

    /* --- Bonatti 子周期：节点主周期(NNode/SNode)无子周期；非节点主周期仍均分 7 段
     *     （nextIndex 在子周期内部跳过节点，但 7 计数不变）--- */
    CHECK(rb.periods[0].subs.size() == 7);      /* Moo(6) 主周期：7 子周期 */
    /* Bonatti Mars(索引3) 主周期子周期：Mar→Sun→Ven→Mer→Moo→Sat→Jup（节点被 nextIndex 跳过）*/
    std::vector<int> expBonSub3 = { 2, 3, 4, 5, 6, 0, 1 };  // Mar Sun Ven Mer Moo Sat Jup
    CHECK(rb.periods[3].subs.size() == 7);
    for (int k = 0; k < 7; k++)
        CHECK(rb.periods[3].subs[k].planet == expBonSub3[k]);
    /* 节点主周期（Bonatti 索引4=NNode、5=SNode）无子周期 */
    CHECK(rb.periods[4].subs.size() == 0);
    CHECK(rb.periods[5].subs.size() == 0);

    /* --- JSON 含关键字段（自洽）--- */
    std::string j = GetFirdariaJSON(bj, FD_AUTO);
    CHECK(j.find("\"firdaria\"") != std::string::npos);
    CHECK(j.find("\"variant\":\"diurnal\"") != std::string::npos);
    CHECK(j.find("\"is_day\":true") != std::string::npos);

    if (g_fail) {
        fprintf(stderr, "\nunit_firdaria: FAILED\n");
        return 1;
    }
    fprintf(stderr, "unit_firdaria: all checks passed\n");
    return 0;
}
