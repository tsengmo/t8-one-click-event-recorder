# T8 一鍵事件紀錄器

教育部 115 智慧雨林產業創生人才育成計畫｜Capstone 專題（韌體專用儲存庫）。本裝置是一台以 ESP32 為核心的一鍵事件紀錄器：照服員先轉動 10k 線性旋鈕選定長輩代號（01–20），再按一下對應按鍵，即可記錄如廁、進食或突發事件，ESP32 會自動加上時間戳記（台北時間，NTP 同步），並以 MQTT 上傳至後端；事件時間軸可作為每日統計表與 T1「AI 紀錄草稿」的資料來源，照服員只需補上事件經過，不必再手寫整筆紀錄。本儲存庫以 ESP32 韌體與說明文件為主，另附 MQTT 網頁儀表板 `index.html`。

## 網頁儀表板

- 線上儀表板（須先開 GitHub Pages）：https://tsengmo.github.io/t8-one-click-event-recorder/
- 訂閱 MQTT Topic `t8/event`（`wss://broker.emqx.io:8084/mqtt`），即時顯示最近事件、長輩代號與四種事件統計、事件時間軸；無資料時顯示 `--`。
- 韌體預設 Broker 為公開 `broker.emqx.io`（`MQTT_IP`），與儀表板相同；Wi-Fi 用下方三層配網，免改程式。事件為按鍵觸發才上傳，無定時心跳。

## Wi-Fi 三層配網（免改程式換 Wi-Fi）

韌體內建三層配網，換 Wi-Fi 不用改程式重新燒錄（需安裝 **WiFiManager（tzapu）** 函式庫，見下方函式庫清單）：

1. **記憶上次成功網路**：Preferences 記住上次成功連上的 Wi-Fi，開機先試連 10 秒。
2. **預設清單**：`DEFAULT_WIFI_LIST` 逐組試連（每組 10 秒）。公開版只有 placeholder（`YOUR_WIFI_SSID` / `YOUR_WIFI_PASSWORD`），程式會自動跳過；自己燒錄版可填家裡／常用熱點，但**真密碼切勿推上公開 repo**。
3. **配網熱點**：前兩層都連不上時，裝置開熱點 `T8-Setup`（密碼 `12345678`），手機連上後開 `192.168.4.1` 選網路輸密碼，成功後存入 Preferences。配網頁為繁體中文介面（中文標題＋按鈕／標籤中文化，如「設定 Wi-Fi／裝置資訊／離開／更新韌體」）。熱點開啟期間（最長 180 秒）主迴圈暫停，配網完成或逾時後恢復。

已連網時可用儀表板「Wi-Fi 設定」區塊遠端掃描／切換：儀表板送 `CMD_SCAN_WIFI` 到下行 topic `t8/event/cmd`，裝置回 `WIFI_LIST:` 清單到 `t8/event`；送 `CMD_SET_WIFI:<ssid>|<password>` 試連新 Wi-Fi 15 秒，成功寫入 Preferences 並回 `WIFI_SWITCH_OK:<ssid>`，失敗自動退回原 Wi-Fi 並回 `WIFI_SWITCH_FAIL`。本模組原本沒有下行 topic，新增下行 topic `t8/event/cmd`（既有 topic `t8/event` + `/cmd`）；掃描/切換結果回傳到既有狀態 topic `t8/event`。既有事件 payload 不變。

- **重置配網**：長按 BOOT 鍵（GPIO0）3 秒，清除所有配網紀錄並重啟進配網。
- **安全注意**：遠端切換的密碼經公開 MQTT broker（broker.emqx.io）傳輸，展示／家用可接受；客戶正式部署建議改私有 broker。
- ESP32 只支援 2.4 GHz Wi-Fi，配網時請選 2.4 GHz 網路。

## 檔案說明

