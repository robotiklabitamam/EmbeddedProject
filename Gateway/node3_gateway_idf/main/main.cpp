// =====================================================================
//  MedChain · Node 3 – Gateway (ESP-IDF v6.1, ESP32 DevKit V1)
//
//  CAN (Node 1, Node 2) + ESP-NOW (Node 4)  ->  gw_core  ->  JSON
//     -> seri port "@MQ topic json" (her zaman; test terminali bunu okur)
//     -> MQTT (MQTT_ENABLED 1 ise, Raspberry Pi'deki Mosquitto)
//
//  Acilis sirasi README bolum 3: seri/OLED -> CAN -> Wi-Fi -> ESP-NOW -> MQTT.
//  Ana dongu non-blocking: her tur birkac yuz us, sonra 1 tik IDLE'a.
// =====================================================================
#include "config.h"
#include "platform.h"
#include "gw_core.h"
#include "can_bus.h"
#include "espnow_rx.h"
#include "mqtt_bridge.h"
#include "oled.h"
#include "espnow_protocol.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/uart.h"
#include "driver/uart_vfs.h"
#include <cmath>

static void consoleInit() {
  // TX halka tamponu: @MQ satirlari yazilirken dongu UART'i beklemesin
  if (uart_driver_install(UART_NUM_0, 256, 8192, 0, nullptr, 0) == ESP_OK)
    uart_vfs_dev_use_driver(UART_NUM_0);
}

static void hookLog(const char* mod, const char* text) {
  if (mod) printf("[%lu] [%s] %s\n", (unsigned long)millis(), mod, text);
  else     printf("%s\n", text);
}

// ---------------------------------------------------------------------
// OLED ozeti (README bolum 10)
// ---------------------------------------------------------------------
static const char* stateStr(const GwNodeView& v) {
  if (!v.everSeen && v.state != GW_ONLINE) return v.state == GW_OFFLINE ? "OFF" : "--";
  return v.state == GW_ONLINE ? "ON" : "OFF";
}

static void tempStr(char* b, size_t n, const GwNodeView& v) {
  if (!v.hasTemp) { snprintf(b, n, "--.-C"); return; }
  snprintf(b, n, "%.1fC", v.tempCx100 / 100.0f);
}

static void updateOled() {
  char l[40], t[12];
  if (channelMismatch()) snprintf(l, sizeof(l), "GW KANAL! AP=%u", wifiChannel());
  else snprintf(l, sizeof(l), "GW  W%c M%c CH%d", wifiConnected() ? '+' : '-',
                mqttConnected() ? '+' : '-', ESPNOW_CHANNEL);
  oledSetLine(0, l);

  const GwNodeView& n1 = gwNode(1);
  tempStr(t, sizeof(t), n1);
  snprintf(l, sizeof(l), "N1 %-6s %3u%%  %s", t, (n1.rhX100 + 50) / 100, stateStr(n1));
  oledSetLine(1, l);

  const GwNodeView& n2 = gwNode(2);
  snprintf(l, sizeof(l), "N2 %-11s %s", n2.everSeen ? (n2.door ? "ACIK" : "KAPALI") : "", stateStr(n2));
  oledSetLine(2, l);

  const GwNodeView& n4 = gwNode(4);
  tempStr(t, sizeof(t), n4);
  if (n4.everSeen) snprintf(l, sizeof(l), "N4 %-6s %4ddB %s", t, (int)lroundf(n4.rssiEma), stateStr(n4));
  else             snprintf(l, sizeof(l), "N4                %s", stateStr(n4));
  oledSetLine(3, l);

  const char* a = gwLastActiveAlarm();
  static bool blink = false;
  blink = !blink;
  if (a) snprintf(l, sizeof(l), "%s %s", blink ? "!" : " ", a);
  else   snprintf(l, sizeof(l), "  Alarm yok");
  oledSetLine(4, l);

  snprintf(l, sizeof(l), "N2 %.1fms N4 %.1fms", std::isnan(n2.latAvgMs) ? 0.0f : n2.latAvgMs,
           std::isnan(n4.latAvgMs) ? 0.0f : n4.latAvgMs);
  oledSetLine(6, l);
  snprintf(l, sizeof(l), "kayip N2:%lu N4:%lu", (unsigned long)n2.lost, (unsigned long)n4.lost);
  oledSetLine(7, l);
  oledCommit();
}

// Durum LED'i: normalde 1 Hz yanip soner, aktif alarm varken hizli (5 Hz)
static void updateLed(uint32_t now) {
  uint32_t half = gwLastActiveAlarm() ? 100 : 500;
  gpio_set_level(PIN_LED, (now / half) & 1);
}

extern "C" void app_main(void) {
  consoleInit();
  printf("\n");
  LOG("SYS", "MedChain Node 3 - Gateway, ESP-IDF (derleme " __DATE__ " " __TIME__ ")");
  LOG("SYS", "MQTT_ENABLED=%d CAN=%d PING=%d SNIFFER=%d LATENCY_LOG=%d ESPNOW_TEST_LOG=%d",
      MQTT_ENABLED, CAN_ENABLED, PING_ENABLED, CAN_SNIFFER, LATENCY_LOG, ESPNOW_TEST_LOG);

  gpio_reset_pin(PIN_LED);
  gpio_set_direction(PIN_LED, GPIO_MODE_OUTPUT);

  // 1) OLED
  if (oledBegin()) {
    oledSetLine(0, "MedChain GW");
    oledSetLine(1, "basliyor...");
    oledCommit();
  }

  // 2) CAN (Wi-Fi'den bagimsiz, ilk o acilir)
  canBegin();

  // 3-5) Wi-Fi radyosu (+ AP baglantisi MQTT_ENABLED ise), ESP-NOW
  netBegin();
  espnowBegin();

  // Cekirdek
  GwHooks h = {};
  h.publish        = netPublish;
  h.log            = hookLog;
  h.epochMs        = netEpochMs;
  h.sendCanPing    = canSendPing;
  h.sendEspnowPing = espnowSendPing;
  gwInit(h, millis());

  // 6) MQTT
  mqttBegin();
  LOG("SYS", "Hazir. Dugum zaman asimi: CAN %lu ms, ESP-NOW %lu ms",
      (unsigned long)NODE_TIMEOUT_CAN_MS, (unsigned long)NODE_TIMEOUT_ESPNOW_MS);

  uint32_t lastOled = 0;
  for (;;) {
    canService();
    espnowService();
    mqttService();
    gwSetLinks(wifiConnected(), mqttConnected(), espnowActive(), wifiRssi());
    uint32_t now = millis();
    gwTick(now, micros32());
    if (now - lastOled >= OLED_PERIOD_MS) {
      lastOled = now;
      updateOled();
    }
    updateLed(now);
    vTaskDelay(1);
  }
}
