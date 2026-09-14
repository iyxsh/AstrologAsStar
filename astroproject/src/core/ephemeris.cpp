#include "../../include/core/ephemeris.h"
#include "../../include/models/chart_data.h"
#include "../../include/models/settings.h"
#include "../../include/utils/utils.h"
#include "../../swe/swisseph/swephexp.h"
#include "../../include/core/planet.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
extern US us;
extern CP cp0;
extern CI ciCore;
extern byte ignore1[];
extern double spacex[];
extern double spacey[];
extern double spacez[];
extern byte oscLilith;
extern int cSign;

/* 目录表（原版遗留，Windows 反斜杠路径已清理为跨平台正斜杠相对路径）。
 * 语义：相对“当前工作目录”的回退查找目录。
 * ★ dirs.executable.dir 由运行时 GetExecutableDirectory() 填充（见下），
 *   用于在任意 CWD 下定位随包部署的 data/ephe 星历数据文件。 */
global_directories_t dirs =
{
	{ "",						"" },
	{ "Main",					"../main" },
	{ "Ephemeris",				"../ephemeris" },
	{ "Charts",					"../charts" },
	{ "Interpretations",		"../interpretations" },
	{ "Miscellaneous",			"../miscellaneous" },
	{ "American Atlas",			"../atlas/american" },
	{ "International Atlas",	"../atlas/international" },
};

/* ------------------------------------------------------------------------
 * 可执行文件所在目录（运行时发现）
 *
 * 原版 golden 的 dirs.executable.dir 恒为空字符串，即“exe 目录发现”从未
 * 实现 —— 这导致星历数据只能靠 CWD 命中，部署后（se1 随包放在 exe 旁）
 * 仍然读不到，Swiss Ephemeris 静默回退内置 Moshier 档。实测影响：
 * Pluto 0 Vir 26.931702697（Moshier）vs 26.922693495（DE431 文件制）。
 * 这里补全该发现，使随包数据文件在任意 CWD 下均可用。
 * ---------------------------------------------------------------------- */
#if defined(_WIN32) || defined(WIN32) || defined(_WIN64)
#include <windows.h>
#else
#include <unistd.h>
#endif

static int GetExecutableDirectory(char* out, size_t n)
{
	if (!out || n == 0) return 0;
	out[0] = chNull;
#if defined(_WIN32) || defined(WIN32) || defined(_WIN64)
	DWORD len = GetModuleFileNameA(NULL, out, (DWORD)n);
	if (len == 0 || len >= (DWORD)n) { out[0] = chNull; return 0; }
#else
	char buf[4096];
	ssize_t len = readlink("/proc/self/exe", buf, sizeof(buf) - 1);
	if (len <= 0 || (size_t)len >= n) { out[0] = chNull; return 0; }
	buf[len] = chNull;
	strcpy(out, buf);
#endif
	/* 去掉可执行文件名，只保留目录 */
	char* slash = strrchr(out, '/');
	char* bslash = strrchr(out, '\\');
	if (bslash && (!slash || bslash > slash)) slash = bslash;
	if (slash) *slash = chNull;
	else { out[0] = chNull; return 0; }
	return 1;
}

/* 随包数据文件子目录名（构建时由 CMake 从 data/ephe 拷到 exe 目录旁） */
#define EPHE_SUBDIR  "ephe"

void SetEphemerisPath(void)
{
	char path[6 * MAX_FILE_NAME + 32];
	char exe[MAX_FILE_NAME + 1];

	/* ★ 优先级 1：环境变量 SE_EPHE_PATH —— CI 或自定义部署可直接覆盖整条
	 *   搜索链（Swiss Ephemeris 官方约定，sweodef.h 注释亦提及）。 */
	const char* env = getenv("SE_EPHE_PATH");
	if (env && env[0] != chNull)
	{
		swe_set_ephe_path(env);
		return;
	}

	/* ★ 优先级 2：CWD → exe 目录/ephe → exe 目录 → ../ephemeris（原版回退）。
	 *   SWE 的 PATH_SEPARATOR 两个平台分支都接受分号，故统一用 ';' 拼接。 */
	if (dirs.executable.dir[0] == chNull &&
		GetExecutableDirectory(exe, sizeof(exe)))
		snprintf(dirs.executable.dir, sizeof(dirs.executable.dir), "%s", exe);

	snprintf(path, sizeof(path), "." ";" "%s/" EPHE_SUBDIR ";" "%s" ";" "%s",
		dirs.executable.dir, dirs.executable.dir, dirs.ephemeris.dir);

	// now set the directory
	swe_set_ephe_path(path);
}

/* 数据文件（sefstars.txt 等）统一解析：CWD → CWD/ephe → exe 目录 →
 * exe 目录/ephe → 调用方传入目录。返回 true 时 path_found 填入命中路径。 */
