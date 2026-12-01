// env.h – BME280 sicaklik/nem, 2–8 °C alarmi + histerezis (README bolum 6)
#pragma once
#include "config.h"

bool     envBegin();        // acilista: 0x76, sonra 0x77; chip ID kontrolu
void     envService();      // her dongude; 1 Hz okur, ariza/yeniden baslatma
bool     envFaulted();
bool     envHasHumidity();  // BMP280 ise false
int16_t  envTempCx100();    // son gecerli sicaklik, °C × 100
uint16_t envRhX100();       // son gecerli nem, %RH × 100 (BMP280'de 0)
bool     envTempAlarm();    // TEMP_HIGH veya TEMP_LOW aktif
