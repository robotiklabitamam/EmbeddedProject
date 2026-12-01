// door.cpp – reed switch: dahili pull-up, LOW = kapi kapali, HIGH = kapi acik
#include "door.h"
#include "config.h"

static bool     s_stableOpen  = false;   // debounce edilmis durum
static bool     s_rawOpen     = false;   // son ham okuma
static uint32_t s_rawChangeMs = 0;

static inline bool readRawOpen() { return gpio_get_level(PIN_REED) == 1; }

void doorBegin() {
  gpio_config_t io = {};
  io.pin_bit_mask = 1ULL << PIN_REED;
  io.mode         = GPIO_MODE_INPUT;
  io.pull_up_en   = GPIO_PULLUP_ENABLE;
  io.pull_down_en = GPIO_PULLDOWN_DISABLE;
  gpio_config(&io);

  s_rawOpen = s_stableOpen = readRawOpen();
  s_rawChangeMs = millis();
  LOG("DOOR", "Baslangic: kapi %s", s_stableOpen ? "ACIK" : "KAPALI");
}

DoorEvent doorUpdate() {
  uint32_t now = millis();
  bool raw = readRawOpen();

  if (raw != s_rawOpen) {          // ham degisim: sayaci yeniden baslat
    s_rawOpen = raw;
    s_rawChangeMs = now;
    return DOOR_EVT_NONE;
  }
  if (raw != s_stableOpen && now - s_rawChangeMs >= DEBOUNCE_MS) {
    s_stableOpen = raw;
    LOG("DOOR", "Kapi %s", raw ? "ACILDI" : "KAPANDI");
    return raw ? DOOR_EVT_OPENED : DOOR_EVT_CLOSED;
  }
  return DOOR_EVT_NONE;
}

bool doorIsOpen() { return s_stableOpen; }
