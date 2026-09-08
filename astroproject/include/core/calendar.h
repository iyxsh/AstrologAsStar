#ifndef ASTRO_CORE_CALENDAR_H
#define ASTRO_CORE_CALENDAR_H

/* P0/Calendar — 公历日历（忠实移植 golden astrolog.cpp:43172 ChartCalendarMonth、
 * :43236 ChartCalendarYear、:44842 DayInMonth、:44863 DaysInMonth、:44874
 * DayOfWeek、:44886 AddDay）。
 *
 * 算法要点（单一事实源，勿在别处复制）：
 *   - 月历：首日星期 = DayOfWeek(mon,1,yea)，逐日 AddDay 推进，7 列换行；
 *     末行剩余列补 "--" 占位（golden `while (j > 0 && j < cWeek)`）。
 *   - 年历：4 行 × 3 月，每月固定 6 个星期行（golden `for (w = 0; w < cWeek-1; w++)`）；
 *     每月起始列 p[c] = dy % 7，dy 累加 DaysInMonth（注意不是 DayInMonth，
 *     1582-10 儒略→格里历跳日时两者不同）。
 *   - 闰年：`year%4==0 && (year%100!=0 || year%400==0 || year<=yeaJ2G)`。
 *   - 1582-10：dayJ2G1(4) 与 dayJ2G2(15) 之间的 10 天被跳过（AddDay 处理）。
 *
 * 与法达/生物节律不同：原版 `-K` 开关**可达**（gCalendar=7 为单数字，无需 -YY
 * 双位数），故日历走 **真·原版金样**（gen_orig_calendar_goldens.py 跑原版 exe
 * 落盘），而非重构 CLI 自产审批基线。月份模式原版 CLI 不可达 → 走 oracle 单测。
 */

#include "../astrolog_lib.h"
#include <vector>
#include <string>

#ifndef dayJ2G1
#define dayJ2G1 4      /* 1582-10-04（儒略历最后一天） */
#define dayJ2G2 15     /* 1582-10-15（格里历第一天）   */
#endif
#define CAL_WEEK 7     /* golden cWeek */

/* 单个日历格：blank=true 表示 "--" 占位；highlight = 当日（原版仅着色，不入文本）。 */
struct CalendarCell {
	int  day;        /* 1..31，blank 时为 0 */
	bool blank;
	bool highlight;
	CalendarCell() : day(0), blank(true), highlight(false) {}
};

struct CalendarMonth {
	int  mon;        /* 1..12 */
	int  yea;
	int  daysiz;     /* DayInMonth(mon, yea) */
	int  firstDow;   /* DayOfWeek(mon,1,yea)：0=周日 */
	int  weeks;      /* 实际星期行数 */
	std::vector<std::vector<CalendarCell> > grid;  /* weeks × 7 */
	CalendarMonth() : mon(0), yea(0), daysiz(0), firstDow(0), weeks(0) {}
};

struct CalendarYear {
	int yea;
	CalendarMonth months[12];   /* 1..12 → [0..11] */
	CalendarYear() : yea(0) {}
};

/* 实际天数（含 1582-10 跳日修正）—— 与 DayInMonth 的区别见文件头注释。 */
int DaysInMonth(int month, int year);

/* 日 +delta（处理 1582-10 跳日）。 */
int AddDay(int month, int day, int year, int delta);

/* L2 计算体。fixedRows=true → 固定 6 行（年历口径）；false → 月历按需行数。
 * hiliteYea/hiliteMon/hiliteDay 为 -1 时不高亮任何格。 */
CalendarMonth ComputeCalendarMonth(int yea, int mon,
	int hiliteYea, int hiliteMon, int hiliteDay, bool fixedRows);
CalendarYear  ComputeCalendarYear(int yea, int hiliteMon, int hiliteDay);

/* 文本渲染（布局对齐 golden，供 --calendar / --calendar-year 与金样对拍）。 */
std::wstring GetCalendarMonthText(int yea, int mon, int hiliteMon, int hiliteDay);
std::wstring GetCalendarYearText(int yea, int hiliteMon, int hiliteDay);
std::string  GetCalendarJSON(int yea, int hiliteMon, int hiliteDay);

#endif /* ASTRO_CORE_CALENDAR_H */
