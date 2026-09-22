// P2 次级盘型第四片 —— 中点列表（-m，golden ChartMidpoint @0613）
// 对齐 golden astrolog.cpp:38657 ChartMidpoint + :30737 FCreateGridRelation(TRUE)
// 2026-09-22。
//
// ── 算法（与 -S/-Z/-l 同族：忠实移植，不引入新数学）─────────────────────────
// 对每张盘里**每对可见对象 (i<j)** 计算「中点黄经」mid = Mod(Midpoint(lon[j],lon[i]))，
// 按黄经升序（等价原版「每次取剩余最小 m」的迭代选择）。golden 人类表每行打印
//   （参考，AAS 不发人类表，仅发 @0613 机读块）：
//   序号  中点黄经(度分)  对象1[逆行] (星座) & (星座) 对象2[逆行]  跨度
// ★ 与 golden 逐项对齐的怪癖（勿"修正"，均经原版 -m 实测复核）：
// 1. 中点 m_arcmin 按 **golden grid 存储公式**精确复刻：
//      l = Mod(Midpoint(lon[j],lon[i])); k=int(l); n=k/30+1; v=int((l-(k/30)*30)*60);
//      m = (n-1)*1800 + v;  可证 m == floor(l*60)。AAS 直接套用该公式，不自行 round。
// 2. 排序 == golden 迭代选择：按 (m_arcmin, i, j) 升序（m 相等时按对象对序号先后），
//     两家族中点黄经相同亦能稳定复现原版行序。
// 3. 跨度 span = MinDistance(lon[i],lon[j]) * 60 弧分（取整），打印串
//      "-%4d°%02d' degree span."（与 golden sDegreeDpan 一致）。
// 4. 可见对象判定**只**判 `!FIgnore(i)`（沿用 golden ChartMidpoint @astrolog.cpp:38657 口径，
//    无 FThing 检查），i<cObj、j<=cObj，默认选出与原版 -m 相同的对象集，逐一对拍。
//
// ── 输出 ───────────────────────────────────────────────────────────────────
// GetMidpointListMachineText() **仅**返回「@0613 机读块」单段（与 --orbit/@0610、
// --horizon/@0611、--sector/@0612 一致，不发人类列表）。
// 机读块 TSV：count mid_deg obj1 obj2 sign1 sign2 ret1 ret2 span_arcmin（9 列），
// 行序 == golden -m 行序；verify_cli 解析 golden 人类 -m 表的 (中点黄经, 跨度) 数值
// 与 @0613 块逐行对拍，规避对象名/括号等人类格式脆弱性。
#ifndef MIDPOINT_LIST_H
#define MIDPOINT_LIST_H

#include "../astrolog_lib.h"  /* ASTROLOG32_API */

#include <string>

/* 单机盘中点列表（golden -m）。读取全局 cp0，不收 ChartInput（与 --sector 同口径）。
 * 仅返回 @0613 机读块（9 列 TSV），不发人类列表。 */
ASTROLOG32_API std::wstring GetMidpointListMachineText();

#endif /* MIDPOINT_LIST_H */
