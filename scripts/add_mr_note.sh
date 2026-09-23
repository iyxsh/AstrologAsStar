#!/bin/bash
#
# add_mr_note.sh —— 合并后自动向 MR 追加流水线概览注释。
#
# 设计约束（2026-09-23 重写的硬理由）：
#   1) 不依赖 jq / python3 等外部工具，纯 bash 完成 JSON 字符串转义，
#      避免「镜像缺 jq ⇒ Invalid JSON ⇒ 注释失败 ⇒ 流水线变红」这类脆弱故障。
#   2) 以 curl 的 HTTP 状态码（201/200）判定成败，而非对响应体做 grep '"id"'，
#      避免空响应体或字段命名差异造成的「假失败」。
#   3) 优先 PERSONAL_ACCESS_TOKEN，其次 GITLAB_TOKEN；两者皆缺则视为最佳努力跳过（exit 0），
#      绝不让「通知注释」这类非关键作业阻断 develop→test→main 闭环。
#   4) 即使 API 异常也只告警后 exit 0（与 CI 作业 allow_failure 双重保险）。

set -o pipefail

if [ -z "${CI:-}" ]; then
  echo "错误: 此脚本只能在 GitLab CI 环境中运行"
  exit 1
fi

if [ -z "${CI_PROJECT_ID:-}" ] || [ -z "${CI_API_V4_URL:-}" ]; then
  echo "错误: 缺少必要的 GitLab CI 环境变量 (CI_PROJECT_ID / CI_API_V4_URL)"
  exit 1
fi

# ---- 令牌解析：优先 PERSONAL_ACCESS_TOKEN，其次 GITLAB_TOKEN ----
AUTH_HEADER=""
if [ -n "${PERSONAL_ACCESS_TOKEN:-}" ]; then
  AUTH_HEADER="PRIVATE-TOKEN: $PERSONAL_ACCESS_TOKEN"
  echo "使用 PERSONAL_ACCESS_TOKEN 进行认证"
elif [ -n "${GITLAB_TOKEN:-}" ]; then
  AUTH_HEADER="PRIVATE-TOKEN: $GITLAB_TOKEN"
  echo "使用 GITLAB_TOKEN 进行认证"
else
  echo "警告: 未设置 PERSONAL_ACCESS_TOKEN / GITLAB_TOKEN，跳过注释（不阻断流水线）"
  exit 0
fi

# ---- 纯 bash JSON 字符串转义（不依赖 jq / python） ----
# 仅处理 JSON 字符串字面量必须转义的字符：反斜杠、双引号、以及控制字符。
# 中文等非 ASCII UTF-8 字符在 JSON 字符串中可直接出现，无需转义。
json_escape() {
  local input="$1"
  local out=""
  local len=${#input}
  local i=0
  local ch
  while [ "$i" -lt "$len" ]; do
    ch="${input:$i:1}"
    case "$ch" in
      '\') out="${out}\\\\" ;;          # 字面反斜杠 -> \\
      '"') out="${out}\\\"" ;;          # 双引号     -> \"
      $'\n') out="${out}\\n" ;;        # 换行       -> \n
      $'\r') out="${out}\\r" ;;        # 回车       -> \r
      $'\t') out="${out}\\t" ;;        # 制表       -> \t
      *) out="${out}$ch" ;;
    esac
    i=$((i + 1))
  done
  printf '%s' "$out"
}

# ---- 解析 MR IID：优先命令行参数，其次按提交 API 反查，最后回退提交信息解析 ----
# 设计理由（2026-09-23）：不再依赖 CI YAML 内联解析提交信息。那条逻辑在合并
# 提交信息不含 "See merge request"（如自定义合并信息）时会因 runner 的
# `set -eo pipefail` 直接 exit 1，导致作业红 + 注释丢失。改由脚本自身解析，
# 且脚本恒以 exit 0 收尾，通知类作业永不阻断流水线。
MR_IID="${1:-}"

if [ -z "$MR_IID" ] && [ -n "${CI_COMMIT_SHA:-}" ]; then
  echo "未提供 MR IID，按提交反查关联合并请求..."
  MR_LOOKUP=$(curl -s --header "$AUTH_HEADER" \
    "$CI_API_V4_URL/projects/$CI_PROJECT_ID/repository/commits/$CI_COMMIT_SHA/merge_requests" 2>/dev/null || true)
  MR_IID=$(printf '%s' "$MR_LOOKUP" | grep -o '"iid":[0-9][0-9]*' | head -n1 | grep -o '[0-9][0-9]*' || true)
  if [ -n "$MR_IID" ]; then
    echo "提交反查得到合并请求 IID: $MR_IID"
  fi
fi

