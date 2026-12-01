// access_fsm.cpp – README bolum 5.2'deki gecis tablosunun birebir uygulamasi
#include "access_fsm.h"
#include "config.h"
#include "leds.h"
#include "buzzer.h"
#include "can_bus.h"
#if MASTER_CARD_ENABLED
#include "nvs_flash.h"
#include "nvs.h"
#endif

// Aktif oturum: GRANTED / DOOR_OPEN_AUTH durumundaki kart
struct Session {
  CardRead    card;
  uint8_t     idx;
  const char* name;
};

static AccessState s_state          = ST_IDLE;
static bool        s_doorOpen       = false;
static Session     s_sess           = {};
static uint32_t    s_grantStart     = 0;
static bool        s_grantBlinking  = false;
static uint32_t    s_doorOpenSince  = 0;
static bool        s_leftOpenActive = false;
static uint32_t    s_nextWarnMs     = 0;
static bool        s_sirenOn        = false;
static uint32_t    s_sirenStart     = 0;

// ---------------------------------------------------------------------
// Yardimcilar
// ---------------------------------------------------------------------
const char* fsmStateName(AccessState s) {
  switch (s) {
    case ST_IDLE:           return "IDLE";
    case ST_GRANTED:        return "GRANTED";
    case ST_DOOR_OPEN_AUTH: return "DOOR_OPEN_AUTH";
    case ST_ALARM:          return "ALARM";
    default:                return "?";
  }
}

static const char* eventName(AccessEvent e) {
  switch (e) {
    case EVT_CARD_OK:          return "CARD_OK";
    case EVT_CARD_DENIED:      return "CARD_DENIED";
    case EVT_DOOR_OPEN_AUTH:   return "DOOR_OPEN_AUTH";
    case EVT_DOOR_CLOSED:      return "DOOR_CLOSED";
    case EVT_GRANT_TIMEOUT:    return "GRANT_TIMEOUT";
    case EVT_DOOR_OPEN_FORCED: return "DOOR_OPEN_FORCED";
    case EVT_ALARM_ACK:        return "ALARM_ACK";
    default:                   return "?";
  }
}

static const char* alarmName(AlarmCode a) {
  switch (a) {
    case ALARM_UNKNOWN_CARD:   return "UNKNOWN_CARD";
    case ALARM_FORCED_OPEN:    return "FORCED_OPEN";
    case ALARM_DOOR_LEFT_OPEN: return "DOOR_LEFT_OPEN";
    default:                   return "?";
  }
}

static void setState(AccessState ns, const char* why) {
  LOG("FSM", "%s -> %s (%s)", fsmStateName(s_state), fsmStateName(ns), why);
  s_state = ns;
}

// Kart UID'sinin ilk 4 byte'i (CAN cercevesine sigan kismi), kart yoksa 0
static void uid4(const CardRead* card, uint8_t out[4]) {
  memset(out, 0, 4);
  if (card) memcpy(out, card->uid, card->size < 4 ? card->size : 4);
}

// Olay bildirimi: seri port + CAN 0x200
static void reportEvent(AccessEvent ev, const CardRead* card, uint8_t idx) {
  char uid[32] = "-";
  if (card) rfidFormatUid(card->uid, card->size, uid, sizeof(uid));
  LOG("EVT", "%s  uid=%s  user=%d  kapi=%s", eventName(ev), uid,
      idx == USER_IDX_UNKNOWN ? -1 : (int)idx, s_doorOpen ? "acik" : "kapali");
  uint8_t u[4];
  uid4(card, u);
  canSendAccess(ev, u, idx, s_doorOpen);
}

// Alarm bildirimi: seri port + CAN 0x010
static void reportAlarm(AlarmCode code, bool active, const CardRead* card) {
  char uid[32] = "-";
  if (card) rfidFormatUid(card->uid, card->size, uid, sizeof(uid));
  LOG("ALARM", "%s  active=%d  uid=%s", alarmName(code), active ? 1 : 0, uid);
  uint8_t u[4];
  uid4(card, u);
  canSendAlarm(code, active, u);
}

