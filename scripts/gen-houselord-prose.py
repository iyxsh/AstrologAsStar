#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
从 golden 源码提取「宫主星落宫」144 段中文解释文案 → JSON 数据资产。

背景
----
golden `astrolog.cpp` 的 `ChartHouseLord()` 里有一个
`wchar_t exprastion[12][12][1024]`（源码 :39982-40303），存 12×12=144 段
「第 X 宫宫主星落入第 Y 宫」的中文解释。重构仓只移植了计算核心
（`core/houselord.cpp`），**不把这段文案编进二进制**（~200KB UTF-8 纯文案，
对 CLI/库无价值，且属 UI/i18n 层职责）。

本脚本把文案提取为可追溯的数据资产，供将来的 UI / i18n 层加载：
    astroproject/data/houselord_prose.json

映射（已验证，原版无 bug）
--------------------------
- 数组内存顺序 = 注释书写顺序：外层是**落宫 c**（Y），内层是**宫号 i**（X）。
  第 1..12 条 = c=1（落入第一宫）时 i=1..12；第 13..24 条 = c=2；……
- 代码取值 `exprastion[c-1][i]`（i 为 0 基循环变量），与内存布局一致。
- 重构仓 `HouseLordRow.proseIndex = (lordHouse-1)*12 + (house-1)`
  = 本 JSON 的 `index` 字段，是将来引文案的唯一锚点。

用法
----
    python scripts/gen-houselord-prose.py [golden_src_dir] [out_json]

默认：
    golden_src_dir = E:/data/astrolog_golden/src
    out_json       = <repo>/astroproject/data/houselord_prose.json
"""

import io
import json
import os
import re
import sys

# ---- golden 表位置（1-based 行号，随版本可能漂移 → 用锚点自动定位）----
DECL_ANCHOR = 'wchar_t exprastion[12][12][1024]={'

CN_NUM = {
    '一': 1, '二': 2, '三': 3, '四': 4, '五': 5, '六': 6,
    '七': 7, '八': 8, '九': 9, '十': 10, '十一': 11, '十二': 12,
}

_C = r'(十[一二]?|[一二三四五六七八九])'
TITLE_RE = re.compile(r'第%s宫宫主星落入第%s宫' % (_C, _C))


def cn_to_int(s):
    return CN_NUM.get(s)


def locate_table(lines):
    """按锚点定位表体，返回 (body_start_idx, body_end_idx) 半开区间。"""
    start = None
    for i, l in enumerate(lines):
        if DECL_ANCHOR in l:
            start = i + 1
            break
    if start is None:
        raise SystemExit('error: 找不到锚点 %r，golden 源码版本可能已变' % DECL_ANCHOR)
    for j in range(start, len(lines)):
        if lines[j].strip() == '};':
            return start, j
    raise SystemExit('error: 找不到表结束 `};`')


def strip_literal(s):
    """`{L"abc"},` / `L"abc"},` / `L"abc"` → `abc`（并处理转义）。"""
    s = s.strip()
    s = re.sub(r'^\{?L"', '', s)          # 去前导 {L"  或 L"
    s = re.sub(r'"\}?,?;?$', '', s)       # 去尾部 "},  / ",  / "};
    s = s.replace('\\n', '\n').replace('\\"', '"').replace('\\\\', '\\')
    return s


def main():
    golden_dir = sys.argv[1] if len(sys.argv) > 1 else r'E:/data/astrolog_golden/src'
    here = os.path.dirname(os.path.abspath(__file__))
    out_json = sys.argv[2] if len(sys.argv) > 2 else os.path.join(
        os.path.dirname(here), 'astroproject', 'data', 'houselord_prose.json')

    src_path = os.path.join(golden_dir, 'astrolog.cpp')
    lines = io.open(src_path, encoding='utf-8', errors='replace').read().splitlines()
    b0, b1 = locate_table(lines)

    entries = []
    pending_title = None
    for idx in range(b0, b1):
        raw = lines[idx].strip()
        if raw.startswith('//'):
            m = TITLE_RE.search(raw)
            if m:
                x = cn_to_int(m.group(1))   # 第 X 宫的宫主星（宫号 i）
                y = cn_to_int(m.group(2))   # 落入第 Y 宫（落宫 c）
                if x is None or y is None:
                    continue
                pending_title = (x, y, m.group(0))
            continue
        if not raw:
            continue
        if pending_title is None:
            continue                      # 数据行前无标题 → 跳过
        x, y, title = pending_title
        pending_title = None
        text = strip_literal(raw)
        entries.append({
            'index': (y - 1) * 12 + (x - 1),   # = HouseLordRow.proseIndex
            'house': x,                        # 第 X 宫的宫主星
            'lord_in_house': y,                # 该宫主星落入第 Y 宫
            'title': title,
            'text': text,
        })

    if len(entries) != 144:
        raise SystemExit('error: 期望 144 段，实得 %d 段 —— 提取规则需复核' % len(entries))

    entries.sort(key=lambda e: e['index'])
    seen = sorted(e['index'] for e in entries)
    if seen != list(range(144)):
        raise SystemExit('error: index 未恰好覆盖 0..143，重复/缺失需复核')

    out = {
        'meta': {
            'source': 'golden astrolog.cpp — ChartHouseLord() 内 wchar_t exprastion[12][12][1024]',
            'source_lines': '%d-%d (1-based)' % (b0 + 1, b1),
            'generated_by': 'scripts/gen-houselord-prose.py',
            'count': 144,
            'index_formula': 'index = (lord_in_house - 1) * 12 + (house - 1)',
            'note': (
                '重构仓 core/houselord.cpp 的 HouseLordRow.proseIndex 与此 index 一一对应。'
                '文案不入编译单元（属 UI/i18n 层），仅作数据资产留存；'
                '需要展示时由上层按 index 取用。'
            ),
        },
        'entries': entries,
    }

    os.makedirs(os.path.dirname(out_json), exist_ok=True)
    with io.open(out_json, 'w', encoding='utf-8', newline='\n') as f:
        f.write(json.dumps(out, ensure_ascii=False, indent=1))
        f.write('\n')

    total = sum(len(e['text']) for e in entries)
    print('OK: %d 段，总字数 %d → %s' % (len(entries), total, out_json))
    print('字节大小: %.1f KB' % (os.path.getsize(out_json) / 1024.0))


if __name__ == '__main__':
    main()
