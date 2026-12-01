// can_bus.h – Node 1 TWAI: baslatma, gonderim, PONG (0x711), alert/bus-off
// (node1_cold/README.md bolum 6, can_bus/README.md bolum 4–6)
#pragma once
#include <cstdint>

void    canBegin();
void    canService(uint8_t hbFlags);                 // alert + 500 ms heartbeat (N1F_* bitleri)
void    canSendAlarm(uint8_t code, bool active, int16_t tempCx100);
uint8_t canSendEnv(int16_t tempCx100, uint16_t rhX100, uint8_t flags);   // seq'i dondurur
bool    canHealthy();
