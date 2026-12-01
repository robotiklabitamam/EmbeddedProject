# MedChain · Node 2 – Erişim Kontrol Düğümü

![Node 2 devre şeması](node2_devre_semasi.png)

## Kısaca

- Node 2, ilaç dolabının **kapısındaki** erişim kontrol noktasıdır.
- **RFID kart** okutan yetkili kişi 10 saniye içinde kapıyı açabilir. Kart okutulmadan kapı açılırsa **alarm** verir.
- Durumu **2 yeşil + 2 kırmızı LED** ve farklı tonlar çalan bir **buzzer** ile gösterir.
- Tüm olayları **CAN** üzerinden gateway'e (Node 3) bildirir.
- Şu anki test düzeninde CAN hattının **ucu** olduğu için üzerinde **100 Ω** direnç takılıdır. Node 1 eklenince hattın ortasında kalır ve direnç sökülür.

Bu README, Node 2 firmware'inin **tam teknik şartnamesidir**. Claude Code'a (veya ekipten birine) bu dosya verilerek kodun eksiksiz yazılması hedeflenir. CAN hattı ve mesaj formatlarının tamamı [`can_bus/README.md`](../can_bus/README.md)'dedir.

> **Claude Code'a not:** Bu dosyadaki pin haritası, zamanlamalar, LED/buzzer davranışları ve CAN mesaj formatları **bağlayıcıdır**. Değiştirmen gereken bir şey olursa önce sor. Kod **ESP32 Arduino core 3.x** ile derlenmeli, tamamen **non-blocking** (`delay()` yok, sadece `setup()` içinde kısa bekleme serbest) olmalı.

---

## 1. Görev

Node 2, ilaç dolabının kapısındaki erişim kontrol noktasıdır.

- RC522 ile **RFID kart** okur, kartın **yetkili** olup olmadığına karar verir.
- Reed switch ile **kapının açık/kapalı** durumunu izler.
- Yetkili kart okutulduktan sonra **10 s** içinde açılan kapı → **yetkili erişim**.
- Kart okutulmadan açılan kapı → **yetkisiz erişim alarmı**.
- Tanımsız kart → **ret**.
- Durumu **2 yeşil + 2 kırmızı LED** ve **pasif buzzer** ile yerelde gösterir.
- Tüm olayları **CAN bus** üzerinden gateway'e (Node 3) bildirir, 500 ms'de bir **heartbeat** gönderir.

---

## 2. Donanım

| Parça | Adet | Not |
|---|---|---|
| ESP32 DevKit V1 (ESP32-WROOM-32) | 1 | USB'den beslenir |
| RC522 RFID modülü (NXP MFRC522) | 1 | **Sadece 3.3 V** |
| RFID kart / anahtarlık (13.56 MHz, MIFARE Classic 1K) | en az 3 | Kitten gelen beyaz kart + mavi anahtarlık + ek kart |
| MCP2551 CAN transceiver (DIP-8) | 1 | 5 V ile beslenir |
| Reed switch + mıknatıs (MC-38 kapı sensörü) | 1 | |
| LED 5 mm yeşil | 2 | |
| LED 5 mm kırmızı | 2 | |
| **Pasif** buzzer | 1 | Farklı tonlar için pasif olmalı (aşağıya bakın) |
| Direnç 220 Ω | 4 | LED'ler |
| Direnç 100 Ω | 1 | Buzzer |
| Direnç 1 kΩ + 2 kΩ (veya 2.2 kΩ) | 1'er | MCP2551 RXD gerilim bölücü |
| Kondansatör 100 nF | 1 | MCP2551 VDD–GND |
| Direnç 100 Ω (veya 120 Ω) | 1 | CAN sonlandırma, **sadece test düzeninde** (bölüm 4) |

