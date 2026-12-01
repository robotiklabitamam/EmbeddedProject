# MedChain · Web Dashboard (Frontend)

## Kısaca

- Dashboard, sistemi **tarayıcıdan** izlemek için tek sayfalık bir web arayüzüdür: düğüm durumları, canlı sıcaklık grafikleri, alarmlar, erişim kayıtları, taşıma olayları ve ağ istatistikleri.
- Veriyi **Raspberry Pi'deki Mosquitto**'dan **MQTT over WebSocket** ile alır. Mesajları oraya **Node 3 (gateway)** gönderir ([Node 3 README](../node3_gateway/README.md) bölüm 8).
- Derlenmiş hali Pi'de **nginx** ile sunulur ([Pi README](../raspberry_pi/README.md) bölüm 8).
- Donanım hazır olmadan geliştirebilmek için **sahte (mock) veriyle** de çalışır ve sunum provası için bir **demo paneli** vardır.

Bu README, MedChain izleme arayüzünün **frontend** şartnamesidir. Claude Code'a (veya ekipten birine) verilerek arayüzün eksiksiz yazılması hedeflenir.

> **Bu aşamanın kapsamı:** Donanım bağlantıları henüz tamamlanmadığı için arayüz **sahte (mock) veriyle** çalışacak. Tüm veri tek bir `DataSource` arayüzünden gelir (bölüm 5). Şimdilik `MockDataSource` yazılır. Gerçek veri geldiğinde sadece `MqttDataSource` doldurulup `config.ts`'te kaynak değiştirilecek. **Arayüz bileşenlerinin hiçbiri veri kaynağını doğrudan bilmemeli.**

> **Claude Code'a not:** Bu dosyadaki veri formatları, alarm kodları ve MQTT topic'leri node firmware'leriyle (Node 2 ve Node 4 README'leri) **uyumludur, bağlayıcıdır**. Değiştirmen gereken bir şey olursa önce sor.

---

## 1. Sistem içindeki yeri

```
Node 1 (dolap) ─┐
                ├─ CAN ─► Node 3 (Gateway) ─ Wi-Fi/MQTT ─► Raspberry Pi
Node 2 (erişim)─┘              ▲                          ├─ Mosquitto (MQTT broker, WebSocket :9001)
                               │ ESP-NOW                  └─ Bu dashboard (statik dosyalar, :8080)
                     Node 4 (taşıma kutusu)                         ▲
                                                                    │ tarayıcı
                                                              Laptop / projeksiyon / telefon
```

- Gateway, CAN ve ESP-NOW'dan gelen ikili (binary) mesajları **JSON'a çevirip** MQTT'ye yayınlar (bölüm 6).
- Dashboard tarayıcıda çalışır, broker'a **MQTT over WebSocket** ile bağlanır.
- **Sistem internetsiz çalışmak zorunda** (şartname 4.1). Hiçbir CDN, Google Font veya dış kaynak kullanılmaz. Her şey `npm` ile paketlenip `dist/` içine gömülür.

---

## 2. Şartnameden gelen isterler

| İster | Kaynak (şartname) | Dashboard'da karşılığı |
|---|---|---|
| Dolap ve taşıma kutusu sıcaklık grafikleri | 5.5 | Bölüm 7.4 |
| Düğüm durumları (ONLINE / OFFLINE) | 5.5, 4.2 heartbeat | Bölüm 7.3 |
| Erişim kayıtları | 5.5 | Bölüm 7.5 |
| Alarm listesi | 5.5 | Bölüm 7.6 |
| Alarm geldiğinde **2 s içinde** görsel uyarı | 5.5, T4–T6 | Bölüm 7.2 |
| Veriler dışa aktarılabilir (CSV) | 5.5 | Bölüm 9 |
| Kayıtlar dashboard'dan **silinemez / düzenlenemez** | 4.1 Zaman damgası | Arayüzde silme/düzenleme yok (bölüm 9) |
| İnternetsiz, yerel ağda çalışma | 4.1 | CDN yok, her şey paketli |
| Gecikme ve paket kaybı ölçümü | 5.6, T10 | Bölüm 7.8 (ağ istatistikleri) |

---

## 3. Teknoloji

| Konu | Seçim |
|---|---|
| Framework | **React 18 + TypeScript + Vite** |
| Durum yönetimi | **Zustand** (tek store) |
| Grafik | **Chart.js 4 + react-chartjs-2** (+ `chartjs-plugin-annotation` eşik bantları için) |
| MQTT (sonraki aşama) | **mqtt.js** (WebSocket) |
| Stil | Düz CSS + CSS değişkenleri (tema). UI kütüphanesi yok. |
| Font | Sistem fontu (`system-ui`). Dış font yok. |
| Dil / saat | Arayüz **Türkçe**, saatler `tr-TR` formatında, yerel saat dilimi |

---

## 4. Proje yapısı

