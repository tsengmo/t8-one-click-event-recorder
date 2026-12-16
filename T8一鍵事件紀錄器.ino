/*
 * T8 一鍵事件紀錄器：如廁／進食／突發事件
 * 115智慧雨林人才培育計畫｜STEM專題
 * 零件：ESP32 + 10k旋鈕 + 4按鍵 + 0.96"OLED(I2C)
 * 用法：旋鈕選長輩代號(01~20)，按鍵一鍵記錄時間並上傳
 */
#include <WiFi.h>
#include <PubSubClient.h>
#include <Adafruit_SSD1306.h>
#include <time.h>

// ===== 必改設定 =====
const char* WIFI_SSID = "YOUR_WIFI_SSID";
const char* WIFI_PASS="YOUR_WIFI_PASSWORD";
const char* MQTT_IP = "broker.emqx.io"; // 公開 MQTT broker，儀表板/APK/EXE 訂閱同一個；原區網 broker 為 192.168.0.100
const int   MAX_CODE  = 20;   // 長輩人數(代號01~20)

// ===== 腳位(按鍵另一端都接GND) =====
const int PIN_POT = 34;                 // 旋鈕中腳(兩端接5V/GND)
const int PIN_BTN[4] = {25, 26, 27, 32}; // 如廁/進食/突發/清空
const char* BTN_EV[4] = {"toilet", "meal", "alert", "clear"};

Adafruit_SSD1306 oled(128, 64, &Wire, -1); // SDA=21, SCL=22
WiFiClient net;
PubSubClient mqtt(net);

int code = 1;
bool lastBtn[4] = {true, true, true, true};  // 初值true防開機誤觸
unsigned long lastDebounce[4] = {0, 0, 0, 0};
char timeStr[6];
char codeStr[4];

// 取得目前時間 HH:MM
void nowStr() {
  time_t t = time(nullptr);
  struct tm* lt = localtime(&t);
  snprintf(timeStr, 6, "%02d:%02d", lt->tm_hour, lt->tm_min);
}

void setup() {
  Serial.begin(115200);
  Wire.begin(21, 22);
  oled.begin(SSD1306_SWITCHCAPVCC, 0x3C);
  oled.setTextSize(1);

  for (int i = 0; i < 4; i++) pinMode(PIN_BTN[i], INPUT_PULLUP);

  WiFi.begin(WIFI_SSID, WIFI_PASS);
  while (WiFi.status() != WL_CONNECTED) delay(300);

  configTz("UTC+8");                 // 台北時區
  configTime(0, 0, "pool.ntp.org");  // 時間同步
  mqtt.setServer(MQTT_IP, 1883);
}

void loop() {
  if (!mqtt.connected()) {
    delay(500);
    mqtt.connect("t8_logger");
  }
  mqtt.loop();

  // 旋鈕選代號(ESP32類比0~4095 → 1~MAX_CODE)
  code = map(constrain(analogRead(PIN_POT), 0, 4095), 0, 4095, 1, MAX_CODE);
  snprintf(codeStr, sizeof(codeStr), "%02d", code);

  // 按鍵(按下為LOW，防抖300ms)
  for (int i = 0; i < 4; i++) {
    bool now = digitalRead(PIN_BTN[i]) == LOW;
    if (now && !lastBtn[i] && millis() - lastDebounce[i] > 300) {
      lastDebounce[i] = millis();
      nowStr();
      String msg = String("{\"code\":\"") + codeStr
                 + String("\",\"ev\":\"") + BTN_EV[i]
                 + String("\",\"time\":\"") + timeStr + "\"}";
      mqtt.publish("t8/event", msg.c_str());
      Serial.println(String(BTN_EV[i]) + " #" + codeStr + " " + timeStr);
    }
    lastBtn[i] = now;
  }

  nowStr();
  oled.clearDisplay();
  oled.setCursor(0, 0);  oled.print("Elder:  "); oled.println(codeStr);
  oled.setCursor(0, 16); oled.print("Time:   "); oled.println(timeStr);
  oled.setCursor(0, 32); oled.print("1toilet 2meal");
  oled.setCursor(0, 48); oled.print("3alert  4clear");
  oled.display();
  delay(100);
}
