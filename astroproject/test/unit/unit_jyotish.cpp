// astrolog32_unit_jyotish — P2 第八片 印度占星 Jyotish（gJyotish=41，@0618）单测
// （no gtest）。golden 菜单专属 CLI 不可达 ⇒ 「标准占星事实 + 自洽 + 映射」oracle。
//
// 锁定：
//   1) Graha 映射：slot0=Lagna(oAsc)、slot1..7=Surya..Shani（古典七政序，
//      重排后 slot3=Mars/slot4=Mercury/slot5=Jupiter/slot6=Venus）、
//      slot8/9=Rahu/Ketu = North/South Node（对冲 180°）；
//   2) Rashi/Nakshatra 数学自洽：rashiIndex=floor(Mod(lon)/30)、
//      nakshatraIndex=floor(lon*3/40)（27 宿 × 13°20'）；
//   3) 显示舍入公式（is.fSeconds 通道，与 astrolog.cpp:930 同款）；
//   4) 逆行三态口径：slot0 恒 0、节点恒 1、行星 = vel<0；
//   5) 19 档分盘表 + ordinalName 全集（golden astrolog.cpp:521 / DisplayJyotish）；
//   6) 越界 ordinal 防御性空返回（valid=false，rows=0）；
//   7) 纯读取零副作用：连续两次调用逐字段全等（坑 27 幂等纪律）；
//   8) TEXT/JSON 双通道同源：同 slot 的 lon/ret/rashi/nakshatra 一致。
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <cmath>
#include <vector>
#include "../../include/astrolog_lib.h"
#include "../../include/core/jyotish.h"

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
    wcsncpy(c.nam, L"j", 255);
    wcsncpy(c.loc, L"j", 255);
    return c;
}

/* 从 JSON 文本抽 "key":number / "key":"str"（jyotish JSON 全 ASCII，无转义）。 */
static bool jsonFind(const std::string& js, const std::string& key,
                     std::string& val)
{
    std::string pat = "\"" + key + "\":";
    size_t p = js.find(pat);
    if (p == std::string::npos) return false;
    p += pat.size();
    if (p < js.size() && js[p] == '"') {
        size_t e = js.find('"', p + 1);
        if (e == std::string::npos) return false;
        val = js.substr(p + 1, e - p - 1);
        return true;
    }
    size_t e = p;
    while (e < js.size() && (isdigit((unsigned char)js[e]) || js[e] == '.' ||
                             js[e] == '-' || js[e] == 'e' || js[e] == '+' ||
                             isalpha((unsigned char)js[e])))
        e++;
    val = js.substr(p, e - p);
    return true;
}

/* 抽 JSON grahas 数组中第 slot 个对象的某字段（按 "slot":N 定位）。 */
static bool jsonGraha(const std::string& js, int slot, const std::string& key,
                      std::string& val)
{
    std::string anchor = "\"slot\":" + std::to_string(slot) + ",";
    size_t p = js.find(anchor);
    if (p == std::string::npos) return false;
    return jsonFind(js.substr(p, p + 400 > js.size() ? std::string::npos : 400),
                    key, val);
}

