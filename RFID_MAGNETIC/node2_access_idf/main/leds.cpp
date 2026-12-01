// leds.cpp – non-blocking LED surucusu
#include "leds.h"
#include "config.h"

enum LedMode : uint8_t { MODE_OFF = 0, MODE_ON, MODE_BLINK };

struct LedState {
  gpio_num_t pin;
  LedMode    mode;
  uint16_t   onMs, offMs;
  // flas katmani
  bool       flash;
  uint8_t    flashTimes;
  uint16_t   flashOn, flashOff;
  uint32_t   flashStart;
  // fiziksel cikis
  bool       level;
};

static LedState s_led[LED_COUNT] = {
  { PIN_LED_G1, MODE_OFF, 0, 0, false, 0, 0, 0, 0, false },
  { PIN_LED_G2, MODE_OFF, 0, 0, false, 0, 0, 0, 0, false },
  { PIN_LED_R1, MODE_OFF, 0, 0, false, 0, 0, 0, 0, false },
  { PIN_LED_R2, MODE_OFF, 0, 0, false, 0, 0, 0, 0, false },
};

void ledsBegin() {
  gpio_config_t io = {};
  for (auto& l : s_led) io.pin_bit_mask |= 1ULL << l.pin;
  io.mode = GPIO_MODE_OUTPUT;
  gpio_config(&io);
  for (auto& l : s_led) {
    gpio_set_level(l.pin, 0);
    l.level = false;
  }
}

static bool computeLevel(LedState& l, uint32_t now) {
  if (l.flash) {
    uint32_t period = (uint32_t)l.flashOn + l.flashOff;
    uint32_t el = now - l.flashStart;
    if (period && el < period * l.flashTimes) return (el % period) < l.flashOn;
    l.flash = false;    // flas bitti, temel moda don
  }
  switch (l.mode) {
    case MODE_ON:    return true;
    case MODE_BLINK: {
      uint32_t period = (uint32_t)l.onMs + l.offMs;
      return period ? (now % period) < l.onMs : false;
    }
    default:         return false;
  }
}

void ledsUpdate() {
  uint32_t now = millis();
  for (auto& l : s_led) {
    bool lvl = computeLevel(l, now);
    if (lvl != l.level) {
      l.level = lvl;
      gpio_set_level(l.pin, lvl ? 1 : 0);
    }
  }
}

void ledOn(LedId id)  { s_led[id].mode = MODE_ON; }
void ledOff(LedId id) { s_led[id].mode = MODE_OFF; }
void ledSet(LedId id, bool on) { s_led[id].mode = on ? MODE_ON : MODE_OFF; }

void ledBlink(LedId id, uint16_t onMs, uint16_t offMs) {
  LedState& l = s_led[id];
  l.mode  = MODE_BLINK;
  l.onMs  = onMs;
  l.offMs = offMs;
}

void ledFlash(LedId id, uint8_t times, uint16_t onMs, uint16_t offMs) {
  LedState& l = s_led[id];
  l.flash      = true;
  l.flashTimes = times;
  l.flashOn    = onMs;
  l.flashOff   = offMs;
  l.flashStart = millis();
}

void ledCancelFlash(LedId id) { s_led[id].flash = false; }
