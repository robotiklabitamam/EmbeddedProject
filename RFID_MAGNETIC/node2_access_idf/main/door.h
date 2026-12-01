// door.h – reed switch + 50 ms debounce
#pragma once
#include <cstdint>
#include <cstddef>

enum DoorEvent : uint8_t { DOOR_EVT_NONE = 0, DOOR_EVT_OPENED, DOOR_EVT_CLOSED };

void      doorBegin();
DoorEvent doorUpdate();   // ana dongunun her turunda cagirin; debounce sonrasi degisimde olay doner
bool      doorIsOpen();   // debounce edilmis durum
