# MedChain · ESP-NOW: Node 4 → Node 3 Kablosuz Bağlantısı

Bu README, taşıma kutusunun (Node 4) gateway'e (Node 3) **kablosuz** olarak nasıl bağlandığını anlatır: kanal ayarı, MAC adresi, paket formatları, onay/tekrar mekanizması ve menzil testi.

![ESP-NOW bağlantısı](espnow_node4_node3_semasi.png)

---

## Kısaca

- **ESP-NOW**, Espressif'in router'a ihtiyaç duymadan iki ESP32'nin doğrudan konuşmasını sağlayan protokolüdür. Wi-Fi donanımını kullanır ama bir ağa bağlanmaz.
- Node 4, paketlerini doğrudan **Node 3'ün MAC adresine** gönderir. Node 3'ün Wi-Fi donanımı paketi alınca **otomatik ACK** verir.
- **En önemli kural:** Node 3 aynı anda Wi-Fi'ye de bağlı olduğu için ESP-NOW, **AP'nin kanalında** çalışmak zorundadır. AP'nin kanalı **sabit 6** olmalı, Node 4 de kanal 6'ya ayarlanır.
- Node 4 saniyede bir **telemetri**, olay anında **olay** paketi gönderir. Node 3 gecikme ölçmek için **PING**, Node 4 de **PONG** gönderir.
- Paketler küçük C struct'larıdır (< 32 byte). ESP-NOW sınırı 250 byte.

**Kim okumalı:** Node 4 ve Node 3'ün ESP-NOW kısmını yazan herkes. Darbe tespiti [`node4_transport/README.md`](../node4_transport/README.md)'de, paketlerin MQTT'ye nasıl çevrildiği [`node3_gateway/README.md`](../node3_gateway/README.md)'dedir.

---

## 1. Neden ESP-NOW?

| | ESP-NOW | Wi-Fi + MQTT (Node 4 doğrudan) | CAN |
|---|---|---|---|
| Kablo | Yok ✅ | Yok ✅ | Var ❌ (taşınan kutu için olmaz) |
| Bağlantı kurma süresi | Yok, hemen gönderir ✅ | Wi-Fi + TCP + MQTT ≈ 1–3 s | – |
| Güç tüketimi | Düşük ✅ | Yüksek | – |
| Router gerekir mi | Hayır ✅ | Evet | – |
| Menzil | Açık alanda ~100 m+, bina içinde 10–30 m | Router'a bağlı | 40 m+ (500 kbit/s) |

Bataryalı ve hareketli bir kutu için ESP-NOW en uygun seçenek. Sunumda "sabit ve kritik veri kablolu CAN'den, hareketli veri kablosuz ESP-NOW'dan" karşılaştırması bu yüzden anlamlı.

---

## 2. Kanal kuralı (en sık yapılan hata)

ESP32'nin tek bir radyosu var ve aynı anda tek bir kanalda çalışabiliyor.

- **Node 3**, Wi-Fi AP'ye bağlandığı an AP'nin kanalına geçer. ESP-NOW paketlerini de **sadece o kanalda** duyar.
- **Node 4** hiçbir ağa bağlanmaz. Kanalını elle ayarlamak zorundadır: `esp_wifi_set_channel(ESPNOW_CHANNEL, WIFI_SECOND_CHAN_NONE)`.
- AP'nin kanalı **otomatik** seçilirse, router günün birinde kanal değiştirdiğinde Node 4 sessizce iletişimi kaybeder.

**Çözüm:** AP'nin kanalını **6'ya sabitleyin**, iki tarafta da `ESPNOW_CHANNEL = 6` kullanın.

| AP tipi | Kanal nasıl sabitlenir |
|---|---|
| Ev / taşınabilir router | Yönetim panelinde 2.4 GHz kanal: **6** (Auto değil) |
| Raspberry Pi hotspot | `nmcli` komutunda `channel 6` ([Pi README](../raspberry_pi/README.md)) |
| Telefon hotspot | Kanal seçilemez. **Önerilmez.** Mecbursanız Node 3 seri porta kanalını yazar, Node 4'e o kanal girilir |

