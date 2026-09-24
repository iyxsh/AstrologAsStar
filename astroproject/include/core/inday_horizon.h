/* ───────────────────────────────────────────────────────────────────────────
 * inday_horizon.h — P2 第七片 `-Zd` 日内地平升落搜索（星体关系图家族最后一型）
 *
 * 单一事实源（移植自 golden astrolog.cpp:44347 ChartInDayHorizon，零新算法）：
 *
 * ① 数据源：引擎当前 chart 状态（ciMain / is / cp0 / cp1 / cp2）。
 *    原版把一天按 division = us.nDivision*4（默认 48*4=192）段切分，逐段
 *    CastChart(ciCore.tim = 24*div/division) 重算各对象黄经/黄纬，再对每段端点
 *    用 EclToHorizon（本仓 = sector.cpp SectorEclToHorizon，已为 -l 验证正确）
 *    算地平高度 alt 与方位 azi，线性插值找 升(rise)/上中天(culm.up)/落(set)/下中天(culm.lo)。
 * ② 行选：for i in 1..cObj if (!ignore1[i] && FThing(i)) —— 与 -L 同款集合。
 * ③ lon/lat 用 DegMin2DecDeg(ciMain.lon/lat) 再 Deg2Rad（与 -L/-Z 同款 DegMin 陷阱）。
 * ④ 排序：先按 time 升序，再按 source(obj) 升序（原版两段插入排序）。
 * ⑤ 事件量上限 MAXINDAY（原版 450，本仓取 400 同 sector.cpp，远大于一日实际事件数）。
 *
 * ★ 输出字段（@0616 机器块，规避原版脆弱文本格式化）：
 *    each line: <objName> <typeName> <timeMin> <sign3> <retro> <azialtDeg>
 *    - timeMin : 自午夜起的分钟数（浮点，含秒；原版 time[] 单位即分钟）
 *    - sign3   : 星座 3 字符缩写（Ari..Pis），= 原版 chSig3C(sign)
 *    - retro   : 原版 fRet 符号三态 {+1,-1,0}：'('=顺行主导 / '['=逆行主导 / '<'=驻留或混合
 *                = sign(RSgn(v1)+RSgn(v2))，不做 /2（见 inday_horizon.cpp 注释）
 *    - azialtDeg: 打印的那个 DMS 标量——升落=方位角(度)、中天=高度(度)，原版存于 azialt[i]
 *
 * ★ 恒星槽语义（本片最易踩的坑，2026-09-24 实证）：
 *    原版 -Zd 默认**不计算**恒星（us.nStar=FALSE）——恒星对象虽在默认可见集内（16 颗，
 *    Zeta Ret/Alcyone/Spica/Antares/Markab…），但 CastChart 未调用 ComputeStars，故其
 *    cp0.longitude 保持缺省 0、cp0.vel_longitude 保持缺省 +1.0（原版 astrolog.cpp:20700
 *    「Direct until we say otherwise」）。⇒ golden 里 16 颗恒星**全部重合于黄道 0°Aries**
 *    （culm 高度 = 90°−lat、sign=Ari、fRet=+2 → retro='('）。本仓 chart.cpp 已补同款
 *    恒星槽缺省 vel=+1.0，使 -Zd 与 golden 逐位一致；真正的星历（-U）会由 ComputeStars
 *    覆盖。★ 判据：若某版本把恒星强开（us.fAllStar=TRUE）则会得到真实散列星位，反而与
 *    golden 不符 —— 勿「过度修正」。
 * ★ 解析侧（verify_cli.py）陷阱：原版 azialt 用 %+3d 右对齐，个位数高度形如 "+ 6°04'"
 *    （符号后带空格），正则须用 [+-]?\\s*\\d+°\\d+' 而非 \\S+，否则少/负小值事件被整条丢弃
 *    （arctic 极区 sample 上就靠 culm 高度 ±6°~12° 暴露）。
 * ─────────────────────────────────────────────────────────────────────────── */

#ifndef ASTROLOG32_INDAY_HORIZON_H
#define ASTROLOG32_INDAY_HORIZON_H

#include <vector>
#include <string>

struct InDayHorizonEvent {
    int    obj;        /* 对象索引（astrolog 1-based 约定，Earth=0 恒忽略） */
    int    type;       /* 1=rise 2=culm.up 3=set 4=culm.lo（原版 type[i]） */
    double timeMin;    /* 自午夜起的分钟数（浮点，含秒） */
    int    sign;       /* 星座索引 1..12（Aries=1），原版 sign[i] */
    int    retro;      /* sign(RSgn(v1)+RSgn(v2)) ∈ {-1,0,+1}：逆行'['/驻留'<'/顺行'(' */
    double azialtDeg;  /* 打印的 DMS 标量：升落=方位角(度)、中天=高度(度) */
};

struct InDayHorizonResult {
    std::vector<InDayHorizonEvent> events;
};

/* 引擎态：用当前 chart（ciMain/is/cp0/cp1/cp2）计算一日升落事件。
 * 内部保存/恢复 us.fSidereal/us.fEquator/PolarMCflip/ciCore/ciTwin 与原版一致，
 * 调用后引擎 chart 状态复原。 */
InDayHorizonResult InDayHorizonFromEngine(void);

/* 机器文本 @0616（供 verify_cli 结构化比对，规避原版 locale/时区文本）。 */
std::wstring GetInDayHorizonMachineText(void);

/* JSON 通道（可选，便于外部消费）。 */
std::string  GetInDayHorizonJSON(void);

#endif /* ASTROLOG32_INDAY_HORIZON_H */
