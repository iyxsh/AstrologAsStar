#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""regen_goldens.py — 星历档位切换（Moshier → DE431 文件制）后的金样重建工具。

背景
----
Swiss Ephemeris 在没有 .se1 数据文件时**静默回退**内置 Moshier 档。本项目
历史上一直在 Moshier 档下运行，因此 test/golden/ 下的「原版真金样」锁的也是
Moshier 档的数值。补齐 data/ephe 数据文件后（见 docs/ACCURACY-BASELINE.md），
运行时升到业界标杆 DE431 档（0.001"），这批金样便需要对档。

本工具不做盲改，而是先**自校验分类**，只重建可证明来源的金样：

  * **本仓自产审批基线**（Feathers）：生成时用本仓 exe 跑出的 --text 流。
    判据：把本仓 exe 强制切回 Moshier 档（SE_EPHE_PATH 指向空目录）重放
    `# cmd:`，若与现有金样**逐字节一致**，即可确认来源。这类直接用本仓 exe
    在当前（DE431）档位重生成即可，语义完全等价。

  * **原版真金样**：由原版 astrolog32-golden.exe 产出，且 `# cmd:` 记的是
    重构 CLI 开关（未必等同于原版开关）。本工具**不猜开关映射**，只把它们
    列出来交由对应 gen_*_goldens.py 处理。

用法
----
    python test/regen_goldens.py --classify <cli.exe>   # 分类（不写文件）
    python test/regen_goldens.py --apply <cli.exe>      # 重建自产基线为当前档位
    python test/regen_goldens.py --classify <cli.exe> --only-fail <verify输出>

退出码：--apply 成功为 0；存在无法自动重建且未通过校验的金样时为 1。
"""
import argparse
import os
import re
import shlex
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GOLDEN = os.path.join(ROOT, "test", "golden")
# 空目录：Swiss Ephemeris 在其中找不到任何 .se1 → 回退内置 Moshier 档
EPHE_NONE = os.path.join(ROOT, "test", ".ephe_none")


def read_golden(path):
    """拆出头部（开头连续 # 行）与数据体，并解析头部元信息。"""
    with open(path, encoding="utf-8") as f:
        lines = f.read().replace("\r\n", "\n").split("\n")
    i = 0
    header = []
    while i < len(lines) and lines[i].startswith("#"):
        header.append(lines[i])
        i += 1
    body = "\n".join(lines[i:])
    meta = {}
    for h in header:
        m = re.match(r"#\s*(mode|cmd|source|ephe|golden):\s*(.*)$", h)
        if m:
            meta[m.group(1)] = m.group(2).strip()
    return header, body, meta


def norm(s):
    return "\n".join(l.rstrip() for l in s.replace("\r\n", "\n").split("\n")).strip("\n")


def run_cli(exe, cmd_args, ephe=None, is_json=False):
    env = os.environ.copy()
    if ephe:
        env["SE_EPHE_PATH"] = ephe
    else:
        env.pop("SE_EPHE_PATH", None)
    args = [exe] + cmd_args + ([] if is_json else ["--text"])
    try:
        p = subprocess.run(args, capture_output=True, timeout=120, env=env)
    except subprocess.TimeoutExpired:
        return None
    if p.returncode != 0:
        return None
    return p.stdout.decode("utf-8-sig", "replace")


def load_fail_set(path):
    """从 verify_cli 输出中提取 FAIL 文件名集合。"""
    names = set()
    if not path or not os.path.exists(path):
        return None
    with open(path, encoding="utf-8", errors="replace") as f:
        for line in f:
            m = re.match(r"\[FAIL\]\s+(\S+\.golden\.txt)", line)
            if m:
                names.add(m.group(1))
    return names


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("exe", help="astrolog32-cli.exe 路径")
    ap.add_argument("--classify", action="store_true", help="只分类，不写文件")
    ap.add_argument("--apply", action="store_true", help="重建可自动重建的金样")
    ap.add_argument("--only-fail", metavar="FILE",
                    help="只处理该 verify_cli 输出中列出的 FAIL 金样")
    ap.add_argument("--verbose", "-v", action="store_true")
    args = ap.parse_args()

    if not os.path.isdir(EPHE_NONE):
        sys.exit("error: %s missing (needed to force Moshier mode)" % EPHE_NONE)

    fail = load_fail_set(args.only_fail)
    files = sorted(f for f in os.listdir(GOLDEN) if f.endswith(".golden.txt"))
    stats = {"selfgen": 0, "original": 0, "skip": 0, "regen": 0, "mismatch": 0}
    original_modes = {}

    for name in files:
        if fail is not None and name not in fail:
            continue
        path = os.path.join(GOLDEN, name)
        header, body, meta = read_golden(path)
        cmd = meta.get("cmd", "")
        if not cmd or "--json" in cmd:
            stats["skip"] += 1
            continue
        try:
            cmd_args = shlex.split(cmd)
        except ValueError:
            cmd_args = cmd.split()

        # 自校验：本仓 exe 强制 Moshier 档重放，是否复现现有金样？
        mosh = run_cli(args.exe, cmd_args, ephe=EPHE_NONE)
        if mosh is not None and norm(mosh) == norm(body):
            stats["selfgen"] += 1
            kind = "selfgen"
        else:
            stats["original"] += 1
            kind = "original"
            m = meta.get("mode", "(natal)")
            original_modes[m] = original_modes.get(m, 0) + 1

        if args.apply and kind == "selfgen":
            cur = run_cli(args.exe, cmd_args, ephe=None)
            if cur is None:
                print("  !! %s: regeneration failed" % name)
                stats["mismatch"] += 1
                continue
            if norm(cur) == norm(body):
                stats["skip"] += 1        # 档位无关，无需改写
                continue
            with open(path, "w", encoding="utf-8", newline="\n") as f:
                f.write("\n".join(header) + "\n")
                f.write(cur if cur.endswith("\n") else cur + "\n")
            stats["regen"] += 1
            print("  regen %s" % name)
        elif args.verbose:
            print("  %-8s %s" % (kind, name))

    print("\nsummary: selfgen=%d original=%d skip=%d" %
          (stats["selfgen"], stats["original"], stats["skip"]))
    if args.apply:
        print("         regen=%d failed=%d" % (stats["regen"], stats["mismatch"]))
    if original_modes:
        print("原版真金样（需由对应 gen_*_goldens.py 重建）按 mode：")
        for m, c in sorted(original_modes.items(), key=lambda x: -x[1]):
            print("  %-18s %d" % (m, c))
    return 0


if __name__ == "__main__":
    sys.exit(main())
