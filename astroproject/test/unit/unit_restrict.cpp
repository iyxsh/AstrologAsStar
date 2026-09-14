// astrolog32_unit_restrict — -R 对象可见性族单元测试（no gtest）。
//
// 覆盖两层：
//  ① AstroParseObjectName() —— 等价于原版 NParseSz(sz, pmObjectEn)
//     · 数字回退："11"→11（cch<3 绕过名称表）、"1"→1、"117"→117、"118"→118
//     · 名称匹配（前三字符、大小写不敏感）：Sun/Moo/Jup/Jupiter/Cup/Pro/Asc/IC/For…
//     · IC 特判（补空格成 "IC "）、首尾空白裁剪、无匹配 → 0
//  ② ConfigProcessTokens() 的 -R 族文法（core/config.cpp case 'R'）：
//     · -R0/-R1/-RC/-Ru/-RU 全隐/全显/翻宫头/翻天王星族/翻恒星
//     · -R（裸）翻 小行星 oChi..oVesta + oLil..oEP
//     · -R <obj>… 只翻指定对象（数字索引 / 对象名 / 多对象）
//     · -R<非0/1字母> 无对象参数时 ≡ 裸 -R；-R11 因 ch1='1' ≡ -R1（全显）
//     · -RT 作用于 ignore2[]（ignore1 不动）
//     · 越界对象（-R 118）报错返回 0
//     · 翻转是对合（两次 -R == 原状态）
//
// 数值/写出器对齐由 test/verify_cli.py 的 mode=restrict 金样矩阵守卫
// （8 场景 × 10 形态 = 80 份真金样）。
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <math.h>          /* fabs（LegacySunDistance 金样锚点断言） */

#include "../../include/core/config.h"
#include "../../include/core/planet.h"    /* oChi/oVesta/oLil/oEP/uranLo/uranHi/starLo/starHi/cuspLo/oCusp12th/cObj */
#include "../../include/utils/utils.h"    /* byte */
#include "../../include/models/settings.h"
#include "../../include/astrolog_lib.h"  /* AstroParseObjectName */

extern US us;
extern byte ignore1[];
extern byte ignore2[];
extern byte ignore3[];

#define CHECK(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        return 1; \
    } \
} while (0)

/* ---- 原版默认 ignore[]（planet.cpp:27 ignore1 / :41 ignore2）逐值基线 ----
 * 仅列本套件涉及的对象；其余不参与断言。 */
struct Snap {
    byte i1[NUMBER_OBJECTS];
    byte i2[NUMBER_OBJECTS];
    byte i3[NUMBER_OBJECTS];
    int  allStar, nStar;
};
static Snap g_snap;

static void take_snap(void)
{
    memcpy(g_snap.i1, ignore1, sizeof(g_snap.i1));
    memcpy(g_snap.i2, ignore2, sizeof(g_snap.i2));
    memcpy(g_snap.i3, ignore3, sizeof(g_snap.i3));
    g_snap.allStar = us.fAllStar;
    g_snap.nStar = us.nStar;
}
static void restore_snap(void)
{
    memcpy(ignore1, g_snap.i1, sizeof(g_snap.i1));
    memcpy(ignore2, g_snap.i2, sizeof(g_snap.i2));
    memcpy(ignore3, g_snap.i3, sizeof(g_snap.i3));
    us.fAllStar = g_snap.allStar;
    us.nStar = g_snap.nStar;
}

/* 统计本套件关心的区间里与快照**不同**的下标集合 */
static int n_diff(const byte* a, const byte* base, int lo, int hi)
{
    int c = 0;
    for (int j = lo; j <= hi; j++) if (a[j] != base[j]) c++;
    return c;
}

static int apply_v(const char* const* v, int n)
{
    char e[256];
    return ConfigProcessTokens(v, n, e, sizeof(e));
}
static int apply1(const char* a)
{
    const char* v[1] = { a };
    return apply_v(v, 1);
}
static int apply2(const char* a, const char* b)
{
    const char* v[2] = { a, b };
    return apply_v(v, 2);
}
static int apply3(const char* a, const char* b, const char* c)
{
    const char* v[3] = { a, b, c };
    return apply_v(v, 3);
}

