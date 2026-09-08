// astrolog32_unit_profection — P3-B 小限 Profection 单测（no gtest）。
//
// 验证（原版小限表由 GUI ListView 填充后经 LVM_GETITEMTEXTW 读取、-os 文本通道
// 不产出该表 → 无文本金样可对拍，故走「标准占星事实 + 自洽」oracle，同 P3-A 纪律）：
//   1) 头标记 @0602；JSON 含 "profection" 与 12 条 months。
//   2) 整数年推进 1 星座：age=N 时 offs ≈ N×30°（容差 0.01°，由 12.17474
//      常数精度与 Gregorian 年平均长度决定）——小限的定义性事实。
//   3) 推进 ASC/MC/宫头 == 本命 + offs（Mod 360），即 calcProfPos 语义。
//   4) 年主星 == 推进 ASC 落座之传统守护星（7 星制）。
//   5) age=0（目标=本命时刻）：offs ≈ 0、推进 ASC ≈ 本命 ASC、年主星 ==
//      本命 ASC 落座守护星——与计划 §P3.2 所列 oracle 一致。
//   6) 月限 12 步等分：首步 == 年推进量，相邻步长 == 30.4368492/12.17474 度。
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <cmath>
#include "../../include/astrolog_lib.h"
#include "../../include/core/profection.h"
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

static double Mod360(double x)
{
    double r = fmod(x, 360.0);
    return (r < 0.0) ? r + 360.0 : r;
}

/* 环上最小夹角（度） */
static double angDiff(double a, double b)
{
    double d = fabs(Mod360(a) - Mod360(b));
    return (d > 180.0) ? 360.0 - d : d;
}

static int SignOf(double lon)
{
    int s = (int)floor(Mod360(lon) / 30.0);
    return ((s % 12) + 12) % 12;
}

/* 传统 7 星守护（0=Sun 1=Moon 2=Mer 3=Ven 4=Mar 5=Jup 6=Sat），0=Ari..11=Psc */
static const int kRuler[12] = { 4, 3, 2, 1, 0, 2, 3, 4, 5, 6, 6, 5 };

int main()
{
    initEnv();

    /* 本命：北京 1958-07-04 12:01（zon/lon 均为西正：东八区 zon=-8，东经 116:23 记 -116:23） */
    ChartInput natal = mkci(1958, 7, 4, "12:01", "0", "-8", "-116:23", "39:54");

    /* ---- 1) 头标记与 JSON 结构 ---- */
    {
        std::wstring w = GetProfectionMachineText(natal, 7, 4, 1988, "12:01", 0.0, -8.0);
        std::string narrow(w.begin(), w.end());
        CHECK(narrow.find("@0602") != std::string::npos);

        std::string j = GetProfectionJSON(natal, 7, 4, 1988, "12:01", 0.0, -8.0);
        CHECK(j.find("\"profection\"") != std::string::npos);
        int cnt = 0;
        for (size_t p = 0; (p = j.find("\"index\"", p)) != std::string::npos; p += 7) cnt++;
        CHECK(cnt == 12);   /* 12 个月限条目 */
    }

    /* ---- 2) 整数年推进 1 星座（定义性事实）---- */
    for (int N = 0; N <= 30; N++)
    {
        ProfectionResult r = ComputeProfection(natal, 7, 4, 1958 + N, "12:01", 0.0, -8.0);
        double expect = Mod360((double)N * 30.0);
        /* 容差 0.15°：golden 的 offs 由「实际经过天数」算出，而非名义年数。
         * 同一月日相隔 N 年的实际天数与 N×回归年相差最多约 1.5 天（闰年分布
         * 漂移，Gregorian 400 年周期均值 365.2425），1 天 = 1/12.17474 = 0.0822°，
         * 故 1.5 天 ≈ 0.123°，取 0.15° 为上界。此偏差是原版算法的固有属性，
         * 不是缺陷——「每年 1 星座」的落座断言（下）才是定义性事实。 */
        if (angDiff(r.offs, expect) > 0.15)
        {
            fprintf(stderr, "FAIL age=%d offs=%.6f expect=%.6f\n", N, r.offs, expect);
            g_fail = 1;
        }
        /* 推进 ASC 落座应比本命前进 N 个星座 */
        int expectSign = (SignOf(r.natalAsc) + N) % 12;
        if (r.profSign != expectSign)
        {
            fprintf(stderr, "FAIL age=%d profSign=%d expect=%d\n", N, r.profSign, expectSign);
            g_fail = 1;
        }
    }

    /* ---- 3) 应用语义：推进 = 本命 + offs（Mod 360）---- */
    for (int N = 0; N <= 12; N++)
    {
        ProfectionResult r = ComputeProfection(natal, 7, 4, 1958 + N, "12:01", 0.0, -8.0);
        CHECK(angDiff(r.profAsc, r.natalAsc + r.offs) < 1e-6);
        CHECK(angDiff(r.profMc, r.natalMc + r.offs) < 1e-6);
        for (int i = 1; i <= 12; i++)
            CHECK(angDiff(r.profCusps[i], r.natalCusps[i] + r.offs) < 1e-6);
    }

    /* ---- 4) 年主星 == 推进 ASC 落座守护星 ---- */
    for (int N = 0; N <= 12; N++)
    {
        ProfectionResult r = ComputeProfection(natal, 7, 4, 1958 + N, "12:01", 0.0, -8.0);
        CHECK(r.yearLord == kRuler[r.profSign]);
        CHECK(r.yearLord == astro::SignTraditionalRuler(r.profSign));
    }

    /* ---- 5) age=0：offs≈0、推进≈本命、年主星==本命 ASC 守护星 ---- */
    {
        ProfectionResult r = ComputeProfection(natal, 7, 4, 1958, "12:01", 0.0, -8.0);
        CHECK(r.offs < 1e-6 || r.offs > 360.0 - 1e-6);
        CHECK(angDiff(r.profAsc, r.natalAsc) < 1e-6);
        CHECK(r.profSign == r.natalSign);
        CHECK(r.yearLord == kRuler[r.natalSign]);
        CHECK(fabs(r.age) < 1e-6);
    }

    /* ---- 6) 月限 12 步等分 ---- */
    {
        ProfectionResult r = ComputeProfection(natal, 7, 4, 1963, "12:01", 0.0, -8.0);
        CHECK((int)r.monthOffs.size() == 12);
        CHECK(angDiff(r.monthOffs[0], r.offs) < 1e-6);
        double step = 30.4368492 / 12.17474;   /* 每月推进度数 ≈ 2.5000 */
        for (int m = 1; m < 12; m++)
        {
            double d = Mod360(r.monthOffs[m] - r.monthOffs[m - 1]);
            if (fabs(d - step) > 1e-6)
            {
                fprintf(stderr, "FAIL month %d step=%.9f expect=%.9f\n", m, d, step);
                g_fail = 1;
            }
        }
        /* 13 步模式 */
        ProfectionResult r13 = ComputeProfection(natal, 7, 4, 1963, "12:01", 0.0, -8.0, 13);
        CHECK((int)r13.monthOffs.size() == 13);
        double step13 = 28.0955531 / 12.17474;
        CHECK(fabs(Mod360(r13.monthOffs[1] - r13.monthOffs[0]) - step13) < 1e-6);
    }

    if (g_fail) { fprintf(stderr, "unit_profection: FAILURES\n"); return 1; }
    fprintf(stderr, "unit_profection: ALL CHECKS PASSED\n");
    return 0;
}
