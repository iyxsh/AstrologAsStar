// astrolog32_unit_influence — P2 行星影响力（原版 -j / -j0，@0614）单测（no gtest）。
//
// 本特性有**真·原版金样**（原版 `-j`/`-j0` 顶层 CLI 可达；生成器
// test/gen_orig_influence_goldens.py —— ★ **它用的是「去 UB 全精度构建」**
// `astrolog32-golden-prec.exe`，原因见 include/core/influence.h 裁剪 e 与
// test/golden/README.md；比对走 verify_cli 的 influence / influence-planets 模式）
// ⇒ 单测只做**独立于金样文件**的结构自洽 + 北京盘锚点，构成第二道防线：
//   A. 引擎层（算盘后，同 CLI 路径）
//      1) `@0614` 头标记；P 行 14 条（默认可见对象集）、S/H 各 12、C 14
//      2) 四族 rank 均为 1..N 的**排列**（全序完整、无重复/无遗漏）
//      3) 合计自洽：PT == ΣP 三列 + 总；ST == ΣS；HT == ΣH；CT == ΣC 各列；
//         C 行 sum == harm + tens
//      4) pct 列 == pow/total*100（Part A）；S/H pct 各自和为 100
//      5) 北京盘锚点（**去 UB 全精度金样** `test/golden/bj-1958-1204.influence.golden.txt`
//         的复核值，取 1 位小数 ⇒ `near1()` 的 0.05 半格容差）
//         ★ Part C 的 **rank 与 CT 合计**锚点必须取自去 UB 金样：旧锚点抄自原始
//           golden，其 rank/合计是在**被越界 UB 污染**的数组上排出来的（值列恰好
//           未受影响，故当时看着"对"）⇒ r1/r/CT 全错（Sun r1 13→12、r 3→4、
//           Jupiter r1 4→8、CT 首项 99.9→265.5 …）。2026-09-24 已按新金样重导出。
//   B. `-j0` 语义（原版 fInfluenceSign 默认 TRUE，-j0 翻成 FALSE）
//      6) signTables=false ⇒ 无 S/H/C 段，且 P/PT 与 signTables=true **逐位相同**
//         （证明 Part B/C 是**纯追加**，不反向污染 Part A）
//   C. 稳定性与守卫
//      7) 同一盘连跑两次输出**逐字节相同**（us.fParallel / cp0 / ignore1 均已还原）
//      8) 关系盘守卫：us.nRel=rcDual ⇒ 出 `# unsupported` 且零数据行（不静默给错数）
//
// ★ 为何没有"纯函数层"用例：`ChartInfluence` 的力量数组完全来自引擎全局态
//   （ppower1 / cp0 / grid / ignore1 / rules / rHouseInf），原版也无纯函数入口
//   ⇒ 本模块无独立于引擎的可测函数（与 -S/-Z/-l 不同，与 -m 亦不同）。
#include <cstdio>
#include <cstring>
#include <cmath>
#include <string>
#include <vector>
#include "../../include/astrolog_lib.h"
#include "../../include/core/planet.h"
#include "../../include/core/influence.h"
#include "../../include/core/synastry.h"    /* rcDual */
#include "../../include/models/settings.h"  /* US */
#include "../../include/models/chart_data.h"
#include "../../include/utils/utils.h"

static int g_fail = 0;
#define CHECK(cond) do { \
    if (!(cond)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); g_fail = 1; } \
} while (0)

extern US us;

/* ── 解析后的 @0614 结构 ─────────────────────────────────────────────────── */
struct ARow { int obj; std::string name; double p1, p2, p3, p; int r1, r2, r3, r; double pct; };
struct SRow { int idx; double p; int r; double pct; };
struct CRow { int obj; std::string name; double harm, tens, sum, conj, aspsum; int r1, r2, r; };

struct Inf {
    bool hasHeader = false;
    bool unsupported = false;
    bool signTables = false;
    std::vector<ARow> a;
    std::vector<SRow> s, h;
    std::vector<CRow> c;
    double at[4];  bool hasAT = false;
    double st = 0; bool hasST = false;
    double ht = 0; bool hasHT = false;
    double ct[5];  bool hasCT = false;
};

static std::string narrow(const std::wstring& w)
{
    std::string r;
    for (wchar_t ch : w) r += (char)(ch < 128 ? ch : '?');
    return r;
}

