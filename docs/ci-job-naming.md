# CI Job 命名规范（GitLab 流水线迷你图防换行）

> 关联脚本：`scripts/gen-gitlab-ci.py`（`.gitlab-ci.yml` 由此生成，**禁止手改产物**）
> 变更范围：仅 GitLab 的 `.gitlab-ci.yml`（经生成器重命名 job key）；CNB 的 `.cnb.yml`
> **经实测无需改造**（最长名 15 字符，结构性不触发换行），见 §6.1。

## 1. 问题现象

在 GitLab 流水线视图里点开某次成功流水线的「绿色成功圆圈」按钮时，job 名称若超过
约 **23 个字符**，会在迷你图（mini graph）中**强制换行**，导致：

- 一行塞不下，视觉上挤成一团，难于一眼区分 `dev/test/prod` 与具体平台；
- 多平台矩阵（8 平台 × 3 档 = 24 个 build/verify/deploy + 8 个 publish）展开后尤其混乱；
- 不是 bug，是 GitLab 流水线 UI 对长 job 名的显示截断/折行 artifact。

### 改造前超长的典型 job 名（实测换行）

| job 名 | 字符数 | 是否换行 |
|---|---:|---|
| `build_dev_ubuntu_22_04` | 21 | 否 |
| `verify_prod_fedora_40` | 20 | 否 |
| `deploy_to_prod_ubuntu_22_04` | **28** | **是** |
| `publish_package_ubuntu_22_04` | **29** | **是** |
| `deploy_to_dev_rockylinux_9` | 24 | **是** |

## 2. 联网调研的最佳实践

- **GitLab 官方 Jobs 文档**：job 名硬上限 **255 字符**（GitLab 14.10+）；`image`/`stages`/
  `variables` 等保留字不可作 job 名；完整流水线图按 job 名**字母序**排布；同名 job 只保留一个。
- **分组折叠机制**：job 名末尾的 `N/total`、`N Y`、`N:Y`、`N\Y`（如 `build ruby 1/3`…`3/3`）
  会被折叠成一个分组（`build ruby`），仅用于**多实例矩阵**的视觉归并，不改变单名长度上限。
- **to-be-continuous 指南**：前缀尽量短（**≤5 字母**）、统一 **kebab-case**（小写 + 连字符）、
  变量用 `SCREAMING_SNAKE_CASE`。
- **CERN eoscta 规范**：job 名 MUST 为「小写字母 + 数字 + 连字符」（`example-job`），分隔符
  仅用于分组，脚本逐行 YAML 数组。

**结论**：本仓库 job 名无需分组折叠（每个平台是独立 job，非矩阵实例）；直接把
「动作前缀 + 平台令牌」压缩到 ≤23 字符、保持可读即可。

## 3. 新命名规范

格式：`{动作}_{档位}_{平台令牌}`

- **动作前缀**（统一缩写，见下表）
- **档位**：`dev` / `test` / `prod`（不变）
- **平台令牌**：`plat_job_suffix()` 把发行版 id 压缩成 ≤6 字符可读短令牌

### 3.1 动作前缀映射（旧 → 新）

| 旧前缀 | 新前缀 | 说明 |
|---|---|---|
| `build` | `build` | 保持不变（已足够短） |
| `verify` | `verify` | 保持不变 |
| `golden_diff` | `golden_diff` | 保持不变（最长 11，未超） |
| `deploy_to` | `deploy` | 去掉 `_to`，缩 3 字符 |
| `publish_package` | `publish` | 去掉 `_package`，缩 8 字符 |
| `create_release` | `create_release` | 保持不变（13，未超） |
| `sync_release_atomgit` | `sync_release_atomgit` | 保持不变（20，未超） |

### 3.2 平台令牌映射（`plat_job_suffix` 查表）

> `p["id"]`（如 `ubuntu-22.04`）仍原样作为 `PLATFORM` 变量传给 job（镜像名 / 产物文件名用全名）；
> 仅 **job 名** 使用下方短令牌。

| 发行版 id | 旧 job 后缀 | 新令牌 | 字符数 |
|---|---|---|---:|
| `ubuntu-22.04` | `ubuntu_22_04` | `ub2204` | 5 |
| `ubuntu-24.04` | `ubuntu_24_04` | `ub2404` | 5 |
| `debian-12` | `debian_12` | `deb12` | 5 |
| `alpine-3.20` | `alpine_3_20` | `alp320` | 6 |
| `rockylinux-9` | `rockylinux_9` | `rocky9` | 6 |
| `fedora-40` | `fedora_40` | `fed40` | 5 |
| `windows` | `windows` | `win` | 3 |
| `android` | `android` | `and` | 3 |

