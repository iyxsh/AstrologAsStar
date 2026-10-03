#ifndef ASTROLOG_CLI_SUPPORT_H
#define ASTROLOG_CLI_SUPPORT_H
/* ============================================================================
 * E113 — CLI 辅助能力出口（astrolog32-cli 的**唯一**受控越层面）
 * ----------------------------------------------------------------------------
 * 背景（E112/G1 分层护栏判据 3 抓出的现存问题）：
 *   `cli/main.cpp` 此前直接 include 了 5 个 core/ 内部头
 *   （config / ephemeris / timezone / atlas / aspects），
 *   绕过了 `astrolog_lib.h` 这个「跨平台静态库唯一对外出口」。
 *
 * 为什么单独开这个头，而不是把声明塞进 astrolog_lib.h：
 *   astrolog_lib.h 的语义是**图表 API 门面**（Get*JSON / Get*MachineText /
 *   SetChartData / Get*Text…），每个函数都对应一种盘型输出。
 *   而 CLI 实际需要的是另一类东西——**命令行辅助能力**：
 *     · --ephe-info   星历文件模式与搜索路径诊断
 *     · --geozone / --autozone / --city / --autocity   IANA 时区与城市解析
 *     · astrolog32.dat 配置解释（Config*）
 *     · --grands / --reception-aspected   格局与互容所需的全局 grid
 *   这些**不是图表 API**（不产出盘、不参与 golden 对拍），
 *   混进 astrolog_lib.h 会污染那个门面的语义、让"出口"变成"杂物间"。
 *   故独立成头：**CLI 依赖收敛为 2 个头（astrolog_lib.h + 本文件）**。
 *
 * 分层定位（配合 scripts/tools/check_layering.py）：
 *   domain ← core ← [astrolog_lib.h(图表门面) | astrolog_cli_support.h(CLI 辅助)]
 *                                  ↑ 唯一对外出口        ↑ 本文件（受控例外，见护栏白名单）
 *   cli 只依赖这两个出口，不再触碰任何 core/ 内部实现细节。
 *   G3（剥离facade/）落地后，本文件是 CLI→facade 迁移的收敛点：
 *   届时把这些能力做成真正的 facade 函数，本文件可逐步瘦身或删除。
 *
 * 线程模型：沿用各底层函数自身的约定（Config* 写全局 us 非线程安全；
 * 时区/城市查询为只读）。CLI 单线程调用，无额外约束。
 * ==========================================================================*/
#ifdef __cplusplus
extern "C" {
#endif

/* ---- config：astrolog32.dat 开关解释器（--config 入口）--------------------
 * 供 CLI 把配置文件切词后逐条送入与 argv 同一套解释器（一份代码两个入口，
 * 避免双轨漂移）。完整语义见 core/config.h，此处只做出口转接。 */
int ConfigProcessTokens(const char* const* argv, int argc,
                        char* errtxt, size_t errsz);
int ConfigLoadFile(const char* path, char* errtxt, size_t errsz);

#ifdef __cplusplus
} /* extern "C" */

/* ---- ephemeris：--ephe-info 诊断 -----------------------------------------
 * 打印星历文件模式（DE431_FILE / MOSEPH_FALLBACK）与搜索路径。
 * 返回 const char* 由底层静态缓冲区持有，调用方不free。
 * ★ linkage 必须与 core/ephemeris.h 一致：那两个函数是**全局 C++ 链接**
 *   （既不在 namespace astro 内、也无 extern "C"），
 *   若在此处包进 extern "C" 会得到 undefined reference。 */
const char* GetEphemerisSearchPath(void);
bool IsFileBasedEphemeris(void);
#endif

/* ---- timezone / atlas：IANA 时区与城市解析 --------------------------------
 * ZoneInfo / CityEntry 的定义仍在 core/{timezone,atlas}.h——本文件无法也不应
 * 复制它们（值语义类型重复定义会与底层布局漂移）。
 * 故这里用 **include 转发** 而非重新声明：把「5 个内部头」收敛成
 * 「1 个 CLI 出口头」，护栏只需对白名单里的这一个文件放行，
 * 未来G3 换实现时CLI 只改这一处 include。
 *
 * 语义上仍属 core 域（时区库/ 城市表是领域能力，不是图表 API），
 * 此处按「CLI 需要的受控子集」显式列出，附调用点行号便于追溯：
 *   InitTimeZoneData       227   解析前幂等初始化
 *   ResolveZoneByName229   --geozone <IANA>
 *   FormatZoneInfo         230/240  可读块渲染
 *   ResolveZoneByCity      237/704  --autozone（东正经度 + 命中城市回填）
 *   ResolveZoneByCoord     239      城市表未命中时回退 zone1970.tab
 *   FindCity / FindCityExact 292/719/720/774/775  --city / --autocity
 *   RegionName             308      城市列表的区域名
 *   FormatCityInfo         238/303  --city 可读块
 *   ResolveZoneForChart    707      引擎口径（西正）经度的回退路径
 *   ResolveZoneForChartAuto 764     最高精度入口（city 表优先 + 自动回退）
 */
#include "core/timezone.h"
#include "core/atlas.h"

/* ---- aspects：格局检测与全局 grid（--grands / --reception-aspected）-------
 * 忠实原版实现耦合：原版 Reception() 与格局检测都挂在 grid 扫描循环上，
 * 故 CLI 必须先FCreateGrid 再读全局 grid。**不重写、只暴露**：
 * 若改为"从 JSON 反推 grid"会偏离原版语义，golden 对拍会漂。
 *   FCreateGrid   902/965/982/1068  建 grid
 *   grid          903/983（读全局指针）
 *   DetectGrands  983格局检测
 */
#include "core/aspects.h"

#endif /* ASTROLOG_CLI_SUPPORT_H */
