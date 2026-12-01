# MedChain · Node 3 – Gateway Düğümü

![Node 3 devre şeması](node3_devre_semasi.png)

---

## Kısaca

- Node 3 sistemin **merkezidir**. Node 1 ve Node 2'yi **CAN** kablosundan, Node 4'ü **ESP-NOW** ile kablosuz dinler.
- Gelen binary mesajları çözer, **JSON**'a çevirir ve **Wi-Fi + MQTT** ile Raspberry Pi'ye gönderir.
- Heartbeat'leri izleyerek hangi düğümün **ONLINE / OFFLINE** olduğuna karar verir.
- **Gecikme ve paket kaybını ölçer** (şartname 5.6).
- Üzerindeki **OLED** ekranda sistemin özetini gösterir. İstenirse **BLE** ile telefona da veri verir.
- CAN hattının **bir ucudur**, üzerinde **100 Ω** sonlandırma direnci takılıdır (hem test hem final düzeninde).

**Kim okumalı:** Node 3'ü kuracak ve kodlayacak kişi. Önce [`can_bus/README.md`](../can_bus/README.md) ve [`esp_now/README.md`](../esp_now/README.md) okunmalı. Bu README mesaj formatlarını tekrar etmez, onları **nasıl işlediğini** anlatır.

> **Claude Code'a not:** Topic'ler, JSON alanları ve alarm kodları [dashboard README](../dashboard/README.md) bölüm 6 ve 8 ile **birebir uyumlu olmak zorunda**. ESP32 Arduino core **3.x**, non-blocking.

---

## 1. Bir bakışta

```
                 ┌──────────────────────── NODE 3 ────────────────────────┐
 CAN (N1, N2) ──►│ can_bus ──┐                                             │
                 │           ├─► node_monitor ──► mqtt_bridge ──► Wi-Fi ───┼──► Raspberry Pi
 ESP-NOW (N4) ──►│ espnow_rx ┘   (durum, seq,      (JSON, LWT,              │     (Mosquitto)
                 │               alarm tablosu)     kuyruk)                 │
                 │ latency (PING/PONG, CAN + ESP-NOW) ──► stats             │
                 │ oled (durum ekranı) · ble (opsiyonel)                    │
                 └─────────────────────────────────────────────────────────┘
```

---

## 2. Donanım ve pinler

