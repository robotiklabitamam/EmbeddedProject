// can_bus.h – Node 3 TWAI: alim gorevi, heartbeat 0x303, PING gonderimi,
// alert / bus-off yonetimi (README bolum 4)
#pragma once
#include <cstdint>

bool canBegin();          // false -> TWAI baslatilamadi (gateway CAN'siz calisir)
void canService();        // ana dongunun her turunda: kuyruk -> gw_core, alert, heartbeat
bool canSendPing(uint8_t target, uint32_t t_send_us, uint8_t seq);   // GwHooks icin
bool canRunning();
