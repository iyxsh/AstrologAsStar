// astrolog32_unit_astrograph — P2 星体关系图表（-L，@0615）单测（no gtest）。
//
// 本特性有**真·原版金样**（原版 -L / -L<n> 顶层 CLI 可达；生成器
// test/gen_orig_astrograph_goldens.py，比对走 verify_cli 的 astrograph 模式）
// ⇒ 单测只做**独立于金样**的结构/几何自洽 + 若干**金样锚点**，构成第二道防线：
//   A. 纯函数层（不依赖引擎全局态）
//      1) 输入校验：nullptr / 空 / step<=0 → cols 与 lats 皆空
//      2) AstrographObjName3：3 字符名满宽、2 字符名第 3 位是 NUL（原版怪癖）、
//         越界 → 空串
//      3) 结构不变量：lats 数 = 160/step + 1；首/末纬度 = +80 / −80；
//         ic ≡ mc + 180 (mod 360)；mc/ic ∈ (−180,180]；|zenith| <= 90
//      4) 确定性：同输入两次调用逐位一致
//      5) FValidAstrograph 的合法步长族（5 / 20 / 40）行数按公式变化
//   B. 引擎层（算盘后，同 CLI 路径）
//      6) @0615 头标记 + 表头行**逐字节**（含第 27 列短名 "10" 的 NUL 截断怪癖）
//      7) 表体行数：表头+短横+3 线位+1 空行+2×(160/step+1) = 72（step=5）
//      8) ★ 金样锚点（北京盘）：MC/Nadir/Zenith 首列 + Asc@80n/@0n/@80s 若干列
//         —— 同时是 **DegMin 编码回归护栏**：若误把 ciMain.lon(=−116:23) 当度用，
//            全部线位会整体漂移数十度，此断言立刻红。
//      9) JSON 结构：{"astrograph":{...,"cols":[{"obj","name","mc","ic","zenith"}]},
//         "lats":[{"lat","asc":[…],"dsc":[…]}]}}；ncols=27、nrows=33（step=5）
//
// ★ 度数断言一律容差 ±1：`%3.0f` 舍入到整度，跨 libm 末位差异可让 .5 边界翻转；
//   方向符仅在整数度距 0 足够远时断言（近 0 时符号不稳定）。
// ★ `-L0`（纬度交叉表）**已移植**（2026-09-24 重侦察定论：其「幻名」由原版打印解码
//   `abs(obj2-(obj2<50?0:100))` 的 50 阈值怪癖产生，确定性、可照抄；详见
//   include/core/astrograph.h）。C 段覆盖交叉结构/降序/确定性 + 引擎层交叉段。
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <cmath>
#include <vector>
#include "../../include/astrolog_lib.h"
#include "../../include/core/astrograph.h"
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

/* 取一行（行首匹配 key）。 */
static bool rowLine(const std::string& s, const char* key, std::string& out)
{
    std::string k(key);
    size_t pos = 0;
    while (pos < s.size()) {
        size_t e = s.find('\n', pos);
        if (e == std::string::npos) e = s.size();
        std::string ln = s.substr(pos, e - pos);
        if (ln.compare(0, k.size(), k) == 0) { out = ln; return true; }
        pos = e + 1;
    }
    return false;
}

/* @0615 块的表体行数（跳过 `@0615` 与 `#` 元数据行；保留三线位后的空行）。 */
static int agBodyRows(const std::string& s)
{
    size_t i = s.find("@0615");
    if (i == std::string::npos) return -1;
    std::string rest = s.substr(i);
    std::vector<std::string> lines;
    size_t pos = 0;
    for (;;) {
        size_t e = rest.find('\n', pos);
        if (e == std::string::npos) {
            if (pos < rest.size()) lines.push_back(rest.substr(pos));
            break;
        }
        lines.push_back(rest.substr(pos, e - pos));
        pos = e + 1;
    }
    int n = 0;
    for (size_t k = 1; k < lines.size(); k++) {      /* k=0 是 "@0615" */
        if (lines[k].size() && lines[k][0] == '#') continue;
        n++;
    }
    return n;
}

