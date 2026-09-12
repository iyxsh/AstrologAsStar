#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""gen_navamsa_goldens.py — 用**原版 astrolog32 3.51 console 变体**生成九分盘
（D9 / gNavamsa=54）的真金样。

可达性（P2 分盘族里唯一走真金样的模式，见 REFACTOR-ALIGN-PLAN P2 段）：
  原版开关 `-9`（us.fNavamsa）在命令行**可达** —— 它对 cp0.longitude[0..cObj]
  全量做 Navamsa() 映射后重算宫内位置。与 gen_orig_calendar_goldens.py 同属
  「原版 exe 可达 → 真金样」一类（对照 gen_mode_goldens.py 的 Feathers 自产基线）。

数值通道：`-os` 只到角分精度，本脚本改用 golden_main 自有 `--o0 <path>` 通道
（与 8 份 @0203 基准金样同源），落 **UTF-8(+BOM)** 的 9 位小数 @0203 表。

输出表与基准盘**同构**（`@0203` + `/zi "" ""` + `/YF` 行），故 verify_cli.py 直接
复用 `cmp_natal`（mode 声明为 `navamsa`）。角度对象的 distance 列本就列在
`SKIP_DIST`（engine gap，与分析基准盘同一口径），无需特殊处理。

用法:
    python test/gen_navamsa_goldens.py [path/to/astrolog32-golden.exe]
"""
import os
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "test", "golden")
RUN_DIR = r"E:/data/astrolog_golden/run"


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


def run_orig_o0(exe, args, outname):
    """--o0 通道落 9 位小数 @0203 表（UTF-8+BOM），在原版 run 目录执行。"""
    path = os.path.join(RUN_DIR, outname)
    if os.path.exists(path):
        os.remove(path)
    proc = subprocess.run([exe, "--o0", path] + args,
                          cwd=RUN_DIR, capture_output=True, timeout=180)
    if proc.returncode != 0:
        raise RuntimeError("golden exe exited %d: %s" %
                           (proc.returncode, proc.stderr.decode("utf-8", "replace")))
    if not os.path.exists(path):
        raise RuntimeError("golden exe produced no --o0 output for %s" % outname)
    with open(path, "rb") as f:
        raw = f.read()
    if raw[:2] in (b"\xff\xfe", b"\xfe\xff"):
        text = raw.decode("utf-16", errors="replace")
    else:
        text = raw.decode("utf-8-sig", errors="replace")
    return text.replace("\r\n", "\n")


def write(sid, desc, cmd_args, body, source):
    path = os.path.join(OUT, "%s.navamsa.golden.txt" % sid)
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write("# golden: %s\n" % desc)
        f.write("# mode: navamsa\n")
        f.write("# cmd: %s\n" % " ".join(cmd_args))
        f.write("# source: %s\n" % source)
        f.write(body if body.endswith("\n") else body + "\n")
    print("  wrote %s" % os.path.basename(path))


# 场景表与 8 份 @0203 基准盘一一对应（同 -qb 8 参），便于同源对拍。
# id, 说明, -qb 8 参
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


def main():
    exe = find_exe(sys.argv[1] if len(sys.argv) > 1 else None)
    print("original exe: %s" % exe)
    if not os.path.isdir(OUT):
        os.makedirs(OUT)
    n = 0
    for sid, desc, qb in SCENARIOS:
        body = run_orig_o0(exe, qb + ["-9"], "_gold_nav.dat")
        if "@0203" not in body:
            print("  (skip navamsa for %s — no output)" % sid)
            continue
        write(sid, desc, qb + ["--navamsa"], body,
              "original --o0 + -9 (gNavamsa=54 / us.fNavamsa)")
        n += 1
    print("done: %d navamsa original-golden fixtures written to %s" % (n, OUT))


if __name__ == "__main__":
    main()
