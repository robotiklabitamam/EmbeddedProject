# MedChain · Node 4 – Taşıma Kutusu Düğümü (Darbe ve Sıcaklık Tespiti)

Bu README, Node 4 firmware'inin **darbe/düşme tespiti** ve **sıcaklık izleme** kısmının teknik şartnamesidir. Claude Code'a (veya ekipten birine) verilerek kodun eksiksiz yazılması hedeflenir. Bağlantı şeması: `node4_devre_semasi.png`.

> **Kapsam:** ESP-NOW haberleşmesi bu README'nin **dışındadır** ve ayrı yazılacaktır. Bu modül olayları ve telemetriyi **tek bir arayüz fonksiyonu** (`transport_send`, bölüm 9) üzerinden dışarı verir. ESP-NOW modülü sonradan sadece bu fonksiyonu doldurur.

> **Claude Code'a not:** Pin haritası, eşikler, olay tipleri ve veri yapıları **bağlayıcıdır**. Değiştirmen gereken bir şey olursa önce sor. Kod **ESP32 Arduino core 3.x** ile derlenmeli, tamamen **non-blocking** olmalı (`delay()` yok, sadece `setup()` içinde kalibrasyon beklemesi serbest).

---

## 1. Görev

Node 4, ilaçların bölümler arası taşındığı kutunun içindedir ve powerbank ile çalışır.

