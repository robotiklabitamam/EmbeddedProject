// =====================================================================
//  MedChain · Node 1 – Soguk Dolap Dugumu (ESP-IDF surumu)
//  config.h : pinler, esikler, derleme bayraklari (node1_cold/README.md bolum 8)
//  Hedef: ESP32 DevKit V1 (ESP32-WROOM-32), ESP-IDF v6.1
//  DURUM: donanim henuz kurulmadi. Kod derlenir, mantigi PC mock testinde
//  (sistem/mock_test) denenir; kartta ilk calistirma README bolum 9'a gore.
// =====================================================================
#pragma once
#include <cstdint>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include "driver/gpio.h"
#include "esp_timer.h"

// ---------------------------------------------------------------------
// 1) Derleme bayraklari
// ---------------------------------------------------------------------
#define CAN_ENABLED      1   // 0 -> CAN tamamen kapali (tek basina test, README bolum 9)
#define CAN_NO_ACK_TEST  0   // 1 -> TWAI_MODE_NO_ACK (hatta baska dugum yokken)
#define DEMO_TEMP_RANGE  0   // 1 -> TEMP_MAX_C = 26.0 (elle isitinca alarm)
#define SD_ENABLED       1   // 0 -> SD kart hic denenmez

// ---------------------------------------------------------------------
// 2) Kimlik ve pinler (README bolum 3 – BAGLAYICI)
// ---------------------------------------------------------------------
constexpr uint8_t    NODE_ID    = 1;
constexpr gpio_num_t PIN_SDA    = GPIO_NUM_21;
constexpr gpio_num_t PIN_SCL    = GPIO_NUM_22;
constexpr gpio_num_t PIN_SD_CS  = GPIO_NUM_5;
constexpr gpio_num_t PIN_SD_SCK = GPIO_NUM_18;
constexpr gpio_num_t PIN_SD_MOSI = GPIO_NUM_23;
constexpr gpio_num_t PIN_SD_MISO = GPIO_NUM_19;
constexpr gpio_num_t PIN_LED    = GPIO_NUM_25;
constexpr gpio_num_t PIN_CAN_TX = GPIO_NUM_17;
constexpr gpio_num_t PIN_CAN_RX = GPIO_NUM_16;

// BME280 ~30 cm kabloyla kutunun icinde: I2C 100 kHz
constexpr uint32_t I2C_FREQ_HZ    = 100000;
constexpr int      I2C_TIMEOUT_MS = 50;
constexpr uint8_t  BME280_ADDR_1  = 0x76;
constexpr uint8_t  BME280_ADDR_2  = 0x77;

// ---------------------------------------------------------------------
// 3) Sicaklik alarmi (README bolum 4)
// ---------------------------------------------------------------------
constexpr float TEMP_MIN_C  = 2.0f;
#if DEMO_TEMP_RANGE
constexpr float TEMP_MAX_C  = 26.0f;
#else
constexpr float TEMP_MAX_C  = 8.0f;
#endif
constexpr float TEMP_HYST_C = 0.5f;

// ---------------------------------------------------------------------
// 4) Zamanlama
// ---------------------------------------------------------------------
constexpr uint32_t TELEMETRY_MS    = 1000;    // olcum + 0x100 + SD satiri
constexpr uint32_t HEARTBEAT_MS    = 500;     // 0x301
constexpr uint32_t ALARM_REPEAT_MS = 10000;   // aktif alarm 10 s'de bir tekrar
constexpr uint32_t SENSOR_RETRY_MS = 5000;    // arizali BME280'i yeniden baslatma
constexpr uint8_t  ENV_FAIL_LIMIT  = 3;       // 3 ardisik okuma hatasi = SENSOR_FAULT
constexpr uint32_t SD_RETRY_MS     = 30000;   // SD hatasinda yeniden deneme
constexpr uint8_t  SD_FLUSH_EVERY  = 10;      // 10 satirda bir flush + fsync

// ---------------------------------------------------------------------
// 5) Platform yardimcilari
// ---------------------------------------------------------------------
static inline uint32_t millis() { return (uint32_t)(esp_timer_get_time() / 1000); }

#define LOG(mod, fmt, ...) \
  printf("[%lu] [" mod "] " fmt "\n", (unsigned long)millis(), ##__VA_ARGS__)
