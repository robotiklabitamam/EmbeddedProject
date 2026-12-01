// env.h – BME280 surucusu (Node 4'teki denenmis surucuden uyarlandi).
// Alarm mantigi burada DEGIL: main.cpp, ortak temp_alarm.h ile yapar.
#pragma once
#include "config.h"

enum EnvResult : uint8_t {
  ENV_NONE = 0,     // bu turda yeni bir sey yok
  ENV_SAMPLE,       // yeni gecerli olcum (1 Hz)
  ENV_FAULT_ON,     // 3 ardisik hata / acilista bulunamadi -> SENSOR_FAULT 1
  ENV_FAULT_OFF,    // yeniden baslatma basarili -> SENSOR_FAULT 0
};

bool      envBegin();         // acilista; bulunamazsa false (ariza, sonra 5 s'de bir dener)
EnvResult envService();       // her dongude
bool      envFaulted();
int16_t   envTempCx100();
uint16_t  envRhX100();