static bool sameUid(const CardRead& c, const uint8_t* uid, uint8_t size) {
  return c.size == size && memcmp(c.uid, uid, size) == 0;
}

// ---------------------------------------------------------------------
// (Faz 2) Master kart + NVS – MASTER_CARD_ENABLED 1 iken derlenir
// ---------------------------------------------------------------------
#if MASTER_CARD_ENABLED
struct NvsCard {
  uint8_t uid[10];
  uint8_t size;
};
static NvsCard     s_nvs[NVS_MAX_CARDS];
static uint8_t     s_nvsCount    = 0;
static bool        s_enroll      = false;
static uint32_t    s_enrollStart = 0;
static const char* NVS_NAMESPACE = "node2";
static const char* NVS_KEY       = "cards";

static void nvsLoad() {
  s_nvsCount = 0;
  esp_err_t e = nvs_flash_init();
  if (e == ESP_ERR_NVS_NO_FREE_PAGES || e == ESP_ERR_NVS_NEW_VERSION_FOUND) {
    nvs_flash_erase();
    e = nvs_flash_init();
  }
  if (e != ESP_OK) {
    LOG("NVS", "HATA: nvs_flash_init: %s", esp_err_to_name(e));
    return;
  }
  nvs_handle_t h;
  if (nvs_open(NVS_NAMESPACE, NVS_READONLY, &h) != ESP_OK) return;   // henuz kayit yok
  size_t len = sizeof(s_nvs);
  if (nvs_get_blob(h, NVS_KEY, s_nvs, &len) == ESP_OK && len % sizeof(NvsCard) == 0) {
    s_nvsCount = len / sizeof(NvsCard);
  }
  nvs_close(h);
}

static void nvsSave() {
  nvs_handle_t h;
  esp_err_t e = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &h);
  if (e != ESP_OK) {
    LOG("NVS", "HATA: nvs_open: %s", esp_err_to_name(e));
    return;
  }
  if (s_nvsCount) nvs_set_blob(h, NVS_KEY, s_nvs, s_nvsCount * sizeof(NvsCard));
  else            nvs_erase_key(h, NVS_KEY);
  nvs_commit(h);
  nvs_close(h);
}

static void endEnroll() {
  if (!s_enroll) return;
  s_enroll = false;
  if (s_state == ST_IDLE) ledOff(LED_G2);
}
#endif

// Karti yetkili listelerde arar. Bulursa idx/name doldurur.
static bool lookup(const CardRead& c, uint8_t& idx, const char*& name) {
  for (uint8_t i = 0; i < AUTHORIZED_CARD_COUNT; i++) {
    if (sameUid(c, AUTHORIZED_CARDS[i].uid, AUTHORIZED_CARDS[i].size)) {
      idx  = i;
      name = AUTHORIZED_CARDS[i].name;
      return true;
    }
  }
#if MASTER_CARD_ENABLED
  for (uint8_t i = 0; i < s_nvsCount; i++) {
    if (sameUid(c, s_nvs[i].uid, s_nvs[i].size)) {
      idx  = MAX_AUTHORIZED_CARDS + i;   // 16.. : sahada eklenen kartlar
      name = "NVS karti";
      return true;
    }
  }
#endif
  return false;
}