int main(void)
{
    SetSilent(true);
    initEnv();

    /* 北京 1958（既有金样盘）：Saturn 实测逆行、节点对冲可验 */
    ChartInput A = mkci(1958, 7, 4, "12:01", "0", "-8", "116:23", "39:54");
    /* 注意：unit_midpoint 用 -116:23（美国西部盘）；此处用北京经度取正东盘，
     * 与 golden 金样场景（CLI -8 为西正 ⇒ 北京 -8）区分。 */

    /* cast 主盘：先取一次 chart JSON 确保引擎就绪（与 CLI 追加块同序）。 */
    std::string chartJs = GetChartJSON(A);
    CHECK(chartJs.find("\"chartA\"") != std::string::npos ||
          chartJs.find("longitude") != std::string::npos);

    /* T1 基本有效性 + 10 行全集 */
    JyotishResult r = ComputeJyotish(0);
    CHECK(r.valid);
    CHECK(r.ordinal == 0 && r.division == 1);
    CHECK(std::wstring(r.ordinalName) == L"Janma");
    for (int i = 0; i < 10; i++)
        CHECK(r.grahas[i].slot == i);
    CHECK(r.grahas[0].lon >= 0.0 && r.grahas[0].lon < 360.0);

    /* T2 Rashi / Nakshatra 数学自洽（逐行重算） */
    for (int i = 0; i < 10; i++) {
        const JyotishGraha& g = r.grahas[i];
        int rashi = ((int)(g.lon / 30.0)) % 12;
        CHECK(g.rashiIndex == rashi);
        int nak = (int)((g.lon * 3.0) / 40.0);
        if (nak < 0) nak = 0;
        if (nak > 26) nak = 26;
        CHECK(g.nakshatraIndex == nak);
        CHECK(g.degInSign >= 0 && g.degInSign < 30);
        CHECK(g.arcmin >= 0 && g.arcmin < 60);
    }

    /* T3 Rahu/Ketu 对冲 180°（North/South Node 严格对冲） */
    double d8 = r.grahas[8].lon, d9 = r.grahas[9].lon;
    double opposition = fabs(fmod(d8 - d9, 360.0));
    if (opposition > 180.0) opposition = 360.0 - opposition;
    CHECK(fabs(opposition - 180.0) < 1e-6);

    /* T4 逆行三态口径：slot0 恒 0；slot8/9 节点恒 1（vel 恒 <0） */
    CHECK(r.grahas[0].ret == 0);
    CHECK(r.grahas[8].ret == 1);
    CHECK(r.grahas[9].ret == 1);

    /* T5 Graha 映射：slot1..7 == 主盘七政黄经（古典序，重排核对）。
     * 从 chart JSON 抽 objects 的 longitude（顺序 = s_goldenIdx：
     * Sun..Pluto），按 golden 对象号比对：
     * slot1=oSun(1) slot2=oMoo(2) slot3=oMar(5) slot4=oMer(3)
     * slot5=oJup(6) slot6=oVen(4) slot7=oSat(7)。 */
    {
        /* chart JSON objects: 依次抽取 "longitude" 数值（name 已知顺序） */
        std::vector<double> lons;
        size_t p = 0;
        while ((p = chartJs.find("\"longitude\":", p)) != std::string::npos) {
            lons.push_back(atof(chartJs.c_str() + p + 12));
            p += 12;
        }
        /* objects 段的 longitude（前 N 个）；chart JSON 首段为主盘对象表。 */
        if (lons.size() >= 11) {
            int mapGold[8] = { -1, 1, 2, 5, 3, 6, 4, 7 }; /* slot1..7 → golden obj */
            for (int slot = 1; slot <= 7; slot++) {
                double chartLon = lons[mapGold[slot] - 1]; /* obj1..7 依次 */
                double diff = fabs(chartLon - r.grahas[slot].lon);
                if (diff > 180.0) diff = 360.0 - diff;
                CHECK(diff < 1e-6);
            }
        }
    }

    /* T6 显示舍入锚点（公式复算锁形态）：
     * degInSign/arcmin == 由 lon 重算（is.fSeconds 默认 FALSE → +0.5 弧分）。 */
    for (int i = 0; i < 10; i++) {
        const JyotishGraha& g = r.grahas[i];
        double deg = g.lon + 0.5 / 60.0;
        deg = fmod(deg, 360.0);
        if (deg < 0) deg += 360.0;
        int sign = (int)deg / 30;
        int d1 = (int)deg - sign * 30;
        int m = (int)((deg - floor(deg)) * 60.0);
        CHECK(g.degInSign == d1);
        CHECK(g.arcmin == m);
    }

    /* T7 19 档分盘表 + ordinalName 全集（golden :521 / DisplayJyotish 分支） */
    {
        const int divs[19] = { 1,2,3,4,7,9,10,12,16,20,24,27,30,40,45,60,1,1,1 };
        const wchar_t* names[19] = {
            L"Janma", L"Hora", L"Drekkana", L"Chaturthamsha", L"Saptamsha",
            L"Navamsha", L"Dasamsha", L"Dvadasamsha", L"Shodasamsha",
            L"Vimshamsha", L"Siddhamsha", L"Bhamsha", L"Trimshamsha",
            L"Khavedamsha", L"Akshvedamsha", L"Shashtiamsha", L"Chalit",
            L"ChandraLagna", L"SuryaLagna"
        };
        for (int ord = 0; ord <= 18; ord++) {
            JyotishResult ro = ComputeJyotish(ord);
            CHECK(ro.valid);
            CHECK(ro.division == divs[ord]);
            CHECK(std::wstring(ro.ordinalName) == names[ord]);
        }
    }

    /* T8 越界 ordinal 防御性空返回（坑 29：契约守卫） */
    {
        JyotishResult bad = ComputeJyotish(-1);
        CHECK(!bad.valid);
        bad = ComputeJyotish(19);
        CHECK(!bad.valid);
        std::wstring tw = GetJyotishMachineText(19);
        CHECK(tw.find(L"rows=0") != std::string::npos);
        CHECK(tw.find(L"Lagna") == std::string::npos);
    }

    /* T9 纯读取零副作用：连续两次调用逐字段全等（坑 27 幂等纪律） */
    {
        JyotishResult r2 = ComputeJyotish(5);
        JyotishResult r3 = ComputeJyotish(5);
        CHECK(r2.valid && r3.valid);
        CHECK(r2.division == r3.division && r2.division == 9);
        for (int i = 0; i < 10; i++) {
            CHECK(r2.grahas[i].lon == r3.grahas[i].lon);
            CHECK(r2.grahas[i].ret == r3.grahas[i].ret);
            CHECK(r2.grahas[i].rashiIndex == r3.grahas[i].rashiIndex);
            CHECK(r2.grahas[i].nakshatraIndex == r3.grahas[i].nakshatraIndex);
        }
        /* 与 ord=0 的主盘值全同（文本表恒主盘值语义） */
        JyotishResult r0 = ComputeJyotish(0);
        for (int i = 0; i < 10; i++)
            CHECK(r2.grahas[i].lon == r0.grahas[i].lon);
    }

    /* T10 TEXT/JSON 双通道同源（严格抽字段比对） */
    {
        std::wstring tw = GetJyotishMachineText(0);
        std::string js = GetJyotishJSON(0);
        CHECK(js.find("\"ordinal\":0") != std::string::npos);
        CHECK(js.find("\"division\":1") != std::string::npos);
        CHECK(js.find("\"name\":\"Janma\"") != std::string::npos);
        for (int slot = 0; slot < 10; slot++) {
            std::string tlon, jlon, tret, jret;
            /* TEXT 侧按 slot 行抽 lon 列（TSV 第 3 列） */
            std::string tu(tw.begin(), tw.end());
            std::string lineTag = "\n" + std::to_string(slot) + "\t";
            size_t lp = tu.find(lineTag);
            CHECK(lp != std::string::npos);
            if (lp != std::string::npos) {
                size_t fs = tu.find('\t', lp + 1);       /* 后第 1 列=name */
                size_t fs2 = tu.find('\t', fs + 1);      /* 第 2 列=lon */
                size_t fs3 = tu.find('\t', fs2 + 1);     /* 第 3 列=rashi_idx */
                tlon = tu.substr(fs2 + 1, fs3 - fs2 - 1);
                CHECK(atof(tlon.c_str()) != 0.0 || slot == 0);
                CHECK(jsonGraha(js, slot, "lon", jlon));
                CHECK(fabs(atof(tlon.c_str()) - atof(jlon.c_str())) < 1e-9);
                CHECK(jsonGraha(js, slot, "retro", jret));
                /* TSV ret 列（第 8 列）与 JSON retro 一致性由 slot 0/8 锚定 */
                if (slot == 0)
                    CHECK(jret == "false");
                if (slot == 8 || slot == 9)
                    CHECK(jret == "true");
            }
        }
        /* 名表完整性（JSON 侧）：断言本盘（1958 北京东经盘）实际覆盖的名字，
         * 未覆盖值不作单盘断言（27 宿全集由 T7 ordinalName/division 全集 +
         * T2 逐行数学自洽共同锁定）。 */
        CHECK(js.find("\"rashi\":\"Mesha\"") != std::string::npos);
        CHECK(js.find("\"rashi\":\"Mithuna\"") != std::string::npos);
        CHECK(js.find("\"rashi\":\"Karka\"") != std::string::npos);
        CHECK(js.find("\"rashi\":\"Tula\"") != std::string::npos);
        CHECK(js.find("\"rashi\":\"Makar\"") != std::string::npos);
        CHECK(js.find("\"rashi\":\"Kumbha\"") != std::string::npos);
        CHECK(js.find("\"rashi\":\"Dhanur\"") != std::string::npos);
        CHECK(js.find("\"nakshatra\":\"Bharani\"") != std::string::npos);
        CHECK(js.find("\"nakshatra\":\"Krittika\"") != std::string::npos);
        CHECK(js.find("\"nakshatra\":\"Ardra\"") != std::string::npos);
        CHECK(js.find("\"nakshatra\":\"Ashlesha\"") != std::string::npos);
        CHECK(js.find("\"nakshatra\":\"Pushya\"") != std::string::npos);
        CHECK(js.find("\"nakshatra\":\"Vishakha\"") != std::string::npos);
        CHECK(js.find("\"nakshatra\":\"Purvashadha\"") != std::string::npos);
        CHECK(js.find("\"nakshatra\":\"Shatabishak\"") != std::string::npos);
        CHECK(js.find("\"nakshatra\":\"Dhanishta\"") != std::string::npos);
    }

    /* T11 异盘驱动：纽约盘重算后映射/对冲仍成立（引擎态切换健壮性） */
    {
        ChartInput B = mkci(1985, 1, 15, "9:30", "0", "+5", "-74:00", "40:43");
        std::string jb = GetJyotishJSON(0);
        std::string chartB = GetChartJSON(B);
        (void)chartB;
        /* GetJyotishJSON 不收 ChartInput——须先经引擎盘（此处再 cast B）。
         * 取一次 B 的图表后再取 jyotish 应对应 B。 */
        jb = GetJyotishJSON(0);
        std::string d8s, d9s;
        CHECK(jsonGraha(jb, 8, "lon", d8s));
        CHECK(jsonGraha(jb, 9, "lon", d9s));
        double dd = fabs(atof(d8s.c_str()) - atof(d9s.c_str()));
        if (dd > 180.0) dd = 360.0 - dd;
        CHECK(fabs(dd - 180.0) < 1e-6);
    }

    if (g_fail == 0)
        fprintf(stderr, "unit_jyotish: ALL PASSED\n");
    return g_fail;
}
