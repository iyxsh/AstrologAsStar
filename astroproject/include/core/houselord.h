#ifndef HOUSELORD_H
#define HOUSELORD_H

/* P1-H 宫主星 House Lords（对齐 golden astrolog.cpp:39954 ChartHouseLord()
 * 的**计算核心** :40325-40344，2026-09-10）。
 *
 * ── 为什么只移植核心 ───────────────────────────────────────────────
 * golden 的 ChartHouseLord() 全长 ~3400 行，主体是：
 *   ① 12×12 = 144 段中文解释文案 exprastion[12][12][1024]（:39982-41310，
 *      ~130KB 文本常量，纯文案数据、非算法）；
 *   ② 一整套 primary directions speculum / Placidian-Regiomontan 绘制
 *      （:41313-43200，GDI 渲染）。
 * 真正的宫主计算只有 :40325-40344 这 20 行。**渲染层与文案表不进重构仓**，
 * 本模块只落计算核心，文案作为开放决策点挂账（见 REFACTOR-ALIGN-PLAN.md）。
 *
 * ── 算法（严格移植自原版，勿"修正"）────────────────────────────────
 *   ru[12] = {5,4,3,2,1,3,4,5,6,7,7,6}   # 0 基星座 → 1 基对象号（Mar..Jup）
 *   for h in 1..12:
 *       cuspSign  = Z2Sign(cusp_pos[h])        # 宫头落座，golden 为 1 基
 *       lord      = ru[cuspSign-1]             # 该座传统守护星 1..7
 *       lordHouse = house_no[lord]             # 宫主星所落宫 1..12
 *   命主星（第 1 宫宫主）额外取：
 *       lifeLordHouseCuspSign = Z2Sign(cusp_pos[lordHouse])
 *       → 原版用它索引 lifelord[] 文案模板。
 * 守护星表已收口为 L1 astro::SignTraditionalRuler（唯一事实源，与 golden ru[]
 * 逐项一致：Ari=Mar … Psc=Jup）；落宫判定走 astro::HouseIndexOf。
 *
 * ── 原版 UB 护栏 ───────────────────────────────────────────────────
 * 原版直接 `exprastion[c-1][i]`：若 house_no[lord] == 0（宫位未算/星体被
 * 忽略）会下标 -1 越界。本实现 lordHouse==0 时置 0 并置 proseIndex=-1
 * （表示"无文案可引"），不产生 UB。
 *
 * ── 可达性（三步法）────────────────────────────────────────────────
 * us.fHouseLord 唯一置位点在 ProcessState() 的 `case gHouseLord:`（:23866），
 * wi.nMode = gHouseLord(57) 唯一来自菜单命令（:27549）→ **无 CLI 开关、
 * 无原版文本金样**，走 Feathers 自产 oracle（unit_houselord）。
 *
 * 对象号 1=Sun .. 7=Saturn；星座 0=Ari .. 11=Psc；宫 1..12。
 *
 * ── 144 段中文文案的处置（已决：不入编译）─────────────────────────────
 * 原版 exprastion[12][12][1024] 存 144 段「第 X 宫宫主星落入第 Y 宫」解释
 * （~148KB UTF-8 纯文案），属 UI/i18n 层内容，编进库/CLI 无价值 → **不入
 * 编译**。已提取为数据资产 astroproject/data/houselord_prose.json
 * （生成器 scripts/gen-houselord-prose.py，按锚点从 golden 源码重跑即可）。
 *
 *   映射（已逐条校验，原版无 bug）：
 *     index = (lord_in_house - 1) * 12 + (house - 1) == HouseLordRow.proseIndex
 *   数组内存顺序 = 注释书写顺序：外层落宫、内层宫号；原版取值
 *   exprastion[c-1][i] 与之自洽。
 * 故 proseIndex 是将来引文案的唯一锚点，勿删改。
 */

#include "../astrolog_lib.h"
#include <vector>
#include <string>

struct HouseLordRow {
	int house;       /* 1..12 */
	int cuspSign;    /* 该宫宫头落座 0..11 */
	int lord;        /* 宫主星对象号 1..7 */
	int lordHouse;   /* 宫主星所落宫 1..12；0 = 未知（原版此处会 UB） */
	int proseIndex;  /* 原版文案下标 exprastion[lordHouse-1][house-1] 的扁平索引；-1 = 无 */
};

struct HouseLordResult {
	int  houseSys;                  /* 实际使用的宫位系（swe 字符码） */
	int  lifeLord;                  /* 命主星 = 第 1 宫宫主（1..7） */
	int  lifeLordHouse;             /* 命主落宫（1..12，0=未知） */
	int  lifeLordHouseCuspSign;     /* 命主所落宫的宫头星座（0..11，供 lifelord[] 索引） */
	bool valid;                     /* 宫位/星体计算是否成功 */
	std::vector<HouseLordRow> rows; /* 12 条 */
};

/* 计算宫主星。houseSys 为 swe 宫位系字符码（默认 'P' = Placidus）。
 * lons 可选传入七政黄经 lons[1..7]（nullptr → 内部按 natal 现算）。 */
HouseLordResult ComputeHouseLords(const ChartInput& natal,
	int houseSys = 'P', const double* lons = nullptr);

#endif // HOUSELORD_H