- **MPU6050** ile kutunun maruz kaldığı **darbeleri**, **düşmeleri** ve kutunun **ters dönmesini** algılar.
- Düşme anında **serbest düşüş süresinden düşme yüksekliğini tahmin eder**.
- **BME280** ile kutu içi **sıcaklık ve nemi** ölçer, 2–8 °C dışına çıkılırsa alarm üretir.
- Her olayı ve periyodik telemetriyi `transport_send()` ile dışarı verir (ileride ESP-NOW ile Node 3'e gidecek).
- Darbe anında ESP32'nin **dahili LED'i** (GPIO2) ile yerel geri bildirim verir.

---

## 2. Donanım

| Parça | Adet | Not |
|---|---|---|
| ESP32 DevKit V1 (ESP32-WROOM-32) | 1 | |
| MPU6050 modülü (GY-521) | 1 | Kart üzerinde 3.3 V LDO ve I2C pull-up var |
| BME280 modülü (I2C) | 1 | **BMP280 değil** (bölüm 3.2) |
| Mini powerbank (5 V USB, ≤ 5000 mAh) | 1 | Düşük akımda kendini kapatmayan model |
| USB kablo | 1 | |
| Çift taraflı köpük bant / vida | – | MPU6050'yi kutuya **sıkıca** sabitlemek için |
| Sünger / köpük | – | Düşürme testinde kutunun içini korumak için |

---

## 3. Datasheet'ten kritik bilgiler

### 3.1 MPU6050 (InvenSense / TDK)

| Özellik | Değer | Bizim için anlamı |
|---|---|---|
| I2C adresi | `0x68` (AD0 = GND), `0x69` (AD0 = 3.3 V) | AD0 → GND, adres **0x68** |
| WHO_AM_I (reg `0x75`) | `0x68` | Açılışta kontrol edilir. Klon çiplerde `0x70`, `0x72`, `0x98` dönebilir; bu durumda uyarı yazılır ama çalışmaya devam edilir. `0x00`/`0xFF` = bağlantı hatası. |
| İvme ölçüm aralığı | ±2 / ±4 / ±8 / **±16 g** | Düşme darbeleri kolayca 5–15 g'ye çıkar. **±16 g kullanılır**, ±2 g'de darbe tavana vurur (doyum). |
| Hassasiyet (±16 g) | 2048 LSB/g | Ham değer / 2048 = g |
| Jiroskop aralığı | ±250 … ±2000 °/s | ±500 °/s yeterli (sadece durgunluk tespitinde kullanılır) |
| İvme örnekleme | En fazla 1 kHz | **500 Hz** okunur (bölüm 5.1) |
| DLPF (dijital alçak geçiren filtre) | 5 … 260 Hz bant | **260 Hz** seçilir. Düşük bant, kısa darbe tepelerini yumuşatıp küçük gösterir. |
| I2C hızı | En fazla 400 kHz | `Wire.setClock(400000)` |
| INT pini | Hareket kesmesi çıkışı | Faz 2'de deep sleep'ten uyandırmak için (opsiyonel, GPIO27) |
| Serbest düşüş kesmesi | Güncel register haritasında **yok** | Serbest düşüş **yazılımda** tespit edilir |

### 3.2 BME280 (Bosch)

| Özellik | Değer | Bizim için anlamı |
|---|---|---|
| I2C adresi | `0x76` (SDO = GND) veya `0x77` (SDO = VDDIO) | Önce 0x76, bulamazsa 0x77 denenir |
| Chip ID (reg `0xD0`) | **`0x60`** | **`0x58` dönerse sensör BMP280'dir**, nem ölçmez. Seri porta açık bir uyarı yazılır, sıcaklıkla devam edilir. |
| Sıcaklık doğruluğu | ±1 °C (0–65 °C) | 2–8 °C eşiği için yeterli |
| Besleme | 1.71–3.6 V | ESP32 3V3'ten beslenir |

---

## 4. Pin haritası

| ESP32 pini | Bağlandığı yer | Not |
|---|---|---|
| 3V3 | MPU6050 VCC, BME280 VIN | |
| GND | MPU6050 GND, MPU6050 AD0, BME280 GND (6 pinli modülde SDO da) | |
| GPIO21 | MPU6050 SDA, BME280 SDA | I2C SDA (ortak hat) |
| GPIO22 | MPU6050 SCL, BME280 SCL | I2C SCL (ortak hat) |
| GPIO27 | MPU6050 INT | **Opsiyonel**, sadece Faz 2 |
| GPIO2 | Dahili mavi LED | Ek kablo yok |
| USB | Powerbank | |

- İki sensör aynı I2C hattını paylaşır, adresleri farklıdır (0x68 ve 0x76). Ek pull-up gerekmez.
- MPU6050'nin XDA, XCL pinleri **boş** kalır.
- 6 pinli BME280 modülünde CSB → 3.3 V (I2C modu), SDO → GND.

---

## 5. Darbe / düşme tespiti

### 5.1 Ölçüm

- İvme **500 Hz** ile okunur (her 2 ms'de bir, `micros()` ile zamanlanır). Darbe tepeleri 2–10 ms sürdüğü için daha düşük hızda tepe kaçar.
- Her örnekte **toplam ivme büyüklüğü** hesaplanır:

  ```
  |a| = √(ax² + ay² + az²)     (birim: g)
  ```

  Büyüklük kullanıldığı için sensörün kutuya hangi yönde takıldığı önemli değildir.
- Kutu dururken `|a| ≈ 1 g` (yerçekimi), serbest düşüşte `|a| ≈ 0 g`, çarpma anında `|a|` birkaç g'den 15 g'ye kadar çıkar.

### 5.2 Algoritma

```
          serbest düşüş             çarpma
  1 g ───┐                     ┌─┐
         │                     │ │  ← tepe (peak) |a|
  0 g    └─────────────────────┘ └──── 1 g (durgun)
         |←── FREEFALL süresi ──→|
```

1. **Serbest düşüş başlangıcı:** `|a| < FREEFALL_G` (0.35 g) olduğunda sayaç başlar.
2. **Serbest düşüş geçerli:** `|a|` en az `FREEFALL_MIN_MS` (80 ms) boyunca eşiğin altında kalırsa düşme adayı oluşur. Süre `t_ff` kaydedilir. 80 ms ≈ 3 cm'lik düşüş, daha kısası titreşimdir.
3. **Darbe:** `|a| > IMPACT_G` (2.5 g) olduğunda darbe başlar. Sonraki `PEAK_WINDOW_MS` (30 ms) içindeki **en yüksek** `|a|` = `peak_g`.
4. **Sınıflandırma:**
   - Darbe, geçerli bir serbest düşüşün bitiminden sonraki `DROP_LINK_MS` (300 ms) içinde geldiyse → **DROP (düşme)**.
   - Öncesinde serbest düşüş yoksa → **SHOCK (darbe / çarpma)**.
5. **Düşme yüksekliği tahmini** (sadece DROP için):

   ```
   h = ½ · g · t_ff²       (g = 9.81 m/s², t_ff saniye cinsinden)
   ```

   | Serbest düşüş süresi | Tahmini yükseklik |
   |---|---|
   | 80 ms | 3 cm |
   | 143 ms | 10 cm |
   | 247 ms | 30 cm |
   | 319 ms | 50 cm |
   | 452 ms | 1 m |

6. **Şiddet:**

   | Şiddet | `peak_g` |
   |---|---|
   | 1 – Hafif | 2.5 – 5 g |
   | 2 – Orta | 5 – 10 g |
   | 3 – Şiddetli | > 10 g |

   `peak_g` ±16 g tavanına (≥ 15.9 g) ulaşırsa `saturated` bayrağı set edilir, gerçek değer daha yüksek olabilir.
7. **Kilit (lockout):** Bir olay üretildikten sonra `LOCKOUT_MS` (1000 ms) boyunca yeni olay üretilmez. Çarpma sonrası sekmeler ve titreşimler tek olay sayılır.
8. **Ters dönme (FLIP):** Olaydan sonra kutu durgunlaşınca (bölüm 5.3) yönü kontrol edilir. Kalibrasyondaki "yukarı" vektörü ile şimdiki ivme vektörünün iç çarpımı `< -0.5 g` ise kutu **ters dönmüştür** → **FLIP** olayı. Kutu tekrar düzeltilince `FLIP` olayı `active = 0` ile gönderilir.

### 5.3 Durgunluk tespiti
Kutu **durgun** sayılır: `0.9 g < |a| < 1.1 g` **ve** jiroskop büyüklüğü `< 20 °/s`, en az `STILL_MS` (500 ms) boyunca.

### 5.4 Kalibrasyon (açılışta)
1. `setup()`'ta seri porta "Kutuyu düz zemine koyun, kıpırdatmayın" yazılır.
2. 2 s boyunca (≈ 1000 örnek) ivme ortalaması alınır.
3. Ortalama `|a|` 0.9–1.1 g aralığındaysa ortalama vektör normalize edilip **yukarı vektörü** olarak saklanır.
4. Aralıkta değilse (kutu hareket ediyor) kalibrasyon tekrarlanır. 3 denemeden sonra varsayılan yukarı = +Z kabul edilir, uyarı yazılır.
5. Kalibrasyon sırasında dahili LED hızlı yanıp söner. Bitince 1 s sabit yanar.

### 5.5 Eşiklerin ayarlanması
Darbe büyüklüğü zemine (sünger, masa, beton) ve kutunun içine göre çok değişir. Varsayılan eşikler başlangıç değeridir. **Ayar adımları:**
1. `config.h`'ta `PLOTTER_MODE 1` yapın, Arduino IDE'de **Serial Plotter**'ı açın.
2. Kutuyu masada hafifçe tıklatın, sallayın, taşır gibi yürüyün. Bu "normal" hareketlerdeki en yüksek `|a|` değerine bakın.
3. `IMPACT_G`'yi normal hareketlerin tepe değerinin biraz üstüne ayarlayın.
4. Bu grafik ekran görüntüsü sunumda çok iyi durur.

---

## 6. Sıcaklık izleme

- BME280 **1 Hz** okunur (forced mode veya normal mode, oversampling ×1, filtre kapalı).
- Alarm aralığı: `TEMP_MIN_C = 2.0`, `TEMP_MAX_C = 8.0`.
- **Histerezis** `TEMP_HYST_C = 0.5`: Alarm 8.0 °C'yi geçince başlar, 7.5 °C'nin altına inince biter (alt sınırda simetrik). Sınırda sürekli açılıp kapanmayı önler.
- Demo için ayrı bir aralık: `DEMO_TEMP_RANGE 1` ise `TEMP_MAX_C = 26.0` (oda sıcaklığında elle ısıtınca alarm verir).
- Alarm başlangıcı ve bitişi birer olay olarak gönderilir (`TEMP_HIGH` / `TEMP_LOW`, `active = 1/0`).

---

## 7. Yerel geri bildirim (dahili LED, GPIO2)

| Durum | LED |
|---|---|
| Kalibrasyon | Hızlı yanıp söner (10 Hz) |
| Normal çalışma | 2 s'de bir kısa yanıp söner (canlılık göstergesi) |
| SHOCK | 1 kez uzun (300 ms) |
| DROP | 2 kez |
| FLIP | 3 kez |
| Sıcaklık alarmı aktif | 1 Hz yanıp söner |
| Sensör hatası | Sürekli yanar |

---

## 8. Seri port çıktısı

- 115200 baud. Her olay tek satır: `[ZAMAN_ms] [MODUL] mesaj`
  ```
  [15320] [IMU] DROP  t_ff=251ms  h≈31cm  peak=8.7g  sev=2
  [21877] [IMU] SHOCK peak=3.4g  sev=1
  [22910] [IMU] FLIP  active=1
  [40102] [ENV] TEMP_HIGH active=1  T=8.6C  RH=54%
  ```
- `PLOTTER_MODE 1`: Olay satırları yerine **Serial Plotter** formatında 100 Hz çıktı. Her 10 ms'deki maksimum `|a|` ve eşikler yazdırılır:
  ```
  mag:1.02,impact:2.50,freefall:0.35
  ```

---

## 9. Dışarıya veri arayüzü (ESP-NOW için hazır)

Bu modül ESP-NOW kodu **içermez**. Tüm çıkış `transport.h`'taki şu yapı ve fonksiyon üzerinden olur:

```cpp
// transport.h
#pragma once
#include <stdint.h>

enum : uint8_t {
  MSG_TELEMETRY = 0x01,
  MSG_EVENT     = 0x02,
};

enum : uint8_t {
  EVT_SHOCK     = 0x20,
  EVT_DROP      = 0x21,
  EVT_FLIP      = 0x22,
  EVT_TEMP_HIGH = 0x23,
  EVT_TEMP_LOW  = 0x24,
  EVT_SENSOR_FAULT = 0x2F,
};

#pragma pack(push, 1)
struct TelemetryMsg {        // 1 Hz
  uint8_t  msg_type;         // MSG_TELEMETRY
  uint8_t  node_id;          // 4
  uint16_t seq;
  uint32_t uptime_ms;
  int16_t  temp_cx100;       // °C × 100   (ör. 523 = 5.23 °C)
  uint16_t rh_x100;          // %RH × 100
  uint16_t accel_mag_mg;     // son 1 s'deki en yüksek |a|, mg
  uint8_t  flags;            // bit0 temp alarm, bit1 flipped, bit2 imu fault, bit3 env fault
};

struct EventMsg {
  uint8_t  msg_type;         // MSG_EVENT
  uint8_t  node_id;          // 4
  uint16_t seq;
  uint32_t uptime_ms;
  uint8_t  event;            // EVT_*
  uint8_t  active;           // 1 başladı / 0 bitti (SHOCK, DROP için her zaman 1)
  uint8_t  severity;         // 0..3
  uint8_t  saturated;        // 1 = ±16 g tavanına ulaşıldı
  uint16_t peak_mg;          // tepe ivme, mg
  uint16_t freefall_ms;      // DROP için serbest düşüş süresi
  uint16_t est_height_mm;    // DROP için tahmini yükseklik
  int16_t  temp_cx100;       // olay anındaki sıcaklık
};
#pragma pack(pop)

// ESP-NOW modülü bu fonksiyonu sonradan doldurur.
// Şimdilik: içinde sadece seri porta özet yazan bir varsayılan gövde olacak (__attribute__((weak))).
bool transport_send(const uint8_t* data, uint8_t len);
```

- Her iki yapı da **250 byte'lık ESP-NOW paket sınırının** çok altındadır.
- `seq` her mesajda bir artar. Alıcı kayıp paketi buradan tespit eder.
- Olaylar **hemen**, telemetri **1 Hz** gönderilir. `transport_send` `false` dönerse olay en fazla 2 kez daha denenir (ESP-NOW modülü kendi ACK kontrolünü yapar, bu sadece bir kancadır).

---

## 10. Yazılım gereksinimleri

- **Platform:** Arduino IDE 2.x + "esp32 by Espressif Systems" **3.x** core (PlatformIO ise `pioarduino`).
- **Kütüphaneler:** `Adafruit MPU6050`, `Adafruit BME280 Library`, `Adafruit Unified Sensor`. Alternatif olarak register seviyesinde doğrudan okuma da kabul edilir (I2C öğrenmek için daha öğretici, tercih ekip kararı).
- **Açılışta:** I2C taraması yapılıp bulunan adresler seri porta yazılır. MPU6050 WHO_AM_I ve BME280 chip ID kontrol edilir (bölüm 3).
- **Hata toleransı:** Bir sensör okunamazsa diğeri çalışmaya devam eder. 5 s'de bir yeniden başlatma denenir, `EVT_SENSOR_FAULT` gönderilir.
- **Dosya yapısı:**
  ```
  node4_transport/
  ├── node4_transport.ino   // setup/loop, modülleri bağlar
  ├── config.h              // pinler, eşikler, bayraklar
  ├── imu.h / imu.cpp       // MPU6050 başlatma, 500 Hz okuma, kalibrasyon
  ├── impact.h / impact.cpp // serbest düşüş / darbe / ters dönme durum makinesi
  ├── env.h / env.cpp       // BME280, sıcaklık alarmı + histerezis
  ├── led.h / led.cpp       // dahili LED desenleri (non-blocking)
  ├── transport.h           // bölüm 9'daki yapılar ve arayüz
  └── transport_stub.cpp    // weak transport_send: seri porta yazar
  ```
- **`config.h` içinde olacaklar:** `NODE_ID = 4`, `PIN_SDA = 21`, `PIN_SCL = 22`, `PIN_IMU_INT = 27`, `PIN_LED = 2`, `IMU_RATE_HZ = 500`, `FREEFALL_G = 0.35`, `FREEFALL_MIN_MS = 80`, `IMPACT_G = 2.5`, `SEV2_G = 5.0`, `SEV3_G = 10.0`, `PEAK_WINDOW_MS = 30`, `DROP_LINK_MS = 300`, `LOCKOUT_MS = 1000`, `STILL_MS = 500`, `TEMP_MIN_C = 2.0`, `TEMP_MAX_C = 8.0`, `TEMP_HYST_C = 0.5`, `DEMO_TEMP_RANGE`, `PLOTTER_MODE`, `TELEMETRY_MS = 1000`.

---

## 11. Test listesi

Kutunun içine sünger koyun, düşürme testlerini **sünger/minder üzerine** yapın.

1. [ ] Açılışta I2C taramasında `0x68` ve `0x76` görünüyor. WHO_AM_I ve chip ID doğru.
2. [ ] Kalibrasyon kutu dururken 2 s'de bitiyor. Kutu sallanırken tekrar ediliyor.
3. [ ] `PLOTTER_MODE 1`: durgunken `|a| ≈ 1 g` düz çizgi.
4. [ ] Masada hafif tıklatma, yürürken taşıma → **olay üretmiyor**.
5. [ ] Masaya sertçe vurma → **SHOCK**, doğru şiddet.
6. [ ] 10 / 30 / 50 cm'den süngere düşürme → **DROP**, tahmini yükseklik gerçeğe yakın (aşağıdaki tabloyu doldurun).
7. [ ] Düşme sonrası sekmeler tek olay sayılıyor (lockout).
8. [ ] Kutuyu ters çevirip bırakma → **FLIP active=1**. Düzeltince **active=0**.
9. [ ] `DEMO_TEMP_RANGE 1` ile sensörü elle ısıtma → **TEMP_HIGH** başlıyor, soğuyunca bitiyor, sınırda titremiyor.
10. [ ] MPU6050 kablosunu çekme → BME280 çalışmaya devam ediyor, `SENSOR_FAULT`. Takınca toparlanıyor.
11. [ ] Powerbank ile 15 dk kesintisiz çalışıyor.

### Ölçüm tablosu (sunum için)

| Gerçek yükseklik | Deneme | t_ff (ms) | Tahmini h (cm) | Hata (cm) | peak (g) |
|---|---|---|---|---|---|
| 10 cm | 1 | | | | |
| 10 cm | 2 | | | | |
| 10 cm | 3 | | | | |
| 30 cm | 1 | | | | |
| 30 cm | 2 | | | | |
| 30 cm | 3 | | | | |
| 50 cm | 1 | | | | |
| 50 cm | 2 | | | | |
| 50 cm | 3 | | | | |

Kutu düşerken dönerse veya elden bırakılırken itilirse süre kısa ölçülebilir. Kutuyu elden düz bırakın.

---

## 12. (Opsiyonel, Faz 2) Deep sleep ile pil tasarrufu
MPU6050'nin **hareket algılama kesmesi** (MOT_THR, MOT_DUR register'ları) INT pinine (GPIO27) yönlendirilir. ESP32 hareketsizlikte deep sleep'e girer, kutu hareket edince `ext0` ile uyanır. **Not:** Deep sleep'te akım çok düştüğü için powerbank kendini kapatabilir. Bu özellik sadece pil ile çalışılacaksa anlamlıdır, `DEEP_SLEEP_ENABLED 0` bayrağıyla kapalı tutulur.

---

## 13. Claude Code için hazır prompt

> Bu klasördeki `README.md` dosyası MedChain projesinin Node 4 (taşıma kutusu) düğümü için teknik şartnamedir. Bu şartnameye **birebir** uyan, ESP32 Arduino core 3.x ile derlenen, non-blocking, modüler (bölüm 10'daki dosya yapısıyla) tam firmware'i yaz. ESP-NOW yazma: tüm çıkışı bölüm 9'daki `transport.h` arayüzüyle ver ve `transport_stub.cpp` içinde seri porta yazan weak bir `transport_send` bırak. Darbe tespitini bölüm 5'teki durum makinesine göre yaz, eşikleri `config.h`'tan al. `PLOTTER_MODE` desteğini unutma. Kodu yazdıktan sonra her dosyanın ne yaptığını kısaca özetle ve bölüm 11'deki test listesinin her maddesinin kodun hangi kısmıyla sağlandığını göster. Faz 2 (deep sleep) özelliğini sadece kapalı bir bayrak olarak ekle.
