// led.cpp – her tek seferlik desen {seviye, sure_ms} adimlarindan olusur.
// Desenler once kisa bir SONUK aralikla baslar ki LED surekli yanarken
// (sensor arizasi) bile gorulebilsin.
#include "led.h"

struct LedStep {
  uint8_t  on;
  uint16_t ms;
};

static const LedStep P_SHOCK[] = {{0, 200}, {1, 300}, {0, 300}};
static const LedStep P_DROP[]  = {{0, 200}, {1, 150}, {0, 150}, {1, 150}, {0, 300}};
static const LedStep P_FLIP[]  = {{0, 200}, {1, 150}, {0, 150}, {1, 150}, {0, 150}, {1, 150}, {0, 300}};

struct PatternDef {
  const LedStep* steps;
  uint8_t        count;
};
#define PAT_DEF(a) { a, (uint8_t)(sizeof(a) / sizeof(a[0])) }
static const PatternDef PATTERNS[] = { PAT_DEF(P_SHOCK), PAT_DEF(P_DROP), PAT_DEF(P_FLIP) };

static LedMode  s_mode       = LEDM_NORMAL;
static uint32_t s_modeStart  = 0;
static int8_t   s_pat        = -1;     // -1 = desen yok
static uint8_t  s_step       = 0;
static uint32_t s_stepStart  = 0;
static int      s_level      = -1;

static void setLevel(int on) {
  if (on == s_level) return;
  s_level = on;
  gpio_set_level(PIN_LED, on);
}

void ledBegin() {
  gpio_config_t io = {};
  io.pin_bit_mask = 1ULL << PIN_LED;
  io.mode         = GPIO_MODE_OUTPUT;
  gpio_config(&io);
  setLevel(0);
  s_modeStart = millis();
}

void ledSetMode(LedMode m) {
  if (m == s_mode) return;
  s_mode      = m;
  s_modeStart = millis();
}

void ledPlay(LedPattern p) {
  s_pat       = (int8_t)p;
  s_step      = 0;
  s_stepStart = millis();
}

static int backgroundLevel(uint32_t now) {
  uint32_t t = now - s_modeStart;
  switch (s_mode) {
    case LEDM_CALIB:      return (t % 100) < 50;     // 10 Hz
    case LEDM_TEMP_ALARM: return (t % 1000) < 500;   // 1 Hz
    case LEDM_FAULT:
    case LEDM_SOLID:      return 1;
    case LEDM_NORMAL:
    default:              return (t % 2000) < 40;    // 2 s'de bir 40 ms
  }
}

void ledUpdate() {
  uint32_t now = millis();
  if (s_pat >= 0) {
    const PatternDef& pd = PATTERNS[s_pat];
    while (s_pat >= 0 && now - s_stepStart >= pd.steps[s_step].ms) {
      s_stepStart += pd.steps[s_step].ms;
      if (++s_step >= pd.count) s_pat = -1;
    }
    if (s_pat >= 0) {
      setLevel(pd.steps[s_step].on);
      return;
    }
  }
  setLevel(backgroundLevel(now));
}
