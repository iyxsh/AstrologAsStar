#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
生成 .gitlab-ci.yml —— 多系统构建矩阵（配置即代码）
====================================================
本平台为「单一共享 docker runner」，构建环境由 docker 镜像提供。
原先用 ABI 命名（linux-glibc / linux-musl），对最终用户不够直观；
现改为「发行版名-版本」（如 ubuntu-22.04 / alpine-3.20），用户看包名即知系统。

【发行包命名规范 v2（2026-08-30 优化）】
----------------------------------------------------------------------
文件 = {product}-{platform}-{arch}-{tier}.tar.gz
      例：astroproject-ubuntu-22.04-x86_64-prod.tar.gz
          astroproject-ubuntu-22.04-x86_64-dev.tar.gz
  - product  : astroproject（固定）
  - platform : 发行版名-版本（PLATFORMS.id，如 ubuntu-22.04）
  - arch     : 目标架构（PLATFORMS.arch，如 x86_64 / aarch64）
  - tier     : 构建档位/通道 = dev | test | prod（区分开发/测试/生产）
Registry 包名 = astroproject-{platform}（按平台分组，不变）
Registry 版本 = {tier 友好名}-{short_sha}（dev=development / test=testing / prod 走 tag vX.Y.Z）
  - 档位同时写入包内 MANIFEST（CHANNEL / BUILD_TYPE / OPT_FLAGS / COVERAGE / HARDENING / STRIPPED），解包即知来源与优化档

【分档编译优化矩阵（dev/test/prod 对应不同优化）】
----------------------------------------------------------------------
  dev  : CMAKE_BUILD_TYPE=Debug  + -O0 -g3 -fno-omit-frame-pointer
         → 零优化、完整调试符号、断言开启、编译最快，便于断点/内存排查
  test : CMAKE_BUILD_TYPE=RelWithDebInfo + -O2 -g -fno-omit-frame-pointer --coverage
         → 优化+调试符号+覆盖率插桩，供 QA / 覆盖率收集
  prod : CMAKE_BUILD_TYPE=Release + -O3 -DNDEBUG
         + 原生平台追加：-D_FORTIFY_SOURCE=2 -fstack-protector-strong -fPIE -ffat-lto-objects
          链接：-Wl,-z,relro,-z,now -ffat-lto-objects；交叉编译不加 LTO（避免下游链接不确定性）
         + 产物剥离调试符号（strip --strip-debug）
         → 最高性能/最小体积，加固+fat-LTO+剥离，仅生产发布
（依据：业界 release-asset 命名 {product}-{version}-{os}-{arch}-{variant}，
 以及 CMake 四档构建类型 Debug/RelWithDebInfo/Release/MinSizeRel 与
 -O0/-O2/-O3、-fsanitize、_FORTIFY_SOURCE、LTO、strip 的分工。）

用法：修改 PLATFORMS / ENVS 后重新运行本脚本即可再生成 .gitlab-ci.yml
    python scripts/gen-gitlab-ci.py
