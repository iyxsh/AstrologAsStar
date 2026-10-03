#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""E114 G2a — domain 层唯一入口护栏。

【它检查什么】
`include/core/domain.h` 开头立了三条铁律，其中 #1 是：

    L2 各计算体（mode）**禁止**直接调用 swe_julday / DegMin2DecDeg /
    swe_houses，也禁止自行内联守护星表与落座算法——一律走本层。

#3 补充：ChartContext 是唯一调用 swe_houses 的地方。

本护栏把这条铁律变成**可机械检测**的判据，并在 CI 中长期守住。

★ **重要：本护栏只对 `swe_houses` 阻断。**
  E114/E115 两轮实测证明，`DegMin2DecDeg` 与 `swe_julday` 的现有调用**都是正确的**
  （前者是纯工具函数、位置正确；后者要的是「日历日 0h UT 锚点」，
  与 domain::JulianUT 的「时刻真 UT」是两个不同的量）。
  原铁律把三者并列禁止，**措辞过严** —— 它该禁的是「**自行内联**换算」，
  不是「调用已有的正确实现」。**护栏给出错误建议比不给更危险**，
  故这里只对真正会破坏一致性的 `swe_houses` 阻断。
  勘误详见 docs/RE-ARCHITECTURE-PLAN.md §7.9（DegMin2DecDeg）与 §7.10（swe_julday）。

【为什么需要它（E114实测）】
铁律写了，但**没有任何东西在执行**—— 18 个文件、88 个调用点直接绕过 domain 层：

    astrolog.cpp         DegMin2DecDeg=25  swe_julday=10
    chart.cpp            DegMin2DecDeg=9   swe_hulday=1
    planetary_hours.cpp  DegMin2DecDeg=7   swe_julday=2
    ...（完整清单见 docs/RE-ARCHITECTURE-PLAN.md §7.9.3）

关键：`domain.h` 里那句「禁止」与实际分层**并不对齐**，所以本护栏
**不做简单的"见符号就 FAIL"**，而是按「调的是不是领域决策」分类：

| 符号 | 性质 | 判据 | 理由 |
|---|---|---|---|
| `DegMin2DecDeg` | 纯度分→十进制度换算 | **允许**（WARN 提示改判铁律措辞） | 不含任何星盘领域概念，utils 层是正确位置（实测 15 文件共享）。原铁律「禁止直接调用」措辞过严，禁的应是「自行内联换算」而非「调用工具函数」 |
| `swe_julday` | 「日历日 0h UT 锚点」 | **WARN**（仅提示，**不要**机械收口） | E115 实测确认这是**正确**用法：20/22 处传 `hour=0`（区间起点/几何比较/日期反查），根本没传 tim/dst/zon；另 2 处传 `timDec`（**UTC** 钟面小时），与 `JulianUT` 的**本地** `tim` 口径不同。**「某日 0h 锚点」与「时刻真 UT」是两个量**，机械替换会引入 `zon−dst` 小时偏移（详见 §7.10） |
| `swe_houses` | 分 house 边界决策 | **FAIL**（阻断） | 铁律 #3 明写 ChartContext 是唯一定义；houses.cpp 直调即与 ChartContext 不一致 |

`ALLOWLIST` 里的文件是**实现自身**，不算绕过：
  - `src/utils/utils.cpp`  —— DegMin2DecDeg / MdytszToJulian 的唯一定义处
  - `src/core/domain.cpp`  —— domain 层自身实现
  - `src/core/planet.cpp`  —— 守护星表等 domain 内部转发的实现
另外 `src/astrolog.cpp` 是 legacy 收口对象（E112 §7 分期 G4），
单独归入 LEGACY 类：WARN 但显式标注「待 G4 收口」，不与真违规混为一谈。

【用法】
    python3 scripts/tools/check_domain_gate.py         # 人类可读报告
    python3 scripts/tools/check_domain_gate.py --ci     # CI 模式（WARN 不阻断）

【退出码】
    0 = 通过（可能含 WARN）    1 = 有 FAIL 项
