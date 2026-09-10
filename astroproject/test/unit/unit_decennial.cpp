// astrolog32_unit_decennial — P3-C 十年主星 Decennial 单测（no gtest）。
//
// 验证纪律（Feathers 自产审批基线）：原版该表仅由菜单命令 cmdDece(41314)
// → wi.nMode = gDecennials(56) → ProcessState 置 us.fDecennials 触发；已穷举
// CLI 开关字母确认**无任何命令行开关可达**（对比日历可达是因为 -K 直接
// SwitchF(us.fCalendar)）→ **无原版文本金样**，故走「标准占星事实 + 自洽」
// oracle，与 P3-A/P3-B/P3-D/P3-E 同款纪律。
//
// 断言：
//   1) 昼夜 sect：昼生 12:01 / 夜生 23:30 判定正确。
//   2) 迦勒底序：昼 Sun-Ven-Mer-Moo-Sat-Jup-Mar；夜 Moo-Sat-Jup-Mar-Sun-Ven-Mer。
//   3) 结构：7 主周期（L1），每主周期后跟 6 子周期（L2）→ 共 49 条。
//   4) 主周期步长恒为 3870 天（=129 年×30 天/年 ≈ 10.6 年，"十年"之由来）。
//   5) 子周期长度 = days[0..5]（七政年限×30 天/年，按 objorder 序）。
//   6) 子周期行星 = objorder[(i+j+1) mod 7]。
//   7) 首主周期起始 = 出生日；全部 49 条日期单调不减。
//   8) 黄道序：order 为 1..7 的排列；--startwith 可指定起点。
//   9) @0605 机器文本头、seq 行与 P/S 行数（4 头 + 49）。
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <cmath>
#include "../../include/astrolog_lib.h"
#include "../../include/core/decennial.h"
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

static double jdOf(int y, int m, int d)
{
    return swe_julday(y, m, d, 0.0, SE_GREG_CAL);
}

static double jdOfPeriod(const DecennialPeriod& p) { return jdOf(p.y, p.m, p.d); }

/* 校验「子周期长度 = days[0..5] 且行星 = objorder[(i+j+1)%7]」。 */
static void checkSubs(const DecennialResult& r, const int* days)
{
    for (int i = 0; i < 7; i++) {
        int idx = i * 7;               /* 主周期位于 i*7（前 6 为子周期） */
        int prev = idx;
        for (int j = 0; j < 6; j++) {
            int cur = idx + 1 + j;
            double diff = jdOfPeriod(r.periods[cur]) - jdOfPeriod(r.periods[prev]);
            CHECK(fabs(diff - (double)days[j]) < 0.5);

            int a = i + j + 1;
            while (a > 6) a -= 7;
            CHECK(r.periods[cur].planet == r.order[a]);
            CHECK(r.periods[cur].level == 2);
            prev = cur;
        }
    }
}