```
dashboard/
├── index.html
├── package.json
├── vite.config.ts
└── src/
    ├── main.tsx
    ├── App.tsx
    ├── config.ts              // veri kaynağı seçimi, MQTT adresi, eşikler, kullanıcı isimleri
    ├── types.ts               // bölüm 6'daki tüm veri tipleri
    ├── catalog.ts             // alarm/olay kodları → Türkçe metin, seviye, renk (bölüm 8)
    ├── data/
    │   ├── DataSource.ts      // arayüz (bölüm 5)
    │   ├── MockDataSource.ts  // sahte veri üretici + demo senaryoları (bölüm 10)
    │   ├── MqttDataSource.ts  // İSKELET: topic → parse → store (bağlantı sonra)
    │   └── parse.ts           // JSON payload doğrulama/parse (mock ve mqtt ortak kullanır)
    ├── store/
    │   └── useStore.ts        // zustand: düğümler, seriler, kayıtlar, alarmlar, istatistik
    ├── components/
    │   ├── Header.tsx
    │   ├── AlarmBanner.tsx
    │   ├── NodeCard.tsx
    │   ├── TempChart.tsx
    │   ├── AccessLog.tsx
    │   ├── AlarmList.tsx
    │   ├── TransportEvents.tsx
    │   ├── NetStats.tsx
    │   └── DemoPanel.tsx      // sadece mock modda görünür
    ├── utils/
    │   ├── csv.ts
    │   ├── format.ts          // tarih, süre, birim biçimlendirme
    │   └── sound.ts           // Web Audio ile alarm sesi
    └── styles/
        └── theme.css
```

---

## 5. Veri kaynağı arayüzü

Bileşenler sadece store'u okur. Store'u besleyen tek şey `DataSource`'tur.

```ts
// src/data/DataSource.ts
import type { InboundMessage } from '../types';

export type ConnectionState = 'connecting' | 'connected' | 'disconnected' | 'mock';

export interface DataSource {
  start(): void;
  stop(): void;
  onMessage(cb: (msg: InboundMessage) => void): () => void;   // unsubscribe döner
  onConnection(cb: (s: ConnectionState) => void): () => void;
}
```

```ts
// src/config.ts
export const CONFIG = {
  DATA_SOURCE: 'mock' as 'mock' | 'mqtt',       // ŞİMDİLİK 'mock'
  MQTT_URL: 'ws://192.168.1.50:9001',           // STUB: Raspberry Pi IP'si sonra girilecek
  MQTT_TOPIC_ROOT: 'medchain',
  MQTT_USERNAME: '',                            // STUB
  MQTT_PASSWORD: '',                            // STUB

  TEMP_MIN_C: 2.0,
  TEMP_MAX_C: 8.0,
  CHART_WINDOW_MIN: 10,                         // grafikte gösterilen son süre
  NODE_TIMEOUT_MS: { 1: 2000, 2: 2000, 3: 3000, 4: 3000 },  // bölüm 7.3
  MAX_LOG_ROWS: 500,                            // tablo başına bellekte tutulan kayıt

  // Node 2 config.h'taki AUTHORIZED_CARDS sırasıyla AYNI olmalı (user_idx → isim)
  USERS: ['Fatih', 'Hemşire Ayşe', 'Dr. Mehmet'],   // STUB

  ENABLED_NODES: [1, 2, 3, 4],                  // Node 1 kurulana kadar gerçek modda [2, 3, 4]
} as const;
```

- `App.tsx` açılışta `CONFIG.DATA_SOURCE`'a göre `MockDataSource` veya `MqttDataSource` oluşturur, `onMessage` ile store'a bağlar.
- `MqttDataSource` bu aşamada **iskelet** olarak yazılır: topic listesi, `mqtt.connect` çağrısı, topic → `parse.ts` eşlemesi hazır olur ama test edilmez. Bağlantı başarısız olursa arayüz çökmez, başlıkta "Bağlantı yok" gösterilir ve yeniden bağlanmayı dener (5 s aralıkla).

---

## 6. Veri formatı (MQTT topic'leri ve JSON)

Gateway (Node 3) bu topic'lere **JSON** yayınlar. Mock veri de **birebir aynı JSON'u** üretir, böylece gerçek veriye geçişte arayüzde hiçbir şey değişmez.

**Ortak kurallar:**
- `ts`: Unix zaman damgası (ms). Raspberry Pi'de RTC olmadığı ve internet olmadığı için gateway saati yanlış olabilir. **Dashboard, mesajın kendisine ulaştığı anı (`receivedAt`) ayrıca kaydeder.** Tablolarda ve grafiklerde `receivedAt` kullanılır, `ts` sadece gecikme ölçümü için tutulur.
- `seq`: kaynağa göre artan sayaç. Paket kaybı hesabında kullanılır (bölüm 7.8).
- Bilinmeyen alanlar yok sayılır. Zorunlu alanı eksik mesaj atılır ve konsola uyarı yazılır.

### 6.1 Topic listesi

