# MedChain · CAN Bus: Kablolama ve Mesaj Sözleşmesi

Bu README, Node 1, Node 2 ve Node 3'ü birbirine bağlayan **kablolu CAN hattının** nasıl kurulacağını ve hat üzerinde **hangi mesajın hangi formatta** gideceğini anlatır. Tüm CAN düğümleri bu sözleşmeye uyar.

| Şema | Ne gösteriyor |
|---|---|
| ![test](can_node2_node3_test_semasi.png) `can_node2_node3_test_semasi.png` | **Şimdiki test düzeni:** sadece Node 2 ↔ Node 3 |
| ![final](can_bus_final_semasi.png) `can_bus_final_semasi.png` | **Final düzen:** Node 1 – Node 2 – Node 3 |

---

## Kısaca

- CAN hattı **iki telden** oluşur: **CANH (sarı)** ve **CANL (yeşil)**. Yanına bir de **ortak GND (siyah)** teli çekilir.
- Her düğümde ESP32'nin içindeki CAN denetleyicisi (**TWAI**) bir **MCP2551** transceiver ile hatta bağlanır.
- Hattın **iki ucuna** CANH ile CANL arasına **100 Ω** (veya 120 Ω) direnç takılır, ortadaki düğümlere takılmaz.
- Tüm düğümler **500 kbit/s** hızında konuşur ve her mesaj **8 byte**'tır.
- **Küçük ID = yüksek öncelik.** Alarm bu yüzden `0x010` ID'sini kullanır.

**Kim okumalı:** Herhangi bir CAN düğümünü kablolayan veya kodlayan herkes. Node 3'ün bu mesajları nasıl işlediği [`node3_gateway/README.md`](../node3_gateway/README.md)'dedir.

---

## 1. Hat topolojisi

```
 ŞİMDİ (test):                 Node 2 ═══════════════════ Node 3
                               100 Ω                       100 Ω

 FİNAL:          Node 1 ═══════ Node 2 ═══════════════════ Node 3
                 100 Ω          (direnç YOK)               100 Ω
```

- Düğümler bir **zincir** gibi arka arkaya dizilir (daisy chain). Yıldız şeklinde, tek noktadan dağıtılmaz.
- Hattan her düğümün MCP2551'ine giden dal **10 cm'den kısa** olmalı. Breadboard'da tellerin pin satırına doğrudan girmesi bunu sağlar.
- Toplam hat uzunluğu ≤ 1–2 m. Bükümlü çift kullanın (CANH ve CANL tellerini birbirine sarın).

---

## 2. Her düğümde aynı devre

Her CAN düğümünde ESP32 ile MCP2551 arasındaki bağlantı **birebir aynıdır**:

| ESP32 | MCP2551 (DIP-8) | Not |
|---|---|---|
| GPIO17 | 1 TXD | TWAI TX |
| GND | 2 VSS | |
| VIN (5 V) | 3 VDD | + **100 nF** VDD–GND arasına, entegreye yakın |
| GPIO16 | 4 RXD | **Gerilim bölücüden:** pin 4 → 1 kΩ → GPIO16, GPIO16 → 2 kΩ → GND |
| – | 5 Vref | Boş (NC) |
| CAN hattı | 6 CANL | Yeşil tel |
| CAN hattı | 7 CANH | Sarı tel |
| GND | 8 Rs | Yüksek hız modu |

**Bölücü neden var?** MCP2551 5 V ile çalışır ve RXD çıkışı 5 V'tur. ESP32'nin pinleri en fazla 3.3 V kaldırır. 1 kΩ + 2 kΩ bölücü 5 V'u 3.3 V'a indirir: `5 × 2 / (1 + 2) = 3.33 V`.

**100 nF zorunlu mu?** Kısa kablolu breadboard testinde genelde onsuz da çalışır. Ama Node 3'te Wi-Fi'nin ani akım çekişleri beslemeyi dalgalandırdığı için takılması önerilir.

---

## 3. Sonlandırma (termination)

Hattın uçlarındaki direnç, sinyalin uca çarpıp geri yansımasını önler. Değeri, bükümlü çift kablonun karakteristik empedansına (~120 Ω) yakın olmalıdır.

| Değer | Kullanılır mı? |
|---|---|
| 120 Ω | ✅ İdeal |
| 100 Ω | ✅ Standart aralıkta (toplam hat yükü 45–65 Ω, ISO 11898-2) |
| 2 × 220 Ω paralel (= 110 Ω) | ✅ |
| Tek 220 Ω | ⚠️ Kısa hatta genelde çalışır ama standart dışı, önerilmez |

