// rfid.cpp – RC522 (MFRC522) surucusu ustunde non-blocking okuma katmani
#include "rfid.h"
#include "config.h"
#include <SPI.h>
#include <MFRC522.h>

static MFRC522 mfrc(PIN_RFID_SS, PIN_RFID_RST);

static bool     s_error       = false;
static bool     s_cfgCheck    = true;   // ayar kaybi kontrolu bu modulde calisiyor mu
static uint8_t  s_version     = 0;
static uint32_t s_lastPollMs  = 0;
static uint32_t s_lastHealthMs = 0;

static uint8_t  s_lastUid[10];
static uint8_t  s_lastSize   = 0;
static uint32_t s_lastSeenMs = 0;

static bool versionOk(uint8_t v) { return v != 0x00 && v != 0xFF; }

static const char* versionName(uint8_t v) {
  switch (v) {
    case 0x91: return "orijinal MFRC522 v1.0";
    case 0x92: return "orijinal MFRC522 v2.0";
    case 0x88: case 0x12: case 0xB2: return "klon, genelde calisir";
    case 0x00: case 0xFF: return "BAGLANTI HATASI";
    default:   return "bilinmeyen, klon olabilir";
  }
}

// PCD_Init() zamanlayiciyi 25 ms'ye kurar; kart yokken her sorgu bu kadar
// bloklar. Kisaltip loop()'u birkac ms'nin altinda tutuyoruz.
static void applyTimerReload() {
  mfrc.PCD_WriteRegister(MFRC522::TReloadRegH, (RC522_TIMER_RELOAD >> 8) & 0xFF);
  mfrc.PCD_WriteRegister(MFRC522::TReloadRegL, RC522_TIMER_RELOAD & 0xFF);
}

// Cip kendiliginden resetlenirse (gerilim dususu / ESD) VersionReg dogru
// doner ama ayarlar sifirlanir ve kart okunmaz. Bunu da yakaliyoruz.
static bool configLooksRight() {
  uint8_t tmode  = mfrc.PCD_ReadRegister(MFRC522::TModeReg);
  uint8_t reload = mfrc.PCD_ReadRegister(MFRC522::TReloadRegL);
  uint8_t txc    = mfrc.PCD_ReadRegister(MFRC522::TxControlReg);
  return (tmode & 0x80) && reload == (RC522_TIMER_RELOAD & 0xFF) && (txc & 0x03) == 0x03;
}

static void chipInit() {
  mfrc.PCD_Init();          // anteni de acar
  applyTimerReload();
  s_version = mfrc.PCD_ReadRegister(MFRC522::VersionReg);
  s_error   = !versionOk(s_version);
}

static void healthCheck() {
  uint8_t v = mfrc.PCD_ReadRegister(MFRC522::VersionReg);
  bool verOk = versionOk(v);
  bool cfgOk = !verOk || !s_cfgCheck || configLooksRight();

  if (verOk && cfgOk) {
    if (s_error) {
      LOG("RFID", "RC522 tekrar yanit veriyor (version 0x%02X)", v);
      s_error = false;
    }
    return;
  }

  if (!verOk) {
    LOG("RFID", "SAGLIK: VersionReg=0x%02X -> RC522 yanit vermiyor, PCD_Init() ile yeniden baslatiliyor", v);
  } else {
    LOG("RFID", "SAGLIK: RC522 ayarlari kaybolmus (kendiliginden reset?), PCD_Init() ile yeniden baslatiliyor");
  }
  chipInit();
  LOG("RFID", "Yeniden baslatma sonrasi version: 0x%02X (%s)%s", s_version,
      versionName(s_version), s_error ? " -> HALA HATALI" : "");
}

void rfidBegin() {
  SPI.begin(PIN_RFID_SCK, PIN_RFID_MISO, PIN_RFID_MOSI);
  chipInit();
  LOG("RFID", "RC522 version: 0x%02X (%s)", s_version, versionName(s_version));

  if (s_error) {
    LOG("RFID", "HATA: RC522 bulunamadi! 3V3 / GND / SPI kablolarini kontrol edin. %lu ms'de bir tekrar denenecek.",
        (unsigned long)RFID_HEALTH_CHECK_MS);
  } else if (!configLooksRight()) {
    // Bazi klonlarda register geri okumasi farkli olabilir; boyle bir modulu
    // her 5 s'de bosuna resetlememek icin ayar kontrolunu kapatiyoruz.
    s_cfgCheck = false;
    LOG("RFID", "Uyari: register geri okumasi beklenenden farkli, ayar kaybi kontrolu kapatildi");
  }

  s_lastHealthMs = s_lastPollMs = millis();
}

bool rfidPoll(CardRead& out) {
  uint32_t now = millis();

  if (now - s_lastHealthMs >= RFID_HEALTH_CHECK_MS) {
    s_lastHealthMs = now;
    healthCheck();
  }
  if (s_error) return false;

  if (now - s_lastPollMs < RFID_POLL_MS) return false;
  s_lastPollMs = now;

  if (!mfrc.PICC_IsNewCardPresent()) return false;

  bool ok = mfrc.PICC_ReadCardSerial();
  CardRead c{};
  if (ok) {
    c.size = mfrc.uid.size;
    if (c.size > sizeof(c.uid)) c.size = sizeof(c.uid);
    memcpy(c.uid, mfrc.uid.uidByte, c.size);
  }
  // Her okumadan sonra (bolum 5.3)
  mfrc.PICC_HaltA();
  mfrc.PCD_StopCrypto1();

  if (!ok || (c.size != 4 && c.size != 7 && c.size != 10)) return false;

  // Cooldown: ayni kart okuyucuda durursa tekrar tekrar islenmesin.
  // Kart okuyucuda kaldikca sure tazelenir.
  now = millis();
  if (c.size == s_lastSize && memcmp(c.uid, s_lastUid, c.size) == 0 &&
      now - s_lastSeenMs < CARD_COOLDOWN_MS) {
    s_lastSeenMs = now;
    return false;
  }
  memcpy(s_lastUid, c.uid, c.size);
  s_lastSize   = c.size;
  s_lastSeenMs = now;

  out = c;
  return true;
}

bool    rfidHasError() { return s_error; }
uint8_t rfidVersion()  { return s_version; }

void rfidFormatUid(const uint8_t* uid, uint8_t size, char* buf, size_t len) {
  size_t pos = 0;
  if (len) buf[0] = '\0';
  for (uint8_t i = 0; i < size && pos + 3 < len; i++) {
    pos += snprintf(buf + pos, len - pos, i ? " %02X" : "%02X", uid[i]);
  }
}
