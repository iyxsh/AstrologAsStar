#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
check_code_scale.py —— 代码规模护栏（G1 ·结构治理）

【为什么需要】
既有 RE-ARCHITECTURE-PLAN §0–§6 是功能移植路线图（P0–P3 已完成），
§1.4 已识别「基础设施重复实现」。但**实现面堆积**这一维度从未进入议题：
  - `src/astrolog.cpp` 6194 行，比其余全部 `src/core/*.cpp`（约 4400 行）加起来还多 40%
  - `include/` 49 个头文件已按 core/data/models/utils 分域（接口面清晰）
  - 但 98 个函数（39 门面+ 60 逻辑）**交错**塞在一个文件里

本脚本的作用不是"立即修复"，而是**让失衡可见并阻止继续恶化**。

【判据】
  单文件 > WARN_LINES(1500)  ⇒ WARN
  单文件 > FAIL_LINES(2500)  ⇒ FAIL
  排除项走**显式白名单**（须带理由），不做静默豁免。

【用法】
    python3 scripts/tools/check_code_scale.py            # 人类可读报告
    python3 scripts/tools/check_code_scale.py --ci       # CI 模式（WARN 不阻断）
    python3 scripts/tools/check_code_scale.py --strict   # WARN 也阻断（收口后启用）

【退出码】
    0 = 通过（含 WARN）    1 = 有 FAIL 项

【设计原则（与本仓既有门禁一致）】
  1. **纯离线**：不读环境变量、不调GitLab API、不需要网络。
  2. **可本机复跑**：同一脚本在 CI 与本地行为一致（trust-but-verify）。
  3. **白名单须带理由**：每条白名单都要写清为什么豁免，否则视为无效豁免并报警。
