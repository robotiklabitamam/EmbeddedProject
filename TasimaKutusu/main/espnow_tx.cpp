// espnow_tx.cpp – Node 4 -> Node 3 ESP-NOW (README bolum 9, esp_now/README.md)
//
// * Telemetri: 1 s'de bir, FAIL olursa tekrar YOK.
// * Olay: kuyruga alinir. FAIL -> 50 ms arayla en fazla 3 tekrar (ayni seq).
//   Hepsi basarisizsa olay 10'luk kuyrukta "park" edilir; ilk basarili
//   gonderimden (baglanti dondu) sonra sirayla yeniden yollanir. Park
//   edilen olay yeniden yollanirken YENI seq alir: Node 3 ilk denemenin
//   bosluğunu radyo kaybi olarak sayar, gec gelen paketi "yeniden baslama"
//   sanip sayaci bozmaz.
// * PING gelince (callback sadece kopyalar) dongunun basinda PONG gonderilir.
// * Callback'lerde is yok: sonuc/paket FreeRTOS kuyruguna kopyalanir.
//   ESP-NOW gonderim sonuclari gonderim sirasiyla gelir; hangi sonucun hangi
//   pakete ait oldugu "ucusta" FIFO'su ile eslenir.
// * GATEWAY_MAC = 00:00:00:00:00:00 -> OTOMATIK mod: paketler broadcast
//   gider, Node 3'un ilk PING'inden gateway MAC'i ogrenilir ve unicast'e
//   gecilir (broadcast'te ACK olmadigi icin SUCCESS bilgisi anlamsizdir).
#include "config.h"

#if ESPNOW_ENABLED
#include "transport.h"
#include "report.h"
#include "esp_now.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "nvs_flash.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"

