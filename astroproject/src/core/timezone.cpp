// 历史时区解析（IANA tzdata）—— 实现见 timezone.h
#include "core/timezone.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <mutex>

#include <date/tz.h>

#include "core/ephemeris.h"   // GetExecutableDirectory()

namespace astro {

namespace {

std::mutex            g_mtx;
std::string           g_tz_dir;          // set_install 实际目录
bool                  g_initialized = false;
std::vector<std::pair<std::string, std::pair<double, double>>> g_zone_tab; // name,(lat,lon)

// 解析 zone1970.tab 的 ±Lat±Lon 坐标（纬度 2 位度、经度 3 位度，后续 MM[SS]）。
// 例：+3114+12128 → (31.2333, 121.4667)；-0000731（经度段）→ (-0.1253)。
bool ParseCoord(const std::string& s, double& lat, double& lon)
{
    if (s.empty()) return false;
    // 找第二个符号：±Lat±Lon 拼接，第二个符号即经度起点
    size_t lonStart = std::string::npos;
    for (size_t i = 1; i < s.size(); ++i)
    {
        if (s[i] == '+' || s[i] == '-') { lonStart = i; break; }
    }
    if (lonStart == std::string::npos) return false;

    auto toDouble = [](const std::string& num, int degLen) -> double {
        // 纬度段恒 2 位度、经度段恒 3 位度；其后 MM[SS]。
        // 例：+12128(经度) → deg=121 min=28；+3114(纬度) → deg=31 min=14。
        int deg = std::stoi(num.substr(0, degLen));
        int min = 0, sec = 0;
        if (num.size() > degLen + 0) min = std::stoi(num.substr(degLen, 2));
        if (num.size() > degLen + 2) sec = std::stoi(num.substr(degLen + 2, 2));
        return (double)deg + (double)min / 60.0 + (double)sec / 3600.0;
    };

    std::string latStr = s.substr(0, lonStart);
    std::string lonStr = s.substr(lonStart);
    // 纬度段符号；纬度 2 位度、经度 3 位度（zone1970.tab 固定格式）
    double latSign = (latStr[0] == '-') ? -1.0 : 1.0;
    double lonSign = (lonStr[0] == '-') ? -1.0 : 1.0;
    lat = latSign * toDouble(latStr.substr(1), 2);
    lon = lonSign * toDouble(lonStr.substr(1), 3);
    return true;
}

// 大圆最近邻（赤道近似即可，区尺度足够）
double Haversine(double lat1, double lon1, double lat2, double lon2)
{
    const double R = 6371.0;
    double p1 = lat1 * M_PI / 180.0, p2 = lat2 * M_PI / 180.0;
    double dp = (lat2 - lat1) * M_PI / 180.0;
    double dl = (lon2 - lon1) * M_PI / 180.0;
    double a = std::sin(dp / 2) * std::sin(dp / 2) +
               std::cos(p1) * std::cos(p2) * std::sin(dl / 2) * std::sin(dl / 2);
    return R * 2.0 * std::atan2(std::sqrt(a), std::sqrt(1 - a));
}

void LoadZoneTable()
{
    g_zone_tab.clear();
    if (g_tz_dir.empty()) return;
    std::string path = g_tz_dir + "/zone1970.tab";
    std::ifstream in(path);
    if (!in) return;
    std::string line;
    while (std::getline(in, line))
    {
        if (line.empty() || line[0] == '#') continue;
        // 列：国家代码\t±Lat±Lon\tZone/Name\t注释...
        std::vector<std::string> cols;
        std::stringstream ss(line);
        std::string field;
        while (std::getline(ss, field, '\t')) cols.push_back(field);
        if (cols.size() < 3) continue;
        double lat = 0, lon = 0;
        if (!ParseCoord(cols[1], lat, lon)) continue;
        g_zone_tab.emplace_back(cols[2], std::make_pair(lat, lon));
    }
}

// 前向声明（定义见下方）
std::string NearestZoneCoord(double lat, double lon, double& rlat, double& rlon);

std::string NearestZone(double lat, double lon)
{
    double rlat = 0, rlon = 0;
    return NearestZoneCoord(lat, lon, rlat, rlon);
}

// 同 NearestZone，但额外返回匹配 zone 在 zone1970.tab 中的参考坐标
// （用于 LMT 时代判定：IANA 在 LMT period 的偏移即该参考经度的 LMT）。
std::string NearestZoneCoord(double lat, double lon, double& rlat, double& rlon)
{
    if (g_zone_tab.empty()) LoadZoneTable();
    double best = 1e18;
    std::string name;
    rlat = 0; rlon = 0;
    for (const auto& e : g_zone_tab)
    {
        double d = Haversine(lat, lon, e.second.first, e.second.second);
        if (d < best) { best = d; name = e.first; rlat = e.second.first; rlon = e.second.second; }
    }
    return name;
}

// 标准时区偏移（东正小时）：取同年 1/15 与 7/15 两个半年的偏移之较小者
// （更偏西 = 标准时；更偏东 = 夏时）。此法对南北半球、无夏时区均稳健，
// 且不依赖 date 库在部分平台下不可靠的 sys_info::save 字段。
double StandardEast(const std::string& iana, int y)
{
    using namespace date;
    using namespace std::chrono;
    auto z = locate_zone(iana);
    auto offAt = [&](unsigned mo, unsigned d) -> double {
        auto lt = local_days{year{y} / month{mo} / day{d}} + hours{12};
        auto zt = make_zoned(z, lt);
        return zt.get_info().offset.count() / 3600.0;
    };
    double jan = offAt(1, 15), jul = offAt(7, 15);
    return std::min(jan, jul);
}

// IANA 自身在该 zone 的 LMT 参考偏移（东正小时）：查询 year 1（LMT period）。
// 用于 LMT 时代判定——若查询年偏移≈此值，说明尚未进入标准时。
double LmtOffsetEast(const std::string& iana)
{
    using namespace date;
    using namespace std::chrono;
    auto z = locate_zone(iana);
    auto lt = local_days{year{1} / January / 1} + hours{12};
    auto zt = make_zoned(z, lt);
    return zt.get_info().offset.count() / 3600.0;
}

// 核心：IANA zone + 当地民用时 → 引擎 zon/dst
//   lonForLmt：本盘实际经度（东正）。LMT 时代用它算精确 LMT（比 zone 参考城市更准，
//             且避开最近邻 zone 误匹配，如北京→平壤）。
ZoneInfo ResolveCore(const std::string& iana, double lonForLmt,
                     int y, int m, int d, int hh, int mm, double ss)
{
    ZoneInfo zi;
    zi.lmt = -lonForLmt / 15.0;   // LMT（西正小时），与引擎 zon 同号

    try
    {
        using namespace date;
        using namespace std::chrono;
        auto z = locate_zone(iana);
        auto lt = local_days{year{y} / month{(unsigned)m} / day{(unsigned)d}} + hours{hh} + minutes{mm} + seconds{(int)std::lround(ss)};
        auto zt = make_zoned(z, lt);
        auto info = zt.get_info();
        double total_east = info.offset.count() / 3600.0;   // 含 DST，东正
        // LMT 时代判定：查询年偏移≈IANA 自身 LMT（year 1）⇒ 尚未进入标准时。
        // 用 IANA 自己的 LMT 而非 tab 参考经度，避开坐标精度噪声，且能正确区分
        // 早期即采用标准时的 zone（如伦敦 1847 起 GMT=0，偏离其 LMT 仅 30s）。
        bool is_lmt_era = true;
        try { is_lmt_era = std::fabs(total_east - LmtOffsetEast(iana)) < 1e-4; }
        catch (...) { is_lmt_era = true; }   // 取不到 LMT 参考则保守按 LMT 时代处理
        if (is_lmt_era)
        {
            zi.zon = -lonForLmt / 15.0;   // 输入经度精确 LMT（西正），引擎直接消费
            zi.dst = 0.0;
        }
        else
        {
            double std_east = StandardEast(iana, y);          // 标准时偏移（东正）
            zi.zon = -std_east;                              // 西正
            zi.dst = total_east - std_east;                  // DST 增量（北/南半正、无夏时=0）
        }
        zi.iana = iana;
        zi.resolved = true;
    }
    catch (...)
    {
        // 兜底：解析失败（如不存在的 zone）回退 LMT
        zi.zon = zi.lmt;
        zi.dst = 0.0;
        zi.iana = "LMT";
        zi.resolved = false;
    }
    return zi;
}

} // anonymous namespace

void InitTimeZoneData()
{
    std::lock_guard<std::mutex> lk(g_mtx);
    if (g_initialized) return;
    g_initialized = true;

    // 候选目录（与 ephemeris 搜索链同源思路）：exe 旁 tz → CWD/tz →
    // 构建树回源 data/tz → 环境变量。任一含 zone1970.tab 即采用。
    char exe[MAX_FILE_NAME + 1] = {0};
    std::string exeDir = (GetExecutableDirectory(exe, sizeof(exe))) ? std::string(exe) : "";
    std::vector<std::string> cands;
    if (!exeDir.empty())
    {
        cands.push_back(exeDir + "/tz");
        cands.push_back(exeDir + "/../tz");
        cands.push_back(exeDir + "/../../data/tz");   // bin/<plat>/<cfg> → 源码 data/tz
    }
    cands.push_back("tz");                             // CWD/tz
    cands.push_back("data/tz");                        // 源码树 CWD
    const char* env = std::getenv("SE_TZDATA");
    if (env && env[0]) cands.insert(cands.begin(), std::string(env));

    for (const auto& c : cands)
    {
        std::ifstream probe(c + "/zone1970.tab");
        if (probe)
        {
            g_tz_dir = c;
            try { date::set_install(c); } catch (...) { /* 离线时跳过映射即可 */ }
            LoadZoneTable();
            return;
        }
    }
}

std::string TimeZoneDataPath() { return g_tz_dir; }

ZoneInfo ResolveZoneByName(const std::string& iana,
                           int y, int m, int d, int hh, int mm, double ss)
{
    InitTimeZoneData();
    // LMT 回退需要经度：用最近邻反查该 zone 的坐标（或 0）
    double lat = 0, lon = 0;
    if (!g_zone_tab.empty())
    {
        for (const auto& e : g_zone_tab)
            if (e.first == iana) { lat = e.second.first; lon = e.second.second; break; }
    }
    ZoneInfo zi = ResolveCore(iana, lon, y, m, d, hh, mm, ss);
    zi.rlat = lat; zi.rlon = lon;
    return zi;
}

ZoneInfo ResolveZoneByCoord(double lat, double lon,
                            int y, int m, int d, int hh, int mm, double ss)
{
    InitTimeZoneData();
    double rlat = 0, rlon = 0;
    std::string name = NearestZoneCoord(lat, lon, rlat, rlon);
    if (name.empty())   // 无数据：纯 LMT
    {
        ZoneInfo zi;
        zi.lmt = -lon / 15.0;
        zi.zon = zi.lmt;
        zi.iana = "LMT";
        zi.rlat = lat; zi.rlon = lon;
        return zi;
    }
    ZoneInfo zi = ResolveCore(name, lon, y, m, d, hh, mm, ss);
    zi.rlat = lat; zi.rlon = lon;
    return zi;
}

ZoneInfo ResolveZoneForChart(double lon, double lat,
                             int y, int m, int d, int hh, int mm, double ss)
{
    // lon/lat 为地理坐标（东正，西负）—— 与引擎 ciCore.lon 约定一致
    return ResolveZoneByCoord(lat, lon, y, m, d, hh, mm, ss);
}

std::string FormatZoneInfo(const ZoneInfo& zi, double lat, double lon,
                           int y, int m, int d, int hh, int mm, double ss)
{
    // 优先用解析得到的坐标（named zone 取 zone1970.tab，coord 取入参），
    // 入参为 0,0 时（纯 named 查询）回退到 zi 内的 rlat/rlon。
    double rlat = (lat != 0.0 || lon != 0.0) ? lat : zi.rlat;
    double rlon = (lat != 0.0 || lon != 0.0) ? lon : zi.rlon;
    auto fmtHMS = [](double h) {
        char buf[32];
        bool neg = h < 0; double a = std::fabs(h);
        int H = (int)a; double frac = (a - H) * 60.0;
        int M = (int)frac; double S = (frac - M) * 60.0;
        std::snprintf(buf, sizeof(buf), "%s%d:%02d:%02d", neg ? "-" : "+",
                      H, M, (int)(S + 0.5));
        return std::string(buf);
    };
    std::ostringstream os;
    os << "tzdata:   " << (g_tz_dir.empty() ? "(NOT DEPLOYED)" : g_tz_dir) << "\n";
    os << "coord:    lat=" << rlat << "  lon=" << rlon << "  (east+, west-)\n";
    os << "nearest:  " << zi.iana << (zi.resolved ? "" : "  [LMT fallback]") << "\n";
    os << "LMT:      " << fmtHMS(-rlon / 15.0) << " h  (=-lon/15)\n";
    os << "standard: " << fmtHMS(zi.zon) << " h  (west+, engine zon)\n";
    os << "DST:      " << fmtHMS(zi.dst) << " h\n";
    os << "effective:" << fmtHMS(zi.zon - zi.dst) << " h  (UT = local + zon - dst)\n";
    os << "=> -qb arg:  zon=" << zi.zon << "  dst=" << zi.dst << "\n";
    return os.str();
}

} // namespace astro
