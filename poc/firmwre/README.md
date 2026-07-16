<!-- 書き込み手順、ボード設定、ライブラリ依存を記載予定 -->

# equipment-01 書き込み手順

対象デバイス: M5Stack Core2 / Gray(MPU6886 IMU搭載機種)

## 1. Arduino IDE のセットアップ

1. Arduino IDE をインストール(2.x系推奨)。
2. ファイル > 環境設定 > 追加のボードマネージャのURL に以下を追加:
   - `https://raw.githubusercontent.com/espressif/arduino-esp32/gh-pages/package_esp32_index.json`
   - `https://m5stack.oss-cn-shenzhen.aliyuncs.com/resource/arduino/package_m5stack_index.json`
3. ツール > ボードマネージャ で `M5Stack` をインストール。
4. ツール > ボード で `M5StackS3` を選択(実機に合わせる)。

## 2. 必要ライブラリ(ライブラリマネージャから導入)

- `M5Stack`(または `M5Core2`、実機に応じたコアライブラリ)
- `ArduinoJson`(v6系)

`WiFi.h` / `WiFiClientSecure.h` / `HTTPClient.h` は esp32 ボードパッケージに同梱。

## 3. 書き込み前の設定変更

`equipment-01/equipment-01.ino` 冒頭の以下を現場に合わせて書き換える:

- `WIFI_SSID` / `WIFI_PASSWORD`: 工場Wi-Fiの認証情報
- `EDGE_FUNCTION_URL`: SupabaseプロジェクトのEdge Function URL
- `DEVICE_SHARED_SECRET`: Edge Function側の `DEVICE_SHARED_SECRET` と一致させる共有シークレット
- 判定パラメータ(`THRESHOLD_G` / `WINDOW_MS` / `NO_DETECTION_LIMIT_MS`)は
  現場でのチューニング時に書き換える想定([tuning-notes.md](../docs/tuning-notes.md)に記録する)

## 4. 書き込み

1. M5StackをUSBで接続。
2. ツール > シリアルポート で対象ポートを選択。
3. スケッチ > マイコンボードに書き込む。
4. 書き込み後、シリアルモニタ(115200bps)を開き、以下が出力されることを確認:
   - `connecting to WiFi` → `connected`
   - `waiting for NTP time sync` → `NTP time synced`
   - `accel=... threshold=... detected=...` (加速度サンプリングごと)
   - `[sensor] POST status=200 ...` (判定ウィンドウごと)
   - `[heartbeat] POST status=200` (ハートビート周期ごと)

## 5. 現場投入前の確認事項

現場に行く前に完了させる確認事項は [docs/field-checklist.md](../docs/field-checklist.md) を参照。
