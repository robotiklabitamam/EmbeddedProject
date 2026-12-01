# MedChain · Sistem Uygulaması (Kod, Test ve Kurulum)

`medchain_docs/` klasörü sistemin **şartnamesidir** (ne yapılacak). Bu klasör ise **uygulamadır** (ne yapıldı, nerede, nasıl derlenir, nasıl test edilir). Önce [`../medchain_docs/README.md`](../medchain_docs/README.md) okunmalı, sonra bu dosya.

---

## Kısaca

- Dört düğümün, Raspberry Pi'nin ve test aracının **tüm kodu yazıldı**. Firmware'ler **ESP-IDF v6.1** ile derleniyor (Arduino değil; önceki Node 2 / Node 4 çalışmalarıyla aynı altyapı).
- **Node 2 ↔ Node 3 CAN** ve **Node 4 → Node 3 ESP-NOW** hatları **gerçek kartlarda çalıştı** (2 Aralık testi, aşağıda).
- Node 3 (gateway) her MQTT mesajını seri porta da `@MQ <topic> <json>` satırı olarak yazar. **Test terminali** bu satırları okuyup Pi ve dashboard olmadan sistemi canlı gösterir.
- Node 1 ve Raspberry Pi'nin kodu **gerçek koddur** (karta / Pi'ye yüklenmek için yazıldı), ama donanım henüz olmadığı için sadece **PC'de mock testle** denendi. Kartta nasıl test edileceği §7 ve §8'de.

### Durum: ne çalışıyor, ne denenmedi?

| Etiket | Anlamı |
|---|---|
| ✅ **Kartta çalıştı** | Gerçek donanımda denendi ve doğrulandı |
| 🟡 **Kartta denenmedi** | Gerçek kod, derleniyor; donanım var ama bu özellik henüz denenmedi |
| ⚪ **Donanım yok** | Gerçek kod, derleniyor; donanım olmadığı için sadece PC mock testinde denendi |
| 🧪 **Mock** | Sahte veri / simülasyon. Karta yüklenmez, sadece PC'de test için |

