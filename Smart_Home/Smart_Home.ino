#include <ESP8266WiFi.h>
#include <WiFiClientSecureBearSSL.h>
#include <ESP8266HTTPClient.h>
#include <ArduinoJson.h>
#include <DHT.h>
#include <time.h>
// --- THƯ VIỆN U8G2 (MỚI) ---
#include <U8g2lib.h>
#include <Wire.h>

// --- CẤU HÌNH MÀN HÌNH (QUAN TRỌNG) ---
// Sử dụng Constructor SW_I2C để ép cứng chân D1, D2 -> Chống nhiễu tuyệt đối
// Cấu trúc: U8G2_DRIVER_MODEL_MEMORY_TYPE(ROTATION, CLOCK, DATA, RESET)
U8G2_SSD1306_128X64_NONAME_F_SW_I2C u8g2(U8G2_R0, /* clock=*/ D1, /* data=*/ D2, /* reset=*/ U8X8_PIN_NONE);

#include "secrets.h"

// ---------- ĐỊNH NGHĨA CHÂN ----------
#define ACTUATOR_PIN D0
#define DHTPIN       D4
#define DHTTYPE      DHT11

#define TRIG_PIN     D5
#define ECHO_PIN     D6
#define FLAME_PIN    D7
#define BUZZER_PIN   D8
#define RGB_GREEN_PIN D3
#define GAS_PIN      A0

// Cấu hình ngưỡng
#define GAS_THRESHOLD 400
#define OCCUPANCY_THRESHOLD 100

DHT dht(DHTPIN, DHTTYPE);

const unsigned long PERIODIC_SEND_MS = 3000;
const unsigned long CONTROL_POLL_MS = 2000;

unsigned long lastSend = 0;
unsigned long lastPoll = 0;

bool lastFlame = false;
bool lastGas = true;
bool lastOccupied = false;

WiFiClientSecure client;

long measureDistanceCm() {
  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(2);
  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG_PIN, LOW);
  long duration = pulseIn(ECHO_PIN, HIGH, 25000);
  if (duration == 0) return 400;
  return duration * 0.034 / 2;
}

// --- HÀM HIỂN THỊ DÙNG U8G2 ---
void updateDisplay(float temp, float hum, bool flame, bool hasGas) {
  u8g2.clearBuffer();          // Xóa bộ nhớ đệm

  // 1. CÓ LỬA (Cảnh báo cực lớn)
  if (flame) {
    u8g2.drawFrame(0, 0, 128, 64); // Vẽ khung viền

    u8g2.setFont(u8g2_font_ncenB14_tr); // Font đậm to
    u8g2.setCursor(15, 20);
    u8g2.print("CANH BAO");

    u8g2.setFont(u8g2_font_helvB18_tr); // Font cực to
    u8g2.setCursor(10, 50);
    u8g2.print("CO LUA!");
  }
  // 2. CÓ GAS (Nguy hiểm)
  else if (hasGas == true) {
    u8g2.drawFrame(0, 0, 128, 64);

    u8g2.setFont(u8g2_font_ncenB14_tr);
    u8g2.setCursor(5, 20);
    u8g2.print("NGUY HIEM!");

    u8g2.setFont(u8g2_font_ncenB10_tr);
    u8g2.setCursor(10, 40);
    u8g2.print("RO RI");
    u8g2.setCursor(10, 58);
    u8g2.print("KHI GA");
  }
  // 3. BÌNH THƯỜNG
  else {
    // Header
    u8g2.setFont(u8g2_font_6x10_tf); // Font nhỏ gọn
    u8g2.setCursor(30, 10);
    u8g2.print("SMART HOME");
    u8g2.drawLine(0, 12, 128, 12); // Kẻ đường ngang

    // Nhiệt độ
    u8g2.setFont(u8g2_font_6x10_tf);
    u8g2.setCursor(0, 28);
    u8g2.print("Nhiet do:");

    u8g2.setFont(u8g2_font_ncenB14_tr); // Số to
    u8g2.setCursor(75, 30);
    u8g2.print((int)temp);
    u8g2.print(" C");

    // Độ ẩm
    u8g2.setFont(u8g2_font_6x10_tf);
    u8g2.setCursor(0, 55);
    u8g2.print("Do am:   ");

    u8g2.setFont(u8g2_font_ncenB14_tr); // Số to
    u8g2.setCursor(75, 57);
    u8g2.print((int)hum);
    u8g2.print("%");
  }

  u8g2.sendBuffer(); // Đẩy dữ liệu ra màn hình
}