| Topic | Kaynak | Sıklık | QoS / retained |
|---|---|---|---|
| `medchain/gateway/status` | Gateway | Bağlanınca + 5 s | QoS 1, retained, **LWT** = `{"online":false}` |
| `medchain/node/{1,2,4}/status` | Gateway (heartbeat / zaman aşımı) | Durum değişince + 5 s | QoS 1, retained |
| `medchain/node/1/telemetry` | Node 1 → CAN `0x100` | 1 s | QoS 0 |
| `medchain/node/4/telemetry` | Node 4 → ESP-NOW | 1 s | QoS 0 |
| `medchain/node/2/access` | Node 2 → CAN `0x200` | Olay anında | QoS 1 |
| `medchain/node/4/event` | Node 4 → ESP-NOW | Olay anında | QoS 1 |
| `medchain/alarm` | Tüm düğümler → CAN `0x010` / ESP-NOW | Olay anında | **QoS 1** |
| `medchain/stats` | Gateway | 5 s | QoS 0 |

### 6.2 Payload örnekleri

```jsonc
// medchain/gateway/status
{ "online": true, "uptime_s": 3600, "wifi_rssi": -54, "ts": 1764441600000 }

// medchain/node/2/status
{ "node": 2, "state": "ONLINE", "last_seen": 1764441600000,
  "flags": { "door_open": false, "alarm": false, "granted": false, "rfid_fault": false } }

// medchain/node/1/telemetry
{ "node": 1, "temp_c": 4.62, "rh": 51.3, "seq": 1203, "ts": 1764441600000 }

// medchain/node/4/telemetry
{ "node": 4, "temp_c": 5.10, "rh": 47.8, "accel_peak_g": 1.04,
  "flags": { "temp_alarm": false, "flipped": false, "imu_fault": false, "env_fault": false },
  "seq": 884, "ts": 1764441600000 }

// medchain/node/2/access
{ "node": 2, "event": "CARD_OK", "uid": "7A3F91C2", "user_idx": 0,
  "door": "CLOSED", "seq": 17, "ts": 1764441600000 }

// medchain/node/4/event
{ "node": 4, "event": "DROP", "active": true, "severity": 2, "saturated": false,
  "peak_g": 8.7, "freefall_ms": 251, "est_height_cm": 31, "temp_c": 5.1,
  "seq": 52, "ts": 1764441600000 }

// medchain/alarm
{ "node": 2, "code": "FORCED_OPEN", "active": true, "uid": null,
  "value": null, "seq": 9, "ts": 1764441600000 }
// Node 4 düşme/darbe alarmlarında ek alan: "severity" (1–3)
{ "node": 4, "code": "TRANSPORT_DROP", "active": true, "uid": null,
  "value": 31, "severity": 2, "seq": 52, "ts": null }

// medchain/stats
{ "per_node": {
    "1": { "link": "CAN", "rx": 1203, "lost": 0, "latency_ms_avg": 3.1, "latency_ms_max": 7.9 },
    "2": { "link": "CAN", "rx": 4410, "lost": 0, "latency_ms_avg": 2.8, "latency_ms_max": 6.2 },
    "4": { "link": "ESP-NOW", "rx": 884,  "lost": 3, "latency_ms_avg": 9.4, "latency_ms_max": 41.0, "rssi": -61 } },
  "can": { "bus_state": "OK", "tx_err": 0, "rx_err": 0 },
  "ts": 1764441600000 }
```

### 6.3 Enum değerleri

| Alan | Değerler |
|---|---|
| `status.state` | `ONLINE`, `OFFLINE` |
| `access.event` | `CARD_OK`, `CARD_DENIED`, `DOOR_OPEN_AUTH`, `DOOR_CLOSED`, `GRANT_TIMEOUT`, `DOOR_OPEN_FORCED`, `ALARM_ACK` |
| `access.door` | `OPEN`, `CLOSED` |
| `node4 event.event` | `SHOCK`, `DROP`, `FLIP`, `TEMP_HIGH`, `TEMP_LOW`, `SENSOR_FAULT` |
| `alarm.code` | Bölüm 8 |
| `stats.can.bus_state` | `OK`, `WARNING`, `ERROR_PASSIVE`, `BUS_OFF` |

`access.user_idx`: `0..n` = `CONFIG.USERS` dizisindeki sıra, `null` = tanımsız kart.

`alarm.value`: `TEMP_*` için sıcaklık (°C), `TRANSPORT_DROP` için tahmini yükseklik (cm), `TRANSPORT_SHOCK` için tepe ivme (g), diğerlerinde `null`. `alarm.severity` sadece `TRANSPORT_DROP` / `TRANSPORT_SHOCK`'ta bulunur.

> **Not:** Node 1 henüz kurulmadı. Gerçek veriyle (`mqtt` modu) çalışırken Node 1 kartının **OFFLINE** görünmesi ve `NODE_OFFLINE` alarmı üretmesi beklenen bir durumdur. `CONFIG.ENABLED_NODES = [2, 3, 4]` ayarıyla Node 1 kartı ve alarmı geçici olarak gizlenebilir; Node 1 eklenince `[1, 2, 3, 4]` yapılır.