"""
import io, os, sys

# ============================================================
# ============================================================
# builder 工具链镜像仓库 —— 环境无关（可移植）设计（2026-09-08 改造）
# ------------------------------------------------------------
# 镜像名统一引用 .gitlab-ci.yml 全局变量 ${BUILDER_REGISTRY}（见 HEADER variables 段）：
#   默认值 = $CI_REGISTRY_IMAGE —— GitLab 预定义变量，指向「本实例本项目」的 Container
#   Registry 路径，且 GitLab 注入时已将项目路径自动转小写（本机 19.2.4 源码实证：
#   project.rb container_registry_url = "#{host_port}/#{full_path.downcase}"）。因此：
#   - 在任意启用了 Container Registry 的 GitLab 实例/项目可直接跑（本机 WSL2 平台为
#     GitLab 内置 registry :5050，注入值 = gitlab.local:5050/iyxsh/astrologasstar），
#     本文件无需任何修改；
#   - 镜像物理不存在时（新环境未推 builder-*），用**平台仓**
#     devops-infra/scripts/build-builder-images-wsl2.sh 推送一次即可
#     （WSL2 发行版内原生 docker 构建并推送；REGISTRY_NS 可参数化，见脚本头注释）。
#     ★ 该脚本属「平台资产」，2026-09-19 起不再放业务仓（AAS 保持零改动）。
#   - 实例/项目未启用 Container Registry、或想改用独立外部 registry 时，在项目
#     Settings → CI/CD → Variables 设 BUILDER_REGISTRY=<host:port>/<ns>/<project 小写>
#     即可覆盖默认值 —— 全程无需改本文件。
# 旧版硬编码 "192.168.56.11:5000/iyxsh/astrologasstar"（VirtualBox/PVE 旧栈的外部 registry
# 全限定名）已废弃：那是「本平台适配」，不是「项目配置」，写进 yml 会让仓库在其他 GitLab
# 上不可用。
# ============================================================
BUILDER_REGISTRY_NS = None  # 已废弃：镜像命名空间改由 yml 全局变量 BUILDER_REGISTRY 提供

# ============================================================
# 平台矩阵（新增平台只需在此加一行，重新生成即可）
#  id:      平台标识（用于产物名/包名/PLATFORM 变量，如 ubuntu-22.04 / windows / android）
#  image:   docker 镜像
#  pkg:     包管理器（apt / apk / dnf），决定工具链安装与镜像加速逻辑
#  os/ver:  MANIFEST 中的 OS 名称与版本
#  lib_dir: CMake 输出子目录（lib/${lib_dir}/Release），linux/windows/android
#  libc:    MANIFEST 的 LIBC 字段；空字符串=按发行版自动判定(musl/glibc)
#  arch:    目标架构（产物名用，如 x86_64 / aarch64），避免用 uname -m 误用宿主架构
#  cross:   交叉编译类型：""=原生 / "mingw"=MinGW-w64 / "android"=Android NDK
# ============================================================
PLATFORMS = [
    # 原生 Linux 系（docker 镜像直接构建）
    # image = ${BUILDER_REGISTRY}/builder-<id>（仓库基址由 yml 全局变量提供，默认 $CI_REGISTRY_IMAGE；
    #         环境无关设计见上方 BUILDER_REGISTRY_NS 处的说明注释）。runner pull_policy=if-not-present
    #         命中本地则直用，否则从 Registry 拉取（可复现/可移植，省去每 job ~400s 现场装工具链）。
    dict(id="ubuntu-22.04", image="${BUILDER_REGISTRY}/builder-ubuntu-22.04",     pkg="apt", os="Ubuntu",      ver="22.04", lib_dir="linux",   libc="",         arch="x86_64", cross=""),
    dict(id="ubuntu-24.04", image="${BUILDER_REGISTRY}/builder-ubuntu-24.04",     pkg="apt", os="Ubuntu",      ver="24.04", lib_dir="linux",   libc="",         arch="x86_64", cross=""),
    dict(id="debian-12",    image="${BUILDER_REGISTRY}/builder-debian-12",        pkg="apt", os="Debian",      ver="12",    lib_dir="linux",   libc="",         arch="x86_64", cross=""),
    dict(id="alpine-3.20",  image="${BUILDER_REGISTRY}/builder-alpine-3.20",      pkg="apk", os="Alpine",      ver="3.20",  lib_dir="linux",   libc="",         arch="x86_64", cross=""),
    dict(id="rockylinux-9", image="${BUILDER_REGISTRY}/builder-rockylinux-9",     pkg="dnf", os="Rocky Linux", ver="9",     lib_dir="linux",   libc="",         arch="x86_64", cross=""),
    dict(id="fedora-40",    image="${BUILDER_REGISTRY}/builder-fedora-40",        pkg="dnf", os="Fedora",      ver="40",    lib_dir="linux",   libc="",         arch="x86_64", cross=""),
    # 交叉编译目标（在现有 docker runner 内构建，无需额外 OS runner）
    dict(id="windows",      image="${BUILDER_REGISTRY}/builder-windows",          pkg="apt", os="Windows",     ver="10",    lib_dir="windows", libc="mingw-w64", arch="x86_64", cross="mingw"),
    dict(id="android",      image="${BUILDER_REGISTRY}/builder-android",         pkg="apt", os="Android",     ver="API24", lib_dir="android", libc="bionic",    arch="aarch64", cross="android"),
]

# 环境矩阵（分支 → 环境名 → 触发规则 + 构建档位）
#  key      : job 名/档位后缀（dev/test/prod），同时作为产物文件名 tier 段
#  env      : Registry 版本前缀的友好名（development/testing/production）
#  branch   : 触发分支
#  tag      : 是否 tag 触发（prod 走 tag vX.Y.Z 发布）
#  build_type: CMake 构建类型（驱动优化档）
#  cflags   : 编译优化核心（不含加固/LTO，脚本按 CROSS/档位自行追加）
#  strip    : 是否剥离调试符号（仅 prod）
#  coverage : 是否覆盖率插桩（仅 test）
ENVS = [
    dict(key="dev",  branch="develop", env="development", tag=False,
         build_type="Debug",
         cflags="-O0 -g3 -fno-omit-frame-pointer",
         strip="no", coverage="no",
         desc="调试档：零优化+完整调试符号+断言开启，编译最快，便于断点/内存排查"),
    dict(key="test", branch="test",    env="testing",     tag=False,
         build_type="RelWithDebInfo",
         cflags="-O2 -g2 -fno-omit-frame-pointer --coverage",
         strip="no", coverage="yes",
         desc="测试档：优化+调试符号+覆盖率插桩(--coverage)，供 QA/覆盖率收集"),
    dict(key="prod", branch="main",    env="production",  tag=True,
         build_type="Release",
         cflags="-O3 -DNDEBUG",
         strip="yes", coverage="no",
         desc="生产档：最高优化(-O3)+LTO+剥离+加固(-fstack-protector-strong/_FORTIFY_SOURCE/PIE/relro)，体积最小性能最优"),
]


# job 名平台短令牌（≤6 字符）—— 规范见 docs/ci-job-naming.md
# 设计约束：GitLab 流水线「迷你图」对 >~23 字符的 job 名会换行（点开绿色成功圆圈处尤明显），
# 故把发行版 id 压缩成简短可读令牌。p["id"] 仍作为 PLATFORM 变量原样传递（镜像/产物文件名用
# 全名 ubuntu-22.04 等），仅 job 名用短令牌。新增平台时在此登记即可（不登记走兜底）。
_PLAT_JOB_SUFFIX = {
    "ubuntu-22.04": "ub2204",
    "ubuntu-24.04": "ub2404",
    "debian-12":    "deb12",
    "alpine-3.20":  "alp320",
    "rockylinux-9": "rocky9",
    "fedora-40":    "fed40",
    "windows":      "win",
    "android":      "and",
}

def plat_job_suffix(p):
    """job 名后缀：ubuntu-22.04 -> ub2204（短令牌，避免 GitLab 迷你图 >~23 字符换行）"""
    return _PLAT_JOB_SUFFIX.get(p["id"], p["id"].replace(".", "_").replace("-", "_"))


# ---- 源码/构建相关变更白名单（唯一事实源）--------------------------------
# 仅纯文档变更（docs/、README*、LICENSE*、NOTICE* 等）不触发构建，避免白跑 2h
# 构建矩阵（#44 教训）。本列表同时被 workflow.rules（HEADER 内的
# @@SOURCE_CHANGES@@ 占位符，见 main()）与 job 的 rules（rules_block）复用，
# 防止两处漂移。注：changes 在分支 push 时与上一提交比对、在 MR 流水线时与
# 目标分支比对；新分支首提交 GitLab 视为全部命中 → 照常跑（fail-open）。
SOURCE_CHANGE_PATHS = [
    "astroproject/**/*",
    "scripts/**/*",
    "test/**/*",
    "swisseph",
    "swisseph/**/*",
    "docker/**/*",
    "**/CMakeLists.txt",
    ".gitlab-ci.yml",
    ".gitattributes",
    ".gitignore",
]


def changes_block(indent="      "):
    """生成 `changes:` 过滤块（workflow.rules 与 job rules 共用，缩进可调）。"""
    lines = [f"{indent}changes:"]
    lines += [f'{indent}  - "{p}"' for p in SOURCE_CHANGE_PATHS]
    return "\n".join(lines)


def rules_block(env):
    b = env["branch"]
    lines = []
    if env["tag"]:
        lines.append("    - if: $CI_COMMIT_TAG")
    lines.append(f'    - if: $CI_PIPELINE_SOURCE == "push" && $CI_COMMIT_BRANCH == "{b}"')
    # MR 流水线：按【目标分支】档位构建（预合并门禁），并叠加源码变更过滤 ——
    # 纯文档 MR 不再跑满 18 job 矩阵（重量级 job 因 changes 不命中而 skipped）。
    # 注：gene_mrdesc 无 changes 过滤，仍会运行，故流水线状态为 success 而非
    #     skipped，不会触发 allow_merge_on_skipped_pipeline=false 的合并拦截。
    lines.append(f'    - if: ($CI_PIPELINE_SOURCE == "merge_request_event" || $CI_MERGE_REQUEST_ID ) && $CI_MERGE_REQUEST_TARGET_BRANCH_NAME == "{b}"')
    lines.append(changes_block("      "))
    return "\n".join(lines)


def rules_block_deploy(env):
    """deploy 阶段规则：push 到对应分支；prod 额外含 tag"""
    b = env["branch"]
    lines = []
    if env["tag"]:
        lines.append("    - if: $CI_COMMIT_TAG")
    lines.append(f'    - if: $CI_PIPELINE_SOURCE == "push" && $CI_COMMIT_BRANCH == "{b}"')
    return "\n".join(lines)


def gen_build_jobs():
    out = []
    for env in ENVS:
        for p in PLATFORMS:
            s = plat_job_suffix(p)
            out.append(f"""build_{env['key']}_{s}:
  <<: *build_definition
  variables:
    BUILD_DIR: "build"
    PLATFORM: "{p['id']}"
    OS_NAME: "{p['os']}"
    OS_VERSION: "{p['ver']}"
    BUILD_IMAGE: "{p['image']}"
    ENVIRONMENT: "{env['env']}"
    TIER: "{env['key']}"
    ARCH: "{p['arch']}"
    LIB_DIR: "{p['lib_dir']}"
    LIBC: "{p['libc']}"
    CROSS: "{p['cross']}"
    CMAKE_BUILD_TYPE: "{env['build_type']}"
    TIER_CFLAGS: "{env['cflags']}"
    DO_STRIP: "{env['strip']}"
    COVERAGE: "{env['coverage']}"
  rules:
{rules_block(env)}
""")
    return "\n".join(out)


def gen_verify_jobs():
    out = []
    for env in ENVS:
        for p in PLATFORMS:
            s = plat_job_suffix(p)
            out.append(f"""verify_{env['key']}_{s}:
  <<: *verify_definition
  variables:
    BUILD_DIR: "build"
    PLATFORM: "{p['id']}"
    TIER: "{env['key']}"
    ARCH: "{p['arch']}"
  needs:
    - job: build_{env['key']}_{s}
      artifacts: true
  rules:
{rules_block(env)}
""")
    return "\n".join(out)


def gen_golden_diff_jobs():
    """P0.4 —— 金样数值对拍（CLI 输出 vs test/golden 383 份金样）。

    与 build 制品解耦（needs: []），独立从源码构建 astrolog32-cli（原生 Linux，
    ubuntu-22.04 builder 镜像）后跑 test/verify_cli.py。python3 由 job 内安装
    （builder 镜像仅预装 cmake/make/g++）。

    ★ 2026-09-15：383 份金样已全部重生成到 **DE431 文件制** 档（见
    docs/ACCURACY-BASELINE.md）。无 .se1 时 SWE 会**静默**回退内置 Moshier，
    与金样必然对不上（pipeline #98 教训：248/383 失败，且失败原因淹没在
    diff 里）。故这里必须显式构建 ephe_data 目标把数据铺到 exe 旁；
    CMake 侧也已让所有 exe 依赖该目标（双保险），verify_cli.py 另有前置
    哨兵，数据缺失会立即报可操作错误而不是让 383 行对拍空转。
    """
    out = []
    for env in ENVS:
        out.append(f"""golden_diff_{env['key']}:
  stage: verify
  image: ${{BUILDER_REGISTRY}}/builder-ubuntu-22.04
  needs: []
  variables:
    TIER: "{env['key']}"
  rules:
{rules_block(env)}
  script:
    - |
      # ★ pipefail：tee/tail 管道下保留构建真实退出码（build 挂则 job 必挂）
      set -eo pipefail
      if ! command -v python3 >/dev/null 2>&1; then
        apt-get update -qq
        DEBIAN_FRONTEND=noninteractive apt-get install -y -qq python3
      fi
      cd astroproject
      # ★ E96 治理：configure 失败时回显日志尾部（原 >/dev/null 静默吞错）
      cmake -S . -B build-golden -DCMAKE_BUILD_TYPE=Debug > /tmp/golden_cfg.log 2>&1 || {{ tail -n 30 /tmp/golden_cfg.log; echo "FAIL: cmake configure 失败（见上方日志尾部）"; exit 1; }}
      # ★ E96 治理：编译输出不再吞掉——tee 落日志（供诊断）+ tail 控噪 + 警告计数
      cmake --build build-golden --target ephe_data --target tz_data --target astrolog32-cli -- -j"$(nproc)" 2>&1 | tee /tmp/golden_build.log | tail -n 8
      echo "golden 冒烟构建编译警告数: $(grep -ci 'warning' /tmp/golden_build.log || true)"
      BIN="$(pwd)/bin/linux/Debug/astrolog32-cli"
      python3 ../test/verify_cli.py "$BIN"
      # 时区模块 Linux 运行期冒烟（金样 383 均不含 --geozone，故需独立验证）：
      # ① 数据目录已被 tz_data 铺到 exe 旁；② IANA 解析给出正确的历史 zon/dst。
      GZ=$("$BIN" --geozone Asia/Shanghai 1958 6 1 12 0 2>/dev/null)
      if ! echo "$GZ" | grep -q "tzdata:"; then echo "FAIL: --geozone 未报 tzdata 目录（实际输出: $GZ）"; exit 1; fi
      if echo "$GZ" | grep -q "NOT DEPLOYED"; then echo "FAIL: tzdata 未部署到 exe 旁（tz_data 目标失效，实际输出: $GZ）"; exit 1; fi
      NY=$("$BIN" --geozone America/New_York 1965 6 1 12 0 2>/dev/null | sed -n 's/.*=> -qb arg:  //p' | tr -s ' ')
      echo "TZ 冒烟 NY1965: [$NY]（期望 zon=5 dst=1，即 EDT=UTC-4）"
      if [ "$NY" != "zon=5 dst=1" ]; then echo "FAIL: NY 1965 时区解析错误（实际: [$NY]，期望 zon=5 dst=1）"; exit 1; fi
      BJ=$("$BIN" --geozone Asia/Shanghai 1958 6 1 12 0 2>/dev/null | sed -n 's/.*=> -qb arg:  //p' | tr -s ' ')
      echo "TZ 冒烟 BJ1958: [$BJ]（期望 zon=-8 dst=0）"
      if [ "$BJ" != "zon=-8 dst=0" ]; then echo "FAIL: 北京 1958 时区解析错误（实际: [$BJ]，期望 zon=-8 dst=0）"; exit 1; fi
      echo "TZ 冒烟通过"
      # 城市 Atlas Linux 运行期冒烟（同 tz：金样不覆盖 --city，也不覆盖 --geozone 的坐标分支）：
      # ① atlas_data 已把 data/atlas 铺到 exe 旁；② 城市检索 + 区域名解析生效；
      # ③ 坐标分支必须走城市表（26707 点）——若退回 zone1970.tab 的 403 代表点，
      #    北京 (39.9,116.4) 会挑到更近的邻国平壤 Asia/Pyongyang（UTC+9），
      #    2000 年的盘被推成 1 小时偏差（真实翻车，见 atlas.h 头注释）。
      CY=$("$BIN" --city "New York City" 2>/dev/null)
      if ! echo "$CY" | grep -q "America/New_York"; then echo "FAIL: --city 未解析到 America/New_York（atlas_data 未部署？实际输出: $CY）"; exit 1; fi
      if ! echo "$CY" | grep -q "USA, New York"; then echo "FAIL: --city 区域名解析失败（regions.txt 未生效？实际输出: $CY）"; exit 1; fi
      CBJ=$("$BIN" --geozone 39.9 116.4 2000 1 1 12 0 2>/dev/null | sed -n 's/.*=> -qb arg:  //p' | tr -s ' ')
      echo "Atlas 冒烟 BJ 坐标: [$CBJ]（期望 zon=-8 dst=0 ⇒ Asia/Shanghai）"
      if [ "$CBJ" != "zon=-8 dst=0" ]; then echo "FAIL: 北京坐标未走城市表（实际: [$CBJ]，期望 zon=-8 dst=0，疑似退回 zone1970.tab 代表点）"; exit 1; fi
      echo "Atlas 冒烟通过"
