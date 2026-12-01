// impact.cpp – README bolum 5.2 algoritmasinin birebir uygulamasi
//
//   1 g ───┐                     ┌─┐
//          │                     │ │  <- tepe |a| (PEAK_WINDOW_MS icinde)
//   0 g    └─────────────────────┘ └──── 1 g
//          |<── t_ff (>= 80 ms) ─>|
//
//   Darbe, gecerli serbest dususun bitiminden sonraki DROP_LINK_MS icinde -> DROP
//   Oncesinde serbest dusus yok                                         -> SHOCK
#include "impact.h"
#include "led.h"
#include "report.h"
#include <cmath>

// Yukari vektoru / ters donme
static Vec3 s_up      = {0.0f, 0.0f, 1.0f};
static bool s_upValid = false;
static bool s_flipped = false;

// Serbest dusus
static bool     s_inFF    = false;
static uint32_t s_ffStart = 0;
static bool     s_ffValid = false;   // gecerli serbest dusus bitti, darbe bekleniyor
static uint32_t s_ffEnd   = 0;
static uint32_t s_tff     = 0;

// Darbe tepe penceresi
static bool     s_inWin     = false;
static uint32_t s_winStart  = 0;
static float    s_peak      = 0.0f;
static bool     s_sat       = false;
static bool     s_linked    = false;   // bu darbe bir serbest dususe bagli mi
static uint32_t s_linkedTff = 0;

// Kilit
static bool     s_lock      = false;
static uint32_t s_lockStart = 0;

// Durgunluk
static bool     s_stillCand  = false;
static uint32_t s_stillStart = 0;
static bool     s_still      = false;
static float    s_sx = 0, s_sy = 0, s_sz = 0;
static uint32_t s_sn = 0;

// ---------------------------------------------------------------------
void impactBegin(const Vec3& up, bool upValid) {
  s_up      = up;
  s_upValid = upValid;
  s_flipped = false;
  impactReset();
  if (!upValid) LOG("IMU", "UYARI: Yukari vektoru yok, ilk durgunlukta alinacak");
}

void impactReset() {
  s_inFF = s_ffValid = s_inWin = s_lock = false;
  s_stillCand = s_still = false;
}

bool impactFlipped() { return s_flipped; }

// ---------------------------------------------------------------------
static uint8_t severityOf(float peak) {
  if (peak > SEV3_G) return 3;
  if (peak >= SEV2_G) return 2;
  return 1;   // IMPACT_G .. SEV2_G
}

static void finishImpact(uint32_t t) {
  bool     sat    = s_sat || s_peak >= SATURATION_G;
  uint8_t  sev    = severityOf(s_peak);
  uint32_t pk     = (uint32_t)(s_peak * 1000.0f + 0.5f);
  uint16_t peakMg = pk > 0xFFFF ? 0xFFFF : (uint16_t)pk;
  unsigned pk10   = (unsigned)(s_peak * 10.0f + 0.5f);   // log icin 0.1 g

  if (s_linked) {
    // h = ½ · g · t²  ->  mm = 0.5 * 9.81 * (t_ms/1000)² * 1000 = 0.004905 * t_ms²
    float    hmm   = 0.004905f * (float)s_linkedTff * (float)s_linkedTff;
    uint16_t hMm   = hmm > 65535.0f ? 0xFFFF : (uint16_t)(hmm + 0.5f);
    uint16_t tffMs = s_linkedTff > 0xFFFF ? 0xFFFF : (uint16_t)s_linkedTff;
    LOG("IMU", "DROP  t_ff=%lums  h≈%ucm  peak=%u.%ug  sev=%u%s", (unsigned long)s_linkedTff,
        (unsigned)((hMm + 5) / 10), pk10 / 10, pk10 % 10, sev, sat ? "  SATURATED" : "");
    reportEvent(EVT_DROP, 1, sev, sat, peakMg, tffMs, hMm);
    ledPlay(LEDP_DROP);
  } else {
    LOG("IMU", "SHOCK peak=%u.%ug  sev=%u%s", pk10 / 10, pk10 % 10, sev, sat ? "  SATURATED" : "");
    reportEvent(EVT_SHOCK, 1, sev, sat, peakMg, 0, 0);
    ledPlay(LEDP_SHOCK);
  }

  s_inWin     = false;
  s_lock      = true;     // sekmeler / titresimler tek olay sayilsin
  s_lockStart = t;
}

