#ifndef ASTROLOG_LIB_H
#define ASTROLOG_LIB_H

#include "models/chart_data.h"
#include <string>

#ifdef _WIN32
#  ifdef ASTROLOG32_STATIC_LIB
#    define ASTROLOG32_API
#  else
#    ifdef astrolog32_EXPORTS
#      define ASTROLOG32_API __declspec(dllexport)
#    else
#      define ASTROLOG32_API __declspec(dllimport)
#    endif
#  endif
#else
#  define ASTROLOG32_API
#endif

// 解析模式枚举
#define pmMon     1
#define pmDay     2
#define pmYea     3
#define pmTim     4
#define pmDst     5
#define pmZon     6
#define pmLon     7
#define pmLat     8
#define pmObject  9
#define pmAspect  10
#define pmHouseSystem 11
#define pmSign    12
#define pmColor   13
#define pmMonEn   14
#define pmSignEn  15
#define pmObjectEn 16
#define pmWeek    18

/**
 * 星盘输入数据结构体
 */
typedef struct _ChartInput {
	int mon;					/* Month            */
	int day;					/* Day              */
	int yea;					/* Year             */
	double tim;					/* Time in hours    */
	double dst;					/* Daylight offset  */
	double zon;					/* Time zone        */
	double lon;					/* Longitude        */
	double lat;					/* Latitude         */
	double alt;
	wchar_t nam[256];			/* Name for chart   */
	wchar_t loc[256];			/* Name of location */
} ChartInput;

/**
 * 初始化环境
 */

ASTROLOG32_API void initEnv();

/**
 * 解析字符串,返回double类型, pm 为解析模式 使用此文件中的解析模式枚举
 */
ASTROLOG32_API double RParseSz(const char* szEntry, int pm);

/**
 * 对象名解析，等价于原版 NParseSz(sz, pmObjectEn)（astrolog.cpp:49418）。
 * 文法：去首尾空白 → "IC" 特判补空格 → 若长度≥3 按序 0..cObj 与英文短名做
 * 前三字符大小写不敏感匹配（命中返回该对象序号）→ 否则数字回退 atoi（"11"→11）。
 * 返回 0 = 无法解析（原版同语义，0 槽为 Earth 且被视作假值）。
 * 供 CLI/配置层 -R 等对象可见性开关复用。
 */
ASTROLOG32_API int AstroParseObjectName(const char* szEntry);

/**
 * 设置星盘数据
 * @param chartInput - 星盘输入数据
 * @param useInput - 是否使用输入数据，默认为true
 */
ASTROLOG32_API void SetChartData(const int ChartMode,const ChartInput& chartInput, bool useInput = true);

/**
 * 获取星盘结果
 * @return 星盘结果的宽字符串表示
 */
ASTROLOG32_API std::wstring GetMainChartAspect();
ASTROLOG32_API std::wstring GetChartAspectRelation();
ASTROLOG32_API void GetChartResult(CI& ciInput,bool useInput = true);

/* P0.3 — machine-readable chart output for astrolog32-cli.
 * GetChartMachineText() reproduces the original @0203 format (9-decimal
 * positions) so output can be diffed against the original-engine golden
 * samples. GetChartJSON() emits the same data as JSON. */
ASTROLOG32_API void SetSilent(bool silent);
ASTROLOG32_API std::wstring GetChartMachineText(const ChartInput& chartInput);
ASTROLOG32_API std::string GetChartJSON(const ChartInput& chartInput);

/* P2/A8 — 次限推进盘机器文本（@0203 同格式）。natal=本命；tgtMon/Day/Yea/Tim
 * =推进目标日期时刻（地点沿用本命：dst/zon 与本命一致传入）。推进公式与原版
 * rcProgress 一致（is.T = natal_UT + (JDp-natal_UT)/rProgDay，rProgDay=365.24219）。 */
ASTROLOG32_API std::wstring GetProgressedMachineText(const ChartInput& natal,
	int tgtMon, int tgtDay, int tgtYea, const char* tgtTim, double tgtDst, double tgtZon);
ASTROLOG32_API std::string  GetProgressedJSON(const ChartInput& natal,
	int tgtMon, int tgtDay, int tgtYea, const char* tgtTim, double tgtDst, double tgtZon);
