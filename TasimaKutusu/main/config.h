// =====================================================================
//  MedChain · Node 4 – Tasima Kutusu Dugumu (ESP-IDF surumu)
//  config.h : pinler, esikler, derleme bayraklari
//  Hedef: ESP32 DevKit V1 (ESP32-WROOM-32), ESP-IDF v6.1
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
// 1 -> olay satirlari yerine Serial Plotter formati (100 Hz):
//      "mag:1.02,impact:2.50,freefall:0.35"   (README bolum 5.5 / 8)
#define PLOTTER_MODE         0

// 1 -> TEMP_MAX_C = 26.0 (oda sicakliginda elle isitinca alarm, demo icin)
#define DEMO_TEMP_RANGE      0

// Faz 2 (README bolum 12): deep sleep + MPU6050 hareket kesmesi. KAPALI.
#define DEEP_SLEEP_ENABLED   0

// 1 -> ESP-NOW ile Node 3'e gonderir (espnow_tx.cpp)
// 0 -> radyo hic acilmaz, her paket seri porta tek satir ozet (transport_stub.cpp)
#define ESPNOW_ENABLED       1

// Bu surumde ESP-NOW sifreleme YOK (esp_now/README.md bolum 9, opsiyonel)
#define ESPNOW_ENCRYPT       0

// 1 -> her telemetri paketi de seri porta yazilir (stub: ozet, ESP-NOW: SUCCESS/FAIL)
//      (0 -> sadece olaylar; ESP-NOW'da telemetri FAIL'leri 5 s'de bir ozetlenir)
#define TX_STUB_LOG_TELEMETRY 1

#if ESPNOW_ENCRYPT
#error "ESP-NOW sifreleme bu surumde yazilmadi. ESPNOW_ENCRYPT 0 kalmali."
#endif

#if DEEP_SLEEP_ENABLED
#error "Faz 2 (deep sleep) henuz yazilmadi. DEEP_SLEEP_ENABLED 0 kalmali."
#endif

// ---------------------------------------------------------------------
// 2) Kimlik ve pin haritasi (README bolum 4 – BAGLAYICI)
// ---------------------------------------------------------------------
constexpr uint8_t    NODE_ID     = 4;
constexpr gpio_num_t PIN_SDA     = GPIO_NUM_21;
constexpr gpio_num_t PIN_SCL     = GPIO_NUM_22;
constexpr gpio_num_t PIN_IMU_INT = GPIO_NUM_27;   // sadece Faz 2
constexpr gpio_num_t PIN_LED     = GPIO_NUM_2;    // dahili mavi LED

constexpr uint32_t I2C_FREQ_HZ   = 400000;

// ---------------------------------------------------------------------
// ESP-NOW (esp_now/README.md) – kanal ESPNOW_CHANNEL = 6 espnow_protocol.h'ta
// ---------------------------------------------------------------------
// Node 3 acilista seri porta yazar:
//   [ESPNOW] STA MAC: 24:6F:28:AA:BB:CC  (Node 4 config.h -> GATEWAY_MAC)
// STUB: hepsi 0 birakilirsa OTOMATIK mod -> broadcast ile baslar, Node 3'un
// ilk PING'inden MAC'i ogrenir ve unicast'e gecer (seri porta da yazar).
static const uint8_t GATEWAY_MAC[6] = {0x00, 0x00, 0x00, 0x00, 0x00, 0x00};   // STUB
constexpr uint8_t  EVENT_RETRY     = 3;     // FAIL -> en fazla 3 tekrar
constexpr uint32_t EVENT_RETRY_MS  = 50;    // tekrarlar arasi
constexpr uint8_t  EVENT_QUEUE_LEN = 10;    // baglanti yokken bekleyen olay sayisi

// I2C adresleri (README bolum 3)
constexpr uint8_t MPU6050_ADDR    = 0x68;   // AD0 = GND
constexpr uint8_t BME280_ADDR_1   = 0x76;   // SDO = GND (once bu denenir)
constexpr uint8_t BME280_ADDR_2   = 0x77;   // SDO = VDDIO

// ---------------------------------------------------------------------
// 3) Darbe / dusme esikleri (README bolum 5 / 10)
// ---------------------------------------------------------------------
constexpr uint32_t IMU_RATE_HZ     = 500;
constexpr float    FREEFALL_G      = 0.35f;
constexpr uint32_t FREEFALL_MIN_MS = 80;
constexpr float    IMPACT_G        = 2.5f;
constexpr float    SEV2_G          = 5.0f;
constexpr float    SEV3_G          = 10.0f;
constexpr uint32_t PEAK_WINDOW_MS  = 30;
constexpr uint32_t DROP_LINK_MS    = 300;
constexpr uint32_t LOCKOUT_MS      = 1000;
constexpr uint32_t STILL_MS        = 500;