**Pasif / aktif buzzer farkı:** Aktif buzzer'a gerilim verince tek bir sabit tonda öter. Pasif buzzer'a PWM ile frekans verilir, farklı notalar çalabilir. Pasif olanın üstünde genelde etiket olmaz ve altından yeşil devre kartı görünür. Aktif olanın altı siyah reçineyle kapalıdır. Emin değilseniz 3.3 V'a doğrudan bağlayın: ses çıkıyorsa aktiftir, çıt sesi çıkarıyorsa pasiftir. Elinizde sadece aktif buzzer varsa `config.h`'ta `BUZZER_ACTIVE 1` yapın. Kod, tonlar yerine farklı **bip desenleri** çalar.

---

## 3. RC522 (MFRC522) – datasheet'ten kritik bilgiler

Kaynak: NXP MFRC522 datasheet.

| Özellik | Değer | Bizim için anlamı |
|---|---|---|
| Besleme | 2.5–3.6 V (tipik 3.3 V) | **ESP32'nin 3V3 pinine** bağlanır. 5 V'a bağlanırsa yanar. |
| Akım | Verici açıkken tipik 60 mA, toplam 100 mA'in altında | ESP32 DevKit'in 3.3 V regülatörü yeterli |
| Arayüz | SPI, en fazla 10 Mbit/s, MSB first, veri SCK yükselen kenarında örneklenir (SPI mode 0) | Kütüphane varsayılanı (4 MHz, mode 0) uygun |
| RST pini | Gerçek adı **NRSTPD**. LOW = hard power-down, yükselen kenar = reset | GPIO27'ye bağlı. Kütüphane yönetir, çalışırken HIGH kalmalı. |
| IRQ | Kesme çıkışı | **Kullanılmıyor**, boş bırakılır (polling yeterli) |
| Desteklenen kartlar | ISO/IEC 14443 A, MIFARE Classic 1K/4K, Ultralight, NTAG | Kitteki kartlar MIFARE Classic 1K |
| Okuma mesafesi | En fazla ~50 mm (antene bağlı) | Kartı okuyucuya 1–3 cm yaklaştırın |
| VersionReg (0x37) | Orijinal çip: `0x91` (v1.0) veya `0x92` (v2.0) | Ucuz klon modüller `0x88`, `0x12`, `0xB2` dönebilir. Bunlar da genelde çalışır. `0x00` veya `0xFF` ise bağlantı hatalıdır. |

---

## 4. Pin haritası

| ESP32 pini | Bağlandığı yer | Yön | Not |
|---|---|---|---|
| 3V3 | RC522 3.3V | Güç | |
| GND | RC522 GND, MCP2551 VSS, LED/buzzer/reed GND, CAN GND | Güç | Tüm GND'ler ortak |
| VIN (5 V) | MCP2551 VDD | Güç | USB'den beslenince 5 V verir |
| GPIO5 | RC522 SDA (SS) | Çıkış | SPI chip select |
| GPIO18 | RC522 SCK | Çıkış | VSPI |
| GPIO23 | RC522 MOSI | Çıkış | VSPI |
| GPIO19 | RC522 MISO | Giriş | VSPI |
| GPIO27 | RC522 RST | Çıkış | |
| GPIO17 | MCP2551 TXD (pin 1) | Çıkış | TWAI TX |
| GPIO16 | MCP2551 RXD (pin 4), **1 kΩ + 2 kΩ bölücüden** | Giriş | TWAI RX |
| GPIO25 | 220 Ω → **G1** yeşil LED → GND | Çıkış | Sistem hazır |
| GPIO26 | 220 Ω → **G2** yeşil LED → GND | Çıkış | Erişim onay |
| GPIO14 | 220 Ω → **R1** kırmızı LED → GND | Çıkış | Kapı açık |
| GPIO33 | 220 Ω → **R2** kırmızı LED → GND | Çıkış | Alarm / ret |
| GPIO4 | 100 Ω → pasif buzzer (+) ; (−) → GND | Çıkış (PWM) | LEDC |
| GPIO32 | Reed switch → GND | Giriş | `INPUT_PULLUP`. Mıknatıs yakın = kapı kapalı = LOW |

**MCP2551 diğer pinler:** pin 2 VSS → GND, pin 3 VDD → 5 V (+100 nF → GND), pin 5 Vref → boş, pin 6 CANL / pin 7 CANH → CAN hattı, pin 8 Rs → GND.
**Sonlandırma direnci (CANH–CANL arasına):**