**Nasıl takılır:** MCP2551 breadboard'a takılıyken pin 7 (CANH) ve pin 6 (CANL) aynı tarafta, alt alta iki satırdadır. Direncin bir bacağını pin 7'nin satırına, diğer bacağını pin 6'nın satırına takın. Teller de aynı satırlara girer. Direnç teli kesmez, iki hattı birbirine köprüler.

| Aşama | Node 1 | Node 2 | Node 3 | CANH–CANL ölçümü (güç kapalı) |
|---|---|---|---|---|
| Şimdi (Node 2 + Node 3) | – | ✅ 100 Ω | ✅ 100 Ω | ≈ 50 Ω |
| Final (Node 1 – 2 – 3) | ✅ 100 Ω | ❌ sökülür | ✅ 100 Ω | ≈ 50 Ω |

| Ölçtüğünüz değer | Anlamı |
|---|---|
| ≈ 50 Ω (100'lük) / ≈ 60 Ω (120'lik) | ✅ Doğru |
| ≈ 100–120 Ω | Bir direnç eksik |
| ≈ 33 Ω | Üç direnç takılı. Final düzende Node 2'deki sökülmemiş |
| Sonsuz / açık devre | Hiç direnç yok veya tel kopuk |

---

## 4. TWAI ayarları (tüm düğümler)

