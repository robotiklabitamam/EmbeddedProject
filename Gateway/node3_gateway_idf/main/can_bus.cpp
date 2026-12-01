// can_bus.cpp – Node 3 TWAI katmani
// Alim ayri bir FreeRTOS gorevinde twai_receive ile BEKLEYEREK yapilir ve
// her cerceveye gelis aninda zaman damgasi vurulur: PING/PONG gecikmesine
// ana dongunun 1 ms'lik bekleme suresi eklenmez. Cozumleme ana dongude.
#include "can_bus.h"
#include "config.h"
#include "platform.h"
#include "can_protocol.h"
#include "gw_core.h"
#include "driver/twai.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include <cstring>

struct RxItem {
  uint16_t id;
  uint8_t  dlc;
  uint8_t  data[8];
  uint32_t t_ms;
  uint32_t t_us;
};

static QueueHandle_t s_rxq = nullptr;
static bool     s_running = false;
static bool     s_busOff  = false;
static uint8_t  s_hbSeq   = 0;
static uint32_t s_lastHb  = 0;
static uint32_t s_lastStatus = 0;
static uint32_t s_rxDropped  = 0;

bool canRunning() { return s_running && !s_busOff; }

static void rxTask(void*) {
  for (;;) {
    if (!s_running) { vTaskDelay(pdMS_TO_TICKS(100)); continue; }
    twai_message_t m;
    if (twai_receive(&m, pdMS_TO_TICKS(100)) != ESP_OK) continue;
    if (m.extd || m.rtr) continue;           // sadece standart data frame
    RxItem it;
    it.t_us = micros32();
    it.t_ms = millis();
    it.id   = (uint16_t)m.identifier;
    it.dlc  = m.data_length_code;
    memcpy(it.data, m.data, 8);
    if (xQueueSend(s_rxq, &it, 0) != pdTRUE) s_rxDropped++;
  }
}

bool canBegin() {
#if !CAN_ENABLED
  LOG("CAN", "CAN_ENABLED 0 -> TWAI kapali");
  return false;
#else
  twai_general_config_t g = TWAI_GENERAL_CONFIG_DEFAULT(PIN_CAN_TX, PIN_CAN_RX, TWAI_MODE_NORMAL);
  g.rx_queue_len = 32;
  g.tx_queue_len = 8;
  g.alerts_enabled = TWAI_ALERT_BUS_OFF | TWAI_ALERT_BUS_RECOVERED | TWAI_ALERT_ERR_PASS |
                     TWAI_ALERT_ERR_ACTIVE | TWAI_ALERT_RX_QUEUE_FULL | TWAI_ALERT_ABOVE_ERR_WARN;
  twai_timing_config_t t = TWAI_TIMING_CONFIG_500KBITS();
  twai_filter_config_t f = TWAI_FILTER_CONFIG_ACCEPT_ALL();
  esp_err_t e = twai_driver_install(&g, &t, &f);
  if (e == ESP_OK) e = twai_start();
  if (e != ESP_OK) {
    LOG("CAN", "HATA: TWAI baslatilamadi: %s", esp_err_to_name(e));
    return false;
  }
  s_rxq = xQueueCreate(64, sizeof(RxItem));
  s_running = true;
  xTaskCreatePinnedToCore(rxTask, "can_rx", 3072, nullptr, 6, nullptr, 1);
  LOG("CAN", "TWAI 500k basladi (TX=GPIO%d RX=GPIO%d)", PIN_CAN_TX, PIN_CAN_RX);
  return true;
#endif
}

static bool send(uint16_t id, const uint8_t d[8]) {
  if (!s_running || s_busOff) return false;
  twai_message_t m = {};
  m.identifier = id;
  m.data_length_code = 8;
  memcpy(m.data, d, 8);
  return twai_transmit(&m, 0) == ESP_OK;    // timeout 0: asla bekleme
}