---

## 7. Ekran düzeni

Tek sayfa. Hedef ekran **1920×1080 projeksiyon**. 1366×768 laptop ve telefonda da kırılmadan çalışmalı (telefonda kartlar alt alta).

```
┌──────────────────────────────────────────────────────────────────────────────┐
│ HEADER: MedChain · Soğuk Zincir İzleme   [● Bağlı / MOCK]  [🔔 3]  [🔊]  14:02:31 │
├──────────────────────────────────────────────────────────────────────────────┤
│ ALARM BANNER (sadece onaylanmamış aktif alarm varsa): 🚨 Node 2 · Kapı zorla açıldı  [Onayla] │
├──────────────┬──────────────┬──────────────┬──────────────┬──────────────────┤
│ Node 1       │ Node 2       │ Node 3       │ Node 4       │ Raspberry Pi /    │
│ Soğuk dolap  │ Erişim       │ Gateway      │ Taşıma kutusu│ Broker            │
│ ● ONLINE     │ ● ONLINE     │ ● ONLINE     │ ● ONLINE     │ ● Bağlı           │
│ 4.6 °C %51   │ Kapı: KAPALI │ RSSI -54     │ 5.1 °C  Düz  │                   │
├──────────────┴──────────────┴──────┬───────┴──────────────┴──────────────────┤
│ Dolap sıcaklığı (son 10 dk)         │ Taşıma kutusu sıcaklığı (son 10 dk)      │
│ [grafik, 2–8 °C yeşil bant]         │ [grafik + darbe işaretleri]              │
├─────────────────────────────────────┼─────────────────────────────────────────┤
│ Alarmlar  [Aktif | Tümü]   [CSV]    │ Erişim kayıtları                 [CSV]  │
├─────────────────────────────────────┼─────────────────────────────────────────┤
│ Taşıma olayları             [CSV]   │ Ağ istatistikleri                        │
└─────────────────────────────────────┴─────────────────────────────────────────┘
 DEMO PANELİ (sadece mock modda, sağ altta açılır/kapanır)
```

### 7.1 Header
- Sistem adı.
- **Bağlantı göstergesi:** `MOCK` (gri), `Bağlanıyor…` (sarı), `Bağlı` (yeşil), `Bağlantı yok` (kırmızı).
- **Aktif alarm sayısı** rozeti. 0 ise gri, değilse kırmızı.
- **Ses düğmesi:** Tarayıcılar kullanıcı etkileşimi olmadan ses çalmaya izin vermez. İlk açılışta "🔇 Sesi etkinleştir" yazar, tıklanınca 🔊 olur ve `AudioContext` başlatılır.
- Canlı saat (`HH:mm:ss`).

### 7.2 Alarm banner'ı
- **Onaylanmamış** en az bir aktif alarm varsa en üstte, tam genişlikte görünür.
- Kritik alarmda kırmızı arka plan + yavaş yanıp sönme (1 Hz). Uyarı seviyesinde turuncu, yanıp sönmez.
- En yüksek seviyeli ve en yeni alarmı gösterir. Birden fazlaysa "+2 alarm daha" yazar.
- **Onayla** düğmesi: alarmı "görüldü" yapar, banner kapanır. **Alarm silinmez veya bitirilmez**, sadece `acknowledgedAt` zamanı yazılır. Alarm kaynağından `active:false` gelene kadar listede aktif kalır.
- **Yeni alarm geldiğinde:** banner açılır, ses etkinse alarm sesi çalar (kritik: 3 bip, uyarı: 1 bip), tarayıcı sekmesi başlığı `(!) MedChain` olur ve sayfa arka plandaysa favicon kırmızıya döner.
- **Zaman şartı:** Mesajın `DataSource`'a ulaşmasından banner'ın görünmesine kadar geçen süre **< 200 ms** olmalı (2 s şartının çok altında kalmalı).

### 7.3 Düğüm kartları

| Kart | Gösterilen | Durum kaynağı |
|---|---|---|
| **Node 1 · Soğuk dolap** | Son sıcaklık (büyük), nem, son güncelleme ("2 s önce") | `node/1/status` + telemetry |
| **Node 2 · Erişim kontrol** | Kapı: AÇIK/KAPALI, son erişim (kişi + saat), RFID hata bayrağı | `node/2/status` + access |
| **Node 3 · Gateway** | Uptime, Wi-Fi RSSI, CAN bus durumu | `gateway/status` + stats |
| **Node 4 · Taşıma kutusu** | Sıcaklık, nem, yön (Düz / **TERS**), son olay | `node/4/status` + telemetry |
| **Raspberry Pi / Broker** | Dashboard'un broker bağlantı durumu | `DataSource.onConnection` |

