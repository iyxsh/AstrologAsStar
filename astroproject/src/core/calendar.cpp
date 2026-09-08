// P0/Calendar — 公历日历（对齐 golden astrolog.cpp:43172 ChartCalendarMonth、
// :43236 ChartCalendarYear，2026-09-08）。算法要点见 include/core/calendar.h
// 顶部注释（单一事实源，勿在此重复）。
#include "../../include/data/signs.h"        /* mOct（utils.h 的 monJ2G 依赖） */
#include "../../include/core/calendar.h"
#include <stdio.h>
#include <string>
#include <vector>
#include "../../include/core/domain.h"   /* astro::AppendFmt */

/* 月份名 / 星期名（golden Lang(tMonth,·) / Lang(tDay,·) 英文表）。 */
static const char* kMonthName[13] = {
	"", "January", "February", "March", "April", "May", "June",
	"July", "August", "September", "October", "November", "December"
};
static const char* kDayName[7] = { "Su", "Mo", "Tu", "We", "Th", "Fr", "Sa" };

int DaysInMonth(int month, int year)
{
	int d = DayInMonth(month, year);
	if (year == yeaJ2G && month == monJ2G)
		d -= (dayJ2G2 - dayJ2G1 - 1);
	return d;
}

int AddDay(int month, int day, int year, int delta)
{
	int d = day + delta;
	if (year == yeaJ2G && month == monJ2G) {
		if (d > dayJ2G1 && d < dayJ2G2)
			d += (delta > 0 ? 1 : (delta < 0 ? -1 : 0)) * (dayJ2G2 - dayJ2G1 - 1);
	}
	return d;
}

/* ---------- L2 计算体 ---------- */

static bool IsHi(int yea, int mon, int day,
	int hYea, int hMon, int hDay)
{
	return hDay > 0 && hMon > 0 && day == hDay && mon == hMon &&
		(hYea < 0 || yea == hYea);
}

CalendarMonth ComputeCalendarMonth(int yea, int mon,
	int hiliteYea, int hiliteMon, int hiliteDay, bool fixedRows)
{
	CalendarMonth m;
	m.mon = mon;
	m.yea = yea;
	m.daysiz = DayInMonth(mon, yea);
	m.firstDow = DayOfWeek(mon, 1, yea);

	const int rows = fixedRows ? (CAL_WEEK - 1) : 0;  /* 0 = 按需增长 */
	std::vector<CalendarCell> row(CAL_WEEK);
	int col = m.firstDow;
	int n = 0;

	/* 固定行模式：逐行填充（golden 年历：w 循环 0..cWeek-2，d 循环 0..cWeek-1）。 */
	if (fixedRows) {
		for (int w = 0; w < rows; w++) {
			row.assign(CAL_WEEK, CalendarCell());
			for (int d = 0; d < CAL_WEEK; d++) {
				if (w == 0 && d < m.firstDow)
					continue;                       /* 前导 "--" */
				if (n < m.daysiz) {
					n = AddDay(mon, n, yea, 1);
					row[d].day = n;
					row[d].blank = false;
					row[d].highlight = IsHi(yea, mon, n, hiliteYea, hiliteMon, hiliteDay);
				}
			}
			m.grid.push_back(row);
		}
		m.weeks = (int)m.grid.size();
		return m;
	}

	/* 按需行模式（golden 月历）。 */
	row.assign(CAL_WEEK, CalendarCell());
	for (int i = 1; i <= m.daysiz; i = AddDay(mon, i, yea, 1)) {
		row[col].day = i;
		row[col].blank = false;
		row[col].highlight = IsHi(yea, mon, i, hiliteYea, hiliteMon, hiliteDay);
		if (col < CAL_WEEK - 1) {
			col++;
		} else {
			m.grid.push_back(row);
			row.assign(CAL_WEEK, CalendarCell());
			col = 0;
		}
	}
	while (col > 0 && col < CAL_WEEK) {
		row[col] = CalendarCell();   /* 尾部 "--" */
		col++;
	}
	if (col > 0)
		m.grid.push_back(row);
	m.weeks = (int)m.grid.size();
	return m;
}

CalendarYear ComputeCalendarYear(int yea, int hiliteMon, int hiliteDay)
{
	CalendarYear y;
	y.yea = yea;
	int dy = DayOfWeek(1, 1, yea);
	for (int m = 1; m <= 12; m++) {
		CalendarMonth cm;
		cm.mon = m;
		cm.yea = yea;
		cm.daysiz = DayInMonth(m, yea);
		cm.firstDow = dy % CAL_WEEK;
		dy += DaysInMonth(m, yea);

		int n = 0;
		for (int w = 0; w < CAL_WEEK - 1; w++) {
			std::vector<CalendarCell> row(CAL_WEEK);
			for (int d = 0; d < CAL_WEEK; d++) {
				if (w == 0 && d < cm.firstDow)
					continue;
				if (n < cm.daysiz) {
					n = AddDay(m, n, yea, 1);
					row[d].day = n;
					row[d].blank = false;
					row[d].highlight = IsHi(yea, m, n, yea, hiliteMon, hiliteDay);
				}
			}
			cm.grid.push_back(row);
		}
		cm.weeks = (int)cm.grid.size();
		y.months[m - 1] = cm;
	}
	return y;
}