""")
    return "\n".join(out)


def gen_deploy_jobs():
    out = []
    for env in ENVS:
        for p in PLATFORMS:
            s = plat_job_suffix(p)
            out.append(f"""deploy_{env['key']}_{s}:
  <<: *deploy_definition
  needs:
    - job: build_{env['key']}_{s}
      artifacts: true
    - job: verify_{env['key']}_{s}
      artifacts: true
  variables:
    BUILD_DIR: "build"
    PLATFORM: "{p['id']}"
    PACKAGE_NAME: "astroproject-{p['id']}"
    ENVIRONMENT: "{env['env']}"
    TIER: "{env['key']}"
    ARCH: "{p['arch']}"
  rules:
{rules_block_deploy(env)}
""")
    return "\n".join(out)


def gen_publish_jobs():
    out = []
    for p in PLATFORMS:
        s = plat_job_suffix(p)
        out.append(f"""publish_{s}:
  stage: release
  variables:
    BUILD_DIR: "build"
    PLATFORM: "{p['id']}"
    PACKAGE_NAME: "astroproject-{p['id']}"
    ARCH: "{p['arch']}"
  before_script:
    - |
      if [ -n "$CI_COMMIT_TAG" ]; then
        PACKAGE_VERSION="$CI_COMMIT_TAG"
      else
        PACKAGE_VERSION="v${{CI_COMMIT_SHORT_SHA}}"
      fi
      export PACKAGE_VERSION
      echo "Determined package version: $PACKAGE_VERSION"
  script:
    - |
      export ARTIFACT_NAME="astroproject-${{PLATFORM}}-${{ARCH}}-prod.tar.gz"
      echo "Uploading ${{PLATFORM}} artifact to GitLab Package Registry"
      echo "Package: ${{PACKAGE_NAME}} / ${{PACKAGE_VERSION}} / ${{ARTIFACT_NAME}}"
      curl --fail --silent --show-error \\
        --header "JOB-TOKEN: ${{CI_JOB_TOKEN}}" \\
        --upload-file "astroproject/${{BUILD_DIR}}/${{ARTIFACT_NAME}}" \\
        "${{CI_API_V4_URL}}/projects/${{CI_PROJECT_ID}}/packages/generic/${{PACKAGE_NAME}}/${{PACKAGE_VERSION}}/${{ARTIFACT_NAME}}"
      echo "Published OK: ${{ARTIFACT_NAME}}"
  rules:
    - if: $CI_COMMIT_TAG
  dependencies:
    - build_prod_{s}
  needs:
    - job: build_prod_{s}
      artifacts: true
