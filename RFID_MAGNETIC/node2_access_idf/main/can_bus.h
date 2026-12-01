// can_bus.h – Node 2 TWAI: baslatma, gonderim, PONG, alert/bus-off yonetimi
// (node2_access/README.md bolum 9, can_bus/README.md bolum 4–6)
#pragma once
#include <cstdint>

void canBegin();
// Ana dongunun her turunda: alert/bus-off, 500 ms heartbeat (hbFlags = N2F_* bitleri)
void canService(uint8_t hbFlags);
// uid4: kart UID'sinin ilk 4 byte'i (nullptr -> 0)
void canSendAlarm(uint8_t code, bool active, const uint8_t* uid4);
void canSendAccess(uint8_t event, const uint8_t* uid4, uint8_t userIdx, bool doorOpen);
// false -> bus-off / error-passive / art arda gonderim hatasi (G1 1 Hz yanip soner)
bool canHealthy();
