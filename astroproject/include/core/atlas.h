// 城市 Atlas（golden 原版内建表移植）—— 实现见 src/core/atlas.cpp
//
// 背景：原版 Astrolog 把一张 26707 条的「城市 → 经纬度 + IANA 时区」表**编译进
// 二进制**（src/atlas.h 的 wchar_t atlas[26733][74]），仅由 GUI 的城市搜索对话框
// 消费；控制台变体有 -YY0 可装载却无任何开关能输出，故**不可作金样对拍**，
// 本模块属 oracle 级特性（判据见 REFACTOR-ALIGN-PLAN.md 的「金样可达性铁律」）。
//
// 数据：scripts/extract-atlas.py 从 golden src/atlas.h 逐字抽取到 data/atlas/，
// 与原版表内容一致（含原版的「zone 名只写在该 zone 连续段首行、其余继承」压缩）。
//
// 字段约定（与引擎 ChartInput 一致，可直接赋值、无需换号）：
//   lon 西正小数度（北京 116.4E 记作 -116.4）；lat 北正小数度。
#pragma once
#include <cstddef>
#include <string>
#include <vector>

#include "core/timezone.h"

namespace astro {

struct CityEntry {
    double      lon = 0;   // 西正小数度（= 引擎 ChartInput.lon 约定）
    double      lat = 0;   // 北正小数度
    std::string cc;        // 区域码：首字母大写=国家/地区（原版 rgcnew）；
                           //         小写=美国州（rgcnus）或加拿大省（rgcnca）
    std::string name;      // 城市名（原版表内含中文条目，如「北京」「天安门」）
    std::string zone;      // IANA zone 名（已按原版继承规则展开，无继承者留空）
};

// 载入 data/atlas/（幂等）。目录搜索链与 timezone 同源：
//   exe/atlas → exe/../atlas → exe/../../data/atlas → CWD/atlas → data/atlas
//   → 环境变量 ASTRO_ATLAS_DIR
// 找不到数据时静默留空（查询返回空结果，不抛异常）。
void LoadAtlas();

// 诊断：实际载入目录（空 = 未部署/未初始化）。
std::string AtlasDataPath();

// 已载入城市条数（0 = 未载入）。
std::size_t AtlasEntryCount();

// 区域显示名（SzCity 语义）：国家码 → 国家全名（如 "China"）；
// 州/省码 → "USA, New York" / "Canada, Ontario"。查不到返回原码。
std::string RegionName(const CityEntry& e);

// 按名检索，大小写不敏感，支持子串。按相关度排序后返回至多 maxN 条：
//   ① 完全相等 ② 前缀匹配 ③ 子串匹配；同档内保持原版表序。
std::vector<CityEntry> FindCity(const std::string& query, std::size_t maxN = 10);

// 精确查名（大小写不敏感；完全相等），供 --autocity 单值定位。
bool FindCityExact(const std::string& name, CityEntry& out);

// 最近邻城市：lonEast 为**东正**地理经度（与 ResolveZoneByCoord 一致）。
// 用于以「城市表 26707 点」替代 zone1970.tab 的 403 个代表点做 zone 判定
// —— 代表点太稀会挑错邻国时区（真实翻车：北京 (39.9,116.4) 到 Asia/Pyongyang
// 806km < 到 Asia/Shanghai 1042km，于是 2000 年的北京盘被推成 UTC+9）。
// atlas 未载入返回 false。
bool NearestCity(double lat, double lonEast, CityEntry& out, double* distKm = 0);

// 用城市表最近邻定位 IANA zone，再交由 timezone 模块按时段解析 zon/dst。
// lonEast 为**东正**地理经度。返回 resolved=false 表示 atlas 未载入或该城市
// 无 zone（调用方应回退 ResolveZoneByCoord 的 zone1970.tab 路径）。
ZoneInfo ResolveZoneByCity(double lonEast, double lat,
                           int y, int m, int d, int hh, int mm, double ss,
                           CityEntry* hit = 0);

// 最高精度入口：给**引擎口径**的 lon（西正，= ChartInput.lon）+ lat，返回 zon/dst。
// 策略：优先 city 表（26707 点）最近邻；表未部署或命中城市无 zone 时，自动退回
// zone1970.tab 的 403 代表点路径（ResolveZoneForChart）。调用方无需关心数据源，
// 也不需自己写「先 atlas 再回退」的两段式（CLI 的两盘都走它）。
//   hit 非空时回填命中的城市（走了回退路径时保持原值）。
ZoneInfo ResolveZoneForChartAuto(double lonWest, double lat,
                                 int y, int m, int d, int hh, int mm, double ss = 0.0,
                                 CityEntry* hit = 0);

// 把一条城市记录渲染成 --city 的可读块 + 机器可解析锚点。
//   zi 非空时追加时区块（由调用方按查询时间解析后传入）。
std::string FormatCityInfo(const CityEntry& e, const ZoneInfo* zi);

} // namespace astro