- `CONFIG.ENABLED_NODES`'ta olmayan düğümün kartı gri **"Kurulmadı"** olarak gösterilir ve onun için `NODE_OFFLINE` alarmı üretilmez.
- **ONLINE / OFFLINE** kararı: Gateway'in `status` mesajı esastır. Ek güvenlik olarak dashboard, düğümden `CONFIG.NODE_TIMEOUT_MS` boyunca **hiç** mesaj almazsa kartı kendisi de OFFLINE yapar.
- **Gateway OFFLINE** ise (LWT) Node 1, 2 ve 4'ün durumu da **"Bilinmiyor"** (gri) gösterilir. Gateway yokken diğerlerinin durumu bilinemez.
- OFFLINE kart: gri arka plan, kırmızı "OFFLINE" etiketi, "Son görülme: 14:01:52". OFFLINE olunca `NODE_OFFLINE` alarmı **dashboard tarafından** üretilir (bölüm 8).
- Değer sınır dışındaysa (sıcaklık 2–8 °C dışında) rakam kırmızı ve kalın olur.

### 7.4 Sıcaklık grafikleri
- İki ayrı çizgi grafik: **Dolap (Node 1)** ve **Taşıma kutusu (Node 4)**. Son `CHART_WINDOW_MIN` (10) dakika, X ekseni saat.
- **2–8 °C aralığı** yeşil saydam bant, sınırlar kesikli çizgi.
- Sınır dışındaki noktalar kırmızı.
- Taşıma kutusu grafiğinde SHOCK/DROP/FLIP olayları, o andaki X konumunda dikey işaretle (ikon veya kesikli dikey çizgi) gösterilir. Üzerine gelince detay tooltip'i açılır.
- Grafik 1 s'de bir güncellenir, animasyon kapalı (`animation: false`) ve performans için en fazla 600 nokta/seri.
- Ölçek: Y ekseni en az 0–12 °C, veri dışına çıkarsa otomatik genişler.

### 7.5 Erişim kayıtları (Node 2)
Tablo, en yeni üstte.

| Saat | Olay | Kişi | Kart UID | Kapı |
|---|---|---|---|---|
| 14:02:11 | ✅ Yetkili kart | Fatih | 7A3F91C2 | KAPALI |
| 14:02:14 | 🚪 Kapı açıldı (yetkili) | Fatih | 7A3F91C2 | AÇIK |
| 14:05:40 | ❌ Yetkisiz kart | – | 04A15B22 | KAPALI |

- Olay metinleri ve ikonlar bölüm 8.2'deki tablodan gelir.
- `CARD_DENIED` ve `DOOR_OPEN_FORCED` satırları kırmızı tonlu.
- Kişi adı `CONFIG.USERS[user_idx]`. `null` ise "–".

### 7.6 Alarm listesi
İki sekme: **Aktif** (varsayılan) ve **Tümü**.

| Seviye | Başlangıç | Bitiş | Süre | Düğüm | Alarm | Detay | Durum |
|---|---|---|---|---|---|---|---|
| 🔴 Kritik | 14:06:02 | – | 00:45 (canlı) | Node 2 | Kapı zorla açıldı | – | AKTİF · Onay bekliyor |
| 🟠 Uyarı | 13:58:10 | 13:59:40 | 01:30 | Node 2 | Kapı açık unutuldu | – | BİTTİ |

- **Alarm yaşam döngüsü:** `active:true` gelir → AKTİF (onay bekliyor) → kullanıcı onaylar → AKTİF (onaylandı) → `active:false` gelir → BİTTİ. Onaylamadan da BİTTİ'ye geçebilir.
- **Tekil (anlık) alarmlar** (`UNKNOWN_CARD`, `SHOCK`, `DROP`) için bitiş mesajı gelmez. Bunlar geldiği anda hem başlangıç hem bitiş olarak kaydedilir ("Anlık" yazar). Onay bekliyorsa banner'da kalır.
- Aynı `node + code` için yeni bir `active:true` gelirse ve önceki hâlâ aktifse **yeni satır açılmaz**, mevcut satırın sayacı artar ("×3").
- Sıralama: aktifler üstte (önce kritik), sonra en yeni.

### 7.7 Taşıma olayları (Node 4)

| Saat | Olay | Şiddet | Tepe ivme | Düşme süresi | Tahmini yükseklik | Sıcaklık |
|---|---|---|---|---|---|---|
| 14:10:03 | ⬇️ Düşme | Orta | 8.7 g | 251 ms | 31 cm | 5.1 °C |
| 14:11:20 | 💥 Darbe | Hafif | 3.4 g | – | – | 5.0 °C |
| 14:11:45 | 🙃 Ters döndü | – | – | – | – | 5.0 °C |

- `saturated: true` ise tepe ivme "≥ 16 g" yazılır.

### 7.8 Ağ istatistikleri
Şartname 5.6 ve T10 ölçümleri için.

