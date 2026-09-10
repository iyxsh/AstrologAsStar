// astrolog32_unit_reception — P1-R 互容/接纳 Reception 单测（no gtest）。
//
// 验证纪律（Feathers 自产审批基线）：golden 的 disReception 唯一置位点在 GUI
// 对话框（astrolog.cpp:54014 GetCheck(IDC_CHECK1)），无任何 CLI 开关可达 →
// **无原版文本金样**，走「标准占星事实 + 自洽」oracle。
//
// 断言（只针对**特定星对**判定存在/不存在，不断言总数——七政任意落座都会与
// 该座主宰星产生接纳，总数断言会引入无关噪声）：
//   1) 入庙表逐项 = golden astrolog.cpp:8765 rulesT[]（1 基对象号
//      {5,4,3,2,1,3,4,5,6,7,7,6} = Mar,Ven,Mer,Moo,Sun,Mer,Ven,Mar,Jup,Sat,Sat,Jup）。
//   2) 擢升表逐项 = golden :8766 rulesT2[]（{1,2,0,6,0,3,7,0,0,5,0,4}，0=无 → -1）。
//   3) 入庙互容：Sun 落 Cnc（Moo 主宰）/ Moon 落 Leo（Sun 主宰）→ mutual。
//   4) 擢升互容：Sun 落 Tau（Moo 擢升）/ Moon 落 Ari（Sun 擢升）→ mutual。
//   5) 单向接纳：Sun 落 Cnc、Moon 落 Gem（Mer 主宰）→ 仅 Sun 被 Moon 接纳，反向无。
//   6) 无关系：Sun 落 Ari（Mar 主宰）/ Moon 落 Gem（Mer 主宰）→ 双向皆无记录。
//   7) 同星对可同时产入庙 + 擢升两条：Sun 落 Virgo（主宰与擢升皆为 Mer）。
//   8) @0607 机器文本头 / JSON 字段。
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <cmath>
#include "../../include/astrolog_lib.h"
#include "../../include/core/reception.h"
#include "../../include/core/domain.h"

static int g_fail = 0;
#define CHECK(cond) do { \
    if (!(cond)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); g_fail = 1; } \
    } while (0)

/* 对象号：1=Sun 2=Moo 3=Mer 4=Ven 5=Mar 6=Jup 7=Sat（oSun..oSat） */
enum { kSun = 1, kMoo, kMer, kVen, kMar, kJup, kSat };
/* 星座 0 基：0=Ari .. 11=Psc */
enum { kAri = 0, kTau, kGem, kCnc, kLeo, kVir, kLib, kSco, kSgr, kCap, kAqr, kPsc };

static double lonAt(int sign) { return sign * 30.0 + 5.0; }   /* 星座内 5° */

static ChartInput dummyCi()
{
    ChartInput ci = { 0 };
    ci.yea = 1958; ci.mon = 7; ci.day = 4; ci.tim = 12.0;
    ci.zon = -8.0; ci.dst = 0.0; ci.lon = -116.3833; ci.lat = 39.9;
    return ci;
}

/* 直接注入七政黄经，避免依赖真实星历（oracle 只验关系判定逻辑）。
 * 默认全部塞 Cap（主宰 Sat / 擢升 Mar），再由各用例改写关注星体。 */
static void baseLons(double lons[8])
{
    for (int p = 0; p < 8; p++) lons[p] = 0.0;
    for (int p = 1; p <= 7; p++) lons[p] = lonAt(kCap);
}

static ReceptionResult run(const double lons[8])
{
    return ComputeReception(dummyCi(), nullptr, lons);
}

static const ReceptionRow* findRow(const ReceptionResult& r, int kind,
    int received, int receiver)
{
    for (size_t i = 0; i < r.rows.size(); i++)
        if (r.rows[i].kind == kind && r.rows[i].received == received &&
            r.rows[i].receiver == receiver)
            return &r.rows[i];
    return nullptr;
}

