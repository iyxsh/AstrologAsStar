#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""把 golden 原版内建的「城市 Atlas」表抽成 AstrologAsStar 的数据文件。

来源：E:/data/astrolog_golden/src/atlas.h
      —— Walter Pullen astrolog7.20 内建的 `wchar_t atlas[26733][74]` 表
         （原版把它编译进二进制，GUI 对话框查城市用；控制台变体有 -YY0 装载
          但无任何开关可输出，故不可作金样对拍 ⇒ 本模块属 oracle 级特性）。

产出（astroproject/data/atlas/）：
  atlas.txt   城市表，每行 <lon(西正)>\\t<lat(北正)>\\t<CC|州省码>\\t<城市名>[\\t<IANA zone>]
              与原版行格式逐字对齐。IANA zone 只出现在「每个 zone 连续段的
              首行」（原版自带的压缩方式），其余行继承上一行的 zone。
  regions.txt 国家/地区 + 美国州 + 加拿大省名表，<scope>\\t<码>\\t<名称>
  version     数据溯源与条目数（CI MANIFEST 用）

字段语义（与引擎 ChartInput 一致，可直接赋值，无需换号）：
  lon 西正小数度（北京 116.4E → -116.4）；lat 北正小数度。
  第 3 字段首字母大写 = 国家/地区二字码；小写 = 美国州/加拿大省二字码。