#if MASTER_CARD_ENABLED
// Master kart / kayit modu islendiyse true doner (kart baska islenmez).
static bool handleMaster(const CardRead& c) {
  bool isMaster = sameUid(c, MASTER_UID, MASTER_UID_SIZE);
  char uid[32];
  rfidFormatUid(c.uid, c.size, uid, sizeof(uid));

  if (s_enroll) {
    if (isMaster) {
      s_nvsCount = 0;
      nvsSave();
      endEnroll();
      buzzerPlay(SND_DENY);
      LOG("NVS", "Master tekrar okutuldu -> NVS kart listesi TEMIZLENDI");
      return true;
    }
    uint8_t idx;
    const char* name;
    if (lookup(c, idx, name)) {
      LOG("NVS", "Kart zaten yetkili: %s (#%u %s)", uid, idx, name);
      buzzerPlay(SND_WARN);
    } else if (s_nvsCount >= NVS_MAX_CARDS) {
      LOG("NVS", "NVS listesi dolu (%u kart), %s eklenemedi", NVS_MAX_CARDS, uid);
      buzzerPlay(SND_DENY);
    } else {
      memset(&s_nvs[s_nvsCount], 0, sizeof(NvsCard));
      memcpy(s_nvs[s_nvsCount].uid, c.uid, c.size);
      s_nvs[s_nvsCount].size = c.size;
      s_nvsCount++;
      nvsSave();
      buzzerPlay(SND_ACCEPT);
      LOG("NVS", "Kart NVS'e eklendi: %s -> user #%u", uid, MAX_AUTHORIZED_CARDS + s_nvsCount - 1);
    }
    endEnroll();
    return true;
  }

  if (!isMaster) return false;
  if (s_state != ST_IDLE) {
    LOG("NVS", "Master kart: kayit modu sadece IDLE durumunda acilir (simdi %s)", fsmStateName(s_state));
    return true;
  }
  s_enroll      = true;
  s_enrollStart = millis();
  ledBlink(LED_G2, ENROLL_BLINK_HALF_MS, ENROLL_BLINK_HALF_MS);   // G1 de ayni fazda (main)
  buzzerPlay(SND_WARN);
  LOG("NVS", "KAYIT MODU (%lu s): eklenecek karti okutun. Listeyi silmek icin master karti tekrar okutun.",
      (unsigned long)(MASTER_ENROLL_MS / 1000));
  return true;
}
#endif

// ---------------------------------------------------------------------
// Ortak eylemler
// ---------------------------------------------------------------------
static void logCard(const CardRead& c, bool auth, uint8_t idx, const char* name) {
  char uid[32];
  rfidFormatUid(c.uid, c.size, uid, sizeof(uid));
  if (auth) {
    LOG("RFID", "Kart okundu  UID: %s  (%u byte)  -> YETKILI (%s, #%u)", uid, c.size, name, idx);
    return;
  }
  LOG("RFID", "Kart okundu  UID: %s  (%u byte)  -> YETKISIZ", uid, c.size);

  // Kopyala-yapistir satiri: { {0x7A, 0x3F, 0x91, 0xC2}, 4, "Isim" },
  char line[128];
  size_t p = snprintf(line, sizeof(line), "{ {");
  for (uint8_t i = 0; i < c.size && p < sizeof(line); i++) {
    p += snprintf(line + p, sizeof(line) - p, i ? ", 0x%02X" : "0x%02X", c.uid[i]);
  }
  if (p < sizeof(line)) snprintf(line + p, sizeof(line) - p, "}, %u, \"Isim\" },", c.size);
  LOG("RFID", "config.h icin: %s", line);
}

static void startSiren() {
  buzzerPlay(SND_SIREN);
  s_sirenOn    = true;
  s_sirenStart = millis();
}

static void stopSiren() {
  if (!s_sirenOn) return;
  buzzerStop(SND_SIREN);
  s_sirenOn = false;
}

// Yetkili kart: GRANTED penceresini (yeniden) kurar
static void grant(const CardRead& c, uint8_t idx, const char* name) {
  s_sess          = { c, idx, name };
  s_grantStart    = millis();
  s_grantBlinking = false;
  ledOn(LED_G2);
  buzzerPlay(SND_ACCEPT);
  reportEvent(EVT_CARD_OK, &c, idx);
}

static void enterDoorOpenAuth(const char* why) {
  s_doorOpenSince  = millis();
  s_leftOpenActive = false;
  setState(ST_DOOR_OPEN_AUTH, why);
}

static void doorOpenedWhileGranted() {
  ledOff(LED_G2);                              // R1'i fsmOnDoor yakar
  reportEvent(EVT_DOOR_OPEN_AUTH, &s_sess.card, s_sess.idx);
  enterDoorOpenAuth(s_sess.name);
}

static void enterAlarm() {
#if MASTER_CARD_ENABLED
  endEnroll();
#endif
  setState(ST_ALARM, "KART OKUTULMADAN KAPI ACILDI");
  ledBlink(LED_R2, FAST_BLINK_HALF_MS, FAST_BLINK_HALF_MS);   // 4 Hz
  startSiren();
  reportEvent(EVT_DOOR_OPEN_FORCED, nullptr, USER_IDX_UNKNOWN);
  reportAlarm(ALARM_FORCED_OPEN, true, nullptr);
}