| Kaynak | Bağlantı | Alınan | Kayıp | Kayıp % | Ort. gecikme | Maks. gecikme | RSSI |
|---|---|---|---|---|---|---|---|
| Node 1 | CAN | 1203 | 0 | 0 % | 3.1 ms | 7.9 ms | – |
| Node 2 | CAN | 4410 | 0 | 0 % | 2.8 ms | 6.2 ms | – |
| Node 4 | ESP-NOW | 884 | 3 | 0.34 % | 9.4 ms | 41 ms | -61 dBm |
| Gateway → Dashboard | MQTT | – | – | – | 12 ms | 35 ms | – |

- Node satırları `medchain/stats`'tan gelir.
- **Gateway → Dashboard** satırı dashboard'da hesaplanır: `receivedAt - ts` (saatler senkron değilse anlamsız olabilir. Bu durumda "saat senkron değil" yazar. Mantık: fark < 0 veya > 60 s ise senkron değil kabul edilir).
- Ayrıca dashboard her kaynak için `seq` boşluklarından **kendi kayıp sayacını** tutar (gateway'in sayacından bağımsız, karşılaştırma için).
- CAN bus durumu (`OK` / `BUS_OFF` vb.) bu panelin altında rozet olarak gösterilir.

---

## 8. Alarm ve olay kataloğu

Tüm metinler, seviyeler ve ikonlar `src/catalog.ts` içinde **tek yerde** tanımlanır. Bileşenler metni buradan alır.

### 8.1 Alarm kodları (`medchain/alarm` + dashboard'un ürettikleri)

| `code` | Kaynak | Firmware kodu | Türkçe metin | Seviye | Tip |
|---|---|---|---|---|---|
| `TEMP_HIGH` | Node 1 | CAN `0x010` / `0x01` | Dolap sıcaklığı üst sınırın üzerinde | Kritik | Süreli |
| `TEMP_LOW` | Node 1 | CAN `0x010` / `0x02` | Dolap sıcaklığı alt sınırın altında | Kritik | Süreli |
| `UNKNOWN_CARD` | Node 2 | CAN `0x010` / `0x10` | Tanımsız kart okutuldu | Uyarı | Anlık |
| `FORCED_OPEN` | Node 2 | CAN `0x010` / `0x11` | Kapı kart okutulmadan açıldı | Kritik | Süreli |
| `DOOR_LEFT_OPEN` | Node 2 | CAN `0x010` / `0x12` | Kapı açık unutuldu | Uyarı | Süreli |
| `TRANSPORT_TEMP_HIGH` | Node 4 | ESP-NOW `0x23` | Taşıma kutusu sıcaklığı üst sınırın üzerinde | Kritik | Süreli |
| `TRANSPORT_TEMP_LOW` | Node 4 | ESP-NOW `0x24` | Taşıma kutusu sıcaklığı alt sınırın altında | Kritik | Süreli |
| `TRANSPORT_DROP` | Node 4 | ESP-NOW `0x21` | Taşıma kutusu düşürüldü | Şiddet 3: Kritik, değilse Uyarı | Anlık |
| `TRANSPORT_SHOCK` | Node 4 | ESP-NOW `0x20` | Taşıma kutusu darbe aldı | Şiddet ≥ 2: Uyarı, 1: **alarm değil**, sadece olay tablosuna | Anlık |
| `TRANSPORT_FLIP` | Node 4 | ESP-NOW `0x22` | Taşıma kutusu ters döndü | Uyarı | Süreli |
| `SENSOR_FAULT` | Node 1, 2, 4 | – | Sensör hatası | Uyarı | Süreli |
| `NODE_OFFLINE` | **Dashboard** | – | Düğüm erişilemiyor | Kritik | Süreli |
| `GATEWAY_OFFLINE` | **Dashboard** (LWT) | – | Gateway bağlantısı koptu | Kritik | Süreli |
| `CAN_BUS_OFF` | Gateway stats | – | CAN hattı devre dışı (bus-off) | Kritik | Süreli |

- Node 4 olayları gateway tarafından hem `node/4/event`'e hem de (alarm sayılanlar) `medchain/alarm`'a yayınlanır. Dashboard, aynı olayı iki kez alarm saymamak için **alarmları sadece `medchain/alarm`'dan** oluşturur. `node/4/event` sadece taşıma olayları tablosunu ve grafik işaretlerini besler.
- Bilinmeyen bir `code` gelirse "Bilinmeyen alarm (KOD)" metniyle Uyarı seviyesinde gösterilir, atılmaz.

### 8.2 Erişim olayları (`medchain/node/2/access`)

| `event` | Metin | İkon | Vurgu |
|---|---|---|---|
| `CARD_OK` | Yetkili kart okutuldu | ✅ | Normal |
| `CARD_DENIED` | Yetkisiz kart | ❌ | Kırmızı |
| `DOOR_OPEN_AUTH` | Kapı açıldı (yetkili) | 🚪 | Normal |
| `DOOR_CLOSED` | Kapı kapandı | 🔒 | Normal |
| `GRANT_TIMEOUT` | Onay süresi doldu, kapı açılmadı | ⏱️ | Soluk |
| `DOOR_OPEN_FORCED` | Kapı kart okutulmadan açıldı | 🚨 | Kırmızı |
| `ALARM_ACK` | Alarm yetkili kartla kapatıldı | ✔️ | Normal |

### 8.3 Seviye renkleri

| Seviye | Renk değişkeni | Kullanım |
|---|---|---|
| Kritik | `--c-critical` (kırmızı) | Banner, rozet, satır |
| Uyarı | `--c-warning` (turuncu) | |
| Normal / OK | `--c-ok` (yeşil) | ONLINE, sınır içi değer |
| Bilinmiyor | `--c-muted` (gri) | OFFLINE düğümün alt bilgileri, mock rozeti |

Projeksiyonda okunabilirlik için **açık tema varsayılan**, header'da koyu tema düğmesi bulunur (tercih `localStorage`'da tutulur, okunamazsa açık temaya düşülür).