| Parça | Not |
|---|---|
| ESP32 DevKit V1 | USB'den beslenir. Wi-Fi + ESP-NOW + BLE dahili |
| MCP2551 (DIP-8) + 1 kΩ / 2 kΩ + 100 nF | CAN, devre [`can_bus` README bölüm 2](../can_bus/README.md#2-her-düğümde-aynı-devre) ile aynı |
| 100 Ω direnç | CANH–CANL, **Node 3 hat ucu** |
| OLED 0.96" SSD1306 (I2C, 128×64) | Adres `0x3C` |

| ESP32 | Bağlantı |
|---|---|
| GPIO17 / GPIO16 | MCP2551 TXD / RXD (bölücüden) |
| VIN (5 V) / GND | MCP2551 VDD / VSS + Rs |
| 3V3 / GND | OLED VCC / GND |
| GPIO21 / GPIO22 | OLED SDA / SCL (400 kHz) |
| GPIO2 | Dahili LED (durum) |

---

## 3. Açılış sırası

`setup()` şu sırayla çalışır:

1. Seri port, OLED ("MedChain GW başlıyor…").
2. **CAN (TWAI)** başlatılır. CAN, Wi-Fi'den bağımsız çalışır, ilk o açılır.
3. **Wi-Fi:** `MQTT_ENABLED 1` ise AP'ye bağlanmaya başlar (beklemez, olay tabanlı). `MQTT_ENABLED 0` ise `WiFi.mode(WIFI_STA)` + `esp_wifi_set_channel(ESPNOW_CHANNEL)`.
4. `WiFi.setSleep(false)`: **şart.** Yoksa modem uyku modunda ESP-NOW paketleri kaçar.
5. **ESP-NOW** başlatılır, alıcı ve gönderim callback'leri kaydedilir. MAC seri porta ve OLED'e yazılır:
   ```
   [ESPNOW] STA MAC: 24:6F:28:AA:BB:CC  (Node 4 config.h -> GATEWAY_MAC)
   [ESPNOW] Kanal: 6
   ```
6. MQTT istemcisi (Wi-Fi bağlanınca kendiliğinden bağlanır).
7. BLE (`BLE_ENABLED 1` ise).

Wi-Fi bağlandığında seri porta AP'nin kanalı yazılır. **`ESPNOW_CHANNEL`'dan farklıysa kırmızı uyarı** basılır ve OLED'de `KANAL!` görünür.

---

## 4. CAN alımı

1. Her `loop()`'ta `twai_receive(&msg, 0)` ile kuyruk boşalana kadar okunur (en fazla 16 mesaj/döngü).
2. Mesaj `can_protocol.h` ile ID'ye göre çözülür ([format](../can_bus/README.md#6-byte-formatları)).
3. Düğümün son görülme zamanı ve `seq` sayacı güncellenir (bölüm 6).
4. JSON üretilip MQTT kuyruğuna konur (bölüm 8).
5. `CAN_SNIFFER 1` ise her mesaj ham olarak seri porta yazılır:
   ```
   [12345] CAN RX 0x302 [8] 02 00 1A 00 00 00 00 05   HB node=2 flags=00 up=26s seq=5
   ```
6. Tanımsız ID gelirse sayılır, seri porta bir kez yazılır, atılır.
7. Node 3'ün kendisi 500 ms'de bir `0x303` heartbeat gönderir (bit0 Wi-Fi, bit1 MQTT, bit2 ESP-NOW).

**Hata yönetimi:** Her döngüde `twai_read_alerts(&alerts, 0)`. `BUS_OFF` → `twai_initiate_recovery()` + `CAN_BUS_OFF` alarmı. `BUS_RECOVERED` → `twai_start()` + alarm biter. `twai_get_status_info()` ile `bus_state`, `tx_error_counter`, `rx_error_counter` her 5 s'de stats'a yazılır.

---

## 5. ESP-NOW alımı

1. **Alıcı callback** (`esp_now_recv_info_t*`, data, len): paketi, RSSI'yi ve kaynak MAC'i bir **FreeRTOS kuyruğuna** (`espnow_q`, 16 eleman) kopyalar. **Başka iş yapmaz.** Callback Wi-Fi görevinde çalışır, orada uzun iş yapılırsa Wi-Fi bozulur.
2. `loop()` kuyruğu boşaltır, `msg_type`'a göre işler:

| `msg_type` | İşlem |
|---|---|
| `MSG_TELEMETRY` | Node 4 son görülme + `seq` + RSSI güncellenir → `medchain/node/4/telemetry` |
| `MSG_EVENT` | → `medchain/node/4/event`. Alarm sayılanlar ayrıca → `medchain/alarm` (bölüm 8.3) |
| `MSG_PONG` | Gecikme hesabı (bölüm 7) |
| Diğer / boyut tutmuyor | Sayılır, atılır |

3. Node 4'ten ilk paket gelince kaynak MAC **peer olarak eklenir** (PING göndermek için). MAC değişirse (yedek kart) eski peer silinip yenisi eklenir.
4. RSSI'nin üstel hareketli ortalaması tutulur (`α = 0.2`).
5. `ESPNOW_TEST_LOG 1` ise her pakette CSV satırı: `seq;rssi;len` (menzil testi için).

---

## 6. Düğüm durumu, kayıp ve alarm takibi

### 6.1 ONLINE / OFFLINE

| Düğüm | Kaynak | Zaman aşımı |
|---|---|---|
| Node 1 | Herhangi bir CAN mesajı (`0x301`, `0x100`, …) | 2000 ms |
| Node 2 | Herhangi bir CAN mesajı | 2000 ms |
| Node 4 | Herhangi bir ESP-NOW paketi | 3000 ms |

- Açılışta durum `UNKNOWN`. Zaman aşımı içinde mesaj gelmezse `OFFLINE`.
- Durum **değişince hemen**, değişmese de **5 s'de bir** `medchain/node/{n}/status` yayınlanır (retained).
- Bir düğüm OFFLINE olunca onun aktif alarmları **kapatılmaz** (ne olduğu bilinmiyor). OFFLINE durumu dashboard'da ayrıca `NODE_OFFLINE` alarmı olarak görünür.

### 6.2 Kayıp mesaj sayımı
- Her `(düğüm, mesaj tipi)` için son `seq` saklanır. CAN'de 8-bit, ESP-NOW'da 16-bit.
- `kayıp += (yeni − beklenen) mod 2^n`. Fark aralığın yarısından büyükse (düğüm yeniden başladı) kayıp sayılmaz, sayaç sıfırlanır.
- Düğüm başına `rx` (alınan) ve `lost` (kayıp) tutulur, `stats`'ta yayınlanır.

### 6.3 Alarm durum tablosu
- Her `(düğüm, kod)` için alarmın aktif olup olmadığı tutulur.
- Aynı `active=1` tekrar gelirse yine yayınlanır (dashboard sayaç artırır). Seri portta "tekrar" olarak işaretlenir.
- **Heartbeat bayraklarından alarm:** Node 2'nin RFID hatası (heartbeat bit3) 0 → 1 olunca Node 3 `SENSOR_FAULT active=1` yayınlar, 1 → 0 olunca `active=0`. Node 1'in sensör hatası ise **sadece** `0x010`/`0x0F`'ten gelir (çift yayın olmasın).

---

## 7. Gecikme ölçümü

| Bağlantı | Mekanizma | Format |
|---|---|---|
| CAN (Node 1, 2) | `0x700` PING → `0x711` / `0x712` PONG | [can_bus §6.5](../can_bus/README.md#65-0x700-ping-ve-0x711--0x712-pong) |
| ESP-NOW (Node 4) | `PingMsg` → `PongMsg` | [esp_now §6](../esp_now/README.md#6-gecikme-ölçümü-ping--pong) |

1. `PING_INTERVAL_MS = 1000` ile sırayla Node 1 → Node 2 → Node 4'e PING gönderilir. Yani her düğüm ~3 s'de bir ping alır. Node 1 OFFLINE ise atlanır.
2. PONG gelince `RTT = micros() − t_send_us`, `tek_yön = RTT / 2`.
3. Düğüm başına son 100 ölçümün ortalaması ve maksimumu `stats.per_node[n].latency_ms_avg / latency_ms_max` olarak yayınlanır.
4. 500 ms'de PONG gelmezse `ping_lost++`.
5. `LATENCY_LOG 1` ise her ölçüm seri porta CSV: `node;link;rtt_us;one_way_us` (rapor grafiği için).
6. `PING_ENABLED 0` ile kapatılır.

**MQTT gecikmesi** (Node 3 → dashboard) dashboard tarafında `receivedAt − ts` ile ölçülür. Bunun için Node 3'ün saatinin SNTP ile senkron olması gerekir (bölüm 9).

---

## 8. MQTT'ye çeviri

Bu JSON'lar **dashboard README bölüm 6 ile birebir aynıdır**.

### 8.1 Ortak dönüşümler

| Kaynak alan | JSON | Dönüşüm |
|---|---|---|
| `temp_cx100` | `temp_c` | `/ 100.0`, 2 ondalık |
| `rh_x100` | `rh` | `/ 100.0`, 1 ondalık |
| `uid[0..3]` | `uid` | Büyük harf hex, boşluksuz (`"7A3F91C2"`). Hepsi 0 ise `null` |
| `user_idx` | `user_idx` | `0xFF` → `null` |
| `door` | `door` | 0 → `"CLOSED"`, 1 → `"OPEN"` |
| `active` | `active` | 0/1 → `false`/`true` |
| `peak_mg` | `peak_g` | `/ 1000.0`, 1 ondalık |
| `accel_mag_mg` | `accel_peak_g` | `/ 1000.0`, 2 ondalık |
| `est_height_mm` | `est_height_cm` | `/ 10`, tam sayı |
| flag bitleri | `flags` nesnesi | Boolean alanlar (aşağıda) |
| – | `ts` | SNTP senkronsa epoch ms, değilse `null` |
| `seq` | `seq` | Aynen |

### 8.2 Topic tablosu

| Kaynak | Topic | QoS | Retained |
|---|---|---|---|
| CAN `0x100` | `medchain/node/1/telemetry` | 0 | – |
| CAN `0x200` | `medchain/node/2/access` | 1 | – |
| CAN `0x010` + üretilen alarmlar | `medchain/alarm` | **1** | – |
| ESP-NOW `TelemetryMsg` | `medchain/node/4/telemetry` | 0 | – |
| ESP-NOW `EventMsg` | `medchain/node/4/event` | 1 | – |
| Durum (heartbeat / zaman aşımı) | `medchain/node/{1,2,4}/status` | 1 | **evet** |
| Node 3'ün kendisi | `medchain/gateway/status` | 1 | **evet** + LWT |
| İstatistik (5 s) | `medchain/stats` | 0 | – |

### 8.3 Alarm kodu eşlemesi (`medchain/alarm` → `code`)

| Kaynak | Koşul | `code` |
|---|---|---|
| CAN `0x010` / `0x01` | – | `TEMP_HIGH` (`value` = sıcaklık) |
| CAN `0x010` / `0x02` | – | `TEMP_LOW` (`value` = sıcaklık) |
| CAN `0x010` / `0x0F` | – | `SENSOR_FAULT` (node 1) |
| CAN `0x010` / `0x10` | – | `UNKNOWN_CARD` (`uid`) |
| CAN `0x010` / `0x11` | – | `FORCED_OPEN` |
| CAN `0x010` / `0x12` | – | `DOOR_LEFT_OPEN` |
| Node 2 heartbeat bit3 | 0→1 / 1→0 | `SENSOR_FAULT` (node 2) |
| ESP-NOW `EVT_TEMP_HIGH` | – | `TRANSPORT_TEMP_HIGH` |
| ESP-NOW `EVT_TEMP_LOW` | – | `TRANSPORT_TEMP_LOW` |
| ESP-NOW `EVT_DROP` | her zaman | `TRANSPORT_DROP` (`value` = tahmini yükseklik cm) |
| ESP-NOW `EVT_SHOCK` | `severity ≥ 2` | `TRANSPORT_SHOCK` (`value` = peak_g). Şiddet 1 **alarm değildir**, sadece `node/4/event`'e gider |
| ESP-NOW `EVT_FLIP` | – | `TRANSPORT_FLIP` |
| ESP-NOW `EVT_SENSOR_FAULT` | – | `SENSOR_FAULT` (node 4) |
| TWAI alert | BUS_OFF / RECOVERED | `CAN_BUS_OFF` (node 3) |

- `TRANSPORT_DROP` ve `TRANSPORT_SHOCK` alarmlarına `"severity"` alanı (1–3) eklenir. Dashboard seviyeyi (uyarı/kritik) buna göre seçer.
- Node 4 alarmlarında `active`: DROP ve SHOCK için her zaman `true` (anlık). FLIP ve TEMP için olaydaki `active` aynen.
- `NODE_OFFLINE` ve `GATEWAY_OFFLINE` alarmlarını **dashboard kendisi üretir**. Node 3 bunları yayınlamaz.

### 8.4 Örnek JSON'lar

```jsonc
// medchain/node/1/telemetry
{"node":1,"temp_c":4.62,"rh":51.3,"seq":17,"ts":null}

// medchain/node/2/access
{"node":2,"event":"CARD_OK","uid":"7A3F91C2","user_idx":0,"door":"CLOSED","seq":3,"ts":null}

// medchain/alarm
{"node":2,"code":"FORCED_OPEN","active":true,"uid":null,"value":null,"seq":9,"ts":null}
{"node":4,"code":"TRANSPORT_DROP","active":true,"uid":null,"value":31,"severity":2,"seq":52,"ts":null}

// medchain/node/4/telemetry
{"node":4,"temp_c":5.10,"rh":47.8,"accel_peak_g":1.04,
 "flags":{"temp_alarm":false,"flipped":false,"imu_fault":false,"env_fault":false},"seq":884,"ts":null}

// medchain/node/4/event
{"node":4,"event":"DROP","active":true,"severity":2,"saturated":false,"peak_g":8.7,
 "freefall_ms":251,"est_height_cm":31,"temp_c":5.1,"seq":52,"ts":null}

// medchain/node/2/status  (retained)
{"node":2,"state":"ONLINE","last_seen":null,
 "flags":{"door_open":false,"alarm":false,"granted":false,"rfid_fault":false}}

// medchain/node/1/status  (retained)
{"node":1,"state":"ONLINE","last_seen":null,"flags":{"temp_alarm":false,"sd_fault":false,"sensor_fault":false}}

// medchain/gateway/status  (retained, LWT = {"online":false})
{"online":true,"uptime_s":3600,"wifi_rssi":-54,"ts":null}

// medchain/stats  (5 s)
{"per_node":{
   "1":{"link":"CAN","rx":1203,"lost":0,"latency_ms_avg":3.1,"latency_ms_max":7.9},
   "2":{"link":"CAN","rx":4410,"lost":0,"latency_ms_avg":2.8,"latency_ms_max":6.2},
   "4":{"link":"ESP-NOW","rx":884,"lost":3,"latency_ms_avg":9.4,"latency_ms_max":41.0,"rssi":-61}},
 "can":{"bus_state":"OK","tx_err":0,"rx_err":0},"ts":null}
```

`node/4/event`'teki `event` değerleri: `SHOCK`, `DROP`, `FLIP`, `TEMP_HIGH`, `TEMP_LOW`, `SENSOR_FAULT`.

---

## 9. Wi-Fi, MQTT ve saat

```cpp
// config.h – bağlantılar henüz kesin değil, STUB değerler
#define WIFI_SSID       "MedChain-AP"       // STUB
#define WIFI_PASSWORD   "medchain1234"      // STUB
#define MQTT_HOST       "192.168.1.50"      // STUB: Raspberry Pi IP
#define MQTT_PORT       1883
#define MQTT_CLIENT_ID  "medchain-gw"
#define MQTT_USER       ""                  // STUB
#define MQTT_PASS       ""                  // STUB
#define SNTP_SERVER     MQTT_HOST           // Pi'de chrony varsa; yoksa ts = null
#define ESPNOW_CHANNEL  6                   // AP'nin sabit kanalı
```

- **MQTT istemcisi:** ESP-IDF'in dahili `esp-mqtt`'si (`#include "mqtt_client.h"`). PubSubClient **kullanılmaz**: QoS 1 yayını ve outbox'ı yok.
- **LWT:** `medchain/gateway/status` = `{"online":false}`, QoS 1, retained. Node 3'ün gücü kesilince broker bunu kendisi yayınlar.
- **Bağlantı yokken:** Telemetri atılır (bayat veri anlamsız). **Alarm, erişim ve taşıma olayları** 50 mesajlık bir kuyrukta bekler, bağlantı gelince sırayla gönderilir (şartname 5.3). Kuyruk dolarsa en eskisi atılır ve sayılır.
- Wi-Fi veya MQTT kopsa bile **CAN ve ESP-NOW alımı hiç durmaz.**
- **Saat:** Pi'de `chrony` yerel zaman sunucusu olarak ayarlanırsa ([Pi README](../raspberry_pi/README.md)) Node 3 SNTP ile saatini alır, `ts` dolu gönderilir. Değilse `ts = null` olur ve dashboard kendi alış zamanını kullanır.
- `MQTT_ENABLED 0` → Wi-Fi'ye bağlanılmaz, sadece seri port (Pi hazır değilken CAN ve ESP-NOW testi için).

---

## 10. OLED ekran

2 Hz güncellenir. U8g2 veya Adafruit_SSD1306 kütüphanesi.

```
GW  W+ M+ CH6        ← Wi-Fi bağlı, MQTT bağlı, kanal
N1  4.6C 51%   ON    ← Node 1 sıcaklık / nem / durum
N2  KAPALI     ON    ← Node 2 kapı / durum
N4  5.1C -61dB ON    ← Node 4 sıcaklık / RSSI / durum
!   N2 FORCED_OPEN   ← son aktif alarm (yoksa "Alarm yok")
```

- Aktif alarm varken son satır yanıp söner.
- OFFLINE düğüm satırında `OFF`, hiç görülmemişse `--`.
- Kanal uyuşmazlığında ilk satır `KANAL!`.

---

## 11. BLE (opsiyonel, `BLE_ENABLED 0` varsayılan)

Şartname "BLE üzerinden telefona canlı veri" istiyor. Telefonda ek uygulama yazmadan **nRF Connect** ile okunabilecek şekilde basit tutulur.

| | UUID (STUB, kendi ürettiğiniz UUID'leri kullanın) | Özellik | Değer (UTF-8 metin) |
|---|---|---|---|
| Servis | `6e400000-b5a3-f393-e0a9-e50e24dcca9e` | | |
| Sıcaklık N1 | `…0001…` | read, notify | `"4.62"` |
| Sıcaklık N4 | `…0002…` | read, notify | `"5.10"` |
| Alarm | `…0003…` | read, notify | `"FORCED_OPEN;N2;1"` veya `"NONE"` |
| Düğümler | `…0004…` | read, notify | `"1:ON,2:ON,4:OFF"` |

- Kütüphane: **NimBLE-Arduino** (standart BLE kütüphanesinden çok daha az RAM kullanır).
- Notify sadece değer değişince, en fazla 1 Hz.
- **Dikkat:** Wi-Fi, ESP-NOW ve BLE aynı radyoyu paylaşır. BLE açıkken ESP-NOW kaybı artabilir. Önce BLE kapalı her şeyi çalıştırın, sonra açıp `stats`'taki kaybı karşılaştırın (sunumda güzel bir ölçüm).

---

## 12. Yazılım gereksinimleri

- **Platform:** Arduino IDE 2.x + "esp32 by Espressif Systems" **3.x** (PlatformIO ise `pioarduino`).
- **Kütüphaneler:** `driver/twai.h`, `esp_now.h`, `esp_wifi.h`, `mqtt_client.h` (hepsi core'da), `ArduinoJson` 7.x, `U8g2` (veya Adafruit_SSD1306), `NimBLE-Arduino` (BLE açıksa).
- **Dosya yapısı:**
  ```
  node3_gateway/
  ├── node3_gateway.ino     // setup/loop, açılış sırası (bölüm 3)
  ├── config.h              // pinler, stub ağ bilgileri, süreler, bayraklar
  ├── can_protocol.h        // CAN ID/format, saf C++ — Node 1 ve 2'ye kopyalanır
  ├── espnow_protocol.h     // ESP-NOW struct'ları — Node 4'e kopyalanır
  ├── can_bus.h / .cpp      // TWAI başlatma, alım, alert, gönderim
  ├── espnow_rx.h / .cpp    // ESP-NOW init, callback → kuyruk, peer, PING gönderimi
  ├── node_monitor.h / .cpp // ONLINE/OFFLINE, seq/kayıp, alarm tablosu
  ├── latency.h / .cpp      // PING planlayıcı, RTT istatistikleri
  ├── mqtt_bridge.h / .cpp  // Wi-Fi, esp-mqtt, LWT, kuyruk, JSON üretimi
  ├── stats.h / .cpp        // 5 s'de bir medchain/stats
  ├── oled.h / .cpp         // ekran
  └── ble.h / .cpp          // opsiyonel GATT servisi
  ```
- **`config.h`:** `NODE_ID = 3`, `PIN_CAN_TX = 17`, `PIN_CAN_RX = 16`, `PIN_SDA = 21`, `PIN_SCL = 22`, `PIN_LED = 2`, `NODE_TIMEOUT_CAN_MS = 2000`, `NODE_TIMEOUT_ESPNOW_MS = 3000`, `STATUS_REPUBLISH_MS = 5000`, `HEARTBEAT_MS = 500`, `STATS_MS = 5000`, `PING_INTERVAL_MS = 1000`, `PING_TIMEOUT_MS = 500`, `MQTT_QUEUE_LEN = 50`, bölüm 9'daki stub'lar, bayraklar: `CAN_SNIFFER`, `LATENCY_LOG`, `ESPNOW_TEST_LOG`, `PING_ENABLED`, `MQTT_ENABLED`, `BLE_ENABLED`, `ESPNOW_ENCRYPT`.
- Seri port 115200, `[ZAMAN_ms] [MODUL] mesaj`.

---

## 13. Test sırası

| Aşama | Ayar | Kontrol |
|---|---|---|
| **A. CAN** | `MQTT_ENABLED 0`, `CAN_SNIFFER 1` | Node 2 bağlanınca 500 ms'de bir `0x302`. Kart okutunca `0x200`, zorla açınca `0x010`. Kablo çekilince 2 s'de OFFLINE |
| **B. ESP-NOW** | `MQTT_ENABLED 0` | Açılışta MAC ve kanal 6 yazıyor. Node 4 açılınca 1 Hz telemetri, RSSI. Düşürünce `EVENT DROP`. Node 4 kapanınca 3 s'de OFFLINE |
| **C. Gecikme** | `PING_ENABLED 1`, `LATENCY_LOG 1` | Node 2 ve Node 4 için RTT satırları (Node 2'ye PONG eklendikten sonra) |
| **D. MQTT** | `MQTT_ENABLED 1`, Pi hazır | Pi'de `mosquitto_sub -h localhost -t 'medchain/#' -v` ile tüm topic'ler, JSON'lar bölüm 8 ile aynı. Wi-Fi bağlandıktan sonra ESP-NOW hâlâ çalışıyor (kanal aynı) |
| **E. Dayanıklılık** | | Node 3'ün gücü kesilince broker LWT yayınlıyor. Wi-Fi kapalıyken oluşan alarm, Wi-Fi gelince yayınlanıyor |
| **F. Dashboard** | Dashboard `DATA_SOURCE: 'mqtt'` | Kartlar, grafikler, erişim tablosu, alarmlar gerçek veriyle |
| **G. BLE** | `BLE_ENABLED 1` | nRF Connect'te 4 karakteristik okunuyor. ESP-NOW kaybı karşılaştırılıyor |

### Sorun giderme

| Belirti | Olası sebep |
|---|---|
| CAN'de hiç mesaj yok | [can_bus §9](../can_bus/README.md#9-test-ve-sorun-giderme) |
| Wi-Fi bağlanınca Node 4 kayboldu | AP'nin kanalı 6 değil. Seri porttaki kanal uyarısına bakın |
| ESP-NOW paketleri ara sıra kayıp | `WiFi.setSleep(false)` yapılmamış, BLE açık, mesafe |
| MQTT bağlanmıyor | `MQTT_HOST` yanlış, Pi'de Mosquitto çalışmıyor, `listener 1883` yok, güvenlik duvarı |
| Dashboard'da Node 2 OFFLINE ama seri portta mesaj var | `node/2/status` yayınlanmıyor veya retained değil |
| Döngü yavaş, `RX_QUEUE_FULL` | Bir modül blokluyor (genelde Wi-Fi/MQTT çağrısı veya OLED'e her döngüde çizim) |

---

## 14. Claude Code için hazır prompt

> Bu klasördeki `README.md`, MedChain projesinin Node 3 (gateway) düğümü için teknik şartnamedir. Mesaj formatları `can_bus/README.md` (bölüm 6) ve `esp_now/README.md` (bölüm 4), MQTT çıktısı `dashboard/README.md` (bölüm 6 ve 8) ile birebir uyumlu olmalı. Şartnameye uyan, ESP32 Arduino core 3.x ile derlenen, non-blocking, bölüm 12'deki dosya yapısında tam firmware'i yaz. CAN için `driver/twai.h`, ESP-NOW için `esp_now.h`, MQTT için ESP-IDF `mqtt_client.h`, JSON için ArduinoJson 7 kullan. `can_protocol.h` ve `espnow_protocol.h`'ı diğer düğümlere kopyalanabilecek saf C++ olarak yaz. Ağ bilgileri `config.h`'ta stub olsun. BLE'yi `BLE_ENABLED 0` varsayılanıyla ekle. Bitirince bölüm 13'teki her test aşamasının kodun hangi kısmıyla sağlandığını listele.