/* ==========================================================================
 * ① AstroParseObjectName
 * ========================================================================== */
static int test_parse_object_name(void)
{
    /* 数字回退（cch<3 或名称表无匹配 → atoi） */
    CHECK(AstroParseObjectName("11") == oChi);
    CHECK(AstroParseObjectName("1")  == oSun);
    CHECK(AstroParseObjectName("12") == oCeres);
    CHECK(AstroParseObjectName("16") == oNoNode);
    CHECK(AstroParseObjectName("18") == oLil);
    CHECK(AstroParseObjectName("20") == oVtx);
    CHECK(AstroParseObjectName("117") == cObj);
    CHECK(AstroParseObjectName("118") == 118);       /* 越界也如实返回 */
    CHECK(AstroParseObjectName("0") == 0);
    CHECK(AstroParseObjectName("xyz") == 0);
    CHECK(AstroParseObjectName("") == 0);
    CHECK(AstroParseObjectName(NULL) == 0);

    /* 名称匹配：前三字符、大小写不敏感 */
    CHECK(AstroParseObjectName("Sun") == oSun);
    CHECK(AstroParseObjectName("sun") == oSun);
    CHECK(AstroParseObjectName("SUN") == oSun);
    CHECK(AstroParseObjectName("Moo") == oMoo);
    CHECK(AstroParseObjectName("Jup") == oJup);
    CHECK(AstroParseObjectName("Jupiter") == oJup);
    CHECK(AstroParseObjectName("Ura") == oUra);
    CHECK(AstroParseObjectName("Plu") == oPlu);
    CHECK(AstroParseObjectName("Chi") == oChi);
    CHECK(AstroParseObjectName("Cer") == oCeres);
    CHECK(AstroParseObjectName("Pal") == oPallas);
    CHECK(AstroParseObjectName("Ves") == oVesta);
    CHECK(AstroParseObjectName("NoN") == oNoNode);
    CHECK(AstroParseObjectName("SoN") == oSoNode);
    CHECK(AstroParseObjectName("Lil") == oLil);
    CHECK(AstroParseObjectName("For") == oFor);
    CHECK(AstroParseObjectName("Ver") == oVtx);
    CHECK(AstroParseObjectName("EaP") == oEP);
    CHECK(AstroParseObjectName("Asc") == oAsc);
    CHECK(AstroParseObjectName("Des") == oDes);
    CHECK(AstroParseObjectName("Cup") == oCupido);
    CHECK(AstroParseObjectName("Pos") == oPoseidon);
    CHECK(AstroParseObjectName("Pro") == oProserpina);
    CHECK(AstroParseObjectName("Proserpina") == oProserpina);

    /* IC 特判（cch<3 但补空格后成 "IC " → oAsc+3，本仓第 4 宫头无独立枚举名）。
     * ★ 原版该特判是**大小写敏感**的（`sz[0]==L'I' && sz[1]==L'C'`），
     *   故 "ic" 不走特判 → cch=2 <3 → atoi("ic") = 0。 */
    CHECK(AstroParseObjectName("IC") == (cuspLo + 3));
    CHECK(AstroParseObjectName("ic") == 0);

    /* 首尾空白裁剪 */
    CHECK(AstroParseObjectName("  Sun  ") == oSun);
    CHECK(AstroParseObjectName("  11 ") == oChi);

    /* 恒星槽（43..117）：原版名称表是 szObjShortNameEnglish[NUMBER_OBJECTS]，
     * pmObjectEn 分支 `for (i=0;i<=cObj;i++)` 会走到恒星名 → `-R Ach` 使
     * starLo=43 可见（真金样 test/golden/<scenario>.Rstar.golden.txt）。
     * ★ 这条断言同时守卫"名称表必须 118 项"——表若截断到 oProserpina=42，
     *   走全表即越界读（2026-09-14 曾 SIGSEGV）。 */
    CHECK(AstroParseObjectName("Ach") == starLo);
    CHECK(AstroParseObjectName("Achernar") == starLo);
    CHECK(AstroParseObjectName("Sad") == starHi);
    CHECK(AstroParseObjectName("117") == starHi);

    /* 过短（<3 且非数字）→ 0 */
    CHECK(AstroParseObjectName("Su") == 0);
    CHECK(AstroParseObjectName("S") == 0);

    /* 每个对象名（英文短名的前 3 字符）都能解析回自身 */
    static const wchar_t* names[] = {
        L"Earth", L"Sun ", L"Moon", L"Mercury", L"Venus", L"Mars",
        L"Jupiter", L"Saturn", L"Uranus", L"Neptune", L"Pluto",
        L"Chiron", L"Ceres", L"Pallas", L"Juno", L"Vesta",
        L"NoNode", L"SoNode", L"Lilith", L"Fortune", L"Vertex", L"EaPoint",
        L"Ascendant", L"2nd Cusp", L"3rd Cusp", L"IC ",
        L"5th Cusp", L"6th Cusp", L"Descendant", L"8th Cusp",
        L"9th Cusp", L"Midheaven", L"11th Cusp", L"12th Cusp",
        L"Cupido", L"Hades", L"Zeus", L"Kronos",
        L"Apollon", L"Admetos", L"Vulkanus", L"Poseidon", L"Proserpina"
    };
    for (int i = 0; i < 43; i++) {
        char n3[4];
        for (int k = 0; k < 3; k++) n3[k] = (char)names[i][k];
        n3[3] = '\0';
        CHECK(AstroParseObjectName(n3) == i);
    }
    return 0;
}