| Bileşen | Klasör | Durum |
|---|---|---|
| Node 2 · RFID kart okuma, LED, buzzer | `RFID_MAGNETIC/node2_access_idf` | ✅ |
| Node 2 · CAN (heartbeat, olaylar, alarmlar, PONG) | 〃 | ✅ |
| Node 2 · Kapı (reed switch): yetkili açılış, FORCED_OPEN, DOOR_LEFT_OPEN | 〃 | 🟡 reed bağlı değil (GPIO32 şimdilik GND'de, kapı hep "kapalı") |
| Node 3 · CAN + ESP-NOW alımı, JSON, ONLINE/OFFLINE, kayıp ve gecikme ölçümü | `Gateway/node3_gateway_idf` | ✅ |
| Node 3 · MQTT (Wi-Fi, Mosquitto) | 〃 | ⚪ Pi yok (`MQTT_ENABLED 0`) |
| Node 3 · OLED ekran | 〃 | Büyük ihtimalle **kullanılmayacak**; ekran takılı değilse kod kendini kapatır |
| Node 4 · Darbe, düşme, ters dönme, sıcaklık | `TasimaKutusu` | ✅ |
| Node 4 · ESP-NOW (telemetri, olay, PONG, otomatik gateway MAC) | 〃 | ✅ |
| Test terminali | `MedChain_Terminal` | ✅ |
| Node 1 · Soğuk dolap (BME280, SD kart, CAN, LED) | `sistem/node1_cold_idf` | ⚪ |
| Raspberry Pi · Mosquitto, logger (SQLite), CSV, nginx | `sistem/raspberry_pi` | ⚪ |
| Dashboard · gerçek veriyle (MQTT) | `Website/dashboard` | ⚪ Pi yok. Şu an kendi sahte verisiyle (🧪 `MockDataSource`) çalışıyor |
| PC uçtan uca testi | `sistem/mock_test` | 🧪 |

### 2 Aralık 2026 donanım testi (Node 2 + Node 3 + Node 4)

162 s çalıştırma, test terminali raporu:

| Bağlantı | Alınan | Kayıp | Gecikme ort / maks | Not |
|---|---|---|---|---|
| Node 2 → Node 3 (CAN 500k) | 429 | **0** | 0.5 / 3.0 ms | CAN hata sayaçları 0 |
| Node 4 → Node 3 (ESP-NOW) | 235 | **0** | 4.8 / 18.4 ms | RSSI −50 dBm |

Terminal test listesinde 15 maddeden 12'si işaretlendi: CAN ve ESP-NOW ONLINE, `CARD_OK`, `CARD_DENIED` + `UNKNOWN_CARD`, `GRANT_TIMEOUT`, Node 4 olayı, iki gecikme ölçümü, Node 2 ve Node 4 OFFLINE → ONLINE, Node 2 kaybı 0. İşaretlenmeyen 3 madde (yetkili açılış, FORCED_OPEN başladı/bitti) kapı sensörü bağlı olmadığı için denenemedi.

---

## 1. Klasör haritası

```
~/esp/
├── MedChain_Dokumanlar/
│   ├── medchain_docs/            ← ŞARTNAME (README'ler, şemalar)
│   └── sistem/                   ← BU KLASÖR
│       ├── README.md             ← bu dosya
│       ├── ortak/                ← protokol dosyalarının TEK kaynağı
│       │   ├── can_protocol.h        (CAN ID'leri, byte formatları, pack/unpack)
│       │   ├── espnow_protocol.h     (Node 4 ↔ Node 3 paket struct'ları)
│       │   └── temp_alarm.h          (2–8 °C + histerezis, Node 1 ve mock test)
│       ├── node1_cold_idf/       ← ⚪ Node 1 firmware (gerçek kod, donanım gelince buradan yüklenir)
│       ├── raspberry_pi/         ← ⚪ Pi: kurulum.sh, Mosquitto/nginx/chrony ayarı, logger (gerçek kod)
│       ├── mock_test/            ← 🧪 PC'de uçtan uca simülasyon testi (run_mock_test.sh)
│       ├── guncelle.sh           ← ortak/ → projeler, projeler → kopya/
│       └── kopya/                ← çalışma klasörlerinin kaynak kopyası (paylaşım için)
├── RFID_MAGNETIC/node2_access_idf/   ← ✅ Node 2 (ASIL çalışma yeri)
├── Gateway/node3_gateway_idf/        ← ✅ Node 3 (ASIL çalışma yeri)
├── TasimaKutusu/                     ← ✅ Node 4 (ASIL çalışma yeri)
├── MedChain_Terminal/                ← ✅ test terminali
└── Website/dashboard/                ← dashboard (React)
```

**Kural:** Kod, çalışma klasörlerinde (`RFID_MAGNETIC/`, `Gateway/`, `TasimaKutusu/`, `MedChain_Terminal/`, `Website/`) değiştirilir. `sistem/kopya/` sadece paylaşım içindir, elle değiştirilmez; `./guncelle.sh` ile yenilenir. Protokol değişikliği **sadece** `sistem/ortak/` içinde yapılır, sonra `./guncelle.sh` tüm projelere dağıtır. `mock_test/run_mock_test.sh` kopyaların birebir aynı olduğunu da denetler.

---

## 2. Veri yolu (uygulamadaki hâli)

```
Node 1 ─┐ CAN 500k (0x010 0x100 0x301 0x711)
        ├────────────► Node 3 ── gw_core (JSON) ──┬─► seri port "@MQ topic json" ─► Test terminali (PC)
Node 2 ─┘ (0x010 0x200 0x302 0x712)               └─► MQTT (MQTT_ENABLED 1) ─► Mosquitto (Pi)
Node 4 ── ESP-NOW kanal 6 (Telemetry/Event/Pong) ─►        │                     ├─► logger → SQLite
                                                           ▼                     └─► dashboard (WebSocket)
                                                         OLED
```

- Node 3'ün çekirdeği (`gw_core.cpp`) **donanımdan bağımsızdır**: CAN çerçevesi / ESP-NOW paketi alır, JSON yayınlar. ESP32'de TWAI/ESP-NOW/MQTT katmanları ona bağlanır, PC'de ise mock simülatör bağlanır. Böylece PC'de test edilen kod, karttaki kodun **aynısıdır**.
- Pi yokken (`MQTT_ENABLED 0`) Node 3 Wi-Fi'ye bağlanmaz, radyoyu kanal 6'da sabitler; ESP-NOW çalışır, tüm JSON'lar seri porttan akar.

---

## 3. Bileşenler

### 3.1 Ortak protokol (`ortak/`)
- `can_protocol.h`: [can_bus README §5–6](../medchain_docs/can_bus/README.md) birebir. Her mesaj için struct + `canPackX()` / `canUnpackX()`, little-endian yardımcıları, bayrak bitleri (`N1F_*`, `N2F_*`, `N3F_*`), kod → isim fonksiyonları. Saf C++ (IDF'e bağımlı değil).
- `espnow_protocol.h`: [esp_now README §4](../medchain_docs/esp_now/README.md) birebir, `static_assert` ile 15 / 20 / 8 byte kontrolü, `TFLAG_*` bitleri.
- `temp_alarm.h`: histerezisli 2–8 °C alarmı (Node 1 firmware'i ve mock simülatör aynı fonksiyonu çağırır).

### 3.2 Node 2 – CAN eklendi (`RFID_MAGNETIC/node2_access_idf`)
Önceki RFID/kapı/LED/buzzer kodu **aynen** duruyor. Eklenenler:

| Dosya | Ne yapıyor |
|---|---|
| `can_bus.cpp/.h` | TWAI 500k (GPIO17/16), `twai_transmit(…, 0)` (asla beklemez), alert/bus-off kurtarma, 500 ms `0x302` heartbeat, `0x200` / `0x010` gönderimi, **PONG** |
| `access_fsm.cpp` | `reportEvent()` → CAN `0x200`, `reportAlarm()` → CAN `0x010` (seri port log'u da sürüyor) |
| `main.cpp` | Döngü başında `canService(hbFlags())`; heartbeat bayrakları: bit0 kapı açık, bit1 alarm, bit2 GRANTED, bit3 RFID hatası. **G1**: CAN sağlıksızken 1 Hz yanıp söner |
| `config.h` | `CAN_ENABLED 1`, `CAN_NO_ACK_TEST 0`, `NODE_ID 2`, `HEARTBEAT_MS 500`, CAN pinleri |

- `seq` her mesaj ID'si için ayrı 8-bit sayaç. `uid` alanına kartın ilk 4 byte'ı gider, `user_idx` = `AUTHORIZED_CARDS` sırası (bilinmiyorsa `0xFF`).
- **PONG**: yüksek öncelikli ayrı bir görev `twai_receive` ile bekler, `0x700` + `byte0 == 2` gelince payload'ı **aynen** `0x712` ile geri yollar (şartname "loop başında ilk iş" diyor; bu daha da hızlı ve RC522 sorgusundan etkilenmez).

### 3.3 Node 3 – Gateway (`Gateway/node3_gateway_idf`)

| Dosya | Ne yapıyor | Şartname |
|---|---|---|
| `gw_core.cpp/.h` | Çözme, JSON, ONLINE/OFFLINE, `seq` kayıp sayımı, alarm tablosu, PING planlayıcı + RTT istatistiği, 5 s'de bir `stats` | node3 §4–8 |
| `can_bus.cpp` | TWAI; alım ayrı görevde **zaman damgalı** (gecikme ölçümü doğru olsun), `0x303` heartbeat, bus-off → `CAN_BUS_OFF` alarmı, hata sayaçları | §4 |
| `espnow_rx.cpp` | Callback sadece kuyruğa kopyalar; Node 4 MAC'i ilk paketten **peer** olur; PING gönderir | §5 |
| `mqtt_bridge.cpp` | Wi-Fi + `esp-mqtt` (LWT, QoS 1, retained status), bağlantı yokken alarm/erişim/olay için 50'lik kuyruk, SNTP; ve her yayının `@MQ` seri yansıması | §9 |
| `oled.cpp` | SSD1306, kendi 5×7 fontu, **ayrı görevde** çizer. **Opsiyonel:** ekran büyük ihtimalle kullanılmayacak; takılı değilse açılışta `SSD1306 0x3C bulunamadi` yazar ve kendini kapatır. Tamamen çıkarmak için `OLED_ENABLED 0` | §10 |
| `config.h` | `MQTT_ENABLED 0` (Pi yok), `CAN_SNIFFER`, `PING_ENABLED`, `LATENCY_LOG`, `ESPNOW_TEST_LOG`, `OLED_ENABLED`, stub ağ bilgileri | §12 |

- Açılış sırası §3'teki gibi: OLED → CAN → Wi-Fi → ESP-NOW → MQTT. Açılışta `[ESPNOW] STA MAC: …` ve `Kanal: 6` yazılır.
- `WiFi.setSleep(false)` karşılığı `esp_wifi_set_ps(WIFI_PS_NONE)` yapılır.
- Topic'ler ve JSON alanları §8 ile birebir (mock testte `check_dashboard_compat.py` doğrular). Ek alanlar: `stats.per_node[n].ping_sent / ping_lost` (dashboard yok sayar, terminal gösterir).
- Bir düğüm hiç görülmese de açılıştan zaman aşımı kadar sonra **OFFLINE** yayınlanır (Node 1 yokken dashboard'da OFFLINE görünür, bu doğru).
- Anlık alarmlar (UNKNOWN_CARD, TRANSPORT_DROP, TRANSPORT_SHOCK) OLED'in son satırında 10 s görünür; süreli alarmlar bitene kadar.

### 3.4 Node 4 – ESP-NOW eklendi (`TasimaKutusu`)
Darbe/düşme/sıcaklık kodu **aynen** duruyor. Eklenenler:

| Dosya | Ne yapıyor |
|---|---|
| `espnow_protocol.h` | Node 3 ile ortak paketler (`transport.h` artık bunu içerir) |
| `espnow_tx.cpp` | Wi-Fi STA (bağlanmadan), kanal 6, ESP-NOW; telemetri tekrar yok; olay: 50 ms arayla 3 tekrar, sonra 10'luk kuyrukta bekler; PING → PONG; sonuçlar callback'ten kuyrukla gelir |
| `transport_stub.cpp` | Sadece `ESPNOW_ENABLED 0` iken derlenir (seri porta özet) |
| `main.cpp` | `transportBegin()` kalibrasyondan önce, döngünün **ilk işi** `transportService()` |
| `config.h` | `ESPNOW_ENABLED 1`, `GATEWAY_MAC` (stub), `EVENT_RETRY 3`, `EVENT_RETRY_MS 50`, `EVENT_QUEUE_LEN 10` |

- **`GATEWAY_MAC` otomatik modu:** `config.h`'ta MAC hepsi `0x00` bırakılırsa Node 4 broadcast ile başlar; Node 3 onu görüp PING atınca gateway'in MAC'ini **kendisi öğrenir** ve unicast'e (ACK'li) geçer. Seri porta kalıcı yapmak için `config.h` satırını da yazar. İsterseniz o satırı `config.h`'a yapıştırın, istemezseniz otomatik mod her açılışta aynı işi yapar.

### 3.5 Node 1 – Soğuk dolap (`sistem/node1_cold_idf`)
| Dosya | Ne yapıyor |
|---|---|
| `env.cpp` | BME280 (Node 4'te denenmiş sürücüden), 100 kHz I2C, 3 ardışık hata → `SENSOR_FAULT`, 5 s'de bir yeniden deneme |
| `sdlog.cpp` | SD kart (SPI), `LOG_nnnn.CSV` (en büyük numara + 1), 10 satırda bir `fsync`, hata → 30 s'de bir yeniden dener. **Ayrı görevde**: kart yokken mount denemesi CAN heartbeat'ini geciktirmez |
| `can_bus.cpp` | Node 2'nin CAN katmanıyla aynı yapı: `0x100`, `0x010` (byte 3–4 sıcaklık), `0x301`, `0x711` PONG |
| `led.cpp` | Normal 2 s'de kısa yanıp sönme · alarm sabit · sensör hatası 1 Hz · SD hatası 3 kısa yanıp sönme |
| `main.cpp` | 1 Hz ölçüm → alarm (`temp_alarm.h`) → CAN + SD; aktif alarm 10 s'de bir tekrar |

Donanım gelince: [node1_cold README §9–10](../medchain_docs/node1_cold/README.md) ve aşağıdaki §7.

### 3.6 Raspberry Pi (`sistem/raspberry_pi`)
- `kurulum.sh`: Mosquitto (1883 + WebSocket 9001), logger servisi, nginx (8080), isteğe bağlı chrony. `sudo ./kurulum.sh [--chrony]`.
- `logger/logger.py`: `medchain/#` → SQLite (`/var/lib/medchain/medchain.db`), WAL, 50 kayıt / 2 s commit, `stats` dakikada bir, UPDATE/DELETE **tetikleyicilerle engelli**, dakikalık özet log, 5 s'de bir yeniden bağlanma. Veritabanı mantığı (`MessageStore`) paho'dan bağımsız, mock testte doğrudan denenir.
- `logger/export_csv.py`: `--kind --from --to --node`, `;` ayırıcı, UTF-8 BOM, JSON alanları açılmış sütunlar (`flags.door_open` gibi).
- `conf/`: `medchain.conf` (Mosquitto), `nginx_medchain`, `chrony_medchain.conf`.

### 3.7 Dashboard (`Website/dashboard`) – tek değişiklik
`src/data/parse.ts`: gateway saati SNTP ile senkron değilken şartname gereği `"ts": null` gönderiyor ([node3 §8.1](../medchain_docs/node3_gateway/README.md)), ama `parse.ts` telemetri/erişim/olay mesajlarında `ts`'i **zorunlu sayı** istiyordu: Pi'de chrony yoksa bu mesajlar **atılırdı**. Artık `ts` yoksa `NaN` olur (alarm mesajlarında zaten böyleydi): mesaj işlenir, sadece gecikme hesabı atlanır, CSV'de `ts` sütunu boş kalır. Bu makinede Node.js olmadığı için `npm run build` / `tsc` ile denetlenemedi; ilk fırsatta `npm run typecheck` çalıştırın.

### 3.8 Test terminali (`MedChain_Terminal/medchain_terminal.py`)
Bkz. §5. Kullanım ayrıntıları: [`MedChain_Terminal/README.md`](../../MedChain_Terminal/README.md).

---

## 4. Şartnameden bilinçli farklar

| Konu | Şartname | Uygulama | Neden |
|---|---|---|---|
| Platform | Arduino core 3.x | **ESP-IDF v6.1** | Node 2 ve Node 4 zaten IDF'teydi; TWAI, ESP-NOW, esp-mqtt aynı API'ler |
| CAN sürücüsü | `driver/twai.h` | Aynı (IDF 6.1'de "legacy", uyarısı `sdkconfig.defaults`'ta kapatıldı) | README'deki `twai_*` akışı birebir korunsun |
| PONG | `loop()` başında | Ayrı yüksek öncelikli görev (Node 1, 2) / döngünün ilk işi (Node 4) | Ölçülen gecikmeye döngü ve SPI süresi eklenmesin |
| Node 3 CAN alımı | `loop()`'ta `twai_receive(…, 0)` | Ayrı görev + zaman damgası, işleme yine ana döngüde | Gecikme ölçümü ±1 ms yerine µs doğrulukta |
| Node 4 `GATEWAY_MAC` | Elle girilir | Elle girilebilir **veya** boş bırakılırsa ilk PING'den öğrenilir | Kart değişince yeniden derleme gerekmesin |
| Node 4 bekletilen olay | Bağlantı dönünce gönderilir | Gönderilir ama **yeni `seq`** ile | Geç gelen eski `seq`'i gateway "yeniden başlama" sanıp kayıp sayacını bozmasın. Kayıp oranı radyo kaybını doğru gösterir |
| Node 3 tekrar gelen ESP-NOW paketi | – | Aynı `seq` ikinci kez gelirse atılır | ACK kaybolup tekrar gönderilen olay dashboard'da iki kez görünmesin |
| Node 1 BME280 modu | Forced | Normal mod, 500 ms standby | Okuma anında dönüşüm beklenmez, döngü bloklanmaz; ölçüm kalitesi aynı |
| OLED kütüphanesi | U8g2 / Adafruit | Kendi sürücü + 5×7 font | IDF'te ek bileşen gerekmesin |
| BLE, ESP-NOW şifreleme | Opsiyonel | **Yazılmadı** (`BLE_ENABLED`/`ESPNOW_ENCRYPT` 1 yapılırsa derleme hata verir) | Önce temel sistem |

---

## 5. 3 düğümlü test (Node 1 ve Pi olmadan)

### 5.1 Kurulum kontrolü
| Düğüm | Donanım | `config.h` |
|---|---|---|
| Node 2 | RC522, reed, LED'ler, buzzer, MCP2551, **CANH–CANL 100 Ω** | `CAN_ENABLED 1`, `CAN_NO_ACK_TEST 0` |
| Node 3 | MCP2551, **CANH–CANL 100 Ω** (OLED gerekmez) | `MQTT_ENABLED 0`, `PING_ENABLED 1` |
| Node 4 | MPU6050 + BME280, USB/powerbank | `ESPNOW_ENABLED 1`, `GATEWAY_MAC` hepsi 0 (otomatik) veya Node 3'ün MAC'i |
| CAN hattı | Node 2 ↔ Node 3: sarı CANH, yeşil CANL, **siyah GND** | Güç kapalıyken CANH–CANL ≈ **50 Ω** ([can_bus §3](../medchain_docs/can_bus/README.md)) |

**Kapı sensörü (reed) hakkında:** GPIO32 `INPUT_PULLUP`'tır: **LOW = kapı kapalı, HIGH = açık**. Reed hiç bağlı değilse pin HIGH okunur, kod kapıyı açık sanar ve kart okutulmadığı için **FORCED_OPEN sireni** çalar. Reed bağlanana kadar GPIO32'yi GND'ye bağlamak (kapı hep "kapalı") doğru geçici çözümdür; bu durumda kapı adımları (§5.4 adım 5, 7, 8) denenemez. Reed bağlanınca: GND teli sökülür, reed'in bir ucu GPIO32'ye, diğer ucu GND'ye. Mıknatıs yakınken Node 2 açılışta `[DOOR] Baslangic: kapi KAPALI` yazmalı, mıknatıs uzaklaşınca R1 yanmalı.

### 5.2 Derleme ve yükleme
Üç kartı da USB'ye takın, portları öğrenin (`ls /dev/ttyUSB*`; kartı çıkarıp takarak hangisinin hangisi olduğunu görün).

```bash
source ~/.espressif/tools/activate_idf_v6.1.sh

cd ~/esp/Gateway/node3_gateway_idf     && idf.py -p /dev/ttyUSB0 flash
cd ~/esp/RFID_MAGNETIC/node2_access_idf && idf.py -p /dev/ttyUSB1 flash
cd ~/esp/TasimaKutusu                  && idf.py -p /dev/ttyUSB2 flash
```
- Node 3'ün ilk derlemesi `espressif/mqtt` bileşenini bir kez indirir (internet gerekir; bu makinede indirildi, `managed_components/` altında duruyor).
- Node 4 açılışta 2 s kalibrasyon yapar: **kutu düz ve hareketsiz** olsun.

### 5.3 Terminal
```bash
python3 ~/esp/MedChain_Terminal/medchain_terminal.py
```
Portları kendisi bulur ve çıktılarına bakarak GW / N2 / N4 diye etiketler (elle: `--gw /dev/ttyUSB0 --n2 /dev/ttyUSB1 --n4 /dev/ttyUSB2`). `idf.py monitor` açıkken port meşgul olur, önce onu kapatın. Açarken kartları resetlemez; açılış satırlarını görmek için `R`.

### 5.4 Adımlar
Terminalin sağ üstündeki **test listesi** olay görüldükçe kendiliğinden işaretlenir.

| # | Yapın | Terminalde beklenen | Liste maddesi |
|---|---|---|---|
| 1 | Hepsini açın | GW `CANLI`, `@MQ` sayısı artıyor | Gateway seri çıktısı |
| 2 | Bekleyin (≤2 s) | N2 `ONLINE`; N1 `OFFLINE (kurulmadı)` normal | Node 2 → ONLINE |
| 3 | Bekleyin (≤3 s) | N4 `ONLINE`, sıcaklık, RSSI; N4 ham çıktısında `Gateway MAC ogrenildi` | Node 4 → ONLINE, ~1 Hz |
| 4 | ~10 s bekleyin | İstatistikte N2 ve N4 gecikmesi (CAN birkaç ms altı, ESP-NOW 2–10 ms) | Gecikme ölçüldü ×2 |
| 5 | (reed gerekli) Yetkili kart, 10 s içinde kapıyı aç, kapat | `CARD_OK` → `DOOR_OPEN_AUTH` → `DOOR_CLOSED` | Yetkili kart, açılış+kapanış |
| 6 | Yetkisiz kart (mavi anahtarlık) | `CARD_DENIED` + alarm `UNKNOWN_CARD` | Yetkisiz kart |
| 7 | (reed gerekli) Kart okutmadan kapıyı aç | Kırmızı alarm çubuğu `FORCED_OPEN` | FORCED_OPEN başladı |
| 8 | (reed gerekli) Yetkili kart okut | `ALARM BITTI N2 FORCED_OPEN`, `ALARM_ACK` | FORCED_OPEN bitti |
| 9 | Kutuyu masaya vur / süngere düşür | `N4 SHOCK …` / `N4 DROP h~…cm` (şiddet ≥2 ise alarm) | Node 4 olayı |
| 10 | Node 2 CAN kablosunu çek, 5 s sonra tak | N2 `OFFLINE` → `ONLINE`; Node 2'de G1 1 Hz yanıp söner, takınca sabit | Node 2 OFFLINE → ONLINE |
| 11 | Node 4'ü kapat, aç | N4 `OFFLINE` (3 s) → `ONLINE` | Node 4 OFFLINE → ONLINE |
| 12 | Birkaç dakika çalıştırın | N2 kayıp 0 (≥200 mesaj) | Node 2 CAN kaybı 0 |

`s` tuşu ya da çıkış (`q`) test raporunu `MedChain_Terminal/logs/<tarih>/rapor_*.md` olarak kaydeder; tüm portların ham çıktısı da aynı klasördedir. Rapordaki tablo sunumdaki ölçüm tablolarına (gecikme, kayıp, RSSI) doğrudan girer.

### 5.5 Ölçümler (şartname 5.6)
- **Gecikme CSV:** Node 3 `config.h` → `LATENCY_LOG 1`; GW ham çıktısında `node;link;rtt_us;one_way_us` satırları (logs/ altındaki dosyadan grafiğe).
- **Menzil:** `ESPNOW_TEST_LOG 1`; Node 4'ü 1/5/10 m'ye götürün, her mesafede 2 dk bekleyin, terminalde N4 `Kayip %` ve RSSI'yi not edin ([esp_now §8](../medchain_docs/esp_now/README.md)).
- **CAN çerçeveleri:** `CAN_SNIFFER 1` her çerçeveyi ham yazar.

---

## 6. Mock test (PC, donanımsız)

```bash
cd ~/esp/MedChain_Dokumanlar/sistem/mock_test && ./run_mock_test.sh
```
| Adım | Ne denetlenir | Son çalıştırma |
|---|---|---|
| 0 | `ortak/` dosyaları tüm projelerde birebir aynı | ✅ 6/6 |
| 1 | **Gerçek** `gw_core.cpp` + Node 1/2/4 simülatörü, 120 s senaryo: kart, kapı, FORCED_OPEN, UNKNOWN_CARD, Node 1 TEMP_HIGH (10 s tekrar, histerezis), DROP/SHOCK/FLIP, ACK kaybıyla tekrar gelen paket, %25 paket kaybı, CAN kablosu çekme, Node 4 menzil dışı + yeniden başlama, RFID ve BME280 hatası, bozuk paketler, BUS_OFF | ✅ 30/30 kontrol |
| 2 | Üretilen 387 JSON'un dashboard `parse.ts` kurallarına ve `catalog.ts` kodlarına uyması | ✅ 387 kabul, 0 red |
| 3 | Pi logger: kayıt politikası, node alanı, **silinemez/değiştirilemez**, CSV (BOM, başlık) | ✅ 8/8 |
| 4 | Test terminali gateway çıktısını çözüp test listesini işaretliyor | ✅ 14/15 (kablo bilerek çekildiği için "kayıp 0" maddesi beklenen şekilde boş) |

Çıktılar `mock_out/`: `mqtt.jsonl` (her MQTT mesajı), `gateway_serial.log` (Node 3'ün seri çıktısının aynısı), `medchain.db`, `alarmlar.csv`. Terminali mock veriyle canlı izlemek için:
```bash
python3 ~/esp/MedChain_Terminal/medchain_terminal.py --replay ~/esp/MedChain_Dokumanlar/sistem/mock_test/mock_out/gateway_serial.log
```

**Mock testin kapsamadığı:** radyo/kablo fiziği, TWAI/ESP-NOW sürücü davranışı, OLED, SD kart, gerçek Mosquitto bağlantısı. Bunlar kartta denenir (§5, §7, §8).

---

## 7. Node 1'i gerçek donanımda test etmek

Node 1'in kodu (`sistem/node1_cold_idf`) gerçek firmware'dir; bugüne kadar sadece derlendi ve alarm mantığı PC'de denendi. Donanım gelince şu sırayla:

### 7.1 Tek başına (CAN hattına dokunmadan)
Devre: [node1_cold README §3](../medchain_docs/node1_cold/README.md) ve `node1_devre_semasi.png`. MCP2551 henüz hatta **bağlanmaz**.

`main/config.h`: `CAN_ENABLED 0`, `DEMO_TEMP_RANGE 1` (elle ısıtarak alarm denemek için).
```bash
source ~/.espressif/tools/activate_idf_v6.1.sh
cd ~/esp/MedChain_Dokumanlar/sistem/node1_cold_idf
idf.py set-target esp32          # sadece ilk sefer
idf.py -p /dev/ttyUSBx flash monitor
```

| # | Yapın | Seri portta beklenen | Geçti mi? |
|---|---|---|---|
| 1 | Açın | `[I2C] Tarama: ... 0x76`, `[ENV] BME280 bulundu adres=0x76 chip_id=0x60` | chip_id 0x58 ise sensör BMP280'dir, nem ölçmez |
| 2 | SD kart takılı açın | `[SD] Kart OK, dosya /LOG_0001.CSV` (her açılışta numara 1 artar) | |
| 3 | Bekleyin | Her saniye `[ENV] T=..C RH=..%`, LED 2 s'de bir kısa yanıp söner | |
| 4 | Sensörü elle ısıtın (> 26 °C) | `[ALM] TEMP_HIGH active=1`, LED **sabit** yanar | |
| 5 | Bırakın, soğusun (< 25.5 °C) | `[ALM] TEMP_HIGH active=0` tek kez; sınırda açılıp kapanmaz | Histerezis |
| 6 | BME280'in SDA telini çekin | ~3 s içinde `SENSOR_FAULT active=1`, LED 1 Hz | |
| 7 | Teli geri takın | 5 s içinde `SENSOR_FAULT active=0` | |
| 8 | Çalışırken SD'yi çıkarın | En geç ~10 s içinde (yazma 10 satırda bir diske gider) `[SD] Yazma hatasi`, LED 3 kısa yanıp sönme deseni; ölçümler devam eder | Kart takılınca 30 s içinde yeni dosya açılır |
| 9 | Gücü kesin, SD'yi bilgisayarda açın | `LOG_000x.CSV`: `uptime_ms;temp_c;rh;alarm;can_ok;seq` satırları | Son ≤10 s eksik olabilir (normal) |

Sonra `DEMO_TEMP_RANGE 0` yapın (gerçek 2–8 °C aralığı).

### 7.2 CAN hattına ekleme
1. Tüm kartların gücünü kesin. **Node 2'deki 100 Ω'u sökün**, Node 1'in CANH–CANL satırlarına takın ([can_bus §8](../medchain_docs/can_bus/README.md), `can_bus_final_semasi.png`).
2. Node 1 → Node 2: sarı CANH, yeşil CANL, **siyah GND**.
3. Güç kapalıyken herhangi bir düğümde CANH–CANL ≈ **50 Ω** ölçün. 33 Ω ise Node 2'deki direnç hâlâ takılı.
4. Node 1 `config.h`: `CAN_ENABLED 1`, yükleyin. Açma sırası: Node 3 → Node 2 → Node 1.

| # | Kontrol | Beklenen (test terminalinde) |
|---|---|---|
| 1 | Düğüm durumu | N1 `ONLINE`, sıcaklık ve nem görünüyor |
| 2 | Node 2 bozulmadı mı | N2 hâlâ `ONLINE`, N2 kaybı artmıyor |
| 3 | Gecikme | İstatistikte N1 satırında ~0.5 ms (Node 2 ile aynı seviye) |
| 4 | Alarm | Dolabı ısıtın (veya demo aralığı): `ALARM N1 TEMP_HIGH value=..`, aktifken 10 s'de bir tekrar, bitince `ALARM BITTI` |
| 5 | Kablo | Node 1 CAN kablosu çekilince 2 s'de `OFFLINE`; bu sırada SD'ye kayıt **devam eder** (`can_ok` sütunu 0) |
| 6 | Arbitration | Node 1 alarmı ile Node 2 kart olayını aynı anda tetikleyin: ikisi de kaybolmadan gelir |

Node 3'te değişiklik gerekmez.

## 8. Raspberry Pi'yi gerçek donanımda test etmek

`sistem/raspberry_pi` gerçek kurulum ve servis kodudur; logger'ın veritabanı mantığı PC'de mock testle denendi, Mosquitto / nginx / ağ hiç denenmedi.

### 8.1 Kurulum
1. Pi'ye Raspberry Pi OS Lite yazın, SSH açın ([raspberry_pi README §3](../medchain_docs/raspberry_pi/README.md)).
2. Ağ: router (Düzen A) veya Pi hotspot (Düzen B), **kanal 6** (README §4).
3. Klasörü Pi'ye kopyalayıp kurun (bir kez internet gerekir):
   ```bash
   scp -r ~/esp/MedChain_Dokumanlar/sistem/raspberry_pi pi@medchain-pi.local:~/
   ssh pi@medchain-pi.local
   cd ~/raspberry_pi && sudo ./kurulum.sh --chrony
   ```

### 8.2 Pi'yi tek başına denemek (düğüm olmadan)
| # | Komut (Pi'de) | Beklenen |
|---|---|---|
| 1 | `systemctl status mosquitto medchain-logger nginx` | Üçü de `active (running)` |
| 2 | 1. pencere: `mosquitto_sub -h localhost -t 'medchain/#' -v` · 2. pencere: `mosquitto_pub -h localhost -t medchain/alarm -q 1 -m '{"node":2,"code":"FORCED_OPEN","active":true,"uid":null,"value":null,"seq":1,"ts":null}'` | Mesaj 1. pencerede görünür |
| 3 | `sqlite3 /var/lib/medchain/medchain.db "SELECT kind, payload FROM messages;"` | Adım 2'deki alarm kayıtlı |
| 4 | `sqlite3 /var/lib/medchain/medchain.db "DELETE FROM messages WHERE id=1;"` | `Error: Kayitlar silinemez` (sunum için) |
| 5 | `python3 /opt/medchain/logger/export_csv.py --kind alarm --db /var/lib/medchain/medchain.db > a.csv` | `a.csv` Excel'de Türkçe karakterlerle açılır |
| 6 | Laptoptan `http://<Pi IP>:8080` | nginx sayfası (dashboard henüz kopyalanmadıysa bilgi yazısı) |
| 7 | `iw dev wlan0 info` (hotspot) veya router paneli | `channel 6` |

### 8.3 Gateway'i Pi'ye bağlamak
1. Node 3 `config.h`: `MQTT_ENABLED 1`, `WIFI_SSID`, `WIFI_PASSWORD`, `MQTT_HOST` (Pi IP'si; hotspot düzeninde `10.42.0.1`). Yükleyin.
2. Node 3 seri portunda (terminal, `1` paneli): `[WIFI] Baglandi. AP kanali 6` ve `[MQTT] Baglandi`. Kanal 6 değilse uyarı basar ve Node 4 kopar.
3. Pi'de `mosquitto_sub -h localhost -t 'medchain/#' -v`: terminaldeki `@MQ` satırlarının **aynısı** akar.
4. Wi-Fi bağlandıktan sonra terminalde N4 hâlâ `ONLINE` olmalı (kanal aynı).
5. **Dayanıklılık:** Node 3'ün gücünü kesin. ~15 s içinde `mosquitto_sub`'da `medchain/gateway/status {"online":false}` (LWT) görünür. Pi'nin Wi-Fi'sini kısa süre kapatıp Node 2'de yetkisiz kart okutun; bağlantı gelince alarm Pi'ye geç de olsa ulaşır.
6. `sqlite3 … "SELECT COUNT(*) FROM messages;"` sayısı artmalı; `journalctl -u medchain-logger -f`'de dakikada bir `alindi=… yazildi=…`.

### 8.4 Dashboard'u gerçek veriyle açmak
`Website/dashboard/src/config.ts`: `DATA_SOURCE: 'mqtt'`, `MQTT_URL: 'ws://<Pi IP>:9001'`, `USERS` sırası Node 2'nin `AUTHORIZED_CARDS` sırasıyla aynı. Sonra `npm install && npm run typecheck && npm run build`, `dist/` → Pi `/var/www/medchain` ([raspberry_pi README §8](../medchain_docs/raspberry_pi/README.md)). Tarayıcıda header'da **Bağlı**, düğüm kartları ve grafikler canlı olmalı; Node 2'de yetkisiz kart okutunca 2 s içinde alarm banner'ı açılmalı.

## 9. Sorun giderme (bu uygulamaya özel)

| Belirti | Olası sebep |
|---|---|
| Terminalde port `(YOK)` | `idf.py monitor` açık, kart takılı değil veya kullanıcı `dialout` grubunda değil (`sudo usermod -aG dialout $USER`, oturumu kapatıp açın) |
| GW `SESSIZ` | Node 3 yanlış porta yüklendi / resetlenmedi (`R`) |
| N2 hiç ONLINE olmuyor, Node 2 log'unda `Error passive` | CAN hattı: CANH/CANL ters, GND yok, Node 3'te TWAI başlamadı (`[CAN] TWAI 500k basladi` satırı?) |
| N2 G1 sürekli 1 Hz yanıp sönüyor | Node 2 ACK alamıyor: Node 3 kapalı ya da hat kopuk |
| N4 ONLINE değil, N4 log'unda telemetri `FAIL` | Kanal: Node 3 `MQTT_ENABLED 0` iken kanal 6'da sabit; `GATEWAY_MAC` elle yanlış girildiyse sıfırlayıp otomatik modu kullanın |
| N4 ONLINE ama ESP-NOW gecikmesi yok | Node 4 PONG atmıyor: Node 4 eski firmware'de mi? (açılışta `ESP-NOW: acik` yazmalı) |
| OLED boş | `[OLED] SSD1306 0x3C bulunamadi` → adres/kablo; gateway etkilenmez |

## 10. Bilinen sınırlamalar
- Kapı (reed switch) olayları kartta henüz denenmedi (§5.1).
- Node 1 ve Raspberry Pi kodu donanımda **çalıştırılmadı** (derleme + PC mock testi var). Test rehberi §7–8.
- MQTT yolu derleniyor, gerçek Mosquitto'ya karşı denenmedi.
- OLED büyük ihtimalle kullanılmayacak; kod duruyor ama kartta denenmedi.
- BLE ve ESP-NOW şifreleme yok.
- Dashboard'daki `parse.ts` değişikliği tip denetiminden geçirilmedi (bu makinede Node.js yok).
- Node 2'nin CAN TX kuyruğu (16) hat kopukken dolar; o sırada oluşan olaylar kaybolabilir (seri port log'unda görünürler).
