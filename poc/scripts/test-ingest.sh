#!/bin/bash
# Edge Function(sensor-ingest)への疎通確認スクリプト。
# 実行前に環境変数を設定するか、下記のデフォルト値を書き換える。
#
#   EDGE_FUNCTION_URL     Supabase Edge FunctionのURL
#   X_DEVICE_SECRET       Edge Function側 DEVICE_SHARED_SECRET と同じ値
#
# 使い方:
#   ./test-ingest.sh sensor      センサー特徴量のダミーデータを送信
#   ./test-ingest.sh heartbeat   ハートビートのダミーデータを送信
#   ./test-ingest.sh             両方を順に送信

set -euo pipefail

EDGE_FUNCTION_URL="${EDGE_FUNCTION_URL:-https://xxxxx.supabase.co/functions/v1/sensor-ingest}"
X_DEVICE_SECRET="${X_DEVICE_SECRET:-xxxxx}"

send_sensor() {
  local now window_start
  now="$(date -u +%Y-%m-%dT%H:%M:%SZ)"
  window_start="$(date -u -v-10S +%Y-%m-%dT%H:%M:%SZ 2>/dev/null || date -u -d '10 seconds ago' +%Y-%m-%dT%H:%M:%SZ)"

  local body
  body=$(cat <<EOF
{"type":"sensor","equipment_id":"press-01","window_start":"${window_start}","window_end":"${now}","rms":0.12,"peak":0.45,"is_operating":true}
EOF
)

  echo "--- sensor reading ---"
  curl -sS -X POST "${EDGE_FUNCTION_URL}" \
    -H "Content-Type: application/json" \
    -H "x-device-secret: ${X_DEVICE_SECRET}" \
    -d "${body}"
  echo
}

send_heartbeat() {
  local body='{"type":"heartbeat","device_id":"equipment-01"}'

  echo "--- heartbeat ---"
  curl -sS -X POST "${EDGE_FUNCTION_URL}" \
    -H "Content-Type: application/json" \
    -H "x-device-secret: ${X_DEVICE_SECRET}" \
    -d "${body}"
  echo
}

case "${1:-both}" in
  sensor) send_sensor ;;
  heartbeat) send_heartbeat ;;
  both) send_sensor; send_heartbeat ;;
  *) echo "usage: $0 [sensor|heartbeat]" >&2; exit 1 ;;
esac
