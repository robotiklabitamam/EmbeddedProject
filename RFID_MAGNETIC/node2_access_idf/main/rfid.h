// rfid.h – RC522 baslatma, okuma, cooldown, saglik kontrolu
#pragma once
#include <cstdint>
#include <cstddef>

struct CardRead {
  uint8_t uid[10];
  uint8_t size;      // 4, 7 veya 10
};

void    rfidBegin();
// Yeni bir kart okunduysa (ve cooldown icinde degilse) true doner.
// Saglik kontrolunu de bu fonksiyon yurutur; ana dongunun her turunda cagirin.
bool    rfidPoll(CardRead& out);
bool    rfidHasError();      // RC522 yanit vermiyor (heartbeat bit3)
uint8_t rfidVersion();

// "7A 3F 91 C2" formatinda yazar
void    rfidFormatUid(const uint8_t* uid, uint8_t size, char* buf, size_t len);