/* 取数据行的第 idx 列 token（"121e" / "---"）。前缀恒 8 字符 + 1 空格，
 * 每列恒 5 字符（"%3.0f%c " 或 " --- "）。 */
static std::string agCol(const std::string& ln, int idx)
{
    size_t p = 9 + (size_t)idx * 5;
    if (p >= ln.size()) return "";
    std::string t = ln.substr(p, 5);
    while (!t.empty() && t[t.size() - 1] == ' ') t.erase(t.size() - 1);
    while (!t.empty() && t[0] == ' ') t.erase(0, 1);
    return t;
}

/* token → (deg, dir)；`---` 时 dir=0。 */
static bool agTok(const std::string& t, int& deg, char& dir)
{
    if (t == "---") { deg = 0; dir = 0; return true; }
    if (t.size() < 2) return false;
    dir = t[t.size() - 1];
    deg = atoi(t.substr(0, t.size() - 1).c_str());
    return dir == 'e' || dir == 'w' || dir == 'n' || dir == 's';
}

/* 断言第 idx 列 == 期望（度数 ±1；期望 deg>=2 时才断言方向符）。 */
static void chkCol(const std::string& ln, int idx, int wantDeg, char wantDir)
{
    std::string t = agCol(ln, idx);
    int deg = 0; char dir = 0;
    CHECK(agTok(t, deg, dir));
    CHECK(abs(deg - wantDeg) <= 1);
    if (wantDir && wantDeg >= 2)
        CHECK(dir == wantDir);
}

