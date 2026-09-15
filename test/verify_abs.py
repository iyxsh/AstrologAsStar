# -*- coding: utf-8 -*-
"""星历档位对账 / 绝对精度（absolute accuracy reconciliation）。

与 test/verify_cli.py 的分工
----------------------------
* ``verify_cli.py`` —— **相对契约**：本仓输出 vs 原版 golden 3.51 exe，
  回答「重构是否忠实于原版」。这是字节级契约，但不保证「原版=业界真值」。
* ``verify_abs.py`` —— **档位对账**：同一份本仓二进制在「强制 Moshier 内置档」
  与「部署档（data/ephe → DE431 文件制）」两档下自比，回答：
    (a) 随包星历数据文件**是否真的生效**（两档必须可观测地不同，否则判 FAIL）；
    (b) 差值量级是否符合 Moshier→DE431 的已知差异（即本仓相对 Moshier 的
        精度提升幅度）。

为什么这样设计
--------------
业界标杆（astro.com / Solar Fire / Kepler / Astro-Seek / Kerykeion 等）
几乎全部以 Astrodienst 的 Swiss Ephemeris **DE431 压缩文件制（.se1）**为基准。
Astrodienst 官方口径（astro.com/swisseph/swephinfo_g.htm）：
  * Swiss Ephemeris 文件制：与 JPL DE431 一致到 **0.001 角秒**；
  * 内置 Moshier（无数据文件时自动回退）：行星优于 **0.1 角秒**、月亮约 **3 角秒**。

★ 2026-09-15 起数据文件随 exe 部署（`data/ephe` → 各输出目录旁的 `ephe/`），
  本仓**默认就是 DE431 档**。因此本工具的核心用途转为**「部署生效性哨兵」**：
  一旦 ephe/ 缺失或被 `SE_EPHE_PATH` 污染，两档会完全相同 → 本脚本必须判
  **FAIL** 而不是像从前那样静默 PASS。A 档的 Moshier 由 `SE_EPHE_PATH`
  指向空目录强制得到（**仅靠切换 CWD 已无效**——数据文件改由 exe 目录加载）。

用法
----
    python test/verify_abs.py                      # 使用默认两档目录
    python test/verify_abs.py --dir-a <无se1目录> --dir-b <含se1目录>
    python test/verify_abs.py --exe <cli路径>

目录准备（两档必须都是**真实 Windows 路径**，Git Bash 的 /tmp 不行）：
    dir-a：空目录即可（本仓现状 = Moshier）
    dir-b：放入 sepl_18.se1 / semo_18.se1 / seas_18.se1
           （可选 sefstars.txt / seorbel.txt / seleapsec.txt）

判定阈值（见 docs/ACCURACY-BASELINE.md）：
    逐场景 / 逐对象 flag：OK <= 0.01" ；WARN <= 1.0" ；FAIL > 1.0"
    整体结论（本工具的落地口径）：
      FAIL —— 两档 max < 1e-4"（逐位相同 => 星历数据文件未生效，静默回退）
      PASS —— 1e-4" <= max <= 5.0"（Moshier->DE431 已知差异区间；
              实测 max 2.255" @ lon-2100，A=Moshier vs B=DE431）
      FAIL —— max > 5.0"（超出已知差异范围，需排查）
"""
import argparse
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
DEFAULT_EXE = os.path.normpath(
    os.path.join(HERE, "..", "astroproject", "bin", "windows", "Debug",
                 "astrolog32-cli.exe"))

SIGN_ABBR = ["Ari", "Tau", "Gem", "Can", "Leo", "Vir",
             "Lib", "Sco", "Sag", "Cap", "Aqu", "Pis"]

