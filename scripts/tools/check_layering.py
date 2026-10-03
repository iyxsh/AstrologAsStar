#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
check_layering.py —— 分层依赖护栏（G1 · 结构治理）

【为什么需要】
`check_code_scale.py` 管「文件别太大」，但管不了「层次别穿」。
E112 实测：`src/astrolog.cpp` 里39 个 API 门面函数与 60 个计算逻辑函数
**交错**在同一文件（门面 636–6189、逻辑 438–5684）—— 规模护栏看不见这个问题，
需要专门的层次护栏。

【目标分层（G3 落地后生效）】
    domain/    共享领域层（角度/符号/时间/地理/上下文）—— 被所有层依赖
    core/      计算层 —— 只依赖 domain/ 与include/core/
    facade/    API 门面层 —— 依赖 core/ + domain/，**不得含任何天文算法**
    cli/       命令行 —— 只依赖 astrolog_lib.h，不得直接 include core/ 内部头
    astrolog_lib.h  跨平台静态库公开 API（唯一对外出口）

【判据】
    1. `facade/*.cpp` 不得 include `core/*.cpp`（只准走头文件）
    2. `core/*.cpp` 不得反向依赖 `facade/`
    3. `cli/main.cpp` 不得直接 include `core/` 或 `domain/` 的**内部**头
    4. `facade/*.cpp` 不得直接 include `swe/`（须经 core/ 封装）
    5. 头文件不得 include `.cpp`（防止实现泄漏进接口）
    ★ 分层反向依赖（core→facade）当前**暂不启用**：G3 尚未落地，
      legacy 计算逻辑仍在 astrolog.cpp 内，误报会淹没真问题。

【G1 阶段的实际行为】
    G3 之前`facade/` 目录不存在 ⇒ 判据 1/2/4 自然不触发。
    判据 3（cli不得直接 include core/ 内部头）**现在就生效** ——
    实测 `cli/main.cpp` 已 include 4 个 core/ 头（config/ephemeris/timezone/atlas），
    这是**已存在的真实问题**，G1 先让它可见。

【用法】
    python3 scripts/tools/check_layering.py# 人类可读报告
    python3 scripts/tools/check_layering.py --ci    # CI 模式（WARN 不阻断）

【退出码】
    0 = 通过（含 WARN）    1 = 有 FAIL 项
