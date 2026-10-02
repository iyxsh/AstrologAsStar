#ifndef JYOTISH_H
#define JYOTISH_H

/* P2 次级盘型第八片 —— 印度占星 Jyotish（golden gJyotish=41，@0618）
 * 对齐 golden astrolog.cpp:33626 DisplayJyotish（文本出口）+
 * :60128-60170 posio 填充（东/北/南盘三分支各一份，本仓收敛为单源）。
 * 2026-10-02。
 *
 * ── 收窄式侦察定论（2026-10-02，三问法）────────────────────────────
 * 1) 引擎在哪？无独立类/文件，散在 astrolog.cpp：计算核心 = posio[10] 填充
 *    （绘制分支内）+ DisplayJyotish 文本表。核心 ~60 行。
 * 2) 有文本出口吗？有（PrintSzW 通道，10 行 Graha×Rashi×Nakshatra 表）
 *    → 可移植。
 * 3) CLI 可达吗？不可达 —— us.fJyotish 的置位点全在 ProcessState()
 *    switch(wi.nMode) case gJyotish(23890) 与 GUI 菜单（cmdDashas 等），
 *    无任何顶层 CLI 开关 → 走 Feathers 自产审批基线 + oracle 单测兜底。
 *
 * ── 算法（忠实移植，怪癖照抄勿"修正"）──────────────────────────────
 * 1) 10 Graha 映射（posio 槽位 ← cp0 对象号）：
 *      slot 0 Lagna    = cp[oAsc]
 *      slot 1 Surya    = cp[oSun=1]
 *      slot 2 Chandra  = cp[oMoo=2]
 *      slot 3 Mangala  = cp[oMar=5]   ← 原版先 for ii=1..7 直拷再重排
 *      slot 4 Budha    = cp[oMer=3]     覆盖 3..6 四个槽位（古典七政序
 *      slot 5 Gulu     = cp[oJup=6]     Sun Moon Mars Mercury Jupiter
 *      slot 6 Shukra   = cp[oVen=4]     Venus Saturn），ret 同步重排
 *      slot 7 Shani    = cp[oSat=7]
 *      slot 8 Rahu     = cp[oNoNode=16] ★ oNoNode/oSoNode = North/South
 *      slot 9 Ketu     = cp[oSoNode=17]   Node（golden astrolog.cpp:57906
 *      注释 "i==16 // north node" / "i==17 // south node" 实证），二者严格
 *      对冲 180°，Rahu/Ketu 语义自洽（初判「mean+true 混用」系误读，已订正）。
 * 2) 逆行 retr[ii] = cp.vel_longitude[ii] < 0（slot 0 无速度概念，恒 false）。
 *    显示标记（照抄 golden 33880-33890 的三态）：
 *      slot<8 && ret  → "R "
 *      slot>=8 && !ret → "D "   ★ 反转怪癖：Rahu/Ketu「不逆才显示 D」，
 *      其余            → "  "     而交点 vel 恒 <0 ⇒ 实际恒走 "  " 分支。
 * 3) 文本表读 **posio 原始值（Janma 主盘）** —— 分盘 DIVISION 只影响
 *    golden 绘制盘面（fmod(pos*DIVISION,360) 在绘制循环里）与标题分盘名，
 *    DisplayJyotish 的 Graha 表**不做**分盘变换。⇒ 本仓 @0618 块的
 *    lon 列恒为主盘黄经，division 只作元数据输出。
 * 4) 显示舍入（照抄 golden 33900 + 本仓 astrolog.cpp:930 同款）：
 *      deg  = Mod(d + (is.fSeconds ? 0.5/3600 : 0.5/60));
 *      sign = (int)deg / 30;  d1 = (int)deg - sign*30;  m = (int)(RFract(deg)*60);
 *    Nakshatra 索引用**原始 d**（未加舍入）：(int)(d*3/40) = d/13°20'，
 *    27 宿每宿 13°20'，d∈[0,360)。
 * 5) 19 档分盘表（golden astrolog.cpp:521）：
 *      divs[19] = {1,2,3,4,7,9,10,12,16,20,24,27,30,40,45,60,1,1,1}
 *      对应 Janma/Hora/Drekkana/Chaturthamsha/Saptamsha/Navamsha/Dasamsha/
 *      Dvadasamsha/Shodasamsha/Vimshamsha/Siddhamsha/Bhamsha/Trimshamsha/
 *      Khavedamsha/Akshvedamsha/Shashtiamsha/Chalit/ChandraLagna/SuryaLagna。
 *    ★ 简化分盘（乘 DIVISION mod 360），非 Parashari 变规则 —— 忠实照抄。
 * 6) Jyotish 模式在原版默认恒星制 Lahiri（us.fSidereal=TRUE + IsLahiri），
 *    但文本表直接读 cp0.longitude（CastChart 已按全局 fSidereal 处理）。
 *    本仓 ayanamsha 表族未落地（options.h 字段已留）→ 本片按本仓引擎
 *    当前坐标框架（回归制）输出，与 golden console 默认（fSidereal=FALSE）
 *    的表值语义等价；恒星制接入后本模块零改动（只取决于 cp0）。
 *
 * ── 不移植（GUI 绘制层，无文本价值）────────────────────────────────
 * 东/北/南印度盘 GDI 绘制（XChartIndian + 60xxx 画盘段）、sortj()（黄经
 * 冒泡排序，仅盘面绘制序）、grahaCntInHouse()（宫内计数，仅绘制）、
 * PrintJyotishInfo()（DrawPrint 版信息头，与 DisplayJyotish 头部段重复）、
 * DisplayJyotish 的信息头段（分盘名分支除外——它进 @0618 元数据）。
 *
 * ── 输出 ──────────────────────────────────────────────────────────
 * GetJyotishMachineText(ordinal) 仅返回 @0618 机读块（TSV 10 行）：
 *   slot name lon rashi_idx rashi_name deg_in_sign arcmin ret nak_idx nak_name
 * GetJyotishJSON(ordinal) 返回 {"jyotish":{"ordinal","division","name",
 *   "grahas":[{slot,name,lon,rashiIndex,rashi,degInSign,arcmin,retro,
 *   nakshatraIndex,nakshatra},...]}}。
 * 非法 ordinal（<0 或 >18）→ 空行集 + valid=false（合法输入行为不变，
 * 防御性返回空，不崩）。
 */

#include "../astrolog_lib.h"  /* ASTROLOG32_API */
#include <string>

struct JyotishGraha
{
	int    slot;      /* 0..9：Lagna..Ketu */
	double lon;       /* 主盘黄经（cp0 原始值，度 [0,360)） */
	int    ret;       /* 1 = vel<0（逆行）；0 = 顺/无速度（slot 0 恒 0） */
	int    rashiIndex;    /* 0..11 */
	int    degInSign;     /* 显示舍入后的整度（0..29） */
	int    arcmin;        /* 显示舍入后的分（0..59） */
	int    nakshatraIndex;/* 0..26（原始 d/13°20' 截断） */
};

struct JyotishResult
{
	bool   valid;        /* ordinal 合法且已取得 10 行 */
	int    ordinal;      /* 0..18（调用方传入） */
	int    division;     /* divs[ordinal] */
	const wchar_t* ordinalName;
	JyotishGraha grahas[10];
};

/* 读全局 cp0（同 --midpoint-list 口径：纯读取，零副作用，不驱动引擎）。
 * ordinal = golden DIVISION_ORD（0..18），越界 → valid=false。 */
JyotishResult ComputeJyotish(int ordinal);

#endif /* JYOTISH_H */
