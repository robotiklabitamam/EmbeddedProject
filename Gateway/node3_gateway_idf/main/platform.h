// platform.h – ESP-IDF'e ozel yardimcilar ve pin haritasi (README bolum 2)
#pragma once
#include <cstdint>
#include <cstdio>
#include "driver/gpio.h"
#include "esp_timer.h"

constexpr gpio_num_t PIN_CAN_TX = GPIO_NUM_17;
constexpr gpio_num_t PIN_CAN_RX = GPIO_NUM_16;
constexpr gpio_num_t PIN_SDA    = GPIO_NUM_21;
constexpr gpio_num_t PIN_SCL    = GPIO_NUM_22;
constexpr gpio_num_t PIN_LED    = GPIO_NUM_2;
constexpr uint8_t    OLED_ADDR  = 0x3C;
constexpr uint32_t   OLED_I2C_HZ = 400000;

static inline uint32_t millis() { return (uint32_t)(esp_timer_get_time() / 1000); }
static inline uint32_t micros32() { return (uint32_t)esp_timer_get_time(); }

// Seri log: "[ZAMAN_ms] [MODUL] mesaj" – 115200 baud
#define LOG(mod, fmt, ...) \
  printf("[%lu] [" mod "] " fmt "\n", (unsigned long)millis(), ##__VA_ARGS__)
