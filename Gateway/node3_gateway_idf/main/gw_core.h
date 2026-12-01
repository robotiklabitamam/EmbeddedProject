// gw_core.h – Gateway'in donanimdan bagimsiz cekirdegi.
//   * CAN cercevelerini ve ESP-NOW paketlerini cozer, JSON'a cevirir
//   * ONLINE / OFFLINE takibi, seq ile kayip sayimi, alarm durum tablosu
//   * PING planlayici + RTT istatistikleri
//   * 5 s'de bir medchain/stats, durumlarin periyodik yeniden yayini
// SAF C++: ESP32'de (main.cpp) ve PC'deki mock testte ayni dosya derlenir.
// Disari ile tum iletisim GwHooks fonksiyon isaretcileri uzerinden.
#pragma once
#include <stdint.h>
#include <stddef.h>

struct GwHooks {
  // JSON yayini (topic tam yol: "medchain/alarm" ...)
  void (*publish)(const char* topic, const char* json, int qos, bool retain);
  // Log satiri: mod != nullptr -> "[ms] [mod] text", mod == nullptr -> ham satir
  void (*log)(const char* mod, const char* text);
  // Epoch ms (SNTP senkronsa), degilse -1 -> JSON'da "ts":null
  int64_t (*epochMs)();
  // PING gonderimi. Gonderilemediyse false.
  bool (*sendCanPing)(uint8_t target, uint32_t t_send_us, uint8_t seq);
  bool (*sendEspnowPing)(uint16_t seq, uint32_t t_send_us);
};

enum GwNodeState : uint8_t { GW_UNKNOWN = 0, GW_ONLINE, GW_OFFLINE };

// OLED ve terminal icin anlik goruntu
struct GwNodeView {
  GwNodeState state;
  uint32_t    lastSeenMs;
  bool        everSeen;
  uint8_t     flags;          // N1/N2: heartbeat flags · N4: telemetri flags
  bool        hasTemp;
  int16_t     tempCx100;      // N1, N4
  uint16_t    rhX100;
  uint8_t     door;           // N2: 0 kapali / 1 acik
  float       rssiEma;        // N4
  uint32_t    rx, lost;
  uint32_t    pingSent, pingLost;
  float       latAvgMs, latMaxMs; // NaN = olcum yok
};

void        gwInit(const GwHooks& hooks, uint32_t now_ms);
void        gwOnCanFrame(uint16_t id, const uint8_t* data, uint8_t dlc,
                         uint32_t now_ms, uint32_t now_us);
// mac: gonderenin 6 byte MAC'i (log icin), rssi dBm
void        gwOnEspnow(const uint8_t* mac, const uint8_t* data, int len, int rssi,
                       uint32_t now_ms, uint32_t now_us);
void        gwTick(uint32_t now_ms, uint32_t now_us);

// Platform durumlari
void        gwSetCanStatus(const char* busState, uint32_t txErr, uint32_t rxErr);
void        gwSetCanBusOff(bool busOff);                  // CAN_BUS_OFF alarmi
void        gwSetLinks(bool wifi, bool mqtt, bool espnow, int wifiRssi);
void        gwPublishGatewayStatus();                     // MQTT baglaninca da cagrilir
void        gwRepublishAll();                             // durumlari hemen tekrar yayinla

const GwNodeView& gwNode(uint8_t n);                      // n = 1, 2, 4
uint8_t     gwLinkFlags();                                // 0x303 bayraklari
// Son aktif alarm "N2 FORCED_OPEN" (yoksa nullptr)
const char* gwLastActiveAlarm();
uint32_t    gwUnknownCanCount();
uint32_t    gwBadEspnowCount();
