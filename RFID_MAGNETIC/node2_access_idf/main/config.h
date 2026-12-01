// =====================================================================
//  MedChain · Node 2 – Erisim Kontrol Dugumu (ESP-IDF surumu)
//  config.h : pinler, sureler, derleme bayraklari, yetkili kart listesi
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
// CAN_ENABLED 1     -> olaylar/alarmlar CAN'e (0x200 / 0x010), 500 ms'de bir
//                      heartbeat (0x302), Node 3'un PING'ine PONG (0x712).
// CAN_ENABLED 0     -> CAN tamamen kapali, sadece RFID/LED/buzzer testi.
// CAN_NO_ACK_TEST 1 -> TWAI_MODE_NO_ACK: hatta baska dugum yokken gonderim testi.
// Seri porttaki "[EVT]" / "[ALARM]" satirlari her iki modda da yazilir.
#define CAN_ENABLED          1
#define CAN_NO_ACK_TEST      0

// BUZZER_ACTIVE 1 -> elinizde sadece AKTIF buzzer varsa. Tonlar yerine
//                    bip desenleri calar.
#define BUZZER_ACTIVE        0

// Faz 2: master kart ile sahada kart ekleme (NVS). Varsayilan KAPALI.
#define MASTER_CARD_ENABLED  0

// 1 -> 5 s'de bir en uzun loop suresini seri porta yazar (gelistirme icin).
#define LOOP_TIMING_DEBUG    0

// ---------------------------------------------------------------------
// 2) Pin haritasi (README bolum 4 – BAGLAYICI)
// ---------------------------------------------------------------------
// RC522 (VSPI = SPI3_HOST, ESP32'nin dogal IOMUX pinleri)
constexpr gpio_num_t PIN_RFID_SS   = GPIO_NUM_5;
constexpr gpio_num_t PIN_RFID_SCK  = GPIO_NUM_18;
constexpr gpio_num_t PIN_RFID_MOSI = GPIO_NUM_23;
constexpr gpio_num_t PIN_RFID_MISO = GPIO_NUM_19;
constexpr gpio_num_t PIN_RFID_RST  = GPIO_NUM_27;

// CAN: MCP2551 TXD (pin 1) / RXD (pin 4, 1k+2k bolucuden)
constexpr gpio_num_t PIN_CAN_TX = GPIO_NUM_17;
constexpr gpio_num_t PIN_CAN_RX = GPIO_NUM_16;
constexpr uint8_t    NODE_ID    = 2;

// LED'ler (220 ohm -> LED -> GND)
constexpr gpio_num_t PIN_LED_G1 = GPIO_NUM_25;   // yesil: sistem hazir
constexpr gpio_num_t PIN_LED_G2 = GPIO_NUM_26;   // yesil: erisim onay
constexpr gpio_num_t PIN_LED_R1 = GPIO_NUM_14;   // kirmizi: kapi acik
constexpr gpio_num_t PIN_LED_R2 = GPIO_NUM_33;   // kirmizi: alarm / ret

// Buzzer (100 ohm -> buzzer + ; - -> GND), LEDC
constexpr gpio_num_t PIN_BUZZER = GPIO_NUM_4;

// Reed switch -> GND, dahili pull-up. LOW = kapi kapali, HIGH = kapi acik
constexpr gpio_num_t PIN_REED = GPIO_NUM_32;

// ---------------------------------------------------------------------
// 3) Sureler (ms) – README bolum 10
// ---------------------------------------------------------------------
constexpr uint32_t GRANT_WINDOW_MS      = 10000;  // yetkili karttan sonra kapiyi acma penceresi
constexpr uint32_t DOOR_LEFT_OPEN_MS    = 30000;  // kapi acik unutuldu esigi
constexpr uint32_t WARN_INTERVAL_MS     = 5000;   // acik unutuldu uyari bip araligi
constexpr uint32_t SIREN_MAX_MS         = 15000;  // siren en fazla bu kadar calar
constexpr uint32_t CARD_COOLDOWN_MS     = 1500;   // ayni UID tekrar islenmeden once bekleme
constexpr uint32_t DEBOUNCE_MS          = 50;     // reed switch debounce
constexpr uint32_t RFID_HEALTH_CHECK_MS = 5000;   // RC522 VersionReg kontrol periyodu
constexpr uint32_t HEARTBEAT_MS         = 500;    // CAN 0x302
constexpr uint16_t CAN_FAULT_BLINK_HALF_MS = 500; // G1: CAN sagliksizken 1 Hz

