// =====================================================================
//  MedChain · Node 2 – Erisim Kontrol Dugumu (ESP-IDF surumu)
//  ESP32 DevKit V1 (ESP32-WROOM-32) · ESP-IDF v6.1
//
//  Olaylar seri porta [EVT] / [ALARM] olarak yazilir ve CAN_ENABLED 1 ise
//  CAN'e (0x200 / 0x010) gider. 500 ms'de bir 0x302 heartbeat. Node 3'un
//  0x700 PING'ine 0x712 PONG ayri bir gorevde aninda cevaplanir (can_bus.cpp).
//  Ana dongu non-blocking: her tur birkac yuz us surer, sonra 1 tik
//  (CONFIG_FREERTOS_HZ=1000 -> 1 ms) IDLE gorevine birakilir.
// =====================================================================
#include "config.h"
#include "rfid.h"
#include "door.h"
#include "leds.h"
#include "buzzer.h"
#include "access_fsm.h"
#include "can_bus.h"
#include "can_protocol.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/uart.h"
#include "driver/uart_vfs.h"

enum G1Mode : uint8_t { G1_SOLID = 0, G1_ENROLL, G1_CAN_FAULT };
static G1Mode s_g1Mode = G1_SOLID;

// Konsolu TX halka tamponlu UART surucusune al: log yazarken dongu UART'in
// karakter karakter gondermesini beklemesin.
static void consoleInit() {
  if (uart_driver_install(UART_NUM_0, 256, 2048, 0, nullptr, 0) == ESP_OK) {
    uart_vfs_dev_use_driver(UART_NUM_0);
  }
}

// Acilis testi: 4 LED sirayla 150'ser ms + "hazir" melodisi (ayni anda).
// Acilista kisa bekleme serbest.
static void bootSequence() {
  buzzerPlay(SND_BOOT);
  const LedId order[] = { LED_G1, LED_G2, LED_R1, LED_R2 };
  for (LedId id : order) {
    ledOn(id);
    uint32_t t0 = millis();
    while (millis() - t0 < BOOT_LED_STEP_MS) {
      buzzerUpdate();
      ledsUpdate();
      vTaskDelay(1);
    }
    ledOff(id);
  }
  ledsUpdate();
}

// G1 = sistem hazir (sabit). Faz 2 kayit modunda G2 ile birlikte yanip soner.
// CAN sagliksizken (bus-off / error-passive / art arda gonderim hatasi) 1 Hz.
static void updateG1() {
  G1Mode m = fsmEnrollActive() ? G1_ENROLL : (!canHealthy() ? G1_CAN_FAULT : G1_SOLID);
  if (m == s_g1Mode) return;
  s_g1Mode = m;
  switch (m) {
    case G1_ENROLL:    ledBlink(LED_G1, ENROLL_BLINK_HALF_MS, ENROLL_BLINK_HALF_MS); break;
    case G1_CAN_FAULT: ledBlink(LED_G1, CAN_FAULT_BLINK_HALF_MS, CAN_FAULT_BLINK_HALF_MS);
                       LOG("CAN", "CAN sagliksiz -> G1 1 Hz yanip soner"); break;
    default:           ledOn(LED_G1);
                       LOG("CAN", "CAN saglikli -> G1 sabit"); break;
  }
}

// Heartbeat bayraklari (can_bus/README.md 6.4)
static uint8_t hbFlags() {
  uint8_t f = 0;
  if (doorIsOpen())              f |= N2F_DOOR_OPEN;
  if (fsmAlarmActive())          f |= N2F_ALARM;
  if (fsmState() == ST_GRANTED)  f |= N2F_GRANTED;
  if (rfidHasError())            f |= N2F_RFID_FAULT;
  return f;
}

void node2Setup() {
  consoleInit();
  printf("\n");
  LOG("SYS", "MedChain Node 2 - Erisim Kontrol, ESP-IDF (derleme " __DATE__ " " __TIME__ ")");
  LOG("SYS", "Buzzer: %s | Master kart (Faz 2): %s | CAN: %s",
      BUZZER_ACTIVE ? "AKTIF" : "pasif", MASTER_CARD_ENABLED ? "acik" : "kapali",
      !CAN_ENABLED ? "kapali" : (CAN_NO_ACK_TEST ? "NO_ACK test" : "acik (500k)"));

  ledsBegin();
  buzzerBegin();
  doorBegin();
  rfidBegin();
  canBegin();

  bootSequence();

  fsmBegin(doorIsOpen());
  ledOn(LED_G1);
  ledsUpdate();
  LOG("SYS", "Hazir.");
}

void node2Loop() {
#if LOOP_TIMING_DEBUG
  int64_t t0 = esp_timer_get_time();
#endif

  // 0) CAN: alert/bus-off + heartbeat (PONG ayri gorevde, beklemeden)
  canService(hbFlags());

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
  static int64_t maxUs = 0;
  static uint32_t lastReport = 0;
  int64_t dt = esp_timer_get_time() - t0;
  if (dt > maxUs) maxUs = dt;
  if (millis() - lastReport >= 5000) {
    lastReport = millis();
    LOG("SYS", "en uzun dongu: %lld us", (long long)maxUs);
    maxUs = 0;
  }
#endif
}

extern "C" void app_main(void) {
  node2Setup();
  for (;;) {
    node2Loop();
    vTaskDelay(1);   // 1 ms: IDLE gorevi (ve task watchdog) calissin
  }
}
