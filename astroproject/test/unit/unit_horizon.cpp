// astrolog32_unit_horizon — P2 地平方位/高度表（-Z/-Z0）单测（no gtest）。
//
// 本特性有**真·原版金样**（原版 -Z 顶层 CLI 可达；生成器
// test/gen_orig_horizon_goldens.py，比对走 verify_cli 的 horizon 模式）⇒
// 单测只做**独立于金样**的结构/几何自洽 + 若干**金样锚点**，构成第二道防线：
//   A. 纯函数层（不依赖引擎全局态）
//      1) 输入校验：nullptr / 空 / 非法 → 空 rows
//      2) 结构不变量：|alt|<=90、azi∈[0,360]、|方位差|<=180、太阳/月亮自差恒 0
//      3) 升交点恒在地平线上：|alt| < 0.01（几何定义，非数值巧合）
//      4) HorizonObjName8：定宽 8 字符 + 越界全空格（按实长填充，勿越界读串尾）
//   B. 引擎层（算盘后，同 CLI 路径）
//      5) @0611 头标记 + 两种表头**逐字节**（-Z 与 -Z0）
//      6) 默认可见集 14 行（Sun..Pluto + NoNode + Fortune + Asc + MC）
//      7) ★ 金样锚点（北京盘）：Sun/Moon/MC/Asc 的 alt/azi 逐项对表
//         —— 同时是 **DegMin 编码回归护栏**：若误把 ciMain.lat(=39.54) 当度用，
//            MC alt 会从 73.3167 漂到 73.6833，此断言立刻红。
//      8) JSON 结构：{"horizon":{...,"rows":[…]}}，14 条
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <cmath>
#include <vector>
#include "../../include/astrolog_lib.h"
#include "../../include/core/horizon.h"
#include "../../include/core/planet.h"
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

// 宽字符 → UTF-8（保持与 CLI/金样落盘一致的字节形式：'°' 为 0xC2 0xB0）。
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

// 取机器文本里 "<8字符名>: …" 的行（含行尾）。
static bool rowLine(const std::string& s, const char* name8, std::string& out)
{
    std::string key = std::string(name8) + ":";
    size_t pos = 0;
    while (pos < s.size()) {
        size_t e = s.find('\n', pos);
        if (e == std::string::npos) e = s.size();
        std::string ln = s.substr(pos, e - pos);
        if (ln.compare(0, key.size(), key) == 0) { out = ln; return true; }
        pos = e + 1;
    }
    return false;
}

static int countRows(const std::string& s)
{
    int n = 0;
    size_t pos = 0;
    while (pos < s.size()) {
        size_t e = s.find('\n', pos);
        if (e == std::string::npos) e = s.size();
        std::string ln = s.substr(pos, e - pos);
        if (ln.size() > 10 && ln[8] == ':' && ln[9] == ' ') n++;
        pos = e + 1;
    }
    return n;
}

// 从数据行里抽方位矢量块 "(1.00s 0.24e)" 的 4 个分量。
// 注意：不能用 sscanf("(%lf%c %lf%c)") —— MinGW 的 %lf 会把 "0.24e)" 里的 'e'
// 当作指数符号吞掉（MSVC strtod 偏差），导致第二个方向符被读成 ')'。改为手工
// 按空格切分、剥离末尾方向符后再 atof，彻底规避指数歧义。
static bool parseVecBlock(const std::string& ln, double& vy, char& vyDir,
                          double& vx, char& vxDir)
{
    size_t p = ln.find('(');
    if (p == std::string::npos) return false;
    size_t e = ln.find(')', p);
    if (e == std::string::npos) return false;
    std::string blk = ln.substr(p + 1, e - p - 1);   // "1.00s 0.24e"
    size_t sp = blk.find(' ');
    if (sp == std::string::npos || sp < 2) return false;
    std::string a = blk.substr(0, sp);               // "1.00s"
    std::string b = blk.substr(sp + 1);              // "0.24e"
    if (a.size() < 2 || b.size() < 2) return false;
    vyDir = a[a.size() - 1]; vxDir = b[b.size() - 1];
    vy = atof(a.substr(0, a.size() - 1).c_str());
    vx = atof(b.substr(0, b.size() - 1).c_str());
    return true;
}

// 把升交点/中天的 alt 从 "±DD°MM'" 解析为十进制度（带符号）。
// 输入为 UTF-8：'°' 是 0xC2 0xB0 两字节。
static double parseAltDeg(const std::string& ln)
{
    const char* p = ln.c_str() + 10;   // 跳过 "<8名>: "
    while (*p == ' ') p++;
    int sign = 1;
    if (*p == '-') { sign = -1; p++; } else if (*p == '+') { p++; }
    while (*p == ' ') p++;
    int d = atoi(p);
    const char* q = strstr(p, "\xc2\xb0");   // '°'（UTF-8）
    if (!q) return 0.0;
    q += 2;
    int m = atoi(q);
    return sign * (d + m / 60.0);
}