| 檔案 | 說明 |
| --- | --- |
| `T8一鍵事件紀錄器.ino` | ESP32 韌體主程式（Arduino IDE 直接開啟即可編譯上傳） |
| `docs/程式及步驟.md` | 原始說明文件：零件清單、接線腳位表、接線步驟、Arduino IDE 設定、程式邏輯、測試方法、常見問題與延伸應用 |

## 硬體接線

零件：ESP32 DevKit V1 開發板 ×1（USB 供電）、10k 線性旋鈕 ×1、輕觸按鍵 6×6mm ×4、0.96 吋 OLED 顯示模組 128×64（I2C SSD1306）×1、麵包板與跳線 ×1 組。

| 零件端 | 接到 ESP32 | 說明 |
| --- | --- | --- |
| 旋鈕 左腳 | 5V | — |
| 旋鈕 右腳 | GND | — |
| 旋鈕 中腳 | GPIO34 | 類比讀值（0–4095 線性對應代號 01–20） |
| 按鍵 1（ 如廁）一腳 | GPIO25 | 另一端接 GND |
| 按鍵 2（進食）一腳 | GPIO26 | 另一端接 GND |
| 按鍵 3（突發）一腳 | GPIO27 | 另一端接 GND |
| 按鍵 4（清空）一腳 | GPIO32 | 另一端接 GND |
| OLED VCC | 3.3V | — |
| OLED GND | GND | — |
| OLED SCL | GPIO22 | — |
| OLED SDA | GPIO21 | — |

接線注意事項：

- 4 個按鍵的另一端皆共接 GND，程式使用內部上拉電阻（`INPUT_PULLUP`），不需外加電阻；按鍵應為「按下導通」型，按下時讀到 LOW。
- 旋鈕務必使用 10k 線性旋鈕，中腳接 GPIO34；若代號跳動，先檢查旋鈕型式與中腳接線。
- OLED 為 I2C SSD1306，位址 `0x3C`，SDA = GPIO21、SCL = GPIO22。
- 外殼建議使用壓克力：易清潔、防潑水，可牆面固定。

### 旋鈕與按鍵對應

- 旋鈕：類比讀值 0–4095 線性對應長輩代號 01–20（`MAX_CODE = 20`，可依長輩人數修改）。
- 按鍵 1 → `toilet`（如廁）、按鍵 2 → `meal`（進食）、按鍵 3 → `alert`（突發）、按鍵 4 → `clear`（清空）。
- 按鍵採下降沿觸發，防抖 300ms；開機時按鍵狀態初值設為 `true`，避免開機誤觸。
- OLED 即時顯示目前代號（`Elder: 01`–`20`）與時間（`Time: HH:MM`），以及四個按鍵的功能提示（`1toilet 2meal` / `3alert 4clear`）。

### MQTT 主題與訊息格式

- 主題：`t8/event`，MQTT 伺服器埠號 1883，客戶端 ID 為 `t8_logger`。
- 訊息為 JSON，例如：`{"code":"03","ev":"toilet","time":"14:32"}`
  - `code`：長輩代號，兩位數字字串（`"01"`–`"20"`）
  - `ev`：事件類型，`toilet` / `meal` / `alert` / `clear`
  - `time`：事件時間 `HH:MM`（台北時間，NTP 同步）
- 對應痛點：痛點 14「如廁次數紀錄」、痛點 4「突發事件事後回溯紀錄」；其中突發事件（`alert`）按鍵即為 T1「AI 事後紀錄草稿」的觸發時間戳記。

## 使用方式 / 安裝步驟

### 1. 準備 Arduino IDE

1. 安裝 Arduino IDE（建議 2.x 版）。
2. 安裝 ESP32 開發板支援：工具 → 開發板 → 開發板管理員，搜尋並安裝 `esp32`（Espressif Systems）。
3. 選擇開發板：工具 → 開發板 → 「ESP32 Dev Module」；選取正確的連接埠，上傳速度 115200。

### 2. 安裝必要函式庫

