#!/usr/bin/env bash
# tag 守卫：仅允许从 main 分支切出 tag（用户铁律：tag 只能使用 main 主分支）
#
# GitLab 原生无法约束「tag 来自哪条分支」——tag 只指向 commit，与分支无固有绑定。
# 本脚本在 tag 流水线的 .pre 阶段执行：用 GitLab API 查询 tagged commit 落入了哪些
# branch，若不含 main 则令流水线失败（软阻止 + 可追溯）。配合 Protected Tags
# （仅 Maintainer 可建）形成「谁能动 + 从哪切」双层约束。
#
# 由 .gitlab-ci.yml 的 tag_main_guard job 调用（仅 $CI_COMMIT_TAG 时触发）。
set -euo pipefail

echo "Verifying tag $CI_COMMIT_TAG is cut from main branch..."

# 查询该 commit 落入的所有 branch（type=branch 排除 tag 自身干扰）
REFS=$(curl -fsS --header "JOB-TOKEN: ${CI_JOB_TOKEN}" \
  "${CI_API_V4_URL}/projects/${CI_PROJECT_ID}/repository/commits/${CI_COMMIT_SHA}/refs?type=branch")

echo "Branches containing this commit: $REFS"

# 校验 main 是否在其中
if echo "$REFS" | grep -q '"name":"main"'; then
  echo "OK: Tag $CI_COMMIT_TAG is on main."
else
  echo "ERROR: Tag '$CI_COMMIT_TAG' is NOT on the main branch."
  echo "Tags are only allowed from the main branch. Merge develop->test->main first, then tag main."
  exit 1
fi