| Düzen | Node 2'de direnç |
|---|---|
| **Şimdi:** sadece Node 2 ↔ Node 3 | ✅ **100 Ω takılı** (Node 2 hattın ucu) |
| **Final:** Node 1 – Node 2 – Node 3 | ❌ **Sökülür** (Node 2 hattın ortası, direnç Node 1'e taşınır) |

Ayrıntı ve ölçüm değerleri: [`can_bus/README.md`](../can_bus/README.md) bölüm 3.

---

## 5. Davranış (durum makinesi)

### 5.1 Durumlar

| Durum | Açıklama |
|---|---|
| `IDLE` | Kapı kapalı, normal bekleme |
| `GRANTED` | Yetkili kart okundu, kapının açılması bekleniyor (en fazla `GRANT_WINDOW_MS` = 10 s) |
| `DOOR_OPEN_AUTH` | Kapı yetkili olarak açık |
| `ALARM` | Kart okutulmadan kapı açıldı (zorla / yetkisiz erişim) |

### 5.2 Geçişler

| Mevcut durum | Olay | Yeni durum | Yapılacaklar |
|---|---|---|---|
| IDLE | Yetkili kart | GRANTED | Kabul sesi, G2 yanar, CAN `0x200` olay `CARD_OK` |
| IDLE / GRANTED / DOOR_OPEN_AUTH | Yetkisiz kart | (değişmez) | Ret sesi, R2 3 kez yanıp söner, CAN `0x200` olay `CARD_DENIED` + `0x010` alarm `UNKNOWN_CARD` (tek seferlik, active=1) |
| GRANTED | Kapı açıldı | DOOR_OPEN_AUTH | G2 söner, R1 yanar, CAN `0x200` olay `DOOR_OPEN_AUTH` |
| GRANTED | 10 s doldu, kapı açılmadı | IDLE | Kısa düşük bip, G2 söner, CAN `0x200` olay `GRANT_TIMEOUT` |
| GRANTED | Yetkili kart tekrar okundu | GRANTED | Pencere yeniden 10 s'ye kurulur |
| DOOR_OPEN_AUTH | Kapı kapandı | IDLE | R1 söner, CAN `0x200` olay `DOOR_CLOSED` |
| DOOR_OPEN_AUTH | Kapı `DOOR_LEFT_OPEN_MS` (30 s) boyunca açık kaldı | DOOR_OPEN_AUTH | Her 5 s'de uyarı bip, CAN `0x010` alarm `DOOR_LEFT_OPEN` active=1. Kapı kapanınca active=0 gönderilir. |
| IDLE | Kapı açıldı (kart yok) | ALARM | Siren başlar, R2 hızlı yanıp söner, R1 yanar, CAN `0x200` olay `DOOR_OPEN_FORCED` + `0x010` alarm `FORCED_OPEN` active=1 |
| ALARM | Kapı kapandı | ALARM | Siren durur, R1 söner, R2 yanıp sönmeye devam eder. Alarm, yetkili kart okutulana kadar sürer. |
| ALARM | Siren `SIREN_MAX_MS` (15 s) doldu, kapı hâlâ açık | ALARM | Siren durur (demo sırasında kulak sağlığı için), R2 yanıp sönmeye devam eder |
| ALARM | Yetkili kart | IDLE (kapı kapalıysa) veya DOOR_OPEN_AUTH (kapı açıksa) | Siren durur, kabul sesi, R2 söner, CAN `0x010` alarm `FORCED_OPEN` active=0, CAN `0x200` olay `ALARM_ACK` |

### 5.3 Kart okuma kuralları
- Aynı kart sürekli okuyucuda durursa her döngüde tekrar işlenmesin. Aynı UID için `CARD_COOLDOWN_MS` = 1500 ms bekleme süresi uygulanır.
- Her okumadan sonra `PICC_HaltA()` ve `PCD_StopCrypto1()` çağrılır.
- RC522 bazen kilitlenir. Her `RFID_HEALTH_CHECK_MS` = 5000 ms'de VersionReg okunur. `0x00` veya `0xFF` dönerse `PCD_Init()` ile yeniden başlatılır ve seri porta log yazılır.

### 5.4 Reed switch
- `INPUT_PULLUP`. **LOW = kapı kapalı**, HIGH = kapı açık.
- 50 ms **debounce** uygulanır.

---

## 6. LED anlamları

| LED | Pin | Renk | Ne zaman |
|---|---|---|---|
| **G1** | 25 | Yeşil | **Sistem hazır.** Sabit yanar. CAN gönderimi art arda başarısız olursa (bus-off / error-passive) **yavaş yanıp söner** (1 Hz). |
| **G2** | 26 | Yeşil | **Erişim onay.** GRANTED durumunda sabit yanar. Pencerenin son 3 s'sinde hızlı yanıp söner. |
| **R1** | 14 | Kırmızı | **Kapı açık.** Kapı açık olduğu sürece sabit yanar. |
| **R2** | 33 | Kırmızı | **Alarm / ret.** Yetkisiz kartta 3 kez kısa yanıp söner (150 ms açık / 150 ms kapalı). ALARM durumunda hızlı yanıp söner (4 Hz). |

**Açılış testi:** `setup()` sonunda dört LED sırayla 150'şer ms yanar ve kısa bir "hazır" melodisi çalar. Sonra G1 sabit kalır.

---

## 7. Buzzer sesleri

Pasif buzzer LEDC ile sürülür (core 3.x: `ledcAttach(pin, freq, resolution)`, `ledcWriteTone(pin, freq)`, susturmak için `ledcWriteTone(pin, 0)`). Sesler **non-blocking bir sıralayıcı** ile çalınmalı: her ses bir `{frekans_Hz, süre_ms}` dizisi olarak tanımlanır, `loop()` içinde `millis()` ile ilerletilir. Ses çalarken RFID okuma ve kapı izleme durmamalı.

| Ses | Ne zaman | Desen (frekans Hz / süre ms) | Aktif buzzer'da |
|---|---|---|---|
| `SND_BOOT` | Açılış | 1000/80, 0/40, 1500/80, 0/40, 2000/120 | 3 kısa bip |
| `SND_ACCEPT` ✅ | Yetkili kart | 1500/100, 0/30, 2200/150 (yükselen iki ton) | 1 kısa bip |
| `SND_DENY` ❌ | Yetkisiz kart | 400/250, 0/80, 300/450 (alçalan, uzun) | 2 uzun bip |
| `SND_TIMEOUT` | Onay penceresi doldu | 600/120 | 1 çok kısa bip |
| `SND_WARN` | Kapı açık unutuldu (her 5 s) | 1800/60, 0/60, 1800/60 | 2 çok kısa bip |
| `SND_SIREN` 🚨 | ALARM, kapı açıkken | 900/250, 1400/250 döngü (en fazla 15 s) | 200 ms açık / 200 ms kapalı döngü |

Öncelik: `SIREN` > `DENY` > `ACCEPT` > `WARN` > `TIMEOUT` > `BOOT`. Yüksek öncelikli ses, düşük öncelikli sesi keser.

---

## 8. Yetkili ve yetkisiz kartlar nasıl tanımlanır?

Her RFID kartın üreticiden gelen, değiştirilemeyen benzersiz bir **UID**'si (kimlik numarası) vardır. MIFARE Classic 1K için 4 byte'tır. Sistem kartı bu UID'ye bakarak tanır. **Kartın içine bir şey yazmaya gerek yoktur.**

- **Yetkili kart** = UID'si `config.h` içindeki `AUTHORIZED_CARDS` listesinde olan kart.
- **Yetkisiz kart** = listede olmayan herhangi bir kart. Ayrıca bir tanımlama gerekmez.

### Adım adım

1. Firmware'i liste boşken yükleyin. Kod, okunan her kartı seri porta **kopyala-yapıştır yapılabilir formatta** yazar:
   ```
   [RFID] Kart okundu  UID: 7A 3F 91 C2  (4 byte)  -> YETKISIZ
   [RFID] config.h icin: { {0x7A, 0x3F, 0x91, 0xC2}, 4, "Isim" },
   ```
2. Seri monitörü **115200 baud** ile açın. Yetkili yapmak istediğiniz kartları (örneğin beyaz kart ve ek kart) okutun.
3. Seri monitördeki `config.h için:` satırını kopyalayıp `AUTHORIZED_CARDS` listesine ekleyin, `"Isim"` yerine kişinin adını yazın:
   ```cpp
   const AuthorizedCard AUTHORIZED_CARDS[] = {
     { {0x7A, 0x3F, 0x91, 0xC2}, 4, "Fatih" },
     { {0x04, 0xA1, 0x5B, 0x22}, 4, "Hemsire Ayse" },
   };
   ```
4. Tekrar yükleyin. Bu kartlar artık yetkili. Listeye eklemediğiniz kart (örneğin mavi anahtarlık) **yetkisiz kart** olarak demoda kullanılır.

**Demo önerisi:** Beyaz kartlar yetkili, mavi anahtarlık yetkisiz. Jüriye "anahtarlık hırsızın kartı" diye gösterilir.

**Kod gereksinimleri:**
- UID karşılaştırması `uid.size` ile birlikte yapılmalı (4, 7 veya 10 byte'lık UID'leri desteklemeli).
- Liste en fazla 16 kart.
- Kullanıcı indeksi (listedeki sıra, 0'dan başlar) CAN mesajında gönderilir. Gateway ismi kendi tablosundan bulur (CAN çerçevesi 8 byte, isim sığmaz).

### (Opsiyonel, Faz 2) Master kart ile sahada kart ekleme
`config.h`'ta `MASTER_UID` tanımlanır. Master kart okutulunca G1 ve G2 birlikte yanıp söner (kayıt modu, 10 s). Bu sırada okutulan kart **NVS'e** (`Preferences` kütüphanesi) kaydedilir ve yetkili olur. Master kartı iki kez üst üste okutmak NVS listesini temizler. Ana listeyle (`config.h`) NVS listesi birlikte kontrol edilir.

> **Güvenlik notu (sunum için):** Sadece UID'ye bakan sistemler kopyalanabilir, çünkü UID klonlanabilir (ör. "magic" kartlar). Gerçek sistemlerde kartın şifreli sektörü okunur ya da MIFARE DESFire gibi kriptografik kartlar kullanılır. Bunu sunumda "bilinen sınırlama ve geliştirme önerisi" olarak söylemek artı puan getirir.

---

## 9. CAN mesajları

- **TWAI**, 500 kbit/s, 11-bit standart ID, TX = GPIO17, RX = GPIO16.
- Tüm çok byte'lı sayılar **little-endian**.
- `seq`: her mesaj türü için ayrı, 0–255 arasında dönen sayaç (gateway kayıp mesajı tespit eder).
- Node 2'nin düğüm numarası: `NODE_ID = 2`.

### 9.1 `0x010` – ALARM (en yüksek öncelik)
| Byte | Alan | Değer |
|---|---|---|
| 0 | node_id | `2` |
| 1 | alarm_code | `0x10` UNKNOWN_CARD · `0x11` FORCED_OPEN · `0x12` DOOR_LEFT_OPEN |
| 2 | active | `1` = başladı, `0` = bitti |
| 3–6 | uid[0..3] | İlgili kartın UID'sinin ilk 4 byte'ı, yoksa `0` |
| 7 | seq | |

Node 1 aynı ID'yi `0x01` TEMP_HIGH / `0x02` TEMP_LOW kodlarıyla kullanır. Kod aralıkları çakışmaz.

### 9.2 `0x200` – Erişim olayı
| Byte | Alan | Değer |
|---|---|---|
| 0 | event | `1` CARD_OK · `2` CARD_DENIED · `3` DOOR_OPEN_AUTH · `4` DOOR_CLOSED · `5` GRANT_TIMEOUT · `6` DOOR_OPEN_FORCED · `7` ALARM_ACK |
| 1–4 | uid[0..3] | Kart UID'si (ilk 4 byte), kart yoksa `0` |
| 5 | user_idx | Yetkili listedeki sıra, bilinmiyorsa `0xFF` |
| 6 | door | `0` kapalı · `1` açık |
| 7 | seq | |

### 9.3 `0x302` – Heartbeat (500 ms'de bir)
| Byte | Alan | Değer |
|---|---|---|
| 0 | node_id | `2` |
| 1 | flags | bit0 = kapı açık · bit1 = alarm aktif · bit2 = GRANTED · bit3 = RFID hatası |
| 2–5 | uptime_s | `uint32`, açılıştan beri geçen saniye |
| 6 | tx_err | TWAI TX error counter (0–255'e kırpılmış) |
| 7 | seq | |

### 9.4 CAN hata yönetimi (önemli)
- `twai_transmit()` **timeout = 0** ile çağrılmalı, kod asla CAN için bloklanmamalı.
- Hatta başka düğüm yokken Node 2 tek başına test edilirse gönderilen mesajlar **ACK almaz** ve sürekli hata oluşur. Bu durumda:
  - `config.h`'ta `CAN_ENABLED 0` → CAN tamamen kapalı, sadece RFID/LED/buzzer test edilir.
  - `CAN_NO_ACK_TEST 1` → TWAI `TWAI_MODE_NO_ACK` ile başlatılır, tek başına gönderim test edilebilir.
- Her `loop()`'ta `twai_read_alerts()` ile **BUS_OFF** kontrol edilir. Bus-off olursa `twai_initiate_recovery()` çağrılır, toparlanınca `twai_start()` ile yeniden başlatılır. Bu sırada G1 1 Hz yanıp söner.
- Gelen mesajlar her `loop()`'ta okunur (RX kuyruğu dolmasın). Sadece `0x700` PING işlenir (bölüm 9.5), gerisi atılır.

### 9.5 `0x700` PING → `0x712` PONG (gecikme ölçümü)
Node 3, CAN gecikmesini ölçmek için `0x700` gönderir ([format](../can_bus/README.md#65-0x700-ping-ve-0x711--0x712-pong)).
- Gelen `0x700`'ün **byte 0'ı `2`** ise payload **hiç değiştirilmeden** `0x712` ID'siyle hemen geri gönderilir.
- Bu kontrol `loop()`'un **başında**, RFID ve diğer işlerden önce yapılır. Böylece ölçülen gecikmeye döngü süresi eklenmez.
- Byte 0 başka bir değerse mesaj yok sayılır.

---

## 10. Yazılım gereksinimleri

- **Platform:** Arduino IDE 2.x + "esp32 by Espressif Systems" **3.x** core. PlatformIO kullanılacaksa `pioarduino` platformu (resmi platform hâlâ core 2.x'tir, LEDC API'si farklıdır).
- **Kütüphaneler:** `MFRC522` (miguelbalboa / GithubCommunity). CAN için ek kütüphane **yok**, ESP-IDF'in `driver/twai.h`'ı doğrudan kullanılır.
- **`can_protocol.h`:** CAN ID'leri ve byte formatları Node 3 projesindeki ortak dosyadan **aynen kopyalanır**, elle yazılmaz ([can_bus §7](../can_bus/README.md#7-paylaşılan-kod-can_protocolh)).
- **Seri port:** 115200 baud. Her olay tek satır log: `[ZAMAN_ms] [MODUL] mesaj` (örnek: `[12345] [FSM] IDLE -> GRANTED (Fatih)`).
- **Dosya yapısı:**
  ```
  node2_access/
  ├── node2_access.ino   // setup/loop, modülleri bağlar
  ├── config.h           // pinler, süreler, yetkili kart listesi, derleme bayrakları
  ├── rfid.h / rfid.cpp  // RC522 başlatma, okuma, cooldown, sağlık kontrolü
  ├── door.h / door.cpp  // reed switch + debounce
  ├── leds.h / leds.cpp  // LED modları (sabit, yanıp sönme, n kez flash)
  ├── buzzer.h / buzzer.cpp // non-blocking ses sıralayıcı, öncelik
  ├── can_protocol.h     // Node 3'ten kopya: ID'ler, kodlar, pack/unpack
  ├── can_bus.h / can_bus.cpp // TWAI başlatma, gönderim, PONG, alert/bus-off yönetimi
  └── access_fsm.h / access_fsm.cpp // durum makinesi
  ```
- **`config.h` içinde olacaklar:** tüm pinler, `GRANT_WINDOW_MS = 10000`, `DOOR_LEFT_OPEN_MS = 30000`, `WARN_INTERVAL_MS = 5000`, `SIREN_MAX_MS = 15000`, `CARD_COOLDOWN_MS = 1500`, `DEBOUNCE_MS = 50`, `HEARTBEAT_MS = 500`, `RFID_HEALTH_CHECK_MS = 5000`, `NODE_ID = 2`, `CAN_ENABLED`, `CAN_NO_ACK_TEST`, `BUZZER_ACTIVE`, `AUTHORIZED_CARDS[]`.
- `loop()` en fazla birkaç ms sürmeli. Hiçbir modülde `delay()` olmamalı.

---

## 11. Test listesi

Kurulumdan sonra sırayla:

1. [ ] `CAN_ENABLED 0` ile yükle. Açılışta 4 LED sırayla yanıyor, açılış melodisi çalıyor, G1 sabit yanıyor.
2. [ ] Seri monitörde `RC522 version: 0x92` (veya 0x91 / klon değeri) yazıyor.
3. [ ] Bir kart okut, UID seri monitörde görünüyor, ret sesi + R2 3 kez flaş.
4. [ ] UID'yi `config.h`'a ekle, yeniden yükle. Kart okutulunca kabul sesi + G2 yanıyor.
5. [ ] Yetkili kart sonrası 10 s içinde kapıyı aç (mıknatısı uzaklaştır). R1 yanıyor, alarm yok.
6. [ ] Kapıyı 30 s açık bırak. Her 5 s'de uyarı bipi.
7. [ ] Kart okutmadan kapıyı aç. Siren + R2 hızlı yanıp sönüyor.
8. [ ] Kapıyı kapat. Siren duruyor, R2 yanıp sönmeye devam ediyor. Yetkili kart okut, alarm sıfırlanıyor.
9. [ ] Kartı okuyucuda bekletince tekrar tekrar işlenmiyor (cooldown).
10. [ ] `CAN_ENABLED 1` ile Node 3'e bağla. Node 3'ün seri monitöründe `0x302` heartbeat'leri ve `0x200` olayları görünüyor.
11. [ ] CAN kablosunu çek. Node 2 donmuyor, RFID çalışmaya devam ediyor, G1 yanıp sönüyor. Kablo takılınca toparlanıyor.
12. [ ] Node 3'te `PING_ENABLED 1`: Node 3 seri portunda Node 2 için RTT değerleri (birkaç ms) görünüyor.

---

## 12. Claude Code için hazır prompt

> Bu klasördeki `README.md` dosyası MedChain projesinin Node 2 (erişim kontrol) düğümü için teknik şartnamedir. Bu şartnameye **birebir** uyan, ESP32 Arduino core 3.x ile derlenen, non-blocking, modüler (bölüm 10'daki dosya yapısıyla) tam firmware'i yaz. `config.h`'ta yetkili kart listesini boş bırak, okunan kartların UID'sini bölüm 8'deki formatta seri porta yazdır. Kodu yazdıktan sonra her dosyanın ne yaptığını kısaca özetle ve bölüm 11'deki test listesinin her maddesinin kodun hangi kısmıyla sağlandığını göster. CAN formatlarını `can_protocol.h`'tan al (yoksa `can_bus/README.md` bölüm 6'ya göre oluştur) ve bölüm 9.5'teki PONG cevabını unutma. Önce Faz 1'i yaz, master kart (Faz 2) özelliğini sadece `#define MASTER_CARD_ENABLED 0` bayrağıyla, kapalı olarak ekle.
