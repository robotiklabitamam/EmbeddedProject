// door.h – reed switch + 50 ms debounce
#pragma once
#include <Arduino.h>

enum DoorEvent : uint8_t { DOOR_EVT_NONE = 0, DOOR_EVT_OPENED, DOOR_EVT_CLOSED };

void      doorBegin();
DoorEvent doorUpdate();   // her loop()'ta cagirin; debounce sonrasi degisimde olay doner
bool      doorIsOpen();   // debounce edilmis durum
