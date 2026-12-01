# MedChain · Node 1 – Soğuk Dolap Düğümü

> **Durum: henüz kurulmadı.** Şu anki devrede Node 1 yok. Bu README, kurulduğunda nasıl olacağını ve hatta **mevcut sistemi bozmadan** nasıl ekleneceğini anlatır (bölüm 10).

![Node 1 devre şeması](node1_devre_semasi.png)

---

## Kısaca

- Node 1, ilaç dolabının (gösterimde buz aküsü konmuş soğutucu kutunun) **sıcaklık ve nemini** saniyede bir ölçer.
- Ölçümü **CAN** üzerinden gateway'e (Node 3) gönderir ve **SD karta** da yazar. CAN koparsa bile kayıt devam eder ("kara kutu").
- Sıcaklık **2–8 °C dışına** çıkınca CAN'e **alarm** gönderir ve kırmızı LED'i yakar.
- Donanım az: ESP32, BME280 (I2C), MicroSD modülü (SPI), MCP2551 (CAN), bir LED.
- Node 1, CAN hattının **bir ucudur**, yani üzerinde **100 Ω sonlandırma direnci** takılıdır.

**Kim okumalı:** Node 1'i kuracak ve kodlayacak kişi. CAN mesaj formatları [`can_bus/README.md`](../can_bus/README.md)'dedir.

> **Claude Code'a not:** Pin haritası, eşikler ve CAN formatları **bağlayıcıdır**. ESP32 Arduino core **3.x**, tamamen **non-blocking** (`delay()` yok).

---

## 1. Görev

| İş | Ayrıntı |
|---|---|
| Sıcaklık + nem ölçümü | BME280, 1 Hz |
| CAN'e telemetri | `0x100`, 1 s'de bir |
| Sıcaklık alarmı | 2.0–8.0 °C dışı → `0x010` ALARM (`TEMP_HIGH` / `TEMP_LOW`), histerezis 0.5 °C |
| Kara kutu | Her ölçüm SD karta CSV satırı olarak yazılır |
| Heartbeat | `0x301`, 500 ms'de bir |
| Gecikme ölçümüne cevap | `0x700` PING → `0x711` PONG |
| Yerel uyarı | Kırmızı LED |

---

## 2. Donanım

| Parça | Adet | Not |
|---|---|---|
| ESP32 DevKit V1 | 1 | |
| BME280 modülü (I2C) | 1 | **BMP280 değil**: chip ID 0x60 olmalı (BMP280 = 0x58, nem ölçmez) |
| MicroSD kart modülü (SPI) | 1 | Yaygın mavi modül (üzerinde AMS1117 regülatörü olan) **5 V** ile beslenir |
| MicroSD kart 8–32 GB | 1 | **FAT32** formatlı |
| MCP2551 (DIP-8) | 1 | CAN transceiver |
| Direnç 1 kΩ + 2 kΩ (veya 2.2 kΩ) | 1'er | MCP2551 RXD bölücü |
| Direnç 100 Ω (veya 120 Ω) | 1 | CAN sonlandırma (Node 1 hat ucu) |
| Kondansatör 100 nF | 1 | MCP2551 VDD–GND |
| LED kırmızı + 220 Ω | 1'er | Alarm LED'i |
| Breadboard, jumper, ~30 cm 4'lü kablo | – | BME280'i kutunun içine uzatmak için |

---

## 3. Pin haritası

| ESP32 pini | Bağlandığı yer | Not |
|---|---|---|
| 3V3 | BME280 VIN | |
| GND | BME280 GND, SD GND, MCP2551 VSS + Rs, LED katot, CAN GND teli | Tüm GND'ler ortak |
| VIN (5 V) | SD modülü VCC, MCP2551 VDD | Breadboard'un + şeridine alın, ikisi oradan beslensin |
| GPIO21 | BME280 SDA | I2C |
| GPIO22 | BME280 SCL | I2C |
| GPIO5 | SD CS | SPI |
| GPIO18 | SD SCK | SPI |
| GPIO23 | SD MOSI | SPI |
| GPIO19 | SD MISO | SPI |
| GPIO25 | 220 Ω → kırmızı LED → GND | Alarm LED'i |
| GPIO17 | MCP2551 1 TXD | CAN TX |
| GPIO16 | MCP2551 4 RXD, **1 kΩ + 2 kΩ bölücüden** | CAN RX |

