// 历史时区解析（IANA tzdata）—— AstrologAsStar 绝对精度对标配套
//
// 背景：引擎 MdytszToJulian() 的 JD = 午夜JD + (tim + zon − dst)/24，
// 其中 zon 西正、dst 为从 local 减去的夏令时增量。原版要求用户显式传入
// zon/dst，对历史盘极易填错（尤其 1900 年前尚无标准时区）。本模块用 IANA
// tzdata（vendor HowardHinnant/date 库 + 捆绑 data/tz 源码包）自动解析：
//   - 1900 年前：各 IANA zone 最早一条 transition 即 LMT（地方平时），
//     自动给出正确偏移，无需任何额外数据；
//   - 标准时区时代：含各国历史 DST/标准时变迁（如 1965 纽约夏时）。
//
// 约定（与引擎严格自洽，见 docs/REFACTOR-ALIGN-PLAN.md §10.2）：
//   total_east   = info.offset / 3600        // 含 DST，东正
//   dst          = info.save  / 3600         // DST 增量（≥0）
//   standard_east= total_east − dst
//   zon          = −standard_east            // 西正，引擎直接消费
// 即 zon − dst = −total_east，与 (tim + zon − dst) 完全吻合。
#pragma once
#include <string>

namespace astro {

struct ZoneInfo {
    std::string iana;     // IANA zone 名（或 "LMT" 回退）
    double zon = 0;       // 西正小时（引擎约定），标准时区偏移
    double dst = 0;       // 夏令时增量小时（total_east − standard_east）
    double lmt = 0;       // 地方平时 LMT 小时（= −lon/15），供参考/回退
    bool   resolved = false; // true=匹配到 IANA zone；false=回退 LMT
    // 本地钟面时间的唯一性（date::local_info::result）：0=unique，1=nonexistent
    // （落在 DST 空隙，该本地时刻不存在，取 choose::earliest），2=ambiguous（回拨
    // 重叠，同一钟面时刻对应两个 UT，取较早者）。历史盘出生时间落在空隙/重叠段时
    // 调时可能本身有误，故显式报出而非静默取值。
    int    disamb = 0;
    double rlat = 0;      // 解析所用的坐标（named zone 取 zone1970.tab，coord 取入参）
    double rlon = 0;
};

// 初始化：定位 data/tz 目录并 date::set_install()。幂等，可重复调用。
// 找不到数据时静默留空（后续查询会抛清晰异常，由调用方捕获）。
void InitTimeZoneData();

// 诊断：返回 set_install 实际目录（空=未部署/未初始化）。
std::string TimeZoneDataPath();

// 按 IANA 名 + 当地民用时解析偏移。
ZoneInfo ResolveZoneByName(const std::string& iana,
                           int y, int m, int d, int hh, int mm, double ss = 0.0);

// 按经纬度 + 当地民用时解析（最近邻匹配 zone1970.tab）。
ZoneInfo ResolveZoneByCoord(double lat, double lon,
                            int y, int m, int d, int hh, int mm, double ss = 0.0);

// 便捷入口：本盘坐标 + 时间 → 应填入引擎的 zon/dst。
// ★ lon 为**引擎口径（西正）**，即 ChartInput.lon（见 core/domain.h）；内部取负
//   转成地理经度（东正）再查 zone1970.tab。与 ResolveZoneByCoord 的 lon 约定相反。
// 等价于 ResolveZoneByCoord(lat, -lon)，但额外给出 nearest zone 名用于诊断。
ZoneInfo ResolveZoneForChart(double lon, double lat,
                             int y, int m, int d, int hh, int mm, double ss = 0.0);

// 把 ZoneInfo 渲染成 --geozone 的多行可读文本。
std::string FormatZoneInfo(const ZoneInfo& zi, double lat, double lon,
                           int y, int m, int d, int hh, int mm, double ss);

} // namespace astro
