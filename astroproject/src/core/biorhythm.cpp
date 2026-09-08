// P0/Biorhythm — 生物节律（对齐 golden astrolog.cpp:3494 RBiorhythm +
// :748 brPhy/brEmo/brInt + :43420 DisplayBiorhythm 循环，2026-09-08）。
// 算法要点见 include/core/biorhythm.h 顶部注释（单一事实源，勿在此重复）。
#include "../../include/core/biorhythm.h"
#include "../../include/core/domain.h"      /* astro::JulianUTOf */
#include <math.h>
#include <string>
#include <vector>

/* 标准三周期（golden astrolog.cpp:748）。 */
static const double kPi2       = 2.0 * 3.14159265358979323846;
static const double kCyclePhy  = 23.0;   /* brPhy  生理 */
static const double kCycleEmo  = 28.0;   /* brEmo  情绪 */
static const double kCycleInt  = 33.0;   /* brInt  智力 */

/* 第 d 天（整数存活天数）的读数：sin(2π·d/cycle)·100（golden RBiorhythm）。 */
static double BioValue(long day, double cycle)
{
	return sin((double)day / cycle * kPi2) * 100.0;
}

BiorhythmResult ComputeBiorhythm(const ChartInput& natal,
								 const ChartInput& target, int window)
{
	BiorhythmResult r;
	r.birthJD  = astro::JulianUTOf(natal);
	r.targetJD = astro::JulianUTOf(target);

	/* 存活天数（float）；golden 用 floor(daysAlive + 0.5) 取整 → 中心日。 */
	double daysAlive = r.targetJD - r.birthJD;
	r.centerDay = (long)floor(daysAlive + 0.5);

	for (int o = -window; o <= window; o++) {
		long day = r.centerDay + (long)o;
		BiorhythmRow row;
		row.dayOffset     = o;
		row.physical      = BioValue(day, kCyclePhy);
		row.emotional     = BioValue(day, kCycleEmo);
		row.intellectual  = BioValue(day, kCycleInt);
		r.rows.push_back(row);
	}
	return r;
}

/* ---------------- 机器文本 @0604 / JSON ---------------- */

/* AppendFmt 已收敛至 L1 域层 astro::AppendFmt。
 * 历史教训：此处曾有 5 份完全相同的副本且各自漏带 <stdarg.h>，
 * MinGW 因传递包含掩盖、GCC/Linux 直接编译失败（流水线 #55~#61）。
 * 详见 include/core/domain.h 注释——需要格式化一律用 astro::AppendFmt。 */
using astro::AppendFmt;

std::wstring GetBiorhythmMachineText(const ChartInput& natal,
									 const ChartInput& target, int window)
{
	BiorhythmResult r = ComputeBiorhythm(natal, target, window);
	std::wstring s;
	s += L"@0604\n";
	AppendFmt(s, L"# mode: biorhythm\n");
	AppendFmt(s,
		L"# birth_jd=%.9f target_jd=%.9f center_day=%ld window=%d\n",
		r.birthJD, r.targetJD, r.centerDay, window);
	for (size_t i = 0; i < r.rows.size(); i++) {
		const BiorhythmRow& row = r.rows[i];
		AppendFmt(s, L"%d %+6.1f %+6.1f %+6.1f\n",
			row.dayOffset, row.physical, row.emotional, row.intellectual);
	}
	return s;
}

std::string GetBiorhythmJSON(const ChartInput& natal,
							 const ChartInput& target, int window)
{
	BiorhythmResult r = ComputeBiorhythm(natal, target, window);
	char buf[256];
	std::string out = "{\"biorhythm\":{";
	snprintf(buf, sizeof(buf),
		"\"birth_jd\":%.9f,\"target_jd\":%.9f,\"center_day\":%ld,\"window\":%d,"
		"\"rows\":[",
		r.birthJD, r.targetJD, r.centerDay, window);
	out += buf;
	for (size_t i = 0; i < r.rows.size(); i++) {
		const BiorhythmRow& row = r.rows[i];
		snprintf(buf, sizeof(buf),
			"%s{\"day\":%d,\"physical\":%.1f,\"emotional\":%.1f,"
			"\"intellectual\":%.1f}",
			(i ? "," : ""), row.dayOffset,
			row.physical, row.emotional, row.intellectual);
		out += buf;
	}
	out += "]}}";
	return out;
}