**MCP2551'in diğer pinleri:** 2 VSS → GND · 3 VDD → 5 V (+100 nF → GND) · 5 Vref → boş · 6 CANL / 7 CANH → hat · 8 Rs → GND · **CANH–CANL arasına 100 Ω.**

### Önemli bağlantı notları
- **SD modülü:** Üzerinde 3 bacaklı küçük bir regülatör (AMS1117) varsa VCC = **5 V**. Regülatörsüz, sadece 3.3 V'luk modülse VCC = **3V3**. 5 V'luk modülü 3.3 V ile beslerseniz kart okunmaz.
- **BME280 kutunun içinde:** ESP32 kutunun dışında durur, BME280 ~30 cm kabloyla kutunun içine sarkıtılır. Kablolar kapağın contasından geçirilir. Uzun kabloda I2C hızı **100 kHz** olmalı (`Wire.setClock(100000)`).
- **Adres:** BME280 SDO → GND → adres `0x76`. Bulunamazsa kod `0x77`'yi de dener.

---

## 4. Ölçüm ve alarm mantığı

- BME280: forced mode, oversampling ×1, filtre kapalı. **1 Hz**.
- **Alarm aralığı:** `TEMP_MIN_C = 2.0`, `TEMP_MAX_C = 8.0`, `TEMP_HYST_C = 0.5`.

| Durum | Ne olur |
|---|---|
| Sıcaklık > 8.0 °C | `TEMP_HIGH` başlar: CAN `0x010` (kod `0x01`, active 1), LED yanar |
| Sonra < 7.5 °C | `TEMP_HIGH` biter: CAN `0x010` (kod `0x01`, active 0), LED söner |
| Sıcaklık < 2.0 °C | `TEMP_LOW` başlar (kod `0x02`) |
| Sonra > 2.5 °C | `TEMP_LOW` biter |
| BME280 3 ardışık okumada cevap vermiyor | `SENSOR_FAULT` (kod `0x0F`, active 1). Her 5 s'de yeniden başlatma denenir. Düzelince active 0 |

- Histerezis, sıcaklık tam sınırdayken alarmın sürekli açılıp kapanmasını önler.
- **Demo modu:** `DEMO_TEMP_RANGE 1` ise `TEMP_MAX_C = 26.0`. Sensörü elle tutup ısıtınca alarm verir. Soğutucu kutu yoksa provada işe yarar.
- Alarm aktifken CAN'e her **10 s'de bir** `active 1` tekrar gönderilir. Node 3 yeni açıldıysa veya ilk mesaj kaybolduysa alarm bilgisi böylece ulaşır.

### LED

| Durum | LED |
|---|---|
| Normal | 2 s'de bir kısa yanıp söner (canlılık) |
| Sıcaklık alarmı | Sabit yanar |
| Sensör hatası | 1 Hz yanıp söner |
| SD kart hatası | 3 kısa yanıp sönme, 2 s ara |

---

## 5. SD kart kara kutu

- Açılışta kart takılı değilse veya okunamazsa `SD hatası` bayrağı set edilir, düğüm **çalışmaya devam eder**. Her 30 s'de yeniden denenir.
- Her açılışta **yeni dosya** açılır: `/LOG_0001.CSV`, `/LOG_0002.CSV` … (kartta mevcut en büyük numara + 1).
- Başlık ve satır formatı (ayırıcı `;`):
  ```
  uptime_ms;temp_c;rh;alarm;can_ok;seq
  15234;4.62;51.3;0;1;17
  16234;4.65;51.2;0;1;18
  ```