"""
import argparse
import os
import sys

# ---------------------------------------------------------------- 阈值
WARN_LINES = 1500
FAIL_LINES = 2500

# ---------------------------------------------------------------- 扫描范围
# 只扫自研代码。swe/ 是第三方 submodule（swisseph 64756 行），不适用本仓规模标准。
SCAN_ROOTS = ['astroproject/src', 'astroproject/include', 'astroproject/cli', 'astroproject/test']
SCAN_EXT = ('.cpp', '.h', '.c', '.hpp')

# 构建产物目录（即便在扫描根下也需显式排除）
EXCLUDE_DIRS = {
    'build', 'build-loc', 'build-golden', 'build-mingw', 'build-mingw2',
    'build-ci', 'build-dev', '__pycache__', 'node_modules', '.git',
}

# ---------------------------------------------------------------- 显式白名单
# 格式：相对路径 -> 豁免理由（理由为空则视为无效豁免，会被报警）
#
# ★ 为什么 astrolog.cpp 先豁免而不是直接 FAIL：
#   它是 6194 行的历史上帝文件，G3（剥离门面层）才会真正拆开。
#   在 G3 落地前，若现在就 FAIL，会让**所有分支的 CI 全部变红**，
#   等于阻断开发。正确姿势是：先 WARN 让失衡可见，G3 完成后从白名单移除。
WHITELIST = {
    'astroproject/src/astrolog.cpp': (
        'E112/G3 待拆：6194 行上帝文件（39 门面 + 60 逻辑交错）。'
        'G1 阶段只使其可见（WARN），G3 剥离 facade/ 后从本白名单移除。'
        '追踪：docs/RE-ARCHITECTURE-PLAN.md §7.5'
    ),
    # swe/ 整体不扫（SCAN_ROOTS 已排除），此处仅作显式声明以便后人理解
}


def human(n):
    return '%d 行' % n


def scan(project_root):
    """返回 [(relpath, lines), ...]，按行数降序。"""
    out = []
    for root_name in SCAN_ROOTS:
        root_dir = os.path.join(project_root, root_name)
        if not os.path.isdir(root_dir):
            continue
        for dirpath, dirnames, filenames in os.walk(root_dir):
            dirnames[:] = [d for d in dirnames if d not in EXCLUDE_DIRS]
            for fn in filenames:
                if not fn.endswith(SCAN_EXT):
                    continue
                full = os.path.join(dirpath, fn)
                rel = os.path.relpath(full, project_root).replace(os.sep, '/')
                try:
                    with open(full, encoding='utf-8', errors='replace') as f:
                        n = sum(1 for _ in f)
                except OSError:
                    continue
                out.append((rel, n))
    out.sort(key=lambda x: x[1], reverse=True)
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--ci', action='store_true', help='CI 模式：WARN 不阻断')
    ap.add_argument('--strict', action='store_true', help='WARN 也阻断')
    ap.add_argument('--top', type=int, default=12, help='报告显示前 N 个最大文件')
    args = ap.parse_args()

    project_root = os.path.abspath(
        os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))

    print('=' * 68)
    print('代码规模护栏 (check_code_scale)')
    print('  阈值：> %d 行 WARN，> %d 行 FAIL' % (WARN_LINES, FAIL_LINES))
    print('  范围：%s（排除 %s）' % ('/'.join(SCAN_ROOTS), ', '.join(sorted(EXCLUDE_DIRS))))
    print('=' * 68)

    files = scan(project_root)
    if not files:
        print('WARN 未扫到任何源文件，请检查 SCAN_ROOTS 是否与实际目录一致')
        return 0

    total = sum(n for _, n in files)
    print('扫到 %d 个源文件，合计 %s（均值 %d）'
          % (len(files), human(total), total // len(files)))
    print()

    print('最大的 %d 个文件：' % min(args.top, len(files)))
    print('  %-46s %8s%s' % ('文件', '行数', ''))
    fails, warns, whitelisted = [], [], []
    for rel, n in files[:args.top]:
        mark = ''
        if rel in WHITELIST:
            mark = '  [白名单]'
            whitelisted.append((rel, n))
        elif n > FAIL_LINES:
            mark = '  <-- FAIL'
            fails.append((rel, n))
        elif n > WARN_LINES:
            mark = '  <-- WARN'
            warns.append((rel, n))
        print('  %-46s %8d%s' % (rel, n, mark))
    print()

    # 全量统计（不只 top N）
    for rel, n in files:
        if rel in WHITELIST or n <= WARN_LINES:
            continue
        if n > FAIL_LINES:
            if rel not in [r for r, _ in fails]:
                fails.append((rel, n))
        else:
            if rel not in [r for r, _ in warns]:
                warns.append((rel, n))

    # 白名单有效性检查：理由为空 = 无效豁免
    invalid = [rel for rel, why in WHITELIST.items() if not why.strip()]
    if invalid:
        print('FAIL 白名单条目缺理由（无效豁免）：%s' % ', '.join(invalid))
        print()
        return 1

    if whitelisted:
        print('白名单命中 %d 个（★仍计入 WARN 统计：豁免的是「阻断」，不是「可见性」）：' % len(whitelisted))
        for rel, n in whitelisted:
            print('  %-40s %s' % (rel, human(n)))
            print('      理由：%s' % WHITELIST[rel])
            if n > WARN_LINES and rel not in [r for r, _ in warns]:
                warns.append((rel, n))
        print()

    if warns:
        print('WARN %d 个文件超过 %d 行：' % (len(warns), WARN_LINES))
        for rel, n in warns:
            print('  %-46s %s' % (rel, human(n)))
        print('  → 建议：见 docs/RE-ARCHITECTURE-PLAN.md §7.5 分期治理')
        print()

    if fails:
        print('FAIL %d 个文件超过 %d 行：' % (len(fails), FAIL_LINES))
        for rel, n in fails:
            print('  %-46s %s' % (rel, human(n)))
        print('  → 必须拆分后才能通过。护栏不是绕过项：新文件不得超限。')
        print()
        return 1

    if warns and args.strict:
        print('strict 模式：WARN 视为失败')
        return 1

    print('PASS（%d WARN，0 FAIL）' % len(warns))
    if args.ci and warns:
        print('CI 模式：WARN 不阻断')
    return 0


if __name__ == '__main__':
    sys.exit(main())
