// espnow_rx.cpp – ESP-NOW alimi (esp_now/README.md, node3_gateway/README.md bolum 5)
// Alici callback Wi-Fi gorevinde calisir: SADECE paketi + RSSI + zaman
// damgasini kuyruga kopyalar. Isleme ana dongude (espnowService).
#include "espnow_rx.h"
#include "config.h"
#include "platform.h"
#include "espnow_protocol.h"
#include "gw_core.h"
#include "esp_now.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include <cstring>

struct EspItem {
  uint8_t  mac[6];
  int8_t   rssi;
  uint8_t  len;
  uint8_t  data[32];   // bizim paketler <= 20 byte; daha buyugu "boyut" hatasi olur
  uint32_t t_ms;
  uint32_t t_us;
};

static QueueHandle_t s_q = nullptr;
static bool     s_active = false;
static bool     s_havePeer = false;
static uint8_t  s_peer[6] = {};
static uint32_t s_qDropped = 0;

bool espnowActive() { return s_active; }

static void onRecv(const esp_now_recv_info_t* info, const uint8_t* data, int len) {
  EspItem it;
  it.t_us = micros32();
  it.t_ms = millis();
  memcpy(it.mac, info->src_addr, 6);
  it.rssi = info->rx_ctrl ? (int8_t)info->rx_ctrl->rssi : 0;
  it.len  = (uint8_t)(len > 255 ? 255 : len);
  memcpy(it.data, data, len < (int)sizeof(it.data) ? len : sizeof(it.data));
  if (xQueueSend(s_q, &it, 0) != pdTRUE) s_qDropped++;
}

static void onSent(const esp_now_send_info_t*, esp_now_send_status_t) {
  // PING'in teslim sonucu onemli degil: PONG gelmezse gw_core zaman asimi sayar.
}

bool espnowBegin() {
  s_q = xQueueCreate(16, sizeof(EspItem));
  esp_err_t e = esp_now_init();
  if (e != ESP_OK) {
    LOG("ESPNOW", "HATA: esp_now_init: %s", esp_err_to_name(e));
    return false;
  }
  esp_now_register_recv_cb(onRecv);
  esp_now_register_send_cb(onSent);
  s_active = true;

  uint8_t mac[6];
  esp_wifi_get_mac(WIFI_IF_STA, mac);
  LOG("ESPNOW", "STA MAC: %02X:%02X:%02X:%02X:%02X:%02X  (Node 4 config.h -> GATEWAY_MAC)",
      mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
  uint8_t ch = 0;
  wifi_second_chan_t sc;
  esp_wifi_get_channel(&ch, &sc);
  LOG("ESPNOW", "Kanal: %u", ch);
  return true;
}

// Node 4'un MAC'i ilk paketle ogrenilir; degisirse (yedek kart) peer yenilenir.
static void ensurePeer(const uint8_t mac[6]) {
  if (s_havePeer && memcmp(mac, s_peer, 6) == 0) return;
  if (s_havePeer) esp_now_del_peer(s_peer);
  esp_now_peer_info_t p = {};
  memcpy(p.peer_addr, mac, 6);
  p.channel = 0;              // 0 = radyonun su anki kanali (AP'ye baglaninca da dogru)
  p.ifidx   = WIFI_IF_STA;
  p.encrypt = false;
  esp_err_t e = esp_now_add_peer(&p);
  if (e == ESP_OK || e == ESP_ERR_ESPNOW_EXIST) {
    memcpy(s_peer, mac, 6);
    s_havePeer = true;
    LOG("ESPNOW", "Node 4 peer eklendi: %02X:%02X:%02X:%02X:%02X:%02X", mac[0], mac[1], mac[2],
        mac[3], mac[4], mac[5]);
  } else {
    LOG("ESPNOW", "HATA: peer eklenemedi: %s", esp_err_to_name(e));
  }
}

bool espnowSendPing(uint16_t seq, uint32_t t_send_us) {
  if (!s_active || !s_havePeer) return false;
  PingMsg p{MSG_PING, NODE_ID, seq, t_send_us};
  return esp_now_send(s_peer, reinterpret_cast<const uint8_t*>(&p), sizeof(p)) == ESP_OK;
}

void espnowService() {
  if (!s_active) return;
  EspItem it;
  for (int i = 0; i < 16 && xQueueReceive(s_q, &it, 0) == pdTRUE; i++) {
    // Sadece bizim protokolden gecerli bir Node 4 paketi peer'i belirler
    if (it.len >= 2 && it.data[1] == 4 &&
        (it.data[0] == MSG_TELEMETRY || it.data[0] == MSG_EVENT || it.data[0] == MSG_PONG))
      ensurePeer(it.mac);
#if ESPNOW_TEST_LOG
    if (it.len >= 4) printf("%u;%d;%u\n", (unsigned)(it.data[2] | (it.data[3] << 8)), it.rssi, it.len);
#endif
    gwOnEspnow(it.mac, it.data, it.len, it.rssi, it.t_ms, it.t_us);
  }
}