---

## 9. Kayıtlar ve CSV

- Arayüzde **hiçbir kaydı silme veya düzenleme** düğmesi bulunmaz (şartname 4.1). Kalıcı ve değiştirilemez kayıt, Raspberry Pi'deki **backend/veritabanının** işidir. Bu README'nin kapsamı dışındadır, ayrıca yazılacaktır.
- Bu aşamada kayıtlar **bellekte** tutulur (tablo başına son `MAX_LOG_ROWS` = 500 satır, grafik başına son 10 dk). Sayfa yenilenince sıfırlanır. Bu, mock aşaması için kabul edilir.
- Her tablonun **CSV** düğmesi o tablonun bellekteki tüm satırlarını indirir:
  - Ayırıcı `;`, kodlama **UTF-8 BOM'lu** (Excel'de Türkçe karakterler düzgün açılsın).
  - Dosya adı: `medchain_<tablo>_<YYYY-MM-DD_HH-mm>.csv` (ör. `medchain_alarmlar_2026-11-29_14-30.csv`).
  - Zaman sütunu `YYYY-MM-DD HH:mm:ss` (yerel saat) + ham `receivedAt` (ms) sütunu.
  - Grafikler için de CSV: zaman; düğüm; sıcaklık; nem.

---

## 10. Mock veri ve demo paneli

`MockDataSource`, gerçek sistemin ürettiği **bölüm 6'daki JSON'un aynısını** üretir ve aynı `onMessage` yolundan verir.

### 10.1 Sürekli üretilen veri
| Veri | Davranış |
|---|---|
| Node 1 telemetri | 1 s'de bir. Sıcaklık 4.5 °C civarında rastgele yürüyüş (adım ±0.05, 3.5–5.5 arasında sınırlı), nem 50 ± 3 %. |
| Node 4 telemetri | 1 s'de bir. 5.5 °C civarı, `accel_peak_g` 0.98–1.05. |
| Düğüm durumları | Açılışta hepsi ONLINE, 5 s'de bir tekrar. |
| Gateway status | ONLINE, uptime artar. |
| Stats | 5 s'de bir. `rx` artar, Node 4'te ~%0.3 rastgele kayıp, gecikmeler gerçekçi aralıkta. |
| `seq` | Her kaynakta artar. Node 4'te ara sıra 1 atlanır (kayıp simülasyonu). |

Rastgelelik **seed'li** olmalı (`?seed=42` URL parametresi), böylece aynı demo tekrar edilebilir.

### 10.2 Demo paneli (sadece `DATA_SOURCE = 'mock'`)
Sağ altta açılıp kapanan bir panel. Her düğme bir **senaryo** başlatır ve ilgili mesajları gerçek zamanlamayla sırayla yayınlar. Senaryolar şartnamedeki kabul testlerine karşılık gelir, sunum provası için kullanılır.

| Düğme | Test | Üretilen mesaj dizisi |
|---|---|---|
| Yetkili erişim | T3 | `CARD_OK` → 2 s → `DOOR_OPEN_AUTH` (door OPEN) → 5 s → `DOOR_CLOSED` |
| Yetkisiz kart | T4 | `CARD_DENIED` + alarm `UNKNOWN_CARD` (anlık) |
| Kapı zorla açıldı | T4 | `DOOR_OPEN_FORCED` + alarm `FORCED_OPEN` active → 6 s → `DOOR_CLOSED` → (alarm sürer) → 5 s → `CARD_OK` + `ALARM_ACK` + alarm `FORCED_OPEN` inactive |
| Kapı açık unutuldu | – | `CARD_OK` → `DOOR_OPEN_AUTH` → 30 s → alarm `DOOR_LEFT_OPEN` active → 5 s → `DOOR_CLOSED` + inactive |
| Soğuk zincir ihlali | T5 | Node 1 sıcaklığı 20 s içinde 9.5 °C'ye çıkar → 8 °C geçince alarm `TEMP_HIGH` active → 15 s tepe → 20 s'de 4.5 °C'ye iner → 7.5 °C altında inactive |
| Kutu düşürüldü | T6 | `node/4/event DROP` (sev 2, 8.7 g, 251 ms, 31 cm) + alarm `TRANSPORT_DROP` |
| Kutu ters döndü | – | `FLIP` active → 8 s → inactive |
| Node 2 kablo çekildi | T7 | Node 2 mesajları kesilir, 2 s sonra `node/2/status` OFFLINE → 6 s → ONLINE |
| Node 4 menzil dışı | T8 | Node 4 telemetrisi 8 s kesilir → OFFLINE → tekrar başlar → ONLINE |
| Gateway koptu | – | `gateway/status {online:false}` (LWT) → 5 s → online |
| **Tam demo** | T1–T8 | Yukarıdakileri sunum sırasıyla, aralarında 8 s bekleyerek oynatır |
| Sıfırla | – | Tüm bellek, alarmlar ve kayıtlar temizlenir (sadece mock modda var) |

