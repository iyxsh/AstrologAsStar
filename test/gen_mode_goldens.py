#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""gen_mode_goldens.py — Phase 2 特征测试网扩展：为 4 个 CLI 已能吐出的扩展模式
生成审批基线（approval baseline）。

背景：
  原版 Astrolog32 console 变体（golden exe）只认原版开关，吐 @0203 表；它**不懂**
  重构 CLI 的 --aspects / --phours / --profto / --progto 新机器文本格式。因此这些模式
  拿不到"原版金样"，改用 Feathers 特征测试标准做法——**以重构 CLI 当前输出作为已提交
  审批基线**，行为任何漂移都会被 verify_cli.py 捕获（正确性另有 unit_* oracle 兜底）。

  行为契约（已覆盖模式）由 astrolog_lib.h 公共 API 保证；本脚本只负责把"当前行为"
  落盘成可 diff 的基线。

用法:
  python test/gen_mode_goldens.py [path/to/astrolog32-cli.exe]

fixture 命名：<scenario>.<mode>.golden.txt，例 bj-1958-1204.aspects.golden.txt。
每个文件 = `# golden:` + `# mode:` + `# cmd:` + 模式段主体（已剔除非确定性行）。
--json 通道同走此基线（mode 前缀 json-），由 verify_cli.py 的 cmp_json 做结构/键集比对。
"""
import glob
import os
import re
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "test", "golden")

# id, 说明, -qb 8参, profto/progto 目标日期 [M D Y T]（None=跳过，历元边界防越界）,
#     biorhythm 目标日期 [M D Y T]（目标盘复用本命地点）
SCENARIOS = [
    ("bj-1958-1204", "中国北京 1958-07-04 12:01 CST(+8)",
     ["-qb", "7", "4", "1958", "12:01", "0", "-8", "-116:23", "39:54"],
     ["7", "4", "1988", "12:01"], ["7", "4", "1988", "12:01"]),
    ("ny-2000-dst", "美国纽约 2000-06-15 12:00 EDT(-4) 夏令时",
     ["-qb", "6", "15", "2000", "12:00", "1", "+5", "74:00", "40:45"],
     ["6", "15", "2030", "12:00"], ["6", "15", "2030", "12:00"]),
    ("lon-1900", "英国格林尼治 1900-01-01 00:00 GMT(0)",
     ["-qb", "1", "1", "1900", "0:00", "0", "0", "0:00", "51:28"],
     None, ["1", "1", "1950", "0:00"]),
    ("lon-2100", "英国格林尼治 2100-07-04 12:01 GMT(0) (+100年边界)",
     ["-qb", "7", "4", "2100", "12:01", "0", "0", "0:00", "51:28"],
     None, ["7", "4", "2150", "12:01"]),
    ("syd-1999-dst", "澳大利亚悉尼 1999-03-01 10:00 AEDT(+11) 夏令时",
     ["-qb", "3", "1", "1999", "10:00", "1", "-10", "-151:13", "-33:52"],
     ["3", "1", "2029", "10:00"], ["3", "1", "2029", "10:00"]),
    ("arctic-2020", "北极圈内 2020-12-21 12:00 CET(+1) 高纬",
     ["-qb", "12", "21", "2020", "12:00", "0", "-1", "-15:00", "78:00"],
     ["12", "21", "2050", "12:00"], ["12", "21", "2050", "12:00"]),
    ("shanghai-1988", "中国上海 1988-08-08 08:08 CST(+8)",
     ["-qb", "8", "8", "1988", "8:08", "0", "-8", "-121:28", "31:14"],
     ["8", "8", "2018", "8:08"], ["8", "8", "2018", "8:08"]),
    ("la-1969-negzone", "美国洛杉矶 1969-07-20 20:17 PDT(-7) 夏令时 (阿波罗11号)",
     ["-qb", "7", "20", "1969", "20:17", "1", "+8", "118:15", "34:03"],
     ["7", "20", "1999", "20:17"], ["7", "20", "1999", "20:17"]),
]

ASP_RE = re.compile(r"^\s*\d+:\s")
MODES = ["aspects", "phours", "profto", "progto"]

# 夜生场景（专供 firdaria 的 Al-Biruni / Bonatti 夜生变体覆盖；昼生场景已在 SCENARIOS）。
# id, 说明, -qb 8 参, biorhythm 目标日期 [M D Y T]
NIGHT_SCENARIOS = [
    ("bj-night-1958", "中国北京 1958-07-04 23:30 CST(+8) 夜生",
     ["-qb", "7", "4", "1958", "23:30", "0", "-8", "-116:23", "39:54"],
     ["7", "4", "1988", "23:30"]),
    ("la-night-1969", "美国洛杉矶 1969-07-20 20:17 PDT(-7) 夜生 (阿波罗11号)",
     ["-qb", "7", "20", "1969", "20:17", "1", "+8", "118:15", "34:03"],
     ["7", "20", "1999", "20:17"]),
]

# A10 关系盘（双盘）场景：id, 说明, 盘A(-qb 8 参), 盘B(-qb2 8 参)。
# 异半球/异年代/异时区组合，使中点跨 0° 边界、交叉相位分布广。
# 生成 composite / midpoint（@0203 全盘）+ synastry（@0403 网格表）。
REL_PAIRS = [
    ("rel-bj-ny", "北京1958 x 纽约1985（异半球/异年代/异时区）",
     ["-qb", "7", "4", "1958", "12:01", "0", "-8", "-116:23", "39:54"],
     ["-qb2", "1", "15", "1985", "9:30", "0", "+5", "74:00", "40:43"]),
    ("rel-ny-syd", "纽约2000(EDT) x 悉尼1999(AEDT)（异半球/夏令时）",
     ["-qb", "6", "15", "2000", "12:00", "1", "+5", "74:00", "40:45"],
     ["-qb2", "3", "1", "1999", "10:00", "1", "-10", "-151:13", "-33:52"]),
]


# --json 通道：单张标准盘覆盖全部 JSON 块（mode 前缀 json- → verify_cli cmp_json）
JSON_CHART = ("bj-1958-1204", "中国北京 1958-07-04 12:01 CST(+8)",
              ["-qb", "7", "4", "1958", "12:01", "0", "-8", "-116:23", "39:54"],
              ["7", "4", "1988", "12:01"], ["7", "4", "1988", "12:01"])
JSON_REL = ("rel-bj-ny", "北京1958 x 纽约1985（异半球/异年代/异时区）",
            ["-qb", "7", "4", "1958", "12:01", "0", "-8", "-116:23", "39:54"],
            ["-qb2", "1", "15", "1985", "9:30", "0", "+5", "74:00", "40:43"])


def run_json(exe, args):
    proc = subprocess.run([exe] + args + ["--json"], capture_output=True,
                          timeout=120)
    if proc.returncode != 0:
        raise RuntimeError("CLI exited %d: %s" %
                           (proc.returncode, proc.stderr.decode("utf-8", "replace")))
    return proc.stdout.decode("utf-8-sig", "replace")


def find_exe(explicit):
    if explicit:
        return os.path.abspath(explicit)
    cands = []
    for pat in (os.path.join(ROOT, "astroproject", "bin", "windows", "*",
                             "astrolog32-cli.exe"),
                os.path.join(ROOT, "astroproject", "build", "**",
                             "astrolog32-cli*.exe")):
        for p in glob.glob(pat, recursive=True):
            if os.path.isfile(p):      # ★ 必需：否则会误选 CMakeFiles/astrolog32-cli.dir 目录
                cands.append(p)
    cands = sorted(set(cands))
    if not cands:
        sys.exit("error: astrolog32-cli binary not found; pass its path")
    return max(cands, key=os.path.getmtime)


def run(exe, args):
    proc = subprocess.run([exe] + args + ["--text"], capture_output=True,
                          timeout=120)
    if proc.returncode != 0:
        raise RuntimeError("CLI exited %d: %s" %
                           (proc.returncode, proc.stderr.decode("utf-8", "replace")))
    return proc.stdout.decode("utf-8-sig", "replace")


def slice_aspects(out):
    kept = [ln.rstrip() for ln in out.splitlines() if ASP_RE.match(ln)]
    return "\n".join(kept) + "\n"


def slice_from(out, marker, drop_prefix=("# current",)):
    started = False
    kept = []
    for ln in out.splitlines():
        if not started and ln.startswith(marker):
            started = True
        if started:
            if drop_prefix and ln.startswith(drop_prefix):
                continue  # 非确定性行（依赖当前系统时间）
            kept.append(ln.rstrip())
    return "\n".join(kept) + "\n"


def slice_prog(out):
    # --progto 输出即次限盘 @0203，整段保留
    return "\n".join(ln.rstrip() for ln in out.splitlines()) + "\n"


def norm(body):
    # 去行尾空白、去空行（与 gen_goldens.py normalize_o0 一致）
    lines = [ln for ln in body.splitlines() if ln.strip()]
    return "\n".join(lines) + "\n"


def main():
    exe = find_exe(sys.argv[1] if len(sys.argv) > 1 else None)
    print("CLI: %s" % exe)
    n = 0
    for sid, desc, qb, target, bio in SCENARIOS:
        # aspects
        body = norm(slice_aspects(run(exe, qb + ["--aspects"])))
        write(sid, "aspects", desc, qb + ["--aspects"], body); n += 1
        # phours
        body = norm(slice_from(run(exe, qb + ["--phours"]), "@0601"))
        write(sid, "phours", desc, qb + ["--phours"], body); n += 1
        # profto / progto
        if target:
            body = norm(slice_from(run(exe, qb + ["--profto"] + target), "@0602"))
            write(sid, "profto", desc, qb + ["--profto"] + target, body); n += 1
            body = norm(slice_prog(run(exe, qb + ["--progto"] + target)))
            write(sid, "progto", desc, qb + ["--progto"] + target, body); n += 1
            # A8/A9 动态盘族（@0203 全盘，直比对；目标日期沿用 profto 口径）
            body = norm(slice_prog(run(exe, qb + ["--transit"] + target)))
            write(sid, "transit", desc, qb + ["--transit"] + target, body); n += 1
            body = norm(slice_prog(run(exe, qb + ["--solararc"] + target)))
            write(sid, "solararc", desc, qb + ["--solararc"] + target, body); n += 1
            ty, tm = target[2], target[0]     # 目标年 / 目标月
            body = norm(slice_prog(run(exe, qb + ["--solarto", ty])))
            write(sid, "solarto", desc, qb + ["--solarto", ty], body); n += 1
            body = norm(slice_prog(run(exe, qb + ["--lunarto", ty, tm])))
            write(sid, "lunarto", desc, qb + ["--lunarto", ty, tm], body); n += 1
        else:
            print("  (skip profto/progto/dyn for %s — epoch boundary)" % sid)
        # A15 食表（@0503 日食 / @0504 月食；窗口 = 盘年份）
        body = norm(slice_from(run(exe, qb + ["--eclipse"]), "@0503"))
        write(sid, "eclipse", desc, qb + ["--eclipse"], body); n += 1
        body = norm(slice_from(run(exe, qb + ["--eclipse", "lunar"]), "@0504"))
        write(sid, "eclipse-lunar", desc, qb + ["--eclipse", "lunar"], body); n += 1
        # antiscia 映点/反映点/十二分盘（@0609）
        body = norm(slice_from(run(exe, qb + ["--antiscia"]), "@0609"))
        write(sid, "antiscia", desc, qb + ["--antiscia"], body); n += 1
        # firdaria（自动昼夜，昼夜 sect 由出生时刻决定）
        body = norm(slice_from(run(exe, qb + ["--firdaria"]), "@0603"))
        write(sid, "firdaria", desc, qb + ["--firdaria"], body); n += 1
        # biorhythm（@0604，目标盘复用本命地点）
        body = norm(slice_from(run(exe, qb + ["--biorhythm"] + bio), "@0604"))
        write(sid, "biorhythm", desc, qb + ["--biorhythm"] + bio, body); n += 1
        # --- 第二批：decennial / zodrel / reception / houselord ---
        # 均属 GUI-only 模式（三步法判定，无原版 CLI 通道）→ 同走自产审批基线。
        body = norm(slice_from(run(exe, qb + ["--decennial"]), "@0605"))
        write(sid, "decennial", desc, qb + ["--decennial"], body); n += 1
        # 黄道序变体（与迦勒底序走不同分支）
        body = norm(slice_from(run(exe, qb + ["--decennial-zodiacal"]), "@0605"))
        write(sid, "decennial-zodiacal", desc, qb + ["--decennial-zodiacal"], body)
        n += 1
        body = norm(slice_from(run(exe, qb + ["--zodrel"]), "@0606"))
        write(sid, "zodrel", desc, qb + ["--zodrel"], body); n += 1
        # 埃及年（yearlen 360）与 27cap（planper[9]=27）各覆盖一个分支
        body = norm(slice_from(run(exe, qb + ["--zodrel-egyptian"]), "@0606"))
        write(sid, "zodrel-egyptian", desc, qb + ["--zodrel-egyptian"], body)
        n += 1
        body = norm(slice_from(run(exe, qb + ["--zodrel-27cap"]), "@0606"))
        write(sid, "zodrel-27cap", desc, qb + ["--zodrel-27cap"], body); n += 1
        body = norm(slice_from(run(exe, qb + ["--reception"]), "@0607"))
        write(sid, "reception", desc, qb + ["--reception"], body); n += 1
        # 忠实原版口径（只判有相位星对）
        body = norm(slice_from(run(exe, qb + ["--reception-aspected"]), "@0607"))
        write(sid, "reception-aspected", desc, qb + ["--reception-aspected"], body)
        n += 1
        body = norm(slice_from(run(exe, qb + ["--houselord"]), "@0608"))
        write(sid, "houselord", desc, qb + ["--houselord"], body); n += 1
        # jyotish：默认 Janma + 三个代表性分盘档（Navamsha/Chalit/ChandraLagna；
        # 文本表恒主盘值，档位只换元数据行——负向篡改 ord 名会红）
        body = norm(slice_from(run(exe, qb + ["--jyotish"]), "@0618"))
        write(sid, "jyotish", desc, qb + ["--jyotish"], body); n += 1
        body = norm(slice_from(run(exe, qb + ["--jyotish-ord", "5"]), "@0618"))
        write(sid, "jyotish-ord5", desc, qb + ["--jyotish-ord", "5"], body); n += 1
        body = norm(slice_from(run(exe, qb + ["--jyotish-ord", "16"]), "@0618"))
        write(sid, "jyotish-ord16", desc, qb + ["--jyotish-ord", "16"], body); n += 1
        body = norm(slice_from(run(exe, qb + ["--jyotish-ord", "17"]), "@0618"))
        write(sid, "jyotish-ord17", desc, qb + ["--jyotish-ord", "17"], body); n += 1
    # 夜生场景：firdaria（Al-Biruni 夜生）+ firdaria-bonatti 两种变体 + biorhythm
    for sid, desc, qb, bio in NIGHT_SCENARIOS:
        body = norm(slice_from(run(exe, qb + ["--firdaria"]), "@0603"))
        write(sid, "firdaria", desc, qb + ["--firdaria"], body); n += 1
        body = norm(slice_from(run(exe, qb + ["--firdaria-bonatti"]), "@0603"))
        write(sid, "firdaria-bonatti", desc, qb + ["--firdaria-bonatti"], body); n += 1
        body = norm(slice_from(run(exe, qb + ["--biorhythm"] + bio), "@0604"))
        write(sid, "biorhythm", desc, qb + ["--biorhythm"] + bio, body); n += 1
        # 第二批四模式（decennial 随昼夜 sect 变起点，夜生场景必覆盖）
        body = norm(slice_from(run(exe, qb + ["--decennial"]), "@0605"))
        write(sid, "decennial", desc, qb + ["--decennial"], body); n += 1
        body = norm(slice_from(run(exe, qb + ["--zodrel"]), "@0606"))
        write(sid, "zodrel", desc, qb + ["--zodrel"], body); n += 1
        body = norm(slice_from(run(exe, qb + ["--reception"]), "@0607"))
        write(sid, "reception", desc, qb + ["--reception"], body); n += 1
        body = norm(slice_from(run(exe, qb + ["--houselord"]), "@0608"))
        write(sid, "houselord", desc, qb + ["--houselord"], body); n += 1
        body = norm(slice_from(run(exe, qb + ["--jyotish"]), "@0618"))
        write(sid, "jyotish", desc, qb + ["--jyotish"], body); n += 1
    # A10 关系盘（双盘）：composite/midpoint（@0203 全盘）+ synastry（@0403 网格）
    for sid, desc, qbA, qbB in REL_PAIRS:
        body = norm(slice_prog(run(exe, qbA + qbB + ["--composite"])))
        write(sid, "composite", desc, qbA + qbB + ["--composite"], body); n += 1
        body = norm(slice_prog(run(exe, qbA + qbB + ["--midpoint"])))
        write(sid, "midpoint", desc, qbA + qbB + ["--midpoint"], body); n += 1
        body = norm(slice_from(run(exe, qbA + qbB + ["--synastry"]), "@0403"))
        write(sid, "synastry", desc, qbA + qbB + ["--synastry"], body); n += 1
    # --json 纯 JSON 流通道：主盘 + 变换盘（TfKind） + 全部追加块 + 关系盘。
    # mode 前缀 json- 交由 verify_cli.cmp_json 做结构/键集比对。
    sid, desc, qb, target, bio = JSON_CHART
    ty, tm = target[2], target[0]
    json_cases = [
        ("json", []),
        ("json-navamsa", ["--navamsa"]),
        ("json-progto", ["--progto"] + target),
        ("json-transit", ["--transit"] + target),
        ("json-solararc", ["--solararc"] + target),
        ("json-solarto", ["--solarto", ty]),
        ("json-lunarto", ["--lunarto", ty, tm]),
        ("json-phours", ["--phours"]),
        ("json-profto", ["--profto"] + target),
        ("json-firdaria", ["--firdaria"]),
        ("json-decennial", ["--decennial"]),
        ("json-zodrel", ["--zodrel"]),
        ("json-reception", ["--reception"]),
        ("json-houselord", ["--houselord"]),
        ("json-jyotish", ["--jyotish"]),
        ("json-jyotish-ord5", ["--jyotish-ord", "5"]),
        ("json-antiscia", ["--antiscia"]),
        ("json-biorhythm", ["--biorhythm"] + bio),
        ("json-eclipse", ["--eclipse"]),
        ("json-eclipse-lunar", ["--eclipse", "lunar"]),
        ("json-calendar-year", ["--calendar-year"]),
        ("json-ephemeris", ["--ephemeris"]),
    ]
    for mode, args in json_cases:
        body = norm(run_json(exe, qb + args))
        write(sid, mode, desc, qb + args + ["--json"], body); n += 1
    rsid, rdesc, qbA, qbB = JSON_REL
    for mode, rel in (("json-composite", "--composite"),
                      ("json-midpoint", "--midpoint"),
                      ("json-synastry", "--synastry")):
        body = norm(run_json(exe, qbA + qbB + [rel]))
        write(rsid, mode, rdesc, qbA + qbB + [rel, "--json"], body); n += 1
    print("done: %d fixtures written to %s" % (n, OUT))


def write(sid, mode, desc, cmd, body):
    path = os.path.join(OUT, "%s.%s.golden.txt" % (sid, mode))
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write("# golden: %s [%s]\n" % (desc, mode))
        f.write("# mode: %s\n" % mode)
        f.write("# cmd: %s\n" % " ".join(cmd))
        f.write(body)
    print("  wrote %s" % os.path.basename(path))


if __name__ == "__main__":
    main()
