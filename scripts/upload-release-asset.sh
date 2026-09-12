#!/bin/sh
# ============================================================
# 把构建产物作为附件上传到 CNB Release。
# ------------------------------------------------------------
# 为什么需要：GitLab 的 release 阶段用 create_release 给 Release 挂 8 平台产物链接
# （.gitlab-ci.yml create_release 的 assets.links），CNB 的 git:release 只建 Release 本体，
# 故在 CNB 侧补这一步，让 tag 发布同时带上可下载的 8 平台制品。
#
# 在 CNB 流水线内运行（tag_push 事件），复用运行期临时令牌 CNB_TOKEN，无需额外密钥。
# 上传由「产出该制品的平台流水线」各自完成 —— 制品只存在于该流水线的 workspace 内。
#
# 用法： sh scripts/upload-release-asset.sh <tag> <file> [asset_name] [ttl_days]
#   默认 asset_name = 文件名；ttl_days 默认 0（永久，接口上限 180 天）
# 依赖： curl、jq（各平台 builder 镜像已预装）
#
# CNB 附件上传为三步（接口定义见 OpenAPI）：
#   1. POST /{repo}/-/releases/{release_id}/asset-upload-url   → upload_url + verify_url
#   2. PUT  <upload_url>                                        （预签名地址，直接发送文件）
#   3. POST <verify_url>                                        （verify_url 即完整确认地址）
# 注意：verify_url 里的 upload_token / asset_path 是路径段（不是 query 参数），
#       且已自带 ?ttl=，直接 POST 即可，不要自己解析拼接。
# ============================================================
set -e

TAG="$1"
FILE="$2"
NAME="${3:-$(basename "$FILE")}"
TTL="${4:-0}"

if [ -z "$TAG" ] || [ -z "$FILE" ]; then
  echo "用法: $0 <tag> <file> [asset_name] [ttl_days]"
  exit 2
fi
[ -f "$FILE" ] || { echo "FAIL: 找不到文件 $FILE"; exit 1; }
command -v curl >/dev/null 2>&1 || { echo "FAIL: 缺少 curl"; exit 1; }
command -v jq >/dev/null 2>&1 || { echo "FAIL: 缺少 jq"; exit 1; }

API="${CNB_API_ENDPOINT:-https://api.cnb.cool}"
REPO="${CNB_REPO_SLUG:-}"
[ -n "$REPO" ] || { echo "FAIL: 缺少 CNB_REPO_SLUG（需在 CNB 流水线内运行）"; exit 1; }
[ -n "${CNB_TOKEN:-}" ] || { echo "FAIL: 缺少 CNB_TOKEN（需在 CNB 流水线内运行）"; exit 1; }

AUTH="Authorization: Bearer ${CNB_TOKEN}"
ACCEPT="Accept: application/vnd.cnb.api+json"
SIZE=$(wc -c < "$FILE" | tr -d ' ')
echo ">>> 上传 Release 附件: repo=${REPO} tag=${TAG} asset=${NAME} size=${SIZE} ttl=${TTL}"

# ---- 1) 按 tag 取 Release ----
# Release 由同事件的 create-release 流水线创建，而 8 条平台流水线与其并行启动，
# 存在「平台先跑完、Release 还没建好」的竞态，故这里做有界轮询等待。
# 刻意不用 cnb:await/cnb:resolve：await 等不到 resolve 时会一直挂着，
# 而轮询有明确上限、超时信息清晰（正常情况 create-release 数秒内完成）。
ATTEMPTS="${RELEASE_WAIT_ATTEMPTS:-60}"   # 60 × 5s = 最长 5 分钟
i=0
while :; do
  RELEASE_JSON=$(curl -fsS -H "$AUTH" -H "$ACCEPT" "$API/$REPO/-/releases/tags/$TAG" 2>/dev/null || true)
  RID=$(printf '%s' "$RELEASE_JSON" | jq -r '.id // empty' 2>/dev/null || true)
  [ -n "$RID" ] && break
  i=$((i + 1))
  if [ "$i" -ge "$ATTEMPTS" ]; then
    echo "FAIL: 等待 tag=${TAG} 的 Release 超时（${ATTEMPTS} 次 × 5s）"
    echo "      通常意味着 tag_push 的 create-release 流水线没成功，请先检查它"
    exit 1
  fi
  [ "$i" = 1 ] && echo ">>> 等待 create-release 建好 tag=${TAG} 的 Release ..."
  sleep 5
done
echo ">>> release_id=${RID}"

# ---- 2) 申请预签名上传地址（overwrite 保证重复发布同一 tag 时幂等）----
BODY=$(jq -nc --arg n "$NAME" --argjson s "$SIZE" --argjson t "$TTL" \
  '{asset_name:$n, overwrite:true, size:$s, ttl:$t}')
UP_JSON=$(curl -fsS -X POST -H "$AUTH" -H "$ACCEPT" -H 'Content-Type: application/json' \
  -d "$BODY" "$API/$REPO/-/releases/$RID/asset-upload-url")
UPLOAD_URL=$(printf '%s' "$UP_JSON" | jq -r '.upload_url // empty')
VERIFY_URL=$(printf '%s' "$UP_JSON" | jq -r '.verify_url // empty')
if [ -z "$UPLOAD_URL" ] || [ -z "$VERIFY_URL" ]; then
  echo "FAIL: 未取到 upload_url / verify_url"
  printf '%s\n' "$UP_JSON"
  exit 1
fi

# ---- 3) PUT 上传文件本体（预签名地址，无需再带鉴权头）----
curl -fsS -X PUT --data-binary @"$FILE" "$UPLOAD_URL"
echo ">>> 文件已 PUT 到预签名地址"

# ---- 4) 确认上传，附件才正式关联到 Release ----
curl -fsS -X POST -H "$AUTH" -H "$ACCEPT" "$VERIFY_URL"
echo ">>> 上传确认完成: ${NAME}"

# ---- 回读校验（附件应出现在 Release 的 assets 中；仅告警不失败，避免接口字段差异误判）----
ASSETS=$(curl -fsS -H "$AUTH" -H "$ACCEPT" "$API/$REPO/-/releases/tags/$TAG" | jq -r '.assets[]?.name' || true)
if printf '%s\n' "$ASSETS" | grep -qx "$NAME"; then
  echo ">>> OK: Release ${TAG} 已包含附件 ${NAME}"
else
  echo ">>> WARN: 确认接口已返回成功，但回读未在 assets 中看到 ${NAME}"
  printf '%s\n' "$ASSETS" | sed 's/^/    asset: /'
fi
