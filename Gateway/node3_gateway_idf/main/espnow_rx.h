// espnow_rx.h – Wi-Fi radyosu + ESP-NOW alimi, Node 4 peer'i, PING gonderimi
#pragma once
#include <cstdint>

bool espnowBegin();       // Wi-Fi (STA) + ESP-NOW. Wi-Fi'nin kendisi wifi_link'te.
void espnowService();     // ana dongu: kuyruk -> gw_core
bool espnowSendPing(uint16_t seq, uint32_t t_send_us);   // GwHooks icin
bool espnowActive();