"""
import io
import os
import re
import sys

GOLDEN = r"E:\data\astrolog_golden\src\atlas.h"
OUTDIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..",
                      "astroproject", "data", "atlas")

# C 字符串转义还原（atlas.h 里实际只用 \t，其余为稳妥保留）
_ESC = {"t": "\t", "n": "\n", "r": "\r", "\\": "\\", '"': '"', "'": "'",
        "0": "\0", "a": "\a", "b": "\b", "f": "\f", "v": "\v"}


def unescape(s: str) -> str:
    out, i = [], 0
    while i < len(s):
        c = s[i]
        if c == "\\" and i + 1 < len(s):
            nxt = s[i + 1]
            if nxt in _ESC:
                out.append(_ESC[nxt])
                i += 2
                continue
            if nxt == "x":                      # \xHH
                m = re.match(r"[0-9A-Fa-f]{1,4}", s[i + 2:])
                if m:
                    out.append(chr(int(m.group(0), 16)))
                    i += 2 + len(m.group(0))
                    continue
            if nxt == "u":                      # \uHHHH
                out.append(chr(int(s[i + 2:i + 6], 16)))
                i += 6
                continue
        out.append(c)
        i += 1
    return "".join(out)


RX_STR = re.compile(r'^\s*L"(.*)"\s*,?\s*$')


def grab_array(src: str, name: str):
    """抓取 `wchar_t <name>[...]= { ... };` 或 `CN <name>[...] = { ... };` 的内容行。"""
    m = re.search(r"^\s*(?:wchar_t|CN)\s+" + re.escape(name) + r"\s*\[", src, re.M)
    if not m:
        raise SystemExit("FAIL: 未找到数组 " + name)
    # 从匹配行的 `{` 开始，直到第一个顶格 `};`
    start = src.index("{", m.end() - 1)
    end = src.index("\n};", start)
    body = src[start + 1:end]
    return [l for l in body.split("\n")]


def parse_wide_array(lines):
    out = []
    for l in lines:
        m = RX_STR.match(l)
        if m:
            out.append(unescape(m.group(1)))
    return out


def parse_cn_array(lines):
    """`{L"AD", L"Andorra"},` → [("AD", "Andorra")]"""
    out = []
    rx = re.compile(r'^\s*\{L"(.*?)",\s*L"(.*?)"\}\s*,?\s*$')
    for l in lines:
        m = rx.match(l)
        if m:
            out.append((unescape(m.group(1)), unescape(m.group(2))))
    return out


def main():
    src = io.open(GOLDEN, encoding="utf-8", errors="surrogateescape").read()

    raw = parse_wide_array(grab_array(src, "atlas"))
    if not raw:
        raise SystemExit("FAIL: atlas 数组为空")
    header, rows = raw[0], raw[1:]
    m = re.match(r"^-YY\s+(\d+)\s*$", header)
    declared = int(m.group(1)) if m else -1

    cities, zones, bad = [], [], []
    runs = 0
    cur_zone = ""
    for n, line in enumerate(rows):
        f = line.split("\t")
        if len(f) not in (4, 5):
            bad.append((n, "字段数=%d" % len(f), line))
            continue
        try:
            float(f[0]); float(f[1])
        except ValueError:
            bad.append((n, "经纬度非数值", line))
            continue
        if len(f[2]) != 2:
            bad.append((n, "区域码非 2 字符", line))
            continue
        if len(f) == 5:
            cur_zone = f[4]
            runs += 1
        if not cur_zone:
            bad.append((n, "无可用 zone（首行未带）", line))
            continue
        zones.append(cur_zone)
        cities.append("\t".join(f[:4] + ([f[4]] if len(f) == 5 else [])))

    if bad:
        print("FAIL: %d 行无法解析：" % len(bad))
        for b in bad[:10]:
            print("  ", b)
        raise SystemExit(1)

    countries = parse_cn_array(grab_array(src, "rgcnew"))
    us_states = parse_cn_array(grab_array(src, "rgcnus"))
    ca_provs = parse_cn_array(grab_array(src, "rgcnca"))
    if not (countries and us_states and ca_provs):
        raise SystemExit("FAIL: 区域名表抓取失败")

    outdir = os.path.abspath(OUTDIR)
    if not os.path.isdir(outdir):
        os.makedirs(outdir)

    prov = ("# AstrologAsStar 城市 Atlas —— 由 scripts/extract-atlas.py 从 golden\n"
            "# src/atlas.h 的 wchar_t atlas[] 表逐字抽取（Walter Pullen astrolog7.20 内建表）。\n"
            "# 格式：<lon 西正小数度>\\t<lat 北正小数度>\\t<国家/地区码|美国州码|加拿大省码>\\t<城市名>[\\t<IANA zone>]\n"
            "# IANA zone 只出现在每个 zone 连续段的首行，其余行继承上一行。\n")
    io.open(os.path.join(outdir, "atlas.txt"), "w", encoding="utf-8",
            newline="\n").write(prov + "\n".join(cities) + "\n")

    rprov = ("# 区域名表（同样抽自 golden src/atlas.h）：<scope>\\t<码>\\t<名称>\n"
             "#   country = 国家/地区（rgcnew），usstate = 美国州（rgcnus），caprov = 加拿大省（rgcnca）\n")
    rlines = (["country\t%s\t%s" % (c, n) for c, n in countries] +
              ["usstate\t%s\t%s" % (c, n) for c, n in us_states] +
              ["caprov\t%s\t%s" % (c, n) for c, n in ca_provs])
    io.open(os.path.join(outdir, "regions.txt"), "w", encoding="utf-8",
            newline="\n").write(rprov + "\n".join(rlines) + "\n")

    io.open(os.path.join(outdir, "version"), "w", encoding="utf-8",
            newline="\n").write("golden-atlas-%d\n" % len(cities))

    uniq = sorted(set(zones))
    print("atlas.h 声明条数      : %d（与实际不符，原版自身遗留；忽略之）" % declared)
    print("抽取城市条数          : %d" % len(cities))
    print("zone 连续段（带名行）  : %d" % len(zones))
    print("不同 IANA zone 名      : %d" % len(uniq))
    print("区域表                : country=%d usstate=%d caprov=%d"
          % (len(countries), len(us_states), len(ca_provs)))
    print("输出目录              : %s" % outdir)
    for f in ("atlas.txt", "regions.txt", "version"):
        p = os.path.join(outdir, f)
        print("  %-12s %8d bytes" % (f, os.path.getsize(p)))


if __name__ == "__main__":
    sys.exit(main())