static const uint8_t BCAST[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

enum Kind : uint8_t { K_TEL = 0, K_EVT, K_PONG };

static QueueHandle_t s_resQ  = nullptr;   // callback -> ana dongu: gonderim sonucu
static QueueHandle_t s_pingQ = nullptr;   // callback -> ana dongu: gelen PING
struct PingIn { PingMsg msg; uint8_t mac[6]; };

static bool    s_ready    = false;
static bool    s_unicast  = false;        // gateway MAC'i biliniyor mu
static uint8_t s_gw[6]    = {};

// Ucustaki paketlerin turleri (sonuc sirasiyla eslenir)
static Kind    s_inflight[8];
static uint8_t s_inHead = 0, s_inCount = 0;

// Olay kuyrugu
struct EvSlot {
  EventMsg msg;
  uint8_t  attempts;      // bu turda yapilan deneme sayisi
  bool     parked;        // 1+EVENT_RETRY deneme basarisiz -> baglanti bekliyor
};
static EvSlot   s_evq[EVENT_QUEUE_LEN];
static uint8_t  s_evHead = 0, s_evCount = 0;
static bool     s_evWaiting = false;      // bas olay icin sonuc bekleniyor
static uint32_t s_evNextTry = 0;
static uint32_t s_evDropped = 0;

static uint32_t s_telOk = 0, s_telFail = 0;
#if !TX_STUB_LOG_TELEMETRY
static uint32_t s_lastFailLog = 0;
#endif

// ---------------------------------------------------------------------
// Callback'ler (Wi-Fi gorevi) – sadece kopyala
// ---------------------------------------------------------------------
static void onSent(const esp_now_send_info_t*, esp_now_send_status_t status) {
  uint8_t ok = status == ESP_NOW_SEND_SUCCESS;
  xQueueSend(s_resQ, &ok, 0);
}

static void onRecv(const esp_now_recv_info_t* info, const uint8_t* data, int len) {
  if (len != (int)sizeof(PingMsg) || data[0] != MSG_PING) return;
  PingIn p;
  memcpy(&p.msg, data, sizeof(PingMsg));
  memcpy(p.mac, info->src_addr, 6);
  xQueueSend(s_pingQ, &p, 0);
}

// ---------------------------------------------------------------------
// Yardimcilar
// ---------------------------------------------------------------------
static void macStr(const uint8_t m[6], char* b, size_t n) {
  snprintf(b, n, "%02X:%02X:%02X:%02X:%02X:%02X", m[0], m[1], m[2], m[3], m[4], m[5]);
}

static bool addPeer(const uint8_t mac[6]) {
  if (esp_now_is_peer_exist(mac)) return true;
  esp_now_peer_info_t p = {};
  memcpy(p.peer_addr, mac, 6);
  p.channel = ESPNOW_CHANNEL;
  p.ifidx   = WIFI_IF_STA;
  p.encrypt = false;
  esp_err_t e = esp_now_add_peer(&p);
  if (e != ESP_OK) LOG("TX", "HATA: peer eklenemedi: %s", esp_err_to_name(e));
  return e == ESP_OK;
}

static bool rawSend(const void* data, size_t len, Kind k) {
  if (!s_ready || s_inCount >= sizeof(s_inflight)) return false;
  const uint8_t* dst = s_unicast ? s_gw : BCAST;
  if (esp_now_send(dst, (const uint8_t*)data, len) != ESP_OK) return false;
  s_inflight[(s_inHead + s_inCount) % sizeof(s_inflight)] = k;
  s_inCount++;
  return true;
}

static void logEvent(const EventMsg& m, const char* res) {
  const char* n = espnowEventName(m.event);
  LOG("TX", "EVENT %s seq=%u active=%u sev=%u peak=%umg ff=%ums h=%ucm -> %s",
      n ? n : "?", m.seq, m.active, m.severity, m.peak_mg, m.freefall_ms, m.est_height_mm / 10, res);
}

// Baglanti dondu: park edilmis olaylari yeniden siraya al (yeni seq ile)
static void unparkAll() {
  bool any = false;
  for (uint8_t i = 0; i < s_evCount; i++) {
    EvSlot& s = s_evq[(s_evHead + i) % EVENT_QUEUE_LEN];
    if (!s.parked) continue;
    s.parked   = false;
    s.attempts = 0;
    s.msg.seq  = reportNextSeq();
    any = true;
  }
  if (any) LOG("TX", "Baglanti dondu: kuyrukta bekleyen %u olay gonderiliyor", s_evCount);
}

static void onResult(bool ok) {
  if (!s_inCount) return;
  Kind k = s_inflight[s_inHead];
  s_inHead = (uint8_t)((s_inHead + 1) % sizeof(s_inflight));
  s_inCount--;

  if (k == K_TEL) {
    if (ok) {
      s_telOk++;
      unparkAll();
    } else {
      s_telFail++;
    }
#if TX_STUB_LOG_TELEMETRY
    LOG("TX", "TELEM -> %s (ok=%lu fail=%lu)", ok ? "SUCCESS" : "FAIL", (unsigned long)s_telOk,
        (unsigned long)s_telFail);
#else
    if (!ok && millis() - s_lastFailLog > 5000) {
      s_lastFailLog = millis();
      LOG("TX", "Telemetri FAIL (toplam %lu). Node 3 acik mi, kanal %d mi, GATEWAY_MAC dogru mu?",
          (unsigned long)s_telFail, ESPNOW_CHANNEL);
    }
#endif
    return;
  }
  if (k != K_EVT || !s_evWaiting || !s_evCount) return;
  s_evWaiting = false;
  EvSlot& head = s_evq[s_evHead];
  if (ok) {
    logEvent(head.msg, s_unicast ? "SUCCESS" : "gonderildi (broadcast, ACK yok)");
    s_evHead = (uint8_t)((s_evHead + 1) % EVENT_QUEUE_LEN);
    s_evCount--;
    unparkAll();
    return;
  }
  if (head.attempts < 1 + EVENT_RETRY) {
    s_evNextTry = millis() + EVENT_RETRY_MS;
    LOG("TX", "EVENT seq=%u FAIL, %u. tekrar %lu ms sonra", head.msg.seq, head.attempts,
        (unsigned long)EVENT_RETRY_MS);
  } else {
    head.parked = true;
    logEvent(head.msg, "FAIL x4, kuyrukta bekliyor (baglanti donunce gonderilecek)");
  }
}

// ---------------------------------------------------------------------
// Arayuz
// ---------------------------------------------------------------------
void transportBegin() {
  esp_err_t e = nvs_flash_init();
  if (e == ESP_ERR_NVS_NO_FREE_PAGES || e == ESP_ERR_NVS_NEW_VERSION_FOUND) {
    nvs_flash_erase();
    nvs_flash_init();
  }
  esp_netif_init();
  esp_event_loop_create_default();
  wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
  if (esp_wifi_init(&cfg) != ESP_OK) { LOG("TX", "HATA: esp_wifi_init"); return; }
  esp_wifi_set_storage(WIFI_STORAGE_RAM);
  esp_wifi_set_mode(WIFI_MODE_STA);          // AP'ye BAGLANILMAZ
  esp_wifi_start();
  esp_wifi_set_ps(WIFI_PS_NONE);
  esp_wifi_set_channel(ESPNOW_CHANNEL, WIFI_SECOND_CHAN_NONE);

  s_resQ  = xQueueCreate(8, sizeof(uint8_t));
  s_pingQ = xQueueCreate(4, sizeof(PingIn));
  if (esp_now_init() != ESP_OK) { LOG("TX", "HATA: esp_now_init"); return; }
  esp_now_register_send_cb(onSent);
  esp_now_register_recv_cb(onRecv);

  static const uint8_t zero[6] = {};
  s_unicast = memcmp(GATEWAY_MAC, zero, 6) != 0;
  if (s_unicast) memcpy(s_gw, GATEWAY_MAC, 6);
  s_ready = addPeer(s_unicast ? s_gw : BCAST);

  uint8_t me[6];
  char a[20], b[20];
  esp_wifi_get_mac(WIFI_IF_STA, me);
  macStr(me, a, sizeof(a));
  macStr(GATEWAY_MAC, b, sizeof(b));
  LOG("TX", "ESP-NOW hazir. Kendi MAC: %s | Kanal: %d", a, ESPNOW_CHANNEL);
  if (s_unicast) LOG("TX", "Hedef (GATEWAY_MAC): %s (unicast, ACK'li)", b);
  else           LOG("TX", "GATEWAY_MAC bos -> OTOMATIK mod: broadcast, ilk PING'de gateway MAC'i ogrenilecek");
}

void transportService() {
  if (!s_ready) return;
  // 1) PING -> PONG (ilk is: olculen gecikmeye dongu suresi eklenmesin)
  PingIn p;
  while (xQueueReceive(s_pingQ, &p, 0) == pdTRUE) {
    if (s_unicast && memcmp(p.mac, s_gw, 6) != 0) continue;     // baska cihazdan
    if (!s_unicast) {
      if (p.msg.node_id != 3) continue;
      memcpy(s_gw, p.mac, 6);
      if (addPeer(s_gw)) {
        s_unicast = true;
        char m[20];
        macStr(s_gw, m, sizeof(m));
        LOG("TX", "Gateway MAC ogrenildi: %s -> unicast'e gecildi. Kalici yapmak icin config.h:", m);
        LOG("TX", "  GATEWAY_MAC = {0x%02X, 0x%02X, 0x%02X, 0x%02X, 0x%02X, 0x%02X}", s_gw[0], s_gw[1],
            s_gw[2], s_gw[3], s_gw[4], s_gw[5]);
      }
    }
    PingMsg r = p.msg;
    r.msg_type = MSG_PONG;
    r.node_id  = NODE_ID;
    rawSend(&r, sizeof(r), K_PONG);
  }
  // 2) Gonderim sonuclari
  uint8_t ok;
  while (xQueueReceive(s_resQ, &ok, 0) == pdTRUE) onResult(ok != 0);
  // 3) Siradaki olay (bir seferde tek olay ucusta). Park edilmis olaylar
  //    kuyrugun sonuna dondurulur ki arkalarindaki yeni olaylar beklemesin.
  if (!s_evWaiting && s_evCount) {
    for (uint8_t i = 0; i < s_evCount && s_evq[s_evHead].parked; i++) {
      EvSlot tmp = s_evq[s_evHead];
      s_evHead = (uint8_t)((s_evHead + 1) % EVENT_QUEUE_LEN);
      s_evq[(s_evHead + s_evCount - 1) % EVENT_QUEUE_LEN] = tmp;
    }
    EvSlot& head = s_evq[s_evHead];
    if (!head.parked && (int32_t)(millis() - s_evNextTry) >= 0) {
      if (rawSend(&head.msg, sizeof(head.msg), K_EVT)) {
        head.attempts++;
        s_evWaiting = true;
      } else {
        s_evNextTry = millis() + EVENT_RETRY_MS;
      }
    }
  }
}

bool transport_send(const uint8_t* data, uint8_t len) {
  if (!data || !len) return false;
  if (data[0] == MSG_TELEMETRY && len == sizeof(TelemetryMsg)) {
    if (!s_ready) return false;
    // Ucusta cok paket varsa (radyo mesgul) bayat telemetri gonderilmez
    if (s_inCount >= 2) return false;
    return rawSend(data, len, K_TEL);
  }
  if (data[0] == MSG_EVENT && len == sizeof(EventMsg)) {
    if (s_evCount >= EVENT_QUEUE_LEN) {      // dolu: en eskiyi at
      if (s_evWaiting) s_evWaiting = false;  // gecikmis sonucu yok say
      s_evHead = (uint8_t)((s_evHead + 1) % EVENT_QUEUE_LEN);
      s_evCount--;
      s_evDropped++;
      LOG("TX", "Olay kuyrugu dolu, en eski olay atildi (toplam %lu)", (unsigned long)s_evDropped);
    }
    EvSlot& s = s_evq[(s_evHead + s_evCount) % EVENT_QUEUE_LEN];
    memcpy(&s.msg, data, sizeof(EventMsg));
    s.attempts = 0;
    s.parked   = false;
    s_evCount++;
    return true;   // kabul edildi; teslim/tekrar transportService'te
  }
  LOG("TX", "Bilinmeyen paket type=0x%02X len=%u", data[0], len);
  return false;
}

#endif  // ESPNOW_ENABLED
