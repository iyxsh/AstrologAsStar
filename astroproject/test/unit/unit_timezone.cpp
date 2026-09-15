// astrolog32_unit_timezone — IANA tzdata 历史时区解析单测（无 gtest 依赖）
//
// 验证 astro::ResolveZone* 在「引擎 zon 西正 / dst 从 local 减去」约定下，
// 对标准时区时代（含历史 DST）与 1900 年前（LMT 地方平时）均给出正确偏移。
// 数值金样对拍见 test/verify_cli.py；本文件只守 API 与关键偏移。
#include <cstdio>
#include <cmath>
#include <string>
#include "../../include/core/timezone.h"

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
    astro::InitTimeZoneData();

    // 1) 现代标准时区（无 DST）：北京 1958-07-04 12:00 → UTC+8, zon=-8
    {
        astro::ZoneInfo zi = astro::ResolveZoneByName("Asia/Shanghai", 1958, 7, 4, 12, 0, 0.0);
        CHECK(zi.resolved);
        CHECK(approx(zi.zon, -8.0, 1e-3));
        CHECK(approx(zi.dst, 0.0, 1e-3));
    }

    // 2) 历史 DST：纽约 1965-07-01 12:00（EDT, UTC-4）→ zon=+5, dst=+1
    {
        astro::ZoneInfo zi = astro::ResolveZoneByName("America/New_York", 1965, 7, 1, 12, 0, 0.0);
        CHECK(zi.resolved);
        CHECK(approx(zi.zon, 5.0, 1e-3));
        CHECK(approx(zi.dst, 1.0, 1e-3));
    }

    // 3) 标准时区早期（伦敦 1847 即采 GMT）：1850-01-01 → zon≈0
    {
        astro::ZoneInfo zi = astro::ResolveZoneByName("Europe/London", 1850, 1, 1, 12, 0, 0.0);
        CHECK(zi.resolved);
        CHECK(approx(zi.zon, 0.0, 1e-3));
        CHECK(approx(zi.dst, 0.0, 1e-3));
    }

    // 4) 1900 年前 LMT（坐标→最近 zone→LMT 时代判定→用输入经度精确 LMT）：
    //    北京 (39.9, 116.4) 1850。最近邻虽会命中 Asia/Pyongyang（大圆更近），
    //    但 LMT 时代只依赖经度，与 zone 名无关：LMT = -116.4/15 = -7.76h。
    {
        astro::ZoneInfo zi = astro::ResolveZoneByCoord(39.9, 116.4, 1850, 1, 1, 12, 0, 0.0);
        CHECK(zi.resolved);
        CHECK(approx(zi.zon, -7.76, 1e-3));   // 输入经度精确 LMT（非 zone 参考城市）
        CHECK(approx(zi.dst, 0.0, 1e-3));
    }

    // 5) 1900 年前 LMT：纽约 (40.71, -74.0) 1850 → LMT -4:56:02 → zon≈+4.934
    {
        astro::ZoneInfo zi = astro::ResolveZoneByCoord(40.71, -74.0, 1850, 1, 1, 12, 0, 0.0);
        CHECK(zi.resolved);
        CHECK(zi.iana == "America/New_York");
        CHECK(approx(zi.zon, 4.9336, 0.02));
        CHECK(approx(zi.dst, 0.0, 1e-3));
    }

    // 6) 引擎自洽：zon - dst 必须等于 -总偏移（东正）。纽约 1965（EDT, 总偏移-4）
    //    ⇒ zon-dst = +4，即 UT = local + 4（NY 12:00 EDT = UTC 16:00）。
    {
        astro::ZoneInfo zi = astro::ResolveZoneByName("America/New_York", 1965, 7, 1, 12, 0, 0.0);
        CHECK(approx(zi.zon - zi.dst, 4.0, 1e-3));   // = -total_east = +4
    }

    printf("unit_timezone: all checks passed\n");
    return 0;
}
