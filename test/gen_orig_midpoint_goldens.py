#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""gen_orig_midpoint_goldens.py — 用**原版 astrolog32 3.51 console 变体**生成
`-m` 中点列表（正式）的真金样。

可达性：原版 `-m` 在**顶层 CLI switch** 直接置位（`SwitchF(us.fMidpoints)`，与
`-S`/`-Z`/`-l` 同区块）⇒ **CLI 完全可达** ⇒ 属「原版 exe 可达 → 真金样」一类
（同 gen_orig_orbit_goldens.py / gen_orig_horizon_goldens.py / gen_orig_sector_goldens.py）。

★ 原版 `-m` 是**替换式**输出：`-m -os` 只落中点列表（人类可读表，每行
`N:  <SzZodiac>  <obj1> (Sign) & (Sign) <obj2>  -  X°YY' degree span.`），
**不含** @0203 主盘。本仓 CLI 是**追加式**（`--midpoint-list` 在 @0203 主盘后
追加 @0613 块）⇒ verify_cli 的 `parse_midpoint` 用 `@0613` 标记兼容两态
（有标记走 tab 机读块，无标记走人类表逐行正则）。故 fixture 存的是**原版裸表**，
无需切片。

★ 本仓 --midpoint-list 仅输出 @0613 机读块（9 列 TSV：count mid_deg obj1 obj2
sign1 sign2 ret1 ret2 span_arcmin）。verify_cli 解析 golden 人类表每行的中點黄经
（SzZodiac 形式）与跨度（X°YY' degree span.），与本仓 @0613 块逐行对拍：
中点黄经两者均 = floor(l*60)/60（弧分量化）⇒ 数值一致；跨度均为
(int)(MinDistance*60) 截断 ⇒ 整数一致。

数值通道：原版 `-os <path>`（屏幕风格输出，UTF-16LE + BOM）。
★ 星历档位：强制 SE_EPHE_PATH 指向空目录（test/.ephe_none）⇒ SwissEph 回退内置
Moshier 档，与原版 run 目录自带的 seas_18/semo_18/sepl_18 同档，且与本仓 AAS 在
data/ephe 为空时的 Moshier 回退一致（verify 运行时须 ALLOW_MOSEPH=1）。

用法:
    python test/gen_orig_midpoint_goldens.py [path/to/astrolog32-golden.exe]
"""
import os
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "test", "golden")
RUN_DIR = r"E:/data/astrolog_golden/run"
EPHE_NONE = os.path.join(ROOT, "test", ".ephe_none")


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


_RUN_SEQ = [0]


def run_orig_os(exe, args):
    """`-os <path>` 落盘（UTF-16LE + BOM），在原版 run 目录执行。

    用**唯一文件名**避免预删（宿主对 golden run 目录的删除有安全闸门）；
    原版 exe 以写模式打开目标，故文件总被本次运行覆盖。强制 Moshier 档。"""
    _RUN_SEQ[0] += 1
    path = os.path.join(RUN_DIR, "_gold_mid_%d.dat" % _RUN_SEQ[0])
    env = os.environ.copy()
    env["SE_EPHE_PATH"] = EPHE_NONE
    proc = subprocess.run([exe] + args + ["-os", path],
                          cwd=RUN_DIR, env=env,
                          capture_output=True, timeout=180)
    if proc.returncode != 0:
        raise RuntimeError("golden exe exited %d: %s" %
                           (proc.returncode, proc.stderr.decode("utf-8", "replace")))
    if not os.path.exists(path):
        raise RuntimeError("golden exe produced no -os output for %s" % path)
    with open(path, "rb") as f:
        raw = f.read()
    if raw[:2] in (b"\xff\xfe", b"\xfe\xff"):
        text = raw.decode("utf-16", errors="replace")
    else:
        text = raw.decode("utf-8-sig", errors="replace")
    return text.replace("\r\n", "\n")


def write(sid, suffix, mode, desc, cmd_args, body, source):
    path = os.path.join(OUT, "%s.%s.golden.txt" % (sid, suffix))
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write("# golden: %s\n" % desc)
        f.write("# mode: %s\n" % mode)
        f.write("# cmd: %s\n" % " ".join(cmd_args))
        f.write("# source: %s\n" % source)
        f.write(body if body.endswith("\n") else body + "\n")
    print("  wrote %s" % os.path.basename(path))


# 8 场景与 @0203 基准盘一一对应（同 -qb 8 参），与 gen_orig_*_goldens.py 同源。
SCENARIOS = [
    ("bj-1958-1204", "中国北京 1958-07-04 12:01 CST(+8) 主样本",
     ["-qb", "7", "4", "1958", "12:01", "0", "-8", "-116:23", "39:54"]),
    ("ny-2000-dst", "纽约 2000-06-15 12:00 EDT(-4) 夏令时",
     ["-qb", "6", "15", "2000", "12:00", "1", "+5", "74:00", "40:45"]),
    ("lon-1900", "格林尼治 1900-01-01 00:00 GMT",
     ["-qb", "1", "1", "1900", "0:00", "0", "0", "0:00", "51:28"]),
    ("lon-2100", "格林尼治 2100-07-04 12:01 GMT（+100 年历元）",
     ["-qb", "7", "4", "2100", "12:01", "0", "0", "0:00", "51:28"]),
    ("syd-1999-dst", "悉尼 1999-03-01 10:00 夏令时（南半球）",
     ["-qb", "3", "1", "1999", "10:00", "1", "-10", "-151:13", "-33:52"]),
    ("arctic-2020", "北极圈 2020-12-21 12:00（近极点，Placidus 反转）",
     ["-qb", "12", "21", "2020", "12:00", "0", "-1", "-15:00", "78:00"]),
    ("shanghai-1988", "上海 1988-08-08 08:08 CST(+8)",
     ["-qb", "8", "8", "1988", "8:08", "0", "-8", "-121:28", "31:14"]),
    ("la-1969-negzone", "洛杉矶 1969-07-20 20:17 PST(-8)",
     ["-qb", "7", "20", "1969", "20:17", "1", "+8", "118:15", "34:03"]),
]

# (原版开关, fixture 后缀, mode 名, 中文形态描述)
FORMS = [
    (["-m"], "midpoint-list", "midpoint-list", "中点列表正式表（原版替换式输出，忠实 -m）"),
]


def main():
    exe = find_exe(sys.argv[1] if len(sys.argv) > 1 else None)
    print("original exe: %s" % exe)
    if not os.path.isdir(OUT):
        os.makedirs(OUT)
    n = 0
    for sid, desc, qb in SCENARIOS:
        for sw, suffix, mode, formdesc in FORMS:
            body = run_orig_os(exe, qb + sw)
            cli_sw = ["--midpoint-list"]
            write(sid, suffix, mode, "%s [%s]" % (desc, formdesc),
                  qb + cli_sw, body,
                  "original -os 裸表（无 @0203）+ %s" % " ".join(sw))
            n += 1
    print("done: %d midpoint original-golden fixtures written to %s" % (n, OUT))


if __name__ == "__main__":
    main()
