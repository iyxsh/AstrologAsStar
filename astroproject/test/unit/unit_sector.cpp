// astrolog32_unit_sector — P2 Gauquelin 36-sector 表单测（no gtest）。
//
// 本特性有**真·原版金样**（原版 `-l`/`-l0` 顶层 CLI 可达；生成器
// test/gen_orig_sector_goldens.py，比对走 verify_cli 的 sector / sector-approx
// 模式）⇒ 单测只做**独立于金样**的几何/结构自洽 + 北京盘锚点，构成第二道防线：
//   A. 纯函数层（不依赖引擎全局态）
//      1) ComputeSectorRows 注入数组：行序保持、sec==(360-lon)/10+1、plus 查表、
//         div18=(sec-1)/2+1、div12=(sec-1)/3+1、retro==(vel<0)、空/非法输入→空
//      2) SectorPlusZoneTable 之和恒为 14（36 格 pluszone 设计），pctPlus=38.89
//   B. 引擎层（算盘后，同 CLI 路径）
//      3) @0612 头标记 + 北京盘 rows==27 + SUMMARY 自洽
//         （plusZones==14、pctPlus≈38.89、planetsInPlus/objCount 与逐行求和一致）
//      4) 逐行不变量：sec∈[1,36]、plus==查表、div 公式、retro==(vel<0)、
//         house∈[1,12]、lon∈[0,360)
//      5) 北京盘锚点（golden 复核值，两模式对该盘相等）：
//         Sun=9 Moon=24 Merc=8 Venu=12 Mars=17 Jupi=35 Satu=29 Uran=7
//         Nept=34 Plut=5 NoNo=34 Zeta(45)=19
//      6) domal 翻转护栏（近似路径特有）：近似 sec 不等于「对行内显示黄经直接套公式」
//         sec_raw=(360-row.lon)/10+1 ⇒ 证明近似扇区取自变换后（翻转）黄经而非原黄经
//      7) JSON 结构：{"sector":{...,"rows":[…],"summary":{…}}}，27 条 + summary
#include <cstdio>
#include <cstring>
#include <string>
#include <cmath>
#include <vector>
#include "../../include/astrolog_lib.h"
#include "../../include/core/sector.h"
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

static std::string narrow(const std::wstring& w)
{
    std::string s;
    for (wchar_t c : w) s += (char)(c < 128 ? c : '?');
    return s;
}

struct Row {
    int obj; std::string name; int sec; char plus; int house;
    double lon; double lat; bool retro; double vel; int div18; int div12;
};

static bool parseBlock(const std::string& s, std::vector<Row>& rows, int* pz = 0,
                       int* pp = 0, int* ppp = 0, int* poc = 0)
{
    bool in = false;
    for (size_t p = 0; p < s.size(); ) {
        size_t e = s.find('\n', p);
        if (e == std::string::npos) e = s.size();
        std::string ln = s.substr(p, e - p);
        p = e + 1;
        if (ln.rfind("@0612", 0) == 0) { in = true; continue; }
        if (!in) continue;
        if (ln.empty() || ln[0] == '#') continue;
        if (ln.rfind("SUMMARY", 0) == 0) {
            /* sector.cpp 输出：SUMMARY \t plusZones \t 36 \t pctPlus \t
             *                 planetsInPlus \t objCount \t pctPP
             * （sscanf 的空白指令匹配任意空白含制表符，故格式串写空格即可）*/
            int z = 0, sc = 0, pl = 0, oc = 0; double pctz = 0, pctp = 0;
            if (sscanf(ln.c_str(), "SUMMARY %d %d %lf %d %d %lf",
                       &z, &sc, &pctz, &pl, &oc, &pctp) == 6) {
                if (pz)  *pz  = z;    /* plusZones    */
                if (pp)  *pp  = pl;   /* planetsInPlus */
                if (ppp) *ppp = pl;   /* 同上（调用方可复用同一变量）*/
                if (poc) *poc = oc;   /* objCount     */
            }
            continue;
        }
        if (ln.rfind("ZONE", 0) == 0) continue;
        Row r; char nm[16]; char retro;
        if (sscanf(ln.c_str(), "%d\t%15s\t%d\t%c\t%d\t%lf\t%lf\t%c\t%lf\t%d\t%d",
                    &r.obj, nm, &r.sec, &r.plus, &r.house, &r.lon, &r.lat,
                    &retro, &r.vel, &r.div18, &r.div12) == 11) {
            r.name = nm;
            r.retro = (retro == '-');
            rows.push_back(r);
        }
    }
    return !rows.empty();
}

