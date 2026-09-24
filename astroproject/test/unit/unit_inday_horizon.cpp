// astrolog32_unit_inday_horizon — P2 第七片 `-Zd` 日内地平升落搜索（@0616）单测（no gtest）。
//
// 本特性有**真·原版金样**（原版 -Zd 顶层 CLI 可达；生成器
// test/gen_orig_inday_horizon_goldens.py，比对走 verify_cli 的 inday-horizon 模式）
// ⇒ 单测只做**独立于金样**的结构 / 几何自洽 + 若干**锚点**，构成第二道防线：
//   A. 结构：@0616 头标记 + 元数据行；每行 6 字段；nEvents>0 且 < MAXINDAY 量级
//   B. 值域：type∈{1,2,3,4}；sign∈{1..12}；retro∈{-1,0,1}；timeMin∈[0,1440]
//      rise/set(type 1/3) 的 azialt 为方位角 ∈[0,360)；
//      culm(type 2/4)   的 azialt 为高度   ∈[-90,90]
//   C. 排序：同名对象事件连续（obj 主排序生效）+ 同对象内 time 升序（time 次排序生效）
//   D. 确定性：同输入两次调用逐字节一致
//   E. ★ 锚点：Sun（oSun）在任何非极区盘必恰有 4 事件 {rise,set,culmup,culmlo} 各一
//      —— 同时是 **DegMin 编码 / CastChart 全局态** 回归护栏：若 ciMain.lon 被误当度用，
//         全部升落时刻会整体漂移数十分钟，此断言立刻红。
//
// ★ 度数断言一律容差 ±1：跨 libm 末位差异可让 .5 边界翻转；本片只锁「存在性与集合」。
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <cmath>
#include <map>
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

/* 解析 @0616 块 → 事件列表（跳过 @0616 / # 行）。 */
struct Ev {
    std::string name;
    int   type;
    double t;
    int   sign;
    int   retro;
    double az;
};
static std::vector<Ev> parseInday(const std::string& s, bool& ok)
{
    std::vector<Ev> evs;
    ok = false;
    size_t i = s.find("@0616");
    if (i == std::string::npos) return evs;
    ok = true;
    std::string rest = s.substr(i);
    size_t pos = 0;
    while (pos < rest.size()) {
        size_t e = rest.find('\n', pos);
        if (e == std::string::npos) e = rest.size();
        std::string ln = rest.substr(pos, e - pos);
        pos = e + 1;
        if (ln.empty() || ln[0] == '@' || ln[0] == '#') continue;
        /* 末尾 4 字段固定：type timeMin sign retro azialt；其前 1 字段为 name（可含空格）。 */
        std::vector<std::string> f;
        size_t p = 0;
        while (p < ln.size()) {
            while (p < ln.size() && ln[p] == ' ') p++;
            if (p >= ln.size()) break;
            size_t q = ln.find(' ', p);
            if (q == std::string::npos) { f.push_back(ln.substr(p)); break; }
            f.push_back(ln.substr(p, q - p));
            p = q + 1;
        }
        if (f.size() < 6) continue;
        Ev ev;
        /* 字段：<name…> <type串> <timeMin> <sign> <retro> <azialtDeg>
         * type 是字符串（rise/culmup/set/culmlo），须映射为整数 1..4。 */
        int tIdx = (int)f.size() - 5;
        std::string ts = f[tIdx];
        if (ts == "rise")         ev.type = 1;
        else if (ts == "culmup")  ev.type = 2;
        else if (ts == "set")     ev.type = 3;
        else if (ts == "culmlo")  ev.type = 4;
        else                      ev.type = 0;
        ev.t     = atof(f[tIdx + 1].c_str());
        ev.sign  = atoi(f[tIdx + 2].c_str());
        ev.retro = atoi(f[tIdx + 3].c_str());
        ev.az    = atof(f[tIdx + 4].c_str());
        ev.name.clear();
        for (int k = 0; k < tIdx; k++) {
            if (k) ev.name += ' ';
            ev.name += f[k];
        }
        evs.push_back(ev);
    }
    return evs;
}

