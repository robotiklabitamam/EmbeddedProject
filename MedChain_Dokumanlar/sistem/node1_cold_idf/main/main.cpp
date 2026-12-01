// =====================================================================
//  MedChain · Node 1 – Soguk Dolap Dugumu (ESP-IDF v6.1, ESP32 DevKit V1)
//
//  1 Hz: BME280 olcumu -> CAN 0x100 + SD kart satiri
//  2–8 °C disi (histerezis 0.5): CAN 0x010 TEMP_HIGH / TEMP_LOW, aktifken
//  10 s'de bir tekrar. BME280 3 ardisik hata: SENSOR_FAULT (0x0F).
//  500 ms: 0x301 heartbeat. 0x700 PING -> 0x711 PONG (can_bus.cpp, ayri gorev).
//  Alarm mantigi ortak temp_alarm.h'tadir (PC mock testinde de ayni kod).
// =====================================================================
#include "config.h"
#include "i2c_bus.h"
#include "env.h"
#include "sdlog.h"
#include "can_bus.h"
#include "led.h"
#include "can_protocol.h"
#include "temp_alarm.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/uart.h"
#include "driver/uart_vfs.h"

static TempAlarm s_ta;
static uint32_t  s_lastRepeat = 0;

static void consoleInit() {
  if (uart_driver_install(UART_NUM_0, 256, 2048, 0, nullptr, 0) == ESP_OK)
    uart_vfs_dev_use_driver(UART_NUM_0);
}

static void tempText(int16_t t, char* b, size_t n) {
  int a = t < 0 ? -t : t;
  snprintf(b, n, "%s%d.%02d", t < 0 ? "-" : "", a / 100, a % 100);
}

static void alarm(uint8_t code, bool active) {
  char t[12];
  tempText(envTempCx100(), t, sizeof(t));
  LOG("ALM", "%s active=%d T=%sC", canAlarmName(code), active ? 1 : 0, t);
  canSendAlarm(code, active, envTempCx100());
}

static uint8_t flags() {
  uint8_t f = 0;
  if (s_ta.high || s_ta.low) f |= N1F_TEMP_ALARM;
  if (sdlogFaulted())        f |= N1F_SD_FAULT;
  if (envFaulted())          f |= N1F_SENSOR_FAULT;
  return f;
}

static void onSample() {
  int16_t  t  = envTempCx100();
  uint16_t rh = envRhX100();
  uint8_t ch = tempAlarmUpdate(s_ta, t / 100.0f, TEMP_MIN_C, TEMP_MAX_C, TEMP_HYST_C);
  uint32_t now = millis();
  if (ch & TA_HIGH_ON)  { alarm(CAN_ALM_TEMP_HIGH, true);  s_lastRepeat = now; }
  if (ch & TA_HIGH_OFF) alarm(CAN_ALM_TEMP_HIGH, false);
  if (ch & TA_LOW_ON)   { alarm(CAN_ALM_TEMP_LOW, true);   s_lastRepeat = now; }
  if (ch & TA_LOW_OFF)  alarm(CAN_ALM_TEMP_LOW, false);
  // Aktif alarm 10 s'de bir tekrar (Node 3 yeni acildiysa / ilk mesaj kaybolduysa)
  if ((s_ta.high || s_ta.low) && !(ch & (TA_HIGH_ON | TA_LOW_ON)) &&
      now - s_lastRepeat >= ALARM_REPEAT_MS) {
    s_lastRepeat = now;
    canSendAlarm(s_ta.high ? CAN_ALM_TEMP_HIGH : CAN_ALM_TEMP_LOW, true, t);
  }
  uint8_t seq = canSendEnv(t, rh, flags());
  sdlogWrite(now, t, rh, s_ta.high || s_ta.low, canHealthy(), seq);
  char tt[12];
  tempText(t, tt, sizeof(tt));
  LOG("ENV", "T=%sC RH=%u.%u%%", tt, (rh + 5) / 100, ((rh + 5) / 10) % 10);
}

extern "C" void app_main(void) {
  consoleInit();
  printf("\n");
  LOG("SYS", "MedChain Node 1 - Soguk Dolap, ESP-IDF (derleme " __DATE__ " " __TIME__ ")");
  LOG("SYS", "CAN=%d NO_ACK=%d SD=%d DEMO_TEMP_RANGE=%d (alarm %d.%d-%d.%d C)", CAN_ENABLED,
      CAN_NO_ACK_TEST, SD_ENABLED, DEMO_TEMP_RANGE, (int)TEMP_MIN_C, (int)(TEMP_MIN_C * 10) % 10,
      (int)TEMP_MAX_C, (int)(TEMP_MAX_C * 10) % 10);

  ledBegin();
  if (i2cBusBegin()) i2cBusScan();
  bool envOk = envBegin();
  sdlogBegin();
  canBegin();
  if (!envOk) alarm(CAN_ALM_SENSOR_FAULT, true);
  LOG("SYS", "Hazir.");

  for (;;) {
    canService(flags());
    switch (envService()) {
      case ENV_SAMPLE:    onSample(); break;
      case ENV_FAULT_ON:  alarm(CAN_ALM_SENSOR_FAULT, true); break;
      case ENV_FAULT_OFF: alarm(CAN_ALM_SENSOR_FAULT, false); break;
      default: break;
    }
    if (s_ta.high || s_ta.low) ledSetMode(LED_TEMP_ALARM);
    else if (envFaulted())     ledSetMode(LED_SENSOR_FAULT);
    else if (sdlogFaulted())   ledSetMode(LED_SD_FAULT);
    else                       ledSetMode(LED_NORMAL);
    ledUpdate();
    vTaskDelay(1);
  }
}