static Inf parseInf(const std::wstring& w)
{
    Inf r;
    std::string txt = narrow(w);
    bool in = false;
    for (size_t p = 0; p < txt.size(); ) {
        size_t e = txt.find('\n', p);
        if (e == std::string::npos) e = txt.size();
        std::string ln = txt.substr(p, e - p);
        p = e + 1;
        if (ln.rfind("@0614", 0) == 0) { in = true; r.hasHeader = true; continue; }
        if (!in) continue;
        if (ln.rfind("# sign_tables=1", 0) == 0) r.signTables = true;
        if (ln.rfind("# unsupported", 0) == 0) r.unsupported = true;
        if (ln.empty() || ln[0] == '#') continue;
        char nm[32]; ARow a; SRow s; CRow c;
        /* ★ 名字用 `%31[^\t]` 而非 `%31s`：`%s` 遇**空格**即止，而对象名里有
         * `North Node` / `Part Fortun` ⇒ 会把它们整行解析失败（曾因此只得到 12 行）。 */
        if (sscanf(ln.c_str(), "P\t%d\t%31[^\t]\t%lf\t%d\t%lf\t%d\t%lf\t%d\t%lf\t%d\t%lf",
                   &a.obj, nm, &a.p1, &a.r1, &a.p2, &a.r2, &a.p3, &a.r3, &a.p, &a.r,
                   &a.pct) == 11) {
            a.name = nm; r.a.push_back(a);
        } else if (sscanf(ln.c_str(), "PT\t%lf\t%lf\t%lf\t%lf",
                          &r.at[0], &r.at[1], &r.at[2], &r.at[3]) == 4) {
            r.hasAT = true;
        } else if (sscanf(ln.c_str(), "S\t%d\t%lf\t%d\t%lf", &s.idx, &s.p, &s.r, &s.pct) == 4) {
            r.s.push_back(s);
        } else if (sscanf(ln.c_str(), "ST\t%lf", &r.st) == 1) {
            r.hasST = true;
        } else if (sscanf(ln.c_str(), "H\t%d\t%lf\t%d\t%lf", &s.idx, &s.p, &s.r, &s.pct) == 4) {
            r.h.push_back(s);
        } else if (sscanf(ln.c_str(), "HT\t%lf", &r.ht) == 1) {
            r.hasHT = true;
        } else if (sscanf(ln.c_str(), "C\t%d\t%31[^\t]\t%lf\t%lf\t%lf\t%d\t%lf\t%d\t%lf\t%d",
                          &c.obj, nm, &c.harm, &c.tens, &c.sum, &c.r1, &c.conj, &c.r2,
                          &c.aspsum, &c.r) == 10) {
            c.name = nm; r.c.push_back(c);
        } else if (sscanf(ln.c_str(), "CT\t%lf\t%lf\t%lf\t%lf\t%lf",
                          &r.ct[0], &r.ct[1], &r.ct[2], &r.ct[3], &r.ct[4]) == 5) {
            r.hasCT = true;
        }
    }
    return r;
}

/* rank 集合必须是 1..n 的排列 */
static bool isPerm(const std::vector<int>& v, int n)
{
    if ((int)v.size() != n) return false;
    std::vector<int> seen(n + 1, 0);
    for (int x : v) {
        if (x < 1 || x > n || seen[x]) return false;
        seen[x] = 1;
    }
    return true;
}

/* 1 位小数锚点（去 UB 全精度金样取整）⇒ 0.05 半格容差 */
static bool near1(double v, double anchor) { return fabs(v - anchor) <= 0.05 + 1e-6; }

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