/* P2/A8-1 — 行运盘机器文本（rcTransit 镜像，单盘数值 ≡ 目标时刻普通盘）。 */
ASTROLOG32_API std::wstring GetTransitMachineText(const ChartInput& target);
ASTROLOG32_API std::string  GetTransitJSON(const ChartInput& target);
/* P2 分盘族（P2） —— gNavamsa=54 九分盘（D9）机器文本/@0203 与 JSON。
 * 镜像原版 `-9`（us.fNavamsa）：cp0.longitude[0..cObj] 全量做 Navamsa() 映射后
 * 重算宫内位置，再走 @0203 单源写行器 → 与 golden `--o0 ... -9` **逐字节一致**。
 * ★ 语义要点：只映射 longitude[]，不动 cusp_pos[] → IC/5th/6th/Des/8th/9th 六项
 *   在金样中保持不变（原版 @0203 写行器对第 4..9 宫头读 cusp_pos 的遗留 quirk）。
 * ★ 与 --progto 同属「图表变换」：**替换**默认盘（不追加块），盘系沿用引擎默认。 */
ASTROLOG32_API std::wstring GetNavamsaMachineText(const ChartInput& chartInput);
ASTROLOG32_API std::string  GetNavamsaJSON(const ChartInput& chartInput);
/* P2/A11 —— 泛音盘（Harmonic chart，原版 `-x N` / us.nHarmonic）机器文本与 JSON。
 * 变换 = 对 cp0.longitude[0..cObj] **全量**做 Mod(lon × N)（N≥1，默认 1=恒等），
 * **不动 cp0.cusp_pos[]**。N 为经典泛音数（2..30000，如 5=五分盘、7=七分盘、9=九分盘，
 * 与 D9 的 --navamsa 是不同技法：泛音是经度×N 取模，Navamsa 是星座内细分的非线性映射）。
 * ★ 语义要点：@0203 写行器对第 4..9 宫头（IC/5th/6th/Des/8th/9th）读 cp0.cusp_pos[]，
 *   故这六项在泛音盘中**保持不变**（原版遗留 quirk，非缺陷，真金样实证）。
 * ★ 与 --navamsa/--progto 同属「图表变换」：**替换**默认盘（不追加块）。
 * 正确性由**真金样**（原版 `-x N` CLI 直接可达）逐字节对拍锁定。 */
ASTROLOG32_API std::wstring GetHarmonicMachineText(const ChartInput& chartInput, double harmonic);
ASTROLOG32_API std::string  GetHarmonicJSON(const ChartInput& chartInput, double harmonic);
/* P2/A8-2 — 太阳/月亮弧方向机器文本（mode 1=naive 度/年, 2=太阳弧, 4=月亮弧）。 */
ASTROLOG32_API std::wstring GetSolarArcMachineText(const ChartInput& natal,
	int tgtMon, int tgtDay, int tgtYea, const char* tgtTim, int mode,
	double tgtDst, double tgtZon);
ASTROLOG32_API std::string  GetSolarArcJSON(const ChartInput& natal,
	int tgtMon, int tgtDay, int tgtYea, const char* tgtTim, int mode,
	double tgtDst, double tgtZon);
/* P2/A9 — 太阳返照盘机器文本（引擎空间解算 civil 时刻后 cast；地点/时区沿用本命）。 */
ASTROLOG32_API std::wstring GetSolarReturnMachineText(const ChartInput& natal, int year);
ASTROLOG32_API std::string  GetSolarReturnJSON(const ChartInput& natal, int year);
/* P2/A9-1 — 月亮返照盘机器文本（复用 core/returns.cpp 的 LunarReturnJulians 解算，
 * 与太阳返照同机制 JD→civil cast；地点/时区沿用本命）。返回目标**月**首次月亮
 * 返照盘（月内 1~2 次 → 双月返走 LunarReturnJulians 数组，此处取首个；完整枚举
 * 直接调 LunarReturnJulians）。 */
