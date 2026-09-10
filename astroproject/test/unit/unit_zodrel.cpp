// astrolog32_unit_zodrel — P3-G 黄道释放 Zodiacal Releasing 单测（no gtest）。
//
// 验证纪律（Feathers 自产审批基线）：原版该表仅由菜单命令 cmdZodRel2 →
// wi.nMode = gZodRel(55) → ProcessState 置 us.fZodRel 触发；CLI 开关字母已穷举
// 排除（与 P3-C Decennial 同构）→ **无原版文本金样**，故走「算法自洽 +
// 标准占星事实」oracle，与 P3-A/B/C/D/E 同款纪律。
//
// 断言：
//   1) 结构：L1 段数 == period；L1 星座 == (startSign + n) mod 12。
//   2) L1 段长 == daysperyear × planper[sign]（365.25 / 埃及年 360）。
//   3) L2 首条步长 == (daysperyear/12) × planper[sign1]；L2 星座自 sign1+1
//      起逐星座递增（未触发 LB 的段）。
//   4) LB：默认 Aries/6 段（planper=15，L2 未走满一圈）→ 0 次；起始 Cap(9)
//      （planper=30，L2 走到段首前一宫）→ 恰 1 次，且跳对宫（Sag→Gem 的下一
//      星座 Cnc）。
//   5) 日期严格单调不减；首条 == 出生日且 sign == startSign。
//   6) egyptian → 年长 360（段长缩短）；27cap → 仅改 Cap(9) 段长。
//   7) @0606 机器文本头 + JSON 字段。
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <cmath>
#include "../../include/astrolog_lib.h"
#include "../../include/core/zodrel.h"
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

static double jdOfP(const ZodRelPeriod& p) { return jdOf(p.y, p.m, p.d); }

/* 星座年限表（= 星座守护星的七政年限），与 golden planper[] 同 */
static void planperOf(bool cap27, int out[12])
{
    int base[12] = { 15, 8, 20, 25, 19, 20, 8, 15, 12, 30, 30, 12 };
    for (int i = 0; i < 12; i++) out[i] = base[i];
    out[9] = cap27 ? 27 : 30;
}