int main()
{
    ChartInput c = mkci(1958, 7, 4, "12:01", "0", "-8", "-116:23", "39:54");
    GetChartMachineText(c);

    /* ── 1)+2)+3)+4)+5) 全表（-j 口径）────────────────────────────────── */
    std::wstring full = GetInfluenceMachineText(true);
    Inf f = parseInf(full);
    CHECK(f.hasHeader);
    CHECK(!f.unsupported);
    CHECK(f.signTables);
    CHECK((int)f.a.size() == 14);
    CHECK((int)f.s.size() == 12);
    CHECK((int)f.h.size() == 12);
    CHECK((int)f.c.size() == 14);
    CHECK(f.hasAT && f.hasST && f.hasHT && f.hasCT);

    std::vector<int> ra1, ra2, ra3, ra, rc1, rc2, rc, rs, rh;
    double sp1 = 0, sp2 = 0, sp3 = 0, sp = 0, ss = 0, sh = 0;
    double ct1 = 0, ct2 = 0, ct3 = 0, ct5 = 0, ct4 = 0;
    for (const ARow& x : f.a) {
        ra1.push_back(x.r1); ra2.push_back(x.r2); ra3.push_back(x.r3); ra.push_back(x.r);
        sp1 += x.p1; sp2 += x.p2; sp3 += x.p3; sp += x.p;
        /* 4) pct == pow/total*100（total = PT 第 4 列） */
        CHECK(fabs(x.pct - x.p / f.at[3] * 100.0) < 1e-4);
        CHECK(x.obj >= 0 && x.obj <= cLastMoving);
    }
    for (const SRow& x : f.s) { rs.push_back(x.r); ss += x.p; }
    for (const SRow& x : f.h) { rh.push_back(x.r); sh += x.p; }
    for (const CRow& x : f.c) {
        rc1.push_back(x.r1); rc2.push_back(x.r2); rc.push_back(x.r);
        ct1 += x.harm; ct2 += x.tens; ct3 += x.sum; ct5 += x.conj; ct4 += x.aspsum;
        /* 3) sum == harm + tens（golden power3 = Tension + Harmon）
         * ★ 容差 2e-9 而非 1e-9：三者各以 `%.9f` 发射，各自舍入 ≤0.5e-9
         * ⇒ 打印值之间的恒等式最多偏 1.5e-9（bj 盘实测 1.0000001e-9）。
         * 引擎内的恒等式是精确的；这纯属 9 位小数的发射粒度。 */
        CHECK(fabs(x.sum - (x.harm + x.tens)) <= 2e-9);
    }
    CHECK(isPerm(ra1, 14) && isPerm(ra2, 14) && isPerm(ra3, 14) && isPerm(ra, 14));
    CHECK(isPerm(rs, 12));
    CHECK(isPerm(rh, 12));
    CHECK(isPerm(rc1, 14) && isPerm(rc2, 14) && isPerm(rc, 14));
    CHECK(fabs(sp1 - f.at[0]) < 1e-6 && fabs(sp2 - f.at[1]) < 1e-6);
    CHECK(fabs(sp3 - f.at[2]) < 1e-6 && fabs(sp - f.at[3]) < 1e-6);
    CHECK(fabs(f.at[0] + f.at[1] + f.at[2] - f.at[3]) < 1e-6);
    CHECK(fabs(ss - f.st) < 1e-6 && fabs(sh - f.ht) < 1e-6);
    CHECK(fabs(ct1 - f.ct[0]) < 1e-6 && fabs(ct2 - f.ct[1]) < 1e-6);
    CHECK(fabs(ct3 - f.ct[2]) < 1e-6 && fabs(ct5 - f.ct[3]) < 1e-6);
    CHECK(fabs(ct4 - f.ct[4]) < 1e-6);
    /* S/H pct 各自归一（golden 乘 total/total1 归一化） */
    {
        double ps = 0, ph = 0;
        for (const SRow& x : f.s) ps += x.pct;
        for (const SRow& x : f.h) ph += x.pct;
        CHECK(fabs(ps - 100.0) < 1e-3);
        CHECK(fabs(ph - 100.0) < 1e-3);
    }

    /* 5) 北京盘锚点（golden bj-1958-1204 复核值） */
    {
        const ARow* sun = 0; const ARow* mar = 0; const ARow* moo = 0;
        for (const ARow& x : f.a) {
            if (x.name == "Sun") sun = &x;
            if (x.name == "Mars") mar = &x;
            if (x.name == "Moon") moo = &x;
        }
        CHECK(sun && near1(sun->p1, 49.8) && sun->r1 == 2 && near1(sun->p2, 21.2) &&
              sun->r2 == 4 && near1(sun->p3, 1.4) && sun->r3 == 5 &&
              near1(sun->p, 72.4) && sun->r == 3 && near1(sun->pct, 10.6));
        CHECK(mar && near1(mar->p1, 52.0) && mar->r1 == 1 && mar->r == 1 &&
              near1(mar->p, 83.0) && near1(mar->pct, 12.1));
        CHECK(moo && near1(moo->p1, 45.5) && moo->r1 == 3 && moo->r == 2);
        CHECK(near1(f.at[0], 424.4) && near1(f.at[1], 248.9) &&
              near1(f.at[2], 13.2) && near1(f.at[3], 686.4));
        CHECK(f.s[0].idx == 1 && near1(f.s[0].p, 85.5) && f.s[0].r == 2);
        CHECK(f.s[3].idx == 4 && near1(f.s[3].p, 107.5) && f.s[3].r == 1);
        CHECK(near1(f.st, 686.4));
        CHECK(f.h[0].idx == 1 && near1(f.h[0].p, 123.4) && f.h[0].r == 2);
        CHECK(f.h[9].idx == 10 && near1(f.h[9].p, 126.5) && f.h[9].r == 1);
        CHECK(near1(f.ht, 686.4));
        const CRow* csun = 0; const CRow* cmar = 0; const CRow* cjup = 0;
        for (const CRow& x : f.c) {
            if (x.name == "Sun") csun = &x;
            if (x.name == "Mars") cmar = &x;
            if (x.name == "Jupiter") cjup = &x;
        }
        CHECK(csun && near1(csun->harm, 8.5) && near1(csun->tens, -15.9) &&
              near1(csun->sum, -7.4) && csun->r1 == 12 && near1(csun->conj, 17.9) &&
              csun->r2 == 1 && near1(csun->aspsum, 42.3) && csun->r == 4);
        CHECK(cmar && near1(cmar->aspsum, 61.8) && cmar->r == 1);
        CHECK(cjup && near1(cjup->harm, 25.1) && near1(cjup->tens, -19.8) &&
              near1(cjup->sum, 5.3) && cjup->r1 == 8);
        CHECK(near1(f.ct[0], 265.5) && near1(f.ct[1], -162.5) && near1(f.ct[2], 102.9) &&
              near1(f.ct[3], 68.3) && near1(f.ct[4], 496.3));
    }

    /* ── 6) `-j0` 语义：仅 Part A，且 P/PT 与全表逐位相同 ────────────── */
    std::wstring brief = GetInfluenceMachineText(false);
    Inf b = parseInf(brief);
    CHECK(b.hasHeader);
    CHECK(!b.signTables);
    CHECK((int)b.a.size() == 14);
    CHECK(b.s.empty() && b.h.empty() && b.c.empty());
    CHECK(!b.hasST && !b.hasHT && !b.hasCT);
    CHECK(b.hasAT);
    {
        bool same = true;
        for (size_t k = 0; k < f.a.size(); k++) {
            const ARow& x = f.a[k]; const ARow& y = b.a[k];
            if (x.obj != y.obj || x.name != y.name) { same = false; break; }
            if (x.r1 != y.r1 || x.r2 != y.r2 || x.r3 != y.r3 || x.r != y.r) { same = false; break; }
            if (fabs(x.p1 - y.p1) > 0 || fabs(x.p2 - y.p2) > 0 ||
                fabs(x.p3 - y.p3) > 0 || fabs(x.p - y.p) > 0 ||
                fabs(x.pct - y.pct) > 0) { same = false; break; }
        }
        CHECK(same);
        for (int k = 0; k < 4; k++) CHECK(f.at[k] == b.at[k]);
    }

    /* ── 7) 稳定性：同盘连跑两次输出逐字节相同（全局态已还原）──────────── */
    {
        std::wstring again = GetInfluenceMachineText(true);
        CHECK(again == full);
    }

    /* ── 8) 关系盘守卫：不静默给错数 ──────────────────────────────────── */
    {
        int savedRel = us.nRel;
        us.nRel = rcDual;
        Inf g = parseInf(GetInfluenceMachineText(true));
        us.nRel = savedRel;
        CHECK(g.hasHeader);
        CHECK(g.unsupported);
        CHECK(g.a.empty() && g.s.empty() && g.h.empty() && g.c.empty());
        CHECK(!g.hasAT && !g.hasST && !g.hasHT && !g.hasCT);
    }

    if (g_fail == 0)
        printf("unit_influence: ALL CHECKS PASSED\n");
    else
        printf("unit_influence: FAILURES PRESENT\n");
    return g_fail ? 1 : 0;
}