/* ==========================================================================
 * ② -R 族文法
 * ========================================================================== */
static int test_restrict_forms(void)
{
    take_snap();

    /* --- -R0：全隐（1..cObj 全 1） --- */
    restore_snap();
    CHECK(apply1("-R0") == 1);
    for (int j = 1; j <= cObj; j++) CHECK(ignore1[j] == 1);
    CHECK(n_diff(ignore2, g_snap.i2, 1, cObj) == 0);   /* ignore2 不动 */

    /* --- -R1：全显（1..cObj 全 0）且 us.fAllStar 置 1 --- */
    restore_snap();
    CHECK(apply1("-R1") == 1);
    for (int j = 1; j <= cObj; j++) CHECK(ignore1[j] == 0);
    CHECK(us.fAllStar == 1);

    /* --- -RC：只翻宫头 cuspLo..oCusp12th --- */
    restore_snap();
    CHECK(apply1("-RC") == 1);
    for (int j = cuspLo; j <= oCusp12th; j++)
        CHECK(ignore1[j] == (byte)!g_snap.i1[j]);
    CHECK(n_diff(ignore1, g_snap.i1, 1, cuspLo - 1) == 0);
    CHECK(n_diff(ignore1, g_snap.i1, oCusp12th + 1, cObj) == 0);

    /* --- -Ru：只翻天王星族 uranLo..uranHi --- */
    restore_snap();
    CHECK(apply1("-Ru") == 1);
    for (int j = uranLo; j <= uranHi; j++)
        CHECK(ignore1[j] == (byte)!g_snap.i1[j]);
    CHECK(n_diff(ignore1, g_snap.i1, 1, uranLo - 1) == 0);
    CHECK(n_diff(ignore1, g_snap.i1, uranHi + 1, cObj) == 0);

    /* --- -RU：只翻恒星 starLo..starHi --- */
    restore_snap();
    CHECK(apply1("-RU") == 1);
    CHECK(n_diff(ignore1, g_snap.i1, starLo, starHi) > 0);
    CHECK(n_diff(ignore1, g_snap.i1, 1, starLo - 1) == 0);
    /* us.fAllStar 不因 -RU 变化 */
    CHECK(us.fAllStar == g_snap.allStar);

    /* --- -R（裸）：翻 小行星 oChi..oVesta + oLil..oEP --- */
    restore_snap();
    CHECK(apply1("-R") == 1);
    for (int j = oChi; j <= oVesta; j++) CHECK(ignore1[j] == (byte)!g_snap.i1[j]);
    for (int j = oLil; j <= oEP;   j++) CHECK(ignore1[j] == (byte)!g_snap.i1[j]);
    CHECK(n_diff(ignore1, g_snap.i1, 1, oChi - 1) == 0);
    CHECK(n_diff(ignore1, g_snap.i1, oEP + 1, cObj) == 0);

    /* --- -R 11（两 token，数字索引）: 只翻 oChi --- */
    restore_snap();
    CHECK(apply2("-R", "11") == 1);
    CHECK(ignore1[oChi] == (byte)!g_snap.i1[oChi]);
    CHECK(n_diff(ignore1, g_snap.i1, 1, cObj) == 1);

    /* --- -R Sun（对象名）: 只翻 oSun --- */
    restore_snap();
    CHECK(apply2("-R", "Sun") == 1);
    CHECK(ignore1[oSun] == (byte)!g_snap.i1[oSun]);
    CHECK(n_diff(ignore1, g_snap.i1, 1, cObj) == 1);

    /* --- -R 11 12（多对象） --- */
    restore_snap();
    CHECK(apply3("-R", "11", "12") == 1);
    CHECK(ignore1[oChi]   == (byte)!g_snap.i1[oChi]);
    CHECK(ignore1[oCeres] == (byte)!g_snap.i1[oCeres]);
    CHECK(n_diff(ignore1, g_snap.i1, 1, cObj) == 2);

    /* --- -R 11 12 无匹配续参：只翻 11 --- */
    restore_snap();
    CHECK(apply3("-R", "11", "xyz") == 1);
    CHECK(ignore1[oChi] == (byte)!g_snap.i1[oChi]);
    CHECK(n_diff(ignore1, g_snap.i1, 1, cObj) == 1);

    /* --- -R 0（NParseSz("0")==0 → 视作无对象 → 裸翻转） --- */
    restore_snap();
    CHECK(apply2("-R", "0") == 1);
    for (int j = oChi; j <= oVesta; j++) CHECK(ignore1[j] == (byte)!g_snap.i1[j]);
    for (int j = oLil; j <= oEP;   j++) CHECK(ignore1[j] == (byte)!g_snap.i1[j]);

    /* --- -R xyz（无法解析 → 裸翻转） --- */
    restore_snap();
    CHECK(apply2("-R", "xyz") == 1);
    for (int j = oChi; j <= oVesta; j++) CHECK(ignore1[j] == (byte)!g_snap.i1[j]);

    /* --- -RSun（单 token）：无紧随参数 → 裸翻转（内联文本不解析） --- */
    restore_snap();
    CHECK(apply1("-RSun") == 1);
    for (int j = oChi; j <= oVesta; j++) CHECK(ignore1[j] == (byte)!g_snap.i1[j]);

    /* --- -R11（单 token）：ch1='1' → 原版 -R1 分支（全显） --- */
    restore_snap();
    CHECK(apply1("-R11") == 1);
    for (int j = 1; j <= cObj; j++) CHECK(ignore1[j] == 0);
    CHECK(us.fAllStar == 1);

    /* --- -RT：作用于 ignore2，ignore1 不动 --- */
    restore_snap();
    {
        int i2before = 0;
        for (int j = oChi; j <= oEP; j++) if (ignore2[j]) i2before++;
        CHECK(apply1("-RT") == 1);
        CHECK(n_diff(ignore1, g_snap.i1, 1, cObj) == 0);
        CHECK(n_diff(ignore2, g_snap.i2, 1, cObj) > 0);   /* ignore2 被翻 */
        (void)i2before;
    }

    /* --- -RT0：ignore2 全隐；ignore1 不动 --- */
    restore_snap();
    CHECK(apply1("-RT0") == 1);
    for (int j = 1; j <= cObj; j++) CHECK(ignore2[j] == 1);
    CHECK(n_diff(ignore1, g_snap.i1, 1, cObj) == 0);

    /* --- 越界对象 → 报错（返回 0） --- */
    restore_snap();
    CHECK(apply2("-R", "118") == 0);

    /* --- 对合：两次 -R == 原状态 --- */
    restore_snap();
    CHECK(apply1("-R") == 1);
    CHECK(apply1("-R") == 1);
    CHECK(n_diff(ignore1, g_snap.i1, 1, cObj) == 0);

    /* --- -R 与 -R0/-R1 幂等：-R0 后再 -R0 仍是全隐 --- */
    restore_snap();
    CHECK(apply1("-R0") == 1);
    CHECK(apply1("-R0") == 1);
    for (int j = 1; j <= cObj; j++) CHECK(ignore1[j] == 1);

    restore_snap();
    return 0;
}