static void onUnauthorized(const CardRead& c) {
  buzzerPlay(SND_DENY);                         // siren caliyorsa oncelik geregi duyulmaz
  ledFlash(LED_R2, DENY_FLASH_COUNT, DENY_FLASH_MS, DENY_FLASH_MS);
  reportEvent(EVT_CARD_DENIED, &c, USER_IDX_UNKNOWN);
  reportAlarm(ALARM_UNKNOWN_CARD, true, &c);    // tek seferlik, active=1
  LOG("FSM", "Yetkisiz kart reddedildi (durum %s degismedi)", fsmStateName(s_state));
}

// ---------------------------------------------------------------------
// Disariya acik fonksiyonlar
// ---------------------------------------------------------------------
void fsmBegin(bool doorOpen) {
  s_state    = ST_IDLE;
  s_doorOpen = doorOpen;
  ledSet(LED_R1, doorOpen);

#if MASTER_CARD_ENABLED
  nvsLoad();
  LOG("NVS", "Master kart acik, NVS'te %u saha karti var", s_nvsCount);
#endif

  if (AUTHORIZED_CARD_COUNT == 0) {
    LOG("FSM", "Yetkili kart listesi BOS -> tum kartlar YETKISIZ. "
               "Kart okutun, 'config.h icin' satirini AUTHORIZED_CARDS'a yapistirin.");
  } else {
    LOG("FSM", "%u yetkili kart tanimli:", AUTHORIZED_CARD_COUNT);
    for (uint8_t i = 0; i < AUTHORIZED_CARD_COUNT; i++) {
      char uid[32];
      rfidFormatUid(AUTHORIZED_CARDS[i].uid, AUTHORIZED_CARDS[i].size, uid, sizeof(uid));
      LOG("FSM", "  #%u  %-30s %s", i, uid, AUTHORIZED_CARDS[i].name);
    }
  }

  if (doorOpen) {
    LOG("FSM", "UYARI: sistem kapi ACIKKEN basladi. Alarm verilmedi; yetkili kart "
               "okutulursa veya kapi kapanirsa normal izleme surer.");
  }
  LOG("FSM", "Baslangic durumu: IDLE");
}

void fsmOnCard(const CardRead& c) {
#if MASTER_CARD_ENABLED
  if (handleMaster(c)) return;
#endif
  uint8_t     idx  = USER_IDX_UNKNOWN;
  const char* name = nullptr;
  bool auth = lookup(c, idx, name);
  logCard(c, auth, idx, name);

  if (!auth) {                                  // her durumda: ret
    onUnauthorized(c);
    return;
  }

  switch (s_state) {
    case ST_IDLE:
      grant(c, idx, name);
      setState(ST_GRANTED, name);
      if (s_doorOpen) doorOpenedWhileGranted(); // sadece kapi acikken acilan sistemde
      break;

    case ST_GRANTED:                            // pencere yeniden 10 s
      grant(c, idx, name);
      LOG("FSM", "GRANTED: pencere yeniden %lu s'ye kuruldu (%s)",
          (unsigned long)(GRANT_WINDOW_MS / 1000), name);
      break;

    case ST_DOOR_OPEN_AUTH:                     // kapi zaten yetkili acik: sadece geri bildirim
      buzzerPlay(SND_ACCEPT);
      reportEvent(EVT_CARD_OK, &c, idx);
      LOG("FSM", "Kapi zaten yetkili olarak acik (%s)", name);
      break;

    case ST_ALARM: {                            // alarm onayi
      stopSiren();
      buzzerPlay(SND_ACCEPT);
      ledCancelFlash(LED_R2);
      ledOff(LED_R2);
      reportAlarm(ALARM_FORCED_OPEN, false, &c);
      reportEvent(EVT_ALARM_ACK, &c, idx);
      char why[64];
      snprintf(why, sizeof(why), "alarm onaylandi: %s", name);
      if (s_doorOpen) {
        s_sess = { c, idx, name };
        enterDoorOpenAuth(why);
      } else {
        setState(ST_IDLE, why);
      }
      break;
    }
  }
}