int main()
{
    /* ---- 1) 入庙表 = golden rulesT（1 基对象号） ---- */
    {
        const int want[12] = { 5, 4, 3, 2, 1, 3, 4, 5, 6, 7, 7, 6 };
        for (int s = 0; s < 12; s++)
            CHECK(astro::SignTraditionalRuler(s) + 1 == want[s]);
    }

    /* ---- 2) 擢升表 = golden rulesT2（0 = 无擢升 → 本实现 -1） ---- */
    {
        const int want[12] = { 1, 2, 0, 6, 0, 3, 7, 0, 0, 5, 0, 4 };
        for (int s = 0; s < 12; s++) {
            int w = want[s] == 0 ? -1 : want[s] - 1;
            CHECK(astro::SignExaltationRuler(s) == w);
        }
    }

    /* ---- 3) 入庙互容：Sun 落 Cnc（Moo 主宰）/ Moon 落 Leo（Sun 主宰） ---- */
    {
        double lons[8]; baseLons(lons);
        lons[kSun] = lonAt(kCnc);
        lons[kMoo] = lonAt(kLeo);

        ReceptionResult r = run(lons);
        CHECK(!r.requireAspect);
        const ReceptionRow* w = findRow(r, RECP_DOMICILE, kSun, kMoo);
        CHECK(w != nullptr);
        if (w) CHECK(w->mutual);
        /* Cnc 擢升 Jup（≠Moo）、Leo 无擢升 → 该星对无擢升记录 */
        CHECK(findRow(r, RECP_EXALTATION, kSun, kMoo) == nullptr);
    }

    /* ---- 4) 擢升互容：Sun 落 Tau（Moo 擢升）/ Moon 落 Ari（Sun 擢升） ---- */
    {
        double lons[8]; baseLons(lons);
        lons[kSun] = lonAt(kTau);
        lons[kMoo] = lonAt(kAri);

        ReceptionResult r = run(lons);
        const ReceptionRow* w = findRow(r, RECP_EXALTATION, kSun, kMoo);
        CHECK(w != nullptr);
        if (w) CHECK(w->mutual);
        /* Tau 主宰 Ven、Ari 主宰 Mar，均非 Sun/Moo → 该星对无入庙记录 */
        CHECK(findRow(r, RECP_DOMICILE, kSun, kMoo) == nullptr);
    }

    /* ---- 5) 单向接纳：Sun 落 Cnc（Moo 主宰）、Moon 落 Gem（Mer 主宰） ---- */
    {
        double lons[8]; baseLons(lons);
        lons[kSun] = lonAt(kCnc);
        lons[kMoo] = lonAt(kGem);

        ReceptionResult r = run(lons);
        const ReceptionRow* a = findRow(r, RECP_DOMICILE, kSun, kMoo);
        CHECK(a != nullptr);
        if (a) CHECK(!a->mutual);
        /* 反向不成立：Gem 主宰是 Mer 而非 Sun */
        CHECK(findRow(r, RECP_DOMICILE, kMoo, kSun) == nullptr);
    }

    /* ---- 6) 无关系：Sun 落 Ari（Mar 主宰）/ Moon 落 Gem（Mer 主宰） ---- */
    {
        double lons[8]; baseLons(lons);
        lons[kSun] = lonAt(kAri);
        lons[kMoo] = lonAt(kGem);

        ReceptionResult r = run(lons);
        CHECK(findRow(r, RECP_DOMICILE, kSun, kMoo) == nullptr);
        CHECK(findRow(r, RECP_DOMICILE, kMoo, kSun) == nullptr);
        CHECK(findRow(r, RECP_EXALTATION, kSun, kMoo) == nullptr);
        CHECK(findRow(r, RECP_EXALTATION, kMoo, kSun) == nullptr);
    }

    /* ---- 7) 同一星对可同时产生入庙 + 擢升两条记录：
     *      Virgo 的主宰与擢升**同为水星**（唯一一座）→ Sun 落 Virgo 时被 Mer
     *      同时以入庙与擢升接纳。Mer 落 Cap（主宰 Sat / 擢升 Mar）避免反向。 */
    {
        double lons[8]; baseLons(lons);
        lons[kSun] = lonAt(kVir);
        lons[kMer] = lonAt(kCap);

        ReceptionResult r = run(lons);
        const ReceptionRow* d = findRow(r, RECP_DOMICILE, kSun, kMer);
        const ReceptionRow* e = findRow(r, RECP_EXALTATION, kSun, kMer);
        CHECK(d != nullptr);
        CHECK(e != nullptr);
        if (d) CHECK(!d->mutual);      /* Mer 落 Cap，其主宰 Sat ≠ Sun */
        if (e) CHECK(!e->mutual);
    }

    /* ---- 8) @0607 机器文本头 / JSON 字段 ---- */
    {
        /* 注：GetReception* 走真实星历现算七政（不接受注入），故此处只断言
         * 文本/JSON 骨架，互容语义由上面注入用例（3/4/5/7）锁定。 */
        ChartInput ci = dummyCi();

        std::wstring t = GetReceptionMachineText(ci, nullptr);
        CHECK(t.compare(0, 6, L"@0607\n") == 0);
        CHECK(t.find(L"# mode: reception\n") != std::wstring::npos);
        CHECK(t.find(L"require_aspect=0") != std::wstring::npos);

        std::string j = GetReceptionJSON(ci, nullptr);
        CHECK(j.find("\"reception\":{") != std::string::npos);
        CHECK(j.find("\"rows\":[") != std::string::npos);
    }

    if (g_fail) { fprintf(stderr, "unit_reception: FAILED\n"); return 1; }
    printf("unit_reception: OK\n");
    return 0;
}
