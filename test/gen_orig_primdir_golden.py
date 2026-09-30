#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""gen_orig_primdir_golden.py — 由**原版 astrolog32 3.51 console 变体**的 `-pd`
（主限方向 / Primary Directions）整表**过滤派生**出 PD 金样。

可达性：PD 表**无原版顶层 CLI 通道**（`wi.nMode=gPrimDirs` 仅菜单 handler
astrolog.cpp:28263）⇒ 金样须走 golden 变体驱动自有开关 `--pd <file>`
（`E:/data/astrolog_golden/src/golden_main.cpp`：前置 OptionsInit + us.fPrimDirs=TRUE
+ PrintPrimDirToText=TRUE + DoPD=1 + options.subprimarydir=1；落盘 UTF-16LE+BOM，
绕开剪贴板）。该开关**仅置位、不改算法** ⇒ 不破坏「原版 exe 直出」口径。

★ 本 fixture 是**派生金样**（继 influence 族之后第二类「非原版 exe 直出」）：
  原版 `-pd` 只出**整表**（该盘 122 数据行，含互行星 / 平行 / 次限），而 PD 切片
  按覆盖范围**机械过滤**：
  - PD-1a（zodiacal 主限方向至角度 significator{MC,Asc,Dsc,IC} + terms）；
  - PD-1b（互行星合相：promissor 首词 = Conjunctio 且 significator ∈ 行星名；
    默认 zodpromsigasps[1]=FALSE ⇒ 互行星只出合相，见 newChart.h:11429）。
  判据见 `docs/REFACTOR-ALIGN-PLAN.md` §P4-A13。

★ SecMotion：原版 `options.pdsecmotion` 默认 TRUE ⇒ 整表内已含 Moon 的
  Secondary Motion 修正（`calcZodSM` / `calcArcWithSM`）；过滤保留其方向行，
  故 AAS 亦须实现。

用法:
    python test/gen_orig_primdir_golden.py [path/to/astrolog32-golden.exe]
"""
import os
import re
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "test", "golden")
RUN_DIR = r"E:/data/astrolog_golden/run"

# 主样本：北京 1958-07-04 12:01 CST(+8)（与 bj-1958-1204.* 其余金样同盘）
QB_ARGS = ["-qb", "7", "4", "1958", "12:01", "0", "-8", "-116:23", "39:54"]
FIXTURE = os.path.join(OUT, "bj-1958-1204.primdir.golden.txt")

ANGLES = {"MC", "Asc", "Dsc", "IC"}
PLANETS = {"Sun", "Moon", "Mercury", "Venus", "Mars", "Jupiter", "Saturn",
           "Uranus", "Neptune", "Pluto", "AscNode", "DescNode"}
PARALLEL = {"Parallel", "Contraparallel"}
# 相位名集合（与 astroproject/src/core/primdir.cpp kAspectNames 对齐）。
# PD-1b 互行星合相（Conjunctio）+ PD-1c 互行星相位方向（其余非合相相位名）的 promissor
# 首词都在此集合内；"(Sign) Planet" 合相式（golden 显示如 "(Sagittarius) Saturn"）首词为
# "(Sagittarius)" 不在集合 ⇒ 仍排除（与 PD-1b 既有金样口径一致）。
ASPECT_NAMES = {
    "Conjunctio", "Semisextil", "Semiquadrat", "Sextil", "Quintile",
    "Quadrat", "Trigon", "Sesquiquadrat", "Biquintile", "Quinqunx", "Oppositio",
}
ROW_RE = re.compile(
    r"^(Z)\s+(.*?)\s+D -->\s+(\S+)\s+(\d+\.\d+)\s+\t"
    r"(\d{4}\.\d{2}\.\d{2} - \d{2}:\d{2}:\d{2})")

HEADER = [
    "# golden: 中国北京 1958-07-04 12:01 CST(+8) 主样本 [主限方向 PD-1a+PD-1b+PD-1c：zodiacal 至 Asc/MC + terms + 互行星合相 + 互行星相位方向]",
    "# mode: primdir",
    "# cmd: " + " ".join(QB_ARGS) + " --primdir",
    "# source: 原版 astrolog32 3.51 console 变体 -pd 全表过滤派生（zodiacal + 角度 "
    "significator{MC,Asc,Dsc,IC} + terms + 互行星合相（prom 首词=Conjunctio 且 sig∈行星名；"
    "zodpromsigasps[1]=FALSE ⇒ 互行星仅合相）+ 互行星相位方向（prom 首词∈ASPECT_NAMES 非合相 "
    "相位名，来自 calcZodPromAspsInterPlanetary）+ 非平行；pdsecmotion 默认 TRUE ⇒ Moon "
    "Secondary Motion 修正）。派生依据见 docs/REFACTOR-ALIGN-PLAN.md §P4-A13。",
    "PlacidianSemiArc",
    "StaticKey:",
    "Ptolemy 1deg 00min 00sec",
]


def find_exe(arg):
    if arg:
        return arg
    cand = [
        os.path.join(RUN_DIR, "astrolog32-golden.exe"),
        r"E:/data/astrolog_golden/astrolog32.exe",
    ]
    for c in cand:
        if os.path.exists(c):
            return c
    sys.exit("error: original astrolog32-golden.exe not found; pass path as argv[1]")


def promissor_aspect(prom):
    prom = prom.strip()
    m = re.match(r"^\((.*?)\)\s+(.*)$", prom)
    if m:
        return "(%s)" % m.group(1)
    return prom.split(None, 1)[0]


def run_golden_pd(exe, out_path):
    """`--pd <path>` 落盘（UTF-16LE + BOM），在原版 run 目录执行。"""
    proc = subprocess.run([exe] + QB_ARGS + ["--pd", out_path],
                          cwd=RUN_DIR, capture_output=True, timeout=300)
    if proc.returncode != 0 or not os.path.exists(out_path):
        sys.exit("error: golden --pd failed (rc=%d): %s" %
                 (proc.returncode, proc.stderr.decode("utf-8", "replace")))


def main():
    exe = find_exe(sys.argv[1] if len(sys.argv) > 1 else None)
    tmp = os.path.join(RUN_DIR, "_gold_pd.dat")
    run_golden_pd(exe, tmp)

    with open(tmp, "rb") as f:
        raw = f.read()
    text = raw.decode("utf-16", "replace")
    if text and text[0] == "\ufeff":
        text = text[1:]

    rows, total = [], 0
    for ln in text.splitlines():
        ln = ln.rstrip("\r\n")
        m = ROW_RE.match(ln)
        if not m:
            continue
        total += 1
        if promissor_aspect(m.group(2)) in PARALLEL:
            continue
        sig = m.group(3)
        if sig in PLANETS:
            # PD-1b/PD-1c 互行星：promissor 首词须为相位名
            # （Conjunctio=PD-1b 合相；其余=PD-1c 相位方向；"(Sign) Planet" 合相式不在范围）
            if promissor_aspect(m.group(2)) not in ASPECT_NAMES:
                continue
        elif sig not in ANGLES:
            continue
        rows.append(ln)

    with open(FIXTURE, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(HEADER) + "\n")
        f.write("\n".join(rows) + "\n")
    print("wrote %s : %d PD rows (filtered from %d golden rows)"
          % (FIXTURE, len(rows), total))


if __name__ == "__main__":
    main()
