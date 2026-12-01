// =====================================================================
//  MedChain · Node 4 – Tasima Kutusu Dugumu (Darbe ve Sicaklik Tespiti)
//  ESP32 DevKit V1 (ESP32-WROOM-32) · ESP-IDF v6.1
//
//  Tum cikis transport_send() (transport.h) uzerinden: ESPNOW_ENABLED 1 ise
//  espnow_tx.cpp Node 3'e gonderir (tekrar, kuyruk, PONG), 0 ise
//  transport_stub.cpp her paketi seri porta ozetler.
//  Ana dongu non-blocking: her tur birkac yuz us surer, sonra 1 tik
//  (CONFIG_FREERTOS_HZ=1000 -> 1 ms) IDLE gorevine birakilir.
//  IMU 2 ms'de bir (500 Hz) okunur. Tek bekleme: acilistaki kalibrasyon.
// =====================================================================
#include "config.h"
#include "i2c_bus.h"
#include "imu.h"
#include "impact.h"
#include "env.h"
#include "led.h"
#include "report.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/uart.h"
#include "driver/uart_vfs.h"

// Konsolu TX halka tamponlu UART surucusune al: log/plotter yazarken dongu
// UART'in karakter karakter gondermesini beklemesin (500 Hz ornekleme bozulmasin).
static void consoleInit() {
  if (uart_driver_install(UART_NUM_0, 256, 4096, 0, nullptr, 0) == ESP_OK) {
    uart_vfs_dev_use_driver(UART_NUM_0);
  }
}

// Periyodik zamanlayici: geride kalirsa birikmis turlari atlar
static bool periodDue(uint32_t now, uint32_t* last, uint32_t period) {
  if (now - *last < period) return false;
  *last += period;
  if (now - *last >= period) *last = now;
  return true;
}

static void node4Setup() {
  consoleInit();
  printf("\n");
  LOG("SYS", "MedChain Node 4 - Tasima Kutusu, ESP-IDF (derleme " __DATE__ " " __TIME__ ")");
  LOG("SYS", "PLOTTER_MODE=%d DEMO_TEMP_RANGE=%d DEEP_SLEEP=%d | ESP-NOW: %s",
      PLOTTER_MODE, DEMO_TEMP_RANGE, DEEP_SLEEP_ENABLED, ESPNOW_ENABLED ? "acik" : "kapali (stub)");

  ledBegin();
  transportBegin();   // radyo + ESP-NOW (kalibrasyondan once: ~100 ms)

  if (i2cBusBegin()) i2cBusScan();

  bool imuOk = imuBegin();
  envBegin();

  Vec3 up = {0.0f, 0.0f, 1.0f};
  bool upValid = false;
  if (imuOk) {
    ledSetMode(LEDM_CALIB);                 // 10 Hz yanip soner
    imuCalibrate(&up);                      // basarisizsa +Z
    upValid = true;
    ledSetMode(LEDM_SOLID);                 // bitince 1 s sabit
    uint32_t t0 = millis();
    while (millis() - t0 < 1000) {
      ledUpdate();
      vTaskDelay(1);
    }
  }
  impactBegin(up, upValid);
  ledSetMode(LEDM_NORMAL);

  LOG("SYS", "Hazir. Esikler: freefall<%d mg >=%lu ms, impact>%d mg, link %lu ms, lockout %lu ms",
      (int)(FREEFALL_G * 1000), (unsigned long)FREEFALL_MIN_MS, (int)(IMPACT_G * 1000),
      (unsigned long)DROP_LINK_MS, (unsigned long)LOCKOUT_MS);
#if PLOTTER_MODE
  LOG("SYS", "PLOTTER_MODE: bundan sonra sadece 'mag:..,impact:..,freefall:..' satirlari");
  g_logQuiet = true;
#endif
}

extern "C" void app_main(void) {
  node4Setup();

  uint32_t lastTel  = millis();
  uint16_t telMaxMg = 0;      // son telemetri periyodundaki en yuksek |a|
#if PLOTTER_MODE
  uint32_t lastPlot = millis();
  float    plotMax  = 0.0f;   // son 10 ms'deki en yuksek |a|
#endif

  for (;;) {
    transportService();   // ilk is: PING -> PONG, gonderim sonuclari, olay tekrarlari

    if (imuTakeRecovered()) impactReset();

    ImuSample s;
    if (imuService(&s)) {
      impactProcess(s);
      uint32_t mg = (uint32_t)(s.mag * 1000.0f + 0.5f);
      if (mg > 0xFFFF) mg = 0xFFFF;
      if (mg > telMaxMg) telMaxMg = (uint16_t)mg;
#if PLOTTER_MODE
      if (s.mag > plotMax) plotMax = s.mag;
#endif
    }

    envService();

    uint32_t now = millis();
    if (periodDue(now, &lastTel, TELEMETRY_MS)) {
      reportTelemetry(telMaxMg);
      telMaxMg = 0;
    }

#if PLOTTER_MODE
    if (periodDue(now, &lastPlot, PLOTTER_PERIOD_MS)) {
      unsigned m = (unsigned)(plotMax * 100.0f + 0.5f);
      printf("mag:%u.%02u,impact:%d.%02d,freefall:%d.%02d\n", m / 100, m % 100,
             (int)IMPACT_G, (int)(IMPACT_G * 100 + 0.5f) % 100,
             (int)FREEFALL_G, (int)(FREEFALL_G * 100 + 0.5f) % 100);
      plotMax = 0.0f;
    }
#endif

    // LED arka plani: ariza > sicaklik alarmi > canlilik
    if (imuFaulted() || envFaulted()) ledSetMode(LEDM_FAULT);
    else if (envTempAlarm())          ledSetMode(LEDM_TEMP_ALARM);
    else                              ledSetMode(LEDM_NORMAL);
    ledUpdate();

    vTaskDelay(1);
  }
}
