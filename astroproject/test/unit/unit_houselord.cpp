// astrolog32_unit_houselord — P1-H 宫主星 House Lords 单测（no gtest）。
//
// 验证纪律（Feathers 自产审批基线）：golden 的 us.fHouseLord 唯一置位点在
// ProcessState() 的 `case gHouseLord:`（:23866），wi.nMode = gHouseLord(57)
// 唯一来自菜单命令（:27549）→ **无 CLI 开关、无原版文本金样**，
// 走「算法自洽 + 标准占星事实」oracle。
//
// 断言：
//   1) 真实盘（北京 1958-07-04 12:01）→ 12 条，house 1..12 顺序。
//   2) 每宫 lord == SignTraditionalRuler(SignIndexOf(cusp[h])) + 1（= golden ru[]）。
//   3) lordHouse == astro::HouseIndexOf(lon[lord], cusp)，且落在 1..12。
//   4) proseIndex == (lordHouse-1)*12 + (house-1)（原版 exprastion[c-1][i] 扁平化）。
//   5) 命主星 = 第 1 宫宫主；lifeLordHouse / lifeLordHouseCuspSign 与其一致。
//   6) 落宫判定自洽：cusp[h] + 1° 落在第 h 宫；cusp[h] - 1° 落在第 h-1 宫（回绕）。
//   7) @0608 机器文本头 + 12 行 H，JSON 字段。
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <cmath>
#include "../../include/astrolog_lib.h"
#include "../../include/core/houselord.h"
#include "../../include/core/domain.h"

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

