// P2 次级盘型第五片 —— 行星影响力（-j / -j0，golden ChartInfluence @0614）
// 对齐 golden astrolog.cpp:48335 `ChartInfluence()` + :47415 `SortRank` /
// :47449 `SortRank2` + :47484 `PlanetPPower()`。2026-09-24。
//
// ── 可达性（真金样）────────────────────────────────────────────────────────
// 原版 `-j` / `-j0` 在**顶层 CLI switch** 直接置位（astrolog.cpp:22022-22025）：
//     case 'j':
//         if (ch1 == '0') SwitchF(us.fInfluenceSign);
//         SwitchF(us.fInfluence);
// ⇒ **CLI 完全可达** ⇒ 属「原版 exe 可达 → 真·原版金样」一类
//   （同 gen_orig_{orbit,horizon,sector,midpoint}_goldens.py）。
//
// ★★ 默认值反直觉，务必注意（经 golden 源码 + 原版 -os 双向实证）：
//     `US us = {...}` 位置化初始化第 38 项（0-based 37）= **1**
//     ⇒ **us.fInfluenceSign 默认为 TRUE**。而 `SwitchF` = 取反
//        （`#define FSwitchF(f) ((((f)|fOr) & !fAnd) ^ fNot)`，命令行默认 fNot=TRUE）。
//     故：
//       `-j`   → 只翻转 fInfluence       ⇒ Part A + Part B + Part C（**全表**）
//       `-j0`  → 翻转 fInfluenceSign(TRUE→FALSE) + fInfluence
//                                      ⇒ **仅 Part A**（L48523 `if (!us.fInfluenceSign) return;`）
//     即 `-j0` 是「**去掉**星座/宫位/和谐表」的变体，不是"加"。
//
// ── 算法（与 -S/-Z/-l/-m 同族：忠实移植，不引入新数学）─────────────────────
// Part A（L48355-48517）行星力量三段式：
//   power1[i] = ppower1[i]                      （PlanetPPower：位置/庙旺/宫位/守护）
//   power2[i] = Σ_j rAspInf[k]·√(pow1[i]·pow1[j])·0.5·(1 − |orb|/60/GetOrb(i,j,k))
//                                                  （相位力量，FCreateGrid(FALSE)）
//   power3[i] = Σ_j 同型但系数 0.05               （平行/反平行，us.fParallel=1 期间）
//   power[i]  = power1+power2+power3，total = Σ_{!ignore[i]}
//   排名 SortRank/SortRank2（依 us.objCenter 分支）。
// Part B（L48523-48662）星座力量（守护星 + 落座天体，全体 ×total/total1 归一）+
//   宫位力量（rHouseInf + 宫头星/宫主星 + 落宫天体，同归一），各自 SortRank(12)。
// Part C（L48667-48770）和谐/紧张/合相表：
//   valt = √(ppower1[i]·ppower1[j])·rAspInf[k]·(1 − m/GetOrb(i,j,k))，m=|ll − rAspAngle[k]|
//   紧张(Opp/Squ/SSq/Ses) 取负累入 Tension，和谐(Tri/Sex/SSx/Inc) 累入 Harmon，
//   合相(Con) 累入 Conjunct，全部累入 AspectSum；power3 = Tension+Harmon。
//
// ── 与 golden 逐项对齐的要点（勿"修正"）────────────────────────────────────
// 1. `ChartInfluence` 只调 `PlanetPPower()`（**`ComputeInfluence()` 被注释掉**，
//    golden L48359/48360）⇒ 本实现同样只调 PlanetPPower。
// 2. `us.fParallel` 快照/改写：saveflag→0（相位段）→1（平行段）→saveflag。
// 3. Part A/B/C 的行选口径 = `!ignore[i] && i != us.objCenter`（**非** FIgnore，
//    ignore 在 PlanetPPower 内部临时清过 RulerPlanet 项后已还原）。
// 4. SortRank 内部把 `value[0] = -1000.0`（**改写调用方数组**，忠实照抄）；
//    相等值取**首个**（内层 `value[j] > value[k]` 严格大于）。
// 5. 关系盘（dual/transit/progress）走 golden `DualInfluence` 段（L48776-48868），
//    **本片未移植**（无真金样覆盖）⇒ 见下方 unsupported 说明。
//
// ── 范围裁剪（显式记录）────────────────────────────────────────────────────
// a) 关系盘 DualInfluence 段未移植：`GetInfluenceMachineText` 检测到
//    `us.nRel ∈ {rcDual, rcTransit, rcProgress, rcProgTran}` 或
//    `isSolarReturn/isLunarReturn` 时，只发 `# unsupported: relationship chart`
//    标记行 + 空数据（**不静默给错数**）。后续如要覆盖，须先用原版
//    `-r` 双盘 + `-j` 生成真金样。
// b) 元素/模式聚合行（`  - Fire: 205.8 / 30.0`）未单独发机器行：它们是
//    power1[] 的纯线性求和（`for (j=1;j<NUMBER_OF_SIGNS;j+=4)`），与 S/H 行
//    同源，机器块已有 S/H 全 12 行 + pct ⇒ 无额外信息量。
// c) `ppowerTotal[]`（golden 在 Part A 写 ppower1 后、再写 power）只被
//    解释器（INTERPRET）消费，本仓无该全局 ⇒ 不写（单次 CLI 调用无后续读者）。
// d) golden 在 `FCreateGrid` 失败路径 `return` 时会**泄漏** `us.fParallel`（L48379
//    返回时未还原）。本实现返回前一律还原（该路径实测不可达；还原严格更安全）。
// e) ★★★ **golden 存在真实越界 UB ⇒ 原始 exe 的打印值不可作金样**（2026-09-24 定位并坐实）：
//    golden 把 `power/power1/power2/power3/Harmon/Tension/AspectSum/Conjunct`
//    全按 `cLastMoving + 1`(=43) 分配，但 Part C 的 `for (i=0; i<=cObj; i++)`
//    与内层 `for (j=0; j<=cObj; j++)` 索引到 117（cObj=starHi=117）⇒ 越界；
//    且 `ignore[]`（`-YR` 表，43..117 段）**确有 16 个 0**（实测 `open>42=16`）
//    ⇒ 越界是实际发生的，不是理论隐患。另 Part A 的 `power2[jo]`（jo = j±6 ≤ 48，
//    而数组仅 43 项）在 `fSmartAspects && FCusp(j)` 时同样越界写。
//    实测后果（8 场景 × 2 形态全量对拍）：原始 exe 的 Part C 打印值**大面积被
//    越界写"归零"覆写**（Moon/Mercury/Venus … 整行的 Harmon/Tension/Sum/AspectSum
//    变 0.0，而真值可达 44.3 / 39.9 / 98.5），并出现 `aspsum = 0.0 < conj = 17.9`
//    这种数学上不可能的组合（aspsum 必然 ≥ conj）。
//    ★ 处置（两步，均已落地）：
//      ① 本实现**数组按 `cObj + 1` 分配**（含 `ppower1[]` 按 `NUMBER_OBJECTS`）
//         ⇒ 全程在界内、确定可复现；数值即 golden **去掉越界后应有的值**。
//      ② 金样改用 **去 UB 全精度构建** `astrolog32-golden-prec.exe`
//         （`E:/data/astrolog_golden/src_prec/`：仅把上述数组尺寸改为
//          `NUMBER_OBJECTS` + 数值格式串 `%6.1f`→`%.9f`，**算法零改动**），
//          并在**默认星历档**（与其余 383 份金样同为 .se1 制档）下重新生成
//         ⇒ 见 `test/gen_orig_influence_goldens.py` 与 `test/golden/README.md`。
//    实测结论：本实现与去 UB 构建在默认档下 8 场景 × 2 形态全部一致到 ≤1e-9
//    （非 pct 列）⇒ verify_cli 对 Part A/B/C 一律**9 位小数严格对拍**，
//    **不再有任何 UB 豁免或启发式恒等式**。
//    ★ 附注：原版 `%6.1f` 的 halfway 舍入与 C 的 round-half-even 不一致（实测
//    `17.25` 被打印成 `17.3`）⇒ 1 位小数金样本身还会制造显示粒度伪差，
//    这是改用 `%.9f` 金样的第二个理由。
//
// ── 输出 ───────────────────────────────────────────────────────────────────
// `GetInfluenceMachineText(signTables)` 返回 `@0614` 单段机读块（TSV），
// 与 --orbit/@0610、--horizon/@0611、--sector/@0612、--midpoint-list/@0613 同族。
// 行型：P（行星）/ PT（行星段合计）/ S（星座）/ ST / H（宫位）/ HT / C（和谐-紧张）
// / CT。**全部浮点（含 pct）以 `%.9f` 发出**，与金样同为 9 位；rank 为整数、逐项严格。
#ifndef INFLUENCE_H
#define INFLUENCE_H

#include "../astrolog_lib.h"  /* ASTROLOG32_API */

#include <string>

/* 行星影响力（golden -j / -j0）。数据取自当前引擎全局态（同 --sector 口径），
 * 不收 ChartInput：调用前须已算盘。
 * ★ 非纯函数 —— 内部调 `PlanetPPower()`，该函数内部会 `CastChart(TRUE)` 并临时
 *   改写 cp0 / ignore1[] / us.nStar，返回前由 PlanetPPower 自行还原（等价 golden）。
 *   本模块额外临时改写 us.fParallel（返回前还原）。
 * `signTables` = 原版 `-j` 的 fInfluenceSign（TRUE ⇒ 追加星座/宫位/和谐表）。 */
ASTROLOG32_API std::wstring GetInfluenceMachineText(bool signTables);

#endif /* INFLUENCE_H */