ASTROLOG32_API std::wstring GetLunarReturnMachineText(const ChartInput& natal, int year, int month);
ASTROLOG32_API std::string  GetLunarReturnJSON(const ChartInput& natal, int year, int month);
/* P2/A10-1 — 合成盘（Composite）机器文本/@0203 与 JSON。
 * 双 ChartInput（a=盘1, b=盘2）经 SetChartData 同款 ciTwin 通道注入后镜像原版
 * CastRelation rcComposite 分支（astrolog.cpp:3765-3800）：全体 longitude/latitude/
 * vel/cusp 取两盘 50:50 中点（Ratio()，跨 180° 补 Mod(+360*ratio)），cusp 互补对/
 * ASC 与宫头 >90° 差补 180 校正，宫位按合成宫头落宫。中点=两独立本命盘算术中点，
 * 数值正确性由 unit_composite 恒等断言锁定（A/B==A 恒等 + 全对象中点公式）。 */
ASTROLOG32_API std::wstring GetCompositeMachineText(const ChartInput& chartA,
	const ChartInput& chartB);
ASTROLOG32_API std::string GetCompositeChartJSON(const ChartInput& chartA,
	const ChartInput& chartB);
/* P2/A10-2 — 时空中点（Midpoint / -rm）机器文本/@0203 与 JSON。
 * 双 ChartInput（a=盘1, b=盘2）复用 A10-1 双盘通道，us.nRel=rcMidpoint：时空中点 =
 * 两盘时刻与地理坐标各取 50:50 中点（跨 180° 经度补 Mod(+360*ratio)）后按中点时空
 * 重新 cast（金样路线同 A8/A10 已关，验证走自反/对称/数值锚定）。 */
ASTROLOG32_API std::wstring GetMidpointMachineText(const ChartInput& chartA,
	const ChartInput& chartB);
ASTROLOG32_API std::string GetMidpointChartJSON(const ChartInput& chartA,
	const ChartInput& chartB);
/* P2/A10-3 — 关系网格（Synastry grid）机器文本/@0403 与 JSON。
 * 双 ChartInput（a=盘1=A, b=盘2=B）复用 A10-1/2 双盘通道，us.nRel=rcDual 让 CastRelation
 * 把两盘分别 cast 入 cp1(=A)/cp2(=B)，再 FCreateGridRelation(FALSE) 把全局 grid 填为
 * 「盘A×盘B 交叉相位」（grid->n[i][j]=aspect，i=cp2=B, j=cp1=A）。机器文本每行：
 *   <objA_idx> <asp_abbr> <objB_idx> <lonA> <lonB> <orb_deg> <exact_deg>
 * 对象序号沿用引擎 numbering（0=Earth,1=Sun,2=Moon,...见 s_szObjShortNameEnglish），asp 取
 * tAspectAbbrev（Con/Opp/Squ/Tri/Sex/...）。忽略集同步 ignore2=ignore3=ignore1，使网格只用
 * 单一对象集（默认不纳入恒星）。正确性由 unit_synastry 对称/角度自洽/泄漏 断言锁定。 */
ASTROLOG32_API std::wstring GetSynastryGridMachineText(const ChartInput& chartA,
	const ChartInput& chartB);
ASTROLOG32_API std::string GetSynastryGridJSON(const ChartInput& chartA,
	const ChartInput& chartB);
/* P2/A15 — 日月食表（对齐 golden PrintSolarEclipse / PrintLunarEclipse）。
 * 以盘年份为窗口（Jan 1 00:00 UT 起）循环 swe_sol/lun_eclipse_when_glob 求下一次食的
 * 极大时刻，越年即止（≤10 条）；时刻按盘时区 zon 转本地时（swe_utc_time_zone）。
 * 机器文本：@0503 日食表 / @0504 月食表，每行
 *   <year> <mon> <day> <hour> <min> <type> <jd_ut> <mag> <lon> <lat>
 * type 取英文稳定 token（Total/Annular/AnnularTotal/Partial/Penumbral/NonCentral）；
 * lon/lat = 极大点地理坐标（月食恒 0），mag = 食分（月食 umbral magnitude）。
 * 正确性由 unit_eclipse 锁定：2026 已知食（2 月环食 / 8 月全食 / 3 月全影月食）
 * + 「极大时刻即日月距角极值点」自洽断言。 */
