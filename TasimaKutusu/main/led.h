// led.h – dahili LED (GPIO2) desenleri, non-blocking (README bolum 7)
#pragma once
#include "config.h"

// Arka plan modu: tek seferlik desen yokken LED'in davranisi
enum LedMode : uint8_t {
  LEDM_NORMAL,       // 2 s'de bir kisa yanip soner (canlilik)
  LEDM_CALIB,        // 10 Hz hizli yanip soner
  LEDM_TEMP_ALARM,   // 1 Hz yanip soner
  LEDM_FAULT,        // surekli yanar
  LEDM_SOLID,        // surekli yanar (kalibrasyon bitti gostergesi)
};

// Tek seferlik desenler (arka planin ustune biner, bitince arka plana doner)
enum LedPattern : uint8_t {
  LEDP_SHOCK,        // 1 kez uzun (300 ms)
  LEDP_DROP,         // 2 kez
  LEDP_FLIP,         // 3 kez
};

void ledBegin();
void ledSetMode(LedMode m);
void ledPlay(LedPattern p);
void ledUpdate();
