#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""gen_orig_influence_goldens.py — 生成 `-j` / `-j0` 行星影响力
（ChartInfluence）金样。

可达性：原版 `-j` / `-j0` 在**顶层 CLI switch** 直接置位（astrolog.cpp:22022-22025）
⇒ **CLI 完全可达** ⇒ 属「原版 exe 可达 → 真金样」一类
（同 gen_orig_{orbit,horizon,sector,midpoint}_goldens.py）。

★★ 默认值反直觉（务必对照 golden 源码）：`US us = {...}` 位置化初始化第 38 项
（0-based 37）为 **1** ⇒ **us.fInfluenceSign 默认 TRUE**；而 `SwitchF` 为取反
（`FSwitchF(f) = ((((f)|fOr) & !fAnd) ^ fNot)`，命令行默认 fNot=TRUE）。故：
  `-j`  → 只翻 fInfluence       ⇒ Part A（行星）+ Part B（星座/宫位）+ Part C（和谐表）
  `-j0` → 另翻 fInfluenceSign   ⇒ **仅 Part A**（L48523 `if (!us.fInfluenceSign) return;`）
即 `-j0` 是「去掉星座/宫位/和谐表」的变体，**不是"加"**。

★ 原版 `-j`/`-j0` 是**替换式**输出：`-os` 只落影响力表（人类可读 4 段），
**不含** @0203 主盘。本仓 CLI 是**追加式**（`--influence` 在 @0203 主盘后追加
@0614 块）⇒ verify_cli 的 `parse_influence` 以 `@0614` 标记区分两态。
故 fixture 存的是**原版裸表**，无需切片。

★★★ 生成器来源（2026-09-24 决议，**与其它 gen_orig_* 脚本不同，务必知悉**）：
本脚本**不使用**原始 `astrolog32-golden.exe`，而用**去 UB 全精度构建**
`astrolog32-golden-prec.exe`（源码在 `E:/data/astrolog_golden/src_prec/`）。原因：
  · 原始 golden 把 `power/power1/power2/power3/Harmon/Tension/AspectSum/Conjunct`
    按 `cLastMoving+1`(=43) 分配，却用 `i<=cObj`(=117) 索引 ⇒ **真实越界 UB**，
    实测把 Part C 多行（Moon/Mercury/Venus/…）的打印值整体"归零"、并出现
    `aspsum=0.0 < conj=17.9` 这种不可能组合；Part A 的 `power2[jo]`(jo≤48)
    亦越界。⇒ 原始 exe 的打印值**不可作金样**（详见 include/core/influence.h 裁剪 e）。
  · `src_prec` 相对原版**仅两处机械改动，算法零改动**：
      (1) 上述数组尺寸 `cLastMoving+1` → `NUMBER_OBJECTS`（消除越界）；
      (2) ChartInfluence 的数值格式串 `%6.1f`/`%7.1f` → `%.9f`（14 处）。
  · 改动 (2) 同时消除了另一个伪差源：原版 `%6.1f` 的 halfway 舍入与 C 的
    round-half-even 不一致（实测 `17.25` 被打印成 `17.3`）⇒ 1 位小数金样会
    持续制造显示粒度误报。改用 9 位后 verify_cli 可做 **1e-6 严格对拍**。

★ 星历档位：**不再强制 Moshier**（旧版曾把 `SE_EPHE_PATH` 指向空目录）。本脚本
显式把 `SE_EPHE_PATH` 指向 `E:/data/astrolog_golden/run`（内含
seas_18/semo_18/sepl_18.se1）——该档与本仓 CLI 运行时实际使用的档**同一套**
（实测 8 场景 × 2 形态与 CLI 一致到 ≤1e-9），并与其余 383 份 .se1 制档金样口径统一。
旧 Moshier 档与默认档在 ny-2000-dst / arctic-2020 上差 0.0215 / 0.0337，
正是历史上该两例 `AT`/`A` 段误报的根因。

用法:
    python test/gen_orig_influence_goldens.py [path/to/astrolog32-golden-prec.exe]
"""
import os
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "test", "golden")
RUN_DIR = r"E:/data/astrolog_golden/run"
EPHE_DIR = RUN_DIR


def find_exe(arg):
    if arg:
        return arg
    cand = [
        os.path.join(RUN_DIR, "astrolog32-golden-prec.exe"),
        r"E:/data/astrolog_golden/src_prec/../run/astrolog32-golden-prec.exe",
    ]
    for c in cand:
        if os.path.exists(c):
            return c
    sys.exit("error: astrolog32-golden-prec.exe (de-UB build) not found; "
             "build it via E:/data/astrolog_golden/src_prec/build_golden.sh; "
             "or pass its path as argv[1]")



_RUN_SEQ = [0]


def run_orig_os(exe, args):
    """`-os <path>` 落盘（UTF-16LE + BOM），在原版 run 目录执行。

    用**唯一文件名**避免预删（宿主对 golden run 目录的删除有安全闸门）；
    原版 exe 以写模式打开目标，故文件总被本次运行覆盖。
    ★ 星历档：显式 `SE_EPHE_PATH=RUN_DIR`（该档与 CLI 实际运行档同一套，
    见模块 docstring），**不再**强制 Moshier。"""
    _RUN_SEQ[0] += 1
    path = os.path.join(RUN_DIR, "_gold_inf_%d.dat" % _RUN_SEQ[0])
    env = os.environ.copy()
    env["SE_EPHE_PATH"] = EPHE_DIR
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

# (原版开关, fixture 后缀, mode 名, 中文形态描述, 本仓 CLI 开关)
# ★ `-j0` 只出行星表（us.fInfluenceSign 默认 TRUE，-j0 把它翻成 FALSE）；
#   `--influence-planets` 对应之。
FORMS = [
    (["-j"], "influence", "influence",
     "行星影响力全表（Part A 行星 + Part B 星座/宫位 + Part C 和谐表）",
     ["--influence"]),
    (["-j0"], "influenceplanets", "influence-planets",
     "行星影响力（原版 -j0：仅 Part A 行星表）",
     ["--influence-planets"]),
]


def main():
    exe = find_exe(sys.argv[1] if len(sys.argv) > 1 else None)
    print("original exe: %s" % exe)
    if not os.path.isdir(OUT):
        os.makedirs(OUT)
    n = 0
    for sid, desc, qb in SCENARIOS:
        for sw, suffix, mode, formdesc, cli_sw in FORMS:
            body = run_orig_os(exe, qb + sw)
            write(sid, suffix, mode, "%s [%s]" % (desc, formdesc),
                  qb + cli_sw, body,
                  "去UB全精度构建 astrolog32-golden-prec.exe 的 -os 裸表"
                  "（无 @0203；%%.9f；默认 .se1 档）+ %s" % " ".join(sw))
            n += 1
    print("done: %d influence original-golden fixtures written to %s" % (n, OUT))


if __name__ == "__main__":
    main()
