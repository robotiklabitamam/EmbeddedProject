// oled.h – SSD1306 128x64 (I2C 0x3C), 8 satir x 21 karakter metin ekrani.
// Cizim ayri, dusuk oncelikli bir gorevde yapilir (1 KB I2C aktarimi ~25 ms,
// ana donguyu bloklamasin). Ana dongu sadece satir metinlerini gunceller.
#pragma once
#include <cstdint>

bool oledBegin();                                    // ekran yoksa false (gateway calismaya devam eder)
void oledSetLine(uint8_t row, const char* text);     // row 0..7, en fazla 21 karakter
void oledCommit();                                   // satirlari cizim gorevine teslim et