static void onStill(float mx, float my, float mz) {
  if (!s_upValid) {
    float m = sqrtf(mx * mx + my * my + mz * mz);
    s_up      = {mx / m, my / m, mz / m};
    s_upValid = true;
    LOG("IMU", "Yukari vektoru ilk durgunlukta alindi: (%d, %d, %d) x1000", (int)(s_up.x * 1000),
        (int)(s_up.y * 1000), (int)(s_up.z * 1000));
    return;
  }
  float dot = s_up.x * mx + s_up.y * my + s_up.z * mz;   // g cinsinden
  if (!s_flipped && dot < FLIP_DOT_G) {
    s_flipped = true;
    LOG("IMU", "FLIP  active=1  (up·a=%d mg)", (int)(dot * 1000));
    reportEvent(EVT_FLIP, 1);
    ledPlay(LEDP_FLIP);
  } else if (s_flipped && dot > UNFLIP_DOT_G) {
    s_flipped = false;
    LOG("IMU", "FLIP  active=0  (up·a=%d mg)", (int)(dot * 1000));
    reportEvent(EVT_FLIP, 0);
  }
}

// ---------------------------------------------------------------------
void impactProcess(const ImuSample& s) {
  const uint32_t t   = s.t_ms;
  const float    mag = s.mag;

  // --- 7) Kilit suresi ---
  if (s_lock && t - s_lockStart >= LOCKOUT_MS) s_lock = false;

  // --- 1-2) Serbest dusus (kilitliyken sekmeler serbest dusus sayilmaz) ---
  if (s_lock) {
    s_inFF = s_ffValid = false;
  } else {
    if (mag < FREEFALL_G) {
      if (!s_inFF) {
        s_inFF    = true;
        s_ffStart = t;
      }
    } else if (s_inFF) {
      s_inFF       = false;
      uint32_t dur = t - s_ffStart;
      if (dur >= FREEFALL_MIN_MS) {   // daha kisasi titresim
        s_ffValid = true;
        s_ffEnd   = t;
        s_tff     = dur;
      }
    }
    // Serbest dusus bitti ama DROP_LINK_MS icinde darbe gelmedi (or. elle tutuldu)
    if (s_ffValid && t - s_ffEnd > DROP_LINK_MS) s_ffValid = false;
  }

  // --- 3-6) Darbe ve tepe penceresi ---
  if (s_inWin) {
    if (mag > s_peak) s_peak = mag;
    s_sat = s_sat || s.axisSat;
    if (t - s_winStart >= PEAK_WINDOW_MS) finishImpact(t);
  } else if (!s_lock && mag > IMPACT_G) {
    s_inWin     = true;
    s_winStart  = t;
    s_peak      = mag;
    s_sat       = s.axisSat;
    s_linked    = s_ffValid && (t - s_ffEnd <= DROP_LINK_MS);
    s_linkedTff = s_tff;
    s_ffValid   = false;
    s_inFF      = false;
  }

  // --- 5.3) Durgunluk ve 8) ters donme ---
  bool cond = mag > STILL_MIN_G && mag < STILL_MAX_G && s.gyro_dps < STILL_GYRO_DPS;
  if (cond) {
    if (!s_stillCand) {
      s_stillCand  = true;
      s_stillStart = t;
      s_sx = s_sy = s_sz = 0;
      s_sn = 0;
    }
    s_sx += s.ax; s_sy += s.ay; s_sz += s.az; s_sn++;
    if (!s_still && t - s_stillStart >= STILL_MS) {
      s_still = true;
      onStill(s_sx / s_sn, s_sy / s_sn, s_sz / s_sn);   // durgun penceredeki ortalama vektor
    }
  } else {
    s_stillCand = false;
    s_still     = false;
  }
}