ASTROLOG32_API std::wstring GetSolarEclipseTableText(const ChartInput& chart);
ASTROLOG32_API std::wstring GetLunarEclipseTableText(const ChartInput& chart);
ASTROLOG32_API std::string GetSolarEclipseTableJSON(const ChartInput& chart);
ASTROLOG32_API std::string GetLunarEclipseTableJSON(const ChartInput& chart);
/* P3-A — 行星时段（对齐 golden ChartPlanetaryHours）。机器文本 @0601 + JSON。
 * 计算：今日/昨日/明日日出日落(swe_rise_trans) → 时区校正本地时 → 24 行星时
 * 均分(12 昼 + 12 夜) → PHs[7][24] 主宰表（k=DayOfWeek;if0→7;k--，0=周一..6=周日；
 * PHs 值 p→object(p+1):0=Sun..6=Sat）。默认 Gregorian 日出序。验证走 unit_planetary_hours
 * 的「标准占星事实 + 自洽」oracle（原版行星时表为 GDI 渲染、-os 不落盘，无文本金样）。 */
ASTROLOG32_API std::wstring GetPlanetaryHoursMachineText(const ChartInput& chart);
ASTROLOG32_API std::string  GetPlanetaryHoursJSON(const ChartInput& chart);
/* P3-B — 小限 Profection（对齐 golden newChart.h:1300 ProfectionsInit + :1596
 * calcProfPos + astrolog.cpp:4516 DlgProfection 循环）。机器文本 @0602 + JSON。
 * 计算：offs = Mod((JD_target - JD_natal)/12.17474)（12.17474=365.2421904/30 天/度，
 * 即每年推进 1 星座=30°）；应用时 cusps[1..12]/ASC/MC 各 += offs，**行星不动**
 * （只转宫位/轴——小限的传统含义）；年主星 = 推进 ASC 落座之传统守护星（7 星制）；
 * 月限按 12 步(30.4368492 天)/13 步(28.0955531 天) 等分年推进量。
 * 验证走 unit_profection 的「标准占星事实 + 自洽」oracle（原版小限表由 GUI ListView
 * 填充后经 LVM_GETITEMTEXTW 读取，-os 文本通道不产出该表，无文本金样可对拍）。 */
ASTROLOG32_API std::wstring GetProfectionMachineText(const ChartInput& natal,
	int tgtMon, int tgtDay, int tgtYea, const char* tgtTim,
	double tgtDst, double tgtZon, int monthSteps = 12);
ASTROLOG32_API std::string  GetProfectionJSON(const ChartInput& natal,
	int tgtMon, int tgtDay, int tgtYea, const char* tgtTim,
	double tgtDst, double tgtZon, int monthSteps = 12);
/* P3-D — 法达 Firdaria（对齐 golden newChart.h:4853 Firdaria 类）。机器文本 @0603 + JSON。
 * 计算：昼/夜 sect（swe_rise_trans + 时区校正自判）三套 75 年周期表
 * （Diurnal / Nocturnal-AlBiruni / Nocturnal-Bonatti），主周期 12 段各均分 7 子周期
 * （节点主周期无子周期）。variant=0 即 FD_AUTO（昼→Diurnal / 夜→AlBiruni）。
 * 验证走 unit_firdaria 的「标准占星事实 + 自洽」oracle（原版法达表为 GDI 渲染、
 * -os 不落盘，且无文本金样可对拍；CLI -YY34 双位数开关不可达只能走 oracle）。 */
ASTROLOG32_API std::wstring GetFirdariaMachineText(const ChartInput& natal, int variant = 0);
ASTROLOG32_API std::string  GetFirdariaJSON(const ChartInput& natal, int variant = 0);
/* P0/Biorhythm — 生物节律（对齐 golden astrolog.cpp:3494 RBiorhythm + :748
 * brPhy/brEmo/brInt + :43420 DisplayBiorhythm）。机器文本 @0604 + JSON。
 * 计算：value(cycle) = sin(2π·d/cycle)·100（d=整数存活天数，center=round(目标−出生)，
 * 默认窗口 ±7 天）；三周期 生理=23 情绪=28 智力=33。
 * 验证走 unit_biorhythm 的「标准正弦公式」oracle（原版生物节律为图形渲染、-os 不落盘，
 * 且无文本金样可对拍；CLI -Yb/gBiorhythm=14 开关不可达只能走 oracle）。 */
