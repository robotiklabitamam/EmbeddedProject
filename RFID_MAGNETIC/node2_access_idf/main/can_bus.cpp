// can_bus.cpp – Node 2 TWAI katmani
//
// PING -> PONG: README "loop()'un basinda ilk is" der. Burada daha iyisi
// yapildi: yuksek oncelikli ayri bir gorev twai_receive ile BEKLER ve 0x700
// gelir gelmez 0x712'yi gonderir. RC522'nin SPI sorgusu (~5 ms) veya ana
// dongunun 1 ms beklemesi olculen gecikmeye eklenmez. Diger cerceveler atilir.
#include "can_bus.h"
#include "config.h"
#include "can_protocol.h"
#include "driver/twai.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#if CAN_ENABLED
static bool     s_running   = false;
static bool     s_busOff    = false;
static uint8_t  s_seqAlarm  = 0;
static uint8_t  s_seqAccess = 0;
static uint8_t  s_seqHb     = 0;
static uint32_t s_lastHb    = 0;
static uint8_t  s_txFailRun = 0;     // art arda basarisiz twai_transmit
static uint32_t s_txFailTotal = 0;
static uint32_t s_lastFailLog = 0;

static bool send(uint16_t id, const uint8_t d[8]) {
  if (!s_running || s_busOff) return false;
  twai_message_t m = {};
  m.identifier = id;
  m.data_length_code = 8;
  memcpy(m.data, d, 8);
  if (twai_transmit(&m, 0) == ESP_OK) {      // timeout 0: asla bekleme
    s_txFailRun = 0;
    return true;
  }
  if (s_txFailRun < 255) s_txFailRun++;
  s_txFailTotal++;
  if (millis() - s_lastFailLog > 5000) {     // log selini onle
    s_lastFailLog = millis();
    LOG("CAN", "Gonderim kuyrugu dolu/hata (toplam %lu). Hat bagli mi, Node 3 acik mi?",
        (unsigned long)s_txFailTotal);
  }
  return false;
}

static void rxTask(void*) {
  for (;;) {
    twai_message_t m;
    if (twai_receive(&m, pdMS_TO_TICKS(100)) != ESP_OK) continue;
    if (m.extd || m.rtr || m.data_length_code != 8) continue;
    if (m.identifier == CAN_ID_PING && m.data[0] == NODE_ID) {
      send(CAN_ID_PONG_BASE + NODE_ID, m.data);   // payload AYNEN geri
    }
    // Diger tum cerceveler atilir (RX kuyrugu dolmasin diye surekli okunur)
  }
}

void canBegin() {
  twai_general_config_t g = TWAI_GENERAL_CONFIG_DEFAULT(PIN_CAN_TX, PIN_CAN_RX,
#if CAN_NO_ACK_TEST
                                                        TWAI_MODE_NO_ACK);
#else
                                                        TWAI_MODE_NORMAL);
#endif
  g.tx_queue_len = 16;
  g.rx_queue_len = 16;
  g.alerts_enabled = TWAI_ALERT_BUS_OFF | TWAI_ALERT_BUS_RECOVERED | TWAI_ALERT_ERR_PASS |
                     TWAI_ALERT_ERR_ACTIVE;
  twai_timing_config_t t = TWAI_TIMING_CONFIG_500KBITS();
  // Donanim filtresi yerine hepsini al: tek ID (0x700) yazilimda suzulur
  twai_filter_config_t f = TWAI_FILTER_CONFIG_ACCEPT_ALL();
  esp_err_t e = twai_driver_install(&g, &t, &f);
  if (e == ESP_OK) e = twai_start();
  if (e != ESP_OK) {
    LOG("CAN", "HATA: TWAI baslatilamadi: %s", esp_err_to_name(e));
    return;
  }
  s_running = true;
  xTaskCreatePinnedToCore(rxTask, "can_rx", 3072, nullptr, 10, nullptr, 1);
  LOG("CAN", "TWAI 500k basladi (TX=GPIO%d RX=GPIO%d)%s", PIN_CAN_TX, PIN_CAN_RX,
      CAN_NO_ACK_TEST ? " - NO_ACK test modu" : "");
}

void canService(uint8_t hbFlags) {
  if (!s_running) return;

  // 1) Alert / bus-off (README 9.4)
  uint32_t a = 0;
  if (twai_read_alerts(&a, 0) == ESP_OK && a) {
    if (a & TWAI_ALERT_BUS_OFF) {
      s_busOff = true;
      LOG("CAN", "BUS_OFF! twai_initiate_recovery()");
      twai_initiate_recovery();
    }
    if (a & TWAI_ALERT_BUS_RECOVERED) {
      twai_start();
      s_busOff = false;
      s_txFailRun = 0;
      LOG("CAN", "Hat toparlandi, TWAI yeniden basladi");
    }
    if (a & TWAI_ALERT_ERR_PASS)   LOG("CAN", "Error passive: hatta ACK veren dugum yok (Node 3 kapali / kablo?)");
    if (a & TWAI_ALERT_ERR_ACTIVE) LOG("CAN", "Error active: hat normal");
  }

  // 2) Heartbeat 0x302, 500 ms
  uint32_t now = millis();
  if (now - s_lastHb >= HEARTBEAT_MS) {
    s_lastHb = now;
    twai_status_info_t st = {};
    twai_get_status_info(&st);
    CanHeartbeat hb{NODE_ID, hbFlags, now / 1000,
                    (uint8_t)(st.tx_error_counter > 255 ? 255 : st.tx_error_counter), s_seqHb++};
    uint8_t d[8];
    canPackHeartbeat(hb, d);
    send(CAN_ID_HB_N2, d);
  }
}

void canSendAlarm(uint8_t code, bool active, const uint8_t* uid4) {
  CanAlarm m = {};
  m.node_id = NODE_ID;
  m.code    = code;
  m.active  = active ? 1 : 0;
  if (uid4) memcpy(m.detail, uid4, 4);
  m.seq = s_seqAlarm++;
  uint8_t d[8];
  canPackAlarm(m, d);
  send(CAN_ID_ALARM, d);
}

void canSendAccess(uint8_t event, const uint8_t* uid4, uint8_t userIdx, bool doorOpen) {
  CanAccess m = {};
  m.event = event;
  if (uid4) memcpy(m.uid, uid4, 4);
  m.user_idx = userIdx;
  m.door     = doorOpen ? 1 : 0;
  m.seq      = s_seqAccess++;
  uint8_t d[8];
  canPackAccess(m, d);
  send(CAN_ID_N2_ACCESS, d);
}

bool canHealthy() {
  if (!s_running) return false;
  if (s_busOff || s_txFailRun >= 3) return false;
  twai_status_info_t st;
  if (twai_get_status_info(&st) != ESP_OK) return false;
  return st.state == TWAI_STATE_RUNNING && st.tx_error_counter < 128;
}

#else   // ---------------- CAN_ENABLED 0 ----------------
void canBegin() { LOG("CAN", "CAN_ENABLED 0 -> TWAI kapali, olaylar sadece seri porta"); }
void canService(uint8_t) {}
void canSendAlarm(uint8_t, bool, const uint8_t*) {}
void canSendAccess(uint8_t, const uint8_t*, uint8_t, bool) {}
bool canHealthy() { return true; }
#endif