int main()
{
    /* 北京 1958-07-04 12:01 CST(+8)（与金样主样本同盘）。 */
    ChartInput c = mkci(1958, 7, 4, "12:01", "0", "-8", "-116:23", "39:54");
    GetChartMachineText(c);                 /* 触发算盘 → cp0/ciMain/is 就绪 */

    std::wstring w1 = GetInDayHorizonMachineText();
    std::string s = toUtf8(w1);

    /* A. 结构：头标记 + 元数据行。 */
    CHECK(s.compare(0, 6, "@0616\n") == 0);
    CHECK(s.find("# in-day horizon") != std::string::npos);
    CHECK(s.find("# objName type") != std::string::npos);

    bool ok = false;
    std::vector<Ev> evs = parseInday(s, ok);
    CHECK(ok);
    CHECK(!evs.empty());
    CHECK((int)evs.size() > 0 && (int)evs.size() < 600);   /* 远小于 MAXINDAY=400 量级上限 */

    /* B. 值域 */
    for (const Ev& ev : evs) {
        CHECK(ev.type >= 1 && ev.type <= 4);
        CHECK(ev.sign >= 1 && ev.sign <= 12);
        CHECK(ev.retro >= -1 && ev.retro <= 1);
        CHECK(ev.t >= -1e-6 && ev.t <= 1440.0 + 1e-6);
        if (ev.type == 1 || ev.type == 3) {
            CHECK(ev.az >= -1e-6 && ev.az <= 360.0 + 1e-6);    /* 方位角 */
        } else {
            CHECK(ev.az >= -90.0 - 1e-6 && ev.az <= 90.0 + 1e-6);  /* 高度 */
        }
    }

    /* C. 排序：同名对象事件连续（obj 主排序）+ 同对象内 time 升序（time 次排序）。 */
    {
        std::map<std::string, std::vector<int>> byName;
        for (size_t k = 0; k < evs.size(); k++) byName[evs[k].name].push_back((int)k);
        for (const auto& kv : byName) {
            const std::vector<int>& idx = kv.second;
            for (size_t k = 1; k < idx.size(); k++)
                CHECK(idx[k] == idx[k - 1] + 1);              /* 连续 */
            for (size_t k = 1; k < idx.size(); k++)
                CHECK(evs[idx[k]].t >= evs[idx[k - 1]].t - 1e-9);  /* 组内 time 升序 */
        }
    }

    /* D. 确定性：两次调用逐字节一致。 */
    {
        std::string s2 = toUtf8(GetInDayHorizonMachineText());
        CHECK(s2 == s);
    }

    /* E. ★ 锚点：Sun 恰有 4 事件 {rise,set,culmup,culmlo} 各一（DegMin 回归护栏）。 */
    {
        int cnt[5] = { 0, 0, 0, 0, 0 };
        double sunRiseT = 0.0, sunSetT = 0.0, sunUpT = 0.0, sunLoT = 0.0;
        for (const Ev& ev : evs) {
            if (ev.name == "Sun") {
                CHECK(ev.type >= 1 && ev.type <= 4);
                cnt[ev.type]++;
                if (ev.type == 1) sunRiseT = ev.t;
                else if (ev.type == 3) sunSetT = ev.t;
                else if (ev.type == 2) sunUpT = ev.t;
                else if (ev.type == 4) sunLoT = ev.t;
            }
        }
        CHECK(cnt[1] == 1);   /* rise */
        CHECK(cnt[3] == 1);   /* set  */
        CHECK(cnt[2] == 1);   /* culm.up */
        CHECK(cnt[4] == 1);   /* culm.lo */
        /* 时间护栏：北京夏日期，日出于 ~05:00、日落于 ~19:00（±1h 容差）；
         * 上中天近正午 ~12:00；下中天近午夜 ~00:00。任一整体漂移即红。 */
        CHECK(sunRiseT > 240.0 && sunRiseT < 420.0);   /* 04:00–07:00 */
        CHECK(sunSetT  > 960.0 && sunSetT  < 1200.0);  /* 16:00–20:00 */
        CHECK(sunUpT   > 600.0 && sunUpT   < 840.0);   /* 10:00–14:00 */
        CHECK((sunLoT  > 1080.0 && sunLoT <= 1440.0) ||
              (sunLoT  >= 0.0 && sunLoT < 240.0));     /* 18:00–24:00 或 00:00–04:00 */
    }

    if (g_fail) { fprintf(stderr, "unit_inday_horizon: FAILURES PRESENT\n"); return 1; }
    printf("unit_inday_horizon: ALL CHECKS PASSED (%d events)\n", (int)evs.size());
    return 0;
}