/* ---------- 文本渲染（对齐 golden 布局） ---------- */

/* AppendFmt 已收敛至 L1 域层 astro::AppendFmt。
 * 历史教训：此处曾有 5 份完全相同的副本且各自漏带 <stdarg.h>，
 * MinGW 因传递包含掩盖、GCC/Linux 直接编译失败（流水线 #55~#61）。
 * 详见 include/core/domain.h 注释——需要格式化一律用 astro::AppendFmt。 */
using astro::AppendFmt;

static void AppendCells(std::wstring& s, const std::vector<CalendarCell>& row)
{
	for (int d = 0; d < CAL_WEEK; d++) {
		if (row[d].blank)
			s += L"--";
		else
			AppendFmt(s, L"%2d", row[d].day);
		if (d < CAL_WEEK - 1)
			s += L' ';
	}
}

std::wstring GetCalendarMonthText(int yea, int mon, int hiliteMon, int hiliteDay)
{
	CalendarMonth m = ComputeCalendarMonth(yea, mon, yea, hiliteMon, hiliteDay, false);
	std::wstring s;
	/* golden：PrintTab(' ', (16 - len(name)) >> 1) 后 `%s%5d`。 */
	const char* nm = (mon >= 1 && mon <= 12) ? kMonthName[mon] : "?";
	int pad = (16 - (int)strlen(nm)) >> 1;
	if (pad < 0) pad = 0;
	s.append((size_t)pad, L' ');
	s += std::wstring(nm, nm + strlen(nm));
	AppendFmt(s, L"%5d\n", yea);
	for (int d = 0; d < CAL_WEEK; d++) {
		s += std::wstring(kDayName[d], kDayName[d] + 2);
		s += (d < CAL_WEEK - 1) ? L' ' : L'\n';
	}
	for (size_t w = 0; w < m.grid.size(); w++) {
		AppendCells(s, m.grid[w]);
		s += L'\n';
	}
	return s;
}

std::wstring GetCalendarYearText(int yea, int hiliteMon, int hiliteDay)
{
	CalendarYear y = ComputeCalendarYear(yea, hiliteMon, hiliteDay);
	std::wstring s;
	for (int r = 0; r < 4; r++) {
		/* 月份标题行 */
		for (int c = 0; c < 3; c++) {
			int m = r * 3 + c + 1;
			const char* nm = kMonthName[m];
			int pad = (16 - (int)strlen(nm)) >> 1;
			if (pad < 0) pad = 0;
			s.append((size_t)pad, L' ');
			s += std::wstring(nm, nm + strlen(nm));
			AppendFmt(s, L"%5d", yea);
			s += L"   ";                 /* MONTHSPACE 分隔 */
		}
		s += L'\n';
		/* 星期名行 ×3 */
		for (int c = 0; c < 3; c++) {
			for (int d = 0; d < CAL_WEEK; d++) {
				s += std::wstring(kDayName[d], kDayName[d] + 2);
				s += (d < CAL_WEEK - 1) ? L' ' : L' ';
			}
			s += L"  ";
		}
		s += L'\n';
		/* 6 个星期行 */
		for (int w = 0; w < CAL_WEEK - 1; w++) {
			for (int c = 0; c < 3; c++) {
				const CalendarMonth& cm = y.months[r * 3 + c];
				if (w < (int)cm.grid.size())
					AppendCells(s, cm.grid[w]);
				s += L"  ";
			}
			s += L'\n';
		}
		if (r < 3)
			s += L'\n';
	}
	return s;
}

std::string GetCalendarJSON(int yea, int hiliteMon, int hiliteDay)
{
	CalendarYear y = ComputeCalendarYear(yea, hiliteMon, hiliteDay);
	char buf[256];
	std::string out = "{\"calendar\":{";
	snprintf(buf, sizeof(buf), "\"year\":%d,\"months\":[", yea);
	out += buf;
	for (int m = 0; m < 12; m++) {
		const CalendarMonth& cm = y.months[m];
		snprintf(buf, sizeof(buf),
			"%s{\"mon\":%d,\"days\":%d,\"first_dow\":%d,\"grid\":[",
			(m ? "," : ""), cm.mon, cm.daysiz, cm.firstDow);
		out += buf;
		for (size_t w = 0; w < cm.grid.size(); w++) {
			out += (w ? "," : "");
			out += "[";
			for (int d = 0; d < CAL_WEEK; d++) {
				snprintf(buf, sizeof(buf), "%s%d", (d ? "," : ""),
					cm.grid[w][d].blank ? 0 : cm.grid[w][d].day);
				out += buf;
			}
			out += "]";
		}
		out += "]}";
	}
	out += "]}}";
	return out;
}