在 Arduino IDE 的「程式庫管理員」中安裝以下函式庫：

| 函式庫 | 用途 |
| --- | --- |
| Adafruit SSD1306 | OLED 顯示 |
| Adafruit GFX Library | SSD1306 的相依繪圖函式庫 |
| PubSubClient | MQTT 客戶端 |
| WiFiManager（tzapu） | 三層配網（配網熱點） |

（`WiFi.h`、`time.h` 為 ESP32 核心內建，不需另外安裝。）

### 3. 修改必改設定（上傳前務必完成）

開啟 `T8一鍵事件紀錄器.ino`，修改檔案上方「必改設定」區：

```cpp
const WifiCred DEFAULT_WIFI_LIST[] = {
  { "YOUR_WIFI_SSID", "YOUR_WIFI_PASSWORD" },  // 預設清單（placeholder 自動跳過；真密碼勿推公開 repo）
};
const char* MQTT_IP   = "broker.emqx.io"; // 改為 MQTT 伺服器（Broker）的 IP
const int   MAX_CODE  = 20;              // 長輩人數（代號 01~20）
```

注意事項：

- **Wi-Fi 僅支援 2.4GHz**：ESP32 不支援 5GHz Wi-Fi，請務必連接 2.4GHz 頻段的 SSID，否則無法連線。
- 檔案內的 `DEFAULT_WIFI_LIST` 為佔位符（自動跳過），不改也能用配網熱點／儀表板遠端切換設定 Wi-Fi；**切勿將含有真實密碼的程式碼推送到公開儲存庫**。
- 正式使用時，MQTT 建議加上帳號密碼與加密（TLS），不要用公開測試伺服器存放真實長輩資料。

### 4. 接線與上傳

1. 依上表完成接線（旋鈕中腳 → GPIO34、按鍵 → GPIO25/26/27/32、OLED → GPIO21/22）。
2. 以 USB 連接 ESP32 開發板，在 Arduino IDE 按「上傳」。
3. 上傳後轉動旋鈕，OLED 的 Elder 數字應在 01–20 之間隨動。

### 5. 測試方法

1. OLED 顯示 Elder 與 Time；時間應在連線後數秒內同步為當地時間。
2. 轉動旋鈕，確認代號可在 01–20 間切換。
3. 依序按 4 個按鍵：序列監控視窗（115200 baud）應顯示事件、代號與時間，MQTT 後端應收到 `t8/event` 訊息，例如 `{"code":"03","ev":"toilet","time":"14:32"}`。

### 常見問題

| 問題 | 排查方式 |
| --- | --- |
| 時間一直顯示 00:00 | NTP 需網路連線；確認 Wi-Fi 已連上，或把 `pool.ntp.org` 改成 `ntp.tw` 再試 |
| 按鍵沒反應 | 確認按鍵接 GND（不是 3.3V）且腳位正確；按鍵應為按下導通 |
| 代號跳動 | 使用 10k 線性旋鈕；中腳務必接 GPIO34 |

## 技術棧

- 硬體：ESP32 DevKit V1、10k 線性旋鈕、輕觸按鍵 ×4、0.96 吋 OLED（I2C SSD1306，128×64）
- 韌體：Arduino（C/C++，Arduino IDE，ESP32 Dev Module，上傳速度 115200）
- 函式庫：Adafruit SSD1306、Adafruit GFX Library、PubSubClient、WiFiManager（tzapu）、ESP32 內建 `WiFi.h` / `time.h`
- 通訊：Wi-Fi（僅 2.4GHz）、MQTT（`t8/event`，埠號 1883）、NTP 時間同步（`pool.ntp.org`，時區 UTC+8 台北時間）
- 資料格式：JSON（`{"code":"03","ev":"toilet","time":"14:32"}`）

## 展示與下載

- 下載最新版（APK／EXE）：https://github.com/tsengmo/t8-one-click-event-recorder/releases/latest