""")
    return "\n".join(out)


def gen_release_links():
    """create_release 的 printf 资产链接（每平台一组，作为 printf 参数行）"""
    lines = []
    n = len(PLATFORMS)
    for i, p in enumerate(PLATFORMS):
        s = plat_job_suffix(p)
        comma = "," if i < n - 1 else ""
        pid = p["id"]
        # 每个平台 3 个 printf 参数：{ 行 / name+url 行 / }, 行（均带续行符 \）
        lines.append('        "      {" \\')
        lines.append(f'        "        \\"name\\": \\"astroproject-{pid}-${{ARCH}}-prod.tar.gz\\"," \\')
        lines.append(f'        "        \\"url\\": \\"${{CI_API_V4_URL}}/projects/${{CI_PROJECT_ID}}/jobs/artifacts/${{CI_COMMIT_REF_NAME}}/raw/astroproject/build/astroproject-{pid}-{p["arch"]}-prod.tar.gz?job=build_prod_{s}\\"" \\')
        lines.append(f'        "      }}{comma}" \\')
    return "\n".join(lines)


def gen_create_release():
    links = gen_release_links()
    deps = "\n".join(f"    - build_prod_{plat_job_suffix(p)}" for p in PLATFORMS)
    needs = "\n".join(f"""    - job: build_prod_{plat_job_suffix(p)}
      artifacts: true""" for p in PLATFORMS)
    return f"""create_release:
  stage: release
  rules:
    - if: $CI_COMMIT_TAG
  before_script:
    - |
      # 注意：CI_COMMIT_TAG 已含 v 前缀(如 v0.1.0)，不要再加 v
      if [ -n "$CI_COMMIT_TAG" ]; then
        PACKAGE_VERSION="$CI_COMMIT_TAG"
      else
        PACKAGE_VERSION="v${{CI_COMMIT_SHORT_SHA}}"
      fi
      export PACKAGE_VERSION
      echo "Determined package version: $PACKAGE_VERSION"
  script:
    - |
      set -e
      echo "Creating release for $PACKAGE_VERSION"
      # 用 printf 构造 release JSON（避免 heredoc 缩进陷阱；双引号使变量展开）
      # 资产链接覆盖全部 {len(PLATFORMS)} 个系统平台
      printf '%s\\n' \\
        "{{" \\
        "  \\"tag_name\\": \\"$CI_COMMIT_TAG\\"," \\
        "  \\"ref\\": \\"$CI_COMMIT_TAG\\"," \\
        "  \\"name\\": \\"Release $PACKAGE_VERSION\\"," \\
        "  \\"description\\": \\"Release created by GitLab CI/CD for AstroProject ({len(PLATFORMS)} platforms: 6 Linux distros + Windows(MinGW) + Android(NDK))\\", " \\
        "  \\"assets\\": {{" \\
        "    \\"links\\": [" \\
{links}
        "    ]" \\
        "  }}" \\
        "}}" > release_data.json
      cat release_data.json
      curl --request POST \\
           --header "PRIVATE-TOKEN: $PERSONAL_ACCESS_TOKEN" \\
           --header "Content-Type: application/json" \\
           --data @release_data.json \\
           "$CI_API_V4_URL/projects/$CI_PROJECT_ID/releases"
      echo "RELEASE_CREATED"
  dependencies:
{deps}
  needs:
{needs}
"""


def gen_sync_release_atomgit():
    """同步 GitLab Release 到 Atomgit（发行版元数据 + 产物附件）。

    push mirror 只同步 git 数据，Releases 页默认是空的；
    此 job 在 tag 流水线 release 阶段，用 Atomgit v5 API 创建/更新 Release 并上传产物。
    需要项目 CI/CD 变量 ATOMGIT_PAT（Atomgit 个人访问令牌，组织仓库写权限）。
    """
    deps = "\n".join(f"    - build_prod_{plat_job_suffix(p)}" for p in PLATFORMS)
    needs = "\n".join(f"""    - job: build_prod_{plat_job_suffix(p)}
      artifacts: true""" for p in PLATFORMS)
    return f"""sync_release_atomgit:
  stage: release
  rules:
    - if: $CI_COMMIT_TAG
  # 可选镜像同步：即便配置 ATOMGIT_PAT 后 atomgit API 抖动也不应阻断核心 Release；
  # 凭据缺失时脚本会优雅跳过（exit 0），见 scripts/sync-atomgit-release.sh。
  allow_failure: true
  # ★ 2026-09-20：alpine:3.20（Docker Hub）→ 平台共享底座 base-alpine-3.20（含 curl + jq）。
  #   注：本函数是 f-string ⇒ 变量引用须写 ${{...}}，生成物里才是 ${{...}} 的单层形式。
  image: ${{CI_SHARED_REGISTRY}}/base-alpine-3.20:latest
  before_script:
    # 底座已含 curl/jq；apk 仅作兜底（--no-cache 不刷索引，命中即秒回）
    - command -v curl >/dev/null 2>&1 && command -v jq >/dev/null 2>&1 || apk add --no-cache curl jq
  script:
    - sh scripts/sync-atomgit-release.sh
  dependencies:
{deps}
  needs:
{needs}
"""


# ============================================================
# 头部（workflow / stages / default / variables / 模板）
# ============================================================
HEADER = r'''# ============================================================
# 阶段（stage）设计 —— 遵循 GitLab CE 惯例，并按职责重新命名/归位
#
#   prepare  准备与协作自动化：MR 描述生成、合并后回写 MR 备注
#   build    构建：编译源码并打包成可分发制品
#   verify   验证：校验 build 产出的制品（质量门禁）
#   deploy   部署：按环境发布制品（dev / test / prod）
#   release  发布：创建 GitLab Release 并发布软件包
#
# 相比原配置的修正：
#   1. 原 gene_mrdesc（生成 MR 描述）被塞在 build 阶段、
#      add_mr_note（MR 备注）被塞在 deploy 阶段，语义完全不符，
#      现统一归入新增的 prepare 阶段。
#   2. 原 test 阶段下挂着 unit_test_* 作业，但本项目 CMakeLists
#      并未定义任何单元测试目标（无 gtest/catch，也没有
#      test_astro_lib_debugd），实际做的是产物校验，名不副实；
#      故更名为 verify。日后若在 CMakeLists 中加入真实单测，
#      可再拆出独立的 test 阶段。
# ============================================================
stages:
  - prepare
  - build
  - verify
  - deploy
  - release

# 防止 push 与 merge_request 触发重复流水线（GitLab 官方推荐写法）
workflow:
  # ★ 2026-09-23：显式命名流水线，直接标注「构建档」与 MR 上下文，消除
  #   「MR 源分支是 develop 却显示 test 档构建」的观感困惑。
  #   行为不变：MR 仍按【目标分支】档位构建（见 docs/BRANCH-STRATEGY.md §五），
  #   因为 MR 流水线跑在「合并结果 ref（源并入目标）」上，本质是预合并门禁——
  #   必须在合并前就用目标档验证（否则目标档只能等合并后验证，门禁更弱）。
  #   故 MR 流水线标题形如：MR !10  develop → test  [构建档=test]
  name: '$PIPELINE_NAME'
  rules:
    - if: $CI_PIPELINE_SOURCE == "merge_request_event" && $CI_MERGE_REQUEST_TARGET_BRANCH_NAME == "develop"
      variables:
        PIPELINE_NAME: 'MR !$CI_MERGE_REQUEST_IID  $CI_MERGE_REQUEST_SOURCE_BRANCH_NAME → develop  [构建档=dev]'
    - if: $CI_PIPELINE_SOURCE == "merge_request_event" && $CI_MERGE_REQUEST_TARGET_BRANCH_NAME == "test"
      variables:
        PIPELINE_NAME: 'MR !$CI_MERGE_REQUEST_IID  $CI_MERGE_REQUEST_SOURCE_BRANCH_NAME → test  [构建档=test]'
    - if: $CI_PIPELINE_SOURCE == "merge_request_event" && $CI_MERGE_REQUEST_TARGET_BRANCH_NAME == "main"
      variables:
        PIPELINE_NAME: 'MR !$CI_MERGE_REQUEST_IID  $CI_MERGE_REQUEST_SOURCE_BRANCH_NAME → main  [构建档=prod]'
    - if: $CI_PIPELINE_SOURCE == "merge_request_event"
      variables:
        PIPELINE_NAME: 'MR !$CI_MERGE_REQUEST_IID  $CI_MERGE_REQUEST_SOURCE_BRANCH_NAME → $CI_MERGE_REQUEST_TARGET_BRANCH_NAME'
    - if: $CI_COMMIT_TAG
      variables:
        PIPELINE_NAME: 'TAG $CI_COMMIT_TAG  [发布档]'
    - if: $CI_COMMIT_BRANCH && $CI_OPEN_MERGE_REQUESTS
      when: never
    # 仅文档变更时跳过整条流水线（docs/、README*、LICENSE*、NOTICE* 等纯文档），
    # 避免白跑 2h 构建矩阵（#44 教训）。源码/构建相关变更照常触发。
    # 注：changes 在分支 push 时与上一提交比对；新分支首提交 GitLab 视为全部命中→照常跑（fail-open）。
    - if: $CI_COMMIT_BRANCH == "develop"
      @@SOURCE_CHANGES@@
      variables:
        PIPELINE_NAME: '分支 develop  [构建档=dev]'
    - if: $CI_COMMIT_BRANCH == "test"
      @@SOURCE_CHANGES@@
      variables:
        PIPELINE_NAME: '分支 test  [构建档=test]'
    - if: $CI_COMMIT_BRANCH == "main"
      @@SOURCE_CHANGES@@
      variables:
        PIPELINE_NAME: '分支 main  [构建档=prod]'
    - if: $CI_COMMIT_BRANCH
      @@SOURCE_CHANGES@@
      variables:
        PIPELINE_NAME: '分支 $CI_COMMIT_BRANCH'
    - when: never

.variables_template: &variables_definition
  BUILD_DIR: "build"
  # 注：ARTIFACT_NAME/PACKAGE_NAME 已改为按平台动态生成（见各 job），
  #     不再提供全局默认值，避免与平台化命名混淆。

variables:
  <<: *variables_definition
  # SWE 为 git submodule（astroproject/swe/swisseph），job 前必须拉取
  GIT_SUBMODULE_STRATEGY: recursive

  # ---- 环境适配点（把本文件拿到其它 GitLab / runner 前必读）----
  # ① BUILDER_REGISTRY —— builder 工具链镜像仓库基址。
  #    默认 = $CI_REGISTRY_IMAGE（GitLab 预定义变量：本实例 Container Registry + 本项目路径，
  #    GitLab 注入时自动转小写）→ 任意启用了 Container Registry 的实例/项目零改动即可跑；
  #    实例未启用 Registry / 用外部 registry 时，在项目 Settings → CI/CD → Variables
  #    设 BUILDER_REGISTRY=<host:port>/<ns>/<project小写> 覆盖（无需改本文件）。
  # ② RUNNER_TAG —— job 统一选用的 runner tag（见 default.tags）。新平台无同名 tag
  #    runner 时，设项目变量 RUNNER_TAG 覆盖，或删 default.tags 段让 job 落任意可跑 runner。
  BUILDER_REGISTRY: "$CI_REGISTRY_IMAGE"
  # ③ CI_SHARED_REGISTRY —— 平台「共享镜像库」基址（跨项目复用的构建环境底座）。
  #    devops-infra/ci-images 发布 L1 base-<distro> / L2 tc-<toolchain> 分层镜像；
  #    本项目的 builder-* 本身就是 FROM base-* 派生的（见 ci-images/catalog.yml）。
  #    default / verify / deploy / release 这类「非构建」job 改用 base-* 之后：
  #      · 与 build job 共享底层 blob（registry 全局 CAS 按 sha256 去重 ⇒ 零额外物理占用）
  #      · runner 本地 if-not-present 直接命中（不再依赖 Docker Hub 的 gcc:12 / curlimages/curl）
  #    换实例 / 未建共享库时：设项目变量 CI_SHARED_REGISTRY 覆盖，或把各 image 回退公开镜像。
  CI_SHARED_REGISTRY: "$CI_REGISTRY/iyxsh/ci-images"
  RUNNER_TAG: "docker"

# ==== 本平台适配：单一共享 docker runner ====
# 原设计依赖「每台环境机一个 runner」+ 在真实 OS 上 sudo 装依赖。
# 本平台宿主机仅 16GB，无法同时跑多台环境机，故改为：
#   一台 docker runner + 镜像提供构建环境，dev/test/prod 由分支规则区分。
default:
  # ★ 2026-09-20 改造：gcc:12（Docker Hub，1.85GB，与本平台无关）→ 平台共享底座。
  #   底座已含 build-essential/cmake/pkg-config/git/curl/wget/jq/file/tar/unzip/python3，
  #   故下方 default.before_script 的「cmake 缺失才安装」整段会被直接跳过（零网络）。
  image: ${CI_SHARED_REGISTRY}/base-ubuntu-22.04:latest
  # 统一 runner 选择：所有 job 的 tags 收敛于此单点（job 级不再重复写 tags；
  # tags 支持变量展开，GitLab >= 14.1；本实例 19.2.4 ✓）
  tags:
    - $RUNNER_TAG
  before_script:
    - |
      # 尽力而为的依赖安装：
      #  - 有的镜像以 root 跑(无 sudo)，有的以普通用户跑且没有 sudo -> 无 sudo 则置空
      #  - 有的镜像没有包管理器(curlimages/curl 等) -> 跳过即可
      #  - 任何情况下都不得让 job 失败，非构建类 job 请用 before_script: [] 直接跳过
      if [ "$(id -u)" = "0" ]; then SUDO=""; else SUDO="sudo"; fi
      command -v sudo >/dev/null 2>&1 || SUDO=""
      if ! command -v cmake >/dev/null 2>&1; then
        echo "cmake 缺失，尝试安装构建工具链..."
        if command -v apt-get >/dev/null 2>&1; then
          # 加速：默认源(deb.debian.org / archive.ubuntu.com)在本网络下极慢，
          # 且每个 job 都是全新容器、都要重装一遍。改用中科大 USTC。
          # 要点：
          #  - 基础镜像无 ca-certificates，https 源会 update 失败，故统一用 http
          #  - TUNA 于 2026-09-04 起 403（http/https 均不可达），勿再回切
          #  - 源 URL 自带路径后缀(如 /ubuntu、/debian)，替换时必须一并吃掉，
          #    否则会变成 /ubuntu/ubuntu 双路径
          #  - Debian 12 / Ubuntu 24.04 是 deb822(.sources)，Ubuntu 22.04 是 .list，都要处理
          if [ "$(id -u)" = "0" ]; then
            for _f in /etc/apt/sources.list /etc/apt/sources.list.d/*.list /etc/apt/sources.list.d/*.sources; do
              [ -f "$_f" ] && sed -i \
                's|http://deb.debian.org/debian|http://mirrors.ustc.edu.cn/debian|g; s|https://deb.debian.org/debian|http://mirrors.ustc.edu.cn/debian|g; s|http://security.debian.org/debian-security|http://mirrors.ustc.edu.cn/debian-security|g; s|https://security.debian.org/debian-security|http://mirrors.ustc.edu.cn/debian-security|g; s|http://archive.ubuntu.com/ubuntu|http://mirrors.ustc.edu.cn/ubuntu|g; s|https://archive.ubuntu.com/ubuntu|http://mirrors.ustc.edu.cn/ubuntu|g; s|http://security.ubuntu.com/ubuntu|http://mirrors.ustc.edu.cn/ubuntu|g; s|https://security.ubuntu.com/ubuntu|http://mirrors.ustc.edu.cn/ubuntu|g' "$_f"
            done || true
          fi
          # DEBIAN_FRONTEND=noninteractive 消除 debconf 交互前端警告
          # （apt-utils/Dialog/Readline/TERM 未设置等噪音，CI 无交互环境）
          $SUDO apt-get update -qq && DEBIAN_FRONTEND=noninteractive $SUDO apt-get install -y -qq cmake make g++ \
            || echo "WARN: 构建工具链安装失败(权限或网络)，继续尝试"
        elif command -v apk >/dev/null 2>&1; then
          # Alpine 用 aliyun 加速（实测 2026-09-04：USTC alpine ~7KB/s 卡死、aliyun ~104KB/s；
          # 默认 dl-cdn.alpinelinux.org 慢；alpine 基础镜像自带 ca-certificates）
          if [ "$(id -u)" = "0" ]; then
            sed -i 's|dl-cdn.alpinelinux.org|mirrors.aliyun.com|g' /etc/apk/repositories 2>/dev/null || true
          fi
          $SUDO apk add --no-cache cmake make g++ \
            || echo "WARN: 构建工具链安装失败(权限或网络)，继续尝试"
        elif command -v dnf >/dev/null 2>&1; then
          # Rocky/Fedora 用 dnf。镜像选型（实测）：
          #   rocky   -> 中科大 USTC（TUNA 不镜像 Rocky；baseurl 含 $contentdir 要吃掉）
          #   fedora  -> 阿里云 aliyun（USTC/TUNA 的 fedora 缺 Everything 仓库 404；
          #              aliyun 路径无 /linux/ 层：/fedora/releases/40/...；
          #              官方 baseurl 是 download.example 占位符，替换时吃 /pub/fedora/linux）
          if [ "$(id -u)" = "0" ]; then
            sed -i 's|^mirrorlist=|#mirrorlist=|g; s|^metalink=|#metalink=|g' /etc/yum.repos.d/*.repo 2>/dev/null || true
            sed -i 's|^#baseurl=http://dl.rockylinux.org/\$contentdir|baseurl=https://mirrors.ustc.edu.cn/rocky|g; s|^#baseurl=http://download.example/pub/fedora/linux|baseurl=http://mirrors.aliyun.com/fedora|g; s|^baseurl=http://download.example/pub/fedora/linux|baseurl=http://mirrors.aliyun.com/fedora|g' /etc/yum.repos.d/*.repo 2>/dev/null || true
          fi
          $SUDO dnf install -y -q cmake make gcc-c++ \
            || echo "WARN: 构建工具链安装失败(权限或网络)，继续尝试"
        elif command -v yum >/dev/null 2>&1; then
          $SUDO yum install -y cmake make gcc-c++ \
            || echo "WARN: 构建工具链安装失败(权限或网络)，继续尝试"
        else
          echo "WARN: 未找到受支持的包管理器，跳过依赖安装"
        fi
      fi
      cmake --version || echo "WARN: 本镜像无 cmake，需要编译的 job 会失败"

# 构建作业模板
# ============================================================
# 多系统构建矩阵（由 scripts/gen-gitlab-ci.py 生成，改平台矩阵请改该脚本）
# ------------------------------------------------------------
# docker runner 运行 Linux 系镜像，原生构建的系统为：
#   ubuntu-22.04 / ubuntu-24.04 / debian-12  —— Debian 系(apt, glibc, gcc 11/13/12)
#   alpine-3.20                              —— Alpine(apk, musl libc)
#   rockylinux-9 / fedora-40                 —— RHEL 系(dnf, glibc, gcc 11/14)
# 另有两个交叉编译目标，在 docker runner 内用工具链构建（无需额外 OS runner）：
#   windows  —— MinGW-w64 交叉编译（ubuntu 镜像装 mingw-w64，产出 lib/windows/Release）
#   android  —— Android NDK 交叉编译（ubuntu 镜像装 NDK，产出 lib/android/Release，arm64-v8a）
# 产物与发布包名均带「系统-架构-档位」标识（如 astroproject-ubuntu-22.04-x86_64-prod.tar.gz、
# astroproject-ubuntu-22.04-x86_64-dev.tar.gz、astroproject-windows-x86_64-prod.tar.gz、
# astroproject-android-aarch64-prod.tar.gz），档位 = dev/test/prod 区分开发/测试/生产构建；
# 包内附 MANIFEST 说明系统名/版本/架构/libc/工具链/档位/优化档/加固/剥离/gcc/commit/构建时间，
# 用户解包即可辨识来源与所用的编译优化。
#
# FreeBSD / macOS：CMakeLists 已完整支持(PLATFORM_DIR 分支)，但无法从 Linux 交叉编译，
# 需对应 OS 的真实主机/runner（FreeBSD 机或 Mac），后续可在环境机挂 runner 扩展 —— 见 OPS-GUIDE §4.14。
# ============================================================

# ---- 构建模板：按平台 + 档位实例化（PLATFORM/BUILD_IMAGE/TIER/CMAKE_BUILD_TYPE/TIER_CFLAGS/DO_STRIP/COVERAGE 由 job variables 注入）----
# 分档编译优化：dev=Debug(-O0 -g3) / test=RelWithDebInfo(-O2 -g --coverage) / prod=Release(-O3 -DNDEBUG)+加固+fat-LTO+剥离
.build_template: &build_definition
  stage: build
  image: ${BUILD_IMAGE}
  # ---- ccache 编译缓存（2026-10-01 修正：弃用 GitLab cache: 卷） ----
  # ⚠️ 本 FreeBSD + root podman 宿主的 GitLab runner 不支持 `cache:` 卷：
  #    job 准备阶段会起「permission container」在 ocijail 下 nullfs 挂载卷的 _data 目录，
  #    该目录在 podman 卷上未生成 ⇒ 报 "source path does not exist: .../_data" 致 system failure（#530 实证）。
  #    故 ccache 持久化改用 **宿主 bind-mount** 目录 /ccache（由 runner [runners.docker] volumes 挂入），
  #    按 PLATFORM-TIER 命名空间隔离，跨流水线/commit 复用目标文件，根治全量重编。
  #    CCACHE_DIR 在下方 script 中设为 /ccache/${PLATFORM}-${TIER}，NOT ${CI_PROJECT_DIR}/.ccache。
  script:
    - |
      set -e
      export ARTIFACT_NAME="astroproject-${PLATFORM}-${ARCH}-${TIER}.tar.gz"
      echo ">>> [build:${TIER}] platform=${PLATFORM} os=${OS_NAME} ${OS_VERSION} arch=${ARCH} libc=${LIBC} cross=${CROSS}"
      echo ">>> build_type=${CMAKE_BUILD_TYPE} cflags_base='${TIER_CFLAGS}' strip=${DO_STRIP} coverage=${COVERAGE}"

      # ---- 交叉编译工具链（按需安装并注入 cmake 参数）----
      EXTRA_CMAKE=""
      if [ "${CROSS}" = "mingw" ]; then
        # ★ 2026-09-20：builder-windows 镜像已预装 mingw-w64(posix) 且已切好 alternative
        #   ⇒ 命中时整段 apt 跳过（实测原先每 job 白跑 8.0s 的 update+install）。
        #   未预装（换镜像/换平台）时回退现场安装，可移植性不丢。
        if command -v x86_64-w64-mingw32-g++ >/dev/null 2>&1; then
          echo ">>> MinGW-w64 已在镜像内，跳过现场安装"
        else
          echo ">>> 镜像无 MinGW-w64，现场安装 (x86_64-w64-mingw32, posix 线程模型)"
          $SUDO apt-get update -qq
          DEBIAN_FRONTEND=noninteractive $SUDO apt-get install -y -qq mingw-w64 g++-mingw-w64-x86-64-posix
        fi
        # ★ 必须锁定 posix 线程模型：date 库用 std::once_flag/std::call_once 做惰性初始化，
        #   libstdc++ 只在 posix 线程模型下提供它们；win32 模型下 <mutex> 是空壳，会报
        #   "'once_flag' in namespace 'std' does not name a type"（pipeline #101 实测）。
        #   Debian/Ubuntu 的 mingw-w64 默认 alternative 指向 win32（priority 60 > posix 30），
        #   故此处显式 set，不依赖发行版默认值，防止镜像升级后静默回归。
        if [ -x /usr/bin/x86_64-w64-mingw32-g++-posix ]; then
          $SUDO update-alternatives --set x86_64-w64-mingw32-g++ /usr/bin/x86_64-w64-mingw32-g++-posix
          $SUDO update-alternatives --set x86_64-w64-mingw32-gcc /usr/bin/x86_64-w64-mingw32-gcc-posix
        fi
        x86_64-w64-mingw32-g++ -v 2>&1 | grep -i "Thread model" || true
        if x86_64-w64-mingw32-g++ -v 2>&1 | grep -qi "Thread model: win32"; then
          echo "FAIL: MinGW 线程模型为 win32 —— libstdc++ 无 std::once_flag，date 库无法编译"; exit 1
        fi
        export CC=x86_64-w64-mingw32-gcc
        export CXX=x86_64-w64-mingw32-g++
        # 必须显式声明目标系统，否则 CMake 按宿主(Linux)判定 → WIN32=FALSE → PLATFORM_DIR=linux
        # （android 分支靠 toolchain 文件内声明 CMAKE_SYSTEM_NAME，故无需此处设置）
        EXTRA_CMAKE="-DCMAKE_SYSTEM_NAME=Windows"
      elif [ "${CROSS}" = "android" ]; then
        echo ">>> 配置 Android NDK toolchain (arm64-v8a, API24)"
        NDK_VER=r25b
        # NDK 压缩包约 600MB，而每个 job 都是全新容器 —— 逐次重下是最慢的一环。
        # 优化：优先复用 runner 宿主预置的 NDK（config.toml 挂 /opt/ci-cache 卷）；
        #       未预置时回退下载，保证换 runner/新环境仍可跑（可移植性不丢）。
        NDK_HOST="/opt/ci-cache/ndk/android-ndk-${NDK_VER}"
        if [ -x "${NDK_HOST}/toolchains/llvm/prebuilt/linux-x86_64/bin/clang" ]; then
          echo ">>> 命中 runner 宿主 NDK 缓存: ${NDK_HOST}"
          export ANDROID_NDK_HOME="${NDK_HOST}"
        else
          echo ">>> 宿主无 NDK 缓存，回退下载 r25b（约 600MB，仅首次）"
          # ★ 2026-09-20：wget/unzip 只在回退路径才需要（底座已预装两者）
          #   ⇒ 命中宿主缓存时整段零网络（原先无条件 apt update+install，每 job 白跑数秒）。
          if ! command -v wget >/dev/null 2>&1 || ! command -v unzip >/dev/null 2>&1; then
            $SUDO apt-get update -qq
            DEBIAN_FRONTEND=noninteractive $SUDO apt-get install -y -qq wget unzip
          fi
          export ANDROID_NDK_HOME="/opt/android-ndk-${NDK_VER}"
          # 下载源优先级：腾讯云镜像(国内直连，实测 200) -> 官方 dl.google.com。
          # 注意官方域名在本网络下**只解析到 AAAA(IPv6)**，而容器无 IPv6 路由 —— 依赖
          # runner config 的 dns=["223.5.5.5","114.114.114.114"] 才能拿到 A 记录（见 OPS-GUIDE §4.9b）。
          wget -q "https://mirrors.cloud.tencent.com/AndroidSDK/android-ndk-${NDK_VER}-linux.zip" -O /tmp/ndk.zip \
            || wget -q "https://dl.google.com/android/repository/android-ndk-${NDK_VER}-linux.zip" -O /tmp/ndk.zip
          unzip -q /tmp/ndk.zip -d /opt
          rm -f /tmp/ndk.zip
        fi
        export CC=${ANDROID_NDK_HOME}/toolchains/llvm/prebuilt/linux-x86_64/bin/clang
        export CXX=${ANDROID_NDK_HOME}/toolchains/llvm/prebuilt/linux-x86_64/bin/clang++
        EXTRA_CMAKE="-DCMAKE_TOOLCHAIN_FILE=${ANDROID_NDK_HOME}/build/cmake/android.toolchain.cmake -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-24"
      fi

      # ---- 分档编译优化：基于 TIER_CFLAGS + 档位开关，组装编译/链接标志 ----
      # dev : 零优化+完整调试符号（TIER_CFLAGS 已含 -O0 -g3）
      # test: 优化+调试符号+覆盖率插桩（TIER_CFLAGS 已含 --coverage）
      # prod: 最高优化；原生 ELF 追加加固(-fstack-protector-strong/_FORTIFY_SOURCE/PIE)+fat-LTO+relro；交叉仅 -O3+剥离
      EFF_CFLAGS="${TIER_CFLAGS}"
      EFF_LDFLAGS=""
      if [ "${COVERAGE}" = "yes" ]; then
        EFF_LDFLAGS="${EFF_LDFLAGS} --coverage"
      fi
      if [ "${DO_STRIP}" = "yes" ]; then
        if [ -z "${CROSS}" ]; then
          # 原生 ELF：安全加固 + fat-LTO（消费者可选 LTO，且未开 -flto 也能正常链接）
          # -ffat-lto-objects：同时产出 LTO 字节码与普通目标文件，
          #   避免下游链接方未用 -flto 时因只剩 LTO 字节码而链接失败（分布式静态库关键坑）
          EFF_CFLAGS="${EFF_CFLAGS} -ffat-lto-objects -D_FORTIFY_SOURCE=2 -fstack-protector-strong -fPIE"
          EFF_LDFLAGS="${EFF_LDFLAGS} -ffat-lto-objects -Wl,-z,relro,-z,now"
        fi
        # 交叉编译：仅 -O3(已含) + 剥离，避免 LTO 对下游链接造成不确定性
      fi
      HARDENING="no"; [ "${DO_STRIP}" = "yes" ] && [ -z "${CROSS}" ] && HARDENING="yes"
      SANITIZE="none"; [ "${COVERAGE}" = "yes" ] && SANITIZE="coverage"
      echo ">>> 生效编译标志: ${EFF_CFLAGS}"
      echo ">>> 生效链接标志: ${EFF_LDFLAGS}"

      # ---- ccache 引导（2026-09-30）：镜像已含则零开销；缺失则尽力安装，失败退化为全量编译 ----
      # ★ apt 须带 -o APT::Cache-Limit：builder 镜像源为 USTC 全量索引，默认 25MB MMap 会
      #   "Dynamic MMap ran out of room"（pipeline #521 实测）导致 install 静默失败。
      if ! command -v ccache >/dev/null 2>&1; then
        if command -v apt-get >/dev/null 2>&1; then
          # ★ apt 须带 -o APT::Cache-Start（非 Cache-Limit）：USTC 全量索引装不下默认 25MB
          #   初始 mmap ⇒ "Dynamic MMap ran out of room"（pipeline #522 实测，Cache-Limit 无效）；
          #   Cache-Start=128MB 给足初始空间，Cache-Limit=512MB 作上限。
          $SUDO apt-get -o APT::Cache-Start=134217728 -o APT::Cache-Limit=536870912 update -qq \
            && DEBIAN_FRONTEND=noninteractive $SUDO apt-get -o APT::Cache-Start=134217728 -o APT::Cache-Limit=536870912 install -y -qq --no-install-recommends ccache || true
        elif command -v apk >/dev/null 2>&1; then
          $SUDO apk add --no-cache ccache || true
        elif command -v dnf >/dev/null 2>&1; then
          $SUDO dnf install -y -q ccache || true
        elif command -v yum >/dev/null 2>&1; then
          $SUDO yum install -y -q ccache || true
        elif command -v pkg >/dev/null 2>&1; then
          $SUDO pkg install -y -q ccache || true
        fi
      fi
      if command -v ccache >/dev/null 2>&1; then
        # ★ E92(2026-10-01) ccache 增强 + FreeBSD 适配：
        #   - CCACHE_DIR=/ccache/${PLATFORM}-${TIER}：宿主 bind-mount（runner volumes 挂入），跨 job 持久；
        #     不用 ${CI_PROJECT_DIR}/.ccache（GitLab cache: 卷在 FreeBSD podman 不可用，见上方模板注释）。
        #   - CCACHE_BASEDIR：把绝对路径相对化，checkout 路径变化(换 runner/流水号)也不失效；
        #   - CCACHE_COMPILERCHECK=content：按编译器二进制内容而非 mtime 判有效性，镜像重建后仍命中；
        #   - CCACHE_MAXSIZE：单命名空间上限 512M（按平台-档位隔离，避免单目录撑爆）。
        export CCACHE_DIR="/ccache/${PLATFORM}-${TIER}"
        export CCACHE_BASEDIR="${CI_PROJECT_DIR}"
        export CCACHE_COMPILERCHECK=content
        export CCACHE_MAXSIZE=512M
        ccache --max-size 512M >/dev/null 2>&1 || true
        ccache --zero-stats >/dev/null 2>&1 || true
        EXTRA_CMAKE="${EXTRA_CMAKE} -DCMAKE_C_COMPILER_LAUNCHER=ccache -DCMAKE_CXX_COMPILER_LAUNCHER=ccache"
        echo ">>> ccache 已启用 (${CCACHE_DIR}; BASEDIR=${CCACHE_BASEDIR}; MAXSIZE=${CCACHE_MAXSIZE})"
      else
        echo "WARN: ccache 不可用，本次退化为全量编译"
      fi

      mkdir -p astroproject/${BUILD_DIR}
      cd astroproject/${BUILD_DIR}
      cmake ../ \
        -DCMAKE_BUILD_TYPE=${CMAKE_BUILD_TYPE} \
        -DCMAKE_C_FLAGS="${EFF_CFLAGS}" \
        -DCMAKE_CXX_FLAGS="${EFF_CFLAGS}" \
        -DCMAKE_EXE_LINKER_FLAGS="${EFF_LDFLAGS}" \
        -DCMAKE_SHARED_LINKER_FLAGS="${EFF_LDFLAGS}" \
        ${EXTRA_CMAKE}
      # 并行构建（提速，其他相关优化之一）
      cmake --build . --parallel "$(nproc 2>/dev/null || echo 2)"
      # ccache 命中率回报（观察缓存有效性；独立 if 防 set -e 误杀）
      if command -v ccache >/dev/null 2>&1; then echo ">>> ccache 统计:"; ccache --show-stats || true; fi

      # 打包：CMakeLists 按构建类型输出到 lib/${LIB_DIR}/<Debug|Release>
      case "${CMAKE_BUILD_TYPE}" in
        Debug) OUT_SUBDIR=Debug ;;
        *)     OUT_SUBDIR=Release ;;
      esac
      mkdir -p pkg/lib pkg/include pkg/ephe pkg/tz pkg/atlas
      # 静态库实际输出目录随 CMAKE_BUILD_TYPE 变化（Debug/Release/RelWithDebInfo 或扁平），
      # 不假设固定子目录，用 find 兜底拷贝所有 .a（修复 test 档 RelWithDebInfo 找不到 *.a 的失败）
      find ../lib/${LIB_DIR} -name '*.a' -exec cp {} pkg/lib/ \;
      test "$(ls -A pkg/lib 2>/dev/null)" || { echo "FAIL: 未找到任何静态库(.a)于 lib/${LIB_DIR}"; exit 1; }
      cp -r ../include/. pkg/include/
      # ★ 星历数据随包发布（DE431 文件制，2.1MB / 覆盖 1800-2399 CE）
      #   库本身内置 Moshier 回退，但精度差 ~500 倍（外行星 ~2"）。集成方取
      #   包内 ephe/ 交给 swe_set_ephe_path() 即可达业界标杆 0.001"。
      if [ -d ../data/ephe ]; then
        cp -r ../data/ephe/. pkg/ephe/
        echo "星历数据: $(ls pkg/ephe | wc -l) 个文件 / $(du -sh pkg/ephe | cut -f1)"
      else
        echo "警告: 源码树缺少 data/ephe，制品将不含星历数据（运行时回退 Moshier 档）"
      fi
      # ★ IANA 历史时区数据随包发布（tzdata 源文本，~1MB，覆盖 1800-2399 CE）
      #   date 库以 USE_OS_TZDB=0 编译 ⇒ 运行时解析该目录内的 IANA 源文本，
      #   三端（Windows/Linux/容器）共用同一份数据，保证历史时区换算可复现。
      #   集成方取包内 tz/ 调用 astro::InitTimeZoneData()（或设 SE_TZDATA 环境
      #   变量）即可；缺失时 --geozone/--autozone 会回退纯 LMT（=经度/15）。
      if [ -d ../data/tz ]; then
        cp -r ../data/tz/. pkg/tz/
        echo "时区数据: $(ls pkg/tz | wc -l) 个文件 / $(du -sh pkg/tz | cut -f1)"
      else
        echo "警告: 源码树缺少 data/tz，制品将不含 IANA 时区数据（历史时区回退 LMT）"
      fi
      # ★ 城市 Atlas 随包发布（26707 城市点 + 318 区域名，~780KB）
      #   集成方取包内 atlas/ 交给 astro::LoadAtlas()（或设 ASTRO_ATLAS_DIR
      #   环境变量指向该目录）即可。缺失时 --city/--autocity 无结果、
      #   --geozone 坐标分支退化到 zone1970.tab 的 403 个代表点（会把北京挑成平壤 UTC+9）。
      if [ -d ../data/atlas ]; then
        cp -r ../data/atlas/. pkg/atlas/
        echo "城市数据: $(ls pkg/atlas | wc -l) 个文件 / $(du -sh pkg/atlas | cut -f1)"
      else
        echo "警告: 源码树缺少 data/atlas，制品将不含城市 Atlas（--city 退化无结果）"
      fi


      # prod：剥离调试符号（保留符号表，供链接用），减小体积
      if [ "${DO_STRIP}" = "yes" ]; then
        echo ">>> 剥离调试符号 (strip --strip-debug)"
        find pkg/lib -name '*.a' -exec strip --strip-debug {} +
      fi

      # 生成 MANIFEST：用户解包即知系统/版本/架构/libc/工具链/优化档/来源
      {
        echo "PROJECT=astroproject"
        echo "PLATFORM=${PLATFORM}"
        echo "OS_NAME=${OS_NAME}"
        echo "OS_VERSION=${OS_VERSION}"
        echo "ARCH=${ARCH}"
        if [ -z "${LIBC}" ]; then
          if [ -f /etc/alpine-release ]; then LIBC=musl; else LIBC=glibc; fi
        fi
        echo "LIBC=${LIBC}"
        echo "TOOLCHAIN=${CROSS:-native}"
        echo "CHANNEL=${TIER}"
        echo "ENVIRONMENT=${ENVIRONMENT}"
        echo "BUILD_TYPE=${CMAKE_BUILD_TYPE}"
        echo "OPT_FLAGS=${EFF_CFLAGS}"
        echo "LINK_FLAGS=${EFF_LDFLAGS}"
        echo "COVERAGE=${COVERAGE}"
        echo "SANITIZE=${SANITIZE}"
        echo "HARDENING=${HARDENING}"
        echo "STRIPPED=${DO_STRIP}"
        echo "EPHE=$(ls pkg/ephe 2>/dev/null | tr '\n' ' ')"
        echo "TZ=$(ls pkg/tz 2>/dev/null | tr '\n' ' ')"
        if [ -f pkg/tz/version ]; then echo "TZDATA_VERSION=$(cat pkg/tz/version)"; fi
        echo "ATLAS=$(ls pkg/atlas 2>/dev/null | tr '\n' ' ')"
        if [ -f pkg/atlas/version ]; then echo "ATLAS_VERSION=$(cat pkg/atlas/version)"; fi
        echo "GCC=$(${CC:-gcc} --version | head -1 | grep -oE '[0-9]+\.[0-9]+\.[0-9]+' | head -1)"
        echo "COMMIT=${CI_COMMIT_SHORT_SHA}"
        echo "REF=${CI_COMMIT_REF_NAME}"
        echo "BUILD_DATE=$(date -u +%Y-%m-%dT%H:%M:%SZ)"
      } > pkg/MANIFEST
      tar -czvf ${ARTIFACT_NAME} -C pkg lib include ephe tz atlas MANIFEST
      ls -l ${ARTIFACT_NAME}
      # 清单(先写文件再 head，避免 tar|head 的 SIGPIPE 被 pipefail 判失败)
      echo "打包内容清单(前 20 项):"
      tar -tzf ${ARTIFACT_NAME} > /tmp/_pkg_list.txt
      head -20 /tmp/_pkg_list.txt
      echo "包内文件总数: $(wc -l < /tmp/_pkg_list.txt)"
      # 回显 MANIFEST
      echo "--- MANIFEST ---"
      tar -xzf ${ARTIFACT_NAME} -O MANIFEST
  artifacts:
    paths:
      - astroproject/${BUILD_DIR}/astroproject-*.tar.gz
    expire_in: 1 week
    name: "astroproject-${PLATFORM}-${TIER}-${CI_COMMIT_REF_NAME}-${CI_COMMIT_SHORT_SHA}"

# ---- 验证模板（质量门禁，按平台校验制品 + MANIFEST）----
.verify_template: &verify_definition
  stage: verify
  # ★ 2026-09-20：gcc:12（1.85GB，Docker Hub）→ 平台共享底座。
  #   verify 只用到 tar/ar/find/grep/ls/wc/basename + glibc（覆盖率二进制），底座全有；
  #   且与 build job 共享底层 blob，runner 本地直接命中（零拉取）。
  image: ${CI_SHARED_REGISTRY}/base-ubuntu-22.04:latest
  before_script: []   # 仅校验制品，不需要 cmake
  script:
    - |
      set -e
      ARTIFACT=$(ls astroproject/${BUILD_DIR}/astroproject-${PLATFORM}-${ARCH}-${TIER}.tar.gz 2>/dev/null | head -1)
      echo "== 校验 build 阶段产出(${PLATFORM} / tier=${TIER}) =="
      test -n "$ARTIFACT" || { echo "FAIL: 未找到 ${PLATFORM} 平台制品 (期望 astroproject-${PLATFORM}-${ARCH}-${TIER}.tar.gz)"; exit 1; }
      ls -l "$ARTIFACT"

      rm -rf _verify && mkdir -p _verify
      tar -xzf "$ARTIFACT" -C _verify

      # 1) MANIFEST 必须存在且平台/档位标识正确
      MF=$(find _verify -name MANIFEST | head -1)
      test -n "$MF" || { echo "FAIL: 制品缺少 MANIFEST"; exit 1; }
      grep -q "PLATFORM=${PLATFORM}" "$MF" || { echo "FAIL: MANIFEST 平台标识不符"; cat "$MF"; exit 1; }
      grep -q "CHANNEL=${TIER}" "$MF" || { echo "FAIL: MANIFEST 档位(CHANNEL)不符，期望 ${TIER}"; cat "$MF"; exit 1; }
      echo "MANIFEST: $(cat "$MF" | tr '\n' ';')"

      # 2) 必须包含静态库，且非空
      LIB=$(find _verify -name '*.a' | head -1)
      test -n "$LIB" || { echo "FAIL: 制品中没有静态库(.a)"; exit 1; }
      OBJCNT=$(ar t "$LIB" | wc -l)
      echo "静态库: $LIB  目标文件数: $OBJCNT"
      test "$OBJCNT" -gt 0 || { echo "FAIL: 静态库为空"; exit 1; }

      # 3) 必须包含公开头文件
      HDR=$(find _verify -name 'astrolog_lib.h' | head -1)
      test -n "$HDR" || { echo "FAIL: 制品缺少公开头文件 astrolog_lib.h"; exit 1; }
      echo "头文件: $HDR"

      # 3b) 必须包含星历数据（.se1）——缺失时 SWE 会静默回退 Moshier 档，
      #     精度从 0.001" 掉到外行星 ~2"（2026-09-15 起金样与默认档均为 DE431）
      SE1=$(find _verify -name '*.se1' | head -1)
      test -n "$SE1" || { echo "FAIL: 制品缺少星历数据文件(*.se1)"; exit 1; }
      echo "星历: $(find _verify -name '*.se1' | wc -l) 个 .se1，示例 $(basename "$SE1")"

      # 3c) 必须包含 IANA 历史时区数据（源文本）——缺失时 --geozone/--autozone
      #     只能回退纯 LMT（=经度/15），1900 年前盘会错、历史 DST 全丢。
      ZONETAB=$(find _verify -name 'zone1970.tab' | head -1)
      test -n "$ZONETAB" || { echo "FAIL: 制品缺少 IANA 时区数据(data/tz/zone1970.tab)"; exit 1; }
      echo "时区: $(find _verify -path '*/tz/*' -type f | wc -l) 个文件，示例 $(basename "$ZONETAB")"

      # 3d) 必须包含城市 Atlas（golden 原版内建表抽取）——缺失时 --city/--autocity
      #     无结果，且 --geozone 坐标分支退回 403 代表点（可能挑错邻国时区）。
      ATLASF=$(find _verify -name 'atlas.txt' | head -1)
      test -n "$ATLASF" || { echo "FAIL: 制品缺少城市 Atlas 数据(data/atlas/atlas.txt)"; exit 1; }
      RECF=$(find _verify -name 'regions.txt' | head -1)
      test -n "$RECF" || { echo "FAIL: 制品缺少城市 Atlas 区域名表(data/atlas/regions.txt)"; exit 1; }
      echo "城市: $(find _verify -path '*/atlas/*' -type f | wc -l) 个文件，示例 $(basename "$ATLASF")"

      # 4) 覆盖率/单测：CMakeLists 未定义则跳过（非错误）
      COVBIN=$(find _verify -name 'test_astro_lib_coverage' | head -1)
      if [ -n "$COVBIN" ]; then
        echo "发现覆盖率测试程序，执行中..."
        "$COVBIN"
      else
        echo "注: 项目 CMakeLists 未定义覆盖率/单测目标，跳过（非错误）"
      fi

      echo "VERIFY PASSED (${PLATFORM})"
  allow_failure: false   # 质量门禁，不允许静默失败

# 部署作业模板
.deploy_template: &deploy_definition
  stage: deploy
  # ★ 2026-09-20：curlimages/curl:latest（Docker Hub）→ 平台共享底座（含 curl + ca-certificates）。
  image: ${CI_SHARED_REGISTRY}/base-ubuntu-22.04:latest
  before_script: []   # 发布产物不需要构建工具链
  script:
    - |
      set -e
      export ARTIFACT_NAME="astroproject-${PLATFORM}-${ARCH}-${TIER}.tar.gz"
      # 适配说明：docker executor 的容器是临时的，原设计"解压到 runner 本机 $HOME"
      # 在容器里没有意义（job 结束即销毁）。改为发布到 GitLab Generic Package
      # Registry 做持久化保存；包名带系统标识（astroproject-ubuntu-22.04 等），
      # 文件名带档位(-dev/-test/-prod)，用户可在 Packages 页面按系统/版本/档位辨识下载。
      ARTIFACT="astroproject/${BUILD_DIR}/${ARTIFACT_NAME}"
      test -f "$ARTIFACT" || { echo "FAIL: 未找到制品 $ARTIFACT"; exit 1; }
      # 版本：tag 触发用 tag 本身（如 v0.2.0），否则用 环境前缀-短SHA（development-/testing-/production-）
      PACKAGE_VERSION="${CI_COMMIT_TAG:-${ENVIRONMENT}-${CI_COMMIT_SHORT_SHA}}"
      echo "Publishing ${PLATFORM} (${TIER}) -> packages/generic/${PACKAGE_NAME}/${PACKAGE_VERSION}/${ARTIFACT_NAME}"
      curl --fail --silent --show-error \
        --header "JOB-TOKEN: ${CI_JOB_TOKEN}" \
        --upload-file "$ARTIFACT" \
        "${CI_API_V4_URL}/projects/${CI_PROJECT_ID}/packages/generic/${PACKAGE_NAME}/${PACKAGE_VERSION}/${ARTIFACT_NAME}"
      echo "Published OK: ${ARTIFACT_NAME}"
  # 注：GitLab 19.2 有 bug —— deploy 阶段 job 带 environment 会导致 script 校验失败，
  #     故本平台统一不在 deploy job 上使用 environment 关键字。
'''

BODY_PREPARE = r'''
# ============================================================
# ============================================================
# 代码护栏（prepare 阶段 · E112/G1）
# ------------------------------------------------------------
# 定位：**结构治理的机械判据**。E112 诊断出既有方案稿（功能移植 §0–§6 +
# 重复实现 §1.4）未覆盖「实现面堆积」维度—— src/astrolog.cpp 6194 行，
# 比其余全部 core 模块（约 4400 行）加起来还多 40%。
#
# 为什么放 prepare：护栏不依赖构建，秒级反馈；而 build 阶段是分钟级矩阵。
# 失衡要「立刻可见」，否则等构建跑完才发现新文件又超限了。
#
# 为什么用 --ci 模式：WARN 不阻断。astrolog.cpp 6194 行是**已知待治理项**
# （G3 剥离 facade/ 后才会拆开），现在就FAIL 会让所有分支 CI 变红、等于阻断
# 开发。FAIL 档仍然生效 —— 防止**新**文件超 2500 行。
#
# 纯离线：护栏不读环境变量、不调 GitLab API、不需要凭据。
# ============================================================
code_guardrails:
  stage: prepare
  image: ${CI_SHARED_REGISTRY}/base-ubuntu-22.04:latest
  script:
    - 'echo "=== 代码规模护栏 ==="'
    - python3 scripts/tools/check_code_scale.py --ci
    - 'echo ""'
    - 'echo "=== 分层依赖护栏 ==="'
    - python3 scripts/tools/check_layering.py --ci
    - 'echo ""'
    - 'echo "=== domain 唯一入口护栏（E114 G2a）==="'
    - python3 scripts/tools/check_domain_gate.py --ci
    - 'echo ""'
    - 'echo "护栏完成（FAIL 会阻断；WARN 仅提示，详见 docs/RE-ARCHITECTURE-PLAN.md §7.5/§7.9）"'
  rules:
    # 全分支 + MR 都跑：护栏的价值在于「立刻发现失衡」
    - if: $CI_PIPELINE_SOURCE == "push"
    - if: $CI_PIPELINE_SOURCE == "merge_request_event"
    - if: $CI_PIPELINE_SOURCE == "schedule"
  allow_failure: false

# 协作自动化（prepare 阶段）
# ============================================================
gene_mrdesc:
  stage: prepare   # 原为 build，语义不符：这是协作自动化，不是构建
  # ★ 2026-09-20：curlimages/curl:latest → 平台共享底座（已含 jq + bash + curl）
  image: ${CI_SHARED_REGISTRY}/base-ubuntu-22.04:latest
  before_script:
    - 'echo "Current directory: $(pwd)"'
    - 'echo "HOME directory: $HOME"'
    - 'echo "CI_PROJECT_DIR: $CI_PROJECT_DIR"'
    - 'echo "Checking and installing required tools..."'
    - if ! command -v jq &> /dev/null; then echo "jq not found, attempting to install..."; if command -v apk &> /dev/null; then apk add --no-cache jq; elif command -v apt-get &> /dev/null; then apt-get update && apt-get install -y jq; elif command -v yum &> /dev/null; then yum install -y jq; elif command -v dnf &> /dev/null; then dnf install -y jq; elif command -v pkg &> /dev/null; then pkg install -y jq; elif command -v zypper &> /dev/null; then zypper install -y jq; else echo "Package manager not found. Please install jq manually."; exit 1; fi; else echo "jq is already installed"; jq --version; fi
    - if ! command -v bash &> /dev/null; then echo "bash not found, attempting to install..."; if command -v apk &> /dev/null; then apk add --no-cache bash; elif command -v apt-get &> /dev/null; then apt-get update && apt-get install -y bash; elif command -v yum &> /dev/null; then yum install -y bash; elif command -v dnf &> /dev/null; then dnf install -y bash; elif command -v pkg &> /dev/null; then pkg install -y bash; elif command -v zypper &> /dev/null; then zypper install -y bash; else echo "Package manager not found. Please install bash manually."; exit 1; fi; else echo "bash is already installed"; bash --version; fi
  script:
    - 'echo "正在为合并请求生成描述内容..."'
    - pwd
    - ls -la
    - ls -la scripts/
    - PROJECT_DIR="$CI_PROJECT_DIR"
    - 'echo "Project directory: $PROJECT_DIR"'
    - chmod +x "$PROJECT_DIR/scripts/generate_mr_description.sh"
    - chmod +x "$PROJECT_DIR/scripts/add_mr_note.sh"
    - bash "$PROJECT_DIR/scripts/generate_mr_description.sh"
  rules:
    - if: $CI_PIPELINE_SOURCE == "merge_request_event"
  variables:
    GITLAB_TOKEN: $PERSONAL_ACCESS_TOKEN

# 当点击合并，合并代码成功后会提交到目标分支，触发deploy 作业，并添加注释
add_mr_note:
  stage: prepare   # 原为 deploy，语义不符：这是 MR 通知，不是部署
  script:
    - 'echo "正在为合并请求添加注释..."'
    - 'echo "Project directory: $CI_PROJECT_DIR"'
    # ★ 2026-09-23：移除脆弱的「内联解析提交信息取 MR IID」逻辑。
    #   该逻辑在 merge 提交信息不含 "See merge request" 时（例如通过 API 指定
    #   了自定义合并信息）会因 runner 的 `set -eo pipefail` 直接 exit 1，
    #   造成作业变红 + 注释丢失（流水线仅靠 allow_failure 变绿，属掩盖）。
    #   现改为由脚本自身按提交 API 反查 MR（commits/:sha/merge_requests），
    #   并以提交信息解析作回退；解析不到时优雅跳过，脚本恒 exit 0。
    - chmod +x "$CI_PROJECT_DIR/scripts/add_mr_note.sh"
    - bash "$CI_PROJECT_DIR/scripts/add_mr_note.sh"
  rules:
    - if: $CI_PIPELINE_SOURCE == "push" && $CI_COMMIT_BRANCH == "develop" && $CI_COMMIT_MESSAGE =~ /^Merge branch.*/
    - if: $CI_PIPELINE_SOURCE == "push" && $CI_COMMIT_BRANCH == "test" && $CI_COMMIT_MESSAGE =~ /^Merge branch.*/
    - if: $CI_PIPELINE_SOURCE == "push" && $CI_COMMIT_BRANCH == "main" && $CI_COMMIT_MESSAGE =~ /^Merge branch.*/
  # 这是「合并后发通知注释」的非关键作业，绝不允许阻塞合并/流水线。
  # 原 bug：脚本 add_mr_note.sh 仅认 PERSONAL_ACCESS_TOKEN，而本作业只导出了 GITLAB_TOKEN，
  # 导致脚本自身守卫失败使 main 分支流水线变红。这里两处一起修正：
  #   1) 直接导出 PERSONAL_ACCESS_TOKEN（与脚本期望一致）；
  #   2) allow_failure，即便令牌缺失/API 异常也只记为告警，不阻断闭环。
  allow_failure: true
  variables:
    PERSONAL_ACCESS_TOKEN: $PERSONAL_ACCESS_TOKEN

# ============================================================
# 开发环境（develop 分支）—— 全系统矩阵
# ============================================================
'''


def gen_tag_guard():
    """tag 守卫：仅允许从 main 分支打 tag（用户铁律：tag 只能使用 main 主分支）。

    GitLab 原生不支持「tag 必须来自某分支」——tag 只指向 commit，与分支无固有绑定。
    业界两条可行路径：① server-side pre-receive hook（需登 GitLab 宿主机，硬阻止最严）；
    ② 本方案 CI 守卫——在 tag 流水线最早阶段(.pre)用 GitLab API 核查 tagged commit
    是否落在 main 分支历史内，否则流水线失败（软阻止 + 可追溯）。配合 Protected Tags
    （仅 Maintainer 可建）形成「谁能动 + 从哪切」双层约束。校验逻辑见 scripts/tag_main_guard.sh。
    """
    return r'''# ============================================================
# tag 守卫（用户铁律：tag 只能从 main 主分支切出）
# 实际校验逻辑见 scripts/tag_main_guard.sh（避免生成器内嵌复杂 shell 转义）。
# ============================================================
tag_main_guard:
  stage: .pre
  image: ${CI_SHARED_REGISTRY}/base-ubuntu-22.04:latest
  before_script: []
  rules:
    - if: $CI_COMMIT_TAG
  # 守卫是安全门禁，必须硬失败（绝不放 allow_failure），坚决拦截非 main 来源的 tag。
  # JiHu 19.3.1 的 CI_JOB_TOKEN(JOB-TOKEN) 无权访问 /repository/commits/:sha/refs
  # （返回 404），故注入 PERSONAL_ACCESS_TOKEN(PRIVATE-TOKEN) 供脚本优先使用。
  variables:
    PERSONAL_ACCESS_TOKEN: $PERSONAL_ACCESS_TOKEN
  script:
    - bash scripts/tag_main_guard.sh
'''


def main():
    # NOTE: HEADER 里占位符自带 YAML 缩进（6 空格），故连缩进一起替换，
    #       否则注入块首行会被叠加成 12 空格 → YAML 非法。
    header = HEADER.replace("      @@SOURCE_CHANGES@@", changes_block("      "))
    if "@@SOURCE_CHANGES@@" in header:
        raise SystemExit("ERROR: HEADER 中仍有未替换的 @@SOURCE_CHANGES@@ 占位符（缩进不匹配？）")
    parts = [header, BODY_PREPARE]
    parts.append(gen_build_jobs())
    parts.append("\n# ============================================================\n# 验证（质量门禁）—— 全系统矩阵\n# ============================================================\n")
    parts.append(gen_verify_jobs())
    parts.append("\n# ============================================================\n# 金样数值对拍（CLI → diff golden，P0.4）\n# ============================================================\n")
    parts.append(gen_golden_diff_jobs())
    parts.append("\n# ============================================================\n# 部署（按环境发布）—— 全系统矩阵\n# ============================================================\n")
    parts.append(gen_deploy_jobs())
    parts.append("\n# ============================================================\n# 创建 Release（tag 时触发）：assets 挂全部系统平台产物链接\n# ============================================================\n")
    parts.append(gen_create_release())
    parts.append("\n# ============================================================\n# 同步 Release 到 Atomgit（tag 时触发）：发行版元数据 + 产物附件\n# ============================================================\n")
    parts.append(gen_sync_release_atomgit())
    parts.append("\n# ============================================================\n# 发布到 Package Registry（tag 时触发，按系统分 job，版本带系统）\n# ============================================================\n")
    parts.append(gen_publish_jobs())
    parts.append("\n# ============================================================\n# tag 守卫（仅允许从 main 切 tag）—— 见 gen_tag_guard()\n# ============================================================\n")
    parts.append(gen_tag_guard())

    out = "\n".join(parts)
    dst = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), ".gitlab-ci.yml")
    with io.open(dst, "w", encoding="utf-8", newline="\n") as f:
        f.write(out)
    print(f"GENERATED: {dst} ({len(out.splitlines())} lines, {len(PLATFORMS)} platforms x {len(ENVS)} envs)")


if __name__ == "__main__":
    main()
