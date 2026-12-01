// mqtt_bridge.h – Wi-Fi (STA), esp-mqtt, LWT, cevrimdisi kuyruk, SNTP
// (node3_gateway/README.md bolum 9)
#pragma once
#include <cstdint>

void    netBegin();                   // NVS + netif + Wi-Fi radyosu (ESP-NOW icin de sart)
void    mqttBegin();                  // MQTT_ENABLED 1 ise istemciyi kurar
void    mqttService();                // ana dongu: kuyruk bosaltma, durum loglari
// gw_core'un publish kancasi: seri port yansisi + MQTT (bagli degilse kuyruk)
void    netPublish(const char* topic, const char* json, int qos, bool retain);
int64_t netEpochMs();                 // SNTP senkronsa epoch ms, degilse -1

bool    wifiConnected();
bool    mqttConnected();
int     wifiRssi();
uint8_t wifiChannel();
bool    channelMismatch();            // AP'nin kanali != ESPNOW_CHANNEL