# 回退：从提交信息解析（兼容 "See merge request ...!N" 等格式）
if [ -z "$MR_IID" ] && [ -n "${CI_COMMIT_MESSAGE:-}" ]; then
  MR_IID=$(printf '%s' "$CI_COMMIT_MESSAGE" | grep -o '![0-9][0-9]*' | head -n1 | tr -d '!' || true)
  if [ -n "$MR_IID" ]; then
    echo "提交信息解析得到合并请求 IID: $MR_IID"
  fi
fi

REPORT_CONTENT="## 🚀 流水线执行概览

### 📋 流水线基本信息

| 项目 | 流水线 ID | 状态 | 触发源 |
|------|-----------|------|--------|
| ${CI_PROJECT_NAME:-未知} | ${CI_PIPELINE_ID:-未知} | ${CI_PIPELINE_STATUS:-未知} | ${CI_PIPELINE_SOURCE:-未知} |

### 🌳 分支信息

| 当前分支 | 默认分支 | 标签 | 合并请求 IID |
|----------|----------|------|---------------|
"

if [ -n "$CI_COMMIT_TAG" ]; then
  REPORT_CONTENT+="| $CI_COMMIT_TAG | $CI_DEFAULT_BRANCH | 是 | 无 |
"
elif [ -n "$CI_COMMIT_BRANCH" ]; then
  if [ -n "$MR_IID" ]; then
    REPORT_CONTENT+="| $CI_COMMIT_BRANCH | $CI_DEFAULT_BRANCH | 否 | $MR_IID |
"
  else
    REPORT_CONTENT+="| $CI_COMMIT_BRANCH | $CI_DEFAULT_BRANCH | 否 | 无法提取 |
"
  fi
else
  if [ -n "$MR_IID" ]; then
    REPORT_CONTENT+="| 未知 | $CI_DEFAULT_BRANCH | 未知 | $MR_IID |
"
  else
    REPORT_CONTENT+="| 未知 | $CI_DEFAULT_BRANCH | 未知 | 无法提取 |
"
  fi
fi

REPORT_CONTENT+="
### 📦 提交信息

| 提交 SHA | 提交作者 | 提交时间 | 提交信息 |
|----------|----------|----------|----------|
| ${CI_COMMIT_SHORT_SHA:-未知} | ${CI_COMMIT_AUTHOR:-未知} | ${CI_COMMIT_TIMESTAMP:-无} | ${CI_COMMIT_MESSAGE%%$'\n'*} |

### 👤 触发用户信息

| 用户名 | 用户邮箱 | 用户 ID |
|--------|----------|---------|
| ${GITLAB_USER_NAME:-未知} | ${GITLAB_USER_EMAIL:-未知} | ${GITLAB_USER_ID:-未知} |

### 🏗️ 构建环境信息

| 运行器描述 | 运行器标签 | 并发任务数 |
|------------|------------|------------|
| ${CI_RUNNER_DESCRIPTION:-未知} | ${CI_RUNNER_TAGS:-无} | ${CI_CONCURRENT_PROJECT_ID:-无} |

### 📁 项目信息

| 项目 ID | 项目 URL | 项目命名空间 |
|---------|----------|--------------|
| $CI_PROJECT_ID | $CI_PROJECT_URL | $CI_PROJECT_NAMESPACE |

### 🕒 时间信息

| 流水线创建时间 | 作业开始时间 | 时区 |
|----------------|--------------|------|
| ${CI_PIPELINE_CREATED_AT:-无} | ${CI_JOB_STARTED_AT:-无} | ${TZ:-无} |

### 📝 说明

此报告由 CI/CD 流水线自动生成，用于展示当前流水线执行情况和分支信息。

自动生成时间: $(date '+%Y-%m-%d %H:%M:%S')"

# ---- 提交注释 ----
if [ -n "$MR_IID" ]; then
  echo "正在为合并请求 #$MR_IID 添加注释..."

  ESCAPED_BODY=$(json_escape "$REPORT_CONTENT")
  PAYLOAD="{\"body\":\"$ESCAPED_BODY\"}"

  HTTP_CODE=$(curl -s --request POST \
    --header "$AUTH_HEADER" \
    --header "Content-Type: application/json" \
    --data "$PAYLOAD" \
    -o /tmp/mr_note_resp.json -w "%{http_code}" \
    "$CI_API_V4_URL/projects/$CI_PROJECT_ID/merge_requests/$MR_IID/notes")

  echo "HTTP 状态码: ${HTTP_CODE:-无}"
  if [ "${HTTP_CODE:-}" = "201" ] || [ "${HTTP_CODE:-}" = "200" ]; then
    echo "成功为合并请求 #$MR_IID 添加注释"
    exit 0
  else
    echo "警告: 添加注释失败 (HTTP ${HTTP_CODE:-未知})，响应内容如下（不阻断流水线）:"
    cat /tmp/mr_note_resp.json 2>/dev/null || true
    exit 0
  fi
else
  echo "无法提取合并请求 IID，直接输出报告内容:"
  echo "$REPORT_CONTENT"
  exit 0
fi