# 8 个回归场景，与 test/golden/ 下的主场景一致（保证与既有金样同覆盖）
SCENES = [
    ("arctic-2020",     "-qb 12 21 2020 12:00 0 -1 -15:00 78:00"),
    ("bj-1958-1204",    "-qb 7 4 1958 12:01 0 -8 -116:23 39:54"),
    ("la-1969-negzone", "-qb 7 20 1969 20:17 1 +8 118:15 34:03"),
    ("lon-1900",        "-qb 1 1 1900 0:00 0 0 0:00 51:28"),
    ("lon-2100",        "-qb 7 4 2100 12:01 0 0 0:00 51:28"),
    ("ny-2000-dst",     "-qb 6 15 2000 12:00 1 +5 74:00 40:45"),
    ("shanghai-1988",   "-qb 8 8 1988 8:08 0 -8 -121:28 31:14"),
    ("syd-1999-dst",    "-qb 3 1 1999 10:00 1 -10 -151:13 -33:52"),
]

OBJ_ORDER = ["Sun", "Moo", "Mer", "Ven", "Mar", "Jup", "Sat", "Ura", "Nep", "Plu",
             "Chi", "Cer", "Pal", "Jun", "Ves", "Nod", "SoN", "Lil"]

WARN_ARCSEC = 0.01
FAIL_ARCSEC = 1.0


def run_cli(exe, d, tag, args, extra="", ephe=None):
    """在目录 d 下运行 CLI。

    ★ ephe：设置 SE_EPHE_PATH 环境变量。Swiss Ephemeris 会**优先**使用该路径
      （见 src/core/ephemeris.cpp SetEphemerisPath 的优先级 1），指向空目录即可
      强制回到内置 Moshier 档 —— 这是本工具能可靠造出「对照档」的唯一方式：
      自 2026-09-15 起数据文件随 exe 部署在 exe 目录旁的 ephe/，仅靠切换 CWD
      **已无法**让本仓回退到 Moshier（两档会完全相同，使本工具退化成恒 PASS）。
    """
    out = os.path.join(d, "abs_%s.txt" % tag)
    if os.path.exists(out):
        os.remove(out)
    env = os.environ.copy()
    if ephe:
        env["SE_EPHE_PATH"] = ephe
    else:
        env.pop("SE_EPHE_PATH", None)
    subprocess.run([exe, "--o0", out] + extra.split() + args.split(),
                   cwd=d, stdout=subprocess.DEVNULL,
                   stderr=subprocess.DEVNULL, timeout=180, env=env)
    return out


def parse(p):
    """返回 {对象名: 黄经总度数}"""
    if not os.path.exists(p):
        return {}
    raw = open(p, "rb").read()
    txt = raw.decode("utf-16" if raw[:2] in (b"\xff\xfe", b"\xfe\xff")
                     else "utf-8-sig", errors="replace")
    d = {}
    for line in txt.replace("\r\n", "\n").splitlines():
        if not line.startswith("/YF"):
            continue
        w = line.split()
        if len(w) < 5:
            continue
        try:
            deg_in_sign = float(w[2])
            sign = w[3]
            minutes = float(w[4].rstrip(","))
        except ValueError:
            continue
        if sign not in SIGN_ABBR:
            continue
        d[w[1]] = SIGN_ABBR.index(sign) * 30.0 + deg_in_sign + minutes / 60.0
    return d


def diff_arcsec(a, b):
    """两档黄经差（弧秒），已做 360° 环绕修正"""
    d = a - b
    while d > 180.0:
        d -= 360.0
    while d < -180.0:
        d += 360.0
    return d * 3600.0


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--exe", default=DEFAULT_EXE)
    ap.add_argument("--dir-a", default=None,
                    help="A 档运行目录（默认：自动创建的临时目录）")
    ap.add_argument("--dir-b", default=None,
                    help="B 档运行目录（默认：自动创建的临时目录）")
    ap.add_argument("--ephe-a",
                    default=os.path.join(os.path.dirname(
                        os.path.dirname(os.path.abspath(__file__))),
                        "test", ".ephe_none"),
                    help="A 档的 SE_EPHE_PATH：空目录 → 强制 Moshier 内置档")
    args = ap.parse_args()

    if not os.path.exists(args.exe):
        print("ERROR: CLI 不存在: %s" % args.exe)
        return 2
    # 运行目录：未指定则自动建真实（非 MSYS 虚拟）临时目录，用完清理
    tmp = []
    if not args.dir_a:
        args.dir_a = tempfile.mkdtemp(prefix="absA_")
        tmp.append(args.dir_a)
    if not args.dir_b:
        args.dir_b = tempfile.mkdtemp(prefix="absB_")
        tmp.append(args.dir_b)
    if not os.path.isdir(args.ephe_a):
        print("ERROR: 空星历目录不存在（用于强制 Moshier 档）: %s" % args.ephe_a)
        return 2
    for d in (args.dir_a, args.dir_b):
        if not os.path.isdir(d):
            print("ERROR: 目录不存在: %s" % d)
            return 2
    try:
        return _run(args)
    finally:
        for d in tmp:
            shutil.rmtree(d, ignore_errors=True)