int main()
{
    const ChartInput bj = mkci(1958, 7, 4, "12:01", "0", "-8", "-116:23", "39:54");
    const int hs = 'P';

    /* 同一个盘算两次：一次由 ComputeHouseLords 内部取星，一次手工算做对照 */
    astro::ChartContext ctx = astro::BuildContext(bj, hs);
    CHECK(ctx.valid);

    double lons[8] = { 0 };
    CHECK(astro::TraditionalPlanetLons(astro::JulianUTOf(bj), lons));
    for (int p = 1; p <= 7; p++) CHECK(lons[p] >= 0.0 && lons[p] < 360.0);

    HouseLordResult r = ComputeHouseLords(bj, hs, nullptr);
    CHECK(r.valid);
    CHECK(r.houseSys == hs);
    CHECK(r.rows.size() == 12);

    /* ---- 2/3/4) 逐宫核对 ---- */
    for (size_t t = 0; t < r.rows.size(); t++) {
        const HouseLordRow& w = r.rows[t];
        CHECK(w.house == (int)t + 1);
        CHECK(w.cuspSign == astro::SignIndexOf(ctx.cusp[w.house]));
        CHECK(w.lord == astro::SignTraditionalRuler(w.cuspSign) + 1);
        CHECK(w.lord >= 1 && w.lord <= 7);

        int hh = astro::HouseIndexOf(lons[w.lord], ctx.cusp);
        CHECK(hh >= 1 && hh <= 12);
        CHECK(w.lordHouse == hh);
        CHECK(w.proseIndex == (w.lordHouse - 1) * 12 + (w.house - 1));
    }

    /* ---- 5) 命主星 = 第 1 宫宫主 ---- */
    CHECK(r.lifeLord == r.rows[0].lord);
    CHECK(r.lifeLordHouse == r.rows[0].lordHouse);
    if (r.lifeLordHouse >= 1)
        CHECK(r.lifeLordHouseCuspSign == astro::SignIndexOf(ctx.cusp[r.lifeLordHouse]));
    CHECK(r.lifeLordHouseCuspSign >= 0 && r.lifeLordHouseCuspSign <= 11);

    /* ---- 6) 落宫判定自洽（宫头顺时针递增，跨 0 点回绕） ---- */
    for (int h = 1; h <= 12; h++) {
        double inside = ctx.cusp[h] + 1.0;          /* 宫头后 1° → 第 h 宫 */
        double before = ctx.cusp[h] - 1.0;          /* 宫头前 1° → 第 h-1 宫 */
        CHECK(astro::HouseIndexOf(inside, ctx.cusp) == h);
        int prev = (h == 1) ? 12 : h - 1;
        CHECK(astro::HouseIndexOf(before, ctx.cusp) == prev);
    }

    /* ---- 7) @0608 机器文本 / JSON ---- */
    {
        std::wstring t = GetHouseLordMachineText(bj, hs);
        CHECK(t.compare(0, 6, L"@0608\n") == 0);
        CHECK(t.find(L"# mode: houselord\n") != std::wstring::npos);
        CHECK(t.find(L"\"hsys") == std::wstring::npos);   /* 文本侧非 JSON */
        int nh = 0;
        for (size_t i = 0; i + 1 < t.size(); i++)
            if (t[i] == L'\n' && t[i + 1] == L'H' && t[i + 2] == L' ') nh++;
        CHECK(nh == 12);

        std::string j = GetHouseLordJSON(bj, hs);
        CHECK(j.find("\"houselord\":{") != std::string::npos);
        CHECK(j.find("\"rows\":[") != std::string::npos);
        CHECK(j.find("\"lifelord\":") != std::string::npos);
    }

    /* ---- 8) 注入黄经与外部实算一致（lons 参数可用） ---- */
    {
        HouseLordResult r2 = ComputeHouseLords(bj, hs, lons);
        CHECK(r2.rows.size() == r.rows.size());
        for (size_t t = 0; t < r.rows.size(); t++) {
            CHECK(r2.rows[t].lord == r.rows[t].lord);
            CHECK(r2.rows[t].lordHouse == r.rows[t].lordHouse);
        }
    }

    /* ---- 9) proseIndex 与 144 段文案数据资产的映射一致 ----
     * 文案不入编译（属 UI/i18n 层），但 proseIndex 是引文案的唯一锚点，
     * 故用数据文件反向校验公式没漂移。文件缺失只警告不失败（防 CI 路径差异）。 */
#ifdef HOUSELORD_PROSE_JSON
    {
        FILE* fp = fopen(HOUSELORD_PROSE_JSON, "rb");
        if (!fp) {
            fprintf(stderr, "warn: 文案资产缺失，跳过映射校验: %s\n", HOUSELORD_PROSE_JSON);
        } else {
            std::string s;
            char buf[4096];
            size_t n;
            while ((n = fread(buf, 1, sizeof(buf), fp)) > 0) s.append(buf, n);
            fclose(fp);

            /* 0..143 全覆盖 */
            int miss = 0;
            for (int k = 0; k < 144; k++) {
                char key[32];
                snprintf(key, sizeof(key), "\"index\": %d,", k);
                if (s.find(key) == std::string::npos) miss++;
            }
            CHECK(miss == 0);

            /* 真盘 12 行：proseIndex 指向的条目，其 house/lord_in_house 须与本行一致 */
            for (size_t t = 0; t < r.rows.size(); t++) {
                const HouseLordRow& w = r.rows[t];
                if (w.proseIndex < 0) continue;
                char key[32];
                snprintf(key, sizeof(key), "\"index\": %d,", w.proseIndex);
                size_t p = s.find(key);
                CHECK(p != std::string::npos);
                if (p == std::string::npos) continue;
                std::string win = s.substr(p, 256);
                char hk[32], lk[48];
                snprintf(hk, sizeof(hk), "\"house\": %d,", w.house);
                snprintf(lk, sizeof(lk), "\"lord_in_house\": %d,", w.lordHouse);
                CHECK(win.find(hk) != std::string::npos);
                CHECK(win.find(lk) != std::string::npos);
            }
        }
    }
#endif

    if (g_fail) { fprintf(stderr, "unit_houselord: FAILED\n"); return 1; }
    printf("unit_houselord: OK\n");
    return 0;
}
