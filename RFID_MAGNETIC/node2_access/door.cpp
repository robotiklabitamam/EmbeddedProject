// door.cpp – reed switch: INPUT_PULLUP, LOW = kapi kapali, HIGH = kapi acik
#include "door.h"
#include "config.h"

static bool     s_stableOpen = false;   // debounce edilmis durum
static bool     s_rawOpen    = false;   // son ham okuma
static uint32_t s_rawChangeMs = 0;

static inline bool readRawOpen() { return digitalRead(PIN_REED) == HIGH; }

void doorBegin() {
  pinMode(PIN_REED, INPUT_PULLUP);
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
