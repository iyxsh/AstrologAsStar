#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""gen_harmonic_goldens.py — 用**原版 astrolog32 3.51 console 变体**生成泛音盘
（Harmonic chart / A11 / `-x N`）的真金样。

可达性（本特性是少数**真金样可达**的模式之一，见 REFACTOR-ALIGN-PLAN A11 段）：
  原版开关 `-x N`（us.nHarmonic）在命令行**可达** —— FProcessSwitchesMain 的
  `case 'x'` 直接置 us.nHarmonic，CastChart 内做
      for i=0..cObj: cp0.longitude[i] = Mod(cp0.longitude[i] * N)
  即「经度 ×N 取模 360」的经典泛音变换。与 gen_navamsa_goldens.py 同属
  「原版 exe 可达 → 真金样」一类（对照 gen_mode_goldens.py 的 Feathers 自产基线）。

数值通道：`--o0 <path>`（与 8 份 @0203 基准金样同源），落 **UTF-8(+BOM)** 的
9 位小数 @0203 表。输出与基准盘**同构**（`@0203` + `/zi "" ""` + `/YF` 行），
故 verify_cli.py 直接复用 `cmp_natal`（mode 声明为 `harmonic-<N>`）。

★ 宫头 quirk（真金样实证，勿"修正"）：@0203 写行器对第 4..9 宫头
  （IC/5th/6th/Des/8th/9th，对象索引 25..30）读的是 cp0.cusp_pos[]，
  而泛音只乘 cp0.longitude[] → 这六项在泛音金样中**保持不变**，其余
  （星体 + Asc/2nd/3rd/Mid/11t/12t）被 ×N 后 Mod 360。

★ 容差：泛音把本引擎基础盘 lon 的 ~5e-8 残差线性放大 N 倍，verify_cli 对
  mode `harmonic-*` 按 N 缩放 LON_TOL/LAT_TOL（见 check_golden 特判）。

用法:
    python test/gen_harmonic_goldens.py [path/to/astrolog32-golden.exe]
"""
import os
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "test", "golden")
RUN_DIR = r"E:/data/astrolog_golden/run"

# 泛音数（覆盖：偶 2 / 小质数 3·5·7 / 合数 9·12 / 大数 36）
ORDERS = [2, 3, 5, 7, 9, 12, 36]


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


def write(sid, order, desc, cmd_args, body, source):
    mode = "harmonic-%d" % order
    path = os.path.join(OUT, "%s.%s.golden.txt" % (sid, mode))
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write("# golden: %s\n" % desc)
        f.write("# mode: %s\n" % mode)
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

# 场景 × 泛音数：主样本（bj）跑全部阶数，其余场景各取一阶做横向覆盖，
# 既保证 N 维度足够，又不让 CI fixture 数膨胀。
PLAN = {
    "bj-1958-1204": ORDERS,      # 7 阶全跑（主样本）
    "ny-2000-dst": [3],
    "lon-1900": [2],
    "lon-2100": [5],
    "syd-1999-dst": [7],
    "arctic-2020": [9],
    "shanghai-1988": [12],
    "la-1969-negzone": [36],
}


def main():
    exe = find_exe(sys.argv[1] if len(sys.argv) > 1 else None)
    print("original exe: %s" % exe)
    if not os.path.isdir(OUT):
        os.makedirs(OUT)
    n = 0
    for sid, desc, qb in SCENARIOS:
        for order in PLAN.get(sid, [3]):
            body = run_orig_o0(exe, qb + ["-x", str(order)], "_gold_hx.dat")
            if "@0203" not in body:
                print("  (skip harmonic %d for %s — no output)" % (order, sid))
                continue
            write(sid, order, "%s | 泛音 N=%d" % (desc, order),
                  qb + ["--harmonic", str(order)], body,
                  "original --o0 + -x %d (us.nHarmonic)" % order)
            n += 1
    print("done: %d harmonic original-golden fixtures written to %s" % (n, OUT))


if __name__ == "__main__":
    main()