void fsmOnDoor(bool open) {
  s_doorOpen = open;
  ledSet(LED_R1, open);                         // R1 = kapi acik, her durumda

  switch (s_state) {
    case ST_IDLE:
      if (open) enterAlarm();
      break;

    case ST_GRANTED:
      if (open) doorOpenedWhileGranted();
      break;

    case ST_DOOR_OPEN_AUTH:
      if (!open) {
        if (s_leftOpenActive) {
          reportAlarm(ALARM_DOOR_LEFT_OPEN, false, &s_sess.card);
          s_leftOpenActive = false;
        }
        reportEvent(EVT_DOOR_CLOSED, &s_sess.card, s_sess.idx);
        setState(ST_IDLE, "kapi kapandi");
      }
      break;

    case ST_ALARM:
      if (!open) {
        stopSiren();
        LOG("FSM", "ALARM: kapi kapandi, siren durdu. Alarm yetkili kart okutulana kadar suruyor.");
      } else {
        // Sartnamede yok: ALARM'dayken kapi tekrar acilirsa siren yeniden baslar.
        startSiren();
        reportEvent(EVT_DOOR_OPEN_FORCED, nullptr, USER_IDX_UNKNOWN);
        LOG("FSM", "ALARM: kapi tekrar acildi, siren yeniden basladi");
      }
      break;
  }
}

void fsmUpdate() {
  uint32_t now = millis();

  switch (s_state) {
    case ST_GRANTED: {
      uint32_t el = now - s_grantStart;
      if (el >= GRANT_WINDOW_MS) {
        ledOff(LED_G2);
        buzzerPlay(SND_TIMEOUT);
        reportEvent(EVT_GRANT_TIMEOUT, &s_sess.card, s_sess.idx);
        setState(ST_IDLE, "10 s doldu, kapi acilmadi");
      } else if (!s_grantBlinking && el >= GRANT_WINDOW_MS - GRANT_BLINK_LAST_MS) {
        ledBlink(LED_G2, FAST_BLINK_HALF_MS, FAST_BLINK_HALF_MS);   // son 3 s
        s_grantBlinking = true;
      }
      break;
    }

    case ST_DOOR_OPEN_AUTH:
      if (!s_leftOpenActive) {
        if (now - s_doorOpenSince >= DOOR_LEFT_OPEN_MS) {
          s_leftOpenActive = true;
          s_nextWarnMs     = now + WARN_INTERVAL_MS;
          buzzerPlay(SND_WARN);
          reportAlarm(ALARM_DOOR_LEFT_OPEN, true, &s_sess.card);
          LOG("FSM", "Kapi %lu s'dir acik! Kapanana kadar %lu s'de bir uyari.",
              (unsigned long)(DOOR_LEFT_OPEN_MS / 1000), (unsigned long)(WARN_INTERVAL_MS / 1000));
        }
      } else if ((int32_t)(now - s_nextWarnMs) >= 0) {
        s_nextWarnMs = now + WARN_INTERVAL_MS;
        buzzerPlay(SND_WARN);
      }
      break;

    case ST_ALARM:
      if (s_sirenOn && now - s_sirenStart >= SIREN_MAX_MS) {
        stopSiren();
        LOG("FSM", "Siren %lu s sinirina ulasti, susturuldu (alarm suruyor, R2 yanip sonuyor)",
            (unsigned long)(SIREN_MAX_MS / 1000));
      }
      break;

    default:
      break;
  }

#if MASTER_CARD_ENABLED
  if (s_enroll && now - s_enrollStart >= MASTER_ENROLL_MS) {
    endEnroll();
    buzzerPlay(SND_TIMEOUT);
    LOG("NVS", "Kayit modu zaman asimi, kart eklenmedi");
  }
#endif
}

AccessState fsmState()       { return s_state; }
bool        fsmAlarmActive() { return s_state == ST_ALARM || s_leftOpenActive; }

bool fsmEnrollActive() {
#if MASTER_CARD_ENABLED
  return s_enroll;
#else
  return false;
#endif
}
