// poc/firmwre/equipment-01/equipment-01.ino
//
// M5Stack(equipment-01 / プレス機1台向け)
// 加速度センサーの特徴量(RMS/ピーク)を判定ウィンドウごとに集約し、
// Supabase Edge Function(sensor-ingest)へHTTP POSTする。
// 生波形は送信しない。判定ロジックはこの機種専用にハードコードしており、
// 複数設備向けの一般化は行わない(将来対応)。
//
// 対応ハードウェア: M5StickS3(ESP32-S3, 内蔵IMU搭載)
// 必要ライブラリ: M5Unified, ArduinoJson (Arduino Library Managerから導入)
//   ※ ESP32-S3にはClassic Bluetoothが存在しないため、旧 M5Stack / M5Core2
//     ライブラリ(esp_bt_main.h に依存)は使用できない。M5Unifiedは
//     チップ非依存でCore/Core2/StickC/StickS3等をまとめて扱える。
//
// 現場でのチューニングはコード冒頭の Tuning parameters のみ書き換えれば良いようにしている。

#include <M5Unified.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>

// --- Tuning parameters (現場で書き換える判定パラメータ) ---
const float THRESHOLD_G = 0.15;           // 加速度検出閾値(重力成分を除いた合成加速度)
const int WINDOW_MS = 10000;              // 判定ウィンドウ長(この間の特徴量をまとめて送信)
const int NO_DETECTION_LIMIT_MS = 30000;  // これを超えて閾値検出がなければ「停止」判定

// --- Wi-Fi / Supabase 接続設定(現場ごとに書き換え) ---
const char* WIFI_SSID = "YOUR_WIFI_SSID";
const char* WIFI_PASSWORD = "YOUR_WIFI_PASSWORD";
const char* EDGE_FUNCTION_URL = "https://xxxxx.supabase.co/functions/v1/sensor-ingest";
const char* DEVICE_SHARED_SECRET = "xxxxx";  // Edge Function側の DEVICE_SHARED_SECRET と一致させる

// --- 固定識別子(equipment-01決め打ち) ---
const char* EQUIPMENT_ID = "press-01";
const char* DEVICE_ID = "equipment-01";

// --- センサーサンプリング / ハートビート間隔 ---
const int SAMPLE_INTERVAL_MS = 50;         // 加速度サンプリング周期
const int HEARTBEAT_INTERVAL_MS = 15000;   // ハートビート送信周期(判定結果とは独立)

// --- ウィンドウ集計用の状態 ---
unsigned long windowStartMillis = 0;
unsigned long lastDetectionMillis = 0;
unsigned long lastSampleMillis = 0;
unsigned long lastHeartbeatMillis = 0;
bool everDetectedSinceBoot = false;

double sumSquares = 0.0;
float peakG = 0.0;
unsigned long sampleCount = 0;

String windowStartIso;

void connectWiFi() {
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("connecting to WiFi");
  while (WiFi.status() != WL_CONNECTED) {
    delay(300);
    Serial.print(".");
  }
  Serial.println(" connected");
}

void ensureWiFi() {
  if (WiFi.status() != WL_CONNECTED) {
    connectWiFi();
  }
}

// 現時点のUTC ISO8601文字列を返す(NTP同期済み前提)
String nowIso() {
  time_t t = time(nullptr);
  struct tm tmStruct;
  gmtime_r(&t, &tmStruct);
  char buf[25];
  strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%SZ", &tmStruct);
  return String(buf);
}

void resetWindow() {
  sumSquares = 0.0;
  peakG = 0.0;
  sampleCount = 0;
  windowStartMillis = millis();
  windowStartIso = nowIso();
}

