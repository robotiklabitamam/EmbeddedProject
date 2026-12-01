// sdlog.h – SD kart "kara kutu" (node1_cold/README.md bolum 5)
// Tum kart islemleri (mount, dosya acma, yazma, fsync) AYRI bir dusuk
// oncelikli gorevde yapilir: kart yokken mount denemesi ~1 s surebilir,
// bu sure CAN heartbeat'ini geciktirip Node 1'i OFFLINE gostermesin.
#pragma once
#include <cstdint>

void sdlogBegin();
// Bir olcum satiri: uptime_ms;temp_c;rh;alarm;can_ok;seq  (kuyruga atar, beklemez)
void sdlogWrite(uint32_t uptimeMs, int16_t tempCx100, uint16_t rhX100, bool alarm, bool canOk,
                uint8_t seq);
bool sdlogFaulted();     // kart yok / yazilamiyor (heartbeat bit1, LED deseni)