bool canSendPing(uint8_t target, uint32_t t_send_us, uint8_t seq) {
  CanPing p{target, t_send_us, seq};
  uint8_t d[8];
  canPackPing(p, d);
  return send(CAN_ID_PING, d);
}

#if CAN_SNIFFER
static void sniff(const RxItem& it) {
  char hex[32];
  size_t n = 0;
  for (int i = 0; i < it.dlc && i < 8; i++) n += snprintf(hex + n, sizeof(hex) - n, "%02X ", it.data[i]);
  const char* name = "";
  switch (it.id) {
    case CAN_ID_ALARM: name = "ALARM"; break;
    case CAN_ID_N1_ENV: name = "N1 ENV"; break;
    case CAN_ID_N2_ACCESS: name = "N2 ACCESS"; break;
    case CAN_ID_HB_N1: case CAN_ID_HB_N2: name = "HB"; break;
    case CAN_ID_PONG_N1: case CAN_ID_PONG_N2: name = "PONG"; break;
  }
  printf("[%lu] CAN RX 0x%03X [%u] %s  %s\n", (unsigned long)it.t_ms, it.id, it.dlc, hex, name);
}
#endif

static void handleAlerts() {
  uint32_t a = 0;
  if (twai_read_alerts(&a, 0) != ESP_OK || !a) return;
  if (a & TWAI_ALERT_BUS_OFF) {
    s_busOff = true;
    LOG("CAN", "BUS_OFF! Kurtarma baslatiliyor");
    gwSetCanBusOff(true);
    twai_initiate_recovery();
  }
  if (a & TWAI_ALERT_BUS_RECOVERED) {
    LOG("CAN", "Hat toparlandi, TWAI yeniden baslatiliyor");
    twai_start();
    s_busOff = false;
    gwSetCanBusOff(false);
  }
  if (a & TWAI_ALERT_ERR_PASS)       LOG("CAN", "Uyari: error passive (hatta baska dugum yok / kablo?)");
  if (a & TWAI_ALERT_ERR_ACTIVE)     LOG("CAN", "Error active (normal)");
  if (a & TWAI_ALERT_RX_QUEUE_FULL)  LOG("CAN", "Uyari: RX kuyrugu doldu");
}

static void pollStatus(uint32_t now) {
  if (now - s_lastStatus < CAN_STATUS_POLL_MS) return;
  s_lastStatus = now;
  twai_status_info_t st;
  if (twai_get_status_info(&st) != ESP_OK) return;
  const char* bs = "OK";
  if (st.state == TWAI_STATE_BUS_OFF || st.state == TWAI_STATE_RECOVERING) bs = "BUS_OFF";
  else if (st.tx_error_counter >= 128 || st.rx_error_counter >= 128)       bs = "ERROR_PASSIVE";
  else if (st.tx_error_counter >= 96 || st.rx_error_counter >= 96)         bs = "WARNING";
  gwSetCanStatus(bs, st.tx_error_counter, st.rx_error_counter);
}

void canService() {
  if (!s_running) return;
  // 1) Gelen cerceveler (dongu basina en fazla 16)
  RxItem it;
  for (int i = 0; i < 16 && xQueueReceive(s_rxq, &it, 0) == pdTRUE; i++) {
#if CAN_SNIFFER
    sniff(it);
#endif
    gwOnCanFrame(it.id, it.data, it.dlc, it.t_ms, it.t_us);
  }
  // 2) Hata / bus-off
  handleAlerts();
  uint32_t now = millis();
  pollStatus(now);
  // 3) Kendi heartbeat'imiz (0x303)
  if (now - s_lastHb >= HEARTBEAT_MS) {
    s_lastHb = now;
    twai_status_info_t st = {};
    twai_get_status_info(&st);
    CanHeartbeat hb{NODE_ID, gwLinkFlags(), now / 1000,
                    (uint8_t)(st.tx_error_counter > 255 ? 255 : st.tx_error_counter), s_hbSeq++};
    uint8_t d[8];
    canPackHeartbeat(hb, d);
    send(CAN_ID_HB_N3, d);
  }
}