// Durgunluk (README bolum 5.3)
constexpr float    STILL_MIN_G     = 0.9f;
constexpr float    STILL_MAX_G     = 1.1f;
constexpr float    STILL_GYRO_DPS  = 20.0f;

// Ters donme (README bolum 5.2/8): up · a < -0.5 g -> ters.
// Duzeltme icin up · a > +0.5 g istenir (yan yatmis kutu durumu degistirmez).
constexpr float    FLIP_DOT_G      = -0.5f;
constexpr float    UNFLIP_DOT_G    = 0.5f;

// Doyum (README bolum 5.2 madde 6)
constexpr float    SATURATION_G    = 15.9f;

// Kalibrasyon (README bolum 5.4)
constexpr uint32_t CALIB_MS        = 2000;
constexpr uint8_t  CALIB_TRIES     = 3;
// Ek kriter: kalibrasyon boyunca |a|'nin standart sapmasi bu degerin altinda
// olmali. Elde sallanan kutu ortalamada ~1 g verebilir; bunu yakalar.
constexpr float    CALIB_MAX_STD_G = 0.05f;

// Klon MPU6050 (WHO_AM_I 0x70 vb.) Z ekseninde ~+0.34 g sabit kayma (offset)
// yapabiliyor: duz dururken 1.34 g, ters dururken 0.66 g okur.
// 1 -> kalibrasyonda kayma, yercekimi yonunde olculur ve her ornekten cikarilir:
//        kayma = ortalama - 1 g * birim(ortalama)
//      (kayma yercekimiyle ayni eksende oldugu icin kutu ters dururken
//      kalibre edilse de dogru bulunur). Kabul araligi CALIB_RAW_MIN_G..MAX_G.
// 0 -> sartnamedeki gibi sadece 0.9–1.1 g kabul edilir, duzeltme yok.
#define ACCEL_AUTO_OFFSET    1
constexpr float    CALIB_RAW_MIN_G = 0.5f;
constexpr float    CALIB_RAW_MAX_G = 1.5f;

// ---------------------------------------------------------------------
// 4) Sicaklik (README bolum 6)
// ---------------------------------------------------------------------
constexpr float TEMP_MIN_C  = 2.0f;
#if DEMO_TEMP_RANGE
constexpr float TEMP_MAX_C  = 26.0f;
#else
constexpr float TEMP_MAX_C  = 8.0f;
#endif
constexpr float TEMP_HYST_C = 0.5f;

constexpr uint32_t ENV_PERIOD_MS = 1000;   // BME280 1 Hz okunur

// ---------------------------------------------------------------------
// 5) Zamanlama
// ---------------------------------------------------------------------
constexpr uint32_t TELEMETRY_MS        = 1000;
constexpr uint32_t SENSOR_RETRY_MS     = 5000;   // arizali sensoru yeniden baslatma
constexpr uint32_t IMU_HEALTH_MS       = 1000;   // MPU6050 konfig register kontrolu
constexpr uint8_t  IMU_FAIL_LIMIT      = 5;      // art arda bu kadar okuma hatasi = ariza
constexpr uint8_t  ENV_FAIL_LIMIT      = 2;
constexpr uint32_t PLOTTER_PERIOD_MS   = 10;     // 100 Hz
// transport_send false -> en fazla 2 senkron tekrar. (ESP-NOW modunda olaylar
// kuyruga alindigi icin transport_send zaten true doner; asil tekrar mantigi
// espnow_tx.cpp'de EVENT_RETRY / EVENT_RETRY_MS ile.)
constexpr uint8_t  TX_EVENT_RETRIES    = 2;
// Kisa tutma! Zaman asiminda IDF surucusu islemi yarida birakir; cok kisa
// deger (5 ms) kablo temassizliginda surucude cokmeye yol aciyordu.
constexpr int      I2C_TIMEOUT_MS      = 50;

// ---------------------------------------------------------------------
// 6) Platform yardimcilari
// ---------------------------------------------------------------------
static inline uint32_t millis() {
  return (uint32_t)(esp_timer_get_time() / 1000);
}

// PLOTTER_MODE'da setup bittikten sonra olay/bilgi satirlari susturulur,
// boylece Serial Plotter sadece sayi satirlarini gorur.
inline bool g_logQuiet = false;

// Seri log: "[ZAMAN_ms] [MODUL] mesaj" – 115200 baud
#define LOG(mod, fmt, ...)                                                   \
  do {                                                                       \
    if (!g_logQuiet)                                                         \
      printf("[%lu] [" mod "] " fmt "\n", (unsigned long)millis(), ##__VA_ARGS__); \
  } while (0)
