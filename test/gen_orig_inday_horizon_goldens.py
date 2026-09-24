#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""gen_orig_inday_horizon_goldens.py — 用**原版 astrolog32 3.51 console 变体**生成
`-Zd`（日内地平升落搜索 / in-day horizon rise/set/culmination）的真金样。

可达性：`case 'Z'` 在顶层 CLI switch（astrolog.cpp:22001）：
    if (ch1 == 'd' && ch2 != 'e') SwitchF(us.fHorizonSearch);
    SwitchF(us.fHorizon);
⇒ `-Zd` **CLI 完全可达**，且 us.fHorizon 同被置位 ⇒ 调用 ChartInDayHorizon()
（astrolog.cpp:41646-41648），属「原版 exe 可达 → 真金样」一类
（同 gen_orig_orbit/horizon/sector/astrograph_goldens.py）。

★ 数值通道：原版 `-os <path>`（屏幕风格输出，UTF-16LE + BOM）。
★ 与 -L 同理，`-Zd` 在 `-qb` 下只落升落表（无 @0203 主盘、无额外表头），fixture
  存的是**原版裸表**，verify_cli 用 `_IND_GOLDEN_RE` 逐事件行解析即可。

★ 对象集依赖 ignore1[] 运行时态（默认含 16 恒星 + 行星 + 日月 + 8 宫主星等），
  无法纯静态推断；以原版 -Zd -os 文本为金样、按 (objRank, type) 位置化比对，
  对象集不符立即暴露（同 -L0 纪律：宁可缺，不给错数据）。

★ 升/落事件行尾带方向向量 "(0.59n 1.00e)"，中天事件(culm)无该括号 —— _IND_GOLDEN_RE
  已把末尾括号组设为可选，两种事件都能解析。

用法:
    python test/gen_orig_inday_horizon_goldens.py [path/to/astrolog32-golden.exe]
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


_RUN_SEQ = [0]


def run_orig_os(exe, args):
    """`-os <path>` 落盘（UTF-16LE + BOM），在原版 run 目录执行。

    用**唯一文件名**避免预删（宿主对 golden run 目录的删除有安全闸门）；
    原版 exe 以写模式打开目标，故文件总被本次运行覆盖。"""
    _RUN_SEQ[0] += 1
    path = os.path.join(RUN_DIR, "_gold_zd_%d.dat" % _RUN_SEQ[0])
    proc = subprocess.run([exe] + args + ["-os", path],
                          cwd=RUN_DIR, capture_output=True, timeout=300)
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


# 8 场景与 @0203 基准盘一一对应（同 -qb 8 参），与 gen_orig_*.py 同源。
# 纬度跨度刻意覆盖：北极圈(78N, 触发 PolarMCflip 极区分支)、南半球、赤道、东西半球。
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
    ("arctic-2020", "北极圈 2020-12-21 12:00（近极点，PolarMCflip 极区分支）",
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
        body = run_orig_os(exe, qb + ["-Zd"])
        write(sid, "inday-horizon", "inday-horizon",
              "%s [日内地平升落表]" % desc,
              qb + ["--inday-horizon"], body,
              "original -os 裸表（无 @0203）+ -Zd")
        n += 1
    print("done: %d inday-horizon original-golden fixtures written to %s" % (n, OUT))


if __name__ == "__main__":
    main()
