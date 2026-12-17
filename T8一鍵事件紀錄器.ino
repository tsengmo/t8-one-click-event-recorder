/*
 * T8 一鍵事件紀錄器：如廁／進食／突發事件
 * 115智慧雨林人才培育計畫｜STEM專題
 * 零件：ESP32 + 10k旋鈕 + 4按鍵 + 0.96"OLED(I2C)
 * 用法：旋鈕選長輩代號(01~20)，按鍵一鍵記錄時間並上傳
 * 三層配網：Preferences 記憶 → DEFAULT_WIFI_LIST 預設清單 → WiFiManager 熱點 T8-Setup（繁中配網頁）；
 * 儀表板可經 MQTT 遠端掃描/切換 Wi-Fi，長按 BOOT 3 秒清除配網。需安裝 WiFiManager（tzapu）函式庫。
 */
#include <WiFi.h>
#include <WiFiManager.h>   // tzapu/WiFiManager（Arduino 程式庫管理員安裝）
#include <Preferences.h>
#include <PubSubClient.h>
#include <Adafruit_SSD1306.h>
#include <time.h>

// ===== 必改設定 =====
// ===== Wi-Fi 三層配網（免改程式換 Wi-Fi）=====
// 1) Preferences 記住上次成功連上的 Wi-Fi（配網/遠端切換成功時寫入）
// 2) DEFAULT_WIFI_LIST 預設清單（公開版只有 placeholder，會自動跳過；
//    自己燒錄版可填家裡/常用熱點，但切勿把真密碼推上公開 repo）
// 3) WiFiManager 熱點 T8-Setup（密碼 12345678，192.168.4.1）
// 已連網時可用儀表板「Wi-Fi 設定」經 MQTT 遠端掃描/切換
// （CMD_SCAN_WIFI / CMD_SET_WIFI:ssid|pass，失敗自動退回原 Wi-Fi）。
// 長按 BOOT 鍵（GPIO0）3 秒清除所有配網紀錄並重啟。
// 注意：配網熱點開啟期間（最長 180 秒）主迴圈暫停，配網完成或逾時後恢復。
struct WifiCred { const char* ssid; const char* pass; };
const WifiCred DEFAULT_WIFI_LIST[] = {
  { "YOUR_WIFI_SSID", "YOUR_WIFI_PASSWORD" },
};
const char* SETUP_AP_NAME = "T8-Setup";  // 第 3 層配網熱點
const char* SETUP_AP_PASS = "12345678";
#define BOOT_PIN 0                     // BOOT 鍵，長按 3 秒重置配網
// WiFiManager 配網頁繁體中文：setTitle 設中文標題，並注入 JS 把
// Configure WiFi/Info/Exit/Update/Save/Back 等按鈕與標籤替換成繁中
// （只注入 script、不注入 style，避免覆蓋原 CSS；SSID 名稱等動態內容不翻譯）。
const char* WM_ZH_SCRIPT = R"WM(<script>(function(){var exact={"Configure WiFi":"設定 Wi-Fi","Configure":"設定","Info":"裝置資訊","Exit":"離開","Update":"更新韌體","Save":"儲存","Back":"返回","Scan":"掃描","Refresh":"重新掃描","Password":"密碼","SSID":"Wi-Fi 名稱（SSID）","Erase":"清除設定","Reset":"重置","Restart":"重新啟動","Setup":"設定","Network":"網路","Networks":"網路","Signal":"訊號","Quality":"品質","Encryption":"加密","Open":"開放","Channel":"頻道","Yes":"是","No":"否","Connected":"已連線","Connecting":"連線中"};var subs=[["WiFi Configuration","Wi-Fi 設定"],["Configure WiFi","設定 Wi-Fi"],["No AP set","尚未設定 Wi-Fi"],["Credentials Saved","設定已儲存，裝置將重新連線"],["Failed to connect","連線失敗，請確認密碼"],["Please wait","請稍候"],["Chip ID","晶片 ID"],["Flash Size","Flash 大小"],["Free Heap","可用記憶體"],["Sketch Size","程式大小"],["Free Sketch Space","程式可用空間"],["MAC Address","MAC 位址"],["IP Address","IP 位址"],["Subnet Mask","子網路遮罩"],["Gateway","閘道"],["Hostname","主機名稱"],["Access Point","存取點"],["WiFiManager","Wi-Fi 配網"]];function tr(s){if(!s)return s;var t=s.trim();if(exact[t])return s.replace(t,exact[t]);var o=s;for(var i=0;i<subs.length;i++){o=o.split(subs[i][0]).join(subs[i][1]);}return o;}function run(){if(!document.body)return;var w=document.createTreeWalker(document.body,NodeFilter.SHOW_TEXT);var n;while(n=w.nextNode()){var v=tr(n.nodeValue);if(v!==n.nodeValue)n.nodeValue=v;}document.querySelectorAll("input,button").forEach(function(e){if(e.value)e.value=tr(e.value);if(e.placeholder)e.placeholder=tr(e.placeholder);});document.title=tr(document.title);}if(document.readyState==="loading"){document.addEventListener("DOMContentLoaded",run);}else{run();}setTimeout(run,600);setTimeout(run,1800);})();</script>)WM";
const char* MQTT_IP = "broker.emqx.io"; // 公開 MQTT broker，儀表板/APK/EXE 訂閱同一個；原區網 broker 為 192.168.0.100
const int   MAX_CODE  = 20;   // 長輩人數(代號01~20)

