// 城市 Atlas（golden 原版内建表移植）—— 声明与数据溯源见 core/atlas.h
#include "core/atlas.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <mutex>
#include <sstream>
#include <string>
#include <vector>

#include "core/ephemeris.h"   // GetExecutableDirectory()

namespace astro {

namespace {

std::mutex                        g_mtx;
std::string                       g_atlas_dir;
bool                              g_loaded = false;
std::vector<CityEntry>            g_cities;
std::map<std::string, std::string> g_regions;   // key = "<scope>\t<小写码>"

std::string Lower(const std::string& s)
{
    std::string r = s;
    for (char& c : r) c = (char)std::tolower((unsigned char)c);
    return r;
}

// 去掉行尾的 \r\n 与空白（数据为 LF 文件，但 Windows 检出可能带 CR）
std::string Chomp(const std::string& s)
{
    size_t n = s.size();
    while (n > 0 && (s[n - 1] == '\r' || s[n - 1] == '\n' ||
                     s[n - 1] == ' '  || s[n - 1] == '\t'))
        --n;
    return s.substr(0, n);
}

std::vector<std::string> SplitTab(const std::string& s)
{
    std::vector<std::string> out;
    size_t p = 0;
    for (;;)
    {
        size_t q = s.find('\t', p);
        if (q == std::string::npos) { out.push_back(s.substr(p)); break; }
        out.push_back(s.substr(p, q - p));
        p = q + 1;
    }
    return out;
}

std::string LookupRegion(const std::string& scope, const std::string& code)
{
    std::map<std::string, std::string>::const_iterator it =
        g_regions.find(scope + "\t" + Lower(code));
    return it == g_regions.end() ? std::string() : it->second;
}

// 大圆距离（km）
double Haversine(double lat1, double lon1, double lat2, double lon2)
{
    const double R = 6371.0088, D2R = 3.14159265358979323846 / 180.0;
    double dlat = (lat2 - lat1) * D2R, dlon = (lon2 - lon1) * D2R;
    double a = std::sin(dlat / 2) * std::sin(dlat / 2) +
               std::cos(lat1 * D2R) * std::cos(lat2 * D2R) *
               std::sin(dlon / 2) * std::sin(dlon / 2);
    return 2.0 * R * std::asin(std::min(1.0, std::sqrt(a)));
}

} // anonymous namespace

void LoadAtlas()
{
    std::lock_guard<std::mutex> lk(g_mtx);
    if (g_loaded) return;
    g_loaded = true;

    // 目录搜索链与 timezone 同源：exe 旁 atlas → exe/../atlas →
    // 构建树回源 data/atlas → CWD/atlas → data/atlas → 环境变量（最高优先）。
    char exe[MAX_FILE_NAME + 1] = {0};
    std::string exeDir = (GetExecutableDirectory(exe, sizeof(exe))) ? std::string(exe) : "";
    std::vector<std::string> cands;
    if (!exeDir.empty())
    {
        cands.push_back(exeDir + "/atlas");
        cands.push_back(exeDir + "/../atlas");
        cands.push_back(exeDir + "/../../data/atlas");
    }
    cands.push_back("atlas");
    cands.push_back("data/atlas");
    const char* env = std::getenv("ASTRO_ATLAS_DIR");
    if (env && env[0]) cands.insert(cands.begin(), std::string(env));

    for (size_t i = 0; i < cands.size(); ++i)
    {
        std::ifstream probe(cands[i] + "/atlas.txt");
        if (probe) { g_atlas_dir = cands[i]; break; }
    }
    if (g_atlas_dir.empty()) return;   // 未部署：静默留空，查询返回空结果

    // 区域名表（渲染城市行时要用，先载）
    {
        std::ifstream in(g_atlas_dir + "/regions.txt");
        std::string line;
        while (std::getline(in, line))
        {
            if (line.empty() || line[0] == '#') continue;
            std::vector<std::string> f = SplitTab(line);
            if (f.size() < 3) continue;
            g_regions[Lower(f[0]) + "\t" + Lower(f[1])] = Chomp(f[2]);
        }
    }

    // 城市表。zone 名只出现在每个 zone 连续段首行，其余继承上一行
    // —— 复刻原版 FLoadAtlas() 的 `if (*pch < ' ') j = pae[-1].izn;` 语义
    //    （含「第 5 字段为空串」亦视为继承）。
    {
        std::ifstream in(g_atlas_dir + "/atlas.txt");
        std::string line, cur_zone;
        while (std::getline(in, line))
        {
            if (line.empty() || line[0] == '#') continue;
            std::vector<std::string> f = SplitTab(line);
            if (f.size() < 4) continue;
            CityEntry e;
            e.lon  = std::atof(f[0].c_str());   // 西正（与 ChartInput.lon 同号）
            e.lat  = std::atof(f[1].c_str());
            e.cc   = Chomp(f[2]);
            e.name = Chomp(f[3]);
            if (f.size() >= 5 && !Chomp(f[4]).empty()) cur_zone = Chomp(f[4]);
            e.zone = cur_zone;
            g_cities.push_back(e);
        }
    }
}

std::string AtlasDataPath() { return g_atlas_dir; }

std::size_t AtlasEntryCount() { LoadAtlas(); return g_cities.size(); }

std::string RegionName(const CityEntry& e)
{
    LoadAtlas();
    if (e.cc.size() != 2) return e.cc;
    if (e.cc[0] >= 'A' && e.cc[0] <= 'Z')          // 大写 = 国家/地区码
    {
        std::string n = LookupRegion("country", e.cc);
        return n.empty() ? e.cc : n;
    }
    // 小写 = 美国州或加拿大省码。两表码集不相交（AK..WY vs AB,BC,MB,NB,NL,NS,
    // NT,NU,ON,PE,QC,SK,YT），故可无歧义判定。
    std::string us = LookupRegion("usstate", e.cc);
    if (!us.empty()) return "USA, " + us;
    std::string ca = LookupRegion("caprov", e.cc);
    if (!ca.empty()) return "Canada, " + ca;
    return e.cc;
}

std::vector<CityEntry> FindCity(const std::string& query, std::size_t maxN)
{
    LoadAtlas();
    std::vector<CityEntry> out;
    if (query.empty() || maxN == 0) return out;

    std::string q = Lower(Chomp(query));
    for (int tier = 0; tier < 3; ++tier)          // 0=相等 1=前缀 2=子串
    {
        for (size_t i = 0; i < g_cities.size() && out.size() < maxN; ++i)
        {
            std::string n = Lower(g_cities[i].name);
            bool hit = (tier == 0) ? (n == q)
                     : (tier == 1) ? (n.size() >= q.size() && n.compare(0, q.size(), q) == 0)
                                   : (n.find(q) != std::string::npos);
            if (hit) out.push_back(g_cities[i]);
        }
    }
    return out;
}

bool FindCityExact(const std::string& name, CityEntry& out)
{
    LoadAtlas();
    std::string q = Lower(Chomp(name));
    for (size_t i = 0; i < g_cities.size(); ++i)
        if (Lower(g_cities[i].name) == q) { out = g_cities[i]; return true; }
    return false;
}

bool NearestCity(double lat, double lonEast, CityEntry& out, double* distKm)
{
    LoadAtlas();
    if (g_cities.empty()) return false;
    double best = 1e18;
    size_t bestI = 0;
    for (size_t i = 0; i < g_cities.size(); ++i)
    {
        double d = Haversine(lat, lonEast, g_cities[i].lat, -g_cities[i].lon);
        if (d < best) { best = d; bestI = i; }
    }
    out = g_cities[bestI];
    if (distKm) *distKm = best;
    return true;
}

ZoneInfo ResolveZoneByCity(double lonEast, double lat,
                           int y, int m, int d, int hh, int mm, double ss,
                           CityEntry* hit)
{
    ZoneInfo zi;
    CityEntry c;
    if (!NearestCity(lat, lonEast, c))   // atlas 未部署 → 交给调用方回退
        return zi;
    if (hit) *hit = c;
    if (c.zone.empty()) return zi;
    // 交给 timezone 模块按时段解析（LMT 时代仍用输入经度，标准时代用 zone 标准偏移）
    zi = ResolveZoneByName(c.zone, y, m, d, hh, mm, ss);
    return zi;
}

ZoneInfo ResolveZoneForChartAuto(double lonWest, double lat,
                                 int y, int m, int d, int hh, int mm, double ss,
                                 CityEntry* hit)
{
    // 引擎口径（西正）→ 地理经度（东正），与 ResolveZoneForChart 同约定
    ZoneInfo zi = ResolveZoneByCity(-lonWest, lat, y, m, d, hh, mm, ss, hit);
    if (zi.resolved) return zi;
    // 回退：zone1970.tab 代表点路径（atlas 未部署 / 命中城市无 zone）
    return ResolveZoneForChart(lonWest, lat, y, m, d, hh, mm, ss);
}

std::string FormatCityInfo(const CityEntry& e, const ZoneInfo* zi)
{
    std::ostringstream os;
    os << "city:     " << e.name << "\n";
    os << "region:   " << RegionName(e) << "  (code=" << e.cc << ")\n";
    // 表内 lon 为西正；展示统一用东正（与 --geozone 的 coord 行一致）
    os << "coord:    lat=" << e.lat << "  lon=" << -e.lon << "  (east+, west-)\n";
    os << "zone:     " << (e.zone.empty() ? "(inherit none)" : e.zone) << "\n";
    // 嵌入时区块时传入本城市坐标（东正），使块内 coord 行与上面的 city 一致
    if (zi) os << FormatZoneInfo(*zi, e.lat, -e.lon, 0, 0, 0, 0, 0, 0.0);
    os << "=> city arg:  lon=" << e.lon << "  lat=" << e.lat
       << "  zone=" << e.zone << "\n";
    return os.str();
}

} // namespace astro
