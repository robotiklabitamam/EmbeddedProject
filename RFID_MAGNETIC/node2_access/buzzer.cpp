// buzzer.cpp – her ses {frekans_Hz, sure_ms} adimlarindan olusur, loop()
// icinde millis() ile ilerletilir. Ses calarken hicbir sey beklemez.
#include "buzzer.h"
#include "config.h"

struct ToneStep {
  uint16_t hz;   // 0 = sessiz. Aktif buzzer'da 0 disi = acik
  uint16_t ms;
};

#if BUZZER_ACTIVE
// Aktif buzzer: tek ton, sadece ac/kapa desenleri (README bolum 7, son sutun)
static const ToneStep P_BOOT[]    = {{1, 80}, {0, 80}, {1, 80}, {0, 80}, {1, 80}};  // 3 kisa bip
static const ToneStep P_ACCEPT[]  = {{1, 100}};                                      // 1 kisa bip
static const ToneStep P_DENY[]    = {{1, 400}, {0, 150}, {1, 400}};                  // 2 uzun bip
static const ToneStep P_TIMEOUT[] = {{1, 40}};                                       // 1 cok kisa bip
static const ToneStep P_WARN[]    = {{1, 40}, {0, 80}, {1, 40}};                     // 2 cok kisa bip
static const ToneStep P_SIREN[]   = {{1, 200}, {0, 200}};                            // 200/200 dongu
#else
// Pasif buzzer: LEDC ile ton (README bolum 7)
static const ToneStep P_BOOT[]    = {{1000, 80}, {0, 40}, {1500, 80}, {0, 40}, {2000, 120}};
static const ToneStep P_ACCEPT[]  = {{1500, 100}, {0, 30}, {2200, 150}};
static const ToneStep P_DENY[]    = {{400, 250}, {0, 80}, {300, 450}};
static const ToneStep P_TIMEOUT[] = {{600, 120}};
static const ToneStep P_WARN[]    = {{1800, 60}, {0, 60}, {1800, 60}};
static const ToneStep P_SIREN[]   = {{900, 250}, {1400, 250}};
#endif

struct SoundDef {
  const ToneStep* steps;
  uint8_t         count;
  bool            loop;
};

#define SND_DEF(arr, lp) { arr, (uint8_t)(sizeof(arr) / sizeof(arr[0])), lp }
// Indeks = Sound enum degeri
static const SoundDef SOUNDS[] = {
  { nullptr, 0, false },        // SND_NONE
  SND_DEF(P_BOOT,    false),
  SND_DEF(P_TIMEOUT, false),
  SND_DEF(P_WARN,    false),
  SND_DEF(P_ACCEPT,  false),
  SND_DEF(P_DENY,    false),
  SND_DEF(P_SIREN,   true),     // FSM durdurana kadar (en fazla SIREN_MAX_MS)
};
static_assert(sizeof(SOUNDS) / sizeof(SOUNDS[0]) == SND_SIREN + 1, "SOUNDS tablosu enum ile uyusmuyor");

static Sound    s_cur       = SND_NONE;
static uint8_t  s_step      = 0;
static uint32_t s_stepStart = 0;
static int32_t  s_outHz     = -1;    // son yazilan frekans (gereksiz LEDC cagrisini onler)

static void output(uint16_t hz) {
  if ((int32_t)hz == s_outHz) return;
  s_outHz = hz;
#if BUZZER_ACTIVE
  digitalWrite(PIN_BUZZER, hz ? HIGH : LOW);
#else
  ledcWriteTone(PIN_BUZZER, hz);     // core 3.x: 0 Hz = sustur
#endif
}

void buzzerBegin() {
#if BUZZER_ACTIVE
  pinMode(PIN_BUZZER, OUTPUT);
  digitalWrite(PIN_BUZZER, LOW);
  LOG("BUZZER", "Aktif buzzer modu (bip desenleri)");
#else
  if (!ledcAttach(PIN_BUZZER, 2000, 10)) {
    LOG("BUZZER", "HATA: ledcAttach(GPIO%u) basarisiz", PIN_BUZZER);
  }
  LOG("BUZZER", "Pasif buzzer modu (LEDC tonlari)");
#endif
  s_outHz = -1;
  output(0);
}

bool buzzerPlay(Sound s) {
  if (s == SND_NONE) return false;
  if (s_cur != SND_NONE && s < s_cur) return false;   // daha oncelikli ses caliyor
  s_cur       = s;
  s_step      = 0;
  s_stepStart = millis();
  output(SOUNDS[s].steps[0].hz);
  return true;
}

void buzzerStop(Sound s) {
  if (s_cur != s || s == SND_NONE) return;
  s_cur = SND_NONE;
  output(0);
}

Sound buzzerCurrent() { return s_cur; }

void buzzerUpdate() {
  if (s_cur == SND_NONE) return;
  const SoundDef& d = SOUNDS[s_cur];
  uint32_t now = millis();

  // loop() bir an gecikse bile ritim kaymasin diye adimlara yetis
  bool advanced = false;
  while (now - s_stepStart >= d.steps[s_step].ms) {
    s_stepStart += d.steps[s_step].ms ? d.steps[s_step].ms : 1;
    advanced = true;
    if (++s_step >= d.count) {
      if (!d.loop) {
        s_cur = SND_NONE;
        output(0);
        return;
      }
      s_step = 0;
    }
  }
  if (advanced) output(d.steps[s_step].hz);
}
