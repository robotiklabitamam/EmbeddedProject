// =====================================================================
//  MedChain · Node 2 – Erisim Kontrol Dugumu
//  ESP32 DevKit V1 (ESP32-WROOM-32) · Arduino core 3.x
//  Kutuphane: MFRC522 (miguelbalboa / GithubCommunity)
//
//  Bu surumde CAN YOK: olaylar seri porta [EVT] / [ALARM] olarak yazilir.
//  Tamamen non-blocking: loop() icinde delay() yok.
// =====================================================================
#include "config.h"
#include "rfid.h"
#include "door.h"
#include "leds.h"
#include "buzzer.h"
#include "access_fsm.h"

static bool s_g1EnrollMode = false;

// Acilis testi: 4 LED sirayla 150'ser ms + "hazir" melodisi (ayni anda).
// setup() icinde kisa bekleme serbest.
static void bootSequence() {
  buzzerPlay(SND_BOOT);
  const LedId order[] = { LED_G1, LED_G2, LED_R1, LED_R2 };
  for (LedId id : order) {
    ledOn(id);
    uint32_t t0 = millis();
    while (millis() - t0 < BOOT_LED_STEP_MS) {
      buzzerUpdate();
      ledsUpdate();
      delay(1);
    }
    ledOff(id);
  }
  ledsUpdate();
}

// G1 = sistem hazir (sabit). Faz 2 kayit modunda G2 ile birlikte yanip soner.
// (CAN eklenince: CAN sagliksizken 1 Hz yanip sonme buraya eklenecek.)
static void updateG1() {
  bool enroll = fsmEnrollActive();
  if (enroll == s_g1EnrollMode) return;
  s_g1EnrollMode = enroll;
  if (enroll) ledBlink(LED_G1, ENROLL_BLINK_HALF_MS, ENROLL_BLINK_HALF_MS);
  else        ledOn(LED_G1);
}

void setup() {
  Serial.setTxBufferSize(1024);   // log yazarken loop() UART'i beklemesin
  Serial.begin(115200);
  delay(200);
  Serial.println();
  LOG("SYS", "MedChain Node 2 - Erisim Kontrol (derleme " __DATE__ " " __TIME__ ")");
  LOG("SYS", "Buzzer: %s | Master kart (Faz 2): %s | CAN: yok",
      BUZZER_ACTIVE ? "AKTIF" : "pasif", MASTER_CARD_ENABLED ? "acik" : "kapali");

  ledsBegin();
  buzzerBegin();
  doorBegin();
  rfidBegin();

  bootSequence();

  fsmBegin(doorIsOpen());
  ledOn(LED_G1);
  ledsUpdate();
  LOG("SYS", "Hazir.");
}

void loop() {
#if LOOP_TIMING_DEBUG
  uint32_t t0 = micros();
#endif

  // 1) Girisler
  DoorEvent de = doorUpdate();
  if (de != DOOR_EVT_NONE) fsmOnDoor(de == DOOR_EVT_OPENED);

  CardRead card;
  if (rfidPoll(card)) fsmOnCard(card);

  // 2) Zamanlayicilar (onay penceresi, acik unutuldu, siren siniri)
  fsmUpdate();

  // 3) Cikislar
  updateG1();
  buzzerUpdate();
  ledsUpdate();

#if LOOP_TIMING_DEBUG
  static uint32_t maxUs = 0, lastReport = 0;
  uint32_t dt = micros() - t0;
  if (dt > maxUs) maxUs = dt;
  if (millis() - lastReport >= 5000) {
    lastReport = millis();
    LOG("SYS", "en uzun loop(): %lu us", (unsigned long)maxUs);
    maxUs = 0;
  }
#endif
}