// ===== 腳位(按鍵另一端都接GND) =====
const int PIN_POT = 34;                 // 旋鈕中腳(兩端接5V/GND)
const int PIN_BTN[4] = {25, 26, 27, 32}; // 如廁/進食/突發/清空
const char* BTN_EV[4] = {"toilet", "meal", "alert", "clear"};

Adafruit_SSD1306 oled(128, 64, &Wire, -1); // SDA=21, SCL=22
WiFiClient net;
PubSubClient mqtt(net);

WiFiManager wifiManager;
Preferences prefs;
String currentSsid = "";       // 目前（上次成功）連上的 Wi-Fi，背景重連用
String currentPass = "";
String pendingWifiResult = ""; // 切換結果待 MQTT 重連後回報儀表板
unsigned long tNetRetry = 0;
unsigned long tBootPress = 0;

// 三層配網 / MQTT 遠端切換（實作在檔尾）
bool tryConnectWifi(const String& ssid, const String& pass, unsigned long timeoutMs);
void saveWifiCred(const String& ssid, const String& pass);
void setup_wifi();
void handleScanWifi();
void handleSetWifi(const String& arg);
void checkBootReset();
void serviceNetwork();
void onMsg(char* topic, byte* p, unsigned int l);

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

  pinMode(BOOT_PIN, INPUT_PULLUP);
  setup_wifi();  // 三層配網：記憶 → 預設清單 → T8-Setup 熱點

  configTz("UTC+8");                 // 台北時區
  configTime(0, 0, "pool.ntp.org");  // 時間同步
  mqtt.setServer(MQTT_IP, 1883);
  mqtt.setCallback(onMsg);
  mqtt.setBufferSize(1024);  // WIFI_LIST 清單較長，預設 256 不夠
}