ASTROLOG32_API std::wstring GetBiorhythmMachineText(const ChartInput& natal,
	const ChartInput& target, int window = 7);
ASTROLOG32_API std::string  GetBiorhythmJSON(const ChartInput& natal,
	const ChartInput& target, int window = 7);

/* P3-C — 十年主星 Decennial（对齐 golden newChart.h:22608 class Decennial
 * + astrolog.cpp:39750 ChartDecennials）。机器文本 @0605 + JSON。
 * 计算：昼/夜 sect（共享 astro::IsDayBirth）取迦勒底序或黄道序，七政年限
 * （Sun19/Moo25/Mer20/Ven8/Mar15/Jup12/Sat30，×30 天/年）；主周期 7 段各固定
 * 推进 3870 天（≈10.6 年，"十年"之由来），每段含 6 子周期（长度 days[0..5]，
 * 行星 objorder[(i+j+1)%7]）→ 共 49 条。planetOrder：0=Chaldean（默认）
 * 1=Zodiacal；startWith 仅黄道序生效（0=自动：昼 Sun / 夜 Moon）。
 * 验证走 unit_decennial 的「标准占星事实 + 自洽」oracle——该表仅菜单
 * cmdDece(41314)→wi.nMode=56 可达，**无 CLI 开关、无原版文本金样**，
 * 只能走 Feathers 自产审批基线（见 include/core/decennial.h 顶部注释）。 */
ASTROLOG32_API std::wstring GetDecennialMachineText(const ChartInput& natal,
	int planetOrder = 0, int startWith = 0);
ASTROLOG32_API std::string  GetDecennialJSON(const ChartInput& natal,
	int planetOrder = 0, int startWith = 0);

/* P3-G — 黄道释放 Zodiacal Releasing（对齐 golden newChart.h:22374 class ZodRelL1
 * + astrolog.cpp:39708 ChartZodRel）。机器文本 @0606 + JSON。
 * 计算：星座年限 planper[12]={15,8,20,25,19,20,8,15,12,30,30,12}（= 星座守护星的
 * 七政年限，Sat30 占 Cap/Aqu、Jup12 占 Sag/Psc、Mar15 占 Ari/Sco、Ven8 占 Tau/Lib、
 * Mer20 占 Gem/Vir、Moo25 占 Cnc、Sun19 占 Leo）；年长 365.25（zregyptian → 360）、
 * zr27cap → planper[9]=27。L1 自 startSign 起共 period 段（默认 6），段长
 * daysperyear×planper[sign]；每段内 L2 按 (daysperyear/12)×planper[signsub]
 * 逐星座细分至覆盖满 L1；L2 回到段首星座时触发一次 LB 并跳对宫。
 * 与 P3-C Decennial 同源复制演化，但**不涉昼夜 sect / 本命七政**（见 core/zodrel.h）。
 * 验证走 unit_zodrel 的「算法自洽 + 标准占星事实」oracle——该表仅菜单
 * cmdZodRel2 → wi.nMode=gZodRel(55) 可达，**无 CLI 开关、无原版文本金样**，
 * 只能走 Feathers 自产审批基线（见 include/core/zodrel.h 顶部注释）。 */
ASTROLOG32_API std::wstring GetZodRelMachineText(const ChartInput& natal,
	int sign = 0, int period = 6, bool egyptian = false, bool cap27 = false);
ASTROLOG32_API std::string  GetZodRelJSON(const ChartInput& natal,
	int sign = 0, int period = 6, bool egyptian = false, bool cap27 = false);

/* P0 — 公历日历（gCalendar=7，golden ChartCalendarMonth/Year）。
 * 原版 `-K` 开关可达 → 走**真·原版金样**而非自产审批基线。
 * GetCalendarMonthText(yea, mon, hiliteMon, hiliteDay)：月历（原版 CLI 不可达，
 * 仅 oracle 单测）；GetCalendarYearText：年历 4×3（对齐 `-K` 输出）。 */
ASTROLOG32_API std::wstring GetCalendarMonthText(int yea, int mon,
	int hiliteMon, int hiliteDay);
ASTROLOG32_API std::wstring GetCalendarYearText(int yea,
	int hiliteMon, int hiliteDay);
ASTROLOG32_API std::string  GetCalendarJSON(int yea, int hiliteMon, int hiliteDay);

