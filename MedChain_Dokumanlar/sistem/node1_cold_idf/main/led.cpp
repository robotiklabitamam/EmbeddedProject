// led.cpp – non-blocking LED desenleri
#include "led.h"
#include "config.h"

static LedMode s_mode = LED_NORMAL;
static bool    s_level = false;

void ledBegin() {
  gpio_reset_pin(PIN_LED);
  gpio_set_direction(PIN_LED, GPIO_MODE_OUTPUT);
  gpio_set_level(PIN_LED, 0);
}

void ledSetMode(LedMode m) { s_mode = m; }

void ledUpdate() {
  uint32_t now = millis();
  bool on = false;
  switch (s_mode) {
    case LED_NORMAL:       on = (now % 2000) < 60; break;
    case LED_TEMP_ALARM:   on = true; break;
    case LED_SENSOR_FAULT: on = (now % 1000) < 500; break;
    case LED_SD_FAULT: {   // 3 x (150 acik / 150 kapali), sonra 2 s ara -> periyot 2.9 s
      uint32_t p = now % 2900;
      on = p < 900 && (p % 300) < 150;
      break;
    }
  }
  if (on != s_level) {
    s_level = on;
    gpio_set_level(PIN_LED, on ? 1 : 0);
  }
}
