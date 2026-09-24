#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""gen_orig_astrograph_goldens.py — 用**原版 astrolog32 3.51 console 变体**生成
`-L`（星体关系图表 / Astro-Graph）的真金样。

可达性：`case 'L'` 在**顶层 CLI switch**（astrolog.cpp:22027）：
    if (ch1 == '0') SwitchF(us.fLatitudeCross);        // -L0（纬度交叉表）
    if (argc > 1 && (i = atoi(argv[1]))) { … us.nAstroGraphStep = i; }   // 步长
    SwitchF(us.fAstroGraph);
⇒ `-L` / `-L <n>` / `-L0` **CLI 完全可达** ⇒ 属「原版 exe 可达 → 真金样」一类
（同 gen_orig_orbit_goldens.py / gen_orig_horizon_goldens.py / gen_orig_sector_goldens.py）。

★ 步长是**独立 argv**（`-L 20`），不是 `-L20`；合法值 `FValidAstrograph(n) =
(n > 0 && 160 % n == 0)`。原版源码里 `us.nAstroGraphStep` **没有任何默认赋值点**，
默认值只能实测确定 —— 2026-09-24 实测为 **5**（纬度行 80,75,…,−80）。

★ 原版 `-L` 是**替换式**输出：只落 Astro-Graph 表（表头 + 短横 + MC/Nadir/
Zenith 三线位行 + 各纬度 Asc/Dsc 行）。本仓 CLI 是**追加式**（`--astrograph` 在
@0203 主盘后追加 @0615 块）⇒ verify_cli 的 `parse_astrograph` 用 `@0615` 标记
兼容两态。故 fixture 存的是**原版裸表**，无需切片。

★ `-L0`（纬度交叉表）**已移植**（2026-09-24 重侦察定论）：曾因「交叉表对象集与其
自身表头矛盾」挂账；重侦察证明该「矛盾」是原版打印解码 `abs(obj2-(obj2<50?0:100))`
的 `50` 阈值怪癖（cObj=117 ⇒ obj2∈[50,99] 的 MC/Nadir 交叉被解成 100−obj2 而产生
`Jun/SoN/Lil/For/EaP/5th/12t/Ach/Cap` 幻名），**确定性可照抄**（单样本连跑 5 次 md5
相同）。详见 astroproject/include/core/astrograph.h。`-L0` fixture 在主表后附交叉段。

数值通道：原版 `-os <path>`（屏幕风格输出，UTF-16LE + BOM）。

用法:
    python test/gen_orig_astrograph_goldens.py [path/to/astrolog32-golden.exe]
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
    path = os.path.join(RUN_DIR, "_gold_ag_%d.dat" % _RUN_SEQ[0])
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


# 8 场景与 @0203 基准盘一一对应（同 -qb 8 参），与 gen_orig_orbit/sector 同源。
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

# (原版开关, fixture 后缀, 本仓 CLI 开关, 说明)
FORMS = [
    (["-L"], "astrograph", ["--astrograph"],
     "步长 5（原版默认；源码无默认赋值点，2026-09-24 实测定为 5）"),
    (["-L", "20"], "astrograph-s20", ["--astrograph-step", "20"],
     "步长 20（纬度行 80,60,…,−80，覆盖 step 参数分支）"),
    (["-L", "40"], "astrograph-s40", ["--astrograph-step", "40"],
     "步长 40（纬度行 80,40,0,−40,−80，边界 -80 命中）"),
    (["-L0"], "astrograph-cross", ["--astrograph-cross"],
     "纬度交叉表（原版 -L0；主表 + 交叉段；解码 50 阈值怪癖照抄）"),
]

# 步长变体只对 3 个代表性场景生成（默认步长跑全部 8 场景），控制 fixture 体量。
STEP_VARIANT_SCENARIOS = ("bj-1958-1204", "arctic-2020", "syd-1999-dst")

# 全场景生成的开关（默认 -L 与 -L0）。
ALL_SCENARIO_FORMS = (["-L"], ["-L0"])


def main():
    exe = find_exe(sys.argv[1] if len(sys.argv) > 1 else None)
    print("original exe: %s" % exe)
    if not os.path.isdir(OUT):
        os.makedirs(OUT)
    n = 0
    for sid, desc, qb in SCENARIOS:
        for sw, suffix, cli_sw, formdesc in FORMS:
            if sw not in ALL_SCENARIO_FORMS and sid not in STEP_VARIANT_SCENARIOS:
                continue
            body = run_orig_os(exe, qb + sw)
            write(sid, suffix, "astrograph", "%s [Astro-Graph 表，%s]" % (desc, formdesc),
                  qb + cli_sw, body,
                  "original -os 裸表（无 @0203）+ %s" % " ".join(sw))
            n += 1
    print("done: %d astrograph original-golden fixtures written to %s" % (n, OUT))


if __name__ == "__main__":
    main()