int main()
{
    /* 北京 1958-07-04 12:01 CST(+8) —— 昼生 */
    ChartInput bj = mkci(1958, 7, 4, "12:01", "0", "-8", "-116:23", "39:54");
    /* 北京 1958-07-04 23:30 CST(+8) —— 夜生 */
    ChartInput bjNight = mkci(1958, 7, 4, "23:30", "0", "-8", "-116:23", "39:54");

    /* --- 1) 昼夜 sect + 2) 迦勒底序 --- */
    DecennialResult rd = ComputeDecennial(bj, DEC_CHALDEAN, 0);
    CHECK(rd.isDay == true);
    int expDay[7] = { 1, 4, 3, 2, 7, 6, 5 };   /* Sun Ven Mer Moo Sat Jup Mar */
    for (int i = 0; i < 7; i++) CHECK(rd.order[i] == expDay[i]);

    DecennialResult rn = ComputeDecennial(bjNight, DEC_CHALDEAN, 0);
    CHECK(rn.isDay == false);
    int expNoc[7] = { 2, 7, 6, 5, 1, 4, 3 };   /* Moo Sat Jup Mar Sun Ven Mer */
    for (int i = 0; i < 7; i++) CHECK(rn.order[i] == expNoc[i]);

    /* --- 3) 结构：7 主 + 42 子 = 49 --- */
    CHECK(rd.periods.size() == 49);
    CHECK(rn.periods.size() == 49);
    int majors = 0, subs = 0;
    for (size_t i = 0; i < rd.periods.size(); i++) {
        if (rd.periods[i].level == 1) majors++; else subs++;
    }
    CHECK(majors == 7);
    CHECK(subs == 42);

    for (int i = 0; i < 7; i++) {
        int idx = i * 7;
        CHECK(rd.periods[idx].level == 1);
        CHECK(rd.periods[idx].planet == rd.order[i]);
    }

    /* --- 7) 首主周期起始 = 出生日 --- */
    CHECK(rd.periods[0].y == 1958);
    CHECK(rd.periods[0].m == 7);
    CHECK(rd.periods[0].d == 4);

    /* --- 4) 主周期步长恒 3870 天 --- */
    for (int i = 0; i < 6; i++) {
        double d0 = jdOfPeriod(rd.periods[i * 7]);
        double d1 = jdOfPeriod(rd.periods[(i + 1) * 7]);
        CHECK(fabs((d1 - d0) - 3870.0) < 0.5);
    }

    /* --- 5)(6) 子周期长度与行星序 --- */
    int daysDay[6] = { 19 * 30, 8 * 30, 20 * 30, 25 * 30, 30 * 30, 12 * 30 };
    int daysNoc[6] = { 25 * 30, 30 * 30, 12 * 30, 15 * 30, 19 * 30, 8 * 30 };
    checkSubs(rd, daysDay);
    checkSubs(rn, daysNoc);

    /* --- 7) 日期单调不减 --- */
    for (size_t i = 1; i < rd.periods.size(); i++)
        CHECK(jdOfPeriod(rd.periods[i]) >= jdOfPeriod(rd.periods[i - 1]));

    /* --- 8) 黄道序：1..7 的排列；startWith 生效 --- */
    DecennialResult rz = ComputeDecennial(bj, DEC_ZODIACAL, 0);
    CHECK(rz.periods.size() == 49);
    bool seen[8] = { false };
    for (int i = 0; i < 7; i++) {
        CHECK(rz.order[i] >= 1 && rz.order[i] <= 7);
        CHECK(!seen[rz.order[i]]);
        seen[rz.order[i]] = true;
    }
    CHECK(rz.order[0] == 1);   /* 昼生自动起点 = Sun */

    DecennialResult rz3 = ComputeDecennial(bj, DEC_ZODIACAL, 3);
    CHECK(rz3.order[0] == 3);  /* 指定 Mercury 为起点 */

    /* --- 9) 机器文本 @0605 --- */
    std::wstring w = GetDecennialMachineText(bj, DEC_CHALDEAN, 0);
    CHECK(w.find(L"@0605") == 0);
    CHECK(w.find(L"# mode: decennial") != std::wstring::npos);
    CHECK(w.find(L"# is_day=1 order=chaldean") != std::wstring::npos);
    CHECK(w.find(L"# seq=Sun,Ven,Mer,Moo,Sat,Jup,Mar") != std::wstring::npos);
    int lines = 0;
    for (size_t i = 0; i < w.size(); i++) if (w[i] == L'\n') lines++;
    CHECK(lines == 4 + 49);   /* @0605 + 3 行头 + 49 条 */

    std::wstring wn = GetDecennialMachineText(bjNight, DEC_CHALDEAN, 0);
    CHECK(wn.find(L"# is_day=0") != std::wstring::npos);
    CHECK(wn.find(L"# seq=Moo,Sat,Jup,Mar,Sun,Ven,Mer") != std::wstring::npos);

    std::string j = GetDecennialJSON(bj, DEC_CHALDEAN, 0);
    CHECK(j.find("\"decennial\"") != std::string::npos);
    CHECK(j.find("\"is_day\":true") != std::string::npos);
    CHECK(j.find("\"order\":\"chaldean\"") != std::string::npos);

    if (g_fail) {
        fprintf(stderr, "\nunit_decennial: FAILED\n");
        return 1;
    }
    fprintf(stderr, "unit_decennial: all checks passed\n");
    return 0;
}
