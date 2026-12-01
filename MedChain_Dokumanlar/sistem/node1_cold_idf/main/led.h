// led.h – kirmizi alarm LED'i (GPIO25) desenleri (node1_cold/README.md bolum 4 "LED")
#pragma once
#include <cstdint>

enum LedMode : uint8_t {
  LED_NORMAL = 0,   // 2 s'de bir kisa yanip soner (canlilik)
  LED_TEMP_ALARM,   // sabit yanar
  LED_SENSOR_FAULT, // 1 Hz yanip soner
  LED_SD_FAULT,     // 3 kisa yanip sonme, 2 s ara
};

void ledBegin();
void ledSetMode(LedMode m);
void ledUpdate();     // her dongude
