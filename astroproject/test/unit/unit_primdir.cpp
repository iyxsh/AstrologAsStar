// astrolog32_unit_primdir — P4-A13 主限方向 PD-1a+PD-1b（@0617）单测（no gtest）。
//
// 本特性有 golden（原版 --pd 全表过滤派生为「角度方向 + 互行星合相」子集；比对走
// verify_cli 的 primdir 模式）⇒ 单测只做**独立于金样**的结构 / 值域自洽 + 若干**锚点**，
// 构成第二道防线：
//   A. 结构：@0617 头标记 + "PlacidianSemiArc" / "StaticKey:" / "Ptolemy …" 表头
//   B. 值域：MZ∈{'Z'}；方向∈{'D','C'}；significator∈{MC,Asc,Dsc,IC,行星名}；
//      arc∈(0, LIMIT=130)；日期形如 YYYY.MM.DD - HH:MM:SS
//   C. 排序：arc 升序（create 后 qsortByArc）
//   D. 确定性：同输入两次调用逐字节一致
//   E. ★ 锚点：若干 (promissor→significator, arc, date) 逐位锁定。其中
//      Trigon Moon→Asc (14.181) 与 Quinqunx Moon→MC (11.028) 是
//      **Secondary Motion 修正**回归护栏 —— 若 pdsecmotion 被关，二者会退回
//      13.551 / 10.611，此断言立刻红。PD-1b 互行星锚点（AscNode→Jupiter /
//      DescNode→Mars / Mercury→Sun）锁定 calcInterPlanetary 链路。
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <cmath>
#include "../../include/astrolog_lib.h"
#include "../../include/utils/utils.h"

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

/* 宽字符 → UTF-8（与 CLI/金样落盘一致的字节形式）。 */
static std::string toUtf8(const std::wstring& w)
{
    std::string s;
    for (wchar_t wc : w) {
        unsigned int u = (unsigned int)(unsigned short)wc;
        if (u < 0x80u) {
            s += (char)u;
        } else if (u < 0x800u) {
            s += (char)(0xC0u | (u >> 6));
            s += (char)(0x80u | (u & 0x3Fu));
        } else {
            s += (char)(0xE0u | (u >> 12));
            s += (char)(0x80u | ((u >> 6) & 0x3Fu));
            s += (char)(0x80u | (u & 0x3Fu));
        }
    }
    return s;
}

static void rtrim(std::string& s)
{
    while (!s.empty() && (s.back() == ' ' || s.back() == '\r' || s.back() == '\n'))
        s.pop_back();
}

static void ltrim(std::string& s)
{
    size_t i = 0;
    while (i < s.size() && (s[i] == ' ' || s[i] == '\t')) i++;
    s.erase(0, i);
}

static void trim(std::string& s) { ltrim(s); rtrim(s); }

struct Row {
    std::string mz;      /* 'Z' / 'M' */
    std::string prom;    /* promissor 文本（已去尾部空白） */
    std::string dir;     /* 'D' / 'C' */
    std::string sig;     /* significator 文本 */
    double      arc;
    std::string date;
};

/* 解析 @0617 块 → 数据行列表（跳过标记 / 表头）。 */
static std::vector<Row> parsePrimdir(const std::string& s, bool& ok)
{
    std::vector<Row> rows;
    ok = false;
    size_t i = s.find("@0617");
    if (i == std::string::npos) return rows;
    ok = true;
    std::string rest = s.substr(i);
    size_t pos = 0;
    while (pos < rest.size()) {
        size_t e = rest.find('\n', pos);
        if (e == std::string::npos) e = rest.size();
        std::string ln = rest.substr(pos, e - pos);
        pos = e + 1;
        rtrim(ln);
        if (ln.empty() || ln[0] == '@' || ln[0] == '#') continue;
        if (ln.compare(0, 4, "Plac") == 0) continue;   /* PlacidianSemiArc */
        if (ln.compare(0, 9, "StaticKey") == 0) continue;
        if (ln.compare(0, 7, "Ptolemy") == 0) continue;
        size_t ar = ln.find("-->");
        if (ar == std::string::npos || ar < 2) continue;
        Row r;
        r.mz = ln.substr(0, 1);
        std::string left = ln.substr(0, ar);      /* "Z <40 prom>  D " */
        rtrim(left);
        r.dir = left.substr(left.size() - 1, 1);  /* 方向字符 D/C */
        left.erase(left.size() - 1);
        rtrim(left);
        r.prom = left.size() > 2 ? left.substr(2) : std::string();
        trim(r.prom);   /* promissor 为 40 宽右对齐（含内嵌相位名内边距）→ 双端去空 */
        std::string right = ln.substr(ar + 3);    /* "   <30 sig> <arc> \t<date>" */
        size_t s = right.find_first_not_of(' ');
        right = (s == std::string::npos) ? std::string() : right.substr(s);
        size_t sp = right.find_first_of(" \t");
        r.sig = (sp == std::string::npos) ? right : right.substr(0, sp);
        size_t a2 = right.find_first_not_of(' ', sp == std::string::npos ? right.size() : sp);
        r.arc = (a2 == std::string::npos) ? 0.0 : atof(right.c_str() + a2);
        size_t tab = right.find('\t');
        r.date = (tab == std::string::npos) ? std::string() : right.substr(tab + 1);
        rtrim(r.date);
        rows.push_back(r);
    }
    return rows;
}