| Parametre | Değer |
|---|---|
| Bit hızı | **500 kbit/s** (`TWAI_TIMING_CONFIG_500KBITS()`) |
| Çerçeve | Standart **11-bit ID**, data frame, **DLC = 8** (kullanılmayan byte'lar 0) |
| Byte sırası | Çok byte'lı alanlar **little-endian** |
| Mod | `TWAI_MODE_NORMAL`. `TWAI_MODE_NO_ACK` sadece hatta tek düğüm kalırsa test için |
| Gönderim | `twai_transmit(&msg, 0)`: **timeout 0**, kod asla CAN yüzünden beklemez |
| Hata yönetimi | Her döngüde `twai_read_alerts(..., 0)`. `BUS_OFF` → `twai_initiate_recovery()`, `BUS_RECOVERED` → `twai_start()` |

**ACK hakkında:** CAN'de gönderilen her çerçeve, hattaki **başka bir düğümün** ACK bitiyle onaylanmak zorundadır. Bunu TWAI donanımı **otomatik** yapar, kod yazmanız gerekmez. Hatta tek düğüm varken gönderim bu yüzden sürekli hata verir. İkinci düğüm bağlanınca düzelir.

---

## 5. ID haritası

CAN'de aynı anda iki düğüm gönderirse **küçük ID'li mesaj kazanır** (arbitration). Kaybeden düğüm, hat boşalınca donanım tarafından otomatik tekrar gönderir.

| ID | Mesaj | Kaynak | Periyot | Not |
|---|---|---|---|---|
| `0x010` | **ALARM** | Node 1, Node 2 | Olay anında | En yüksek öncelik |
| `0x100` | Sıcaklık + nem | Node 1 | 1 s | |
| `0x200` | Erişim olayı | Node 2 | Olay anında | |
| `0x301` | Heartbeat | Node 1 | 500 ms | |
| `0x302` | Heartbeat | Node 2 | 500 ms | |
| `0x303` | Heartbeat | Node 3 | 500 ms | |
| `0x700` | PING (gecikme ölçümü) | Node 3 | 1 s, sırayla | |
| `0x711` | PONG | Node 1 | PING'e cevap | |
| `0x712` | PONG | Node 2 | PING'e cevap | |

Yeni bir mesaj eklenecekse bu tabloya eklenir ve ID'nin önceliğe göre seçilmesine dikkat edilir.

---

## 6. Byte formatları

**`seq`:** Her düğümün **her mesaj ID'si için ayrı**, 0–255 arası dönen sayacı. Alıcı bu sayaçtaki boşluklardan kayıp mesajı hesaplar.

### 6.1 `0x010` – ALARM

| Byte | Alan | Açıklama |
|---|---|---|
| 0 | `node_id` | 1 veya 2 |
| 1 | `alarm_code` | Aşağıdaki tablo |
| 2 | `active` | 1 = başladı, 0 = bitti |
| 3–6 | `detail` | Node 1: byte 3–4 = `temp_cx100` (int16), 5–6 = 0 · Node 2: kart UID'sinin ilk 4 byte'ı (yoksa 0) |
| 7 | `seq` | |

| Kod | Kaynak | Ad | Tip |
|---|---|---|---|
| `0x01` | Node 1 | `TEMP_HIGH`: dolap 8 °C üstünde | Süreli (başlar / biter) |
| `0x02` | Node 1 | `TEMP_LOW`: dolap 2 °C altında | Süreli |
| `0x0F` | Node 1 | `SENSOR_FAULT`: BME280 okunamıyor | Süreli |
| `0x10` | Node 2 | `UNKNOWN_CARD`: tanımsız kart | Anlık (active her zaman 1) |
| `0x11` | Node 2 | `FORCED_OPEN`: kart okutulmadan kapı açıldı | Süreli |
| `0x12` | Node 2 | `DOOR_LEFT_OPEN`: kapı 30 s'den uzun açık | Süreli |

### 6.2 `0x100` – Node 1 sıcaklık + nem

| Byte | Alan | Açıklama |
|---|---|---|
| 0–1 | `temp_cx100` | int16, °C × 100 (ör. 462 = 4.62 °C) |
| 2–3 | `rh_x100` | uint16, %RH × 100 |
| 4 | `flags` | bit0 sıcaklık alarmı · bit1 SD kart hatası · bit2 sensör hatası |
| 5–6 | – | 0 |
| 7 | `seq` | |

### 6.3 `0x200` – Node 2 erişim olayı

| Byte | Alan | Açıklama |
|---|---|---|
| 0 | `event` | 1 `CARD_OK` · 2 `CARD_DENIED` · 3 `DOOR_OPEN_AUTH` · 4 `DOOR_CLOSED` · 5 `GRANT_TIMEOUT` · 6 `DOOR_OPEN_FORCED` · 7 `ALARM_ACK` |
| 1–4 | `uid[0..3]` | Kart UID'si, yoksa 0 |
| 5 | `user_idx` | Yetkili listedeki sıra, bilinmiyorsa `0xFF` |
| 6 | `door` | 0 kapalı · 1 açık |
| 7 | `seq` | |

### 6.4 `0x301` / `0x302` / `0x303` – Heartbeat

| Byte | Alan | Açıklama |
|---|---|---|
| 0 | `node_id` | 1, 2 veya 3 |
| 1 | `flags` | Düğüme özel (aşağıda) |
| 2–5 | `uptime_s` | uint32, açılıştan beri saniye |
| 6 | `tx_err` | TWAI TX hata sayacı (255'e kırpılmış) |
| 7 | `seq` | |

| Düğüm | bit0 | bit1 | bit2 | bit3 |
|---|---|---|---|---|
| Node 1 | sıcaklık alarmı | SD hatası | sensör hatası | – |
| Node 2 | kapı açık | alarm aktif | GRANTED (onay penceresi açık) | RFID hatası |
| Node 3 | Wi-Fi bağlı | MQTT bağlı | ESP-NOW aktif | – |

### 6.5 `0x700` PING ve `0x711` / `0x712` PONG

Düğümlerin saatleri senkron olmadığı için tek yönlü gecikme doğrudan ölçülemez. Node 3 bir PING gönderir, hedef düğüm aynen geri yollar, Node 3 gidiş-dönüş süresini ölçüp ikiye böler.

| Byte | Alan | Açıklama |
|---|---|---|
| 0 | `target_node` | PING'in hedefi (1 veya 2) |
| 1–4 | `t_send_us` | Node 3'ün `micros()` değeri (uint32) |
| 5–6 | – | 0 |
| 7 | `ping_seq` | |

**Hedef düğümün görevi:** `0x700` gelince ve `byte 0 == kendi NODE_ID'si` ise payload'ı **hiç değiştirmeden** `0x710 + NODE_ID` ID'siyle geri gönderir. Bu iş `loop()`'un başında, ilk iş olarak yapılmalı ki ölçülen gecikmeye döngü süresi eklenmesin.

---

## 7. Paylaşılan kod: `can_protocol.h`

Tüm CAN düğümleri **aynı** `can_protocol.h` dosyasını kullanır (Node 3 projesinde yazılır, diğer projelere kopyalanır). İçinde:
- ID sabitleri (`CAN_ID_ALARM = 0x010` …), alarm/olay kodları (`enum`).
- Her mesaj için `struct` ve `pack(struct → uint8_t[8])` / `unpack(uint8_t[8] → struct)` fonksiyonları.
- Arduino'ya bağımlı olmayan saf C++ (her projede derlensin diye).

Böylece formatta bir değişiklik olursa tek dosya güncellenir ve düğümler arasında uyumsuzluk çıkmaz.

---

## 8. Node 1'i hatta eklemek

Şu an hatta Node 1 yok. Eklerken **hattı bozmamak** için sırayla:

1. **Node 1'i önce tek başına çalıştırın.** `CAN_ENABLED 0` ile BME280, SD kart ve LED'i test edin ([Node 1 README](../node1_cold/README.md)).
2. **Node 1'in CAN devresini kurun:** MCP2551, bölücü, 100 nF. Bölüm 2'deki tabloyla birebir aynı.
3. **Tüm düğümlerin gücünü kesin.**
4. **Sonlandırmayı taşıyın:** Node 2'deki 100 Ω'u sökün, Node 1'in CANH–CANL satırlarına takın.
5. **Node 1'i zincirin ucuna ekleyin:** Node 1'den Node 2'ye CANH, CANL ve GND teli çekin. Node 2'nin CANH/CANL satırlarında artık iki tel olur (biri Node 1'e, biri Node 3'e gider).
6. **Ölçün:** Güç kapalıyken herhangi bir düğümde CANH–CANL ≈ **50 Ω**. 33 Ω görüyorsanız Node 2'deki direnç hâlâ takılı.
7. **Sırayla açın:** önce Node 3, sonra Node 2, en son Node 1 (`CAN_ENABLED 1`).
8. **Kontrol edin:** Node 3'ün seri portunda `0x302`'nin yanında `0x301` (500 ms) ve `0x100` (1 s) akmalı. Node 2'nin mesajları kesintisiz devam etmeli.
9. **Hiçbir şey bozulmadıysa** Node 1'in alarmını tetikleyin (sensörü elle ısıtın, `DEMO_TEMP_RANGE 1` ile) ve `0x010` / `0x01`'in geldiğini görün.

**Hattı bozabilecek şeyler ve önlemleri:**

| Risk | Önlem |
|---|---|
| Üç sonlandırma direnci (≈ 33 Ω) | Adım 4 ve 6 |
| Node 1'de farklı bit hızı → hatta sürekli hata çerçevesi, **diğer düğümleri de bozar** | Aynı `can_protocol.h` ve `TWAI_TIMING_CONFIG_500KBITS()` |
| Aynı ID'yi iki düğümün kullanması | Bölüm 5'teki tablo, Node 1 sadece kendi ID'lerini kullanır |
| Node 1'in CANH/CANL'yi ters takması → tüm hat çöker | Takmadan önce renkleri kontrol edin, sorun olursa Node 1'i çıkarınca hat düzelir |
| Node 1'in GND'sinin bağlanmaması | Siyah GND teli şart |

---

## 9. Test ve sorun giderme

### Her CAN düğümü için temel test
1. [ ] Güç kapalıyken CANH–CANL ölçümü bölüm 3'teki tabloya uyuyor.
2. [ ] Güç açıkken MCP2551 pin 3'te ≈ 5 V, GPIO16'nın bağlı olduğu bölücü orta noktasında ≈ 3.3 V (hat boştayken).
3. [ ] Node 3'ün `CAN_SNIFFER 1` çıktısında düğümün heartbeat'i 500 ms'de bir görünüyor.
4. [ ] Düğümün CAN kablosu çekilince Node 3 onu 2 s içinde OFFLINE yapıyor, takınca ONLINE.
5. [ ] PING/PONG gecikme değerleri birkaç ms seviyesinde.

### Sorun giderme

| Belirti | Olası sebep |
|---|---|
| Hiç mesaj yok, gönderen düğümün hata sayacı sürekli artıyor | Hat tek düğüm sanıyor: CANH/CANL ters, kopuk tel, karşı düğüm kapalı |
| Mesajlar ara sıra geliyor | Sonlandırma eksik/fazla (Ω ölçün), ortak GND yok, 100 nF yok |
| Hiç mesaj yok, hata sayacı da 0 | Bit hızları farklı, TX/RX pinleri karışık, bölücü ters takılmış (GPIO16'da 1.7 V) |
| `BUS_OFF` | Kısa devre veya çok yüksek hata. Bağlantıları kontrol edin, kod kendi toparlanır |
| Düğüm sürekli OFFLINE/ONLINE gidip geliyor | Düğümün döngüsü bloklanıyor (heartbeat gecikiyor) veya gevşek tel |
| Node 1 eklenince Node 2 de bozuldu | Bölüm 8'deki risk tablosu: büyük ihtimalle ters CANH/CANL veya 3 direnç |

---

## 10. Ölçümler (şartname 5.6)

| Ölçüm | Nasıl |
|---|---|
| CAN uçtan uca gecikme | Node 3'ün PING/PONG ölçümü. Düğüm başına ≥ 100 örnek, ortalama ve maksimum. `LATENCY_LOG 1` ile CSV çıktısı |
| CAN paket kaybı | Node 3'ün `seq` boşluk sayacı. Normalde 0 olmalı |
| Arbitration gösterimi | Node 1 ve Node 2 aynı anda alarm gönderdiğinde ikisi de kaybolmadan gelir. Sunumda logic analyzer ile CAN çerçevesi gösterilebilir |

Ayrıntılar: [`node3_gateway/README.md`](../node3_gateway/README.md) bölüm 7.
