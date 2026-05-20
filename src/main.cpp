#include <Arduino.h>
#include <Wire.h>
#include <U8g2lib.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <ArduinoJson.h>

U8G2_SSD1306_128X64_NONAME_F_HW_I2C u8g2(U8G2_R0, U8X8_PIN_NONE);

// ビルド時に fetch_cert.py が自動生成（ROOT_CA を定義）
#include "root_ca.h"

const unsigned long WEATHER_INTERVAL = 15UL * 60UL * 1000UL;
const int SCROLL_SPEED = 2; 

float    gRainfall    = -1.0f; // 現在の降水量 mm/h（-1 = 未取得）
String   gStatus      = "起動中...";
String   gScrollMsg   = "データ取得中...";
int      gScrollX     = 128;
int      gScrollW     = 0;
bool     gBlink       = false;
bool     gWiFiOK      = false;
uint32_t gLastBlink   = 0;
uint32_t gLastFetch   = 0;

// 降水量 mm/hを表示ラベルに変換
// 10mm未満は気象庁の公式区分外
const char* rainfallLabel(float r) {
  if (r < 0.0f)    return "---";
  if (r < 0.001f)  return "雨なし";
  if (r < 1.0f)    return "小雨";
  if (r < 3.0f)    return "弱い雨";
  if (r < 10.0f)   return "並の雨";
  if (r < 20.0f)   return "やや強い雨";
  if (r < 30.0f)   return "強い雨";
  if (r < 50.0f)   return "激しい雨";
  if (r < 80.0f)   return "非常に激しい雨";
  return "猛烈な雨";
}

// スクロールメッセージを更新
void setScrollMsg(const String& msg) {
  gScrollMsg = msg;
  u8g2.setFont(u8g2_font_b16_t_japanese1);
  gScrollW = u8g2.getUTF8Width(msg.c_str());
  gScrollX = 128;
}

// Yahoo!気象情報API から降水量・予報を取得
bool fetchWeather() {
  char url[300];
  snprintf(url, sizeof(url),
    "https://map.yahooapis.jp/weather/V1/place"
    "?coordinates=%.4f,%.4f&appid=%s&output=json&interval=10",
    LONGITUDE, LATITUDE, YAHOO_APP_ID);

  WiFiClientSecure client;
  client.setCACert(ROOT_CA);

  HTTPClient http;
  http.begin(client, url);
  int code = http.GET();

  if (code != HTTP_CODE_OK) {
    http.end();
    return false;
  }

  // レスポンス全体を文字列で受け取り、接続を先に閉じてからパース
  String rawJson = http.getString();
  http.end();

  DynamicJsonDocument doc(8192);
  DeserializationError err = deserializeJson(doc, rawJson);
  if (err) return false;

  JsonArray arr = doc["Feature"][0]["Property"]["WeatherList"]["Weather"].as<JsonArray>();
  if (arr.isNull()) return false;

  gRainfall = -1.0f;
  String forecast = "";

  for (JsonObject w : arr) {
    const char* type = w["Type"] | "";
    float rain = w["Rainfall"] | 0.0f;
    const char* date = w["Date"] | "";

    // strcmpで比較
    if (strcmp(type, "observation") == 0) {
      gRainfall = rain;
    } else if (strcmp(type, "forecast") == 0 && strlen(date) >= 12) {
      // オーバーバッファリードを防ぐため、dateの長さをチェックしてからアクセス
      char buf[20];
      snprintf(buf, sizeof(buf), " %c%c:%c%c → %.1fmm/h", date[8], date[9], date[10], date[11], rain);
      forecast += buf;
    }
  }

  gStatus = rainfallLabel(gRainfall);

  if (!forecast.isEmpty()) {
    setScrollMsg(forecast + "  ");
  } else {
    setScrollMsg("予報データなし");
  }
  return true;
}

// WiFiに接続
void connectWiFi() {
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  for (int i = 0; i < 30 && WiFi.status() != WL_CONNECTED; i++) {
    delay(500);
  }
  gWiFiOK = (WiFi.status() == WL_CONNECTED);
}

void drawDisplay() {
  u8g2.clearBuffer();

  // ヘッダー
  u8g2.setFont(u8g2_font_b16_t_japanese1);
  // 点滅インジケータ
  if (gBlink) u8g2.drawBox(2, 2, 5, 14); 
  u8g2.drawUTF8(12, 16, "天気");
  if (!gWiFiOK) {
    u8g2.setFont(u8g2_font_6x10_tf);
    u8g2.drawStr(104, 14, "NoWF");
  }
  // ヘッダー下の区切り線
  u8g2.drawHLine(0, 18, 128);

  u8g2.setFont(u8g2_font_b16_t_japanese1);
  u8g2.drawUTF8(4, 40, gStatus.c_str());

  if (gRainfall >= 0.0f) {
    char buf[12];
    snprintf(buf, sizeof(buf), "%.1fmm/h", gRainfall);
    u8g2.setFont(u8g2_font_6x10_tf);
    u8g2.drawStr(128 - u8g2.getStrWidth(buf) - 2, 40, buf);
  }

  u8g2.setFont(u8g2_font_b16_t_japanese1);
  u8g2.drawUTF8(gScrollX, 60, gScrollMsg.c_str());

  u8g2.sendBuffer(); // バッファをOLEDに転送
}

void setup() {
  u8g2.begin();
  u8g2.enableUTF8Print();

  gStatus = "WiFi接続";
  setScrollMsg("接続中...");
  drawDisplay();

  connectWiFi();

  if (gWiFiOK) {
    gStatus = "取得中";
    setScrollMsg("天気情報取得中...");
    drawDisplay();
    if (!fetchWeather()) {
      gStatus = "API失敗";
      setScrollMsg("天気データを取得できません");
    }
  } else {
    gStatus = "WiFi失敗";
    setScrollMsg("WiFiに接続できません");
  }

  gLastFetch = millis();
}

void loop() {
  uint32_t now = millis();

  if (now - gLastBlink > 500) {
    gBlink     = !gBlink;
    gLastBlink = now;
  }

  if (now - gLastFetch > WEATHER_INTERVAL) {
    if (!gWiFiOK) connectWiFi();
    if (gWiFiOK) fetchWeather();
    gLastFetch = now;
  }

  drawDisplay();

  // 予報テキストをスクロール
  if (gScrollW > 0) {
    gScrollX -= SCROLL_SPEED;
    if (gScrollX + gScrollW < 0) gScrollX = 128;
  }

  delay(16);
}
