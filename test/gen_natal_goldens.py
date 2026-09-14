#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""gen_natal_goldens.py — 用**原版 astrolog32 3.51 console 变体**重建 natal 族
真金样（基础盘 / -U 真实恒星 / -c NN 宫位系矩阵，共 64 份）。

为什么需要本脚本
----------------
这 64 份是最早的一批 @0203 基准盘，历史上由一次性脚本产出，**生成器未入库**
（git 全历史中 test/*.py 只出现过 5 个 gen_*_goldens.py，均不覆盖 natal 族）。
补齐 data/ephe 星历数据文件后运行时由 Moshier 档升到 DE431 档
（见 docs/ACCURACY-BASELINE.md），这批金样无法自动跟随，必须重建。

设计原则（可回归、不臆造）
--------------------------
* **只重建数据体，头部原样保留** —— 头部（# golden / # cmd / # source）从现有
  金样读取后逐字写回，避免描述文案被改写造成无关 diff。
* **不猜开关** —— 数据体一律由原版 exe 的 `--o0` 通道按金样 `# cmd:` 原样重放。
  已实测原版认 `-U`（真实恒星）与 `-c N`（宫位系切换），与重构 CLI 同义。
* **可自校验** —— 把原版工作目录的星历数据文件移走即回到 Moshier 档，此时重跑
  本脚本应产出与仓库中现有金样**逐字节一致**的结果（git diff 为空）。

用法
----
    python test/gen_natal_goldens.py [path/to/astrolog32-golden.exe]
"""
import os
import re
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "test", "golden")
RUN_DIR = r"E:/data/astrolog_golden/run"

# natal 族三类文件名形态（基础盘 / -U / 宫位系矩阵）
PATTERNS = (
    re.compile(r"^[^.]+\.golden\.txt$"),
    re.compile(r"^[^.]+\.U\.golden\.txt$"),
    re.compile(r"^[^.]+\.hs\d\d\.golden\.txt$"),
)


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


def split_header(path):
    """取文件开头连续的 # 注释行作为头部，其余为数据体。"""
    with open(path, encoding="utf-8") as f:
        lines = f.read().replace("\r\n", "\n").split("\n")
    i = 0
    while i < len(lines) and lines[i].startswith("#"):
        i += 1
    return lines[:i]


def main():
    exe = find_exe(sys.argv[1] if len(sys.argv) > 1 else None)
    print("original exe: %s" % exe)

    names = []
    for f in sorted(os.listdir(OUT)):
        if any(p.match(f) for p in PATTERNS):
            names.append(f)
    if not names:
        sys.exit("error: no natal fixtures matched under %s" % OUT)

    n = 0
    seq = 0
    for name in names:
        path = os.path.join(OUT, name)
        header = split_header(path)
        cmd = None
        for h in header:
            m = re.match(r"#\s*cmd:\s*(.*)$", h)
            if m:
                cmd = m.group(1).strip()
                break
        if not cmd:
            print("  (skip %s — no # cmd:)" % name)
            continue
        seq += 1
        body = run_orig_o0(exe, cmd.split(), "_gold_natal_%d.dat" % seq)
        if "@0203" not in body:
            print("  (skip %s — no @0203 output)" % name)
            continue
        with open(path, "w", encoding="utf-8", newline="\n") as f:
            f.write("\n".join(header) + "\n")
            f.write(body if body.endswith("\n") else body + "\n")
        n += 1

    print("done: %d natal original-golden fixtures rewritten in %s" % (n, OUT))


if __name__ == "__main__":
    main()