- ESP32'de gerçek zaman saati yok, bu yüzden zaman açılıştan beri geçen süre (`uptime_ms`). Dashboard tarafındaki kayıtla eşleştirmek için `seq` sütunu kullanılır.
- Karta her satırda yazılır ama **10 satırda bir** `flush()` yapılır (kartı korumak için). Güç kesilirse en fazla son 10 saniye kaybolur.
- Kartı çıkarmadan önce düğümün gücünü kesin.

---

## 6. CAN mesajları

Formatların tamamı [`can_bus/README.md`](../can_bus/README.md) bölüm 6'dadır. Node 1'in kullandıkları:

| ID | Ne zaman | İçerik |
|---|---|---|
| `0x100` | 1 s | `temp_cx100`, `rh_x100`, `flags`, `seq` |
| `0x010` | Alarm başlayınca / bitince / aktifken 10 s'de bir | `node_id = 1`, kod `0x01` / `0x02` / `0x0F`, `active`, byte 3–4 = `temp_cx100` |
| `0x301` | 500 ms | Heartbeat: `flags` (bit0 sıcaklık alarmı, bit1 SD hatası, bit2 sensör hatası), `uptime_s`, `tx_err`, `seq` |
| `0x711` | `0x700` gelince ve byte 0 = 1 ise | PING payload'ı **aynen** |

**CAN kuralları (Node 2 ile aynı):**
- `twai_transmit` timeout = 0, CAN yüzünden asla beklenmez.
- `BUS_OFF` olursa `twai_initiate_recovery()`, toparlanınca `twai_start()`.
- Gelen mesajlar her döngüde okunur. Sadece `0x700` işlenir, gerisi atılır (RX kuyruğu dolmasın).
- `CAN_ENABLED 0` → CAN tamamen kapalı (tek başına test). `CAN_NO_ACK_TEST 1` → hatta başka düğüm yokken gönderim testi.

---

## 7. Seri port çıktısı

115200 baud, `[ZAMAN_ms] [MODUL] mesaj`:
```
[1203] [ENV] BME280 bulundu adres=0x76 chip_id=0x60
[1210] [SD]  Kart OK, dosya /LOG_0004.CSV
[1215] [CAN] TWAI 500k basladi
[15234] [ENV] T=4.62C RH=51.3%
[61002] [ALM] TEMP_HIGH active=1 T=8.14C
```

---

## 8. Yazılım gereksinimleri

- **Platform:** Arduino IDE 2.x + "esp32 by Espressif Systems" **3.x** (PlatformIO ise `pioarduino`).
- **Kütüphaneler:** `Adafruit BME280 Library` + `Adafruit Unified Sensor`, SD için core'daki `SD.h`, CAN için `driver/twai.h`.
- **`can_protocol.h`:** Node 3 projesindeki dosya **aynen kopyalanır**, formatlar elle yazılmaz.
- **Dosya yapısı:**
  ```
  node1_cold/
  ├── node1_cold.ino     // setup/loop
  ├── config.h           // pinler, eşikler, bayraklar
  ├── can_protocol.h     // Node 3'ten kopya
  ├── env.h / env.cpp    // BME280, alarm + histerezis
  ├── sdlog.h / sdlog.cpp// SD kart, dosya numaralama, flush
  ├── can_bus.h / .cpp   // TWAI, gönderim, PONG, bus-off
  └── led.h / led.cpp    // LED desenleri
  ```
- **`config.h`:** `NODE_ID = 1`, `PIN_SDA = 21`, `PIN_SCL = 22`, `PIN_SD_CS = 5`, `PIN_LED = 25`, `PIN_CAN_TX = 17`, `PIN_CAN_RX = 16`, `I2C_HZ = 100000`, `TEMP_MIN_C = 2.0`, `TEMP_MAX_C = 8.0`, `TEMP_HYST_C = 0.5`, `ALARM_REPEAT_MS = 10000`, `TELEMETRY_MS = 1000`, `HEARTBEAT_MS = 500`, `SD_FLUSH_EVERY = 10`, `CAN_ENABLED`, `CAN_NO_ACK_TEST`, `DEMO_TEMP_RANGE`.

