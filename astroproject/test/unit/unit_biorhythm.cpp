// astrolog32_unit_biorhythm — P0 生物节律单测（no gtest）。
//
// 验证（原版生物节律为 GDI/图形渲染、-os 不落盘，且 CLI -Yb/gBiorhythm=14 双位数
// 开关不可达 → 无文本金样可对拍，故走「标准正弦公式」oracle，同 P3-A/P3-B/P3-D 纪律）：
//   1) 三周期常数：生理=23 / 情绪=28 / 智力=33（golden astrolog.cpp:748）。
//   2) 标准公式：value(day, cycle) = sin(2π·day/cycle)·100（与 golden RBiorhythm 同）。
//   3) 中心日 = round(JD_target − JD_birth)；窗口默认 ±7 → 15 行，offset ∈ [-7,+7]。
//   4) 奇偶/对称性：value(-day) = -value(day)；value(day+cycle/2) = -value(day)。
//   5) 边界锚：target=本命 → centerDay=0 → 各读数 0%；target=本命+1天 → 三读数可独立算出。
//   6) 机器文本 @0604 格式：15 行、首行 offset=-7、每行 4 列、值可经公式复算。
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <cmath>
#include <vector>
#include "../../include/astrolog_lib.h"
#include "../../include/core/biorhythm.h"

static int g_fail = 0;
#define CHECK(cond) do { \
    if (!(cond)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); g_fail = 1; } \
    } while (0)

/* 独立参考实现（oracle）：与 biorhythm.cpp 平行，防止常数被悄悄改。 */
static double RefBio(double day, double cycle)
{
    return sin(2.0 * 3.14159265358979323846 * day / cycle) * 100.0;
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

static std::vector<std::string> splitLines(const std::string& s)
{
    std::vector<std::string> out;
    std::string cur;
    for (char ch : s) {
        if (ch == '\n') { out.push_back(cur); cur.clear(); }
        else if (ch != '\r') cur.push_back(ch);
    }
    if (!cur.empty()) out.push_back(cur);
    return out;
}

int main()
{
    ChartInput bj = mkci(1958, 7, 4, "12:01", "0", "-8", "-116:23", "39:54");

    /* --- 三周期常数（golden brPhy/brEmo/brInt）--- */
    CHECK(fabs(RefBio(0, 23.0)) < 1e-9);
    CHECK(fabs(RefBio(23.0 / 4, 23.0) - 100.0) < 1e-6);   /* 23/4 天 = +100% 生理峰值 */
    CHECK(fabs(RefBio(28.0 / 4, 28.0) - 100.0) < 1e-6);   /* 28/4 天 = +100% 情绪峰值 */
    CHECK(fabs(RefBio(33.0 / 4, 33.0) - 100.0) < 1e-6);   /* 33/4 天 = +100% 智力峰值 */
    CHECK(fabs(RefBio(23.0 / 2, 23.0)) < 1e-6);           /* 半周期 = 归零 */
    CHECK(fabs(RefBio(3 * 23.0 / 4, 23.0) + 100.0) < 1e-6); /* 3/4 周期 = -100% 谷值 */

    /* --- target = 本命 → centerDay=0，各读数 0% --- */
    BiorhythmResult r0 = ComputeBiorhythm(bj, bj);
    CHECK(r0.centerDay == 0);
    CHECK(r0.rows.size() == 15);
    CHECK(r0.rows[7].dayOffset == 0);   /* index 7 = 中心行（offset 0）*/
    CHECK(fabs(r0.rows[7].physical) < 1e-6);
    CHECK(fabs(r0.rows[7].emotional) < 1e-6);
    CHECK(fabs(r0.rows[7].intellectual) < 1e-6);

    /* --- target = 本命 +1 天（同地同时刻）→ centerDay=1，三读数可独立算出 --- */
    ChartInput t1 = mkci(1958, 7, 5, "12:01", "0", "-8", "-116:23", "39:54");
    BiorhythmResult r1 = ComputeBiorhythm(bj, t1);
    CHECK(r1.centerDay == 1);
    /* 中心行 offset=0 → day=1 */
    CHECK(fabs(r1.rows[7].physical - RefBio(1, 23.0)) < 1e-4);
    CHECK(fabs(r1.rows[7].emotional - RefBio(1, 28.0)) < 1e-4);
    CHECK(fabs(r1.rows[7].intellectual - RefBio(1, 33.0)) < 1e-4);

    /* --- 奇偶/对称性与公式一致性（遍历全部 15 行）--- */
    for (size_t i = 0; i < r1.rows.size(); i++) {
        const BiorhythmRow& row = r1.rows[i];
        long day = r1.centerDay + row.dayOffset;
        CHECK(fabs(row.physical - RefBio((double)day, 23.0)) < 1e-6);
        CHECK(fabs(row.emotional - RefBio((double)day, 28.0)) < 1e-6);
        CHECK(fabs(row.intellectual - RefBio((double)day, 33.0)) < 1e-6);
        /* 奇偶对称 */
        CHECK(fabs(row.physical + RefBio(-(double)day, 23.0)) < 1e-6);
        CHECK(fabs(row.emotional + RefBio(-(double)day, 28.0)) < 1e-6);
        CHECK(fabs(row.intellectual + RefBio(-(double)day, 33.0)) < 1e-6);
    }

    /* --- 窗口与 offset 单调 --- */
    CHECK(r1.rows[0].dayOffset == -7);
    CHECK(r1.rows[14].dayOffset == +7);
    for (size_t i = 1; i < r1.rows.size(); i++)
        CHECK(r1.rows[i].dayOffset == r1.rows[i - 1].dayOffset + 1);

    /* --- 机器文本 @0604 格式 --- */
    std::wstring wt = GetBiorhythmMachineText(bj, t1);
    std::string s;
    for (wchar_t wc : wt) s.push_back((char)wc);
    CHECK(s.find("@0604") == 0);              /* 以 @0604 开头 */
    int dataRows = 0;
    bool firstOffsetOk = false;
    for (std::string line : splitLines(s)) {
        if (line.empty() || line[0] == '#') continue;
        int off; double p, e, i2;
        if (sscanf(line.c_str(), "%d %lf %lf %lf", &off, &p, &e, &i2) == 4) {
            dataRows++;
            if (dataRows == 1) firstOffsetOk = (off == -7);
            /* 机器文本四舍五入 1 位小数 → 最大舍入误差 0.05，容差取 0.06。 */
            CHECK(fabs(p - RefBio((double)(1 + off), 23.0)) < 0.06);
        }
    }
    CHECK(dataRows == 15);
    CHECK(firstOffsetOk);

    /* --- JSON 含关键字段 --- */
    std::string j = GetBiorhythmJSON(bj, t1);
    CHECK(j.find("\"biorhythm\"") != std::string::npos);
    CHECK(j.find("\"center_day\":1") != std::string::npos);

    if (g_fail) {
        fprintf(stderr, "\nunit_biorhythm: FAILED\n");
        return 1;
    }
    fprintf(stderr, "unit_biorhythm: all checks passed\n");
    return 0;
}