int main()
{
    const int* pz = SectorPlusZoneTable();

    /* ── A1. ComputeSectorRows 纯函数 ───────────────────────────────────── */
    {
        const int objs[2] = { oSun, oMoo };
        double secLon[2 + 1];  secLon[oSun] = 101.682250; secLon[oMoo] = 317.446012;
        double lonT[2 + 1];    lonT[oSun] = 101.682250;  lonT[oMoo] = 317.446012;
        double latT[2 + 1];    latT[oSun] = 0.0;         latT[oMoo] = 4.76;
        char   houseT[2 + 1];  houseT[oSun] = 10;        houseT[oMoo] = 5;
        double velT[2 + 1];    velT[oSun] = 0.953;       velT[oMoo] = -0.5; /* 逆行 */
        bool   hasVel[2 + 1];   hasVel[oSun] = true;      hasVel[oMoo] = true;

        SectorResult r = ComputeSectorRows(objs, 2, secLon, lonT, latT, houseT, velT, hasVel);
        CHECK(r.objCount == 2);
        CHECK(r.rows.size() == 2);
        /* 行序 = 输入序，不排序 */
        CHECK(r.rows[0].obj == oSun);
        CHECK(r.rows[1].obj == oMoo);

        /* Sun: sec=(360-101.682250)/10+1 = 26；plus=查表[26]=0；div 公式 */
        CHECK(r.rows[0].sec == 26);
        CHECK(r.rows[0].plus == (pz[26] != 0));
        CHECK(r.rows[0].div18 == (26 - 1) / 2 + 1);   /* 13 */
        CHECK(r.rows[0].div12 == (26 - 1) / 3 + 1);   /* 9 */
        CHECK(r.rows[0].house == 10);
        CHECK(fabs(r.rows[0].lon - 101.682250) < 1e-9);
        CHECK(fabs(r.rows[0].lat - 0.0) < 1e-9);
        CHECK(r.rows[0].retro == (0.953 < 0.0));      /* false */
        CHECK(fabs(r.rows[0].vel - 0.953) < 1e-9);
        CHECK(r.rows[0].hasVel == true);

        /* Moon: sec=(360-317.446012)/10+1 = 5；vel<0 ⇒ 逆行=true */
        CHECK(r.rows[1].sec == 5);
        CHECK(r.rows[1].plus == (pz[5] != 0));
        CHECK(r.rows[1].div18 == (5 - 1) / 2 + 1);    /* 3 */
        CHECK(r.rows[1].div12 == (5 - 1) / 3 + 1);    /* 2 */
        CHECK(r.rows[1].retro == true);
        CHECK(fabs(r.rows[1].vel + 0.5) < 1e-9);

        /* 非法输入 → 空 rows（防越界/崩溃） */
        CHECK(ComputeSectorRows(nullptr, 0, secLon, lonT, latT, houseT, velT, hasVel).rows.empty());
        CHECK(ComputeSectorRows(objs, 2, nullptr, lonT, latT, houseT, velT, hasVel).rows.empty());
        CHECK(ComputeSectorRows(objs, 2, secLon, nullptr, latT, houseT, velT, hasVel).rows.empty());
        CHECK(ComputeSectorRows(objs, 2, secLon, lonT, nullptr, houseT, velT, hasVel).rows.empty());
        CHECK(ComputeSectorRows(objs, 2, secLon, lonT, latT, nullptr, velT, hasVel).rows.empty());
        CHECK(ComputeSectorRows(objs, 2, secLon, lonT, latT, houseT, nullptr, hasVel).rows.empty());
        CHECK(ComputeSectorRows(objs, 2, secLon, lonT, latT, houseT, velT, nullptr).rows.empty());
        CHECK(ComputeSectorRows(objs, 0, secLon, lonT, latT, houseT, velT, hasVel).rows.empty());
    }

    /* ── A2. pluszone 表之和恒 14 ──────────────────────────────────────── */
    {
        int sum = 0;
        for (int i = 1; i <= SECTOR_COUNT; i++) sum += (pz[i] != 0);
        CHECK(sum == 14);
        CHECK(fabs((double)sum / SECTOR_COUNT * 100.0 - 38.8889) < 1e-3);
    }

    /* ── B. 引擎层（算盘后，与 CLI 同路径）──────────────────────────── */
    ChartInput c = mkci(1958, 7, 4, "12:01", "0", "-8", "-116:23", "39:54");
    GetChartMachineText(c);

    /* 3)+4)+5)+6) 正式与近似两模式各跑一遍 */
    for (int approx = 0; approx <= 1; approx++) {
        std::string s = narrow(GetSectorMachineText(approx != 0));
        CHECK(s.rfind("@0612", 0) == 0);                /* 头标记 */
        std::vector<Row> rows;
        int plusZones, planetsInPlus, objCount;
        CHECK(parseBlock(s, rows, &plusZones, &planetsInPlus, &planetsInPlus, &objCount));
        CHECK(objCount == 27);                          /* 北京盘默认 27 行 */
        CHECK((int)rows.size() == 27);

        int sumPlus = 0, cnt = 0;
        for (const Row& o : rows) {
            CHECK(o.sec >= 1 && o.sec <= 36);
            /* 机器文本的 plus 列是**字符** '+' / '-'（sector.cpp: o.plus ? L'+' : L'-'），
             * 不能当 bool 直接比；先归一为布尔再与 pluszone 查表对照。 */
            CHECK((o.plus == '+') == (pz[o.sec] != 0));
            CHECK(o.div18 == (o.sec - 1) / 2 + 1);
            CHECK(o.div12 == (o.sec - 1) / 3 + 1);
            CHECK(o.retro == (o.vel < 0.0));
            CHECK(o.house >= 1 && o.house <= 12);
            CHECK(o.lon >= 0.0 && o.lon < 360.0);
            sumPlus += (o.plus == '+') ? 1 : 0;
            cnt++;
        }
        /* SUMMARY 自洽 */
        CHECK(plusZones == 14);
        CHECK(fabs((double)plusZones / SECTOR_COUNT * 100.0 - 38.8889) < 1e-2);
        CHECK(planetsInPlus == sumPlus);
        CHECK(objCount == cnt);

        /* 5) 北京盘锚点（golden 复核；两模式对该盘相等） */
        auto find = [&](const char* nm) -> const Row* {
            for (const Row& o : rows) if (o.name == nm) return &o; return nullptr;
        };
        const Row* sun = find("Sun");   CHECK(sun && sun->sec == 9);
        const Row* mon = find("Moon");  CHECK(mon && mon->sec == 24);
        const Row* mer = find("Merc");  CHECK(mer && mer->sec == 8);
        const Row* ven = find("Venu");  CHECK(ven && ven->sec == 12);
        const Row* mar = find("Mars");  CHECK(mar && mar->sec == 17);
        const Row* jup = find("Jupi");  CHECK(jup && jup->sec == 35);
        const Row* sat = find("Satu");  CHECK(sat && sat->sec == 29);
        const Row* ura = find("Uran");  CHECK(ura && ura->sec == 7);
        const Row* nep = find("Nept");  CHECK(nep && nep->sec == 34);
        const Row* plu = find("Plut");  CHECK(plu && plu->sec == 5);
        const Row* non = find("NoNo");  CHECK(non && non->sec == 34);
        const Row* zet = find("Zeta");  CHECK(zet && zet->sec == 19);

        /* 6) domal 翻转护栏：近似 sec 不等于对「显示黄经」直接套公式的结果。
         *    Sun 原黄经≈101.68 ⇒ rawSec=(360-101.68)/10+1≈26；近似 sec=9 ⇒ 26≠9，
         *    证明近似扇区取自翻转后黄经而非原黄经（正式路径同理 sec 不来自原黄经）。 */
        if (sun) {
            int rawSec = (int)((360.0 - sun->lon) / 10.0) + 1;
            CHECK(sun->sec != rawSec);
        }
    }

    /* 7) JSON 结构 */
    {
        std::string j = GetSectorJSON(true);
        CHECK(j.find("\"sector\"") != std::string::npos);
        CHECK(j.find("\"rows\"") != std::string::npos);
        CHECK(j.find("\"summary\"") != std::string::npos);
        CHECK(j.find("\"plus_zones\"") != std::string::npos);
        int cnt = 0; size_t p = 0;
        while ((p = j.find("\"name\":\"", p)) != std::string::npos) { cnt++; p++; }
        CHECK(cnt == 27);
    }

    if (g_fail == 0)
        printf("unit_sector: ALL CHECKS PASSED\n");
    else
        printf("unit_sector: FAILURES PRESENT\n");
    return g_fail ? 1 : 0;
}