int main()
{
    /* ── A1. 输入校验 ────────────────────────────────────────────────── */
    {
        double lons[NUMBER_OBJECTS], lats[NUMBER_OBJECTS];
        for (int i = 0; i < NUMBER_OBJECTS; i++) { lons[i] = 0.0; lats[i] = 0.0; }
        int objs[1] = { oSun };
        AstrographParams p = { 5, Deg2Rad(23.44), 0.0, 0.0, 100.0, 116.38 };

        CHECK(ComputeAstrograph(nullptr, 0, lons, lats, p).cols.empty());
        CHECK(ComputeAstrograph(objs, 1, nullptr, lats, p).cols.empty());
        CHECK(ComputeAstrograph(objs, 1, lons, nullptr, p).cols.empty());
        CHECK(ComputeAstrograph(objs, 0, lons, lats, p).cols.empty());
        AstrographParams p0 = p; p0.step = 0;
        CHECK(ComputeAstrograph(objs, 1, lons, lats, p0).cols.empty());
        CHECK(ComputeAstrograph(objs, 1, lons, lats, p0).lats.empty());
        AstrographParams pn = p; pn.step = -7;
        CHECK(ComputeAstrograph(objs, 1, lons, lats, pn).cols.empty());
    }

    /* ── A2. AstrographObjName3：3 字符满宽 / 2 字符 NUL 截断 / 越界空 ── */
    {
        wchar_t nm[4];
        AstrographObjName3(oSun, nm);                 /* "Sun" → 恰 3 字符 */
        CHECK(nm[0] == L'S' && nm[1] == L'u' && nm[2] == L'n' && nm[3] == 0);
        AstrographObjName3(117, nm);                  /* 短名 "10" → 第 3 位 NUL */
        CHECK(nm[0] == L'1' && nm[1] == L'0' && nm[2] == 0);
        AstrographObjName3(oMC, nm);                  /* "MC" 族短名亦 <= 2 字符 */
        CHECK(nm[0] != 0);
        AstrographObjName3(-1, nm);
        CHECK(nm[0] == 0);
        AstrographObjName3(NUMBER_OBJECTS + 9, nm);
        CHECK(nm[0] == 0);
    }

    /* ── A3. 纯函数结构不变量（注入数组，不依赖引擎）─────────────────── */
    {
        double lons[NUMBER_OBJECTS], lats[NUMBER_OBJECTS];
        for (int i = 0; i < NUMBER_OBJECTS; i++) {
            lons[i] = 40.0 + i * 7.0;
            lats[i] = (i % 9) - 4.0;
        }
        lons[oMC] = 100.0;
        int objs[3] = { oSun, oMoo, oAsc };
        AstrographParams p = { 5, Deg2Rad(23.44), 0.0, 0.0, 100.0, 116.38 };

        AstrographResult a = ComputeAstrograph(objs, 3, lons, lats, p);
        CHECK(a.cols.size() == 3);
        CHECK(a.lats.size() == 33);                   /* (80-(-80))/5 + 1 */
        CHECK(a.lats.front().lat == 80);
        CHECK(a.lats.back().lat == -80);
        for (size_t j = 0; j < a.lats.size(); j++) {
            CHECK(a.lats[j].lat == 80 - 5 * (int)j);
            CHECK(a.lats[j].asc.size() == 3);
            CHECK(a.lats[j].dsc.size() == 3);
            for (size_t k = 0; k < 3; k++) {
                double v = a.lats[j].asc[k];
                if (v != rLarge)
                    CHECK(v > -180.0 - 1e-9 && v <= 180.0 + 1e-9);
                v = a.lats[j].dsc[k];
                if (v != rLarge)
                    CHECK(v > -180.0 - 1e-9 && v <= 180.0 + 1e-9);
            }
        }
        for (size_t k = 0; k < a.cols.size(); k++) {
            CHECK(a.cols[k].obj == objs[k]);
            CHECK(a.cols[k].mc > -180.0 - 1e-9 && a.cols[k].mc <= 180.0 + 1e-9);
            CHECK(a.cols[k].ic > -180.0 - 1e-9 && a.cols[k].ic <= 180.0 + 1e-9);
            double d = a.cols[k].ic - a.cols[k].mc;
            if (d < 0.0) d += 360.0;
            CHECK(fabs(d - 180.0) < 1e-9);            /* IC ≡ MC + 180 */
            CHECK(fabs(a.cols[k].zenith) <= 90.0 + 1e-9);
        }

        /* 确定性：同输入两次逐位一致。 */
        AstrographResult b2 = ComputeAstrograph(objs, 3, lons, lats, p);
        CHECK(b2.cols.size() == a.cols.size() && b2.lats.size() == a.lats.size());
        for (size_t k = 0; k < a.cols.size(); k++)
            CHECK(b2.cols[k].mc == a.cols[k].mc
                  && b2.cols[k].ic == a.cols[k].ic
                  && b2.cols[k].zenith == a.cols[k].zenith);
        for (size_t j = 0; j < a.lats.size(); j++)
            CHECK(b2.lats[j].asc == a.lats[j].asc
                  && b2.lats[j].dsc == a.lats[j].dsc);

        /* 合法步长族（FValidAstrograph）→ 行数按公式 160/step + 1。 */
        AstrographParams p20 = p; p20.step = 20;
        CHECK(ComputeAstrograph(objs, 3, lons, lats, p20).lats.size() == 9);
        AstrographParams p40 = p; p40.step = 40;
        CHECK(ComputeAstrograph(objs, 3, lons, lats, p40).lats.size() == 5);
        AstrographParams p10 = p; p10.step = 10;
        CHECK(ComputeAstrograph(objs, 3, lons, lats, p10).lats.size() == 17);
        AstrographParams p160 = p; p160.step = 160;
        CHECK(ComputeAstrograph(objs, 3, lons, lats, p160).lats.size() == 2);
    }

    /* ── B. 引擎层（算盘后，与 CLI 同路径）──────────────────────────── */
    ChartInput c = mkci(1958, 7, 4, "12:01", "0", "-8", "-116:23", "39:54");
    GetChartMachineText(c);                 /* 触发算盘 → cp0/ciMain/is 就绪 */
    std::string s = toUtf8(GetAstrographMachineText(5));

    /* C) 纬度交叉表（-L0）—— 纯函数结构/降序/确定性 + 引擎层交叉段。 */
    {
        double lons[NUMBER_OBJECTS], lats[NUMBER_OBJECTS];
        for (int i = 0; i < NUMBER_OBJECTS; i++) {
            lons[i] = 40.0 + i * 7.0;
            lats[i] = (i % 9) - 4.0;
        }
        lons[oMC] = 100.0;
        int objs[3] = { oSun, oMoo, oAsc };
        AstrographParams p = { 5, Deg2Rad(23.44), 0.0, 0.0, 100.0, 116.38 };

        AstrographParams off = p; off.latitudeCross = false;
        CHECK(ComputeAstrograph(objs, 3, lons, lats, off).crosses.empty());

        AstrographParams on = p; on.latitudeCross = true;
        AstrographResult a = ComputeAstrograph(objs, 3, lons, lats, on);
        for (size_t i = 0; i < a.crosses.size(); i++) {
            const AstrographCross& x = a.crosses[i];
            if (i)
                CHECK(a.crosses[i - 1].lat >= x.lat);      /* 降序（原版插入排序） */
            CHECK(x.obj1 >= -cObj && x.obj1 <= cObj && x.obj1 != 0);
            CHECK(x.obj2 >= -cObj && x.obj2 <= 100 + cObj && x.obj2 != 0);
            CHECK(x.lat >= -90.0 - 1e-9 && x.lat <= 90.0 + 1e-9);
            CHECK(x.lon > -180.0 - 1e-9 && x.lon <= 180.0 + 1e-9);
        }
        AstrographResult b2 = ComputeAstrograph(objs, 3, lons, lats, on);
        CHECK(b2.crosses.size() == a.crosses.size());
        for (size_t i = 0; i < a.crosses.size() && i < b2.crosses.size(); i++)
            CHECK(b2.crosses[i].obj1 == a.crosses[i].obj1
                  && b2.crosses[i].obj2 == a.crosses[i].obj2
                  && b2.crosses[i].lon == a.crosses[i].lon
                  && b2.crosses[i].lat == a.crosses[i].lat);

        /* 引擎层：@0615(step,true) 含交叉行；JSON 含 ncross/cross；默认 false 不含。 */
        std::string sx = toUtf8(GetAstrographMachineText(5, true));
        CHECK(sx.find(" crosses ") != std::string::npos);
        CHECK(sx.find("# step=5 cols=27 lat_rows=33 crosses=") != std::string::npos);
        CHECK(s.find(" crosses ") == std::string::npos);        /* s 为默认 false */
        std::string jx = GetAstrographJSON(5, true);
        CHECK(jx.find("\"ncross\":") != std::string::npos);
        CHECK(jx.find("\"cross\":[") != std::string::npos);
        CHECK(jx.find("\"obj1\":") != std::string::npos);
    }

    /* 6) 头标记 + 表头行逐字节（含第 27 列 "10" 的 NUL 截断 ⇒ 该列仅 4 字符） */
    CHECK(s.compare(0, 6, "@0615\n") == 0);
    CHECK(s.find("Object :  Sun  Moo  Mer  Ven  Mar  Jup  Sat  Ura  Nep  Plu  NoN"
                 "  Zet  Alc  Ald  Aln  Alh  Alp  Spi  Ant  Sar  Kau  Alg  Mir"
                 "  Acu  Zub  Mar  10\n") != std::string::npos);
    CHECK(s.find("-------:"
                 "  ###  ###  ###  ###  ###  ###  ###  ###  ###"
                 "  ###  ###  ###  ###  ###  ###  ###  ###  ###"
                 "  ###  ###  ###  ###  ###  ###  ###  ###  ###\n")
          != std::string::npos);

    /* 7) 表体行数 = 1(表头)+1(短横)+3(线位)+1(空行)+2×33 = 72 */
    CHECK(agBodyRows(s) == 72);
    {
        std::string s20 = toUtf8(GetAstrographMachineText(20));
        CHECK(agBodyRows(s20) == 24);          /* 1+1+3+1+2×9 */
        std::string s40 = toUtf8(GetAstrographMachineText(40));
        CHECK(agBodyRows(s40) == 16);          /* 1+1+3+1+2×5 */
    }

    /* 8) ★ 金样锚点（北京盘，取自原版 -L -os；±1°）
     *    同时是 DegMin 回归护栏（误用 ciMain.lon=−116.23 会让线位整体漂移）。 */
    {
        std::string ln;
        CHECK(rowLine(s, "Midheav:", ln));
        chkCol(ln, 0, 121, 'e');               /* Sun */
        chkCol(ln, 1, 23, 'w');                /* Moo */
        chkCol(ln, 2, 139, 'e');               /* Mer */
        chkCol(ln, 5, 141, 'w');               /* Jup */
        chkCol(ln, 10, 136, 'w');              /* NoN */

        CHECK(rowLine(s, "Nadir  :", ln));
        chkCol(ln, 0, 59, 'w');
        chkCol(ln, 1, 157, 'e');
        chkCol(ln, 2, 41, 'w');

        CHECK(rowLine(s, "Zenith :", ln));
        chkCol(ln, 0, 23, 'n');                /* Sun 赤纬 +23 */
        chkCol(ln, 1, 11, 's');
        chkCol(ln, 2, 22, 'n');

        CHECK(rowLine(s, "Asc@80n:", ln));
        CHECK(agCol(ln, 0) == "---");          /* Sun 在 80°N 无升交点 */
        chkCol(ln, 4, 85, 'w');                /* Mar */
        chkCol(ln, 5, 177, 'e');               /* Jup */
        CHECK(rowLine(s, "Dsc@80n:", ln));
        CHECK(agCol(ln, 0) == "---");
        chkCol(ln, 4, 157, 'e');

        CHECK(rowLine(s, "Asc@ 0n:", ln));     /* 纬度 0 归 'n'（原版 %2d 补空格） */
        chkCol(ln, 0, 31, 'e');
        chkCol(ln, 1, 113, 'w');
        CHECK(rowLine(s, "Asc@40s:", ln));     /* 南半球：线位整体翻转符号族 */
        chkCol(ln, 1, 123, 'w');
        CHECK(rowLine(s, "Asc@80s:", ln));
        CHECK(agCol(ln, 0) == "---");
    }

    /* 9) JSON 结构 */
    {
        std::string j = GetAstrographJSON(5);
        CHECK(j.compare(0, 15, "{\"astrograph\":{") == 0);
        CHECK(j.find("\"step\":5") != std::string::npos);
        CHECK(j.find("\"ncols\":27") != std::string::npos);
        CHECK(j.find("\"nrows\":33") != std::string::npos);
        CHECK(j.find("\"name\":\"Sun\"") != std::string::npos);
        CHECK(j.find("\"name\":\"10\"") != std::string::npos);   /* NUL 截断列 */
        CHECK(j.find("\"mc\":") != std::string::npos);
        CHECK(j.find("\"zenith\":") != std::string::npos);
        CHECK(j.find("\"lats\":[") != std::string::npos);
        CHECK(j.find("\"dsc\":[") != std::string::npos);
        CHECK(j.find("null") != std::string::npos);              /* 80°N 的 "---" */
        int n = 0;
        size_t p2 = 0;
        while ((p2 = j.find("\"obj\":", p2)) != std::string::npos) { n++; p2 += 6; }
        CHECK(n == 27);
    }

    if (g_fail) { fprintf(stderr, "unit_astrograph: FAILURES PRESENT\n"); return 1; }
    printf("unit_astrograph: ALL CHECKS PASSED\n");
    return 0;
}
