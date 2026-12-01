// =====================================================================
//  MedChain · Node 2 – Erisim Kontrol Dugumu
//  config.h : pinler, sureler, derleme bayraklari, yetkili kart listesi
//  Hedef: ESP32 DevKit V1 (ESP32-WROOM-32), Arduino core 3.x
// =====================================================================
#pragma once
#include <Arduino.h>

// ---------------------------------------------------------------------
// 1) Derleme bayraklari
// ---------------------------------------------------------------------
// Not: CAN (TWAI) bu surumde YOK. Olaylar/alarmlar sadece seri porta
// "[EVT]" / "[ALARM]" satirlari olarak yazilir (access_fsm.cpp: reportEvent /
// reportAlarm). CAN eklenecegi zaman bu iki fonksiyon yeterli.

// BUZZER_ACTIVE 1 -> elinizde sadece AKTIF buzzer varsa. Tonlar yerine
//                    bip desenleri calar.
#define BUZZER_ACTIVE        0

// Faz 2: master kart ile sahada kart ekleme (NVS). Varsayilan KAPALI.
#define MASTER_CARD_ENABLED  0

// 1 -> 5 s'de bir en uzun loop() suresini seri porta yazar (gelistirme icin).
#define LOOP_TIMING_DEBUG    0

// ---------------------------------------------------------------------
// 2) Pin haritasi (README bolum 4 – BAGLAYICI)
// ---------------------------------------------------------------------
// RC522 (VSPI)
constexpr uint8_t PIN_RFID_SS   = 5;
constexpr uint8_t PIN_RFID_SCK  = 18;
constexpr uint8_t PIN_RFID_MOSI = 23;
constexpr uint8_t PIN_RFID_MISO = 19;
constexpr uint8_t PIN_RFID_RST  = 27;

// GPIO17 / GPIO16: MCP2551 TXD / RXD icin ayrildi (CAN henuz yazilmadi)

// LED'ler (220 ohm -> LED -> GND)
constexpr uint8_t PIN_LED_G1 = 25;   // yesil: sistem hazir
constexpr uint8_t PIN_LED_G2 = 26;   // yesil: erisim onay
constexpr uint8_t PIN_LED_R1 = 14;   // kirmizi: kapi acik
constexpr uint8_t PIN_LED_R2 = 33;   // kirmizi: alarm / ret

// Buzzer (100 ohm -> buzzer + ; - -> GND), LEDC
constexpr uint8_t PIN_BUZZER = 4;

// Reed switch -> GND, INPUT_PULLUP. LOW = kapi kapali, HIGH = kapi acik
constexpr uint8_t PIN_REED = 32;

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

// Uygulama ayrintilari (sartnamedeki davranisi degistirmez)
constexpr uint32_t GRANT_BLINK_LAST_MS = 3000;    // G2 pencerenin son 3 s'sinde hizli yanip soner
constexpr uint16_t FAST_BLINK_HALF_MS  = 125;     // 4 Hz yanip sonme (125 acik / 125 kapali)
constexpr uint16_t DENY_FLASH_MS       = 150;     // R2 ret flasi: 150 acik / 150 kapali
constexpr uint8_t  DENY_FLASH_COUNT    = 3;
constexpr uint32_t BOOT_LED_STEP_MS    = 150;     // acilis testi: her LED 150 ms

constexpr uint32_t RFID_POLL_MS        = 50;      // RC522'ye kart sorma araligi
// RC522 dahili zamanlayici yeniden yukleme degeri (1 tik = 25 us).
// Kutuphane varsayilani 1000 (25 ms) -> kart yokken her sorgu loop()'u 25 ms
// bloklar. Kart ISO14443A'da ~0.1 ms icinde cevap verir; 200 tik = 5 ms yeterli.
constexpr uint16_t RC522_TIMER_RELOAD  = 200;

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
// 6) Seri log: "[ZAMAN_ms] [MODUL] mesaj" – 115200 baud
// ---------------------------------------------------------------------
#define LOG(mod, fmt, ...) \
  Serial.printf("[%lu] [" mod "] " fmt "\r\n", (unsigned long)millis(), ##__VA_ARGS__)