int main()
{
    /* 北京 1958-07-04 12:01 CST(+8) */
    ChartInput bj = mkci(1958, 7, 4, "12:01", "0", "-8", "-116:23", "39:54");

    /* ---------- 默认：起始 Aries(0) / 6 段 / 365.25 ---------- */
    ZodRelResult r = ComputeZodRel(bj, 0, 6, false, false);
    CHECK(r.startSign == 0);
    CHECK(r.periods1 == 6);
    CHECK(!r.egyptian);
    CHECK(!r.cap27);

    /* 1) L1 段数 + 星座递增 */
    int l1 = 0, l2 = 0, lbCount = 0;
    std::vector<int> l1Idx;
    for (size_t i = 0; i < r.periods.size(); i++) {
        if (r.periods[i].level == 1) { l1Idx.push_back((int)i); l1++; }
        else { l2++; if (r.periods[i].lb) lbCount++; }
    }
    CHECK(l1 == 6);
    for (int n = 0; n < l1; n++)
        CHECK(r.periods[l1Idx[n]].sign == (0 + n) % 12);

    /* 5) 首条 == 出生日 + sign == startSign */
    CHECK(r.periods[0].y == 1958);
    CHECK(r.periods[0].m == 7);
    CHECK(r.periods[0].d == 4);
    CHECK(r.periods[0].sign == 0);
    CHECK(r.periods[0].level == 1);

    /* 5) 日期严格单调不减 */
    for (size_t i = 1; i < r.periods.size(); i++)
        CHECK(jdOfP(r.periods[i]) >= jdOfP(r.periods[i - 1]));

    /* 2) L1 段长 == daysperyear × planper[sign] */
    int pp[12]; planperOf(false, pp);
    for (int n = 0; n < l1 - 1; n++) {
        double d0 = jdOfP(r.periods[l1Idx[n]]);
        double d1 = jdOfP(r.periods[l1Idx[n + 1]]);
        double expect = 365.25 * (double)pp[r.periods[l1Idx[n]].sign];
        CHECK(fabs((d1 - d0) - expect) < 1.5);   /* 闰年漂移 ≤1 天 */
    }

    /* 3) L2 首条步长 == (daysperyear/12) × planper[sign1]；星座自 sign1+1 递增 */
    for (int n = 0; n < l1; n++) {
        int start = l1Idx[n];
        int end = (n + 1 < l1) ? l1Idx[n + 1] : (int)r.periods.size();
        CHECK(end > start + 1);                       /* 每段至少 1 条 L2 */
        double d0 = jdOfP(r.periods[start]);
        double d1 = jdOfP(r.periods[start + 1]);
        double expect = (365.25 / 12.0) * (double)pp[r.periods[start].sign];
        CHECK(fabs((d1 - d0) - expect) < 1.5);
        /* L2 星座自段首的下一星座起逐星座递增（未触发 LB 的段） */
        bool segLB = false;
        for (int k = start + 1; k < end; k++) if (r.periods[k].lb) segLB = true;
        if (!segLB) {
            int sign1 = r.periods[start].sign;
            for (int k = start + 1; k < end; k++) {
                CHECK(r.periods[k].level == 2);
                CHECK(r.periods[k].sign == (sign1 + (k - start)) % 12);
            }
        }
    }

    /* 4) LB：L2 序列走满一圈（累计 214 > 12×planper 才不触发）→ 仅当
     *    planper[sign1] >= 19 时成立。默认 Aries 起 6 段：Ari(15)/Tau(8) 无，
     *    Gem(20)/Cnc(25)/Leo(19)/Vir(20) 各 1 次 → 共 4 次。 */
    CHECK(lbCount == 4);
    for (int n = 0; n < l1; n++) {
        int start = l1Idx[n];
        int end = (n + 1 < l1) ? l1Idx[n + 1] : (int)r.periods.size();
        int c = 0;
        for (int k = start + 1; k < end; k++) if (r.periods[k].lb) c++;
        int sign1 = r.periods[start].sign;
        CHECK(c == (12 * pp[sign1] >= 214 ? 1 : 0));
    }

    /* ---------- 起始 Cap(9)：L2 走满一圈 → 恰 1 次 LB ---------- */
    ZodRelResult r9 = ComputeZodRel(bj, 9, 1, false, false);
    CHECK(r9.startSign == 9);
    CHECK(r9.periods[0].sign == 9);
    int lb9 = 0, lbSign = -1;
    for (size_t i = 0; i < r9.periods.size(); i++)
        if (r9.periods[i].lb) { lb9++; lbSign = r9.periods[i].sign; }
    CHECK(lb9 == 1);
    /* Sag(8) 走回段首 Cap 前一宫 → 跳对宫 Gem(2) → 输出下一星座 Cnc(3) */
    CHECK(lbSign == 3);

    /* ---------- 6) 埃及年 360：段长缩短 ---------- */
    ZodRelResult re = ComputeZodRel(bj, 0, 6, true, false);
    CHECK(re.egyptian);
    std::vector<int> l1e;
    for (size_t i = 0; i < re.periods.size(); i++)
        if (re.periods[i].level == 1) l1e.push_back((int)i);
    CHECK(l1e.size() == 6);
    double dE = jdOfP(re.periods[l1e[1]]) - jdOfP(re.periods[l1e[0]]);
    CHECK(fabs(dE - 360.0 * 15.0) < 1.5);            /* Aries 段 15 年 × 360 */
    /* 同段在 365.25 口径下更长 */
    double dG = jdOfP(r.periods[l1Idx[1]]) - jdOfP(r.periods[l1Idx[0]]);
    CHECK(dE < dG - 50.0);

    /* ---------- 6) 27cap：仅改 Cap(9) 段长 ---------- */
    ZodRelResult rc = ComputeZodRel(bj, 9, 1, false, false);
    ZodRelResult rc27 = ComputeZodRel(bj, 9, 1, false, true);
    CHECK(rc27.cap27);
    /* 起始段为 Cap：30 → 27 年限，用 L2 首条步长体现 */
    double s30 = jdOfP(rc.periods[1]) - jdOfP(rc.periods[0]);
    double s27 = jdOfP(rc27.periods[1]) - jdOfP(rc27.periods[0]);
    CHECK(fabs(s30 - (365.25 / 12.0) * 30.0) < 1.5);
    CHECK(fabs(s27 - (365.25 / 12.0) * 27.0) < 1.5);
    /* 非 Cap 段（起始 Aries/3 段，sign1 ∈ {0,1,2}）：L1 段长只取 planper[sign1]
     * → 两种口径下 L1 起始日期应完全一致；L2 走经 Cap(9) 的步长会变，故只比
     * L1 与段内前 7 条 L2（sign=1..7，尚未触及 Cap）。 */
    ZodRelResult ra = ComputeZodRel(bj, 0, 3, false, false);
    ZodRelResult ra27 = ComputeZodRel(bj, 0, 3, false, true);
    CHECK(ra.periods.size() == ra27.periods.size());
    for (size_t i = 0; i < ra.periods.size(); i++) {
        CHECK(ra.periods[i].sign == ra27.periods[i].sign);
        CHECK(ra.periods[i].level == ra27.periods[i].level);
        if (ra.periods[i].level == 1)
            CHECK(jdOfP(ra.periods[i]) == jdOfP(ra27.periods[i]));
    }
    /* 段0（Aries）前 7 条 L2：sign 1..7，步长不含 planper[9] → 日期一致 */
    for (int k = 1; k <= 7; k++)
        CHECK(jdOfP(ra.periods[k]) == jdOfP(ra27.periods[k]));

    /* ---------- 7) @0606 机器文本 + JSON ---------- */
    std::wstring w = GetZodRelMachineText(bj, 0, 6, false, false);
    CHECK(w.find(L"@0606") == 0);
    CHECK(w.find(L"# mode: zodrel") != std::wstring::npos);
    CHECK(w.find(L"# start_sign=0(Ari) periods=6 yearlen=365.25 cap27=0 birth=1958.07.04")
        != std::wstring::npos);
    int lines = 0;
    for (size_t i = 0; i < w.size(); i++) if (w[i] == L'\n') lines++;
    CHECK(lines == 3 + (int)r.periods.size());   /* @0606 + 2 行头 + N 条 */

    std::string j = GetZodRelJSON(bj, 0, 6, false, false);
    CHECK(j.find("\"zodrel\"") != std::string::npos);
    CHECK(j.find("\"start_sign\":0") != std::string::npos);
    CHECK(j.find("\"periods\":6") != std::string::npos);
    CHECK(j.find("\"yearlen\":365.25") != std::string::npos);

    if (g_fail) {
        fprintf(stderr, "\nunit_zodrel: FAILED\n");
        return 1;
    }
    fprintf(stderr, "unit_zodrel: all checks passed\n");
    return 0;
}