/* P0 — 星历表（gEphemeris=10，golden ChartEphemeris）。
 * years=0 → 单月（ci.mon）；years>=1 → 自 ci.yea 起连续 years 年。
 * 原版 `-E` 开关可达 → 走**真·原版金样**。 */
ASTROLOG32_API std::wstring GetEphemerisText(const ChartInput& ci, int years = 0);
ASTROLOG32_API std::string  GetEphemerisJSON(const ChartInput& ci, int years = 0);
/* P1-R — 互容/接纳 Reception（对齐 golden astrolog.cpp:8761 Reception()
 * + rulesT 入庙表 / rulesT2 擢升表）。机器文本 @0607 + JSON。
 * gridIn：传 nullptr = 判定七政全部 21 对（古典"主宰关系"口径，单测用）；
 * 传 CLI FCreateGrid(false) 后的全局 grid = 忠实原版只取**有相位**的星对。
 * 守护/擢升表已收口为 L1 astro::SignTraditionalRuler / astro::SignExaltationRuler
 * （本次新增擢升表，原重构仓缺失）。该表仅 GUI 对话框 IDC_CHECK1 可开，
 * **无 CLI 开关、无原版文本金样** → 走 Feathers 自产 oracle（unit_reception）。 */
ASTROLOG32_API std::wstring GetReceptionMachineText(const ChartInput& natal,
	const GridInfo* gridIn = nullptr);
ASTROLOG32_API std::string  GetReceptionJSON(const ChartInput& natal,
	const GridInfo* gridIn = nullptr);

/* P1-H — 宫主星 House Lords（对齐 golden astrolog.cpp:40325-40344 的**计算核心**，
 * 不含 144 段中文解释文案与 speculum 渲染层）。机器文本 @0608 + JSON。
 * 逐宫输出「宫头落座 → 传统守护星(1..7) → 宫主星所落宫」，并给出命主星
 * （第 1 宫宫主）及其落宫与落宫宫头星座（原版 lifelord[] 索引依据）。
 * proseIndex = 原版 exprastion[lordHouse-1][house-1] 扁平下标（-1 = 原版会 UB）。
 * 该表仅菜单 gHouseLord(57) 可达，**无 CLI 开关、无原版文本金样** → oracle。 */
ASTROLOG32_API std::wstring GetHouseLordMachineText(const ChartInput& natal,
	int houseSys = 'P');
ASTROLOG32_API std::string  GetHouseLordJSON(const ChartInput& natal,
	int houseSys = 'P');

/* P2 分盘族第一片 — 映点 / 反映点 / 十二分盘（对齐 golden newChart.h:3755-3965
 * Antiscion / Antiscia 类）。机器文本 @0609 + JSON。
 * 一次算出三组派生位置：映点（关于 0°Cancer/0°Capricorn 轴镜像）、反映点
 * （映点 +180，关于 0°Aries/0°Libra 轴）、十二分盘（30·sign + 12·星座内度数，
 * ★golden 变体，非经典 12·lon）。对象为 12 星体 + Lot of Fortune + ASC + MC。
 * 三个模式（gAnti=52 / gAnti2=53 / g12parts2=51）在 golden 中**只由 GUI 菜单
 * 命令置位**（cmdShowAntiscia / cmdShowContraAnti / cmdShowDode3），
 * **CLI 不可达、无原版文本金样** → 走 oracle（unit_antiscia）。 */
ASTROLOG32_API std::wstring GetAntisciaMachineText(const ChartInput& natal,
	int houseSys = 'P');
ASTROLOG32_API std::string  GetAntisciaJSON(const ChartInput& natal,
	int houseSys = 'P');

/* P2/轴3 — 原版 -a 相位表机器行（ChartAspect 同装配，字符串版）。
 * 前置：调用方需已 cast 盘并 FCreateGrid(false) 填充全局 grid（同 --grands 路径）。
 * 每行 `<rank>: <obj1>(sign1) <ASP> (sign2)<obj2> | <orb>°<mm>' <app> | <power> |`
 * （rank 自 1、power 降序、orb 弧分取整、app = +/- 或 a/s），供轴3 容许度金样对拍。 */
ASTROLOG32_API std::wstring GetChartAspectMachineText();

