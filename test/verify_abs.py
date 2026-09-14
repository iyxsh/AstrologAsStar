# -*- coding: utf-8 -*-
"""绝对精度对账（absolute accuracy reconciliation）。

与 test/verify_cli.py 的分工
----------------------------
* ``verify_cli.py`` —— **相对契约**：本仓输出 vs 原版 golden 3.51 exe，
  回答「重构是否忠实于原版」。这是字节级契约，但不保证「原版=业界真值」。
* ``verify_abs.py`` —— **绝对精度**：同一份本仓二进制在两种数据档位下自比，
  回答「本仓/原版这一系离业界标杆有多远」。

为什么这样设计
--------------
业界标杆（astro.com / Solar Fire / Kepler / Astro-Seek / Kerykeion 等）
几乎全部以 Astrodienst 的 Swiss Ephemeris **DE431 压缩文件制（.se1）**为基准。
Astrodienst 官方口径（astro.com/swisseph/swephinfo_g.htm）：
  * Swiss Ephemeris 文件制：与 JPL DE431 一致到 **0.001 角秒**；
  * 内置 Moshier（无数据文件时自动回退）：行星优于 **0.1 角秒**、月亮约 **3 角秒**。
本仓仓库内默认不含任何 .se1，运行时 SwissEph 自动回退 Moshier —— 因此
「本仓 == 原版 golden」只证明忠实，不证明精确。本脚本量化这之间的差距。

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
    PASS  : 全场景 max|err| <= 0.01"（DE431 档自比，应 ~0）
    WARN  : 0.01" < max <= 1.0"（Moshier 常态，外行星可达 0.5"）
    FAIL  : max > 1.0"（未来/远古日期 Moshier 会超，如 2100 年海王星 2.26"）
"""
import argparse
import os
import subprocess
import sys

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


def run_cli(exe, d, tag, args, extra=""):
    out = os.path.join(d, "abs_%s.txt" % tag)
    if os.path.exists(out):
        os.remove(out)
    subprocess.run([exe, "--o0", out] + extra.split() + args.split(),
                   cwd=d, stdout=subprocess.DEVNULL,
                   stderr=subprocess.DEVNULL, timeout=180)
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
    ap.add_argument("--dir-a", default=r"E:/data/_ephnone",
                    help="无 .se1 目录（本仓现状 = Moshier）")
    ap.add_argument("--dir-b", default=r"E:/data/_ephtmp",
                    help="含 .se1 目录（业界标杆 = DE431）")
    args = ap.parse_args()

    if not os.path.exists(args.exe):
        print("ERROR: CLI 不存在: %s" % args.exe)
        return 2
    for d in (args.dir_a, args.dir_b):
        if not os.path.isdir(d):
            print("ERROR: 目录不存在: %s" % d)
            return 2

    print("=" * 80)
    print("绝对精度对账：本仓现状(%s) vs 业界标杆(%s)" % (args.dir_a, args.dir_b))
    print("=" * 80)

    worst = {}
    rows = []
    for scene, cmdline in SCENES:
        a = parse(run_cli(args.exe, args.dir_a, scene, cmdline))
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

    gscene, _mo, gmax, _cells = max(rows, key=lambda r: abs(r[2]))
    print("\n" + "=" * 80)
    if abs(gmax) <= WARN_ARCSEC:
        print("结论：PASS —— 与业界标杆 DE431 一致（max %.3e\" @ %s）"
              % (abs(gmax), gscene))
        return 0
    if abs(gmax) <= FAIL_ARCSEC:
        print("结论：WARN —— Moshier 档，常态偏差（max %.3f\" @ %s）"
              % (abs(gmax), gscene))
        print("      建议：部署 .se1 数据文件以达业界标杆（见 docs/ACCURACY-BASELINE.md）")
        return 0
    print("结论：FAIL —— max %.3f\" @ %s 已超出 Moshier 常态，必须部署 .se1"
          % (abs(gmax), gscene))
    return 1


if __name__ == "__main__":
    sys.exit(main())