/* ---------------------------------------------------------------------------
 * ③ 残留距离 LegacySunDistance()（core/planet.cpp）—— -R 族把
 *    {oSoNode} ∪ [oFor, cuspHi] 显式可见时 @0203 写出的 distance。
 *
 * 原版两阶段算盘的残留：legacy 开普勒首循环只覆盖
 * {Sun,Mer..Plu,uranLo..uranHi}，第二循环对全体做
 * spacex[i] -= spacex[oEar] ⇒ 未覆盖槽位 |spacex| = legacy 地球-日距离。
 *
 * 锚点 = test/golden/<scenario>.R1.golden.txt 的 `/YF For` 第 4 列
 * （8 场景 T 值由各 fixture 的 `# cmd:` 日期/时区/夏令时换算 JD 后
 *  T=(JD_UT-2415020.0)/36525；见 test/verify_cli.py 与 python 复核脚本）。
 * ------------------------------------------------------------------------- */
extern IS is;   /* LegacySunDistance() 读全局 is.T */

static int test_legacy_sun_distance(void)
{
    static const struct { double T; double expect; } CASES[] = {
        { 1.209718229523, 0.983728650 },   /* arctic-2020     12-21 12:00 */
        { 0.585042227546, 1.016725826 },   /* bj-1958-1204     7-04 12:01 */
        { 0.695513670241, 1.016070993 },   /* la-1969-negzone  7-20 20:17 */
        { 0.000013689254, 0.983252808 },   /* lon-1900         1-01 00:00 */
        { 2.005037664461, 1.016659231 },   /* lon-2100         7-04 12:01 */
        { 1.004549395391, 1.015855683 },   /* ny-2000-dst      6-15 12:00 */
        { 0.886009734581, 1.013945077 },   /* shanghai-1988    8-08 08:08 */
        { 0.991607346566, 0.990702515 },   /* syd-1999-dst     3-01 10:00 */
    };
    double t_save = is.T;
    for (size_t k = 0; k < sizeof(CASES) / sizeof(CASES[0]); k++) {
        is.T = CASES[k].T;
        double d = LegacySunDistance();
        if (fabs(d - CASES[k].expect) > 1e-9) {
            fprintf(stderr, "FAIL %s:%d: LegacySunDistance(T=%.12f)=%.9f expect=%.9f\n",
                __FILE__, __LINE__, CASES[k].T, d, CASES[k].expect);
            is.T = t_save;
            return 1;
        }
    }
    /* 基本性质：地球-日距离恒在 [1-e, 1+e]（e≈0.0167）内，且随 T 连续。 */
    for (double T = 0.0; T < 2.0; T += 0.01) {
        is.T = T;
        double d = LegacySunDistance();
        CHECK(d > 0.98 && d < 1.02);
    }
    is.T = t_save;
    return 0;
}

int main(void)
{
    fprintf(stderr, "[1/3] parse_object_name ...\n");
    if (test_parse_object_name() != 0) return 1;
    fprintf(stderr, "[2/3] restrict_forms ...\n");
    if (test_restrict_forms() != 0) return 1;
    fprintf(stderr, "[3/3] legacy_sun_distance ...\n");
    if (test_legacy_sun_distance() != 0) return 1;
    printf("unit_restrict: all checks passed\n");
    return 0;
}