/* P2 次级盘型第一片 — 3D 轨道坐标表（对齐 golden astrolog.cpp:40598 ChartOrbit）。
 * 机器文本 @0610 + JSON。
 * 原版该函数**零几何计算**：坐标由算盘阶段（core/ephemeris.cpp:263 SphToRec）已填好的
 * spacex/spacey/spacez 提供，此处只做打印 ⇒ 本仓零新算法。
 * 列：`Body    Angle    X axis    Y axis    Z axis    Length`，数据行
 * `<4字符名>: [%7.3f 黄经] [x] [y] [z] [sqrt(x²+y²+z²)]`，原点 = us.objCenter。
 * 行选忠实照抄 `i<=cLastMoving(42) && !ignore1[i] && FThing(i)`（默认恰 11 对象）。
 * 与 --aspects 同口径：数据取自当前引擎全局态，**不收 ChartInput**，调用前须已算盘。
 * ★ 原版 `-S` 顶层 CLI 可达 ⇒ 取**真·原版金样**（golden `-S -os`，UTF-16LE）。 */
ASTROLOG32_API std::wstring GetOrbitMachineText();
ASTROLOG32_API std::string  GetOrbitJSON();

/* P2 次级盘型第二片：地平方位/高度表（对齐原版 -Z / -Z0）。数据取自当前
 * 引擎全局态（同 GetOrbit*），故不收 ChartInput：调用前须已算盘。
 * `prime` = 原版 -Z0（主垂圈/振幅列）。 */
ASTROLOG32_API std::wstring GetHorizonMachineText(bool prime);
ASTROLOG32_API std::string  GetHorizonJSON(bool prime);

/* P2 次级盘型第三片：Gauquelin 36 扇区表（对齐原版 -l / -l0）。数据取自当前引擎
 * 全局态，故不收 ChartInput：调用前须已算盘。本模块**非纯函数**——内部驱动引擎
 * （默认 192× CastChart）临时改写 cp0/ciCore/ignore1[]/us.*，返回前已还原。
 * `approx` = 原版 -l0（Placidus 近似，不覆写 longitude）。 */
ASTROLOG32_API std::wstring GetSectorMachineText(bool approx);
ASTROLOG32_API std::string  GetSectorJSON(bool approx);

/* P2 次级盘型第四片：中点列表（对齐原版 -m）。数据取自当前引擎全局态（同 --sector 口径），
 * 故不收 ChartInput：调用前须已算盘。输出**仅** @0613 机读块（9 列 TSV：count mid_deg
 * obj1 obj2 sign1 sign2 ret1 ret2 span_arcmin），与原版 -m 人类表的中點黄经/跨度对拍
 * （由 verify_cli 解析 golden 人类表完成）。 */
ASTROLOG32_API std::wstring GetMidpointListMachineText();

/* P2 次级盘型第八片：印度占星 Jyotish（golden gJyotish=41，菜单专属、CLI 不可达
 * → oracle 验收）。数据取自当前引擎全局态（同 --midpoint-list 口径），不收
 * ChartInput：调用前须已算盘。`ordinal` = golden DIVISION_ORD（0..18，19 档
 * 分盘表见 core/jyotish.h）。输出仅 @0618 机读块 / JSON（10 Graha 表，恒为
 * Janma 主盘值，division 仅作元数据）。越界 ordinal → 空行集。 */
ASTROLOG32_API std::wstring GetJyotishMachineText(int ordinal = 0);
ASTROLOG32_API std::string  GetJyotishJSON(int ordinal = 0);

/* P2 次级盘型第五片：行星影响力（对齐原版 -j / -j0）。数据取自当前引擎全局态
 * （同 --sector 口径），不收 ChartInput：调用前须已算盘。
 * ★ 非纯函数 —— 内部调 PlanetPPower()（其内部 CastChart(TRUE)，自行还原全局态），
 *   并临时改写 us.fParallel（返回前还原）。输出 `@0614` 单段机读块（P/PT/S/ST/H/HT
 * /C/CT 行型）。
 * ★★ `-j` / `-j0` 语义（勿凭直觉）：原版 `us.fInfluenceSign` **默认 TRUE**，
 *   `SwitchF` 为取反 ⇒ `-j` = 全表（Part A 行星 + Part B 星座/宫位 + Part C 和谐表）；
 *   `-j0` = **去掉** Part B/C，只出行星表。
 *   `signTables` 对应「是否输出 Part B/C」，即 `-j` ⇒ true、`-j0` ⇒ false。
 * ★ 关系盘（dual/transit/progress/返照）走原版 DualInfluence 段，**本片未移植**：
 *   此时只发 `# unsupported: relationship chart` 标记 + 零数据行，不静默给错数。 */
