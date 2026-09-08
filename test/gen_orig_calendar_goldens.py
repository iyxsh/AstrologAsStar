#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""gen_orig_calendar_goldens.py — 用**原版 astrolog32 3.51 console 变体**生成
日历 / 星历的真金样（P0，gCalendar=7 / gEphemeris=10）。

与 gen_mode_goldens.py 的区别（重要）：
  * gen_mode_goldens.py 用**重构 CLI 自身输出**作审批基线（Feathers 特征测试），
    适用于原版 CLI 不可达的模式（法达/生物节律等，-YY 双位数开关限制）。
  * 本脚本用**原版 exe** 落盘（真金样），适用于原版 `-K`/`-E` **可达**的模式：
      -K        → gCalendar=7  年历（4 行 × 3 月）
      -E        → gEphemeris=10 单月星历
      -Ey / -EY<n> → 整年 / n 年星历

星历列裁剪：原版默认列含 75 个恒星列（Zeta/Alcy/…），这些列在金样环境中因未
加载 sefstars.txt 恒为 ` 0Ar00`（**环境相关、非算法**），故按名剔除，只保留
golden 主链实际可算的 11 列 Sun..Pluto + NoNode（见 core/ephemtable.h 注释）。
裁剪采用与渲染同构的**定宽切片**（表头列起于 8、宽 7；数据列起于 9、宽 7）。

Usage:
    python test/gen_orig_calendar_goldens.py [path/to/astrolog32-golden.exe]