Panelde ayrıca "Hız ×1 / ×5" anahtarı: uzun senaryoları prova ederken bekleme sürelerini 5 kat kısaltır.

---

## 11. Çalıştırma

```bash
# geliştirme
npm install
npm run dev          # http://localhost:5173  (mock modda açılır)

# derleme
npm run build        # çıktı: dist/
npm run preview      # derlenmiş halini dener
```

### Raspberry Pi'ye kurulum
1. `config.ts`'te `DATA_SOURCE: 'mqtt'` ve `MQTT_URL: 'ws://<pi-ip>:9001'` yapıp `npm run build`.
2. `dist/` içeriği Pi'de `/var/www/medchain`'e kopyalanır, nginx port 8080'den sunar.
3. Mosquitto'da WebSocket dinleyicisi (`listener 9001` + `protocol websockets`) açık olmalı.

Adım adım: [`raspberry_pi/README.md`](../raspberry_pi/README.md) bölüm 5 ve 8.

---

## 12. Kabul kriterleri (bu aşama)

1. [ ] `npm run dev` ile açılıyor, header'da **MOCK** rozeti görünüyor, tüm düğümler ONLINE.
2. [ ] İki sıcaklık grafiği 1 s'de bir akıyor, 2–8 °C bandı görünüyor.
3. [ ] Demo panelindeki her senaryo bölüm 10.2'deki mesajları üretiyor ve ilgili tablo/kart/alarm doğru güncelleniyor.
4. [ ] Yeni kritik alarm geldiğinde banner < 200 ms içinde açılıyor, ses (etkinse) çalıyor, sekme başlığı değişiyor.
5. [ ] Onayla düğmesi banner'ı kapatıyor ama alarm listede aktif kalıyor. `active:false` gelince BİTTİ oluyor, süre doğru.
6. [ ] Aynı alarm tekrar gelince yeni satır açılmıyor, sayaç artıyor.
7. [ ] Node 2 OFFLINE senaryosunda kart griye dönüyor, `NODE_OFFLINE` alarmı oluşuyor, geri gelince bitiyor.
8. [ ] Gateway koptu senaryosunda Node 1, 2 ve 4 "Bilinmiyor" oluyor.
9. [ ] Her tablonun CSV'si Excel'de Türkçe karakterlerle düzgün açılıyor.
10. [ ] Hiçbir yerde kayıt silme/düzenleme düğmesi yok.
11. [ ] Ağ sekmesi kapalıyken (`npm run build` + `preview`, internet bağlantısı kesik) sayfa tamamen çalışıyor. DevTools Network'te dış istek yok.
12. [ ] 1920×1080, 1366×768 ve telefon genişliğinde düzen kırılmıyor.
13. [ ] `MqttDataSource` derleniyor. `DATA_SOURCE: 'mqtt'` yapılıp broker yokken açılınca sayfa çökmüyor, "Bağlantı yok" gösteriyor ve 5 s'de bir yeniden deniyor.

---

## 13. Bu aşamada kapsam dışı
- Kalıcı veritabanı ve değiştirilemez kayıt (Pi tarafında ayrı backend).
- Kullanıcı girişi / yetkilendirme.
- BLE (telefon tarafı ayrı).
- Gateway'in binary → JSON dönüşümü (Node 3 firmware'i).

---

## 14. Claude Code için hazır prompt

> Bu klasördeki `README.md`, MedChain projesinin web dashboard frontend şartnamesidir. Şartnameye **birebir** uyan, React 18 + TypeScript + Vite + Zustand + Chart.js ile, internetsiz çalışan (CDN yok) tam bir frontend yaz. Veriyi sadece bölüm 5'teki `DataSource` arayüzünden al. `MockDataSource`'u bölüm 10'daki sürekli veri ve demo senaryolarıyla eksiksiz yaz. `MqttDataSource`'u topic eşlemesi ve parse'ı hazır bir iskelet olarak yaz. Mesaj formatları bölüm 6, alarm metinleri ve seviyeleri bölüm 8'deki tablolarla birebir aynı olsun ve `catalog.ts`'te tek yerde dursun. Arayüz dili Türkçe. Bitirdiğinde bölüm 12'deki kabul kriterlerinin her birinin nasıl sağlandığını kısaca listele.