ASTROLOG32_API std::wstring GetInfluenceMachineText(bool signTables);

/* P2 次级盘型第六片：星体关系图 / Astro-Graph（对齐原版 -L / -L <步长>）。数据取自
 * 当前引擎全局态（同 --sector 口径），故不收 ChartInput：调用前须已算盘。
 * `step` = 原版 `-L <n>` 的纬度步长（`n > 0 && 160 % n == 0`；**实测原版默认 5**，
 * 源码无默认赋值点，只能实测确定）。表体逐字节对齐 golden `-L -os`：表头 27 列
 * （默认 ignore1 + FThing）、短横行、MC/Nadir/Zenith 三线位行、纬度 Asc/Dsc 行。
 * `latitudeCross=true`（原版 `-L0`）⇒ 追加纬度交叉表；**忠实照抄**原版打印解码
 *   `abs(obj2 − (obj2<50?0:100))` 的 `50` 阈值怪癖（cObj=117 下产生幻名，见
 *   core/astrograph.h），故与原版逐字节一致。 */
ASTROLOG32_API std::wstring GetAstrographMachineText(int step, bool latitudeCross = false);
ASTROLOG32_API std::string  GetAstrographJSON(int step, bool latitudeCross = false);

/* P2 次级盘型第七片：日内地平升落搜索（对齐原版 -Zd）。数据取自当前引擎全局态
 * （同 --sector 口径），不收 ChartInput：调用前须已算盘。
 * 算法：把一天按 us.nDivision*4（默认 192）段切分，逐段重算各对象黄经/黄纬，
 * 用 SectorEclToHorizon（= 原版 EclToHorizon，已为 -l 验证）算地平高度/方位，
 * 线性插值找 升(rise)/上中天(culmup)/落(set)/下中天(culmlo)；先按 time 升序、
 * 再按 obj 升序两段插入排序（与原版一致）。
 * ★ 输出 @0616 结构化机器块（规避原版 locale/时区文本）：每行
 *   <objName8> <typeName> <timeMin> <signInt> <retro> <azialtDeg>
 *   - timeMin：自午夜起的分钟数（浮点，含秒）
 *   - signInt：星座索引 1..12（Aries=1）
 *   - retro：sign(RSgn(v1)+RSgn(v2)) ∈ {-1,0,+1}（'[' 逆行 / '<' 驻留 / '(' 顺行，
 *            原版 fRet 符号三态，**不做 /2**）
 *   - azialtDeg：升落=方位角(度)、中天=高度(度)
 * ★ 对象集依赖 ignore1[] 运行时态（含 16 颗恒星）；原版 -Zd 默认不计算恒星 ⇒ 16 颗
 *   恒星重合于黄道 0°（sign=Ari、retro='('），本仓以 chart.cpp 的恒星槽缺省 vel=+1.0
 *   复现。verify_cli 按 (obj 首现序, type) 位置化比对，对象集不符即暴露，绝不给错数据。 */
ASTROLOG32_API std::wstring GetInDayHorizonMachineText(void);
ASTROLOG32_API std::string  GetInDayHorizonJSON(void);

/* P4-A13 主限方向：zodiacal 主限方向至 Asc/MC + terms（PD-1a）。数据取自当前引擎
 * 全局态（同 --astrograph/--inday-horizon 口径），不收 ChartInput。函数内部强制
 * pdparallels=false（不含平行）；pdsecmotion 随 options 默认 TRUE ⇒ 对 Moon 应用
 * Secondary Motion 修正（对齐 golden 默认输出）；不含互行星。行格式逐字节对齐
 * golden `--pd`（PlacidianSemiArc / Ptolemy key），前置 @0617 块标记。 */
ASTROLOG32_API std::wstring GetPrimDirMachineText();

#endif // ASTROLOG_LIB_H