**Pi henüz yokken (Node 3 Wi-Fi'ye bağlı değilken):** Node 3 `MQTT_ENABLED 0` modunda Wi-Fi'ye bağlanmaz. O zaman Node 3 de kanalını elle `ESPNOW_CHANNEL`'a ayarlar. Böylece Pi olmadan da ESP-NOW test edilebilir.

---

## 3. MAC adresi kuralı

ESP-NOW paketleri MAC adresine gönderilir.

| Gönderim tipi | Adres | ACK | Kullanım |
|---|---|---|---|
| **Unicast** | Node 3'ün MAC'i | ✅ Var (gönderen başarılı/başarısız öğrenir) | **Bizim tercihimiz** |
| Broadcast | `FF:FF:FF:FF:FF:FF` | ❌ Yok | Kullanılmaz |

**Node 3'ün MAC adresini öğrenmek:**
1. Node 3 açılınca seri porta yazar:
   ```
   [ESPNOW] STA MAC: 24:6F:28:AA:BB:CC  (Node 4 config.h -> GATEWAY_MAC)
   ```
2. Bu değeri Node 4'ün `config.h`'ına yazın:
   ```cpp
   static const uint8_t GATEWAY_MAC[6] = {0x24, 0x6F, 0x28, 0xAA, 0xBB, 0xCC};  // STUB: Node 3'ten okuyun
   ```
3. Kartlar değişirse (yedek ESP32 takılırsa) bu adım tekrarlanır.

**Node 3, Node 4'ün MAC'ini bilmek zorunda değil.** Node 4'ten ilk paket gelince alıcı callback'indeki kaynak adresi peer olarak ekler. PING'leri bu adrese gönderir.

---

## 4. Paket formatları

Tüm paketler `#pragma pack(1)` ile paketlenmiş, little-endian C struct'larıdır. İlk byte her zaman `msg_type`'tır. Alıcı önce `msg_type`'a, sonra uzunluğa bakar. Uzunluk beklenenden farklıysa paket atılır ve sayılır.

| `msg_type` | Paket | Yön | Sıklık | Boyut |
|---|---|---|---|---|
| `0x01` | `TelemetryMsg` | Node 4 → Node 3 | 1 s | 15 byte |
| `0x02` | `EventMsg` | Node 4 → Node 3 | Olay anında | 20 byte |
| `0x10` | `PingMsg` | Node 3 → Node 4 | 1 s | 8 byte |
| `0x11` | `PongMsg` | Node 4 → Node 3 | PING'e cevap | 8 byte |

`TelemetryMsg` ve `EventMsg` alanlarının anlamı [Node 4 README bölüm 9](../node4_transport/README.md#9-esp-now-ile-gönderim)'dadır. Burada sadece yapılar:

```cpp
// espnow_protocol.h  —  Node 3 ve Node 4'te BİREBİR aynı dosya
#pragma once
#include <stdint.h>

#define ESPNOW_CHANNEL 6

enum : uint8_t {
  MSG_TELEMETRY = 0x01,
  MSG_EVENT     = 0x02,
  MSG_PING      = 0x10,
  MSG_PONG      = 0x11,
};

enum : uint8_t {
  EVT_SHOCK        = 0x20,
  EVT_DROP         = 0x21,
  EVT_FLIP         = 0x22,
  EVT_TEMP_HIGH    = 0x23,
  EVT_TEMP_LOW     = 0x24,
  EVT_SENSOR_FAULT = 0x2F,
};

#pragma pack(push, 1)
struct TelemetryMsg {        // 15 byte
  uint8_t  msg_type;         // MSG_TELEMETRY
  uint8_t  node_id;          // 4
  uint16_t seq;
  uint32_t uptime_ms;
  int16_t  temp_cx100;       // °C × 100
  uint16_t rh_x100;          // %RH × 100
  uint16_t accel_mag_mg;     // son 1 s'deki en yüksek |a|, mg
  uint8_t  flags;            // bit0 temp alarm, bit1 flipped, bit2 imu fault, bit3 env fault
};

struct EventMsg {            // 20 byte
  uint8_t  msg_type;         // MSG_EVENT
  uint8_t  node_id;          // 4
  uint16_t seq;
  uint32_t uptime_ms;
  uint8_t  event;            // EVT_*
  uint8_t  active;           // 1 başladı / 0 bitti
  uint8_t  severity;         // 0..3
  uint8_t  saturated;        // 1 = ±16 g tavanı
  uint16_t peak_mg;
  uint16_t freefall_ms;
  uint16_t est_height_mm;
  int16_t  temp_cx100;
};

struct PingMsg {             // 8 byte  (PONG aynı yapı, msg_type = MSG_PONG)
  uint8_t  msg_type;         // MSG_PING veya MSG_PONG
  uint8_t  node_id;          // PING: 3 · PONG: 4
  uint16_t seq;              // PONG'da PING'in seq'i aynen
  uint32_t t_send_us;        // Node 3'ün micros() değeri, PONG'da aynen geri
};
#pragma pack(pop)

static_assert(sizeof(TelemetryMsg) == 15, "TelemetryMsg boyutu");
static_assert(sizeof(EventMsg) == 20, "EventMsg boyutu");
static_assert(sizeof(PingMsg) == 8, "PingMsg boyutu");
```

**`seq`:** `TelemetryMsg` ve `EventMsg` aynı 16-bit sayacı paylaşır (Node 4'ün gönderdiği her pakette bir artar). Node 3 boşluklardan kaybı hesaplar.

---

## 5. Gönderim, ACK ve tekrar

```
Node 4: esp_now_send(GATEWAY_MAC, data, len)
          │
          ▼  (radyo)
Node 3 donanımı paketi alır ──► MAC katmanında ACK ──► Node 4'te send callback: SUCCESS
          │
          ▼
Node 3 recv callback → kuyruğa kopyalar → loop() işler
```

| Kural | Değer |
|---|---|
| Gönderim sonucu | `esp_now_register_send_cb` → `ESP_NOW_SEND_SUCCESS` / `FAIL` |
| Telemetri FAIL olursa | Tekrar **gönderilmez** (1 s sonra yenisi gelir, bayat veri anlamsız) |
| Olay FAIL olursa | 50 ms arayla **en fazla 3 kez** tekrar. Hepsi başarısızsa olay 10 olaylık bir kuyrukta bekler, bağlantı dönünce gönderilir |
| Callback'te iş | **Yok.** Callback Wi-Fi görevinde çalışır. Sadece sonucu/paketi bir değişkene veya FreeRTOS kuyruğuna kopyalayın |
| Aynı anda tek gönderim | Bir önceki gönderimin callback'i gelmeden yenisi gönderilmez (basit bir `sending` bayrağı) |

**ACK ≠ uygulama onayı.** ACK, paketin Node 3'ün **radyosuna** ulaştığını gösterir. Node 3'ün kodunun onu işlediğini garanti etmez. Bizim için yeterli.

---

## 6. Gecikme ölçümü (PING / PONG)

CAN'dekiyle aynı mantık:
1. Node 3, `PING_INTERVAL_MS = 1000` ile Node 4'e `PingMsg` gönderir (`t_send_us = micros()`).
2. Node 4 alır almaz `msg_type`'ı `MSG_PONG`, `node_id`'yi 4 yapıp gerisini **değiştirmeden** geri gönderir.
3. Node 3: `RTT = micros() - t_send_us`, tek yön ≈ `RTT / 2`.
4. Son 100 ölçümün ortalaması ve maksimumu `medchain/stats` içinde `per_node["4"]` olarak yayınlanır.
5. 500 ms içinde PONG gelmezse ping kayıp sayılır.

CAN gecikmesi birkaç ms, ESP-NOW gecikmesi genelde 2–10 ms, ara sıra (Wi-Fi meşgulken) daha yüksek. Sunumdaki karşılaştırma grafiği bu verilerden çıkar.

---

## 7. RSSI (sinyal gücü)

Arduino core 3.x'te alıcı callback'i şu imzayla gelir:

```cpp
void onRecv(const esp_now_recv_info_t* info, const uint8_t* data, int len) {
  int8_t rssi = info->rx_ctrl->rssi;   // dBm
  // info->src_addr  → gönderenin MAC adresi
  // data, len       → paket
}
```

Node 3, Node 4'ün RSSI'sinin hareketli ortalamasını tutar ve `stats`'ta, OLED'de ve dashboard'da gösterir.

| RSSI | Durum |
|---|---|
| −30 … −60 dBm | Çok iyi |
| −60 … −75 dBm | İyi |
| −75 … −85 dBm | Zayıf, paket kaybı başlar |
| < −85 dBm | Bağlantı kopmak üzere |

---

## 8. Menzil ve paket kaybı testi (şartname 5.6)

Şartname "ESP-NOW için en az üç farklı mesafede paket kaybı oranı" istiyor.

1. Node 3 sabit dursun. Node 4'ü sırayla **1 m, 5 m, 10 m** (ve mümkünse 20 m, bir duvar arkası) mesafeye götürün.
2. Her mesafede **en az 2 dakika** bekleyin (≈ 120 telemetri paketi).
3. Her mesafe için `medchain/stats`'tan veya Node 3 seri portundan şunları not edin:

| Mesafe | Engel | Gönderilen (seq farkı) | Alınan | Kayıp % | Ort. RSSI | Ort. gecikme |
|---|---|---|---|---|---|---|
| 1 m | Yok | | | | | |
| 5 m | Yok | | | | | |
| 10 m | Yok | | | | | |
| 10 m | 1 duvar | | | | | |
| 20 m | | | | | | |

4. Node 3'te `ESPNOW_TEST_LOG 1` ile her pakette `seq;rssi;rtt_us` CSV satırı basılır. Grafik bu çıktıdan çizilir.

---

## 9. Şifreleme (opsiyonel)

ESP-NOW, peer başına AES-128 şifreleme destekler (PMK + LMK). `ESPNOW_ENCRYPT 1` ise:
- İki tarafta aynı `ESPNOW_PMK` (16 byte) ve `ESPNOW_LMK` (16 byte) `config.h`'ta tanımlanır (stub değerler).
- Peer eklenirken `peer.encrypt = true`, `memcpy(peer.lmk, ESPNOW_LMK, 16)`.

Sunumda "şifresiz paketler başka bir ESP32 ile dinlenebilir, şifreliyken dinlenemez" gösterimi artı puan getirir. Varsayılan kapalı, önce şifresiz çalıştırın.

---

## 10. Sorun giderme

| Belirti | Olası sebep |
|---|---|
| Node 4'te her gönderim `FAIL` | Kanal farklı (en sık!), `GATEWAY_MAC` yanlış, Node 3 kapalı |
| Node 3 Wi-Fi'ye bağlanınca ESP-NOW kesildi | AP'nin kanalı 6 değil. Node 3 seri porta bağlandığı kanalı yazar, kontrol edin |
| Paketler ara sıra kayboluyor | Node 3'te `WiFi.setSleep(false)` yapılmamış (modem uyku modunda paket kaçar), BLE açık, mesafe |
| `esp_now_send` hata kodu `ESP_ERR_ESPNOW_NOT_FOUND` | Peer eklenmemiş |
| Paket boyutu tutmuyor | İki tarafta farklı `espnow_protocol.h` veya `#pragma pack` unutulmuş |
| Node 4 powerbank'ta çalışmıyor, USB'de çalışıyor | Powerbank düşük akımda kapanıyor ([Node 4 README](../node4_transport/README.md)) |