int main()
{
    /* 北京 1958-07-04 12:01 CST(+8)（与金样主样本同盘）。 */
    ChartInput c = mkci(1958, 7, 4, "12:01", "0", "-8", "-116:23", "39:54");
    GetChartMachineText(c);                 /* 触发算盘 → cp0/ciMain/is 就绪 */

    std::wstring w1 = GetPrimDirMachineText();
    std::string s = toUtf8(w1);

    /* A. 结构：头标记 + 表头。 */
    CHECK(s.compare(0, 6, "@0617\n") == 0);
    CHECK(s.find("PlacidianSemiArc") != std::string::npos);
    CHECK(s.find("StaticKey:") != std::string::npos);
    CHECK(s.find("Ptolemy 1deg 00min 00sec") != std::string::npos);

    bool ok = false;
    std::vector<Row> rows = parsePrimdir(s, ok);
    CHECK(ok);
    CHECK(rows.size() == 68);              /* PD-1a(26) + PD-1b 合相(3)
                                            * + PD-1c 相位方向(39) = 68
                                            * （PD-1c d2cd713 收尾遗漏补正，2026-10-02；
                                            *   实测 @0617 数据行 68，另 3 行为表头） */

    /* B. 值域 */
    {
        static const char* kSigs[] = {
            "MC", "Asc", "Dsc", "IC",
            "Sun", "Moon", "Mercury", "Venus", "Mars", "Jupiter", "Saturn",
            "Uranus", "Neptune", "Pluto", "AscNode", "DescNode"
        };
        for (const Row& r : rows) {
            CHECK(r.mz == "Z");                /* zodiacal（mundane=false 打印 'Z'） */
            CHECK(r.dir == "D" || r.dir == "C");
            bool sigok = false;
            for (const char* sg : kSigs)
                if (r.sig == sg) { sigok = true; break; }
            CHECK(sigok);
            CHECK(r.arc > 0.0 && r.arc < 130.0);
            CHECK(!r.prom.empty());
            /* 日期形如 YYYY.MM.DD - HH:MM:SS（冒号在 15/18 位） */
            CHECK(r.date.size() == 21 && r.date[4] == '.' && r.date[10] == ' ');
            CHECK(r.date.size() == 21 && r.date[15] == ':' && r.date[18] == ':');
        }
    }

    /* C. 排序：arc 升序 */
    for (size_t k = 1; k < rows.size(); k++)
        CHECK(rows[k].arc >= rows[k - 1].arc - 1e-9);

    /* D. 确定性：两次调用逐字节一致。 */
    {
        std::string s2 = toUtf8(GetPrimDirMachineText());
        CHECK(s2 == s);
    }

    /* E. ★ 锚点：(promissor, sig, arc, date) 逐位。 */
    {
        struct Anchor { const char* prom; const char* sig; double arc; const char* date; };
        const Anchor anchors[] = {
            { "Semisextil Venus",   "MC",  0.951,  "1959.06.16 - 12:21:10" },
            { "Conjunctio Sun",     "MC",  4.404,  "1962.11.28 - 12:22:15" },
            { "Trigon Moon",        "Asc", 14.181, "1972.09.07 - 13:08:54" }, /* SecMotion 护栏 */
            { "Quinqunx Moon",      "MC",  11.028, "1969.07.14 - 04:18:01" }, /* SecMotion 护栏 */
            { "(Aquarius) Mercury", "IC",  23.885, "1982.05.22 - 22:17:43" },
            /* PD-1b 互行星合相锚点（golden calcInterPlanetary 链路） */
            { "Conjunctio AscNode", "Jupiter",  6.638,  "1965.02.21 - 14:46:13" },
            { "Conjunctio DescNode", "Mars",   10.731,  "1969.03.27 - 13:40:45" },
            { "Conjunctio Mercury", "Sun",     18.041,  "1976.07.18 - 10:02:42" },
        };
        for (const Anchor& a : anchors) {
            const Row* hit = nullptr;
            for (const Row& r : rows)
                if (r.prom == a.prom && r.sig == a.sig) { hit = &r; break; }
            CHECK(hit != nullptr);
            if (hit) {
                CHECK(fabs(hit->arc - a.arc) < 5e-4);
                CHECK(hit->date == a.date);
            }
        }
    }

    if (g_fail) { fprintf(stderr, "unit_primdir: FAILURES PRESENT\n"); return 1; }
    printf("unit_primdir: ALL CHECKS PASSED (%d rows)\n", (int)rows.size());
    return 0;
}