int main()
{
    /* ── A1. 输入校验 ────────────────────────────────────────────────── */
    {
        double lons[NUMBER_OBJECTS], lats[NUMBER_OBJECTS];
        for (int i = 0; i < NUMBER_OBJECTS; i++) { lons[i] = 0.0; lats[i] = 0.0; }
        int objs[1] = { oSun };
        HorizonParams p = { 0, 0, 0.409, 0.0, 0.0, false, false, false, false, false, oEar };

        CHECK(ComputeHorizon(nullptr, 0, lons, lats, p).rows.empty());
        CHECK(ComputeHorizon(objs, 1, nullptr, lats, p).rows.empty());
        CHECK(ComputeHorizon(objs, 1, lons, nullptr, p).rows.empty());
        CHECK(ComputeHorizon(objs, 0, lons, lats, p).rows.empty());
    }

    /* ── A2. HorizonObjName8：定宽 8 字符 ────────────────────────────── */
    {
        wchar_t nm[9];
        HorizonObjName8(oSun, nm);
        CHECK(nm[0] == L'S' && nm[1] == L'u' && nm[2] == L'n' && nm[3] == L' '
              && nm[7] == L' ');
        HorizonObjName8(oNoNode, nm);                 /* "North Node" → "North No" */
        CHECK(nm[0] == L'N' && nm[3] == L't' && nm[4] == L'h' && nm[7] == L'o');
        HorizonObjName8(oFor, nm);                    /* "Part Fortune" → "Part For" */
        CHECK(nm[0] == L'P' && nm[7] == L'r');
        HorizonObjName8(oAsc, nm);                    /* "Ascendant" → "Ascendan" */
        CHECK(nm[0] == L'A' && nm[7] == L'n');
        HorizonObjName8(oMC, nm);                     /* "Midheaven" → "Midheave" */
        CHECK(nm[0] == L'M' && nm[7] == L'e');
        HorizonObjName8(-1, nm);
        CHECK(nm[0] == L' ' && nm[7] == L' ');
        HorizonObjName8(NUMBER_OBJECTS + 9, nm);
        CHECK(nm[0] == L' ' && nm[7] == L' ');
    }

    /* ── A3. 纯函数结构不变量（注入数组，不依赖引擎）─────────────────── */
    {
        double lons[NUMBER_OBJECTS], lats[NUMBER_OBJECTS];
        for (int i = 0; i < NUMBER_OBJECTS; i++) { lons[i] = 40.0 + i; lats[i] = (i % 7) - 3.0; }
        lons[oMC] = 100.0; lons[oSun] = 12.0; lons[oMoo] = 200.0;
        int objs[4] = { oSun, oMoo, oAsc, oMC };
        HorizonParams p = { 116.0, 39.9, Deg2Rad(23.44), 0.0, 0.0,
                            false, false, false, false, false, oEar };

        HorizonResult a = ComputeHorizon(objs, 4, lons, lats, p);
        CHECK(a.rows.size() == 4);
        CHECK(a.center == oEar && !a.prime);
        for (size_t k = 0; k < a.rows.size(); k++) {
            const HorizonRow& r = a.rows[k];
            CHECK(r.alt > -90.0 - 1e-9 && r.alt < 90.0 + 1e-9);
            CHECK(r.azi > -1e-9 && r.azi < 360.0 + 1e-9);
            CHECK(fabs(r.dSunAzi) < 180.0 + 1e-9);
            CHECK(fabs(r.dMooAzi) < 180.0 + 1e-9);
            CHECK(r.vx > 0.0 && r.vx <= 1.0 + 1e-12);
            CHECK(r.vy > 0.0 && r.vy <= 1.0 + 1e-12);
            CHECK(r.vxDir == L'e' || r.vxDir == L'w');
            CHECK(r.vyDir == L'n' || r.vyDir == L's' || r.vyDir == L'd' || r.vyDir == L'u');
        }
        /* 太阳/月亮行对自己的差恒为 0（azi[1]-azi[1] 与 alt[1]-alt[1]）。 */
        CHECK(fabs(a.rows[0].dSunAzi) < 1e-12 && fabs(a.rows[0].dSunAlt) < 1e-12);
        CHECK(fabs(a.rows[1].dMooAzi) < 1e-12 && fabs(a.rows[1].dMooAlt) < 1e-12);
        /* 确定性：同输入两次调用逐位一致。 */
        HorizonResult b2 = ComputeHorizon(objs, 4, lons, lats, p);
        CHECK(b2.rows.size() == a.rows.size());
        for (size_t k = 0; k < a.rows.size(); k++)
            CHECK(b2.rows[k].alt == a.rows[k].alt && b2.rows[k].azi == a.rows[k].azi);
    }

    /* ── B. 引擎层（算盘后，与 CLI 同路径）──────────────────────────── */
    ChartInput c = mkci(1958, 7, 4, "12:01", "0", "-8", "-116:23", "39:54");
    GetChartMachineText(c);                 /* 触发算盘 → cp0/ciMain/is 就绪 */
    std::string s = toUtf8(GetHorizonMachineText(false));

    /* 5) 头标记 + golden 表头逐字节（含 sHorizonHdr2 + sVector 拼接行） */
    CHECK(s.compare(0, 6, "@0611\n") == 0);
    CHECK(s.find("Body    Altitude Azimuth  Azi. Vector    Sun Vector    Moon Vector\n")
          != std::string::npos);

    /* 6) 默认可见集 14 行（-Z 不判 FThing ⇒ 含 For/Asc/MC） */
    CHECK(countRows(s) == 14);

    /* 7) ★ 金样锚点（北京盘，取自原版 -Z -os；±0.01°）
     *    同时是 DegMin 回归护栏（误用 ciMain.lat=39.54 会让 MC alt →73.68）。 */
    {
        std::string ln;
        CHECK(rowLine(s, "Sun     ", ln));
        CHECK(fabs(parseAltDeg(ln) - 72.6166667) < 0.01);
        CHECK(rowLine(s, "Moon    ", ln));
        CHECK(fabs(parseAltDeg(ln) - (-44.3333333)) < 0.01);
        CHECK(rowLine(s, "Midheave", ln));
        CHECK(fabs(parseAltDeg(ln) - 73.3166667) < 0.01);
        CHECK(rowLine(s, "Ascendan", ln));
        CHECK(fabs(parseAltDeg(ln)) < 0.01);        /* 升交点在地平线上 */
        CHECK(rowLine(s, "NoNode  ", ln) == false); /* 名字是 "North No" 而非短名 */
        CHECK(rowLine(s, "North No", ln));
        /* 方位矢量：Sun (1.00s 0.24e) —— vy/vx 与方向符 */
        double vy = 0, vx = 0;
        char vyd = 0, vxd = 0;
        CHECK(rowLine(s, "Sun     ", ln));
        CHECK(parseVecBlock(ln, vy, vyd, vx, vxd));
        CHECK(fabs(vy - 1.00) < 0.01 && fabs(vx - 0.24) < 0.01);
        CHECK(vyd == 's' && vxd == 'e');
    }

    /* 5b) -Z0 主垂圈表头逐字节 + u/d 方向符族 */
    std::string sp = toUtf8(GetHorizonMachineText(true));
    CHECK(sp.find("Body   Amplitude Prm-Vrt  Azi. Vector    Sun Vector    Moon Vector\n")
          != std::string::npos);
    CHECK(countRows(sp) == 14);
    {
        std::string ln;
        CHECK(rowLine(sp, "Sun     ", ln));
        CHECK(fabs(parseAltDeg(ln) - (-16.8666667)) < 0.01);   /* -16°52' */
        /* 主垂圈用 u/d 而非 s/n —— 逐项核方向符（勿用 find("u")，Sun 自带 'u' 会假阳）。 */
        double vy = 0, vx = 0;
        char vyd = 0, vxd = 0;
        CHECK(parseVecBlock(ln, vy, vyd, vx, vxd));
        CHECK(vyd == 'u' || vyd == 'd');                       /* 北/南 → 上/下 */
        CHECK(vyd != 's' && vyd != 'n');
        CHECK(vxd == 'e' && fabs(vx - 0.07) < 0.01);           /* Sun (1.00u 0.07e) */
        CHECK(fabs(vy - 1.00) < 0.01);
    }

    /* 8) JSON 结构 */
    {
        std::string j = GetHorizonJSON(false);
        CHECK(j.compare(0, 12, "{\"horizon\":{") == 0);
        CHECK(j.find("\"prime\":false") != std::string::npos);
        int n = 0;
        size_t p2 = 0;
        while ((p2 = j.find("\"obj\":", p2)) != std::string::npos) { n++; p2 += 6; }
        CHECK(n == 14);
        CHECK(j.find("\"v_y_dir\":") != std::string::npos);
        CHECK(j.find("\"sun_azi\":") != std::string::npos);
        CHECK(j.find("\"moo_alt\":") != std::string::npos);
        std::string jp = GetHorizonJSON(true);
        CHECK(jp.find("\"prime\":true") != std::string::npos);
    }

    if (g_fail) { fprintf(stderr, "unit_horizon: FAILURES PRESENT\n"); return 1; }
    printf("unit_horizon: ALL CHECKS PASSED\n");
    return 0;
}
