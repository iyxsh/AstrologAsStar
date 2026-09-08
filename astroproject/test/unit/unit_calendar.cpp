// astrolog32_unit_calendar — P0 日历 Calendar 单测（no gtest）。
//
// 年历（--calendar-year）已有**原版 exe 真金样**（test/golden/cal-*.calendar-year
// .golden.txt，原版 `-K` 落盘），故本单测聚焦纯算术 oracle（原版 CLI 不可达的
// 月历 + 历法边界），补金样覆盖不到的分支：
//   1) DayOfWeek：Sunday=0 口径，锚定已知日期（2026-09-08 为周二 → 2）。
//   2) DayInMonth：平年/闰年/世纪年（1900 非闰、2000 闰、2024 闰）。
//   3) DaysInMonth vs DayInMonth：1582-10 跳过 10 天（21 vs 31）。
//   4) AddDay：1582-10 跨跳日区间（4 → 15）。
//   5) 月历网格：首日列 = DayOfWeek、天数完整、末行补 "--"、行数 = ceil((pad+days)/7)。
//   6) 年历网格：12 月 × 固定 6 行 × 7 列；每月首列累加 DaysInMonth。
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include "../../include/core/calendar.h"
#include "../../include/data/signs.h"

static int g_fail = 0;
#define CHECK(cond) do { \
    if (!(cond)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); g_fail = 1; } \
    } while (0)

int main()
{
    /* ---- 1) DayOfWeek（Sunday=0）---- */
    CHECK(DayOfWeek(9, 8, 2026) == 2);      /* 2026-09-08 星期二 */
    CHECK(DayOfWeek(1, 1, 2000) == 6);      /* 2000-01-01 星期六 */
    CHECK(DayOfWeek(2, 29, 2024) == 4);     /* 2024-02-29 星期四 */
    CHECK(DayOfWeek(1, 1, 1900) == 1);      /* 1900-01-01 星期一 */

    /* ---- 2) DayInMonth 闰年规则 ---- */
    CHECK(DayInMonth(2, 2024) == 29);       /* 普通闰年 */
    CHECK(DayInMonth(2, 1900) == 28);       /* 世纪非闰年 */
    CHECK(DayInMonth(2, 2000) == 29);       /* 400 年闰 */
    CHECK(DayInMonth(2, 1580) == 29);       /* year <= yeaJ2G 用儒略规则 → 闰 */
    CHECK(DayInMonth(4, 2026) == 30);
    CHECK(DayInMonth(12, 2026) == 31);

    /* ---- 3) DaysInMonth：1582-10 跳日 ---- */
    CHECK(DaysInMonth(10, 1582) == 21);     /* 31 - (15-4-1) = 21 */
    CHECK(DaysInMonth(10, 2026) == 31);     /* 常态与 DayInMonth 相同 */

    /* ---- 4) AddDay：跨跳日区间 ---- */
    CHECK(AddDay(10, 4, 1582, 1) == 15);    /* 10-04 → 10-15 */
    CHECK(AddDay(10, 3, 1582, 1) == 4);     /* 区间外正常 +1 */
    CHECK(AddDay(10, 20, 1582, 1) == 21);
    CHECK(AddDay(9, 30, 2026, 1) == 31);

    /* ---- 5) 月历网格（2026-09：首日周二，30 天）---- */
    {
        CalendarMonth m = ComputeCalendarMonth(2026, 9, 2026, 9, 8, false);
        CHECK(m.daysiz == 30);
        CHECK(m.firstDow == 2);
        CHECK(m.weeks == 5);                /* (2 + 30 + 6) / 7 = 5 */
        CHECK((int)m.grid.size() == 5);
        int cnt = 0, maxday = 0;
        for (size_t w = 0; w < m.grid.size(); w++) {
            CHECK(m.grid[w].size() == 7);
            for (int d = 0; d < 7; d++) {
                if (!m.grid[w][d].blank) {
                    cnt++;
                    if (m.grid[w][d].day > maxday) maxday = m.grid[w][d].day;
                }
            }
        }
        CHECK(cnt == 30);
        CHECK(maxday == 30);
        /* 首行前 2 格为 "--"，第 3 格为 1 号 */
        CHECK(m.grid[0][0].blank && m.grid[0][1].blank);
        CHECK(!m.grid[0][2].blank && m.grid[0][2].day == 1);
        /* 高亮：9 月 8 日 */
        CHECK(m.grid[1][2].day == 8 && m.grid[1][2].highlight);
    }

    /* ---- 5b) 月历网格（1582-10：AddDay 跳过 10-05..10-14 → 只枚举 21 天）。
     * 真金样 cal-1582-j2g 已证实原版年历 10 月即显示 "-- 1 2 3 4 15 16"。 ---- */
    {
        CalendarMonth m = ComputeCalendarMonth(1582, 10, -1, -1, -1, false);
        CHECK(m.daysiz == 31);              /* DayInMonth 仍为 31 */
        int cnt = 0, saw15 = 0, saw5 = 0;
        for (size_t w = 0; w < m.grid.size(); w++)
            for (int d = 0; d < 7; d++)
                if (!m.grid[w][d].blank) {
                    cnt++;
                    if (m.grid[w][d].day == 15) saw15 = 1;
                    if (m.grid[w][d].day == 5)  saw5 = 1;
                }
        CHECK(cnt == 21);                   /* 4 + 17：跳过 5..14 */
        CHECK(saw15 == 1);
        CHECK(saw5 == 0);                   /* 10-05 不存在 */
    }

    /* ---- 6) 年历网格（2026，平年）---- */
    {
        CalendarYear y = ComputeCalendarYear(2026, 9, 8);
        CHECK(y.yea == 2026);
        for (int m = 1; m <= 12; m++) {
            const CalendarMonth& cm = y.months[m - 1];
            CHECK(cm.mon == m);
            CHECK(cm.weeks == 6);           /* 固定 6 行 */
            CHECK((int)cm.grid.size() == 6);
            int cnt = 0;
            for (int w = 0; w < cm.weeks; w++) {
                CHECK(cm.grid[w].size() == 7);
                for (int d = 0; d < 7; d++)
                    if (!cm.grid[w][d].blank) cnt++;
            }
            CHECK(cnt == DayInMonth(m, 2026));
            /* 首行前导 "--" 数 = firstDow */
            int lead = 0;
            for (int d = 0; d < 7; d++) {
                if (cm.grid[0][d].blank) lead++; else break;
            }
            CHECK(lead == cm.firstDow || cm.firstDow == 0);
        }
        /* 2026-01-01 为星期四 → 首月 firstDow=4；累加 DaysInMonth 得后续月份 */
        CHECK(y.months[0].firstDow == 4);
        CHECK(y.months[1].firstDow == (4 + 31) % 7);
        CHECK(y.months[2].firstDow == (4 + 31 + 28) % 7);
    }

    /* ---- 6b) 年历高亮：仅本命月/日命中 ---- */
    {
        CalendarYear y = ComputeCalendarYear(2026, 9, 8);
        int hl = 0;
        for (int m = 1; m <= 12; m++)
            for (int w = 0; w < y.months[m - 1].weeks; w++)
                for (int d = 0; d < 7; d++)
                    if (y.months[m - 1].grid[w][d].highlight) hl++;
        CHECK(hl == 1);
    }

    if (g_fail) {
        fprintf(stderr, "unit_calendar: FAILED\n");
        return 1;
    }
    printf("unit_calendar: OK\n");
    return 0;
}