"""
import argparse
import os
import re
import sys

PROJECT_ROOT = os.path.abspath(
    os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))

SRC = 'astroproject/src'

# domain层自身 + 工具实现（不算绕过）
ALLOWLIST = {
    'astroproject/src/utils/utils.cpp': 'DegMin2DecDeg / MdytszToJulian 的唯一定义处',
    'astroproject/src/core/domain.cpp': 'domain 层自身实现',
    'astroproject/src/core/planet.cpp': '守护星表等 domain 内部转发的实现',
}

# legacy 收口对象（E112 §7 G4）：单独归类，不与真违规混淆
LEGACY = {
    'astroproject/src/astrolog.cpp': 'E112 G4 待收口（legacy 移植代码）',
}

# 符号 -> (级别, 理由)。级别：'fail' 阻断/ 'warn' 仅提示 / 'allow' 不算违规
RULES = {
    # ★ 词边界不可省： 调的是 swe_houses_ex / swe_houses_armc
    #   （它**自己**的分house 实现，正是 domain.h 要它做的），不是 swe_houses。
    #   实测踩过：用 `swe_houses\s*` 会把 _ex/_armc 误判为违规，得出假的 FAIL。
    'swe_houses': ('fail',
                   '铁律 #3：ChartContext 是唯一调用点；直调即与 ChartContext 的 cusp 填充不一致'),
    # ★★ E115 勘误：这条曾写成「应走 domain::JulianUT」，**那是错的建议**。
    #
    # 实测 22 处调用的第 4 实参（hour）分布：
    #   20 处传0 / 0.0  ⇒ 要的是「某日历日的 0h UT 锚点」（区间起点、几何比较、
    #                      日期反查swe_revjul 互转），**根本没传 tim/dst/zon**；
    #    2 处传 timDec   ⇒ 那是 **UTC 钟面小时**，而 JulianUT 的 tim 是**本地**
    #                      钟面小时（内部还要减 dst、加 zon），口径本就不同。
    #
    #⇒ 「某日 0h 锚点」与「出生时刻真 UT」是**两个不同的量**，不是同一口径两种写法。
    #   机械替换会引入 (zon − dst) 小时的偏移：日出会错几小时、YMD↔JD 往返不自洽、
    #   食相搜索区间起点可能漏掉临界情形。
    #
    # 所以这些调用**当前是正确的**（无重复实现、无口径漂移风险），
    # 缺的只是「这个能力有没有属于本仓的名字」——处置选项见
    # docs/RE-ARCHITECTURE-PLAN.md §7.10.3（b1/b2/b3，本轮未决）。
    #
    # 保留 WARN 的唯一目的：提醒「这里有 22 处直接依赖 swe_julday 的历法语义，
    # 若将来 swe_julday 换实现/改历法口径，这 22 处需同步复核」。
    'swe_julday': ('warn',
                   '直接用 swe_julday 取「日历日 0h UT 锚点」（E115 已确认这是'
                   '**正确**用法，与 domain::JulianUT 的「时刻 UT」是两个量，'
                   '**不要**机械替换）。此WARN 仅提示：若历法口径变更需同步复核。'),
    'DegMin2DecDeg': ('allow',
                      '纯度分→十进制度换算，无领域概念，utils 层是正确位置；'
                      '原铁律措辞过严，禁的应是「自行内联」而非「调用工具函数」'),
}

# 自行内联换算的实现特征（铁律 #1 后半句）：出现本地 Mod/换算函数体
INLINE_PATTERNS = [
    (re.compile(r'^\s*static\s+double\s+(Mod|Norm360)\s*\(', re.M), '本地 static Mod/Norm360'),
    (re.compile(r'^\s*static\s+double\s+\w*[Dd]eg\w*2\w*\s*\(', re.M), '本地 static 度分换算'),
]

# 守护星表内联：出现 kRuler / kElem 的本地定义
INLINE_GUARD = [
    (re.compile(r'^\s*static\s+const\s+char\s*\*\s*kRuler\s*\[', re.M), '本地 kRuler 守护星表'),
    (re.compile(r'^\s*static\s+.*\bkRuler\s*\[\s*\]\s*=', re.M), '本地 kRuler 守护星表'),
]

INCLUDE_RE = re.compile(r'^\s*#\s*include\s*[<"]([^>"]+)[>]"', re.M)


def strip_comments(text):
    """把注释替换成等长空格。

    ★ 必须剥注释再计数 —— E114 实测：92 处 DegMin2DecDeg 命中里54 处
      在注释里。不剥注释会把「文档提及」误判成「代码调用」，
      得出虚高3 倍的违规数。本护栏的所有计数都基于剥离后的代码。
    """
    out = list(text)
    i, n = 0, len(text)
    in_str = in_chr = in_line = in_block = False
    while i < n:
        c = text[i]
        nxt = text[i + 1] if i + 1 < n else ''
        if in_line:
            if c == '\n':
                in_line = False
            else:
                out[i] = ' '
        elif in_block:
            if c == '*' and nxt == '/':
                out[i] = out[i + 1] = ' '
                i += 1
                in_block = False
            elif c != '\n':
                out[i] = ' '
        elif in_str or in_chr:
            if c == '\\':
                out[i] = ' '
                if i + 1 < n:
                    out[i + 1] = ' '
                i += 1
            elif (in_str and c == '"') or (in_chr and c == "'"):
                in_str = in_chr = False
            elif c == '\n':
                in_str = in_chr = False
            else:
                out[i] = ' '
        else:
            if c == '/' and nxt == '/':
                in_line = True
                out[i] = out[i + 1] = ' '
                i += 1
            elif c == '/' and nxt == '*':
                in_block = True
                out[i] = out[i + 1] = ' '
                i += 1
            elif c == '"':
                in_str = True
                out[i] = ' '
            elif c == "'":
                in_chr = True
                out[i] = ' '
        i += 1
    return ''.join(out)


def norm(path):
    return path.replace(os.sep, '/')


def iter_cpp(root):
    for dirpath, dirnames, filenames in os.walk(root):
        dirnames[:] = [d for d in dirnames
                       if d not in ('build', '__pycache__', 'swe', '.git')]
        for f in filenames:
            if f.endswith(('.cpp', '.h', '.hpp')):
                p = os.path.join(dirpath, f)
                yield norm(os.path.relpath(p, PROJECT_ROOT).replace(os.sep, '/'))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--ci', action='store_true', help='CI 模式：WARN 不阻断')
    args = ap.parse_args()

    print('=' * 72)
    print('domain 唯一入口护栏 (check_domain_gate)  — E114 G2a')
    print('  依据：include/core/domain.h 铁律 #1 / #3')
    print('=' * 72)

    files = sorted(iter_cpp(SRC))
    print('扫描 %d 个源文件（已剥注释）\n' % len(files))

    fails, warns, allowed = [], [], []
    for rel in files:
        path = os.path.join(PROJECT_ROOT, rel)
        try:
            raw = open(path, encoding='utf-8', errors='replace').read()
        except Exception as e:
            print('WARN 读取失败 %s：%s' % (rel, e))
            continue
        code = strip_comments(raw)

        # 护栏自身所在层不检查（避免自指）
        hits = []
        for sym, (level, why) in RULES.items():
            # 负向前瞻：排除 swe_houses_ex / swe_houses_armc 等派生符号
            pat = r'\b%s(?!_[A-Za-z0-9])\s*\(' % re.escape(sym)
            cnt = len(re.findall(pat, code))
            if cnt:
                hits.append((sym, level, cnt, why))
        inline_hits = []
        for pat, label in INLINE_PATTERNS + INLINE_GUARD:
            if pat.search(code):
                inline_hits.append(label)

        if rel in ALLOWLIST:
            if hits or inline_hits:
                allowed.append((rel, ALLOWLIST[rel],
                                sum(h[2] for h in hits), inline_hits))
            continue

        tag = 'LEGACY' if rel in LEGACY else '违规'
        note = LEGACY.get(rel, '')
        for sym, level, cnt, why in hits:
            if level == 'allow':
                continue
            msg = '%s 直接调用 %s（%d处）—— %s' % (tag, sym, cnt, why)
            if level == 'fail':
                fails.append((rel, sym, msg))
            else:
                warns.append((rel, sym, msg))
        for label in inline_hits:
            msg = '%s%s自行内联：%s（铁律 #1 后半句禁止）' % (
                tag, ('（%s）' % note) if note else '', label)
            warns.append((rel, 'inline', msg))

    # ---- 报告 ----
    if allowed:
        print('[豁免] domain 层/ 工具实现自身（%d 个文件）' % len(allowed))
        for rel, why, cnt, inline in allowed:
            print('  %-46s %s%s' % (rel, why,
                                    ('  内联:%s' % inline) if inline else ''))
        print()

    if warns:
        print('[WARN] 绕过 domain 层，需逐步收口（%d 项）' % len(warns))
        for rel, sym, msg in warns:
            print('  %-46s %s' % (rel, msg))
        print()

    if fails:
        print('[FAIL] 违反 domain.h 铁律 #3，必须修复（%d 项）' % len(fails))
        for rel, sym, msg in fails:
            print('  %-46s %s' % (rel, msg))
        print()

    if not fails and not warns:
        print('PASS（无绕过 domain 层的调用）')
        print()
    elif not fails:
        print('WARN %d 项（未阻断；CI 模式下不失败）' % len(warns))
        print('判据：%s = allow（纯工具函数，utils 层是正确位置）' % 'DegMin2DecDeg')
        print('     %s = warn（时间基准决策，待收口）' % 'swe_julday')
        print('     %s = fail（唯一定义点，必须走 ChartContext）' % 'swe_houses')
        print()

    # ---- 附：ALLOWLIST 有效性（空理由视为无效豁免）----
    invalid = [r for r, w in ALLOWLIST.items() if not w.strip()]
    if invalid:
        print('[FAIL] ALLOWLIST 理由为空（无效豁免）：%s' % ', '.join(invalid))
        return 1

    if fails:
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
