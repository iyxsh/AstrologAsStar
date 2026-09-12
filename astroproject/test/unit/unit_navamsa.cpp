// astrolog32_unit_navamsa — P2 分盘族「九分盘 D9 / gNavamsa=54」单测（no gtest）。
//
// 验收纪律：本模式是 P2 分盘族里**唯一有原版真金样**的（原版 `-9` / us.fNavamsa
// 命令行可达，其余 gAnti*/g12parts* 只由 GUI 菜单置位 → oracle）。故此处锁死两类
// 断言：① 纯函数 Navamsa() 对**真金样数字**逐位吻合；② golden 的固有语义性质。
//
// Navamsa()（utils.cpp）语义（原版注释："each sign is divided into ninths ...
// Degrees within signs are unaffected"）：
//     sign2 = Mod12( ((s-1&3) ^ (2*(s-1&1)))*3 + (int)(unit*0.3) + 1 )
//     Navamsa(deg) = Sign2Z(sign2) + unit        // ★ unit 原样保留，只换星座
// 即它**不是**经典 D9 的 `12·lon` 缩放（lon=40 → 本式 10(Ari)，经典式 120(Leo)）。
//
// 断言：
//   1) 真金样锚点表（bj-1958-1204 `--o0 + -9`）：18 组 基点→九分盘 逐位一致。
//   2) 星座内度数不变（unit 保留）——式子的定义性质。
//   3) 值域 [0,360)。
//   4) ≠ 经典 12·lon 变体（lon=40 → 10，非 120），与本仓十二分盘同为「golden 变体」。
//   5) 星座起点（unit=0）映射表：四元素轮转 Ari/Cap/Lib/Can。
#include <cstdio>
#include <cmath>
#include "../../include/astrolog_lib.h"
#include "../../include/utils/utils.h"        /* Navamsa / Sign2Z / Z2Sign */

static int g_fail = 0;
#define CHECK(cond) do { \
    if (!(cond)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); g_fail = 1; } \
    } while (0)

static bool Near(double a, double b, double eps) { return std::fabs(a - b) <= eps; }

/* 归一差值（处理 0/360 环绕） */
static double AngDiff(double a, double b)
{
    double d = std::fmod(std::fabs(a - b), 360.0);
    return d > 180.0 ? 360.0 - d : d;
}

int main(void)
{
    /* ---- 1) 真金样锚点表（bj-1958-1204：--o0 + -9 产出，9 位小数）---- */
    /* 只取「输出 = Navamsa(基点)」的对象：全部星体 + NoN/For/Asc/Mid +
     * 非 quirk 宫位槽（2nd/3rd/11t/12t）。六个 quirk 槽（IC/5th/6th/Des/
     * 8th/9th）读的是未映射的 cp0.cusp_pos[]，不代表 Navamsa() 的取值，故排除。 */
    struct { double in, out; } T[] = {
        { 101.682247041, 191.682247041 },   /* Sun：11Can41 → 11Lib41 */
        { 317.446030488, 347.446030488 },   /* Moo */
        { 118.522208881, 358.522208881 },   /* Mer */
        {  68.496296322, 248.496296322 },   /* Ven */
        {  18.764971910, 168.764971910 },   /* Mar */
        { 202.094125822,  22.094125822 },   /* Jup */
        { 260.980158983, 200.980158983 },   /* Sat */
        { 130.076614676, 100.076614676 },   /* Ura */
        { 212.033268892,  92.033268892 },   /* Nep */
        { 150.448861712, 270.448861712 },   /* Plu */
        { 207.632257324,  87.632257324 },   /* NoN */
        {  42.399061646,  12.399061646 },   /* For */
        { 186.635278198, 216.635278198 },   /* Asc：6Lib38 → 6Sco38 */
        { 213.326256457,  93.326256457 },   /* 2nd */
        { 244.061813631,  34.061813631 },   /* 3rd */
        {  97.620553063, 157.620553063 },   /* Mid：7Can37 → 7Vir37 */
        { 130.934057632, 100.934057632 },   /* 11t */
        { 161.007576039,  11.007576039 },   /* 12t */
    };
    const int nT = (int)(sizeof(T) / sizeof(T[0]));
    for (int i = 0; i < nT; i++) {
        double got = Navamsa(T[i].in);
        CHECK(Near(got, T[i].out, 1e-8));
    }

    /* ---- 2) 星座内度数不变（unit 保留，仅换星座）---- */
    for (int i = 0; i < nT; i++) {
        double unitIn  = T[i].in  - Sign2Z(Z2Sign(T[i].in));
        double unitOut = T[i].out - Sign2Z(Z2Sign(T[i].out));
        CHECK(Near(unitIn, unitOut, 1e-8));
    }

    /* ---- 3) 值域 ---- */
    for (int i = 0; i < nT; i++) {
        double y = Navamsa(T[i].in);
        CHECK(y >= 0.0 && y < 360.0);
    }

    /* ---- 4) ≠ 经典 12·lon 变体：Navamsa(40) = 10（Ari 10），经典式会给 120 ---- */
    CHECK(Near(Navamsa(40.0), 10.0, 1e-12));
    CHECK(!Near(Navamsa(40.0), std::fmod(12.0 * 40.0, 360.0), 1e-6));

    /* ---- 5) 星座起点（unit=0）映射：四元素轮转 Ari→Ari/Cap/Lib/Can ---- */
    struct { int s; int s2; } S[] = {
        {  1,  1 },  /* Ari → Ari */
        {  2, 10 },  /* Tau → Cap */
        {  3,  7 },  /* Gem → Lib */
        {  4,  4 },  /* Can → Can */
        {  5,  1 }, {  6, 10 }, {  7,  7 }, {  8,  4 },
        {  9,  1 }, { 10, 10 }, { 11,  7 }, { 12,  4 },
    };
    for (int i = 0; i < 12; i++) {
        double y = Navamsa(Sign2Z(S[i].s));       /* 星座起点 */
        CHECK(Near(y, Sign2Z(S[i].s2), 1e-9));
    }

    if (g_fail)
        fprintf(stderr, "unit_navamsa: FAILED\n");
    else
        fprintf(stderr, "unit_navamsa: all checks passed (%d golden anchors)\n", nT);
    return g_fail ? 1 : 0;
}