---

## 9. Test listesi (tek başına)

`CAN_ENABLED 0` ile:
1. [ ] Seri portta BME280 `chip_id=0x60` ve SD kart OK görünüyor.
2. [ ] Her saniye sıcaklık/nem satırı. Sensörü elle tutunca değer yükseliyor.
3. [ ] `DEMO_TEMP_RANGE 1` ile elle ısıtınca `TEMP_HIGH active=1` ve LED sabit yanıyor. Bırakınca soğuyup `active=0`, sınırda titreme yok.
4. [ ] SD kartı bilgisayarda açınca `LOG_000x.CSV` dosyası ve satırlar var.
5. [ ] SD kart çıkarılıp açılınca düğüm çalışmaya devam ediyor, LED SD hatası deseni gösteriyor.
6. [ ] BME280 kablosu çekilince `SENSOR_FAULT`, takınca düzeliyor.

---

## 10. Node 1'i kurmak ve hatta eklemek

Şu anki sistemde CAN hattı sadece **Node 2 ↔ Node 3**. Node 1 eklenince hattın uç noktası değişeceği için sıra önemli.

### Gerekenler (alışveriş listesi)
- ESP32 DevKit V1, BME280, MicroSD modülü + kart, MCP2551 (DIP-8)
- 1 kΩ, 2 kΩ, **100 Ω**, 220 Ω direnç, 100 nF kondansatör, kırmızı LED
- Breadboard, jumper'lar, Node 1'den Node 2'ye CANH/CANL/GND için ~30–50 cm 3 tel (sarı, yeşil, siyah)

### Adımlar
1. **Tek başına kurun ve test edin** (bölüm 9). Bu aşamada mevcut hatta hiç dokunulmaz.
2. **CAN devresini ekleyin** (MCP2551, bölücü, 100 nF, 100 Ω). Henüz hatta bağlamayın.
3. **Tüm düğümlerin gücünü kesin.**
4. **Node 2'deki 100 Ω direnci sökün.** Node 2 artık hattın ortasında kalacak.
5. **Node 1'i Node 2'ye bağlayın:** sarı tel Node 1 CANH → Node 2 CANH satırı, yeşil tel CANL → CANL, siyah tel GND → GND.
6. **Ölçün:** herhangi bir düğümde CANH–CANL ≈ **50 Ω**. 33 Ω görüyorsanız Node 2'deki direnç hâlâ takılı.
7. **Sırayla açın:** Node 3 → Node 2 → Node 1 (`CAN_ENABLED 1`).
8. **Kontrol edin:** Node 3 seri portunda `0x301` (500 ms) ve `0x100` (1 s) görünüyor, Node 2'nin `0x302`'si kesintisiz devam ediyor. Dashboard'da Node 1 kartı ONLINE.

Ayrıntılı risk tablosu: [`can_bus/README.md`](../can_bus/README.md) bölüm 8 ve şema `can_bus_final_semasi.png`.

---

## 11. Claude Code için hazır prompt

> Bu klasördeki `README.md`, MedChain projesinin Node 1 (soğuk dolap) düğümü için teknik şartnamedir. Şartnameye **birebir** uyan, ESP32 Arduino core 3.x ile derlenen, non-blocking, modüler (bölüm 8'deki dosya yapısıyla) tam firmware'i yaz. CAN formatları `can_bus/README.md` bölüm 6'daki gibi olsun ve `can_protocol.h`'tan gelsin (Node 3 projesindeki dosyayı kullan, yoksa o README'ye göre aynı dosyayı oluştur). PONG cevabını unutma. Bitirince bölüm 9'daki her test adımının kodun hangi kısmıyla sağlandığını listele.