// センサー特徴量(RMS/ピーク/稼働判定)をEdge Functionへ送信
void sendSensorReading(float rms, float peak, bool isOperating, const String& windowEndIso) {
  ensureWiFi();

  StaticJsonDocument<256> doc;
  doc["type"] = "sensor";
  doc["equipment_id"] = EQUIPMENT_ID;
  doc["window_start"] = windowStartIso;
  doc["window_end"] = windowEndIso;
  doc["rms"] = rms;
  doc["peak"] = peak;
  doc["is_operating"] = isOperating;

  String payload;
  serializeJson(doc, payload);

  WiFiClientSecure client;
  client.setInsecure();  // PoC簡略化のため証明書検証は行わない

  HTTPClient http;
  http.begin(client, EDGE_FUNCTION_URL);
  http.addHeader("Content-Type", "application/json");
  http.addHeader("x-device-secret", DEVICE_SHARED_SECRET);

  int statusCode = http.POST(payload);
  Serial.printf("[sensor] POST status=%d body=%s\n", statusCode, payload.c_str());
  http.end();
}

// ハートビート送信(センサーとは分離: PC非経由でも「デバイス無応答」を検知できるように)
void sendHeartbeat() {
  ensureWiFi();

  StaticJsonDocument<128> doc;
  doc["type"] = "heartbeat";
  doc["device_id"] = DEVICE_ID;

  String payload;
  serializeJson(doc, payload);

  WiFiClientSecure client;
  client.setInsecure();

  HTTPClient http;
  http.begin(client, EDGE_FUNCTION_URL);
  http.addHeader("Content-Type", "application/json");
  http.addHeader("x-device-secret", DEVICE_SHARED_SECRET);

  int statusCode = http.POST(payload);
  Serial.printf("[heartbeat] POST status=%d\n", statusCode);
  http.end();
}

void setup() {
  auto cfg = M5.config();
  M5.begin(cfg);
  Serial.begin(115200);

  connectWiFi();

  // Supabaseへ送るタイムスタンプをUTCで生成するためNTP同期
  configTime(0, 0, "pool.ntp.org", "time.nist.gov");
  Serial.println("waiting for NTP time sync");
  while (time(nullptr) < 100000) {
    delay(200);
  }
  Serial.println("NTP time synced");

  unsigned long now = millis();
  lastDetectionMillis = now;
  lastSampleMillis = now;
  lastHeartbeatMillis = now;
  resetWindow();
}

void loop() {
  unsigned long now = millis();

  // --- 加速度サンプリング ---
  if (now - lastSampleMillis >= SAMPLE_INTERVAL_MS) {
    lastSampleMillis = now;

    float ax, ay, az;
    M5.Imu.getAccel(&ax, &ay, &az);

    // 合成加速度から静止時の重力成分(1G)を除いた動的加速度の大きさ
    float magnitude = sqrt(ax * ax + ay * ay + az * az);
    float dynamicAccel = fabs(magnitude - 1.0);

    bool detected = dynamicAccel > THRESHOLD_G;

    Serial.printf("accel=%.3f threshold=%.3f detected=%d\n", dynamicAccel, THRESHOLD_G, detected);

    if (detected) {
      lastDetectionMillis = now;
      everDetectedSinceBoot = true;
    }

    sumSquares += (double)dynamicAccel * (double)dynamicAccel;
    if (dynamicAccel > peakG) {
      peakG = dynamicAccel;
    }
    sampleCount++;
  }

  // --- 判定ウィンドウの締め処理・送信 ---
  if (now - windowStartMillis >= (unsigned long)WINDOW_MS) {
    float rms = sampleCount > 0 ? sqrt(sumSquares / sampleCount) : 0.0;
    // 起動直後でまだ一度も検出がない場合は「無検出期間」を起動時刻から起算する
    unsigned long sinceLastDetection = everDetectedSinceBoot ? (now - lastDetectionMillis) : (now - windowStartMillis);
    bool isOperating = sinceLastDetection < (unsigned long)NO_DETECTION_LIMIT_MS;

    String windowEndIso = nowIso();
    sendSensorReading(rms, peakG, isOperating, windowEndIso);

    resetWindow();
  }

  // --- ハートビート送信(判定結果とは独立した周期) ---
  if (now - lastHeartbeatMillis >= (unsigned long)HEARTBEAT_INTERVAL_MS) {
    lastHeartbeatMillis = now;
    sendHeartbeat();
  }
}