新增平台：在 `scripts/gen-gitlab-ci.py` 的 `_PLAT_JOB_SUFFIX` 字典登记即可；未登记走兜底
（`id` 把 `.`/`-` 换成 `_`），仍可生成但可能偏长——登记时务必控在 ≤6 字符。

## 4. 改造后长度实测（全部 ≤20，无换行）

| 家族 | job 数 | 最长大名 | 样例 |
|---|---:|---:|---|
| `build_*` | 24 | 17 | `build_prod_rocky9` |
| `verify_*` | 24 | 18 | `verify_prod_rocky9` |
| `golden_diff_*` | 3 | 16 | `golden_diff_prod` |
| `deploy_*` | 24 | 18 | `deploy_prod_rocky9` |
| `publish_*` | 8 | 14 | `publish_prod_ub2204` |
| `create_release` | 1 | 14 | — |
| `sync_release_atomgit` | 1 | 20 | — |

整体**最长 20 字符**（≤23，迷你图不再换行）。旧名 `deploy_to_*` / `publish_package_*` 已**彻底消失**。

## 5. 一致性与安全校验

生成后已通过：

1. **长度校验**：87 个 job key，最长 20，无 >23；旧前缀 0 残留。
2. **引用完整性**：所有 `needs:` / `dependencies:` 仍指向 `build_*` / `verify_*` /
   `build_prod_*`（这些前缀未改名），`deploy_*` / `publish_*` 是终端 job，无人依赖，改名零影响。
3. **YAML 可解析**：`yaml.safe_load` 通过，94 个 job-like 节点正常。
4. **产物链接**：`create_release` 资产 URL 中的 `?job=build_prod_<令牌>` 与 `build_prod_<令牌>`
   job 名严格一致（均经 `plat_job_suffix` 派生）。

> 注：本改动仅重命名 job *key* 与平台令牌；`PLATFORM` / 镜像 / 产物文件名仍用全名，外部不影响。

## 6. 跟进项（已实测关闭）

### 6.1 `.cnb.yml` — **结论：无需改造**（2026-09-21 实测推翻原猜测）

原猜测「CNB 同名 job（`deploy_to_*` / `publish_package_*`）大概率同样偏长」**不成立**。
实测（脚本 `tmp/verify_cnb_names.py`，`yaml.safe_load` 通过）结果：

| 类别 | 数量 | 最长 | 具体 |
|---|---|---|---|
| stage / job 名 | 14 | **15** | `coverage-report`(15)、`create-release`(14)、`verify-package`(14)、`build-summary`(13)、`golden-verify`(13)、`failure-hints`(13)、`release-asset`(13)… |
| 平台流水线名 | 8 | **12** | `ubuntu-22.04`(12)、`ubuntu-24.04`(12)、`rockylinux-9`(12)、`alpine-3.20`(11)、`fedora-40`(9)、`debian-12`(9)、`windows`(7)、`android`(7) |

`deploy_to_` = **0 行**；`publish_package_` 仅 1 行且是注释（`.cnb.yml` 头部第 5 条明示
「deploy 与 publish_package_* 不移植」）。**OVER 23：NONE。**

不触发换行的**结构性原因**（非偶然）：

1. **模型不同**：GitLab 是「一条流水线内 `动作_档位_平台` 拼接成一个长 job 名」；
   CNB 是「**每平台一条独立流水线**」，平台名是**流水线名**而非 job 名的一部分，
   job（stage）名全仓固定 13 个 → 长度与平台数解耦，天然不会随矩阵膨胀。
2. **未移植的正是最长那两个家族**：GitLab 侧超长的 `deploy_to_*`(28) / `publish_package_*`(29)
   来自 deploy/publish 家族，而这两个家族在 CNB 侧本就无对应能力（无 Generic Package Registry），
   由 CNB Release + `release-asset` stage 替代。

⇒ **关闭该项**，`.cnb.yml` 保持原样；仅在本文留档以免日后重复提出。

- 若未来 GitLab 启用「矩阵 jobs（`parallel: matrix`）」，可进一步用 `name: "<动作> <平台> %i/%n"`
  折叠分组，但当前每平台独立 job 方案更直观，暂不改。
