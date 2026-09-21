#ifndef HORIZON_H
#define HORIZON_H

/* P2 次级盘型第二片 —— 地平方位/高度表（对齐 golden astrolog.cpp:40433
 * ChartHorizon，2026-09-21）。
 *
 * ── 原版实现要点（忠实照抄，勿"修正"）────────────────────────────────
 * 1. 坐标原点：先把每个对象转成**赤道坐标**（黄道 → 赤道），再经
 *    `EquToLocal(tilt = π/2 − 地理纬度)` 转到**地平坐标**。
 * 2. 两个坐标变换宏在 golden 里都不是独立函数（都是 `CoorXform` 的别名）：
 *      #define EclToEqu(Z, L)     CoorXform(Z, L,  is.rObliquity)   // 黄道→赤道
 *      #define EquToLocal(Z, L, T) CoorXform(Z, L, T)              // 赤道→地平
 *    ⇒ 本模块**零新算法**，直接用本仓既有 `CoorXform`（utils.cpp:286，与原版
 *      逐字节相同）。
 *    ★ 注意：`core/antiscia.cpp` 里那份 `static EclToEqu(lon,lat,obl,ra,decl)`
 *      是 **swe_cotrans 版、签名与语义都不同**，与本处无关，**不要**合并——
 *      旧认知「需提升 antiscia 的 static EclToEqu 为 L1 共享」是**误判**。
 * 3. `Tropical(deg) = deg − is.rSid + us.rSiderealCorrection`（默认全 0）。
 * 4. 极区 MC 翻转：`if (PolarMCflip && hRevers) lonMC = Mod(lonz[oMC] + π)`。
 *    原版此处对**弧度**调 `Mod`（Mod 按 360 度设计）——由于 Mod(x) 对
 *    x ∈ [0,360) 恒等返回，该翻转实际是「+π 不回绕」的怪癖；默认
 *    PolarMCflip=0 时不进此支。本实现照抄 `Mod(lonz[oMC] + rPi)`。
 * 5. `if (!fEquator) EquToLocal(...)`：golden 的**裸全局** `fEquator`
 *    （astrolog.cpp:2089，与 `us.fEquator` 是两个不同变量）**全仓唯一赋值点
 *    即定义处**，恒 0 ⇒ 恒走 EquToLocal。本模块读同名全局，不写死。
 * 6. `fNESW`（golden astrolog.cpp:2091，恒 0，仅 GUI 可改）决定方位角是否
 *    打印"90 − azi"并在矢量括号里用 n/s/e/w（否则同用 n/s/e/w，但角度打印
 *    原始 azi）。CLI 不可达 ⇒ 恒走 else 支。本模块以参数暴露，调用方传 false。
 *
 * ── 行选条件（与 -S 轨道盘**不同**，勿混用）──────────────────────────
 * 原版打印循环**只判 `ignore[i]`**，**没有** `!FThing(i)` 过滤
 * （源码里那句被注释掉了：`if (ignore[i] # || !FThing(i) # )`）⇒
 * `oFor(19)`、`oAsc(22)`、`oMC(31)` 等 FThing 为假的对象**照样出现**。
 * 默认态恰好选出 **14 行**：Sun..Pluto(1..10) + oNoNode(16) + oFor(19)
 * + oAsc(22) + oMC(31)。（对比 -S 只有 11 行，因 -S 判了 FThing。）
 *
 * 对象枚举顺序 = `for (k = 1; k <= tot; k++)  i = (k <= cLastMoving) ? k
 * : cLastMoving + starname[k − cLastMoving]`，其中 `tot = us.nStar ? cObj
 * : cLastMoving`（默认 us.nStar=0 ⇒ tot = cLastMoving = 42）。
 *
 * ── 可达性（2026-09-21 实测定论，接 -S）────────────────────────────
 * `case 'Z': SwitchF(us.fHorizon)` 在**顶层 CLI switch**（astrolog.cpp:22008
 * 区块）⇒ **CLI 可达** ⇒ **真·原版金样**（golden exe `-Z -os <file>`）。
 * 变异体：`-Z0` → `SwitchF(us.fPrimeVert)`（改打「振幅 / 主垂圈」列）；
 * `-Zd` → `fHorizonSearch`（日内地平搜索，另属独立大特性，本片不含）。
 *
 * ── 输出形态（原版 -Z，UTF-16LE 落盘）────────────────────────────────
 *      Body    Altitude Azimuth  Azi. Vector    Sun Vector    Moon Vector
 *      Sun     : +72°37' 283°42' (1.00s 0.24e) [   0.0   0.0] [-131.5-117.0]
 * 表头 = `sHorizonHdr2`(8 个 %s 全空串) 与 `sVector`("Sun Vector…") 首尾相接
 * 成**一行**（前者无 \n）。两串原文（resources_en.rc）：
 *      sHorizonHdr  = "Body   %s%sAmplitude%s %s%sPrm-Vrt%s%s  Azi. Vector%s    "
 *      sHorizonHdr2 = "Body    %s%sAltitude%s %s%sAzimuth%s%s  Azi. Vector%s    "
 *      sVector      = "%s Vector%s%s    Moon Vector\n"
 * `%s` 即 `szFormat`：`is.fSeconds ? " " : ""`（-b0 打开时插入空格）。
 */

