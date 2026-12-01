# MedChain · CAN Bus ve Kablosuz Ağ Tabanlı Soğuk Zincir İzleme Sistemi

Bu klasör projenin **tüm teknik dokümanlarını** içerir. İşe buradan başlayın: bu dosya sistemin bütününü anlatır, her bölümün ayrıntısı ilgili klasördeki README'dedir.

![Sistem mimarisi](sistem_mimarisi.png)

---

## Kısaca

- Hastane ilaç deposundaki **soğuk dolabı**, dolabın **kapısını** ve bölümler arası taşınan **ilaç kutusunu** izleyen bir sistem.
- **4 ESP32 düğüm** var. Sabit olanlar (Node 1, Node 2) birbirine ve gateway'e **CAN bus** kablosuyla bağlı. Hareketli taşıma kutusu (Node 4) gateway'e **ESP-NOW** ile kablosuz bağlanıyor.
- **Node 3 (gateway)** her şeyi toplayıp **Wi-Fi / MQTT** ile **Raspberry Pi**'ye gönderiyor.
- Raspberry Pi verileri **kaydediyor** ve **web dashboard**'unu sunuyor. Tarayıcıdan canlı grafikler, alarmlar ve erişim kayıtları izleniyor.
- Sıcaklık 2–8 °C dışına çıkarsa, kart okutulmadan dolap açılırsa veya taşıma kutusu düşürülürse **2 saniye içinde alarm** veriliyor.

---

## Düğümler

