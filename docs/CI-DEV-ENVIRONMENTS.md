# 构建/编译/运行全部收归 GitLab CI 开发环境（平台级约定）

> 范围：本平台所有项目（AAS / ZM / ZSK / devops-infra / ci-images / swisseph / AutoCADAI …）。
> 状态：**AAS 已实际落地**（CI 内 MinGW-w64 交叉编译 + verify_cli 回归），本文把该实践**显式化、固化、对齐到全平台**，
> 并加一道防“本地构建回潮”的护栏。
> ★ 本文是设计基线，最终应提升到 `devops-infra` 作为平台标准（OPS-GUIDE 增补章节），AAS 侧仅保留引用。

---

## 1. 问题定义（用户 2026-09-30 提出）

- **现状问题**：本地代码构建使用宿主机环境（本机 Windows + 原生 MinGW）编译 AAS 的 `astrolog32-cli.exe` 来做验证。
- **不合理之处**：
  1. 污染宿主机（工具链/缓存/临时产物散落本地磁盘，且不同项目工具链互相打架）；
  2. 本地构建结果不可复现、不与 CI 同源，难以作为合并判据；
  3. 违背平台既有的“runner 内构建 + n8n 编排晋升”闭环，造成双重真相源。
- **目标形态（用户原话）**：
  > “使用 gitlab 带有的环境功能，然后根据实际需要建不同的开发环境；**本地 git 仓库只存代码**，且**不要在本地宿主机构建编译运行**；构建编译运行等都放在开发环境中进行。”

---

## 2. 核心原则（铁律）

| # | 原则 | 说明 |
|---|------|------|
| 1 | **本地 = 代码仓库 + 编辑器** | 本地只做：读代码、写代码、`git add/commit/push`、开/评 MR。绝不跑 `cmake`/`make`/`gradle`/`npm install`/构建脚本。 |
| 2 | **构建/编译/测试/运行 = GitLab CI 环境** | 一切产物由 runner 在**容器化 builder 镜像**内产出，产物经 GitLab Job Artifact 传递，绝不落本地。 |
| 3 | **每个项目一个“开发环境”= 一个 builder 镜像** | 工具链差异用镜像隔离（`builder-windows`/`builder-tauri`/`builder-node`…），按需新建，互不污染。 |
| 4 | **金样本/夹具随仓库走** | `test/golden/*` 入仓受版本控制；CI 运行时由 builder 镜像内重新对拍，不依赖本地生成。 |
| 5 | **合并判据 = CI 绿 + n8n 编排晋升** | 本地无构建产物即无“本地已验证”说法；唯一真相源是 CI 流水线状态。 |

---

## 3. “GitLab 带有的环境功能”映射到本平台

本平台（WSL2 + 原生 docker-ce 承载极狐 GitLab + Runner + Registry + n8n）已经具备用户要的能力：

| 用户说的“环境功能” | 本平台对应实现 | 位置 |
|---|---|---|
| “gitlab 带有的环境功能” | GitLab CI/CD Runner（docker executor）+ **CI 镜像仓库**（`ci-images` 项目，Container Registry） | `devops-infra` 变量 `CI_SHARED_REGISTRY=gitlab.local:5050` |
| “建不同的开发环境” | 按工具链预制的 **builder 分层镜像**（L1 base-`<distro>` / L2 tc-`<toolchain>` / L3 builder-`<项目>`） | `ci-images` 仓库 `docker/` + Registry |
| “构建编译运行放开发环境” | CI `build` 阶段在 builder 镜像内交叉编译，`verify` 阶段在镜像内跑回归（如 `verify_cli.py`） | 各项目 `.gitlab-ci.yml` |
| “本地只存代码” | 仓库 `.gitignore` 排除 `build*/`、`bin/`、`.exe`；本地构建产物不入库 | 各项目 `.gitignore` |

> 即：**“开发环境” = GitLab Runner 拉起的 builder 容器**；“不同的开发环境” = 不同 builder 镜像。无需额外组件。

---

## 4. 各项目开发环境映射（按实际需要）

| 项目 | 目标产物 | 开发环境（builder 镜像） | 交叉/原生 | 验证手段 |
|---|---|---|---|---|
| **AAS** | `astrolog32-cli.exe`（Windows） | `builder-windows`（Ubuntu + mingw-w64 posix） | MinGW-w64 交叉编译 | `verify_cli.py`（478 金样，含 68 行 primdir） |
| **ZM** | Tauri 2 桌面应用（Windows/Linux/Android） | `builder-tauri`（Rust + Node + Android NDK） | 原生 + cross + android | `tauri build` + 产物校验 |
| **ZSK** | 离线 HTML 知识库（零依赖） | `builder-node`（Node，仅做结构/lint 校验；无编译产物） | 纯静态 | 内部 `check_all`/`check_depth` |
| **devops-infra** | Python 脚本 / YAML 编排 / Dockerfile | `builder-python`（py3 + pyyaml） | 原生 | `ci_lint.py`（离线零凭据门禁） |
| **ci-images** | 各 builder 镜像本身 | base-ubuntu + 手工 `docker build` | — | 镜像内 `g++ -v`/工具链自检 |
| **swisseph / AutoCADAI** | 库/镜像 | 复用对应 builder | — | 各自 CI 门禁 |