// Uygulama ayrintilari (sartnamedeki davranisi degistirmez)
constexpr uint32_t GRANT_BLINK_LAST_MS = 3000;    // G2 pencerenin son 3 s'sinde hizli yanip soner
constexpr uint16_t FAST_BLINK_HALF_MS  = 125;     // 4 Hz yanip sonme (125 acik / 125 kapali)
constexpr uint16_t DENY_FLASH_MS       = 150;     // R2 ret flasi: 150 acik / 150 kapali
constexpr uint8_t  DENY_FLASH_COUNT    = 3;
constexpr uint32_t BOOT_LED_STEP_MS    = 150;     // acilis testi: her LED 150 ms

constexpr uint32_t RFID_POLL_MS        = 50;      // RC522'ye kart sorma araligi
constexpr int      RC522_SPI_HZ        = 4 * 1000 * 1000;   // SPI mode 0, 4 MHz
// RC522 dahili zamanlayici yeniden yukleme degeri (1 tik = 25 us).
// Klasik kutuphane 1000 (25 ms) kullanir -> kart yokken her sorgu dongu'yu
// 25 ms bloklar. Kart ISO14443A'da ~0.1 ms icinde cevap verir; 200 tik = 5 ms.
constexpr uint16_t RC522_TIMER_RELOAD  = 200;
// Cip hic cevap vermezse (SPI kopuk) yazilim tarafindaki ust sinir
constexpr int64_t  RC522_SW_TIMEOUT_US = 10000;

// ---------------------------------------------------------------------
// 4) Yetkili kartlar (README bolum 8)
// ---------------------------------------------------------------------
// Kart okutunca seri monitorde su satir cikar:
//   [RFID] config.h icin: { {0x7A, 0x3F, 0x91, 0xC2}, 4, "Isim" },
// Bu satiri asagidaki listeye yapistirin, "Isim" yerine kisinin adini yazin.
// Listedeki sira (0'dan baslar) kullanici indeksidir (ileride CAN'de
// user_idx olarak gidecek). Liste en fazla 16 kart.
struct AuthorizedCard {
  uint8_t     uid[10];   // 4, 7 veya 10 byte UID (kalan byte'lar 0)
  uint8_t     size;      // UID uzunlugu
  const char* name;
};

constexpr uint8_t MAX_AUTHORIZED_CARDS = 16;

const AuthorizedCard AUTHORIZED_CARDS[] = {
  // Ornek:
  // { {0x7A, 0x3F, 0x91, 0xC2}, 4, "Fatih" },
  // { {0x04, 0xA1, 0x5B, 0x22}, 4, "Hemsire Ayse" },
  { {0x13, 0xC0, 0x4A, 0x06}, 4, "Kart 1" },
};

constexpr uint8_t AUTHORIZED_CARD_COUNT =
    sizeof(AUTHORIZED_CARDS) / sizeof(AuthorizedCard);
static_assert(AUTHORIZED_CARD_COUNT <= MAX_AUTHORIZED_CARDS,
              "AUTHORIZED_CARDS en fazla 16 kart icerebilir");

// ---------------------------------------------------------------------
// 5) (Faz 2) Master kart – sadece MASTER_CARD_ENABLED 1 iken kullanilir
// ---------------------------------------------------------------------
// Master kart okutulunca 10 s kayit modu: G1+G2 birlikte yanip soner, bu
// sirada okutulan kart NVS'e kaydedilir. Kayit modundayken master kart tekrar
// okutulursa NVS listesi temizlenir. NVS kartlari user_idx = 16 + sira alir.
constexpr uint8_t  MASTER_UID[10]   = {0x00, 0x00, 0x00, 0x00};
constexpr uint8_t  MASTER_UID_SIZE  = 4;
constexpr uint32_t MASTER_ENROLL_MS = 10000;
constexpr uint16_t ENROLL_BLINK_HALF_MS = 250;
constexpr uint8_t  NVS_MAX_CARDS    = 16;

// ---------------------------------------------------------------------
// 6) Platform yardimcilari
// ---------------------------------------------------------------------
// Acilistan beri gecen ms (49 gunde bir tasar; tum karsilastirmalar
// "now - t >= sure" seklinde oldugu icin tasma sorun olmaz).
static inline uint32_t millis() {
  return (uint32_t)(esp_timer_get_time() / 1000);
}

// Seri log: "[ZAMAN_ms] [MODUL] mesaj" – 115200 baud (IDF konsolu)
#define LOG(mod, fmt, ...) \
  printf("[%lu] [" mod "] " fmt "\n", (unsigned long)millis(), ##__VA_ARGS__)