#include "../astrolog_lib.h"
#include <vector>
#include <string>

struct HorizonRow {
	int    obj;       /* 对象号（objects_t 枚举） */
	double alt;       /* 高度（度，PrintAltitude/SzAltitude 的输入） */
	double azi;       /* 方位（度，SzDegree 的输入） */
	double vy;        /* 方位矢量第 1 分量（1.0 或 |sx/sy|） */
	double vx;        /* 方位矢量第 2 分量（1.0 或 |sy/sx|） */
	wchar_t vyDir;    /* 's'/'n'（prime 模式为 'u'/'d'） */
	wchar_t vxDir;    /* 'e' 或 'w' */
	double dSunAzi;   /* 相对太阳：方位差（度，已按 ±180 折返） */
	double dSunAlt;   /* 相对太阳：高度差（度） */
	double dMooAzi;   /* 相对月亮：方位差（度） */
	double dMooAlt;   /* 相对月亮：高度差（度） */
};

struct HorizonResult {
	bool  prime;                 /* us.fPrimeVert（-Z0） */
	bool  nesw;                  /* fNESW（CLI 恒 false） */
	int   center;                /* us.objCenter（决定 "Sun"/"Earth" 字样） */
	std::vector<HorizonRow> rows;/* 按 k 序（= 对象号升序，含 For/Asc/MC） */
};

/* 计算参数（全部可注入 ⇒ oracle 单测不依赖引擎全局态）。 */
struct HorizonParams {
	double geoLonDeg;   /* 地理经度（**已 DegMin2DecDeg 的十进制度**，西正，同 CLI） */
	double geoLatDeg;   /* 地理纬度（**已 DegMin2DecDeg**，北正）
	                     * ★ ciMain.lon/lat 存的是 **DegMin 编码**（整数=度、小数×100=分，
	                     *   如 39:54 ⇒ 39.54）；调用方必须先 DegMin2DecDeg（golden 亦如此）。 */
	double obliquityRad;/* is.rObliquity（弧度） */
	double sidOffsetDeg;/* is.rSid（度） */
	double sidCorrDeg;  /* us.rSiderealCorrection（度） */
	bool   useEquator;  /* us.fEquator：为真则输入已是赤道坐标，跳过 EclToEqu */
	bool   prime;       /* us.fPrimeVert（-Z0） */
	bool   nesw;        /* fNESW（恒 false） */
	bool   equatorLocal;/* golden 裸全局 fEquator（恒 0）⇒ 恒做地平变换 */
	bool   mcFlip;      /* PolarMCflip && hRevers */
	int    center;      /* us.objCenter */
};

/* ── 纯函数核心 ───────────────────────────────────────────────────────
 *   objs        : 要输出的对象号表（调用方已按 ignore1[] 过滤，**不**再判 FThing）
 *   nObj        : objs 长度
 *   lons/lats   : 黄经/黄纬表（按对象号索引，度）。函数会额外读取
 *                 oSun(1)/oMoo(2)/oMC(31) 以支撑矢量块与 MC 参考。
 *   任一指为 nullptr 或 nObj <= 0 ⇒ 返回空 rows（防越界）。 */
HorizonResult ComputeHorizon(const int* objs, int nObj,
	const double* lons, const double* lats, const HorizonParams& p);

/* 对象号 → 8 字符定宽名（tObjName 前 8 字符，不足补空格）＝原版 `%-8.8s`。
 * 越界 ⇒ 全空格。按**实长**填充，绝不越界读串尾（见 SKILL §4.19）。 */
void HorizonObjName8(int obj, wchar_t out[9]);

/* ── 公开 API（实现于 src/core/horizon.cpp；声明亦见 astrolog_lib.h）──
 * 数据取自当前引擎全局态（同 --orbit／GetChartAspectMachineText 口径），
 * 故**不收 ChartInput**：调用前须已算盘（cp0 + ciMain + is 就绪）。
 * `prime` = 原版 `-Z0` 开关（改打 Amplitude/Prm-Vrt 列）；与引擎的
 * us.fPrimeVert 取**或**（任一为真即主垂圈模式）。 */
std::wstring GetHorizonMachineText(bool prime);
std::string  GetHorizonJSON(bool prime);

#endif // HORIZON_H
