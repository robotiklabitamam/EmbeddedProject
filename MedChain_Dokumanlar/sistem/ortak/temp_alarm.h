// temp_alarm.h – 2–8 °C alarmi + histerezis (Node 1 ve mock test ortak, saf C++)
// TEMP_HIGH: t > max ile baslar, t < max - hyst ile biter.
// TEMP_LOW : t < min ile baslar, t > min + hyst ile biter.
#pragma once
#include <stdint.h>

struct TempAlarm {
  bool high = false;
  bool low  = false;
};

enum : uint8_t {
  TA_HIGH_ON  = 1 << 0,
  TA_HIGH_OFF = 1 << 1,
  TA_LOW_ON   = 1 << 2,
  TA_LOW_OFF  = 1 << 3,
};

// Degisimleri bit maskesi olarak dondurur (0 = degisim yok)
static inline uint8_t tempAlarmUpdate(TempAlarm& a, float t, float minC, float maxC, float hyst) {
  uint8_t ch = 0;
  if (!a.high && t > maxC)             { a.high = true;  ch |= TA_HIGH_ON; }
  else if (a.high && t < maxC - hyst)  { a.high = false; ch |= TA_HIGH_OFF; }
  if (!a.low && t < minC)              { a.low = true;   ch |= TA_LOW_ON; }
  else if (a.low && t > minC + hyst)   { a.low = false;  ch |= TA_LOW_OFF; }
  return ch;
}