void setup() {
  Serial.begin(115200);
  client.setInsecure();
  // --- KHỞI ĐỘNG U8G2 ---
  u8g2.begin();
  u8g2.enableUTF8Print(); // Hỗ trợ in chuỗi (tùy chọn)

  // Setup chân
  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);
  pinMode(FLAME_PIN, INPUT);
  pinMode(ACTUATOR_PIN, OUTPUT); digitalWrite(ACTUATOR_PIN, LOW);
  pinMode(RGB_GREEN_PIN, OUTPUT); digitalWrite(RGB_GREEN_PIN, LOW);
  pinMode(BUZZER_PIN, OUTPUT); digitalWrite(BUZZER_PIN, LOW);

  dht.begin();

  // Màn hình chờ WiFi
  u8g2.clearBuffer();
  u8g2.setFont(u8g2_font_6x10_tf);
  u8g2.setCursor(10, 30);
  u8g2.print("Connecting WiFi...");
  u8g2.sendBuffer();

  // WiFi
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }

  // Báo WiFi OK
  u8g2.clearBuffer();
  u8g2.setCursor(20, 20);
  u8g2.print("WiFi Connected!");
  u8g2.setCursor(10, 40);
  u8g2.print(WiFi.localIP());
  u8g2.sendBuffer();
  delay(2000);

  client.setInsecure();

  configTime(7 * 3600, 0, "pool.ntp.org", "time.nist.gov");
  Serial.println("\nDang dong bo gio...");
  // Chờ cập nhật giờ (quan trọng)
  while (time(nullptr) < 1000) {
    delay(100);
    Serial.print(".");
  }
  Serial.println("\nDa co gio chuan!");
}

String buildSensorJson(float temp, float hum, long dist, bool flame, bool hasGas, bool isOccupied) {
  StaticJsonDocument<256> doc;
  doc["temperature"] = temp;
  doc["humidity"] = hum;
  doc["distance_cm"] = dist;
  doc["flame"] = flame;
  doc["gas"] = hasGas;
  doc["occupied"] = isOccupied;

  time_t now = time(nullptr);
  doc["last_update_unix"] = now;
  String out;
  serializeJson(doc, out);
  return out;
}

void sendSensorData(float temp, float hum, long dist, bool flame, bool hasGas, bool isOccupied) {
  if (WiFi.status() != WL_CONNECTED) return;
  HTTPClient https;
  String url = String(FIREBASE_DB_URL) + "/devices/" + DEVICE_ID + "/sensors.json";
  String payload = buildSensorJson(temp, hum, dist, flame, hasGas, isOccupied);
  https.begin(client, url);
  https.addHeader("Content-Type", "application/json");
  int httpCode = https.PUT(payload);
  https.end();
}

void checkControls() {
  if (WiFi.status() != WL_CONNECTED) return;
  HTTPClient https;
  String url = String(FIREBASE_DB_URL) + "/devices/" + DEVICE_ID + "/controls.json";
  https.begin(client, url);
  int httpCode = https.GET();
  if (httpCode == HTTP_CODE_OK) {
    String payload = https.getString();
    StaticJsonDocument<256> doc;
    DeserializationError err = deserializeJson(doc, payload);
    if (!err) {
      bool rgb = doc["rgb_light"] | false;
      digitalWrite(RGB_GREEN_PIN, rgb ? HIGH : LOW);
    }
  }
  https.end();
}

void loop() {
  unsigned long now = millis();

  // 1. ĐỌC CẢM BIẾN
  float hum = dht.readHumidity();
  float temp = dht.readTemperature();
  if (isnan(hum) || isnan(temp)) { hum = 0; temp = 0; }

  long dist = measureDistanceCm();

  bool flame = (digitalRead(FLAME_PIN) == LOW) ? true : false;

  int gasRaw = analogRead(GAS_PIN);
  bool hasGas = (gasRaw > GAS_THRESHOLD) ? false : true;

  bool isOccupied = (dist < OCCUPANCY_THRESHOLD && dist > 0);

  // --- 2. CẬP NHẬT MÀN HÌNH (DÙNG U8G2) ---
  updateDisplay(temp, hum, flame, hasGas);

  // --- 3. LOGIC CÒI ---
  if (flame || hasGas == true ) {
      digitalWrite(BUZZER_PIN, HIGH);
  } else {
      digitalWrite(BUZZER_PIN, LOW);
  }

  // --- 4. LOGIC ACTUATOR ---
  if (isOccupied || flame || hasGas == false) {
      digitalWrite(ACTUATOR_PIN, HIGH);
  } else {
      digitalWrite(ACTUATOR_PIN, LOW);
  }

  // --- 5. GỬI FIREBASE ---
  if (flame != lastFlame || hasGas != lastGas || isOccupied != lastOccupied) {
      Serial.println(">>> TRẠNG THÁI THAY ĐỔI -> GỬI NGAY !!!");
      sendSensorData(temp, hum, dist, flame, hasGas, isOccupied);

      lastFlame = flame;
      lastGas = hasGas;
      lastOccupied = isOccupied;
      lastSend = now;
      delay(100);
  }
  else if (now - lastSend >= PERIODIC_SEND_MS) {
      lastSend = now;
      sendSensorData(temp, hum, dist, flame, hasGas, isOccupied);
  }

  if (now - lastPoll >= CONTROL_POLL_MS) {
    lastPoll = now;
    checkControls();
  }

  delay(50);
}