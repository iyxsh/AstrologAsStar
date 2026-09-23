# 分支策略与权限模型（develop / test / main）

> 适用范围：AstrologAsStar（GitLab `iyxsh/AstrologAsStar`）。本模型同时作为本平台多仓库
> 分支治理的范本；其它仓库（ZM、devops-infra）可按需套用。

## 一、铁律（不可违反）

1. **三固定分支**：`develop` / `test` / `main` 为受保护分支，禁止强制推送、禁止非 Maintainer 删除。
2. **多开发者并行**：每位开发者开 `feature/*`（或 `fix/*`）分支开发，通过 MR 合入 `develop`；
   `develop` 放开给 Developer 角色推送/合并，支持多人并发集成。
3. **多测试员并行**：测试员（CE 下赋予 Developer 角色）将 `develop` 提升合入 `test`，由 `test`
   流水线做集成/回归/覆盖率验证；`test` 同样放开给 Developer 推送/合并。
4. **终态合并到 main**：开发 + 测试均通过后，由 **Maintainer** 将 `test` 合并到 `main`；
   `main` 设为 **No one 直接推送**，仅允许通过 MR 合并，保证生产基线只进不出。
5. **tag 仅限 main**：Release 标签只能从 `main` 切出。两层约束：
   - **Protected Tags**：`*` 模式仅 Maintainer 可创建；
   - **CI `tag_main_guard`**：tag 流水线在 `.pre` 阶段核查 tagged commit 是否落在 `main`
     历史内，否则流水线失败（GitLab 原生无法限制 tag 来源分支，此为软阻止 + 可追溯）。

## 二、角色映射（GitLab CE 可用角色）

| 角色 | GitLab 级别 | 权限 |
|---|---|---|
| 开发者 Developer | Developer (30) | 推送/合并 `develop`、`test`；开 `feature/*`；提 MR |
| 测试员 Tester | Developer (30) | 可操作 `test` 分支（CE 无独立 Tester 角色，测试员复用 Developer） |
| 维护者 Maintainer | Maintainer (40) | 合并 `test→main`；创建 tag；管理保护分支/成员 |
| 所有者 Owner | Owner (50) | 全部，含删除保护分支、改项目设置 |

> 若需更细粒度（如「测试员只能推 test 不能推 develop」「按目录 CODEOWNERS 审批」），
> 需 GitLab Premium 的 Custom Roles / 审批规则，详见 `devops-infra/docs/OPS-GUIDE.md`。

## 二之一、角色与权限模型（支持三种协作形态）

GitLab CE 的粗粒度角色（Developer 可同时推 develop+test）无法硬隔离「只开发」与「只测试」。
本平台用 **GitLab 群组（Group）+ 分支级允许名单** 实现细粒度权限，覆盖三种形态：

| 形态 | 归入群组 | 可推送/合并 | 不可触碰 |
|---|---|---|---|
| 单独开发 | `aas-developers` | `develop` | `test`、`main` |
| 单独测试 | `aas-testers` | `test` | `develop`、`main` |
| 开发测试结合 | `aas-developers` + `aas-testers` | `develop` + `test` | `main` |
| 发布负责人 | Maintainer / Owner | 全部 + 合并 `test→main` + 创建 tag | — |

- 群组 `aas-developers` / `aas-testers` 已建于 GitLab（顶层群组，root 持有），并作为项目成员
  （Developer）共享给本项目；各保护分支的 push/merge 允许名单分别引用对应群组，**未列入的
  群组/角色一律拒绝**，从而硬隔离「只开发」与「只测试」。
- 新同事加入：注册 GitLab 账号后，按职责加入 `aas-developers` 或 `aas-testers`（或两者）→
  立即获得对应分支权限，无需改动任何分支结构。这是「加人 + 入群」的纯运维动作。
- **现状**：目前实例仅 `root` 一个账号（单用户），root 属 Owner 拥有全部权限；上述群组当前为空，
  待真实多用户注册后按需填充即可。

## 三、流水线分档（由 `scripts/gen-gitlab-ci.py` 生成，勿手改 `.gitlab-ci.yml`）

| 档 | 触发分支 | CMake 档 | 用途 |
|---|---|---|---|
| dev | `develop` | Debug (`-O0 -g3`) | 编译/打包快速验证 |
| test | `test` | RelWithDebInfo (`-O2 --coverage`) | QA / 覆盖率收集 |
| prod | `main` | Release (`-O3`+LTO+加固+strip) | 生产发布 |
| tag | tag 事件 | — | Release + 包发布 + `tag_main_guard` 校验 |

