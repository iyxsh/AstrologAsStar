#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""verify_cli.py — Astrolog32 多模式 golden/approval 对拍（P0.3 + Phase 2 扩展）。

Runs astrolog32-cli with the same arguments recorded in each golden sample
(test/golden/*.golden.txt) and compares the emitted machine text against the
golden/approval baseline.

Phase 2 扩展：从"单一 @0203"扩为"模式 × 参数矩阵"。每个 fixture 头部带
`# mode:` 指令声明模式，harness 据此分派解析/比对：

  natal   — @0203 本命位置表（原版 exe 真金样，含 9 位小数）
  prog    — @0203 次限盘（重构 CLI 自产审批基线，复用 natal 解析）
  aspects — --aspects 相位表（重构 CLI 自产审批基线）
  phours  — --phours @0601 行星时段（重构 CLI 自产审批基线）
  profto  — --profto @0602 小限（重构 CLI 自产审批基线）
  json*   — --json 纯 JSON 流（通用结构比对；json / json-<块> 前缀自动分派 cmp_json）

  另有 P2 家族来自**原版 astrolog32 3.51 console 变体**的真金样（取原版 -os 裸输出，
  重构 CLI 仅做追加式 @06xx 块）：orbit(-S 3D 轨道)、horizon(-Z 地平)、horizon-prime(-Z0)、
  sector(-l Gauquelin 36-sector 正式)、sector-approx(-l0 近似)、
  midpoint-list(-m 中点列表)、influence(-j 行星影响力全表)、
  influence-planets(-j0 仅行星表)。fixture 存原版裸表，
  parse_* 凭 @06xx 标记兼容两态。

原生 mode 缺省按内容推断（向后兼容 144 份 @0203 金样）。

Comparison policy（已文档化的引擎缺口容忍，其余严格）：
  * natal/prog：header 严格；40 行对象集合/次序严格；
    lon 严格(|err|<=1e-7)、lat(|err|<=1e-6)、speed(|err|<=1e-3)；
    **speed/distance 全 40 行严格**（Fortune/Vertex/EastPoint/12 宫头的
    360 哨兵 + 残留距离已于 2026-09-14 复刻，见 SKIP_DIST 注释）。
  * aspects：每行 (主体|相位|客体) 严格，orb 角分严格，强度 |err|<=0.01。
  * phours：@0601 段所有注释头 + 24 行星时行 (ruler/起/止/D-N) 严格。
  * profto：@0602 段 natal/prof asc-mc 4 浮点 |err|<=1e-6；C 12 宫头 9 位小数
    严格；M 12 月 (度数|星座|守护星) 守护星/星座严格、度数 |err|<=1e-6。
  * restrict：-R/-R0/-R1/-RC/-Ru/-RU/-RT/对象名/数字索引 → @0203 同构表。
    对象集合/次序/header 严格；**数值全字段严格、无例外**
    （含 Chi/Cer/Pal/Jun/Ves/Pro —— 2026-09-15 随包部署 seas_18.se1 +
    seorbel.txt 后已可精确计算，RESTRICT_GAP 清零，详见其注释）。

Usage:
    python test/verify_cli.py [path/to/astrolog32-cli.exe]

Returns exit code 0 only when every golden sample passes.
"""
import glob
import json
import os
import re
import subprocess
import sys

SIGNOFF = {"Ari":0, "Tau":30, "Gem":60, "Can":90, "Leo":120, "Vir":150,
           "Lib":180, "Sco":210, "Sag":240, "Cap":270, "Aqu":300, "Pis":330}

# ★ 2026-09-14 缺口已关闭：Fortune / Vertex / EastPoint / 12 宫头的 distance
#   过去被整体跳过（"引擎缺口"）。根因已闭环 —— 原版主链是**两遍**：
#     ① ComputePlanets()（legacy 开普勒 + rgoe 表）首循环只覆盖
#        {Sun,Mer..Plu,uranLo..uranHi}，其余槽位 spacex 保持 0；
#        末段第二循环对 [0,cLastMoving] 全体做 spacex[i] -= spacex[oEar]
#        ⇒ 未覆盖槽位的 |spacex| ≡ |spacex[oEar]| = legacy 地球-日距离。
#     ② ComputeWithSwissEphemeris() 只覆盖它算得出的对象，对 [oFor,cuspHi]
#        直接 continue，且 CalculatePlanetSE 对 oSoNode 恒失败。
#   ⇒ 残留集 = {oSoNode} ∪ [oFor,cuspHi]，distance 恒 = legacy 地球-日距离。
#   本仓补 `LegacySunDistance()`（core/planet.cpp）+ 写出器单一事实源
#   `MachineSpeedDist()`（astrolog.cpp）后，8 场景 × -R 族与真金样逐位吻合
#   （≤5e-10 AU），故 SKIP_DIST 清空、该列转为**严格比对**。
SKIP_DIST = set()

# -R 对象可见性族（mode=restrict）的**历史**数值缺口，2026-09-15 已清零。
#
# 原缺口：Chi/Cer/Pal/Jun/Ves 需 seas_18.se1、Proserpina 需虚构体轨道元素
#   seorbel.txt；缺文件时 swe_calc 返回 rc=-1（"SwissEph file 'seas_18.se1'
#   not found" / "no elements for fictitious body no 17"），本引擎只能输出 0，
#   而原版 golden exe 把这些体**编译进 exe**（任意空目录仍给出正确值）→ 不可复现。
#   当时若强行把 seas_18.se1 放进搜索路径，会把行星从 Moshier 切到文件制
#   （Mercury 31.332532886 → 31.332520462），与既有 300+ 份 Moshier 档金样冲突。
#
# ★ 解法（而非绕过）：随包部署 data/ephe/{sepl,semo,seas}_18.se1 +
#   sefstars.txt + seorbel.txt + seleapsec.txt（≈2.1MB，覆盖 1800–2399 CE），
#   并把**全部 383 份金样重生成到 DE431 档**（见 docs/ACCURACY-BASELINE.md §5）。
#   至此 6 个对象可由 SwissEph 正常计算并与原版逐位一致，缺口归零。
#
# 保留空集作为**回归哨兵**：一旦数据文件缺失/未被部署导致 swe_calc 再返回
#   rc=-1，此处会立即 FAIL，而不是像从前那样静默降级为 0。
RESTRICT_GAP = set()

LON_TOL   = 1e-7   # deg — 9-decimal alignment
LAT_TOL   = 1e-6   # deg
SPEED_TOL = 1e-3   # deg/day (Moon velocity method difference ~1e-6)
DIST_TOL  = 1e-6   # AU

YF_RE = re.compile(
    r"/YF\s+(\S+)\s+(\d+)\s+([A-Za-z]{3})\s+([\d.]+),\s*"
    r"(-?\d+)\s+([\d.]+),\s*(-?[\d.]+)\s+(-?[\d.]+)")

# aspects: "  1: Moon|Sex|Mars |  1°19' + |     23.70 |"
ASP_RE = re.compile(
    r"^\s*(\d+):\s+(\S+)\|(\S+)\|(\S+)\s*\|\s*(\d+)°(\d+)'\s*([+-])\s*\|"
    r"\s*([\d.]+)\s*\|")
# phours rows: "  0  Ven   04:55:36  06:09:25  D"
PH_ROW_RE = re.compile(
    r"^\s*(\d+)\s+(\w+)\s+(\d\d:\d\d:\d\d)\s+(\d\d:\d\d:\d\d)\s+([DN])\s*$")
# profto cusps / months
PROF_C_RE = re.compile(r"^C\s+(\d+)\s+([\d.]+)")
PROF_M_RE = re.compile(r"^M\s+(\d+)\s+([\d.]+)\s+(\w+)\s+(\w+)")
# firdaria: "P 0 planet=Sun years=10 start=1958.07.04 end=1968.07.03" / "S 0 planet=Sun start=1958.07.04"
FIR_P_RE = re.compile(
    r"^P\s+(\d+)\s+planet=(\w+)\s+years=(\d+)\s+"
    r"start=(\d+)\.(\d+)\.(\d+)\s+end=(\d+)\.(\d+)\.(\d+)")
FIR_S_RE = re.compile(r"^S\s+(\d+)\s+planet=(\w+)\s+start=(\d+)\.(\d+)\.(\d+)")
# biorhythm: "-7  +73.4  -12.3  +45.6"  (offset, physical, emotional, intellectual)
BIO_RE = re.compile(
    r"^([+-]?\d+)\s+([+-]?\d+\.\d+)\s+([+-]?\d+\.\d+)\s+([+-]?\d+\.\d+)\s*$")
# decennial (@0605): "P 0 planet=Sun date=1958.07.04" / "S 1 planet=Ven date=1960.01.25"
DEC_RE = re.compile(
    r"^([PS])\s+(\d+)\s+planet=(\w+)\s+date=(\d+)\.(\d+)\.(\d+)")
# zodrel (@0606): "Z 0 L1 sign=Ari date=1958.07.04 lb=0"
ZR_RE = re.compile(
    r"^Z\s+(\d+)\s+L(\d+)\s+sign=(\w+)\s+date=(\d+)\.(\d+)\.(\d+)\s+lb=(\d+)")
# reception (@0607): "R 0 kind=domicile Sun<-Moon[ MUTUAL] asp=3"
REC_RE = re.compile(
    r"^R\s+(\d+)\s+kind=(\w+)\s+(\w+)<-(\w+)( MUTUAL)?\s+asp=(\d+)")
# houselord (@0608): "H  1 cusp=Lib lord=Ven lord_house= 9 prose=96"
HL_RE = re.compile(
    r"^H\s+(\d+)\s+cusp=(\w+)\s+lord=(\w+)\s+lord_house=\s*(\d+)\s+prose=(-?\d+)")
# eclipse (@0503/@0504): "1958 4 19 11 26 Annular 2436312.64356 0.9706 123.5575 26.4803"
ECL_RE = re.compile(
    r"^(\d{4})\s+(\d+)\s+(\d+)\s+(\d+)\s+(\d+)\s+(\w+)\s+"
    r"([\d.]+)\s+([\d.]+)\s+(-?[\d.]+)\s+(-?[\d.]+)\s*$")
# antiscia (@0609): "A  0 Sun      anti=78.318111 contra=258.318111 dodec=230.182671 ra=77.299896 decl=22.928774"
AS_ROW_RE = re.compile(
    r"^A\s+(\d+)\s+(\w+)\s+anti=(-?[\d.]+)\s+contra=(-?[\d.]+)\s+"
    r"dodec=(-?[\d.]+)\s+ra=(-?[\d.]+)\s+decl=(-?[\d.]+)\s*$")
# synastry grid (@0403): "3 Opp 1 118.522209 295.397060 -3.116667 180.000000"
SYN_ROW_RE = re.compile(
    r"^(\d+)\s+(\w+)\s+(\d+)\s+(-?[\d.]+)\s+(-?[\d.]+)\s+(-?[\d.]+)\s+(-?[\d.]+)\s*$")


def find_exe(explicit):
    """定位 astrolog32-cli 可执行文件。

    注意：build/ 下存在与 exe 同名的**目录**（CMakeFiles/astrolog32-cli.dir），
    仅按 mtime 取最新会把目录误当 exe（cmake 重跑后该目录比 exe 还新）→ 必须先
    isfile 过滤，并优先取结构化的 bin/windows/<cfg>/ 产物。
    """
    if explicit:
        return os.path.abspath(explicit)
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    pats = [os.path.join(root, "astroproject", "bin", "windows", "*",
                         "astrolog32-cli.exe"),
            os.path.join(root, "astroproject", "build", "**",
                         "astrolog32-cli*.exe")]
    for pat in pats:
        cands = sorted(set(p for p in glob.glob(pat, recursive=True)
                           if os.path.isfile(p)))
        if cands:
            return max(cands, key=os.path.getmtime)
    sys.exit("error: astrolog32-cli binary not found; pass its path")


# ---------------------------------------------------------------------------
# Parsers — return a comparable structure per mode.
# ---------------------------------------------------------------------------
def parse_objects(text):
    """Return (header_lines, [obj, ...]) with obj dict name->(lon,lat,speed,dist)."""
    objs = []
    header = []
    for raw in text.splitlines():
        line = raw.rstrip("\r")
        if not line.strip() or line.startswith("#"):
            continue
        if line.startswith("/YF"):
            m = YF_RE.match(line)
            if not m:
                raise ValueError("unparseable /YF line: %r" % line)
            nm, deg, sign, fr, latd, latf, speed, dist = m.groups()
            lon = SIGNOFF[sign] + int(deg) + float(fr) / 60.0
            lat = int(latd) + (1 if int(latd) >= 0 else -1) * float(latf) / 60.0
            objs.append((nm, lon, lat, float(speed), float(dist)))
        else:
            header.append(line)
    return header, objs


def parse_aspects(text):
    rows = []
    for ln in text.splitlines():
        m = ASP_RE.match(ln.rstrip())
        if m:
            rows.append((int(m.group(1)), m.group(2), m.group(3), m.group(4),
                         int(m.group(5)), int(m.group(6)), m.group(7),
                         float(m.group(8))))
    return rows


def parse_phours(text):
    hdr, rows = [], []
    for ln in text.splitlines():
        if ln.startswith(_META_MARKERS):
            continue  # fixture 元数据标记不属于模式段
        if ln.startswith("# current"):
            continue  # 非确定性行（依赖当前系统时间），生成器与比对侧均剔除
        if ln.startswith("@0601") or ln.startswith("#"):
            hdr.append(ln)
        else:
            m = PH_ROW_RE.match(ln)
            if m:
                rows.append((int(m.group(1)), m.group(2), m.group(3),
                             m.group(4), m.group(5)))
    return hdr, rows


def parse_profto(text):
    meta = {}
    cusps, months = [], []
    for ln in text.splitlines():
        if ln.startswith("# profection"):
            for k in ("natal_jd", "target_jd", "offs", "age"):
                mm = re.search(k + r"=([-0-9.]+)", ln)
                if mm:
                    meta[k] = float(mm.group(1))
        elif ln.startswith("# natal_asc"):
            for k in ("natal_asc", "natal_mc", "prof_asc", "prof_mc"):
                mm = re.search(k + r"=([-0-9.]+)", ln)
                if mm:
                    meta[k] = float(mm.group(1))
        elif ln.startswith("# natal_sign"):
            mm = re.search(r"# natal_sign=(\w+) prof_sign=(\w+) year_lord=(\w+)", ln)
            if mm:
                meta["signs"] = (mm.group(1), mm.group(2), mm.group(3))
        elif ln.startswith("C "):
            m = PROF_C_RE.match(ln)
            if m:
                cusps.append((int(m.group(1)), float(m.group(2))))
        elif ln.startswith("M "):
            m = PROF_M_RE.match(ln)
            if m:
                months.append((int(m.group(1)), float(m.group(2)),
                               m.group(3), m.group(4)))
    return meta, cusps, months


def parse_firdaria(text):
    """Return list of entries from the @0603 block: tuples
    ('P', idx, planet, years, (sy,sm,sd), (ey,em,ed)) or
    ('S', idx, planet, (sy,sm,sd))."""
    entries = []
    for ln in text.splitlines():
        ln = ln.rstrip()
        if ln.startswith(_META_MARKERS):
            continue  # fixture 元数据标记不属于模式段
        if ln.startswith("#"):
            continue  # @0603 块内注释（# mode:/# is_day:）跳过
        m = FIR_P_RE.match(ln)
        if m:
            entries.append(("P", int(m.group(1)), m.group(2), int(m.group(3)),
                            (int(m.group(4)), int(m.group(5)), int(m.group(6))),
                            (int(m.group(7)), int(m.group(8)), int(m.group(9)))))
            continue
        m = FIR_S_RE.match(ln)
        if m:
            entries.append(("S", int(m.group(1)), m.group(2),
                            (int(m.group(3)), int(m.group(4)), int(m.group(5)))))
    return entries


def parse_biorhythm(text):
    """Return list of (offset, physical, emotional, intellectual) per @0604 row."""
    rows = []
    for ln in text.splitlines():
        ln = ln.rstrip()
        if ln.startswith(_META_MARKERS):
            continue  # fixture 元数据标记不属于模式段
        if ln.startswith("#"):
            continue  # @0604 块内注释跳过
        m = BIO_RE.match(ln)
        if m:
            rows.append((int(m.group(1)), float(m.group(2)),
                         float(m.group(3)), float(m.group(4))))
    return rows


def parse_decennial(text):
    """@0605 行 → (kind, idx, planet, (y,m,d))。kind ∈ {'P','S'}。"""
    rows = []
    for ln in text.splitlines():
        ln = ln.rstrip()
        if ln.startswith(_META_MARKERS) or ln.startswith("#"):
            continue
        m = DEC_RE.match(ln)
        if m:
            rows.append((m.group(1), int(m.group(2)), m.group(3),
                         (int(m.group(4)), int(m.group(5)), int(m.group(6)))))
    return rows


def parse_zodrel(text):
    """@0606 行 → (idx, level, sign, (y,m,d), lb)。"""
    rows = []
    for ln in text.splitlines():
        ln = ln.rstrip()
        if ln.startswith(_META_MARKERS) or ln.startswith("#"):
            continue
        m = ZR_RE.match(ln)
        if m:
            rows.append((int(m.group(1)), int(m.group(2)), m.group(3),
                         (int(m.group(4)), int(m.group(5)), int(m.group(6))),
                         int(m.group(7))))
    return rows


def parse_reception(text):
    """@0607 行 → (rank, kind, received, receiver, mutual, aspect)。"""
    rows = []
    for ln in text.splitlines():
        ln = ln.rstrip()
        if ln.startswith(_META_MARKERS) or ln.startswith("#"):
            continue
        m = REC_RE.match(ln)
        if m:
            rows.append((int(m.group(1)), m.group(2), m.group(3), m.group(4),
                         bool(m.group(5)), int(m.group(6))))
    return rows


def parse_houselord(text):
    """@0608 行 → (house, cusp, lord, lord_house, prose)。"""
    rows = []
    for ln in text.splitlines():
        ln = ln.rstrip()
        if ln.startswith(_META_MARKERS) or ln.startswith("#"):
            continue
        m = HL_RE.match(ln)
        if m:
            rows.append((int(m.group(1)), m.group(2), m.group(3),
                         int(m.group(4)), int(m.group(5))))
    return rows


# calendar-year：4 行 × 3 月年历（对齐原版 -K）。首行为 "    January 2026   ..."
CAL_TITLE_RE = re.compile(
    r"^\s*(January|February|March|April|May|June|July|August|September|"
    r"October|November|December)\s+\d{4}")
# ephemeris：定宽列（表头起于 8 宽 7；数据起于 9 宽 7，含 1 字符逆行标记）
EPH_HDR_OFF, EPH_HDR_W = 8, 7
EPH_DAT_OFF, EPH_DAT_W = 9, 7


def _skip_to(text, pred):
    """返回自首个满足 pred 的行起的内容（用于跳过 CLI 先行的 @0203 块）。"""
    lines = text.splitlines()
    for i, ln in enumerate(lines):
        if pred(ln):
            return "\n".join(lines[i:])
    return ""


def parse_calendar_year(text):
    """年历 → 行 token 序列（严格比对，含月份名/年份/星期名/日格/-- 占位）。"""
    body = _skip_to(text, lambda ln: CAL_TITLE_RE.match(ln))
    return [ln.split() for ln in body.splitlines() if ln.split()]


def parse_ephemeris(text):
    """星历 → (列名, [(日期, (列值...))])；列值按定宽切片，含逆行标记。"""
    body = _skip_to(text, lambda ln: ln.startswith("Mo/Dy/Yr"))
    names, rows = [], []
    for ln in body.splitlines():
        if ln.startswith("Mo/Dy/Yr"):
            k = 0
            while EPH_HDR_OFF + EPH_HDR_W * k + 6 <= len(ln):
                cell = ln[EPH_HDR_OFF + EPH_HDR_W * k:
                          EPH_HDR_OFF + EPH_HDR_W * k + EPH_HDR_W]
                names.append(cell[2:6].strip())
                k += 1
            continue
        if not ln.strip():
            continue
        cells, k = [], 0
        while EPH_DAT_OFF + EPH_DAT_W * k + 6 <= len(ln):
            cells.append(ln[EPH_DAT_OFF + EPH_DAT_W * k:
                            EPH_DAT_OFF + EPH_DAT_W * k + EPH_DAT_W])
            k += 1
        rows.append((ln[:8].strip(), tuple(cells)))
    return names, rows


def detect_mode(text, declared):
    if declared:
        return declared
    if "@0617" in text:
        return "primdir"
    if "@0616" in text:
        return "inday-horizon"
    if "@0614" in text:
        # -j0 只发行星表（sign_tables=0）；-j 另含星座/宫位/和谐表
        return "influence-planets" if "# sign_tables=0" in text else "influence"
    if "@0609" in text:
        return "antiscia"
    if "@0604" in text:
        return "biorhythm"
    if "@0603" in text:
        return "firdaria"
    if "@0602" in text:
        return "profto"
    if "@0601" in text:
        return "phours"
    if "@0503" in text or "@0504" in text:
        return "eclipse"
    if "@0403" in text:
        return "synastry"
    if ASP_RE.search(text):
        return "aspects"
    return "natal"


# ---------------------------------------------------------------------------
def parse_eclipse(text):
    """@0503/@0504 食表：返回 (marker, header_lines, [row_tuple])。"""
    marker, hdr, rows = None, [], []
    for ln in text.splitlines():
        if ln.startswith(_META_MARKERS):
            continue
        if ln.startswith("@050"):
            marker = ln.strip()
            continue
        if ln.startswith("#"):
            hdr.append(ln)
            continue
        m = ECL_RE.match(ln.rstrip())
        if m:
            rows.append((int(m.group(1)), int(m.group(2)), int(m.group(3)),
                         int(m.group(4)), int(m.group(5)), m.group(6),
                         m.group(7), m.group(8), m.group(9), m.group(10)))
    return marker, hdr, rows


# @0610 3D 轨道表数据行：`<4字符名>: [  值] [  值] [  值] [  值] [  值]`（%7.3f）
ORB_RE = re.compile(
    r"^(.{4}):\s*\[([^\]]*)\]\s*\[([^\]]*)\]\s*\[([^\]]*)\]\s*\[([^\]]*)\]\s*"
    r"\[([^\]]*)\]\s*$")


def parse_orbit(text):
    """@0610 3D 轨道坐标表 → [(name, angle, x, y, z, len)]（数值转 float）。

    ★ golden fixture 是原版 `-S -os` 的**裸输出**（无 @0610 标记，只有表头
    `Body    Angle …` + 11 个数据行），而本仓 CLI 输出是「@0203 主盘 + @0610 块」
    ⇒ 用 _skip_to 兼容两态：优先找 "@0610"，找不到则落到原版表头行。"""
    body = _skip_to(text, lambda ln: ln.startswith("@0610")
                    or ln.startswith("Body    Angle"))
    rows = []
    for ln in body.splitlines():
        if (ln.startswith(_META_MARKERS) or ln.startswith("#")
                or ln.startswith("@0610")):
            continue
        m = ORB_RE.match(ln.rstrip())
        if m:
            rows.append((m.group(1), float(m.group(2)), float(m.group(3)),
                         float(m.group(4)), float(m.group(5)), float(m.group(6))))
    return rows


def parse_antiscia(text):
    """@0609 映点/反映点/十二分盘：返回 (header_lines, [row_tuple])。"""
    hdr, rows = [], []
    for ln in text.splitlines():
        if ln.startswith(_META_MARKERS):
            continue
        if ln.startswith("@0609") or ln.startswith("#"):
            hdr.append(ln)
            continue
        m = AS_ROW_RE.match(ln.rstrip())
        if m:
            rows.append((int(m.group(1)), m.group(2), m.group(3), m.group(4),
                         m.group(5), m.group(6), m.group(7)))
    return hdr, rows


def parse_synastry(text):
    """@0403 关系网格：返回 (header_lines, [row_tuple])。"""
    hdr, rows = [], []
    for ln in text.splitlines():
        if ln.startswith(_META_MARKERS):
            continue
        if ln.startswith("@0403") or ln.startswith("/z") or ln.startswith("#"):
            hdr.append(ln)
            continue
        m = SYN_ROW_RE.match(ln.rstrip())
        if m:
            rows.append((int(m.group(1)), m.group(2), int(m.group(3)),
                         m.group(4), m.group(5), m.group(6), m.group(7)))
    return hdr, rows


# ---------------------------------------------------------------------------
# Comparators — return (ok, problems_list, max_err_deg, skip_dist_count)
# ---------------------------------------------------------------------------
def cmp_natal(gtext, ctext, lon_tol=None, lat_tol=None, spd_tol=None,
              dist_tol=None, skip_values=None):
    # 允许按模式覆盖容差（如泛音盘 lon'=Mod(lon×N) 会把基础盘残差线性放大 N 倍）
    lon_tol = LON_TOL if lon_tol is None else lon_tol
    lat_tol = LAT_TOL if lat_tol is None else lat_tol
    spd_tol = SPEED_TOL if spd_tol is None else spd_tol
    dist_tol = DIST_TOL if dist_tol is None else dist_tol
    # skip_values：已文档化的引擎缺口对象（仅跳过数值；集合/次序仍严格）
    skip_values = skip_values or set()
    g_head, gobjs = parse_objects(gtext)
    c_head, cobjs = parse_objects(ctext)
    problems = []
    if len(g_head) < 2 or len(c_head) < 2:
        problems.append("header too short (golden=%d cli=%d)" %
                        (len(g_head), len(c_head)))
        return False, problems, 0.0, 0
    for tag, a, b in (("@0203", g_head[0], c_head[0]), ("/zi", g_head[1], c_head[1])):
        if a != b:
            problems.append("header %s mismatch:\n  golden: %r\n  cli:    %r" %
                            (tag, a, b))
    gnames = [o[0] for o in gobjs]
    cnames = [o[0] for o in cobjs]
    if gnames != cnames:
        problems.append("object set mismatch:\n  golden(%d): %s\n  cli(%d):    %s" %
                        (len(gnames), gnames, len(cnames), cnames))
        return False, problems, 0.0, 0
    max_err = 0.0
    n_skip = 0
    for (gn, glon, glat, gspd, gdst), (cn, clon, clat, cspd, cdst) in \
            zip(gobjs, cobjs):
        if gn in skip_values:      # 引擎缺口对象：存在性与次序已严格，数值跳过
            n_skip += 1
            continue
        max_err = max(max_err, abs(glon - clon))
        if abs(glon - clon) > lon_tol:
            problems.append("%s longitude: golden=%.9f cli=%.9f" % (gn, glon, clon))
        if abs(glat - clat) > lat_tol:
            problems.append("%s latitude: golden=%.9f cli=%.9f" % (gn, glat, clat))
        if abs(gspd - cspd) > spd_tol:
            problems.append("%s speed: golden=%.9f cli=%.9f" % (gn, gspd, cspd))
        if gn in SKIP_DIST:
            n_skip += 1
        elif abs(gdst - cdst) > dist_tol:
            problems.append("%s distance: golden=%.9f cli=%.9f" % (gn, gdst, cdst))
    return not problems, problems, max_err, n_skip


def cmp_restrict(gtext, ctext):
    """-R 对象可见性族：@0203 同构表，仅跳过 RESTRICT_GAP 的数值（小行星/
    Proserpina 星历数据缺失，见 RESTRICT_GAP 注释）。"""
    return cmp_natal(gtext, ctext, skip_values=RESTRICT_GAP)


def cmp_aspects(gtext, ctext):
    gr, cr = parse_aspects(gtext), parse_aspects(ctext)
    problems = []
    if len(gr) != len(cr):
        problems.append("aspect count mismatch: golden=%d cli=%d" %
                        (len(gr), len(cr)))
        return False, problems, 0.0, 0
    for (grank, go1, ga, go2, gd, gm, gs, gp), \
        (crank, co1, ca, co2, cd, cm, cs, cp) in zip(gr, cr):
        if (go1, ga, go2) != (co1, ca, co2):
            problems.append("aspect %d mismatch: golden=%s|%s|%s cli=%s|%s|%s" %
                            (grank, go1, ga, go2, co1, ca, co2))
        if (gd, gm, gs) != (cd, cm, cs):
            problems.append("aspect %d orb mismatch: golden=%d°%d'%s cli=%d°%d'%s" %
                            (grank, gd, gm, gs, cd, cm, cs))
        if abs(gp - cp) > 0.01:
            problems.append("aspect %d power: golden=%.2f cli=%.2f" %
                            (grank, gp, cp))
    return not problems, problems, 0.0, 0


def cmp_phours(gtext, ctext):
    gh, gr = parse_phours(gtext)
    ch, cr = parse_phours(ctext)
    problems = []
    if gh != ch:
        for a, b in zip(gh, ch):
            if a != b:
                problems.append("phours header mismatch:\n  golden: %r\n  cli:    %r" %
                                (a, b))
                break
        if len(gh) != len(ch):
            problems.append("phours header count: golden=%d cli=%d" %
                            (len(gh), len(ch)))
    if len(gr) != len(cr):
        problems.append("phours row count: golden=%d cli=%d" % (len(gr), len(cr)))
        return False, problems, 0.0, 0
    for (gi, grul, gs, ge, gdn), (ci, crul, cs, ce, cdn) in zip(gr, cr):
        if (grul, gs, ge, gdn) != (crul, cs, ce, cdn):
            problems.append("phours H%d mismatch: golden=%s %s %s %s cli=%s %s %s %s" %
                            (gi, grul, gs, ge, gdn, crul, cs, ce, cdn))
    return not problems, problems, 0.0, 0


def cmp_profto(gtext, ctext):
    gmeta, gcusps, gmonths = parse_profto(gtext)
    cmeta, ccusps, cmonths = parse_profto(ctext)
    problems = []
    for k in ("natal_asc", "natal_mc", "prof_asc", "prof_mc"):
        if abs(gmeta.get(k, 0) - cmeta.get(k, 0)) > 1e-6:
            problems.append("%s: golden=%.9f cli=%.9f" %
                            (k, gmeta.get(k), cmeta.get(k)))
    for k in ("natal_jd", "target_jd", "offs", "age"):
        if abs(gmeta.get(k, 0) - cmeta.get(k, 0)) > 1e-3:
            problems.append("%s: golden=%.9f cli=%.9f" %
                            (k, gmeta.get(k), cmeta.get(k)))
    if gmeta.get("signs") != cmeta.get("signs"):
        problems.append("signs/lord mismatch: golden=%s cli=%s" %
                        (gmeta.get("signs"), cmeta.get("signs")))
    if len(gcusps) != 12 or len(gcusps) != len(ccusps):
        problems.append("cusps count: golden=%d cli=%d" % (len(gcusps), len(ccusps)))
    else:
        for (gi, gv), (ci, cv) in zip(gcusps, ccusps):
            if gi != ci or abs(gv - cv) > 1e-6:
                problems.append("C%d: golden=%.9f cli=%.9f" % (gi, gv, cv))
    if len(gmonths) != 12 or len(gmonths) != len(cmonths):
        problems.append("months count: golden=%d cli=%d" %
                        (len(gmonths), len(cmonths)))
    else:
        for (gi, gv, gs, gr), (ci, cv, cs, cr) in zip(gmonths, cmonths):
            if (gi, gs, gr) != (ci, cs, cr) or abs(gv - cv) > 1e-6:
                problems.append("M%d: golden=%.9f %s %s cli=%.9f %s %s" %
                                (gi, gv, gs, gr, cv, cs, cr))
    return not problems, problems, 0.0, 0


def cmp_firdaria(gtext, ctext):
    gp, cp = parse_firdaria(gtext), parse_firdaria(ctext)
    problems = []
    if len(gp) != len(cp):
        problems.append("firdaria entry count: golden=%d cli=%d" % (len(gp), len(cp)))
        return False, problems, 0.0, 0
    for a, b in zip(gp, cp):
        if a != b:
            problems.append("firdaria mismatch: golden=%r cli=%r" % (a, b))
    return not problems, problems, 0.0, 0


def cmp_biorhythm(gtext, ctext):
    gr, cr = parse_biorhythm(gtext), parse_biorhythm(ctext)
    problems = []
    if len(gr) != len(cr):
        problems.append("biorhythm row count: golden=%d cli=%d" % (len(gr), len(cr)))
        return False, problems, 0.0, 0
    for (go, gp, ge, gi), (co, cp, ce, ci) in zip(gr, cr):
        if go != co:
            problems.append("biorhythm offset mismatch: golden=%d cli=%d" % (go, co))
        if abs(gp - cp) > 0.05:
            problems.append("biorhythm physical@%d: golden=%.1f cli=%.1f" % (go, gp, cp))
        if abs(ge - ce) > 0.05:
            problems.append("biorhythm emotional@%d: golden=%.1f cli=%.1f" % (go, ge, ce))
        if abs(gi - ci) > 0.05:
            problems.append("biorhythm intellectual@%d: golden=%.1f cli=%.1f" % (go, gi, ci))
    return not problems, problems, 0.0, 0


def _cmp_rows(name, parse_fn, gtext, ctext, marker=None):
    """结构化行模式的通用严格比对（日期/枚举均为离散值，无需容差）。

    marker：该模式的机器文本头（如 "@0607"）。用它区分两种"0 行"——
      ① 有 marker 但 0 行 = 合法空结果（如某盘本就无互容），两边一致即通过；
      ② 无 marker = 模式段缺失/格式漂移，必须报错（防假阴性）。
    """
    g, c = parse_fn(gtext), parse_fn(ctext)
    problems = []
    if marker is not None and marker not in gtext:
        problems.append("%s: golden 无 %s 段（模式缺失或格式漂移？）" % (name, marker))
        return False, problems, 0.0, 0
    if len(g) != len(c):
        problems.append("%s row count: golden=%d cli=%d" % (name, len(g), len(c)))
        return False, problems, 0.0, 0
    for i, (a, b) in enumerate(zip(g, c)):
        if a != b:
            problems.append("%s row %d mismatch: golden=%r cli=%r" % (name, i, a, b))
    return not problems, problems, 0.0, 0


def cmp_decennial(gtext, ctext):
    return _cmp_rows("decennial", parse_decennial, gtext, ctext, "@0605")


def cmp_zodrel(gtext, ctext):
    return _cmp_rows("zodrel", parse_zodrel, gtext, ctext, "@0606")


def cmp_reception(gtext, ctext):
    return _cmp_rows("reception", parse_reception, gtext, ctext, "@0607")


def cmp_houselord(gtext, ctext):
    return _cmp_rows("houselord", parse_houselord, gtext, ctext, "@0608")


def cmp_calendar_year(gtext, ctext):
    g, c = parse_calendar_year(gtext), parse_calendar_year(ctext)
    problems = []
    if len(g) != len(c):
        problems.append("calendar row count: golden=%d cli=%d" % (len(g), len(c)))
        return False, problems, 0.0, 0
    for i, (a, b) in enumerate(zip(g, c)):
        if a != b:
            problems.append("calendar row %d:\n  golden: %r\n  cli:    %r" % (i, a, b))
    return not problems, problems, 0.0, 0


def cmp_ephemeris(gtext, ctext):
    gn, gr = parse_ephemeris(gtext)
    cn, cr = parse_ephemeris(ctext)
    problems = []
    if gn != cn:
        problems.append("ephemeris columns:\n  golden: %r\n  cli:    %r" % (gn, cn))
        return False, problems, 0.0, 0
    if len(gr) != len(cr):
        problems.append("ephemeris row count: golden=%d cli=%d" % (len(gr), len(cr)))
        return False, problems, 0.0, 0
    for (gd, gc), (cd, cc) in zip(gr, cr):
        if gd != cd or gc != cc:
            problems.append("ephemeris %s:\n  golden: %r\n  cli:    %r" % (gd, gc, cc))
    return not problems, problems, 0.0, 0


def cmp_eclipse(gtext, ctext):
    """@0503/@0504 食表：年月日时分+type 严格，jd/mag/lon/lat 走容差（跨平台浮点）。"""
    gm, gh, gr = parse_eclipse(gtext)
    cm, ch, cr = parse_eclipse(ctext)
    problems = []
    if gm != cm:
        problems.append("eclipse marker: golden=%r cli=%r" % (gm, cm))
    if gh != ch:
        problems.append("eclipse header: golden=%r cli=%r" % (gh, ch))
    if len(gr) != len(cr):
        problems.append("eclipse row count: golden=%d cli=%d" % (len(gr), len(cr)))
        return False, problems, 0.0, 0
    for g, c in zip(gr, cr):
        if g[:6] != c[:6]:
            problems.append("eclipse date/type: golden=%r cli=%r" % (g[:6], c[:6]))
            continue
        for i, tol in ((6, 1e-4), (7, 1e-3), (8, 1e-3), (9, 1e-3)):
            if abs(float(g[i]) - float(c[i])) > tol:
                problems.append("eclipse col%d: golden=%s cli=%s" % (i, g[i], c[i]))
    return not problems, problems, 0.0, 0


def cmp_antiscia(gtext, ctext):
    """@0609 映点表：slot/name 严格，anti/contra/dodec/ra/decl 走 1e-6 容差。"""
    gh, gr = parse_antiscia(gtext)
    ch, cr = parse_antiscia(ctext)
    problems = []
    if gh != ch:
        problems.append("antiscia header: golden=%r cli=%r" % (gh, ch))
    if len(gr) != len(cr):
        problems.append("antiscia row count: golden=%d cli=%d" % (len(gr), len(cr)))
        return False, problems, 0.0, 0
    for g, c in zip(gr, cr):
        if g[:2] != c[:2]:
            problems.append("antiscia slot/name: golden=%r cli=%r" % (g[:2], c[:2]))
            continue
        for i in range(2, 7):
            if abs(float(g[i]) - float(c[i])) > 1e-6:
                problems.append("antiscia col%d: golden=%s cli=%s" % (i, g[i], c[i]))
    return not problems, problems, 0.0, 0


def cmp_synastry(gtext, ctext):
    """@0403 关系网格：objA/asp/objB 严格，lonA/lonB/orb/exact 走 1e-6 容差。"""
    gh, gr = parse_synastry(gtext)
    ch, cr = parse_synastry(ctext)
    problems = []
    if gh != ch:
        problems.append("synastry header: golden=%r cli=%r" % (gh, ch))
    if len(gr) != len(cr):
        problems.append("synastry row count: golden=%d cli=%d" % (len(gr), len(cr)))
        return False, problems, 0.0, 0
    for g, c in zip(gr, cr):
        if g[:3] != c[:3]:
            problems.append("synastry objA/asp/objB: golden=%r cli=%r" % (g[:3], c[:3]))
            continue
        for i in range(3, 7):
            if abs(float(g[i]) - float(c[i])) > 1e-6:
                problems.append("synastry col%d: golden=%s cli=%s" % (i, g[i], c[i]))
    return not problems, problems, 0.0, 0


def cmp_orbit(gtext, ctext):
    """@0610 3D 轨道表：对象名严格，angle/x/y/z/len 走 5e-4 绝对容差。

    ★ 容差为何不用 1e-6：本表以 %7.3f 输出、值域跨 0.002~35 AU，fixture 在
    Windows 生成 / Linux CI 复跑时末位可能落在舍入边界（x.xxx5）⇒ 5e-4 吸收
    「同一数值、打印位翻转」的伪差异；真实算法漂移（0.001 AU 级）远大于此。"""
    g, c = parse_orbit(gtext), parse_orbit(ctext)
    problems = []
    if len(g) != len(c):
        return False, ["orbit row count: golden=%d cli=%d" % (len(g), len(c))], 0.0, 0
    maxerr = 0.0
    for i, (a, b) in enumerate(zip(g, c)):
        if a[0] != b[0]:
            problems.append("orbit row %d name: golden=%r cli=%r" % (i, a[0], b[0]))
            continue
        for k in range(1, 6):
            d = abs(a[k] - b[k])
            if d > maxerr:
                maxerr = d
            if d > 5e-4:
                problems.append(
                    "orbit row %d %s: golden=%.3f cli=%.3f (d=%.6f)"
                    % (i, ("angle", "x", "y", "z", "len")[k - 1], a[k], b[k], d))
    return not problems, problems, maxerr, 0


# @0611 地平表数据行：
#   `Sun     : +72°37' 283°42' (1.00s 0.24e) [   0.0   0.0] [-131.5-117.0]`
# 字段：8 字符名 | ±度分（高度） | 度分（方位） | (矢量 y + 方向) (矢量 x + 方向) |
#       [太阳方位差 高度差] [月亮方位差 高度差]
HZ_RE = re.compile(
    r"^(.{8}):\s+([+-])\s*(\d+)\u00b0(\d+)'\s+(\d+)\u00b0(\d+)'\s+"
    r"\((\d+\.\d+)([a-z])\s+(\d+\.\d+)([a-z])\)\s+"
    r"\[([^\]]*)\]\s+\[([^\]]*)\]\s*$")
_HZ_NUM = re.compile(r"-?\d+\.\d")


def parse_horizon(text):
    """@0611 地平方位/高度表 → [dict]（数值转 float，方向符转 str）。

    ★ golden fixture 是原版 `-Z -os` 的**裸输出**（无 @0611 标记，只有表头
    `Body    Altitude …` + 14 个数据行），而本仓 CLI 是「@0203 主盘 + @0611 块」
    ⇒ _skip_to 兼容两态（优先 "@0611"，否则落到含 "Azi. Vector" 的表头行）。"""
    body = _skip_to(text, lambda ln: ln.startswith("@0611")
                    or "Azi. Vector" in ln)
    rows = []
    for ln in body.splitlines():
        if (ln.startswith(_META_MARKERS) or ln.startswith("#")
                or ln.startswith("@0611")):
            continue
        m = HZ_RE.match(ln.rstrip())
        if not m:
            continue
        alt = int(m.group(2) + m.group(3)) + int(m.group(4)) / 60.0
        if m.group(2) == "-":
            alt = -alt
        azi = int(m.group(5)) + int(m.group(6)) / 60.0
        sun = [float(v) for v in _HZ_NUM.findall(m.group(11))]
        moo = [float(v) for v in _HZ_NUM.findall(m.group(12))]
        if len(sun) != 2 or len(moo) != 2:
            continue
        rows.append({"name": m.group(1), "alt": alt, "azi": azi,
                     "vy": float(m.group(7)), "vyDir": m.group(8),
                     "vx": float(m.group(9)), "vxDir": m.group(10),
                     "sunAzi": sun[0], "sunAlt": sun[1],
                     "mooAzi": moo[0], "mooAlt": moo[1]})
    return rows


def _angwrap(d):
    """角度差的回绕距离（0/360 等价）。"""
    d = abs(d)
    if d > 360.0:
        d = d % 360.0
    return min(d, 360.0 - d)


def cmp_horizon(gtext, ctext):
    """@0611 地平表：对象名严格；角量走回绕容差。

    容差依据（均按**打印精度**定，非凭感觉）：
      alt 打印到弧分（1/60°=0.0167）⇒ 0.02；azi 同 ⇒ 0.02（含回绕）；
      方位矢量打印 %.2f ⇒ 0.01；[太阳/月亮 差] 打印 %.1f ⇒ 0.1。

    ★★ 刀锋（knife-edge，必须显式豁免，否则跨平台必红）：
      升交点(Asc)恒在地平线上 ⇒ alt ≡ 0、且其 azi 可落在 0/360 边界。
      这类行的 **±0 符号**、**sin(azi) 的符号（决定 vyDir）**、以及
      golden 那个「|v|<180 ? v : sign(v)*(360-|v|)」折返（输入被 ±360 推离
      有效域时结果会整体反号）都**不是稳定契约**。故：
        · |gold.alt| < 0.05        → alt 只比量级（忽略 ±0 符号）
        · _angwrap(gold.azi) < 0.05 → 豁免 vyDir 与 sunAzi/mooAzi 的符号
          （两者改比 |gold| vs |cli|）。"""
    g, c = parse_horizon(gtext), parse_horizon(ctext)
    problems = []
    if len(g) != len(c):
        return False, ["horizon row count: golden=%d cli=%d" % (len(g), len(c))], 0.0, 0
    maxerr = 0.0
    for i, (a, b) in enumerate(zip(g, c)):
        if a["name"] != b["name"]:
            problems.append("horizon row %d name: golden=%r cli=%r"
                            % (i, a["name"], b["name"]))
            continue
        edge_alt = abs(a["alt"]) < 0.05
        edge_azi = _angwrap(a["azi"]) < 0.05
        de = abs(abs(a["alt"]) - abs(b["alt"])) if edge_alt else abs(a["alt"] - b["alt"])
        if de > 0.02:
            problems.append("horizon row %d alt: golden=%.4f cli=%.4f (d=%.6f)"
                            % (i, a["alt"], b["alt"], de))
        da = _angwrap(a["azi"] - b["azi"])
        if da > maxerr:
            maxerr = da
        if da > 0.02:
            problems.append("horizon row %d azi: golden=%.4f cli=%.4f (d=%.6f)"
                            % (i, a["azi"], b["azi"], da))
        for k in ("vy", "vx"):
            d = abs(a[k] - b[k])
            if d > 0.01:
                problems.append("horizon row %d %s: golden=%.4f cli=%.4f (d=%.6f)"
                                % (i, k, a[k], b[k], d))
        if not edge_azi and a["vyDir"] != b["vyDir"]:
            problems.append("horizon row %d vyDir: golden=%r cli=%r"
                            % (i, a["vyDir"], b["vyDir"]))
        if a["vxDir"] != b["vxDir"]:
            problems.append("horizon row %d vxDir: golden=%r cli=%r"
                            % (i, a["vxDir"], b["vxDir"]))
        for k in ("sunAzi", "mooAzi", "sunAlt", "mooAlt"):
            if edge_azi and k.endswith("Azi"):
                d = abs(abs(a[k]) - abs(b[k]))
            else:
                d = abs(a[k] - b[k])
            if d > 0.1:
                problems.append("horizon row %d %s: golden=%.4f cli=%.4f (d=%.6f)"
                                % (i, k, a[k], b[k], d))
    return not problems, problems, maxerr, 0


# ---------------------------------------------------------------------------
# JSON 通道比对（--json）：把 stdout 解析为「拼接的 JSON 文档流」，逐文档深比。
# 用途：锁定 JSON 结构/键集/枚举/文档数漂移（数值正确性由 unit_* oracle 兜底）。
# ---------------------------------------------------------------------------
JSON_NUM_TOL = 1e-4     # 数值绝对容差：容忍跨平台浮点噪声，仍能捕获结构性漂移


def _json_stream(text):
    """解析「连续拼接」的 JSON 文档流（CLI --json 每块输出一个文档，换行分隔）。

    先剥掉 fixture 头部的 `# golden:/# mode:/# cmd:` 元数据行（JSON 内不会出现
    行首 `#`），再用 raw_decode 逐个取出顶层文档。"""
    body = "\n".join(ln for ln in text.splitlines() if not ln.startswith("#"))
    dec = json.JSONDecoder()
    out, i, n = [], 0, len(body)
    while i < n:
        while i < n and body[i] in " \t\r\n":
            i += 1
        if i >= n:
            break
        obj, i = dec.raw_decode(body, i)
        out.append(obj)
    return out


def _json_diff(g, c, path, problems):
    if isinstance(g, dict) and isinstance(c, dict):
        if set(g) != set(c):
            problems.append("%s keys: golden=%s cli=%s" %
                            (path, sorted(g), sorted(c)))
            return
        for k in g:
            _json_diff(g[k], c[k], "%s.%s" % (path, k), problems)
    elif isinstance(g, list) and isinstance(c, list):
        if len(g) != len(c):
            problems.append("%s len: golden=%d cli=%d" % (path, len(g), len(c)))
            return
        for i, (x, y) in enumerate(zip(g, c)):
            _json_diff(x, y, "%s[%d]" % (path, i), problems)
    elif isinstance(g, bool) or isinstance(c, bool):
        if g is not c:
            problems.append("%s: golden=%r cli=%r" % (path, g, c))
    elif isinstance(g, (int, float)) and isinstance(c, (int, float)):
        if abs(float(g) - float(c)) > JSON_NUM_TOL:
            problems.append("%s: golden=%s cli=%s" % (path, g, c))
    else:
        if g != c:
            problems.append("%s: golden=%r cli=%r" % (path, g, c))


def cmp_json(gtext, ctext):
    problems = []
    try:
        g = _json_stream(gtext)
    except Exception as e:      # noqa: BLE001
        return False, ["golden JSON 解析失败: %r" % e], 0.0, 0
    try:
        c = _json_stream(ctext)
    except Exception as e:      # noqa: BLE001
        return False, ["cli JSON 解析失败: %r" % e], 0.0, 0
    if len(g) != len(c):
        problems.append("json 文档数: golden=%d cli=%d" % (len(g), len(c)))
        return False, problems, 0.0, 0
    for i, (a, b) in enumerate(zip(g, c)):
        _json_diff(a, b, "doc%d" % i, problems)
    return not problems, problems, 0.0, 0


# ---------------------------------------------------------------------------
# P2 -l Gauquelin 36-sector（golden -l 正式 / -l0 近似）机器文本比对
# ---------------------------------------------------------------------------
# golden `-l`/`-l0` 的 `-os` 人类表列头：
#   "Body  Sector Plus    House   Sign Ret. Latit. Veloc. 18 12"
# 形如 "Sun : Sec  9 + [10th house] 11Can41   + 0°00' +0.953  5  3"
# AAS 机读块为 @0612（tab 分隔：obj name sec plus house lon lat retro vel div18 div12）。
# parse_sector 同时兼容两种格式（凭 @0612 标记区分）。
SEC_SIGN = {"Ari": 1, "Tau": 2, "Gem": 3, "Can": 4, "Leo": 5, "Vir": 6,
            "Lib": 7, "Sco": 8, "Sag": 9, "Cap": 10, "Aqu": 11, "Pis": 12}
SEC_RE = re.compile(
    r"^(\S+?)\s*:?\s*Sec\s+(\d+)\s+([+-])\s+\[\s*(\d+)[^\]]*\]\s+"
    r"(\d{1,2})([A-Za-z]{3})(\d{2})(\s+R)?\s+"
    r"([+-]?\s*\d+)°(\d+)'\s+([+-]?\d+\.\d+)\s+(\d+)\s+(\d+)")
# 金样/机读块里的 plus-zone 汇总（轻量交叉校验，容差 0.02%）
_SEC_SUMM_G = re.compile(r"Plus zones:\s*(\d+)/36\s*=\s*([\d.]+)")
_SEC_PL_G = re.compile(r"Planets in plus zones:\s*(\d+)/(\d+)\s*=\s*([\d.]+)")
_SEC_SUMM_A = re.compile(
    r"^SUMMARY\s+(\d+)\s+(\d+)\s+([\d.]+)\s+(\d+)\s+(\d+)\s+([\d.]+)")


def _sector_summary(text):
    a = _SEC_SUMM_A.search(text)
    if a:
        return {"zones": int(a.group(1)), "zpct": float(a.group(3)),
                "pl": int(a.group(4)), "ppct": float(a.group(6))}
    m, p = _SEC_SUMM_G.search(text), _SEC_PL_G.search(text)
    if m and p:
        return {"zones": int(m.group(1)), "zpct": float(m.group(2)),
                "pl": int(p.group(1)), "ppct": float(p.group(3))}
    return None


def parse_sector(text):
    """Gauquelin 扇区 → [dict(name,sec,plus,house,lon,lat,retro,vel,div18,div12)]。

    兼容 golden 人类表（-os 裸输出）与 AAS @0612 机读块：golden 无 @0612 标记
    → 走 SEC_RE 解析；AAS 含 @0612 → 从该块 tab 行解析。两种格式名字/次序一致。
    """
    rows = []
    inblock = False
    for ln in text.splitlines():
        if ln.startswith("@0612"):
            inblock = True
            continue
        if inblock:
            if ln.startswith("#") or ln.startswith("SUMMARY") \
                    or ln.startswith("ZONE"):
                continue
            if not ln.strip():
                continue
            p = ln.split("\t")
            if len(p) < 11:
                continue
            name = p[1].strip()
            sec = int(p[2])
            plus = p[3]
            house = int(p[4])
            lon = float(p[5])
            lat = float(p[6])
            retro = (p[7].strip() == "-")
            vel = 0.0 if p[8] in ("", "_") else float(p[8])
            div18 = int(p[9])
            div12 = int(p[10])
            rows.append(dict(name=name, sec=sec, plus=plus, house=house,
                             lon=lon, lat=lat, retro=retro, vel=vel,
                             div18=div18, div12=div12))
        else:
            m = SEC_RE.match(ln.strip())
            if not m:
                continue
            name = m.group(1)
            sec = int(m.group(2))
            plus = m.group(3)
            house = int(m.group(4))
            deg, sgn, mn = int(m.group(5)), m.group(6), int(m.group(7))
            retro = m.group(8) is not None
            latraw = m.group(9).replace(" ", "")
            lat = abs(int(latraw)) + int(m.group(10)) / 60.0
            if latraw.startswith("-"):
                lat = -lat
            vel = float(m.group(11))
            div18 = int(m.group(12))
            div12 = int(m.group(13))
            lon = (SEC_SIGN[sgn] - 1) * 30.0 + deg + mn / 60.0
            rows.append(dict(name=name, sec=sec, plus=plus, house=house,
                             lon=lon, lat=lat, retro=retro, vel=vel,
                             div18=div18, div12=div12))
    return rows


def cmp_sector(gtext, ctext):
    """@0612 Gauquelin 扇区：对象名/次序严格；sec/plus/house/retro/div 严格；
    角量（lon/lat）走 0.02°/0.05° 容差（golden 以弧分打印，AAS 取全精度）；
    vel 走 0.02 容差（golden 3 位、AAS 4 位小数）。另做 SUMMARY 轻量交叉校验。"""
    g = parse_sector(gtext)
    c = parse_sector(ctext)
    problems = []
    if len(g) != len(c):
        return False, ["sector row count: golden=%d cli=%d" %
                       (len(g), len(c))], 0.0, 0
    max_err = 0.0
    for i, (a, b) in enumerate(zip(g, c)):
        if a["name"] != b["name"]:
            problems.append("sector row %d name: golden=%r cli=%r" %
                            (i, a["name"], b["name"]))
            continue
        if a["sec"] != b["sec"]:
            problems.append("sector row %d %s sec: golden=%d cli=%d" %
                            (i, a["name"], a["sec"], b["sec"]))
        if a["plus"] != b["plus"]:
            problems.append("sector row %d %s plus: golden=%r cli=%r" %
                            (i, a["name"], a["plus"], b["plus"]))
        if a["house"] != b["house"]:
            problems.append("sector row %d %s house: golden=%d cli=%d" %
                            (i, a["name"], a["house"], b["house"]))
        if a["retro"] != b["retro"]:
            problems.append("sector row %d %s retro: golden=%s cli=%s" %
                            (i, a["name"], a["retro"], b["retro"]))
        if a["div18"] != b["div18"]:
            problems.append("sector row %d %s div18: golden=%d cli=%d" %
                            (i, a["name"], a["div18"], b["div18"]))
        if a["div12"] != b["div12"]:
            problems.append("sector row %d %s div12: golden=%d cli=%d" %
                            (i, a["name"], a["div12"], b["div12"]))
        e = abs(a["vel"] - b["vel"])
        max_err = max(max_err, e)
        if e > 0.02:
            problems.append("sector row %d %s vel: golden=%.4f cli=%.4f" %
                            (i, a["name"], a["vel"], b["vel"]))
        e = abs(a["lon"] - b["lon"])
        max_err = max(max_err, e)
        if e > 0.02:
            problems.append("sector row %d %s lon: golden=%.4f cli=%.4f" %
                            (i, a["name"], a["lon"], b["lon"]))
        e = abs(a["lat"] - b["lat"])
        max_err = max(max_err, e)
        if e > 0.05:
            problems.append("sector row %d %s lat: golden=%.4f cli=%.4f" %
                            (i, a["name"], a["lat"], b["lat"]))
    gs, cs = _sector_summary(gtext), _sector_summary(ctext)
    if gs and cs:
        if gs["zones"] != cs["zones"]:
            problems.append("sector plus-zones count: golden=%d cli=%d" %
                            (gs["zones"], cs["zones"]))
        if abs(gs["zpct"] - cs["zpct"]) > 0.02:
            problems.append("sector plus-zones pct: golden=%.2f cli=%.2f" %
                            (gs["zpct"], cs["zpct"]))
        if gs["pl"] != cs["pl"]:
            problems.append("sector plus-planets count: golden=%d cli=%d" %
                            (gs["pl"], cs["pl"]))
        if abs(gs["ppct"] - cs["ppct"]) > 0.02:
            problems.append("sector plus-planets pct: golden=%.2f cli=%.2f" %
                            (gs["ppct"], cs["ppct"]))
    return not problems, problems, max_err, 0


# ---------------------------------------------------------------------------
# P2 -m 中点列表（@0613）
# ---------------------------------------------------------------------------
MID_SIG = {'Ari': 0, 'Tau': 1, 'Gem': 2, 'Can': 3, 'Leo': 4, 'Vir': 5,
           'Lib': 6, 'Sco': 7, 'Sag': 8, 'Cap': 9, 'Aqu': 10, 'Pis': 11}
# golden 人类表每行：N:  <SzZodiac>  <obj1> (Sign) & (Sign) <obj2>  -  X°YY' degree span.
# SzZodiac = <deg><3字母星座><分>(可选'秒)；跨度 = X°YY'。
MID_ROW_RE = re.compile(
    r'^\s*\d+:\s+(\d+)(Ari|Tau|Gem|Can|Leo|Vir|Lib|Sco|Sag|Cap|Aqu|Pis)(\d+)'
    r"(?:'(\d+))?\s+.*?-\s+(\d+)\xb0(\d+)\x27\s*degree span\.?\s*$")
# AAS @0613 机读块每行（9 列 TSV）：count mid_deg obj1 obj2 sign1 sign2 ret1 ret2 span_arcmin
MID_BLOCK_RE = re.compile(
    r'^(\d+)\t([\d.]+)\t(\d+)\t(\d+)\t(\d+)\t(\d+)\t(-?\d+)\t(-?\d+)\t(\d+)\s*$')


def parse_midpoint(text):
    """@0613 中点列表 → [(arcmin, span_arcmin)]，与展示精度无关（见 cmp_midpoint）。

    兼容两态：
    * AAS 含 @0613 机读块 ⇒ 只解析该块 tab 行，中點黄经取 mid_deg*60 取整；
    * golden 人类表（无 @0613）⇒ 正则解析每行，中點黄经取「度×60+分」**忽略秒**
      （SzZodiac 的秒是展示噪声，golden 与 AAS 均按弧分截断 floor(l*60)）。
    """
    rows = []
    if "@0613" in text:
        inblock = False
        for ln in text.splitlines():
            if ln.startswith("@0613"):
                inblock = True
                continue
            if not inblock:
                continue
            if ln.startswith("#") or not ln.strip():
                continue
            m = MID_BLOCK_RE.match(ln)
            if not m:
                continue
            arcmin = int(round(float(m.group(2)) * 60.0))
            rows.append((arcmin, int(m.group(9))))
    else:
        for ln in text.splitlines():
            m = MID_ROW_RE.match(ln)
            if not m:
                continue
            # 注意：group(1)=星座内度数、group(2)=星座名、group(3)=分钟；
            # 必须叠加星座偏移（sign*30*60），否则 0Tau34 会被误算成 34 而非 1834。
            sign = MID_SIG[m.group(2)]
            arcmin = sign * 30 * 60 + int(m.group(1)) * 60 + int(m.group(3))   # 忽略秒（group 4）
            span = int(m.group(5)) * 60 + int(m.group(6))
            rows.append((arcmin, span))
    return rows


def cmp_midpoint(gtext, ctext):
    """@0613 中点列表：按**多重集（顺序无关）**比对 (中点弧分, 跨度弧分) 两元组。

    ★ 关键事实（2026-09-21 实测，推翻旧 plan「行序严格相等」假设）：
    golden `-m` 的 ChartMidpoint 迭代选择**并非弧长升序**——它每轮取剩余
    最小 m，但因 tie-break `(m==mcut && (i>icut || (i==icut && j>jcut)))` 与
    `grid->n[j][i]` 镜像索引的交互，实测输出有 11 处下降步（如 1773→34），
    即 golden 自身排列非单调。AAS 的 @0613 块则按 (mid, obj1, obj2) 干净升序。
    两者**值集完全相同**（bj 场景 golden 435 = AAS 435，独家值=0），
    故正确性判定必须是**顺序无关的多重集相等**，而非逐行对齐。

    比对只在**弧分整数**空间（中点黄经 / 跨度），规避对象名、秒、展示噪声：
    * 中点黄经：golden `deg×60+min`（忽略秒）= AAS `floor(l*60)` = 同一整数弧分；
    * 跨度：两者均为 `(int)(MinDistance*60)` 截断 ⇒ 同一整数弧分。
    浮点残差为零，比对精确。"""
    g = parse_midpoint(gtext)
    c = parse_midpoint(ctext)
    problems = []
    if len(g) != len(c):
        return False, ["midpoint row count: golden=%d cli=%d" % (len(g), len(c))], 0.0, 0
    gs = sorted(g)
    cs = sorted(c)
    for i, (a, b) in enumerate(zip(gs, cs)):
        if a[0] != b[0]:
            problems.append("midpoint set diff @%d arcmin: golden=%d cli=%d" % (i, a[0], b[0]))
        # ★ 跨度 = (int)(MinDistance*60) 截断：两实现浮点求值在整数边界处会
        # 产生 ±1 抖动（如 3221.9999 vs 3222.0001 截断成 3221/3222）。属浮点噪声
        # 非真差，故跨度允许 ±1 弧分容差；中點黄经为精确整数重建，须严格相等。
        if abs(a[1] - b[1]) > 1:
            problems.append("midpoint set diff @%d span: golden=%d cli=%d" % (i, a[1], b[1]))
    return not problems, problems, 0.0, 0


# ---------------------------------------------------------------------------
# P2 第八片 印度占星 Jyotish（@0618，oracle 自产基线：golden 侧也是 AAS 输出）
# ---------------------------------------------------------------------------
JY_META_RE = re.compile(r"^# ordinal=(-?\d+) division=(-?\d+) name=(\S+) rows=(\d+)$")
JY_ROW_RE = re.compile(
    r"^(\d+)\t(\S+)\t(-?[\d.]+)\t(\d+)\t(\S+)\t(\d+)\t(\d+)\t(\d+)\t(\d+)\t(.+)$")

def parse_jyotish(text):
    """@0618 块 → (meta dict, [rows])。行 = TSV 10 列（slot..nak_name）。
    有标记 0 行 = 合法空（越界 ordinal 防御返回）；无标记 = 段缺失/漂移。"""
    meta, rows = None, []
    inblock = False
    for ln in text.splitlines():
        if ln.startswith("@0618"):
            inblock = True
            continue
        if not inblock:
            continue
        if ln.startswith("@") and not ln.startswith("@0618"):
            break
        if not ln.strip() or ln.startswith("#"):
            m = JY_META_RE.match(ln)
            if m:
                meta = {"ordinal": int(m.group(1)), "division": int(m.group(2)),
                        "name": m.group(3), "rows": int(m.group(4))}
            continue
        m = JY_ROW_RE.match(ln)
        if m:
            rows.append((int(m.group(1)), m.group(2), float(m.group(3)),
                         int(m.group(4)), m.group(5), int(m.group(6)),
                         int(m.group(7)), int(m.group(8)), int(m.group(9)),
                         m.group(10)))
    return meta, rows

def cmp_jyotish(gtext, ctext):
    """@0618：元数据行 + 10 行 TSV 全列严格比对（oracle 模式，两侧同形态，
    离散值精确、lon 浮点 1e-6 容差——fixture 生成与 CI 比对可能跨平台）。"""
    gm, gr = parse_jyotish(gtext)
    cm, cr = parse_jyotish(ctext)
    problems = []
    if gm is None or cm is None:
        return False, ["@0618 meta line missing: golden=%s cli=%s"
                       % (gm is not None, cm is not None)], 0.0, 0
    if gm != cm:
        problems.append("jyotish meta: golden=%s cli=%s" % (gm, cm))
    if len(gr) != len(cr):
        problems.append("jyotish row count: golden=%d cli=%d" % (len(gr), len(cr)))
        return not problems, problems, 0.0, 0
    for i, (a, b) in enumerate(zip(gr, cr)):
        if a[0] != b[0] or a[1] != b[1]:
            problems.append("jyotish row %d slot/name: golden=(%s,%s) cli=(%s,%s)"
                            % (i, a[0], a[1], b[0], b[1]))
            continue
        if abs(a[2] - b[2]) > 1e-6:
            problems.append("jyotish row %d lon: golden=%.9f cli=%.9f"
                            % (i, a[2], b[2]))
        for col, ai, bi in (("rashi_idx", a[3], b[3]), ("rashi", a[4], b[4]),
                            ("deg_in_sign", a[5], b[5]), ("arcmin", a[6], b[6]),
                            ("ret", a[7], b[7]), ("nak_idx", a[8], b[8]),
                            ("nak_name", a[9], b[9])):
            if ai != bi:
                problems.append("jyotish row %d %s: golden=%s cli=%s"
                                % (i, col, ai, bi))
    return not problems, problems, 0.0, 0


# ---------------------------------------------------------------------------
# P2 -j / -j0 行星影响力（@0614）
# ---------------------------------------------------------------------------
# golden 人类表 4 段（English/US 默认，原版 -os 裸输出）：
#   A 行星行：`%11.11s: %6.1f (%2d) +%6.1f (%2d) +%6.1f (%2d) =%7.1f (%2d) /%6.1f%%`
#   A 合计行：`      Total: %6.1f      +%6.1f      +%6.1f      =%7.1f      / 100.0%`
#   B 星座/宫位行：`%11.11s: %6.1f (%2d) /%6.1f%%`（+ 可选元素/模式聚合片段）
#   B 合计行：`      Total:%7.1f      / 100.0%`
#   C 和谐表行：`%11.11s: %6.1f %6.1f %6.1f (%2d) %6.1f (%2d) %6.1f (%2d)`
#   C 合计行：`      Total:   %6.1f %6.1f %6.1f %6.1f %6.1f`
# AAS @0614 块（TSV）行型：P / PT / S / ST / H / HT / C / CT（见 core/influence.h）。
#
# ★★ 金样来源与精度（2026-09-24 决议，**本 mode 与其它 mode 不同，务必知悉**）：
#   影响力金样由 **去 UB 全精度构建** `astrolog32-golden-prec.exe` 生成
#   （源码 `E:/data/astrolog_golden/src_prec/`：仅把越界数组尺寸改回
#   `NUMBER_OBJECTS` + 数值格式串 `%6.1f`/`%7.1f`→`%.9f`，**算法零改动**），
#   星历档 = 默认 `.se1` 档（与其余 383 份金样同一口径；旧版曾强制 Moshier，
#   在 ny-2000-dst / arctic-2020 上差 0.0215 / 0.0337 ⇒ 是历史误报根因）。
#   原因：**原始 golden 的 Part A/C 存在真实越界 UB**（详见 core/influence.h 裁剪 e），
#   其打印值大面积被越界写"归零"覆写；且原型 `%6.1f` 的 halfway 舍入与 C 的
#   round-half-even 不一致（实测 `17.25` 被打印成 `17.3`）⇒ 1 位小数金样会持续
#   制造显示粒度伪差。
#   ⇒ 金样与 CLI 同为 **9 位小数**，浮点按 **INF_TOL = 1e-6 严格对拍**
#     （实测两侧一致到 ≤1e-9），rank 为整数、逐项严格。**无 UB 豁免、无启发式**。
# ★ 行尾 `%` 写成可选（`%?`）：原型 `_swprintf` 对**以 `%%` 结尾的格式串**（其后紧跟
#   NUL、无 `\n`，如 Sign/House 行）会丢掉末尾 `%`，而 Part A 行与各 Total 行
#   （`%%` 后跟 `\n`）则保留。以 exe 实际输出为准。
INF_TOL = 1e-6

INF_A_RE = re.compile(
    r'^\s*(\S.*?):\s*(-?\d+\.\d+)\s*\(\s*(-?\d+)\)\s*\+\s*(-?\d+\.\d+)\s*\(\s*(-?\d+)\)'
    r'\s*\+\s*(-?\d+\.\d+)\s*\(\s*(-?\d+)\)\s*=\s*(-?\d+\.\d+)\s*\(\s*(-?\d+)\)'
    r'\s*/\s*(-?\d+\.\d+)%?')
# 兼容星座名（\S+）与宫位序数（1st/2nd/3rd/4th..12th）两种行首
INF_CNT_RE = re.compile(
    r'^\s*(?:(\d+)(?:st|nd|rd|th)|(\S+)):\s*(-?\d+\.\d+)\s*\(\s*(-?\d+)\)'
    r'\s*/\s*(-?\d+\.\d+)%?')
INF_C_RE = re.compile(
    r'^\s*(\S.*?):\s*(-?\d+\.\d+)\s+(-?\d+\.\d+)\s+(-?\d+\.\d+)\s*\(\s*(-?\d+)\)'
    r'\s+(-?\d+\.\d+)\s*\(\s*(-?\d+)\)\s+(-?\d+\.\d+)\s*\(\s*(-?\d+)\)')
INF_NUM_RE = re.compile(r'-?\d+\.\d+')
_META_ALL = ("# golden:", "# mode:", "# cmd:", "# source:")


def _parse_influence_golden(text):
    """解析原版 -j / -j0 人类表（@-less）→ 与 @0614 块同构的 dict。

    ★ 段判定靠**表头**（不能用 Total 行或数值形状 —— A 段与 C 段行首都是
    `<名字>:`）：Planet+Position→A、Sign+Power Rank→S、House+Power Rank→H、
    Planet+Harm.→C。`-j0` 只有 A 段 ⇒ S/H/C 自然为空（与 sign_tables=0 一致）。"""
    res = {"A": [], "AT": None, "S": [], "ST": None, "H": [], "HT": None,
           "C": [], "CT": None}
    sec = None
    for ln in text.splitlines():
        if ln.startswith(_META_ALL):
            continue
        if re.match(r'^\s*Planet:\s+Position', ln):
            sec = 'A'; continue
        if re.match(r'^\s*Sign:\s+Power Rank', ln):
            sec = 'S'; continue
        if re.match(r'^\s*House:\s+Power Rank', ln):
            sec = 'H'; continue
        if re.match(r'^\s*Planet:\s+Harm\.', ln):
            sec = 'C'; continue
        if re.match(r'^\s*Total:', ln):
            nums = [float(x) for x in INF_NUM_RE.findall(ln)]
            if sec == 'A':
                res['AT'] = tuple(nums[:4])   # 行尾另有 "/ 100.0%" 的 100.0，舍去
            elif sec == 'S':
                res['ST'] = nums[0] if nums else None
            elif sec == 'H':
                res['HT'] = nums[0] if nums else None
            elif sec == 'C':
                res['CT'] = tuple(nums)
            continue
        if sec == 'A':
            m = INF_A_RE.match(ln)
            if m:
                g = m.groups()
                res['A'].append((g[0].strip(), float(g[1]), int(g[2]), float(g[3]),
                                 int(g[4]), float(g[5]), int(g[6]), float(g[7]),
                                 int(g[8]), float(g[9])))
        elif sec == 'S':
            m = INF_CNT_RE.match(ln)
            if m and m.group(2):
                res['S'].append((m.group(2), float(m.group(3)), int(m.group(4)),
                                 float(m.group(5))))
        elif sec == 'H':
            m = INF_CNT_RE.match(ln)
            if m and m.group(1):
                res['H'].append((int(m.group(1)), float(m.group(3)), int(m.group(4)),
                                 float(m.group(5))))
        elif sec == 'C':
            m = INF_C_RE.match(ln)
            if m:
                g = m.groups()
                res['C'].append((g[0].strip(), float(g[1]), float(g[2]), float(g[3]),
                                 int(g[4]), float(g[5]), int(g[6]), float(g[7]),
                                 int(g[8])))
    return res


def _parse_influence_block(text):
    """解析 AAS @0614 机读块 → 与 golden 同构的 dict。"""
    res = {"A": [], "AT": None, "S": [], "ST": None, "H": [], "HT": None,
           "C": [], "CT": None}
    inblock = False
    for ln in text.splitlines():
        if ln.startswith("@0614"):
            inblock = True; continue
        if not inblock or not ln.strip() or ln.startswith("#"):
            continue
        f = ln.split("\t")
        t = f[0]
        if t == 'P' and len(f) >= 12:
            res['A'].append((f[2].strip(), float(f[3]), int(f[4]), float(f[5]),
                             int(f[6]), float(f[7]), int(f[8]), float(f[9]),
                             int(f[10]), float(f[11])))
        elif t == 'PT' and len(f) >= 5:
            res['AT'] = (float(f[1]), float(f[2]), float(f[3]), float(f[4]))
        elif t == 'S' and len(f) >= 5:
            res['S'].append((None, float(f[2]), int(f[3]), float(f[4])))
        elif t == 'ST' and len(f) >= 2:
            res['ST'] = float(f[1])
        elif t == 'H' and len(f) >= 5:
            res['H'].append((int(f[1]), float(f[2]), int(f[3]), float(f[4])))
        elif t == 'HT' and len(f) >= 2:
            res['HT'] = float(f[1])
        elif t == 'C' and len(f) >= 11:
            res['C'].append((f[2].strip(), float(f[3]), float(f[4]), float(f[5]),
                             int(f[6]), float(f[7]), int(f[8]), float(f[9]),
                             int(f[10])))
        elif t == 'CT' and len(f) >= 6:
            res['CT'] = (float(f[1]), float(f[2]), float(f[3]), float(f[4]),
                         float(f[5]))
    return res


def parse_influence(text):
    """@0614 行星影响力：含 @0614 标记走机读块解析，否则按原版人类表解析。"""
    return _parse_influence_block(text) if "@0614" in text else _parse_influence_golden(text)


def _inf_rows(problems, tag, g, c, rank_idx, float_idx, name_idx=0):
    """逐行比对一族行：行数 → 名字（若双边都有）→ rank 严格 → 浮点 INF_TOL。"""
    if len(g) != len(c):
        problems.append("%s row count: golden=%d cli=%d" % (tag, len(g), len(c)))
        return
    for k, (a, b) in enumerate(zip(g, c)):
        if name_idx is not None:
            if a[name_idx] != b[name_idx]:
                problems.append("%s row %d name: golden=%r cli=%r"
                                % (tag, k, a[name_idx], b[name_idx]))
        for ix in rank_idx:
            if a[ix] != b[ix]:
                problems.append("%s row %d col%d rank: golden=%d cli=%d"
                                % (tag, k, ix, a[ix], b[ix]))
                break
        for ix in float_idx:
            if abs(a[ix] - b[ix]) > INF_TOL:
                problems.append("%s row %d col%d: golden=%.4f cli=%.4f"
                                % (tag, k, ix, a[ix], b[ix]))
                break


def _inf_tuple(problems, tag, g, c):
    if g is None or c is None:
        if g != c:
            problems.append("%s: golden=%r cli=%r" % (tag, g, c))
        return
    if len(g) != len(c):
        problems.append("%s arity: golden=%r cli=%r" % (tag, g, c))
        return
    for k, (x, y) in enumerate(zip(g, c)):
        if abs(x - y) > INF_TOL:
            problems.append("%s[%d]: golden=%.4f cli=%.4f" % (tag, k, x, y))


def _inf_c_rows(problems, gC, cC):
    """Part C（和谐/紧张/合相表）：**全量严格对拍**（浮点 + rank）。

    ★ 这里**不再有 UB 豁免**：金样已由去 UB 全精度构建生成（见文件头说明），
      两侧值一致到 ≤1e-9 ⇒ 可直接严格对拍，无需任何启发式恒等式。
      （历史包袱：曾用 `aspsum ≟ 2 × Part A power2` 猜测哪几行被越界污染；
        该恒等式经 8 场景全量实测**不成立**，已废弃。）"""
    if len(gC) != len(cC):
        problems.append("C row count: golden=%d cli=%d" % (len(gC), len(cC)))
        return
    for k, (a, b) in enumerate(zip(gC, cC)):
        if a[0] != b[0]:
            problems.append("C row %d name: golden=%r cli=%r" % (k, a[0], b[0]))
            continue
        for ix in (4, 6, 8):
            if a[ix] != b[ix]:
                problems.append("C row %d(%s) col%d rank: golden=%d cli=%d"
                                % (k, a[0], ix, a[ix], b[ix]))
                break
        for lbl, ix in (("harm", 1), ("tens", 2), ("sum", 3),
                        ("conj", 5), ("aspsum", 7)):
            if abs(a[ix] - b[ix]) > INF_TOL:
                problems.append("C row %d(%s) %s: golden=%.9f cli=%.9f"
                                % (k, a[0], lbl, a[ix], b[ix]))
                break


def cmp_influence(gtext, ctext):
    """@0614 行星影响力：A(行星)/B(星座·宫位)/C(和谐-紧张) 三段 + 各自合计。

    ★ 金样 = **去 UB 全精度构建**的输出（`%.9f`，默认 `.se1` 档）⇒ 四段**全部严格
      对拍**：浮点按 INF_TOL = 1e-6（实测两侧 ≤1e-9），rank 为整数逐项严格。
      `-j0`（sign_tables=0）时 B/C 段皆空，故 S/H/C 的**存在性**本身也被校验
      （金样有而 CLI 无 ⇒ row count 不符即失败）。"""
    g = parse_influence(gtext)
    c = parse_influence(ctext)
    problems = []
    _inf_rows(problems, "A", g['A'], c['A'], (2, 4, 6, 8), (1, 3, 5, 7, 9))
    _inf_tuple(problems, "AT", g['AT'], c['AT'])
    _inf_rows(problems, "S", g['S'], c['S'], (2,), (1, 3), name_idx=None)
    _inf_tuple(problems, "ST", (g['ST'],) if g['ST'] is not None else None,
               (c['ST'],) if c['ST'] is not None else None)
    _inf_rows(problems, "H", g['H'], c['H'], (2,), (1, 3), name_idx=None)
    _inf_tuple(problems, "HT", (g['HT'],) if g['HT'] is not None else None,
               (c['HT'],) if c['HT'] is not None else None)
    # CT 已是 5 元组（harm/tens/sum/conj/aspsum），直接传；**勿**再包一层
    # （ST/HT 是标量才需要 `(x,)` 包装）。
    _inf_tuple(problems, "CT", g['CT'], c['CT'])
    _inf_c_rows(problems, g['C'], c['C'])
    # 自身一致性护栏（不依赖金样）：C 行的三族 rank 必各为 1..N 的排列
    ranks = [x[4] for x in c['C']] + [x[6] for x in c['C']] + [x[8] for x in c['C']]
    for tag, seq in (("rk1", ranks[:len(c['C'])]),
                     ("rk2", ranks[len(c['C']):2 * len(c['C'])]),
                     ("rk", ranks[2 * len(c['C']):])):
        want = sorted(seq)
        if want != list(range(1, len(seq) + 1)):
            problems.append("C %s not a permutation: %r" % (tag, seq))
    return not problems, problems, 0.0, 0


# ---------------------------------------------------------------------------
# P2 -L 星体关系图表 Astro-Graph（@0615）
# ---------------------------------------------------------------------------
# 行格式：前缀恰 8 字符（"Object :" / "-------:" / "Midheav:" / "Nadir  :" /
# "Zenith :" / "Asc@80n:" / "Dsc@ 0s:"），其后 1 空格 + 每列 5 字符：
#   数据列 = "%3.0f%c "（整数度 + 方向符 + 尾空格；实测 >99° 仍 3 字符）
#   占位列 = " --- "（|tan(dec)·tan(lat)| > 1，该纬度无升/降交点）
# 三线位与纬度行的 payload 用同一 token 词法：\d+[ewns] | ---
AG_NUMCOL_RE = re.compile(r'---|\d+[ewns]')
# 纬度行：Asc@80n / Dsc@ 0s（纬度 %2d 补空格，0 归 'n'）
AG_LAT_RE = re.compile(r'^(Asc|Dsc)@\s*(-?\d+)([ns]):')


def parse_astrograph(text):
    """@0615 Astro-Graph → dict(header, mc, ic, zen, lats)。

    兼容 golden 裸表（原版 `-L -os`，无 @0615）与 AAS @0615 块：两者形态一致，
    golden 无 `#` 元数据行也照样跳过；三线位后的 1 个空行（原版 "\\nMidheav: "
    前的换行所致）一并跳过。

    ★ 表头第 27 列（对象 117，短名 "10"）受原版 `%c%c%c` NUL 截断影响只写 4 字符
      ⇒ **不能用定宽切片**，改为按空白切词（`header` 恒 27 个 token）。"""
    body = _skip_to(text, lambda ln: ln.startswith("@0615")
                    or ln.startswith("Object :"))
    d = {"header": [], "mc": [], "ic": [], "zen": [], "lats": [], "crosses": []}
    for ln in body.splitlines():
        if ln.startswith(_META_ALL) or ln.startswith("@0615") or ln.startswith("#"):
            continue
        if not ln.strip():
            continue
        if " crosses " in ln:                       # -L0 纬度交叉行（原版 sCrosses=" crosses "）
            d["crosses"].append(ln.rstrip())
            continue
        if ln.startswith("Object :"):
            d["header"] = ln[8:].lstrip(" :").split()
            continue
        if ln.startswith("-------:"):
            continue
        if ln.startswith("Midheav:"):
            d["mc"] = AG_NUMCOL_RE.findall(ln[8:]); continue
        if ln.startswith("Nadir  :"):
            d["ic"] = AG_NUMCOL_RE.findall(ln[8:]); continue
        if ln.startswith("Zenith :"):
            d["zen"] = AG_NUMCOL_RE.findall(ln[8:]); continue
        m = AG_LAT_RE.match(ln)
        if m:
            d["lats"].append((m.group(1) == "Asc", int(m.group(2)), m.group(3),
                              AG_NUMCOL_RE.findall(ln[m.end():])))
    return d


def _ag_cols(problems, tag, gcols, ccols, worst):
    """逐列比 (整数度, 方向符)。返回新的 max_err。

    容差依据（按**打印精度**定，非凭感觉）：
      · 整数度：`%3.0f` 舍入到整度 ⇒ 跨 libm 末位差异可让 .5 边界翻转 ⇒ 容差 1。
      · 方向符：由符号决定，**近 0 度时符号不稳定**（±0）⇒ 两侧整数度都 < 1 时豁免。
      · `---`（无交点）与数值**互斥严格**：`|tan·tan|>1` 是硬判定，除刀锋带外稳定；
        跨平台若在刀锋带（|tan·tan|≈1）出现翻转，按 horizon 的 knife-edge 先例补豁免。"""
    if len(gcols) != len(ccols):
        problems.append("%s col count: golden=%d cli=%d" %
                        (tag, len(gcols), len(ccols)))
        return worst
    for i, (a, b) in enumerate(zip(gcols, ccols)):
        if a == b:
            continue
        if a == "---" or b == "---":
            problems.append("%s col %d: golden=%s cli=%s (--- 与数值不可互容)"
                            % (tag, i, a, b))
            continue
        ga, gd = int(a[:-1]), a[-1]
        ca, cd = int(b[:-1]), b[-1]
        worst = max(worst, abs(ga - ca))
        if abs(ga - ca) > 1:
            problems.append("%s col %d deg: golden=%d%s cli=%d%s"
                            % (tag, i, ga, gd, ca, cd))
        elif gd != cd and min(ga, ca) >= 1:
            problems.append("%s col %d dir: golden=%d%s cli=%d%s"
                            % (tag, i, ga, gd, ca, cd))
    return worst


def cmp_astrograph(gtext, ctext):
    """@0615 Astro-Graph：表头 27 列 token 严格、三线位/纬度结构严格、逐列度数容差 1。"""
    g = parse_astrograph(gtext)
    c = parse_astrograph(ctext)
    problems = []
    if g["header"] != c["header"]:
        problems.append("header: golden=%r cli=%r" % (g["header"], c["header"]))
    elif len(g["header"]) != 27:
        problems.append("header width: golden=%d (期望 27)" % len(g["header"]))
    max_err = 0.0
    max_err = _ag_cols(problems, "MC", g["mc"], c["mc"], max_err)
    max_err = _ag_cols(problems, "IC", g["ic"], c["ic"], max_err)
    max_err = _ag_cols(problems, "Zenith", g["zen"], c["zen"], max_err)
    if len(g["lats"]) != len(c["lats"]):
        problems.append("lat row count: golden=%d cli=%d" %
                        (len(g["lats"]), len(c["lats"])))
    else:
        for i, (a, b) in enumerate(zip(g["lats"], c["lats"])):
            if (a[0], a[1], a[2]) != (b[0], b[1], b[2]):
                problems.append("lat row %d tag: golden=%s@%d%s cli=%s@%d%s" %
                                (i, "Asc" if a[0] else "Dsc", a[1], a[2],
                                 "Asc" if b[0] else "Dsc", b[1], b[2]))
                continue
            tag = "%s@%d%s" % ("Asc" if a[0] else "Dsc", a[1], a[2])
            max_err = _ag_cols(problems, tag, a[3], b[3], max_err)
    return not problems, problems, max_err, 0


# P2 -L0 纬度交叉表（真金样：原版 -L0 可达 ⇒ 原版 -os 裸表 vs 本仓 @0615 追加段）。
# 主表复用 cmp_astrograph；交叉段按**多重集**比对 + 降序自检。
# ★★ 近边界豁免（与主表「整数度 ±1」同源的纪律，非放水）：某条交叉是否存在，取决于
#    亚度级 `|z−x|`（或 `|x−w|+|y−z|`）的符号（原版用 `RSgn(z−x)!=RSgn(z−y)` 判）；
#    主表在 ±1 度内一致，而 libm 末位差异经 tan(纬度)（可达 ~5.7）放大后，足以翻转
#    极少数「刀锋」交叉 ⇒ 仅容忍落在**纬度网格边缘**（`|lat−grid| < 0.75`，即插值点
#    贴近区间端点 ⟺ |z−x|≈0）的至多 AG_CROSS_TOL 条增删，其余必须逐字一致。
AG_CROSS_TOL = 2
AG_EDGE_EPS = 0.75


def _ag_cross_lat(ln):
    """交叉行的纬度（十进制度，南负）；解析失败返回 None。"""
    m = re.search(r",\s*(\d+)°(\d+)'([NS])\s*$", ln)
    if not m:
        return None
    v = int(m.group(1)) + int(m.group(2)) / 60.0
    return -v if m.group(3) == "S" else v


def cmp_astrograph_cross(gtext, ctext):
    ok, problems, max_err, _ = cmp_astrograph(gtext, ctext)
    g = parse_astrograph(gtext)
    c = parse_astrograph(ctext)
    gc, cc = g["crosses"], c["crosses"]
    # 自检：交叉必按纬度**降序**（原版插入排序不变式）。
    clats = [_ag_cross_lat(x) for x in cc]
    clats = [x for x in clats if x is not None]
    if any(clats[i] < clats[i + 1] - 1e-9 for i in range(len(clats) - 1)):
        problems.append("cross not sorted by lat desc (cli)")
    if gc != cc:
        from collections import Counter
        extra = Counter(cc) - Counter(gc)
        missing = Counter(gc) - Counter(cc)
        n_extra, n_missing = sum(extra.values()), sum(missing.values())
        grid = [r[1] for r in c["lats"] if r[0]] or [r[1] for r in g["lats"] if r[0]]

        def near_edge(ln):
            v = _ag_cross_lat(ln)
            return v is not None and any(abs(v - q) < AG_EDGE_EPS for q in grid)

        total = n_extra + n_missing
        offenders = [l for l in list(extra) + list(missing) if not near_edge(l)]
        if total > AG_CROSS_TOL or offenders:
            problems.append("cross multiset: +%d/-%d (golden=%d cli=%d) 非近边界差异"
                            % (n_extra, n_missing, len(gc), len(cc)))
            for l in (offenders or list(extra) + list(missing))[:4]:
                problems.append("  differ: %r" % l)
    return ok, problems, max_err, 0
# 两边均按 obj 升序、time 升序排列 ⇒ 用「首现顺序 objRank + type」做位置化比对，
# 不依赖名称字符串本身（规避长星名 / 8 字符截断 / 引擎与原版拼写差异）。
IND_TYPE = {"rise": 1, "culmup": 2, "set": 3, "culmlo": 4}
IND_GOLDEN_EV = {"rises": 1, "culm.(up)": 2, "sets": 3, "culm.(lo)": 4}
IND_BRACKET_RETRO = {"(": 1, "[": -1, "<": 0}
SIGNS = ["Ari", "Tau", "Gem", "Can", "Leo", "Vir",
         "Lib", "Sco", "Sag", "Cap", "Aqu", "Pis"]
IND_TIME_TOL = 2.0      # 分钟
IND_AZIALT_TOL = 1.0    # 度


def _ind_dms_to_deg(tok):
    """DMS/紧凑串 → 十进制度：30°33' / 300°33' / -12°34'12" / 3033'(无°紧凑)。"""
    s = tok.strip()
    if not s:
        return None
    sign = -1.0 if s[0] == "-" else 1.0
    if s[0] in "+-":
        s = s[1:]
    if "°" in s:
        nums = re.findall(r"\d+", s)
        if not nums:
            return None
        deg = float(nums[0])
        min_ = float(nums[1]) if len(nums) > 1 else 0.0
        sec = float(nums[2]) if len(nums) > 2 else 0.0
        return sign * (deg + min_ / 60.0 + sec / 3600.0)
    m = re.search(r"(\d+)\s*'", s)
    if m:
        val = float(m.group(1))
        deg = val // 100.0
        min_ = val - deg * 100.0
        return sign * (deg + min_ / 60.0)
    nums = re.findall(r"\d+", s)
    return sign * float(nums[0]) if nums else None


def _ind_time_to_min(tok):
    """'12:18:32AM' → 自午夜分钟数。"""
    m = re.match(r"(\d{1,2}):(\d{2}):(\d{2})\s*([AP]M)", tok.strip())
    if not m:
        return None
    h = int(m.group(1)); mm = int(m.group(2)); ss = int(m.group(3)); ap = m.group(4)
    if h == 12:
        h = 0
    if ap == "PM":
        h += 12
    return h * 60.0 + mm + ss / 60.0


_IND_GOLDEN_RE = re.compile(
    r"\)\s+(.+?)\s+(\d{1,2}:\d{2}:\d{2}[AP]M)"
    r"\s+(.{8})\s+([\(\[<])([A-Za-z]{3})([\)\]>])"
    # azialt：原版 %+3d 右对齐 ⇒ 个位数正值/负值会出现「符号 + 空格」，
    # 如 "+ 6°04'" / "- 2°28'"（culm 高度）。(\S+) 会只吃到符号而漏事件，
    # 故用 [+-]?\s*\d+°\d+' 容忍符号后空格。
    r"\s+(rises|culm\.\(up\)|sets|culm\.\(lo\))\s+at\s+([+-]?\s*\d+°\d+')"
    r"(?:\s+\(.*\))?")


def _ind_events(lines, is_cli):
    evs = []
    rank_of = {}
    rank = 0
    for ln in lines:
        if ln.startswith("#") or not ln.strip():
            continue
        if is_cli:
            f = ln.split()
            if len(f) < 6:
                continue
            # 末尾 4 字段固定：time sign retro azialt；其前 1 字段为 type；其余合并为 obj8
            try:
                az = float(f[-1]); retro = int(f[-2]); sign = int(f[-3])
                t = float(f[-4]); tname = f[-5]
            except ValueError:
                continue
            if tname not in IND_TYPE:
                continue
            ti = IND_TYPE[tname]
            obj8 = " ".join(f[:-5])
        else:
            m = _IND_GOLDEN_RE.search(ln)
            if not m:
                continue
            # 正则组（修订后）：(1)日期 (2)时间 (3)OBJ8 (4)括号 (5)SIG3 (6)闭括号 (7)事件 (8)azialt
            t = _ind_time_to_min(m.group(2))
            if t is None:
                continue
            obj8 = m.group(3).strip()
            ti = IND_GOLDEN_EV[m.group(7)]
            sign3 = m.group(5)
            sign = SIGNS.index(sign3) + 1 if sign3 in SIGNS else 0
            retro = IND_BRACKET_RETRO.get(m.group(4), 0)
            az = _ind_dms_to_deg(m.group(8))
            if az is None:
                continue
        if obj8 not in rank_of:
            rank_of[obj8] = rank
            rank += 1
        evs.append((rank_of[obj8], ti, t, sign, retro, az))
    return evs


def parse_indayhorizon(text):
    """@0616 块 ↔ 原版 -Zd 人类表 → 按 (objRank, type) 索引的事件列表。"""
    if "@0616" in text:
        lines = []
        started = False
        for ln in text.splitlines():
            if ln.startswith("@0616"):
                started = True
                continue
            if started and ln.startswith("@0"):
                break
            if started:
                lines.append(ln)
        return _ind_events(lines, True)
    return _ind_events(text.splitlines(), False)


def cmp_indayhorizon(gtext, ctext):
    """@0616 日内地平升落：按 (objRank, type) 比对 time(±2min)/sign/retro/azialt(±1°)。"""
    g = parse_indayhorizon(gtext)
    c = parse_indayhorizon(ctext)
    problems = []
    gk = {}; ck = {}
    for (r, ti, t, sign, retro, az) in g:
        gk[(r, ti)] = (t, sign, retro, az)
    for (r, ti, t, sign, retro, az) in c:
        ck[(r, ti)] = (t, sign, retro, az)
    gkeys = set(gk); ckeys = set(ck)
    if gkeys != ckeys:
        only_g = sorted(gkeys - ckeys)
        only_c = sorted(ckeys - gkeys)
        if only_g:
            problems.append("events only in golden: %r" % only_g[:20])
        if only_c:
            problems.append("events only in cli: %r" % only_c[:20])
    max_err = 0.0
    for k in sorted(gkeys & ckeys):
        gt, gs, gr, ga = gk[k]
        ct, cs, cr, ca = ck[k]
        if abs(gt - ct) > IND_TIME_TOL:
            problems.append("rank%d type%d time: golden=%.3f cli=%.3f (Δ=%.3f min)"
                            % (k[0], k[1], gt, ct, gt - ct))
        if gs != cs:
            problems.append("rank%d type%d sign: golden=%d cli=%d" % (k[0], k[1], gs, cs))
        if gr != cr:
            problems.append("rank%d type%d retro: golden=%d cli=%d" % (k[0], k[1], gr, cr))
        d = abs(ga - ca)
        max_err = max(max_err, d)
        if d > IND_AZIALT_TOL:
            problems.append("rank%d type%d azialt: golden=%.4f cli=%.4f (Δ=%.4f°)"
                            % (k[0], k[1], ga, ca, ga - ca))
    return (len(problems) == 0), problems, max_err, 0


def parse_primdir(text):
    """@0617 块（或原版 -pd 裸表）→ 表体行列表（3 行表头 + N 数据行）。

    AAS CLI 输出为「@0203 主盘 + @0617 块」；golden fixture 存原版 -pd 过滤派生的
    裸表（无标记）。有 @0617 时取其块内行、遇下一 @0 块即止；否则取全部非元数据行。
    """
    # ★ CLI 走 stdout 时 Windows 文本模式会把表体的 "\r\n" 翻成 "\r\r\n"（历史
    #   双 \r artifact），splitlines() 会因此多出空行 —— 先剥掉全部 \r 再切行。
    #   金样 fixture 为裸 \n，剥 \r 无副作用；行内不含 \r，内容不受影响。
    text = text.replace("\r", "")
    lines, started = [], False
    for ln in text.split("\n"):
        if ln.startswith("@0617"):
            started = True
            continue
        if started and ln.startswith("@0"):
            break
        if started and ln != "":
            lines.append(ln)
    if lines:
        return lines
    return [ln for ln in text.split("\n") if ln.strip() and not ln.startswith("#")]


def _primdir_sort_key(ln):
    """主限方向按 (arc 升序, 日期, 整行) 稳定排序，归一化同 arc 的 tie 顺序。

    golden exe 与 AAS 对 arc 完全相同（方向本身正确、arc 与日期一致）的两条方向，
    仅插入/排序二级键不同导致顺序互换。按 (arc, 日期, 整行) 排序后两侧 tie 归位，
    既保留金样作为真值（arc/方向/日期的任何真实差异仍会被捕获），又避免 cosmetic
    顺序差异误判 FAIL。"""
    m = re.search(r"([\d.]+)\s+(\d{4}\.\d{2}\.\d{2})", ln)
    if m:
        return (float(m.group(1)), m.group(2), ln)
    return (1e9, "", ln)


def cmp_primdir(gtext, ctext):
    """@0617 主限方向 PD-1a/PD-1b/PD-1c：3 行表头 + 数据行比对（arc %3.3f、日期、列宽）。

    PD-1a 口径：zodiacal 主限方向至角度 significator(MC/Asc/Dsc/IC) + terms；
    PD-1b：互行星合相；PD-1c：互行星相位方向（prom 带非合相相位名）。Moon 含
    Secondary Motion 修正（pdsecmotion 默认 TRUE）。本仓输出与 golden -pd 过滤子集
    逐字节一致，故用严格字符串比对（不做数值容差）；同 arc 的 tie 顺序经稳定排序归一化。
    """
    g = parse_primdir(gtext)
    c = parse_primdir(ctext)
    problems = []
    if len(g) != len(c):
        problems.append("primdir 行数不符：golden=%d cli=%d" % (len(g), len(c)))
    gs = sorted(g, key=_primdir_sort_key)
    cs = sorted(c, key=_primdir_sort_key)
    for i, (gl, cl) in enumerate(zip(gs, cs)):
        if gl != cl:
            problems.append("primdir 第 %d 行不符：\n  golden: %r\n  cli:    %r"
                            % (i, gl, cl))
    return (len(problems) == 0), problems, 0.0, 0


# progto 输出即次限盘 @0203，复用 natal 解析器（mode 标签保留 progto 以示区别）
CMP = {"natal": cmp_natal, "prog": cmp_natal, "progto": cmp_natal,
       "navamsa": cmp_natal,          # -9 分盘：输出仍是 @0203 同构表
       # -R 对象可见性族：@0203 同构表，数值严格无例外（见 RESTRICT_GAP）
       "restrict": cmp_restrict,
       "aspects": cmp_aspects, "phours": cmp_phours, "profto": cmp_profto,
       "firdaria": cmp_firdaria, "firdaria-bonatti": cmp_firdaria,
       "biorhythm": cmp_biorhythm,
       "decennial": cmp_decennial, "decennial-zodiacal": cmp_decennial,
       "zodrel": cmp_zodrel, "zodrel-egyptian": cmp_zodrel,
       "zodrel-27cap": cmp_zodrel,
       "reception": cmp_reception, "reception-aspected": cmp_reception,
       "houselord": cmp_houselord,
       "calendar-year": cmp_calendar_year, "ephemeris": cmp_ephemeris,
       # A8/A9/A10 动态盘与关系盘：@0203 盘复用 cmp_natal（同 progto 口径）
       "transit": cmp_natal, "solararc": cmp_natal,
       "solarto": cmp_natal, "lunarto": cmp_natal,
       "composite": cmp_natal, "midpoint": cmp_natal,
       # A11 泛音盘：@0203 同构，容差按 N 缩放（见 check_golden 特判）
       "harmonic": cmp_natal,
       # A15 食表 / antiscia 映点 / A10-3 关系网格：专用表比对
       "eclipse": cmp_eclipse, "eclipse-lunar": cmp_eclipse,
       "antiscia": cmp_antiscia, "synastry": cmp_synastry,
       # P2 -S 3D 轨道表（真金样：原版 -S 可达，取原版 -os 裸输出）
       "orbit": cmp_orbit,
       # P2 -Z 地平方位/高度表 + -Z0 主垂圈变体（真金样：原版 -Z/-Z0 可达）
       "horizon": cmp_horizon, "horizon-prime": cmp_horizon,
       # P2 -l Gauquelin 36-sector（真金样：原版 -l/-l0 可达，取原版 -os 人类表）
       "sector": cmp_sector, "sector-approx": cmp_sector,
       # P2 -m 中点列表（真金样：原版 -m 可达，取原版 -os 人类表 vs 本仓 @0613 块）
       "midpoint-list": cmp_midpoint,
       # P2 -j/-j0 行星影响力（真金样：原版 -j/-j0 可达，取原版 -os 人类表 vs @0614）
       "influence": cmp_influence, "influence-planets": cmp_influence,
       # P2 -L 星体关系图表 Astro-Graph（真金样：原版 -L/-L<n> 可达，取原版 -os 裸表）
       "astrograph": cmp_astrograph,
       "astrograph-cross": cmp_astrograph_cross,
       # P2 -Zd 日内地平升落搜索（真金样：原版 -Zd 可达，取原版 -os 人类表 vs @0616 块）
       "inday-horizon": cmp_indayhorizon,
       # P2 第八片 印度占星 Jyotish（oracle 自产基线，@0618 块全列严格比对）
       "jyotish": cmp_jyotish,
       "jyotish-ord5": cmp_jyotish, "jyotish-ord16": cmp_jyotish,
       "jyotish-ord17": cmp_jyotish,
       # P4-A13 主限方向 PD-1a（派生金样：原版 -pd 全表过滤为角度方向子集 vs @0617 块）
       "primdir": cmp_primdir,
       # --json 纯 JSON 流通道：json / json-<块> 均走通用结构比对
       "json": cmp_json}

# fixture 元数据标记（位于模式段之前），解析时跳过
_META_MARKERS = ("# golden:", "# mode:", "# cmd:")


# ---------------------------------------------------------------------------
# Driver
# ---------------------------------------------------------------------------
def run_cli(exe, cmd_args, text=True):
    # 默认补 --text 强制文本通道；JSON fixture 传 text=False（cmd 已含 --json）
    proc = subprocess.run([exe] + cmd_args + (["--text"] if text else []),
                          capture_output=True, timeout=120)
    if proc.returncode != 0:
        raise RuntimeError("CLI exited %d: %s" %
                           (proc.returncode, proc.stderr.decode("utf-8", "replace")))
    return proc.stdout.decode("utf-8-sig", "replace")


def check_golden(exe, golden_path, verbose):
    with open(golden_path, encoding="utf-8-sig") as f:
        gtext = f.read()
    declared = None
    cmd_args = None
    for raw in gtext.splitlines():
        if raw.startswith("# mode:"):
            declared = raw.split("# mode:", 1)[1].strip()
        elif raw.startswith("# cmd:"):
            cmd_args = raw.split("# cmd:", 1)[1].strip().split()
    if not cmd_args:
        raise ValueError("no '# cmd:' line in " + golden_path)
    if declared and declared not in CMP and not declared.startswith("json") \
            and not declared.startswith("harmonic"):
        raise ValueError("unknown # mode: %r in %s" % (declared, golden_path))
    mode = detect_mode(gtext, declared)
    ctext = run_cli(exe, cmd_args, text=not mode.startswith("json"))
    if mode.startswith("harmonic"):
        # A11 泛音盘 lon' = Mod(lon×N)：本引擎基础盘 lon 与金样有 ~5e-8 残差
        # （宫头系实现差异），×N 后线性放大 → 容差须按 N 缩放（LON_TOL×N），
        # 否则 N≥2 起宫头项 1e-7 级残差会被误判为 FAIL。N 从命令行取。
        hn = 1.0
        if "--harmonic" in cmd_args:
            i = cmd_args.index("--harmonic")
            if i + 1 < len(cmd_args):
                try:
                    hn = max(1.0, abs(float(cmd_args[i + 1])))
                except ValueError:
                    hn = 1.0
        cmp_fn = (lambda g, c, _n=hn: cmp_natal(
            g, c, lon_tol=LON_TOL * _n, lat_tol=LAT_TOL * _n))
    else:
        cmp_fn = CMP.get(mode, cmp_json)
    ok, problems, max_err, n_skip = cmp_fn(gtext, ctext)
    if verbose and mode in ("natal", "prog", "navamsa"):
        print("  objects=%d  max_lon_err=%.3e  skip_dist=%d%s" %
              (len(parse_objects(gtext)[1]), max_err, n_skip,
               "  <-- Fortune/cusp distance skipped (engine gap, P1)"
               if n_skip else ""))
    return ok, problems, max_err, n_skip, mode


EPHE_HINT = """星历数据文件(.se1)不可达 —— Swiss Ephemeris 会**静默**回退内置
Moshier 解析理论，而 383 份金样是 DE431 文件制档（2026-09-15 全量重生成），
两者必然对不上（pipeline #98 即此坑：248/383 失败，根因淹没在 diff 里）。

已查找位置：
  %s

处置：
  1. 构建时确保 CMake 的 ephe_data 目标已执行 —— 数据应落在
     <exe 目录>/ephe/（本仓 data/ephe/*.se1，构建时自动拷贝）；
  2. 或设置 SE_EPHE_PATH 指向含 .se1 的目录（优先级最高）；
  3. 确需在 Moshier 档下自检时设 ALLOW_MOSEPH=1（仅告警，不阻断）。"""


def probe_ephe_mode(exe):
    """向 CLI 询问当前星历档位（`--ephe-info`）。

    返回 (mode, path)；CLI 为旧构建（不认识该开关）时返回 None。
    ★ 不采用"猜目录"式探测：猜测路径表一旦与引擎的搜索链不同步，就会出现
    假阴性（数据确实在别处、但运行时根本用不到），比没有哨兵更危险。
    """
    try:
        p = subprocess.run([exe, "--ephe-info"], stdout=subprocess.PIPE,
                           stderr=subprocess.PIPE, timeout=60)
    except Exception:      # noqa: BLE001 — 旧 CLI / 超时 / 权限问题
        return None
    if p.returncode != 0:
        return None
    txt = p.stdout.decode("utf-8", "replace")
    mode = path = None
    for line in txt.splitlines():
        if line.startswith("ephe_mode="):
            mode = line.split("=", 1)[1].strip()
        elif line.startswith("ephe_search_path="):
            path = line.split("=", 1)[1].strip()
    if mode is None:
        return None
    return mode, path


def check_ephe_data(exe):
    """★ 星历档位前置哨兵（2026-09-15，pipeline #98 教训）。

    数据缺失不会让 CLI 报错，只会让精度掉 ~500 倍 —— 对拍结果因此变成
    数百行难以归因的 diff。这里在做任何对拍之前先让引擎自报档位。
    """
    probed = probe_ephe_mode(exe)
    if probed is not None:
        mode, path = probed
        if mode == "DE431_FILE":
            print("ephemeris: DE431 file-based  (search path: %s)\n" % path)
            return True
        msg = EPHE_HINT % (
            "CLI 自报档位 = %s（数据文件未生效，已回退 Moshier）\n  "
            "引擎搜索链: %s" % (mode, path))
        if os.environ.get("ALLOW_MOSEPH") == "1":
            print("WARNING: " + msg + "\n")
            return True
        print("FAIL: " + msg + "\n")
        return False

    # 旧构建没有 --ephe-info：退化为路径探测，且严格对齐 SetEphemerisPath()
    # 的搜索链（CWD → exe 目录/ephe → exe 目录 → ../ephemeris），不扩大范围。
    exe_dir = os.path.dirname(os.path.abspath(exe))
    cands = [os.getcwd(), os.path.join(os.getcwd(), "ephe"),
             os.path.join(exe_dir, "ephe"), exe_dir]
    env_path = os.environ.get("SE_EPHE_PATH")
    if env_path:
        cands.insert(0, env_path)
    for d in cands:
        try:
            if os.path.isdir(d) and glob.glob(os.path.join(d, "*.se1")):
                print("ephemeris: found .se1 in %s (legacy probe)\n" % d)
                return True
        except OSError:
            pass
    msg = (EPHE_HINT % ("\n  ".join(cands)) +
           "\n\n注：本 CLI 不支持 --ephe-info，已退化为路径探测；重建后可得精确判定。")
    if os.environ.get("ALLOW_MOSEPH") == "1":
        print("WARNING: " + msg + "\n")
        return True
    print("FAIL: " + msg + "\n")
    return False


# ---------------------------------------------------------------------------
# 城市 Atlas / 历史时区 结构化断言
# ---------------------------------------------------------------------------
# 383 份金样只覆盖 natal 盘 stdout，不含 --city/--geozone/时区换算。而这些通道
# 各自真实翻过车：① 北京坐标被 zone1970.tab 的 403 个稀疏代表点挑成更近的
# 平壤 Asia/Pyongyang（UTC+9），2000 年的盘整体差 1 小时；② 旧版 date 库把
# IANA 2024+ 的缩进 `#STDOFF` 提示行打到 stderr，污染对拍输出。故独立守护：
# 数据是否部署、最近邻是否走城市表、历史 DST/跃迁是否正确、stderr 是否干净。
def _field(text, key):
    """取 `key:   value` 形式的首个字段值。"""
    for line in text.splitlines():
        s = line.strip()
        if s.startswith(key + ":"):
            return s.split(":", 1)[1].strip()
    return None


def _qb_zon_dst(text):
    """取 `=> -qb arg:  zon=X  dst=Y`，归一化空白后返回 'zon=X dst=Y'。"""
    for line in text.splitlines():
        if "=> -qb arg:" in line:
            return " ".join(line.split("=> -qb arg:", 1)[1].split())
    return None


def _run_raw(exe, args):
    proc = subprocess.run([exe] + args, capture_output=True, timeout=120)
    return (proc.returncode,
            proc.stdout.decode("utf-8-sig", "replace"),
            proc.stderr.decode("utf-8-sig", "replace"))


# (描述, argv, 字段断言[(键, 期望)], 子串断言[子串])
#   键 'qb' 表示比较 `=> -qb arg:` 归一化串，其余按键取 `key:` 字段。
#   期望值是**引擎口径**：zon 为西正（东八区 = -8），dst 为增量。
TZ_ATLAS_CASES = [
    ("tz 名称 · 历史 DST (NY 1965 夏令时 EDT=UTC-4)",
     ["--geozone", "America/New_York", "1965", "6", "1", "12", "0"],
     [("qb", "zon=5 dst=1")], ["America/New_York"]),
    ("tz 名称 · 标准时 (BJ 1958)",
     ["--geozone", "Asia/Shanghai", "1958", "6", "1", "12", "0"],
     [("qb", "zon=-8 dst=0")], ["Asia/Shanghai"]),
    ("Atlas 最近邻 · 北京坐标必须走城市表(非 zone1970.tab 代表点)",
     ["--geozone", "39.9", "116.4", "2000", "1", "1", "12", "0"],
     [("zone", "Asia/Shanghai"), ("qb", "zon=-8 dst=0")], []),
    ("Atlas 城市 → IANA zone + 区域名",
     ["--city", "New York City"],
     [("zone", "America/New_York")], ["USA, New York"]),
    ("Atlas 城市 · UTF-8 中文参数",
     ["--city", "北京"],
     [("zone", "Asia/Shanghai")], ["中国"]),
    ("tz 跃迁当日 (苏丹 +2→+3 @2000-01-15 12:00)",
     ["--geozone", "Africa/Khartoum", "2000", "1", "15", "12", "0"],
     [("qb", "zon=-3 dst=0")], []),
    ("tz 跃迁前一日 (仍 +2)",
     ["--geozone", "Africa/Khartoum", "2000", "1", "14", "12", "0"],
     [("qb", "zon=-2 dst=0")], []),
]


def check_tz_atlas(exe, verbose=True):
    """返回问题列表（空 = 全过）。每例独立，单例失败不阻断后续。"""
    problems = []
    for name, args, fields, contains in TZ_ATLAS_CASES:
        case_problems = []
        try:
            rc, out, err = _run_raw(exe, args)
        except Exception as e:                      # noqa: BLE001
            case_problems.append("exception: %r" % e)
        else:
            if rc != 0:
                case_problems.append("CLI exited %d" % rc)
            # ★ 硬约束①：stderr 不得有 #STDOFF 噪声（date 库 vendor 补丁丢失即复发）
            if "STDOFF" in err:
                case_problems.append(
                    "stderr 出现 #STDOFF 噪声（date 库补丁丢失？）")
            # ★ 硬约束②：tzdata 必须已部署（否则静默回退 LMT）
            if "NOT DEPLOYED" in out or "NOT DEPLOYED" in err:
                case_problems.append("tzdata 未部署，已回退 LMT（tz_data 目标失效）")
            for key, want in fields:
                got = _qb_zon_dst(out) if key == "qb" else _field(out, key)
                if got != want:
                    case_problems.append("%s = %r（期望 %r）" % (key, got, want))
            for sub in contains:
                if sub not in out:
                    case_problems.append("输出缺少 %r" % sub)
        if verbose:
            print("  [%s] %s" % ("ok  " if not case_problems else "FAIL", name))
            for cp in case_problems:
                print("         - " + cp)
        for cp in case_problems:
            problems.append("%s: %s" % (name, cp))
    return problems


def main():
    exe = find_exe(sys.argv[1] if len(sys.argv) > 1 else None)
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    goldens = sorted(glob.glob(os.path.join(root, "test", "golden",
                                            "*.golden.txt")))
    if not goldens:
        sys.exit("error: no golden samples found under test/golden/")
    verbose = os.environ.get("VERBOSE") != "0"

    print("CLI: %s" % exe)
    if not check_ephe_data(exe):
        return 1
    print("golden samples: %d\n" % len(goldens))
    npass = 0
    by_mode = {}
    for gp in goldens:
        name = os.path.basename(gp)
        try:
            ok, problems, max_err, nskip, mode = check_golden(exe, gp, verbose)
        except Exception as e:   # noqa: BLE001 — report and continue
            ok, problems, mode = False, ["exception: %r" % e], "?"
            max_err, nskip = 0.0, 0   # 否则后续格式化引用未绑定局部变量会二次崩溃
        by_mode[mode] = by_mode.get(mode, 0) + 1
        status = "PASS" if ok else "FAIL"
        if ok:
            npass += 1
        print("[%s] %-34s mode=%-16s max_lon_err=%.3e%s" %
              (status, name, mode, max_err,
               "" if ok else "  <- " + "; ".join(problems[:3])))
        if not ok and verbose:
            for p in problems[3:]:
                print("         " + p)
    print("\n%d/%d passed" % (npass, len(goldens)))
    print("by mode: " + ", ".join("%s=%d" % (k, v)
                                  for k, v in sorted(by_mode.items())))

    # 城市 Atlas / 历史时区 结构化断言（金样未覆盖这些通道，独立守护）
    print("\n--- tz / atlas structural checks ---")
    tz_problems = check_tz_atlas(exe, verbose)
    print("tz/atlas: %d case(s), %d problem(s)" %
          (len(TZ_ATLAS_CASES), len(tz_problems)))
    return 0 if (npass == len(goldens) and not tz_problems) else 1


if __name__ == "__main__":
    sys.exit(main())
