// leds.h – LED modlari: sabit, yanip sonme, n kez flas
#pragma once
#include <cstdint>
#include <cstddef>

enum LedId : uint8_t { LED_G1 = 0, LED_G2, LED_R1, LED_R2, LED_COUNT };

void ledsBegin();
void ledsUpdate();                 // ana dongunun her turunda cagirin

void ledOn(LedId id);
void ledOff(LedId id);
void ledSet(LedId id, bool on);
// Surekli yanip sonme. Faz, global millis()'e baglidir: ayni parametreyle
// yanip sonen LED'ler kendiliginden senkron olur.
void ledBlink(LedId id, uint16_t onMs, uint16_t offMs);
// Temel modun ustune n kez flas; bitince temel moda (sabit/sonuk/yanip sonme) doner.
void ledFlash(LedId id, uint8_t times, uint16_t onMs, uint16_t offMs);
void ledCancelFlash(LedId id);
