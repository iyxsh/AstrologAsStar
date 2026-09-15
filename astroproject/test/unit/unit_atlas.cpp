// astrolog32_unit_atlas — 城市 Atlas 单测（无 gtest 依赖）
//
// 数据源：golden 原版 src/atlas.h 的内建表（26707 条），由
// scripts/extract-atlas.py 抽取到 data/atlas/。原版该表仅 GUI 可查、无 CLI
// 输出开关 ⇒ 无金样可对拍，故本文件为**纯 oracle**：守表内容、检索、区域名、
// 最近邻，以及两条由本轮踩坑得出的回归（见 6/7 条）。
#include <cstdio>
#include <cmath>
#include <string>
#include <vector>
#include "../../include/core/atlas.h"

#define CHECK(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        return 1; \
    } \
} while (0)

static int approx(double a, double b, double tol)
{
    return std::fabs(a - b) <= tol;
}

int main()
{
    astro::LoadAtlas();

    // 1) 数据已部署且条数与 golden 表一致（缺数据必须响亮失败，而非静默降级）
    CHECK(!astro::AtlasDataPath().empty());
    CHECK(astro::AtlasEntryCount() == 26707);

    // 2) 精确查名 + 坐标 + zone 继承（纽约的 zone 未写在行内，靠「继承上一行」得到）
    {
        astro::CityEntry e;
        CHECK(astro::FindCityExact("New York City", e));
        CHECK(e.cc == "ny");
        CHECK(approx(e.lon, 74.006, 1e-6));      // 西正
        CHECK(approx(e.lat, 40.7143, 1e-6));
        CHECK(e.zone == "America/New_York");
    }
    {
        // 中文条目（原版表 CN 段为中文名，无 "Beijing" 拉丁写法）
        astro::CityEntry e;
        CHECK(astro::FindCityExact("北京", e));
        CHECK(e.cc == "CN");
        CHECK(approx(e.lon, -116.38, 1e-6));     // 116.38E → 西正 -116.38
        CHECK(e.zone == "Asia/Shanghai");
    }

    // 3) 区域显示名：国家码 / 美国州码 / 加拿大省码三条路径
    {
        astro::CityEntry bj, ny, tor;
        CHECK(astro::FindCityExact("北京", bj));
        CHECK(astro::FindCityExact("New York City", ny));
        CHECK(astro::FindCityExact("Toronto", tor));
        // 注：国家名沿用 golden 原表（中文系统条目为中文，如 CN→中国），
        //     州/省名则是英文（NY→New York / ON→Ontario），故两条路径分开断言。
        CHECK(astro::RegionName(bj) == "中国");
        CHECK(astro::RegionName(ny) == "USA, New York");
        CHECK(astro::RegionName(tor) == "Canada, Ontario");
        CHECK(tor.zone == "America/Toronto");
    }

    // 4) 检索：大小写不敏感、前缀优先于子串
    {
        std::vector<astro::CityEntry> hits = astro::FindCity("tokyo", 5);
        CHECK(!hits.empty());
        CHECK(hits[0].name == "Tokyo");
        CHECK(hits[0].zone == "Asia/Tokyo");
    }
    {
        std::vector<astro::CityEntry> hits = astro::FindCity("sydney", 6);
        CHECK(!hits.empty());
        bool foundAu = false;
        for (size_t i = 0; i < hits.size(); ++i)
            if (hits[i].cc == "AU" && hits[i].zone == "Australia/Sydney") foundAu = true;
        CHECK(foundAu);                          // 南半球：lat 为负、lon 西正为负
    }

    // 5) 最近邻：北京坐标应命中「北京」（而非代表点过稀时的平壤）
    {
        astro::CityEntry city0;   /* 不可命名 near：<windows.h> 遗留宏 */
        double d = 0;
        CHECK(astro::NearestCity(39.9, 116.4, city0, &d));
        CHECK(city0.zone == "Asia/Shanghai");
        CHECK(d < 20.0);                         // 同一城市内，应在数十公里量级
    }

    // 6) ★ 回归：坐标→zone 用城市表（26707 点）而非 zone1970.tab（403 代表点）。
    //    代表点路径下北京 (39.9,116.4) 到 Asia/Pyongyang 806km < 到 Asia/Shanghai
    //    1042km，会把 2000 年的北京盘推成 UTC+9；城市表路径必须给出 -8。
    {
        astro::ZoneInfo zi = astro::ResolveZoneByCity(116.4, 39.9, 2000, 1, 1, 12, 0, 0.0);
        CHECK(zi.resolved);
        CHECK(zi.iana == "Asia/Shanghai");
        CHECK(approx(zi.zon, -8.0, 1e-3));
    }

    // 7) ★ 回归：ResolveZoneForChart 的 lon 是**引擎口径（西正）**，内部取负后才交给
    //    按东正查 zone 的 ResolveZoneByCoord。曾漏取负 ⇒ 北京 -116.38 被当成
    //    116.38°W，本命盘 Asc 由 11 Ari 38 错成 11 Sco 21（整体翻 180°）。
    //    该入口是 zone1970.tab（403 代表点）路径，对北京会给出邻国 Asia/Pyongyang
    //    （UTC+9，zon=-9）——正是下面 7b 要修的行为，故此处只断言「必须落在东半球」。
    {
        astro::ZoneInfo zi = astro::ResolveZoneForChart(-116.38, 39.9, 2000, 1, 1, 12, 0, 0.0);
        CHECK(zi.resolved);
        CHECK(zi.zon < 0);                       // 东半球；若漏取负会落到美洲 ⇒ zon>0
    }

    // 7b) ★ 首选入口：ResolveZoneForChartAuto 对同一坐标走城市表 ⇒ 精确到北京
    //     （Asia/Shanghai, UTC+8），而非代表点路径的邻国 Asia/Pyongyang（UTC+9）。
    {
        astro::CityEntry hit;
        astro::ZoneInfo zi = astro::ResolveZoneForChartAuto(-116.38, 39.9, 2000, 1, 1, 12, 0, 0.0, &hit);
        CHECK(zi.resolved);
        CHECK(zi.iana == "Asia/Shanghai");
        CHECK(approx(zi.zon, -8.0, 1e-3));
        CHECK(!hit.name.empty());                // 确实走了城市表
    }

    // 8) DST 空隙不得再让整 zone 静默回退 LMT：Africa/Khartoum 的换挡点恰为
    //    2000-01-15（苏丹由 UTC+2 改 UTC+3）。原实现用本地钟面时间探测该日
    //    ⇒ 抛 nonexistent_local_time。跳跃当天 12:00 已是 UTC+3。
    {
        astro::ZoneInfo zi = astro::ResolveZoneByName("Africa/Khartoum", 2000, 1, 15, 12, 0, 0.0);
        CHECK(zi.resolved);
        CHECK(approx(zi.zon, -3.0, 1e-3));
    }
    // 8b) 跳跃前（2000-01-14）仍 UTC+2 ⇒ 触发 ResolveCore「标准偏移向东跃迁且
    //     查询落在跃迁之前」分支（zon 取自身偏移、dst=0，不再拆出负 dst -1h）。
    {
        astro::ZoneInfo zi = astro::ResolveZoneByName("Africa/Khartoum", 2000, 1, 14, 12, 0, 0.0);
        CHECK(zi.resolved);
        CHECK(approx(zi.zon, -2.0, 1e-3));
    }

    printf("unit_atlas: all checks passed\n");
    return 0;
}