void loop() {
  serviceNetwork();  // Wi-Fi/MQTT 背景重連 + 訂閱 cmd topic
  checkBootReset();  // BOOT 長按 3 秒清除配網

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

// ======================= 三層配網 / MQTT 遠端切換 =======================
// MQTT 下行指令（topic t8/event/cmd）：
//   CMD_SCAN_WIFI                    掃描周遭 Wi-Fi，回 WIFI_LIST 清單到 t8/event
//   CMD_SET_WIFI:<ssid>|<password>   切換 Wi-Fi，失敗退回原網路
void onMsg(char* topic, byte* p, unsigned int l) {
  char buf[192];  // ssid(32) + '|' + password(63) + 指令前綴
  unsigned int n = l < sizeof(buf) - 1 ? l : sizeof(buf) - 1;
  memcpy(buf, p, n);
  buf[n] = '\0';
  String msg(buf);
  if (msg == "CMD_SCAN_WIFI") { handleScanWifi(); return; }
  if (msg.startsWith("CMD_SET_WIFI:")) { handleSetWifi(msg.substring(13)); return; }
}

// 背景維持 Wi-Fi / MQTT 連線（非阻塞，連不上每 5 秒重試，不卡主迴圈）
void serviceNetwork() {
  unsigned long now = millis();
  if (WiFi.status() != WL_CONNECTED) {
    // 背景重連上次成功的 Wi-Fi；從未配網成功（currentSsid 空）就離線運作，
    // 重開機或長按 BOOT 重置後會再進三層配網。
    if (currentSsid.length() > 0 && now - tNetRetry >= 5000UL) {
      tNetRetry = now;
      WiFi.disconnect();
      WiFi.begin(currentSsid.c_str(), currentPass.c_str());
    }
    return;
  }
  if (!mqtt.connected()) {
    if (now - tNetRetry >= 5000UL) {
      tNetRetry = now;
      if (mqtt.connect("t8_logger")) {
        mqtt.subscribe("t8/event/cmd");
        Serial.println("[OK] MQTT 已連線，已訂閱 cmd topic");
        if (pendingWifiResult.length() > 0) {  // Wi-Fi 切換結果補回報
          mqtt.publish("t8/event", pendingWifiResult.c_str());
          pendingWifiResult = "";
        }
      }
    }
    return;
  }
  mqtt.loop();
}

// 試連一組 Wi-Fi，逾時回 false
bool tryConnectWifi(const String& ssid, const String& pass, unsigned long timeoutMs) {
  if (ssid.length() == 0) return false;
  Serial.printf("[Wi-Fi] 試連 %s ...\n", ssid.c_str());
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  delay(100);
  WiFi.begin(ssid.c_str(), pass.c_str());
  unsigned long t0 = millis();
  while (millis() - t0 < timeoutMs) {
    if (WiFi.status() == WL_CONNECTED) {
      Serial.printf("[Wi-Fi] 已連上 %s，IP=%s\n", ssid.c_str(),
                    WiFi.localIP().toString().c_str());
      return true;
    }
    delay(50);
  }
  Serial.printf("[Wi-Fi] %s 連線逾時\n", ssid.c_str());
  return false;
}

void saveWifiCred(const String& ssid, const String& pass) {
  prefs.begin("t8wifi", false);
  prefs.putString("ssid", ssid);
  prefs.putString("pass", pass);
  prefs.end();
  currentSsid = ssid;
  currentPass = pass;
}

void setup_wifi() {
  WiFi.mode(WIFI_STA);
  // 第 1 層：Preferences 記住的上次成功網路（10 秒）
  prefs.begin("t8wifi", true);
  String savedSsid = prefs.getString("ssid", "");
  String savedPass = prefs.getString("pass", "");
  prefs.end();
  if (savedSsid.length() > 0 && tryConnectWifi(savedSsid, savedPass, 10000UL)) {
    currentSsid = savedSsid;
    currentPass = savedPass;
    return;
  }
  // 第 2 層：預設清單逐組試（每組 10 秒，跳過 placeholder 與已試過的）
  for (size_t i = 0; i < sizeof(DEFAULT_WIFI_LIST) / sizeof(DEFAULT_WIFI_LIST[0]); i++) {
    String ssid = DEFAULT_WIFI_LIST[i].ssid;
    if (ssid.startsWith("YOUR_") || ssid == savedSsid) continue;
    if (tryConnectWifi(ssid, DEFAULT_WIFI_LIST[i].pass, 10000UL)) {
      saveWifiCred(ssid, DEFAULT_WIFI_LIST[i].pass);
      return;
    }
  }
  // 第 3 層：WiFiManager 配網熱點（手機連 T8-Setup → 192.168.4.1，繁中介面）
  // 此期間主迴圈暫停（最長 180 秒），配網成功或逾時後恢復。
  Serial.println("[Wi-Fi] 進入配網模式：手機連熱點 T8-Setup（密碼 12345678）");
  wifiManager.setTitle("T8 一鍵事件紀錄器配網");
  wifiManager.setCustomHeadElement(WM_ZH_SCRIPT);
  wifiManager.setConfigPortalTimeout(180);
  wifiManager.setConnectTimeout(15);
  if (wifiManager.startConfigPortal(SETUP_AP_NAME, SETUP_AP_PASS)) {
    saveWifiCred(WiFi.SSID(), WiFi.psk());
    Serial.printf("[Wi-Fi] 配網完成，已儲存 %s\n", currentSsid.c_str());
  } else {
    Serial.println("[Wi-Fi] 配網逾時/失敗，離線運作；重開機或長按 BOOT 3 秒可再配網");
    WiFi.mode(WIFI_STA);
  }
}

// 遠端掃描：回傳 "WIFI_LIST:\n<ssid1>\n<ssid2>..."（依訊號強度、去重、最多 20 個）
// 發到既有狀態 topic，儀表板以 WIFI_LIST: 前綴辨識，不影響原數據流。
void handleScanWifi() {
  Serial.println("[Wi-Fi] 遠端掃描中...");
  int n = WiFi.scanNetworks();
  String out = "WIFI_LIST:";
  int added = 0;
  bool used[64] = { false };
  for (int round = 0; round < n && added < 20; round++) {
    int best = -1;
    for (int i = 0; i < n && i < 64; i++) {
      if (used[i] || WiFi.SSID(i).length() == 0) continue;
      if (best < 0 || WiFi.RSSI(i) > WiFi.RSSI(best)) best = i;
    }
    if (best < 0) break;
    used[best] = true;
    String ssid = WiFi.SSID(best);
    if (out.indexOf("\n" + ssid + "\n") >= 0) continue;  // 去重（同名多 AP）
    out += "\n" + ssid;
    added++;
  }
  WiFi.scanDelete();
  mqtt.publish("t8/event", out.c_str());
  Serial.printf("[Wi-Fi] 掃描回傳 %d 個網路\n", added);
}

// 遠端切換：試連新 Wi-Fi 15 秒，成功寫 Preferences；失敗退回原 Wi-Fi。
// 切換期間 MQTT 會斷線，結果存 pendingWifiResult，MQTT 重連後補發
// WIFI_SWITCH_OK:<ssid> / WIFI_SWITCH_FAIL 給儀表板。
void handleSetWifi(const String& arg) {
  int sep = arg.indexOf('|');
  if (sep <= 0) {
    if (mqtt.connected()) mqtt.publish("t8/event", "WIFI_SWITCH_FAIL");
    else pendingWifiResult = "WIFI_SWITCH_FAIL";
    return;
  }
  String newSsid = arg.substring(0, sep);
  String newPass = arg.substring(sep + 1);
  String oldSsid = currentSsid;
  String oldPass = currentPass;
  Serial.printf("[Wi-Fi] 遠端切換到 %s ...\n", newSsid.c_str());
  if (mqtt.connected()) mqtt.disconnect();
  if (tryConnectWifi(newSsid, newPass, 15000UL)) {
    saveWifiCred(newSsid, newPass);
    pendingWifiResult = "WIFI_SWITCH_OK:" + newSsid;
    Serial.println("[Wi-Fi] 切換成功，已儲存");
  } else {
    Serial.println("[Wi-Fi] 切換失敗，退回原 Wi-Fi");
    if (oldSsid.length() > 0) tryConnectWifi(oldSsid, oldPass, 10000UL);
    pendingWifiResult = "WIFI_SWITCH_FAIL";
  }
  tNetRetry = 0;  // 讓 serviceNetwork 立刻重連 MQTT 並補發結果（millis 已大於 5 秒時）
}

// BOOT 鍵（GPIO0）長按 3 秒：清除 Preferences + WiFiManager 設定並重啟進配網
void checkBootReset() {
  unsigned long now = millis();
  if (digitalRead(BOOT_PIN) == LOW) {
    if (tBootPress == 0) tBootPress = now;
    else if (now - tBootPress >= 3000UL) {
      Serial.println("[重置] BOOT 長按 3 秒，清除配網紀錄並重啟");
      prefs.begin("t8wifi", false);
      prefs.clear();
      prefs.end();
      wifiManager.resetSettings();
      delay(300);
      ESP.restart();
    }
  } else {
    tBootPress = 0;
  }
}