"""
import os
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "test", "golden")
RUN_DIR = r"E:/data/astrolog_golden/run"

# golden 主链实际可算列（core/ephemtable.h 同源，勿单边修改）
KEEP = ["Sun", "Moon", "Merc", "Venu", "Mars", "Jupi", "Satu", "Uran",
        "Nept", "Plut", "NoNo"]

HDR_OFF, HDR_W = 8, 7     # 表头列：起于 8，宽 7，名在 [2:6]
DAT_OFF, DAT_W = 9, 7     # 数据列：起于 9，宽 7（6 字符值 + 1 逆行标记）

MONTHS = ["January", "February", "March", "April", "May", "June", "July",
          "August", "September", "October", "November", "December"]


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


def run_orig(exe, args, outname):
    """在原版 exe 的 run 目录执行，用 -os 落盘后读回。"""
    proc = subprocess.run([exe] + args + ["-os", outname],
                          cwd=RUN_DIR, capture_output=True, timeout=180)
    if proc.returncode != 0:
        raise RuntimeError("golden exe exited %d: %s" %
                           (proc.returncode, proc.stderr.decode("utf-8", "replace")))
    path = os.path.join(RUN_DIR, outname)
    with open(path, "rb") as f:
        raw = f.read()
    # 原版 console 变体以 UTF-16LE(+BOM) 落盘；个别场景可能为 UTF-8/ANSI。
    if raw[:2] in (b"\xff\xfe", b"\xfe\xff"):
        text = raw.decode("utf-16", errors="replace")
    else:
        text = raw.decode("utf-8", errors="replace")
    return text.replace("\r\n", "\n")


def header_columns(line):
    """按定宽切片解析表头列名。"""
    names = []
    k = 0
    while HDR_OFF + HDR_W * k + 6 <= len(line):
        cell = line[HDR_OFF + HDR_W * k: HDR_OFF + HDR_W * k + HDR_W]
        names.append(cell[2:6].strip())
        k += 1
    return names


def strip_ephem(text):
    """剔除恒星列（只保留 KEEP），保持定宽布局不变。"""
    out = []
    keep_idx = None
    for ln in text.splitlines():
        if ln.startswith("Mo/Dy/Yr"):
            names = header_columns(ln)
            keep_idx = [i for i, nm in enumerate(names) if nm in KEEP]
            missing = [nm for nm in KEEP if nm not in names]
            if missing:
                print("  WARN: missing columns %s" % missing)
            out.append("Mo/Dy/Yr" + "".join(
                "  %-4s " % names[i] for i in keep_idx).rstrip())
            continue
        if keep_idx is None or not ln.strip():
            continue
        date = ln[:8]
        cells = []
        ok = True
        for i in keep_idx:
            off = DAT_OFF + DAT_W * i
            if off + 6 > len(ln):
                ok = False
                break
            cells.append(ln[off:off + 7])
        if not ok:
            continue
        out.append(date + " " + "".join(cells).rstrip())
    return "\n".join(out) + "\n"


def write(sid, mode, desc, cmd_args, body, source):
    path = os.path.join(OUT, "%s.%s.golden.txt" % (sid, mode))
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write("# golden: %s\n" % desc)
        f.write("# mode: %s\n" % mode)
        f.write("# cmd: %s\n" % " ".join(cmd_args))
        f.write("# source: %s\n" % source)
        f.write(body if body.endswith("\n") else body + "\n")
    print("  wrote %s" % os.path.basename(path))


# id, 说明, -qb 8 参
SCENARIOS = [
    ("cal-2026-bj", "中国北京 2026-09-08 12:00 CST(+8) 当前年",
     ["-qb", "9", "8", "2026", "12:00", "0", "-8", "-116:23", "39:54"]),
    ("cal-2024-leap", "闰年 2024-02-29 12:00 CST(+8)",
     ["-qb", "2", "29", "2024", "12:00", "0", "-8", "-116:23", "39:54"]),
    ("cal-1900-century", "非闰世纪年 1900-03-01 12:00 CST(+8)",
     ["-qb", "3", "1", "1900", "12:00", "0", "-8", "-116:23", "39:54"]),
    ("cal-2000-leap-century", "闰世纪年 2000-02-29 12:00 CST(+8)",
     ["-qb", "2", "29", "2000", "12:00", "0", "-8", "-116:23", "39:54"]),
    ("cal-1958-bj", "中国北京 1958-07-04 12:01 CST(+8) 主样本",
     ["-qb", "7", "4", "1958", "12:01", "0", "-8", "-116:23", "39:54"]),
    ("cal-1582-j2g", "儒略→格里历换历月 1582-10-01 12:00（跳过 10 天）",
     ["-qb", "10", "1", "1582", "12:00", "0", "-0", "0:00", "51:28"]),
]

# 星历场景：id, 说明, -qb 8 参, 原版开关, 重构 CLI 等价开关
EPHEM_SCENARIOS = [
    ("eph-2026-09", "北京 2026-09 单月星历 12:00 CST(+8)",
     ["-qb", "9", "8", "2026", "12:00", "0", "-8", "-116:23", "39:54"],
     ["-E"], ["--ephemeris"]),
    ("eph-1958-07", "北京 1958-07 单月星历 12:01 CST(+8)",
     ["-qb", "7", "4", "1958", "12:01", "0", "-8", "-116:23", "39:54"],
     ["-E"], ["--ephemeris"]),
    ("eph-2024-02", "北京 闰月 2024-02 星历 12:00 CST(+8)",
     ["-qb", "2", "29", "2024", "12:00", "0", "-8", "-116:23", "39:54"],
     ["-E"], ["--ephemeris"]),
    ("eph-2026-year", "北京 2026 全年星历 12:00 CST(+8)（-Ey）",
     ["-qb", "9", "8", "2026", "12:00", "0", "-8", "-116:23", "39:54"],
     ["-Ey"], ["--ephemeris", "1"]),
]


def main():
    exe = find_exe(sys.argv[1] if len(sys.argv) > 1 else None)
    print("original exe: %s" % exe)
    if not os.path.isdir(OUT):
        os.makedirs(OUT)
    n = 0

    for sid, desc, qb in SCENARIOS:
        body = run_orig(exe, qb + ["-K"], "_gold_k.txt")
        if "January" not in body:
            print("  (skip calendar for %s — no output)" % sid)
            continue
        write(sid, "calendar-year", desc, qb + ["--calendar-year"], body,
              "original -K (gCalendar=7)")
        n += 1

    for sid, desc, qb, sw, our_sw in EPHEM_SCENARIOS:
        body = run_orig(exe, qb + sw, "_gold_e.txt")
        if "Mo/Dy/Yr" not in body:
            print("  (skip ephemeris for %s — no output)" % sid)
            continue
        write(sid, "ephemeris", desc, qb + our_sw, strip_ephem(body),
              "original %s (gEphemeris=10)" % " ".join(sw))
        n += 1

    print("done: %d original-golden fixtures written to %s" % (n, OUT))


if __name__ == "__main__":
    main()