| Düğüm | Görev | Sensörler / donanım | Haberleşme | Durum |
|---|---|---|---|---|
| **Node 1** · Soğuk dolap | Dolap sıcaklığı ve nemi, SD karta kara kutu kaydı | BME280, MicroSD, LED | CAN | ⏳ **Henüz kurulmadı**, kod hazır ([nasıl eklenir](node1_cold/README.md#10-node-1i-kurmak-ve-hatta-eklemek)) |
| **Node 2** · Erişim kontrol | RFID kartla yetkili/yetkisiz erişim, kapı takibi | RC522, reed switch, 2+2 LED, buzzer | CAN | ✅ CAN ile çalışıyor (kapı sensörü henüz bağlı değil) |
| **Node 3** · Gateway | CAN + ESP-NOW verisini toplar, MQTT'ye köprüler | MCP2551, OLED | CAN, ESP-NOW, Wi-Fi/MQTT, BLE | ✅ CAN + ESP-NOW çalışıyor · MQTT Pi bekliyor · BLE yok |
| **Node 4** · Taşıma kutusu | Darbe, düşme, ters dönme ve sıcaklık | MPU6050, BME280, powerbank | ESP-NOW | ✅ Çalışıyor |
| **Raspberry Pi** | MQTT broker, kalıcı kayıt, web sunucu | – | Ethernet / Wi-Fi | ⏳ Donanım yok, kod hazır |
| **Dashboard** | Tarayıcıda canlı izleme arayüzü | – | MQTT over WebSocket | 🔧 Mock veriyle geliştiriliyor |

---

## Doküman haritası

| Ne arıyorsunuz? | Doküman | Şemalar |
|---|---|---|
| Node 1 (soğuk dolap) devresi ve yazılımı | [`node1_cold/README.md`](node1_cold/README.md) | `node1_devre_semasi.png` |
| Node 2 (RFID erişim) devresi ve yazılımı | [`node2_access/README.md`](node2_access/README.md) | `node2_devre_semasi.png` |
| Node 3 (gateway) devresi ve yazılımı | [`node3_gateway/README.md`](node3_gateway/README.md) | `node3_devre_semasi.png` |
| Node 4 (taşıma kutusu) devresi ve darbe tespiti | [`node4_transport/README.md`](node4_transport/README.md) | `node4_devre_semasi.png` |
| CAN hattı kablolaması, mesaj ID'leri, byte formatları | [`can_bus/README.md`](can_bus/README.md) | `can_node2_node3_test_semasi.png`, `can_bus_final_semasi.png` |
| ESP-NOW (Node 4 → Node 3) kanal, MAC, paket formatları | [`esp_now/README.md`](esp_now/README.md) | `espnow_node4_node3_semasi.png` |
| Raspberry Pi kurulumu: MQTT broker, kayıt, web sunucu | [`raspberry_pi/README.md`](raspberry_pi/README.md) | – |
| Web arayüzü (dashboard) | [`dashboard/README.md`](dashboard/README.md) | – |

**Hangi README önce okunmalı?** Donanımı kuran kişi önce kendi düğümünün README'sini, sonra `can_bus` veya `esp_now` README'sini okumalı. Yazılım tarafı da aynı sırayla ilerler. Node 3 ve dashboard üzerinde çalışan kişi `can_bus`, `esp_now` ve `raspberry_pi` README'lerinin hepsini okumalı.

### Uygulama (kod, mock test, 3 düğümlü test)

Bu klasör şartnamedir. **Yazılan kodun tamamı, nerede durduğu, nasıl derlendiği, PC'deki mock test ve Node 1 / Pi olmadan 3 düğümlü test adımları** [`../sistem/README.md`](../sistem/README.md)'dedir. Kısaca: dört düğümün firmware'i (ESP-IDF v6.1), Raspberry Pi logger'ı ve kurulum betiği, `@MQ` seri çıktısını okuyan bir **test terminali** yazıldı; Node 2 ↔ Node 3 CAN ve Node 4 → Node 3 ESP-NOW hatları çalışır durumda (kartta test edilecek).

---

## Veri nasıl akıyor?

```
 Node 1 ──┐                         ┌──► Mosquitto (MQTT) ──┬──► Logger → SQLite (kalıcı kayıt)
          ├─ CAN ─┐                 │      Raspberry Pi     └──► Dashboard (tarayıcı)
 Node 2 ──┘       ├─► Node 3 ─ Wi-Fi/MQTT
 Node 4 ── ESP-NOW┘   (gateway) ─ BLE ──► Telefon (opsiyonel)
```

Her katmanda veri biçim değiştirir:

| Katman | Biçim | Örnek |
|---|---|---|
| Sensör → düğüm | I2C / SPI register değerleri | BME280'den ham sıcaklık |
| Node 1, 2 → Node 3 | **CAN çerçevesi**, 8 byte, binary | `0x010` `02 11 01 00 00 00 00 09` |
| Node 4 → Node 3 | **ESP-NOW paketi**, C struct, binary | `EventMsg { event=DROP, peak_mg=8700, ... }` |
| Node 3 → Pi | **MQTT**, JSON | `medchain/alarm` → `{"node":2,"code":"FORCED_OPEN","active":true}` |
| Pi → tarayıcı | **MQTT over WebSocket**, aynı JSON | Dashboard alır, ekrana basar |

### Örnek: bir alarmın yolculuğu
1. Biri kart okutmadan dolap kapısını açar. **Node 2**'nin reed switch'i açılır.
2. Node 2 buzzer'ı öttürür, kırmızı LED'i yakar ve CAN'e **`0x010` ALARM** çerçevesini gönderir (kod `0x11` FORCED_OPEN).
3. CAN'de en küçük ID olduğu için hattı ilk o alır. **Node 3**'ün TWAI donanımı çerçeveyi alıp ACK verir.
4. Node 3 çerçeveyi çözer, JSON'a çevirir ve `medchain/alarm` topic'ine **QoS 1** ile yayınlar. Aynı anda OLED'ine yazar.
5. Raspberry Pi'deki **Mosquitto** mesajı alır. **Logger** onu SQLite'a yazar (silinemez kayıt).
6. Tarayıcıdaki **dashboard** WebSocket üzerinden mesajı alır ve kırmızı alarm banner'ını açar. Toplam süre 2 s'nin çok altında.
7. Yetkili kart okutulunca Node 2 aynı alarmı `active = 0` ile kapatır ve bu bilgi aynı yoldan dashboard'a ulaşır.

---

## Herkes için ortak kurallar

| Konu | Kural |
|---|---|
| Mikrodenetleyici | ESP32 DevKit V1 (ESP32-WROOM-32), **Arduino core 3.x** |
| CAN pinleri | **TX = GPIO17, RX = GPIO16** (tüm CAN düğümlerinde aynı) |
| CAN transceiver | MCP2551 (DIP-8), 5 V'tan beslenir, RXD → **1 kΩ + 2 kΩ bölücü** → GPIO16 |
| CAN hızı | **500 kbit/s**, 11-bit standart ID, 8 byte, little-endian |
| CAN sonlandırma | Sadece hattın **iki ucunda**, 100 Ω veya 120 Ω |
| I2C pinleri | **SDA = GPIO21, SCL = GPIO22** |
| SPI pinleri | **SCK = 18, MOSI = 23, MISO = 19, CS = 5** |
| Wi-Fi / ESP-NOW kanalı | **Kanal 6**, AP'de sabitlenir |
| Sıcaklık aralığı | **2.0–8.0 °C**, histerezis 0.5 °C |
| Seri port | **115200 baud**, log formatı `[ZAMAN_ms] [MODUL] mesaj` |
| Kod yapısı | Non-blocking (`delay()` yok), `config.h`'ta tüm sabitler ve bayraklar |
| Test bayrakları | `CAN_ENABLED`, `MQTT_ENABLED` vb. ile her parça tek başına test edilebilir |

### Hızlı referans: CAN ID'leri

| ID | Mesaj | Kaynak |
|---|---|---|
| `0x010` | ALARM | Node 1, Node 2 |
| `0x100` | Sıcaklık + nem | Node 1 |
| `0x200` | Erişim olayı | Node 2 |
| `0x301` / `0x302` / `0x303` | Heartbeat | Node 1 / 2 / 3 |
| `0x700` | PING (gecikme ölçümü) | Node 3 |
| `0x711` / `0x712` | PONG | Node 1 / Node 2 |

### Hızlı referans: MQTT topic'leri

| Topic | İçerik |
|---|---|
| `medchain/gateway/status` | Gateway çevrimiçi mi (LWT) |
| `medchain/node/{1,2,4}/status` | Düğüm ONLINE / OFFLINE (Node 3 için `gateway/status`) |
| `medchain/node/1/telemetry` | Dolap sıcaklık / nem |
| `medchain/node/4/telemetry` | Taşıma kutusu sıcaklık / nem / ivme |
| `medchain/node/2/access` | Kart ve kapı olayları |
| `medchain/node/4/event` | Darbe, düşme, ters dönme |
| `medchain/alarm` | Tüm alarmlar |
| `medchain/stats` | Mesaj sayıları, kayıp, gecikme, RSSI |

---

## Kurulum ve test sırası

Her adım bir öncekinin üzerine kurulur. Bir adım çalışmadan sonrakine geçmeyin.

| # | Adım | Doküman | "Tamam" demek için |
|---|---|---|---|
| 1 | Node 2 tek başına: RFID, kapı, LED, buzzer | node2_access | Kart okununca doğru ses ve LED |
| 2 | Node 4 tek başına: darbe ve sıcaklık | node4_transport | Düşürünce seri portta `DROP` |
| 3 | Node 2 ↔ Node 3 CAN | can_bus, node3_gateway | Node 3'te 500 ms'de bir `0x302` |
| 4 | Node 4 → Node 3 ESP-NOW | esp_now, node3_gateway | Node 3'te 1 Hz telemetri, RSSI |
| 5 | Raspberry Pi: Mosquitto | raspberry_pi | `mosquitto_sub` ile mesajlar görünüyor |
| 6 | Node 3 → MQTT | node3_gateway | Pi'de `medchain/#` topic'leri doluyor |
| 7 | Dashboard gerçek veriyle | dashboard | `DATA_SOURCE: 'mqtt'` ile kartlar canlı |
| 8 | Logger + CSV | raspberry_pi | Alarmlar SQLite'ta, CSV iniyor |
| 9 | **Node 1'i ekleme** | node1_cold, can_bus | Hat bozulmadan `0x301` ve `0x100` geliyor |
| 10 | Ölçümler (gecikme, paket kaybı) ve demo provası | can_bus, esp_now | Rapor grafikleri hazır |

---

## Küçük sözlük

| Terim | Anlamı |
|---|---|
| **CAN bus** | Araçlarda ve endüstride kullanılan, iki telli (CANH, CANL), gürültüye dayanıklı kablolu haberleşme hattı |
| **Arbitration** | CAN'de iki düğüm aynı anda gönderirse küçük ID'li mesajın kazanması |
| **ACK** | Alıcının "aldım" onayı. CAN'de ve ESP-NOW'da donanım otomatik verir |
| **Sonlandırma (termination)** | Hattın uçlarındaki 100–120 Ω direnç, sinyal yansımasını önler |
| **Transceiver** | ESP32'nin dijital TX/RX sinyalini CAN hattının diferansiyel sinyaline çeviren entegre (MCP2551) |
| **ESP-NOW** | Espressif'in router gerektirmeyen, cihazdan cihaza düşük gecikmeli Wi-Fi protokolü |
| **MQTT** | Yayınla/abone ol (publish/subscribe) mesajlaşma protokolü. Broker = Mosquitto |
| **QoS 1** | MQTT'de mesajın en az bir kez teslim edilmesi garantisi |
| **LWT (Last Will)** | Bir istemci beklenmedik koparsa broker'ın onun yerine yayınladığı "öldüm" mesajı |
| **Heartbeat** | Düğümün "hayattayım" demek için düzenli gönderdiği mesaj |
| **RSSI** | Alınan sinyal gücü, dBm. −50 çok iyi, −80 zayıf |
| **NC** | Devre şemasında "Not Connected": pin boş bırakılır |
| **Mock** | Sahte veri. Donanım hazır olmadan arayüzü geliştirmek için |