bool ResolveDataFile(const char* szFile, const char* szDir, char* path_found)
{
	char cand[2 * MAX_FILE_NAME + 16];
	FILE* file = NULL;
	char exe[MAX_FILE_NAME + 1];

	if (!szFile || !szFile[0]) return false;

	if (dirs.executable.dir[0] == chNull &&
		GetExecutableDirectory(exe, sizeof(exe)))
		snprintf(dirs.executable.dir, sizeof(dirs.executable.dir), "%s", exe);

	const char* bases[4];
	char composed[2][2 * MAX_FILE_NAME + 16];
	snprintf(composed[0], sizeof(composed[0]), "./" EPHE_SUBDIR);
	snprintf(composed[1], sizeof(composed[1]), "%s/" EPHE_SUBDIR,
		dirs.executable.dir);
	bases[0] = ".";
	bases[1] = composed[0];
	bases[2] = dirs.executable.dir;
	bases[3] = composed[1];

	for (int k = 0; k < 4 && !file; k++)
	{
		if (!bases[k] || !bases[k][0]) continue;
		snprintf(cand, sizeof(cand), "%s/%s", bases[k], szFile);
		file = fopen(cand, "r");
	}

	if (!file && szDir && szDir[0])
	{
		snprintf(cand, sizeof(cand), "%s/%s", szDir, szFile);
		file = fopen(cand, "r");
	}
	if (!file) return false;

	fclose(file);
	if (path_found) strcpy(path_found, cand);
	return true;
}

void ComputeWithSwissEphemeris(double t)
{
	int i;
	double SE_coordinates[6];
	double longitude, latitude, distance, speed_longitude, speed_latitude;
	bool	use_SE_heliocentric_mode;
	double jd, jde;


	/* We can compute the positions of Sun through Pluto, Chiron, the four	*/
	/* asteroids, Lilith, the (true or mean) North Node and the Uranians 	*/
	/* using Swiss Ephemeris. The other objects must be done elsewhere.     */

	/* Note, that with central cp0.longitude, other than Earth, Lilith isn't */
	/* calculated at all and we use South Node instead.          V.A. */

	// Calculate cp0.longitude positions with Earth as centre, or Sun if centre is another cp0.longitude
	// The reason is that SE cannot calculate positions based on other centres, therefore
	// we first calculate heliocentric, and further down in the function we convert
	// coordinates.
	use_SE_heliocentric_mode = us.objCenter != oEar;//0

	jd = JulianDayFromTime(t);
	cp0.deltaT = swe_deltat(jd);

	jde = jd + cp0.deltaT;

	for (i = oEar; i <= uranHi; i++)
	{
		if ((ignore1[i] && i > oMoo) || FBetween(i, oFor, cuspHi))
		{
			continue;
		}

		if ((i == oEar && us.objCenter == oEar) || (i == oSun && use_SE_heliocentric_mode))
		{
			// there is no point in calculation a geocentric position for the Earth,
			// also for the Sun if we use SE heliocentric positions
			continue;
		}

		if (CalculatePlanetSE(i, jde, use_SE_heliocentric_mode, SE_coordinates))
		{
			// SE_coordinates is array of 6 doubles for longitude, latitude, distance, 
			// speed in long., speed in lat., and speed in dist. 180.85993769817415

			if (us.fSidereal)
			{
				longitude = Mod(SE_coordinates[0] + us.rSiderealCorrection);
			}
			else
				longitude = SE_coordinates[0];

			latitude = SE_coordinates[1];
			distance = SE_coordinates[2];
			speed_longitude = SE_coordinates[3];
			speed_latitude = SE_coordinates[4];

			/* Note that this can't compute charts with central planets other */
			/* than the Sun or Earth or relative velocities in current state. */
			/* In this case we use previously calculated velocities, also  */
			/* Node coordinates, which aren't computed  here.        V.A.  */

			if (us.objCenter == oEar || (i != oNoNode && i != oLil))
			{
				cp0.longitude[i] = longitude;
				cp0.latitude[i] = latitude;
				cp0.vel_longitude[i] = Deg2Rad(speed_longitude);
			}

			cp0.vel_latitude[i] = Deg2Rad(speed_latitude);
			cp0.vel_distance[i] = SE_coordinates[5];

			SphToRec(SE_coordinates[2], cp0.longitude[i], cp0.latitude[i],
				&cp0.pt[i].x, &cp0.pt[i].y, &cp0.pt[i].z);

			/* Compute x1,y,z coordinates from azimuth, altitude, and distance. */
			SphToRec(distance, cp0.longitude[i], cp0.latitude[i], &spacex[i], &spacey[i], &spacez[i]);
		}
	}

	// this is needed before the transformation that follows
	if (use_SE_heliocentric_mode)
	{
		spacex[oSun] = spacey[oSun] = spacez[oSun] = cp0.longitude[oSun] = cp0.latitude[oSun] = cp0.vel_longitude[oSun] = 0.0;
	}
	else
	{
		spacex[oEar] = spacey[oEar] = spacez[oEar] = cp0.longitude[oEar] = cp0.latitude[oEar] = cp0.vel_longitude[oEar] = 0.0;
	}

	if (us.objCenter <= oSun)	// heliocentric or geocentric
	{
		return;
	}

	/* If other cp0.longitude centered, shift all positions as in Matrix formulas. */

	for (i = 0; i <= cLastPlanet; i++)
	{
		if (!FIgnore(i))
		{
			spacex[i] -= spacex[us.objCenter];
			spacey[i] -= spacey[us.objCenter];
			spacez[i] -= spacez[us.objCenter];

			// convert the rectangular coordinates of the cp0.longitude to zodiac position and declination
			ProcessPlanet(i, 0.0);
		}
	}

	// zero coordinates of central cp0.longitude

	spacex[us.objCenter] = spacey[us.objCenter] = spacez[us.objCenter] = 0.0;
	cp0.longitude[us.objCenter] = cp0.latitude[us.objCenter] = cp0.vel_longitude[us.objCenter] = 0.0;
}