#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""gen_restrict_goldens.py — 用**原版 astrolog32 3.51 console 变体**生成 `-R`
对象可见性族（restrict / ignore1[] 驱动）的真金样。

可达性：原版 `-R` 族开关在命令行**完全可达**（astrolog.cpp:22769-22853），
它写 `ignore[]`（本仓 ignore1[]），由 @0203 写出器消费 → 属「原版 exe 可达 →
真金样」一类（同 gen_navamsa_goldens.py / gen_orig_calendar_goldens.py）。

数值通道：golden_main 自有 `--o0 <path>`（9 位小数 @0203 表，UTF-8+BOM）。

输出表与基准盘**同构**（`@0203` + `/zi "" ""` + `/YF` 行），故 verify_cli.py
直接复用 `cmp_natal`（mode 声明为 `natal`）。

`# cmd:` 记录的是**本仓 CLI 可直接接受的同一开关**（`-R …`，P1.1 直通层已接线），
verify_cli 据此复现；golden 主体由原版 exe 产出。

覆盖的 10 个形态（每个走不同解析分支，见 config.cpp `case 'R'`）：
  -R            裸：翻转 小行星 oChi..oVesta + oLil..oEP
  -R0 / -R1     全隐 / 全显（-R1 兼 us.fAllStar）
  -RC / -Ru / -RU  翻转 宫头 / 天王星族 / 恒星
  -RT           作用于 ignore2[]（@0203 不受影响，作"不扰动"锚点）
  -R 11         数字索引（2 位 → cch<3 绕过名称表 → atoi 回退 11=Chi）
  -R Sun        对象名（前三字符匹配）
  -R 11 12      多对象消费

用法:
    python test/gen_restrict_goldens.py [path/to/astrolog32-golden.exe]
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


def run_orig_o0(exe, args, outname):
    """--o0 通道落 9 位小数 @0203 表（UTF-8+BOM），在原版 run 目录执行。

    用**唯一文件名**避免预删（宿主对 golden run 目录的删除有安全闸门）；原版
    exe 会把 --o0 目标以写模式打开，故文件总是被本次运行覆盖。"""
    _RUN_SEQ[0] += 1
    outname = "_gold_restr_%d.dat" % _RUN_SEQ[0]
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


def write(sid, mode, desc, cmd_args, body, source):
    path = os.path.join(OUT, "%s.%s.golden.txt" % (sid, mode))
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write("# golden: %s\n" % desc)
        f.write("# mode: restrict\n")
        f.write("# cmd: %s\n" % " ".join(cmd_args))
        f.write("# source: %s\n" % source)
        f.write(body if body.endswith("\n") else body + "\n")
    print("  wrote %s" % os.path.basename(path))


# 8 场景与 @0203 基准盘一一对应（同 -qb 8 参）。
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

# mode 后缀, 原版 -R 形态, 说明
# ★ mode 后缀必须**大小写不敏感唯一**：Windows 文件系统大小写不敏感，
#   早期用 "Ru"/"RU" 会互相覆盖（实为同一文件）→ 用 "Rur"/"Rst" 区分。
FORMS = [
    ("R",     ["-R"],          "-R 裸：翻转小行星+oLil..oEP"),
    ("R0",    ["-R0"],         "-R0 全隐对象"),
    ("R1",    ["-R1"],         "-R1 全显对象（兼 us.fAllStar）"),
    ("RC",    ["-RC"],         "-RC 翻转宫头可见性"),
    ("Rur",   ["-Ru"],         "-Ru 翻转天王星族 34..42"),
    ("Rst",   ["-RU"],         "-RU 翻转恒星 43..117"),
    ("RT",    ["-RT"],         "-RT 作用 ignore2（@0203 不扰动锚点）"),
    ("R11",   ["-R", "11"],    "-R 11 数字索引（atoi 回退 → Chi）"),
    ("RSun",  ["-R", "Sun"],   "-R Sun 对象名（前三字符匹配）"),
    ("R1112", ["-R", "11", "12"], "-R 11 12 多对象消费"),
    # ★ 恒星名解析：原版 pmObjectEn 走 szObjShortNameEnglish[0..cObj]（118 项，
    #   43..117 为恒星槽）。`-R Ach` → 43（Achernar），使该恒星槽可见 →
    #   @0203 多出 " 43" 行（原版实测 40 → 41 行）。此形态锁定"名称表必须 118 项"，
    #   防止再次出现只到 oProserpina=42 的越界读。
    ("Rstar", ["-R", "Ach"],   "-R Ach 恒星名 → starLo=43 可见"),
]


def main():
    exe = find_exe(sys.argv[1] if len(sys.argv) > 1 else None)
    print("original exe: %s" % exe)
    if not os.path.isdir(OUT):
        os.makedirs(OUT)
    n = 0
    for sid, desc, qb in SCENARIOS:
        for mode, form, why in FORMS:
            body = run_orig_o0(exe, form + qb, "_gold_restr.dat")
            if "@0203" not in body:
                print("  (skip %s.%s — no output)" % (sid, mode))
                continue
            write(sid, mode, "%s [%s]" % (desc, why), form + qb, body,
                  "original --o0 + %s" % " ".join(form))
            n += 1
    print("done: %d restrict original-golden fixtures written to %s" % (n, OUT))


if __name__ == "__main__":
    main()