> 新增项目时：**先建 builder 镜像（入 `ci-images`），再在其上写 `.gitlab-ci.yml`**，禁止“本地能编就推上去靠 CI 撞运气”。

---

## 5. 标准工作流（开发者视角）

```
本地（仅代码）                        GitLab（开发环境）                       n8n（编排）
─────────────                        ─────────────────                       ─────────
编辑代码                              
git commit → git push feature         
                                     push 触发 CI：
                                       · build  ：builder 镜像内编译/打包
                                       · verify ：镜像内跑回归（金样对拍）
                                       · 流水线绿 ⇨ 产物 Artifact 落库
                                                                            wf-02 自动建 MR
                                                                             ↓
                                         MR 目标=develop，CI 绿 ⇒
                                                                            wf-15 编排晋升
                                                                             develop→test→main
                                       （HITL_MODE=auto 时全自动合并；
                                        人工模式则需 /wb-approve）
```

**本地永远不需要：** 安装 MinGW / Rust / Node 工具链来“验证自己的改动”——那是 runner 的职责。
**本地唯一验收动作：** 看 GitLab 流水线状态 + MR 备注里的验证结论。

---

## 6. 已具备的能力（证据，AAS 侧）

- `.gitlab-ci.yml` 已含 `build`/`verify` 阶段；`build_windows` job 用 `BUILD_IMAGE: ${BUILDER_REGISTRY}/builder-windows` + `CROSS: mingw`，在 runner 内产出 `lib/windows/Release/astrolog32-cli.exe`（`.gitlab-ci.yml:803-812`）。
- `verify` 阶段执行 `python3 ../test/verify_cli.py "$BIN"`（`.gitlab-ci.yml:2050/2107/2165`），即 **CI 内已对拍 478 金样**（含 PD-1c 的 68 行 primdir）。
- `.gitignore` 已排除 `astroproject/build/`、`astroproject/build-*/`、`astroproject/bin/`、`*.exe`（本地构建产物不入库）。
- n8n `wf-02` 在 push 时自动建 MR；`wf-15` 编排 develop→test→main 三级晋升（AAS 项目 `HITL_MODE=auto` ⇒ CI 绿即自动合并）。

> 结论：**AAS 已完全符合本约定**，此前“本地 MinGW 构建”属流程偏差，非平台缺口。本次 PD-1c 即为最后一次性本地验证（已确认 478/478 全绿），其后所有验证改由 CI 承担。

---

## 7. 加固项（防止本地构建回潮）

1. **明确约定入文档**：即本文 + `devops-infra/OPS-GUIDE` 增补。
2. **CI 护栏 job（建议新增 `ci-lint` / `guard-no-local-artifacts`）**：
   - 扫描本次 MR diff 是否误带 `*.exe`、构建目录、编译缓存；命中即 FAIL。
   - 复用既有 `scripts/tools/ci_lint.py`（纯离线零凭据）作为门禁。
3. **本地工具链去依赖**：各项目 README 明确写“**本地无需安装编译器，构建由 CI 完成**”；如需本地调试，使用 `docker run --rm -v $PWD:/src <builder-image>` 在容器内编译（仍不污染宿主机）。
4. **镜像台账**：`ci-images` 维护 builder 镜像清单与构建档（L1/L2/L3），新增环境走 MR 评审。

---

## 8. 落地步骤（本平台）

- [x] **AAS 验证既有的 CI 构建+验证闭环**（证据见 §6）。
- [x] **PD-1c 改为推 MR 触发 CI**，不再本地构建（本次已完成，MR !42）。
- [ ] 本文提升到 `devops-infra/OPS-GUIDE`（平台标准章节）。
- [ ] 各项目 `.gitlab-ci.yml` 审计：确认 `build`/`verify` 均在 builder 镜像内、无 `shell` runner 直编的例外。
- [ ] 新增 `guard-no-local-artifacts` CI job（复用 `ci_lint.py`）。
- [ ] ZM / 其它需编译项目确认对应 `builder-*` 镜像齐备；缺则补 `ci-images`。
- [ ] 本地开发机工具链清理（可选）：移除仅用于“本地验证”的 MinGW/Rust 全局安装（容器化后不再需要）。

---

## 9. 风险与边界

- **runner 资源**：交叉编译比原生慢，AAS Windows 全量构建约数分钟级；并发受 `concurrent=1` 约束，长矩阵需排队（已有 `BUILD_OK` 门禁与重试机制）。
- **镜像冷启动**：builder 镜像首次 pull 有开销；`ci-images` 预置 + Registry 就近（gitlab.local:5050）已缓解。
- **断网/宿主机不可达**：GitLab 主机自愈三层（gitlab_wait + watchdog + 优雅关机）保障 runner 可用性；CI 不可达时本地只存代码、待恢复后 push 即可，无需本地兜底构建。