"""
import argparse
import os
import re
import sys

PROJECT_ROOT = os.path.abspath(
    os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))

SRC = 'astroproject/src'
INC = 'astroproject/include'
CLI = 'astroproject/cli'

# 显式白名单：路径 -> 理由（理由为空视为无效豁免）
#
# ★ E113：CLI 的**唯一**受控越层面。
#   astrolog_cli_support.h 是刻意设计的「CLI 辅助能力出口」——
#   它把 CLI 需要的 5 个 core/ 内部头（config/ephemeris/timezone/atlas/aspects）
#   收敛成一个显式出口，CLI 从此只依赖 2 个头（astrolog_lib.h + 它）。
#   豁免的是「这1 个文件可以转发内部头」，**不是**「CLI 可以随便 include core/」：
#   判据 3 仍会拦下 main.cpp 里任何新增的 core/ include。
#   收敛动机与 G3 迁移路径见该文件头部注释。
WHITELIST = {
    'astroproject/include/astrolog_cli_support.h': (
        'E113 刻意设计的 CLI 辅助能力出口：把 CLI 需要的 5 个 core/ 内部头'
        '（配置解释器 / 星历诊断 / IANA 时区 / 城市Atlas / 格局 grid）'
        '收敛为单一出口，使 cli 只依赖 astrolog_lib.h + 本文件。'
        '不属于图表 API（不产出盘、不参与 golden 对拍），故不并入 astrolog_lib.h。'
        'G3 剥离 facade/ 后这里是 CLI→facade 迁移的收敛点。'
    ),
}

INCLUDE_RE = re.compile(r'^\s*#\s*include\s*[<"]([^>"]+)[>"]', re.M)


def norm(path):
    return path.replace(os.sep, '/')


def read(path):
    try:
        with open(path, encoding='utf-8', errors='replace') as f:
            return f.read()
    except OSError:
        return ''


def iter_sources(root):
    """产出 (relpath, text)。root 相对PROJECT_ROOT。"""
    base = os.path.join(PROJECT_ROOT, root)
    if not os.path.isdir(base):
        return
    for dirpath, dirnames, filenames in os.walk(base):
        dirnames[:] = [d for d in dirnames
                       if d not in ('build', '__pycache__', 'node_modules', '.git')]
        for fn in filenames:
            if not fn.endswith(('.cpp', '.h', '.c', '.hpp')):
                continue
            full = os.path.join(dirpath, fn)
            yield norm(os.path.relpath(full, PROJECT_ROOT)), read(full)


def rel_to(rel, root):
    """把文件 rel 路径换算成它相对某个扫描根的路径（用于判断层）。"""
    r = rel[len(root) + 1:] if rel.startswith(root + '/') else rel
    return r


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--ci', action='store_true', help='CI 模式：WARN 不阻断')
    args = ap.parse_args()

    print('=' * 68)
    print('分层依赖护栏 (check_layering)')
    print('  目标层次：domain ← core ← facade ← cli（箭头 = 允许的依赖方向）')
    print('=' * 68)

    fails, warns = [], []

    # 收集 include 关系
    sources = list(iter_sources(SRC)) + list(iter_sources(INC)) + list(iter_sources(CLI))
    print('扫描 %d 个源文件' % len(sources))
    has_facade = any(r.startswith(SRC + '/facade/') for r, _ in sources)
    print('facade/ 目录：%s' % ('存在' if has_facade else '尚未创建（G3 落地后启用判据 1/2/4）'))
    print()

    # ---- 判据 1/4：facade 不得 include core 的 .cpp 或 swe ----
    if has_facade:
        for rel, text in sources:
            if not rel.startswith(SRC + '/facade/'):
                continue
            for inc in INCLUDE_RE.findall(text):
                if inc.endswith('.cpp') and 'core/' in inc:
                    fails.append((rel, 'facade 直接 include core 实现文件：%s' % inc))
                if 'swe/' in inc or 'swisseph/' in inc:
                    fails.append((rel, 'facade 直接 include 星历库：%s（须经 core 封装）' % inc))
    else:
        print('[跳过] 判据 1/4（facade 尚未创建）')
    print()

    # ---- 判据 2：core 不得反向依赖 facade（G3 前不启用）----
    if has_facade:
        for rel, text in sources:
            if not rel.startswith(SRC + '/core/'):
                continue
            for inc in INCLUDE_RE.findall(text):
                if 'facade/' in inc:
                    fails.append((rel, 'core 反向依赖 facade：%s（禁止）' % inc))
    else:
        print('[跳过] 判据 2（facade 尚未创建；G3 后启用）')
    print()

    # ---- 判据 3：cli 不得直接 include core/ 内部头（★现在生效）----
    for rel, text in sources:
        if not rel.startswith(CLI + '/'):
            continue
        for inc in INCLUDE_RE.findall(text):
            # 归一化：cli/main.cpp 里写的是相对路径 ../include/core/xxx.h
            norm_inc = inc.replace('../include/', INC + '/').replace('./', '')
            if norm_inc.startswith(INC + '/core/') or norm_inc.startswith(INC + '/models/'):
                warns.append((rel, 'CLI 直接 include 内部头：%s（建议只 include astrolog_lib.h）'
                              % norm_inc))
    print()

    # ---- 判据 5：头文件不得 include .cpp ----
    for rel, text in sources:
        if not rel.endswith(('.h', '.hpp')):
            continue
        for inc in INCLUDE_RE.findall(text):
            if inc.endswith('.cpp'):
                fails.append((rel, '头文件 include 了 .cpp：%s（实现泄漏进接口）' % inc))
    print()

    # ---- 判据 6：CLI 专用出口头不得被 CLI 之外的文件 include（E113）----
    # astrolog_cli_support.h 是「CLI 辅助能力出口」，只服务 astrolog32-cli。
    # 一旦被 core/ 或 src/ 引用，就说明「CLI 辅助」变成了「库内部依赖」，
    # 分层语义被悄悄抹掉 —— 这是白名单被复用的信号，必须 FAIL。
    cli_support = INC + '/astrolog_cli_support.h'
    for rel, text in sources:
        if rel == cli_support or rel.startswith(CLI + '/'):
            continue
        for inc in INCLUDE_RE.findall(text):
            norm_inc = inc.replace('../include/', INC + '/').replace('./', '')
            if norm_inc == cli_support or norm_inc.endswith('/astrolog_cli_support.h'):
                fails.append((rel, '非 CLI 文件 include 了 CLI 专用出口头：%s'
                              '（该头仅服务 astrolog32-cli；库内部能力应走 core/）' % inc))
    print()

    # ---- 白名单有效性 ----
    invalid = [r for r, why in WHITELIST.items() if not why.strip()]
    if invalid:
        print('FAIL 白名单条目缺理由（无效豁免）：%s' % ', '.join(invalid))
        return 1

    if warns:
        print('WARN %d 项：' % len(warns))
        for rel, msg in warns:
            print('  %-40s %s' % (rel, msg))
        print('  → 这是**已存在**的真实问题（G1 只使其可见）。')
        print('  → CLI 应只依赖 astrolog_lib.h（跨平台静态库唯一对外出口）。')
        print()

    if fails:
        print('FAIL %d 项：' % len(fails))
        for rel, msg in fails:
            print('  %-40s %s' % (rel, msg))
        print()
        return 1

    print('PASS（%d WARN，0 FAIL）' % len(warns))
    if args.ci and warns:
        print('CI 模式：WARN 不阻断')
    return 0


if __name__ == '__main__':
    sys.exit(main())