def _run(args):
    print("=" * 80)
    print("星历档位对账：A=Moshier 内置档(SE_EPHE_PATH=%s)  B=部署档(data/ephe → DE431)"
          % args.ephe_a)
    print("=" * 80)

    worst = {}
    rows = []
    for scene, cmdline in SCENES:
        a = parse(run_cli(args.exe, args.dir_a, scene, cmdline, ephe=args.ephe_a))
        b = parse(run_cli(args.exe, args.dir_b, scene, cmdline))
        if not a or not b:
            print("%-16s [SKIP] 输出缺失 (a=%d b=%d)" % (scene, len(a), len(b)))
            continue
        cells = []
        for o in OBJ_ORDER:
            if o in a and o in b:
                e = diff_arcsec(a[o], b[o])
                cells.append((o, e))
                worst.setdefault(o, []).append((abs(e), scene))
        if not cells:
            continue
        mo, me = max(cells, key=lambda x: abs(x[1]))
        rows.append((scene, mo, me, cells))
        flag = "OK " if abs(me) <= WARN_ARCSEC else (
            "WARN" if abs(me) <= FAIL_ARCSEC else "FAIL")
        print("%-16s %-4s max=%-4s %+8.3f\"" % (scene, flag, mo, me))

    if not rows:
        print("无有效结果")
        return 1

    print("\n逐对象最大偏差（跨 8 场景，单位：角秒）")
    print("-" * 80)
    rank = sorted(((max(v)[0], o) for o, v in worst.items()), reverse=True)
    for m, o in rank:
        sc = max(worst[o])[1]
        tag = "OK  " if m <= WARN_ARCSEC else ("WARN" if m <= FAIL_ARCSEC else "FAIL")
        print("  %-5s %-5s max=%9.3f\"   worst=%s" % (o, tag, m, sc))

    # 逐对象的全局最大偏差（跨场景）
    gworst = {o: max(v)[0] for o, v in worst.items()}
    gscene, _mo, gmax, _cells = max(rows, key=lambda r: abs(r[2]))
    gmax = max(abs(gmax), max(gworst.values()))

    print("\n" + "=" * 80)
    # ★ 档位生效性判定（2026-09-15 起的核心用途）：
    #   部署 data/ephe 后，A 档（强制 Moshier）与 B 档（DE431）**必须**有可观测
    #   差异；若两档逐位相同，说明数据文件没被读到（exe 目录旁 ephe/ 缺失或
    #   SE_EPHE_PATH 被污染），此时本工具会静默"PASS"—— 必须判为失败。
    if gmax < 1e-4:
        print("结论：FAIL —— A/B 两档逐位相同（max %.3e\"），说明**星历数据文件未生效**。"
              % gmax)
        print("      检查：exe 目录旁是否存在 ephe/（CMake ephe_data 目标部署）、"
              "或 SE_EPHE_PATH 是否被污染。")
        print("      参考：docs/ACCURACY-BASELINE.md §6")
        return 1
    if gmax <= FAIL_ARCSEC * 5:
        print("结论：PASS —— 星历档位对账正常，部署档 = DE431 文件制（业界标杆 0.001\"）")
        print("      A(Moshier) vs B(DE431) max = %.3f\" @ %s —— 该差值正是本仓相对"
              % (gmax, gscene))
        print("      Moshier 档的精度提升幅度，量级与 Moshier 已知误差一致。")
        return 0
    print("结论：FAIL —— max %.3f\" @ %s 超出 Moshier→DE431 的已知差异范围，需排查。"
          % (gmax, gscene))
    return 1


if __name__ == "__main__":
    sys.exit(main())
