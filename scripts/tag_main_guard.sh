#!/usr/bin/env bash
# tag 守卫：仅允许从 main 分支切出 tag（用户铁律：tag 只能使用 main 主分支）
#
# GitLab 原生无法约束「tag 来自哪条分支」——tag 只指向 commit，与分支无固有绑定。
# 本脚本在 tag 流水线的 .pre 阶段执行：用 GitLab API 查询 tagged commit 落入了哪些
# branch，若不含 main 则令流水线失败（软阻止 + 可追溯）。配合 Protected Tags
# （仅 Maintainer 可建）形成「谁能动 + 从哪切」双层约束。
#
# 由 .gitlab-ci.yml 的 tag_main_guard job 调用（仅 $CI_COMMIT_TAG 时触发）。
#
# 认证：JiHu 19.3.1 的 CI_JOB_TOKEN (JOB-TOKEN) 无权访问
# /repository/commits/:sha/refs 端点（实测返回 404），故优先使用 PERSONAL_ACCESS_TOKEN
# (PRIVATE-TOKEN)；仅当令牌缺失时才回退 JOB-TOKEN。
set -euo pipefail

echo "Verifying tag ${CI_COMMIT_TAG:-<unknown>} is cut from main branch..."

# 选择认证头：优先 PERSONAL_ACCESS_TOKEN（PRIVATE-TOKEN），回退 CI_JOB_TOKEN（JOB-TOKEN）
if [ -n "${PERSONAL_ACCESS_TOKEN:-}" ]; then
  AUTH_HEADER="PRIVATE-TOKEN: ${PERSONAL_ACCESS_TOKEN}"
  echo "使用 PERSONAL_ACCESS_TOKEN 进行认证"
else
  AUTH_HEADER="JOB-TOKEN: ${CI_JOB_TOKEN:-}"
  echo "使用 CI_JOB_TOKEN 进行认证（回退）"
fi

# 查询该 commit 落入的所有 branch（type=branch 排除 tag 自身干扰）。
# 注意：不用 curl -f，避免 404/无权限直接令整脚本非 0 退出；单独取 HTTP 码判成败。
RESP=$(curl -sS --header "$AUTH_HEADER" \
  -w "\n%{http_code}" \
  "${CI_API_V4_URL}/projects/${CI_PROJECT_ID}/repository/commits/${CI_COMMIT_SHA}/refs?type=branch" 2>/dev/null) || RESP=""

# 拆分 body 与 http 码（最后一行是 http 码）
REFS=$(printf '%s' "$RESP" | sed '$d')
HTTP_CODE=$(printf '%s' "$RESP" | tail -n1)

if [ "${HTTP_CODE:-000}" != "200" ]; then
  echo "ERROR: 无法查询 commit 所属分支 (HTTP ${HTTP_CODE:-未知})。"
  echo "请确认 PERSONAL_ACCESS_TOKEN CI 变量已注入 tag_main_guard 作业且有效。"
  exit 1
fi

echo "Branches containing this commit: $REFS"

# 校验 main 是否在其中
if printf '%s' "$REFS" | grep -q '"name":"main"'; then
  echo "OK: Tag ${CI_COMMIT_TAG:-<unknown>} is on main."
  exit 0
else
  echo "ERROR: Tag '${CI_COMMIT_TAG:-<unknown>}' is NOT on the main branch."
  echo "Tags are only allowed from the main branch. Merge develop->test->main first, then tag main."
  exit 1
fi
