// access_fsm.h – erisim kontrol durum makinesi (README bolum 5)
#pragma once
#include <cstdint>
#include <cstddef>
#include "rfid.h"

enum AccessState : uint8_t {
  ST_IDLE = 0,          // kapi kapali, normal bekleme
  ST_GRANTED,           // yetkili kart okundu, kapinin acilmasi bekleniyor (10 s)
  ST_DOOR_OPEN_AUTH,    // kapi yetkili olarak acik
  ST_ALARM,             // kart okutulmadan kapi acildi
};

// README 9.2'deki olay kodlari (CAN eklenince 0x200 byte0 olarak gidecek)
enum AccessEvent : uint8_t {
  EVT_CARD_OK          = 1,
  EVT_CARD_DENIED      = 2,
  EVT_DOOR_OPEN_AUTH   = 3,
  EVT_DOOR_CLOSED      = 4,
  EVT_GRANT_TIMEOUT    = 5,
  EVT_DOOR_OPEN_FORCED = 6,
  EVT_ALARM_ACK        = 7,
};

// README 9.1'deki alarm kodlari (CAN eklenince 0x010 byte1 olarak gidecek)
enum AlarmCode : uint8_t {
  ALARM_UNKNOWN_CARD   = 0x10,
  ALARM_FORCED_OPEN    = 0x11,
  ALARM_DOOR_LEFT_OPEN = 0x12,
};

constexpr uint8_t USER_IDX_UNKNOWN = 0xFF;

void        fsmBegin(bool doorOpen);
void        fsmUpdate();                     // zamanlayicilar; ana dongunun her turunda
void        fsmOnCard(const CardRead& card); // rfidPoll() yeni kart verdiginde
void        fsmOnDoor(bool open);            // doorUpdate() olay verdiginde
AccessState fsmState();
const char* fsmStateName(AccessState s);
bool        fsmAlarmActive();                // ALARM durumu veya "kapi acik unutuldu"
bool        fsmEnrollActive();               // Faz 2 kayit modu (kapaliyken hep false)