> **★ MR 流水线按「目标分支」定档（有意设计，非缺陷）**
> 合并请求流水线跑在**合并结果 ref**（`refs/merge-requests/N/head`，即源分支已并入目标后的结果），
> 其构建档位由 **`CI_MERGE_REQUEST_TARGET_BRANCH_NAME`（目标分支）** 决定，**不是源分支**：
>
> - `MR develop→test` → 跑 **test** 档（8×`build_test_*` + 8×`verify_test_*`）
> - `MR test→main` → 跑 **prod** 档（8×`build_prod_*` + 8×`verify_prod_*`）
>
> 原因：MR 流水线本质是**预合并门禁**，必须回答「这份改动合进目标分支后能否通过目标档」。
> 若改按源分支定档，目标档就只能等**合并之后**才在目标分支的推送流水线里验证，门禁反而更弱。
>
> 为避免「源分支 develop 却跑 test 档」的观感困惑，流水线标题已用 `workflow:name` 显式标注：
>
> | 流水线类型 | 标题格式 |
> |---|---|
> | MR 流水线 | `MR !<iid>  <源> → <目标>  [构建档=<dev\|test\|prod>]` |
> | 分支流水线 | `分支 <branch>  [构建档=<dev\|test\|prod>]` |
> | tag 流水线 | `TAG <tag>  [发布档]` |
>
> 附注：`workflow.rules` 中 `$CI_COMMIT_BRANCH && $CI_OPEN_MERGE_REQUESTS → never` 会在
> 某分支存在**开放 MR** 时抑制其自身的推送流水线（GitLab 官方推荐的防重复写法），
> 期间该分支的校验由 MR 的目标档覆盖。
>
> **★ 纯文档变更跳过构建（两侧均已生效）**
> 为避免纯文档变更（`docs/`、`README*`、`LICENSE*`、`NOTICE*` 等）白跑 2h 构建矩阵（#44 教训），
> 源码/构建相关变更白名单（`SOURCE_CHANGE_PATHS`，见 `scripts/gen-gitlab-ci.py`）同时作用于两处：
>
> | 触发场景 | 过滤位置 | 效果 |
> |---|---|---|
> | 推送分支 | `workflow.rules` 的 `changes:` | 不匹配 → 整条流水线不创建 |
> | **合并请求** | 各重量级 job 的 `rules: changes:`（`rules_block`） | 不匹配 → build/verify/golden_diff 全部 skipped |
>
> 注意 MR 侧**不能**整条跳过：因为 `allow_merge_on_skipped_pipeline = false`，若流水线整体
> 为 `skipped` 将**无法合并**。故保留 `gene_mrdesc`（无 `changes` 过滤、MR 必跑），
> 使流水线状态为 `success`（含 skipped job）→ 合并门禁正常通过且秒级完成。

## 四、合并门槛（项目设置，必须开启）

- `only_allow_merge_if_pipeline_succeeds = true`：合并前流水线须绿。
- `only_allow_merge_if_all_discussions_are_resolved = true`：讨论须全部解决。
- `approvals_before_merge = 1`：至少 1 审批（多人协作审查闸门；单人平台下由 Maintainer 自审）。
- `remove_source_branch_after_merge = true`：合入后清理 `feature/*` 源分支。
- `allow_merge_on_skipped_pipeline = false`：跳过的流水线视为未通过。

## 五、标准一轮闭环

```
feature/* ──MR──▶ develop (dev 流水线)
                       │ 开发自测通过
                       ▼
                 MR develop→test (test 流水线)
                       │ QA/回归/覆盖率通过
                       ▼
                 MR test→main (prod 流水线)  ── Maintainer 审批 + 合并
                       │
                       ▼
                 从 main 打 tag vX.Y.Z  (tag 流水线 + tag_main_guard 校验)
```

任何改动都**不得**直接 push 到 `main` 或 `test` 作为终态——必须经 MR 逐级晋升，
由流水线门禁与审批闸门把关。

## 七、变更记录

- 2026-09-23：MR 流水线按【目标分支】定档的设计说明补记；重量级 job 增加源码变更过滤，纯文档 MR 不再跑满构建矩阵（`SOURCE_CHANGE_PATHS`）。
