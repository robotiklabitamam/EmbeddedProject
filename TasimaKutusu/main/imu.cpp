// imu.cpp – MPU6050 register seviyesinde surulur (README bolum 3.1)
//   ±16 g (2048 LSB/g), ±500 °/s (65.5 LSB/(°/s)), DLPF 260 Hz, 500 Hz okuma
#include "imu.h"
#include "i2c_bus.h"
#include "led.h"
#include "report.h"
#include <cmath>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

// MPU6050 register'lari
constexpr uint8_t REG_SMPLRT_DIV   = 0x19;
constexpr uint8_t REG_CONFIG       = 0x1A;
constexpr uint8_t REG_GYRO_CONFIG  = 0x1B;
constexpr uint8_t REG_ACCEL_CONFIG = 0x1C;
constexpr uint8_t REG_INT_ENABLE   = 0x38;
constexpr uint8_t REG_ACCEL_XOUT_H = 0x3B;
constexpr uint8_t REG_PWR_MGMT_1   = 0x6B;
constexpr uint8_t REG_WHO_AM_I     = 0x75;

constexpr uint8_t VAL_PWR_PLL_X    = 0x01;   // uyku yok, saat = X gyro PLL
constexpr uint8_t VAL_DLPF_260HZ   = 0x00;   // DLPF_CFG=0: ivme 260 Hz, gyro 256 Hz
constexpr uint8_t VAL_GYRO_500DPS  = 0x08;   // FS_SEL=1
constexpr uint8_t VAL_ACCEL_16G    = 0x18;   // AFS_SEL=3
// DLPF_CFG=0 iken gyro cikis hizi 8 kHz: 8000 / (1 + 15) = 500 Hz
constexpr uint8_t VAL_SMPLRT_DIV   = (uint8_t)(8000 / IMU_RATE_HZ - 1);

constexpr float   ACCEL_LSB_PER_G   = 2048.0f;
constexpr float   GYRO_LSB_PER_DPS  = 65.5f;
constexpr int16_t RAW_SAT           = 32700;   // ≈ 15.97 g
constexpr int64_t PERIOD_US         = 1000000 / IMU_RATE_HZ;

static i2c_master_dev_handle_t s_dev = nullptr;
static bool     s_fault       = false;
static bool     s_recovered   = false;
static uint8_t  s_failCount   = 0;
static uint32_t s_lastRetryMs = 0;
static uint32_t s_lastHealth  = 0;
static int64_t  s_nextUs      = 0;
static Vec3     s_bias        = {0.0f, 0.0f, 0.0f};   // g, ACCEL_AUTO_OFFSET

// ---------------------------------------------------------------------
static bool configure(bool verbose) {
  if (!i2cAddDevice(MPU6050_ADDR, &s_dev)) return false;

  uint8_t who = 0;
  if (!i2cReadReg(s_dev, REG_WHO_AM_I, &who)) {
    if (verbose) LOG("IMU", "MPU6050 0x%02X adresinde cevap vermiyor", MPU6050_ADDR);
    return false;
  }
  if (who == 0x00 || who == 0xFF) {
    if (verbose) LOG("IMU", "WHO_AM_I=0x%02X -> baglanti hatasi", who);
    return false;
  }
  if (verbose) {
    if (who == 0x68)
      LOG("IMU", "WHO_AM_I=0x68 (MPU6050) OK");
    else if (who == 0x70 || who == 0x72 || who == 0x98)
      LOG("IMU", "UYARI: WHO_AM_I=0x%02X (klon cip), calismaya devam ediliyor", who);
    else
      LOG("IMU", "UYARI: WHO_AM_I=0x%02X beklenmedik, calismaya devam ediliyor", who);
  }

  bool ok = i2cWriteReg(s_dev, REG_PWR_MGMT_1, VAL_PWR_PLL_X) &&
            i2cWriteReg(s_dev, REG_SMPLRT_DIV, VAL_SMPLRT_DIV) &&
            i2cWriteReg(s_dev, REG_CONFIG, VAL_DLPF_260HZ) &&
            i2cWriteReg(s_dev, REG_GYRO_CONFIG, VAL_GYRO_500DPS) &&
            i2cWriteReg(s_dev, REG_ACCEL_CONFIG, VAL_ACCEL_16G) &&
            i2cWriteReg(s_dev, REG_INT_ENABLE, 0x00);
  uint8_t chk = 0;
  ok = ok && i2cReadReg(s_dev, REG_ACCEL_CONFIG, &chk) && (chk & 0x18) == VAL_ACCEL_16G;
  if (!ok && verbose) LOG("IMU", "Register ayarlari yazilamadi/dogrulanamadi");
  return ok;
}

// Konfig hala yerinde mi? (kablo cekilip takilinca MPU6050 uykuda ve ±2 g'de baslar)
static bool healthCheck() {
  uint8_t pwr = 0, acc = 0;
  if (!i2cReadReg(s_dev, REG_PWR_MGMT_1, &pwr)) return false;
  if (!i2cReadReg(s_dev, REG_ACCEL_CONFIG, &acc)) return false;
  return pwr == VAL_PWR_PLL_X && (acc & 0x18) == VAL_ACCEL_16G;
}

static bool readSample(ImuSample* s) {
  uint8_t b[14];
  if (!i2cReadRegs(s_dev, REG_ACCEL_XOUT_H, b, sizeof(b))) return false;
  int16_t rax = (int16_t)((b[0] << 8) | b[1]);
  int16_t ray = (int16_t)((b[2] << 8) | b[3]);
  int16_t raz = (int16_t)((b[4] << 8) | b[5]);
  // b[6..7] = sicaklik (kullanilmiyor)
  int16_t rgx = (int16_t)((b[8] << 8) | b[9]);
  int16_t rgy = (int16_t)((b[10] << 8) | b[11]);
  int16_t rgz = (int16_t)((b[12] << 8) | b[13]);

  s->t_ms = millis();
  s->ax = rax / ACCEL_LSB_PER_G - s_bias.x;
  s->ay = ray / ACCEL_LSB_PER_G - s_bias.y;
  s->az = raz / ACCEL_LSB_PER_G - s_bias.z;
  s->mag = sqrtf(s->ax * s->ax + s->ay * s->ay + s->az * s->az);
  float gx = rgx / GYRO_LSB_PER_DPS, gy = rgy / GYRO_LSB_PER_DPS, gz = rgz / GYRO_LSB_PER_DPS;
  s->gyro_dps = sqrtf(gx * gx + gy * gy + gz * gz);
  s->axisSat = rax >= RAW_SAT || rax <= -RAW_SAT || ray >= RAW_SAT || ray <= -RAW_SAT ||
               raz >= RAW_SAT || raz <= -RAW_SAT;
  return true;
}

static void enterFault(const char* why) {
  s_fault       = true;
  s_lastRetryMs = millis();
  LOG("IMU", "SENSOR_FAULT active=1 (%s). %lu ms'de bir yeniden denenecek", why,
      (unsigned long)SENSOR_RETRY_MS);
  reportEvent(EVT_SENSOR_FAULT, 1);
}

// ---------------------------------------------------------------------
bool imuBegin() {
  s_fault = false;
  if (!configure(true)) {
    enterFault("acilista baslatilamadi");
    return false;
  }
  s_failCount = 0;
  s_nextUs    = esp_timer_get_time();
  s_lastHealth = millis();
  LOG("IMU", "MPU6050 hazir: ±16 g, ±500 °/s, DLPF 260 Hz, %lu Hz", (unsigned long)IMU_RATE_HZ);
  return true;
}

bool imuCalibrate(Vec3* up) {
  const uint32_t expected = CALIB_MS * IMU_RATE_HZ / 1000;
  s_bias = {0.0f, 0.0f, 0.0f};   // kalibrasyon ham degerle yapilir
  for (uint8_t attempt = 1; attempt <= CALIB_TRIES && !s_fault; attempt++) {
    LOG("IMU", "Kalibrasyon %u/%u: Kutuyu duz zemine koyun, kipirdatmayin", attempt, CALIB_TRIES);
    double sx = 0, sy = 0, sz = 0, sm = 0, sm2 = 0;
    uint32_t n = 0;
    uint32_t t0 = millis();
    int64_t next = esp_timer_get_time();
    while (millis() - t0 < CALIB_MS) {
      int64_t now = esp_timer_get_time();
      if (now >= next) {
        next += PERIOD_US;
        ImuSample s;
        if (readSample(&s)) {
          sx += s.ax; sy += s.ay; sz += s.az;
          sm += s.mag; sm2 += (double)s.mag * s.mag;
          n++;
        }
      }
      ledUpdate();
      vTaskDelay(1);
    }

    if (n < expected / 2) {
      LOG("IMU", "Kalibrasyon: yetersiz ornek (%lu/%lu), I2C hatasi?", (unsigned long)n,
          (unsigned long)expected);
      continue;
    }
    float mx = sx / n, my = sy / n, mz = sz / n;
    float meanMag = sm / n;
    float var     = (float)(sm2 / n - (double)meanMag * meanMag);
    float stdMag  = var > 0 ? sqrtf(var) : 0.0f;
    float vecMag  = sqrtf(mx * mx + my * my + mz * mz);

#if ACCEL_AUTO_OFFSET
    const float lo = CALIB_RAW_MIN_G, hi = CALIB_RAW_MAX_G;
#else
    const float lo = STILL_MIN_G, hi = STILL_MAX_G;
#endif
    // vecMag/meanMag ~ 1: vektor yonu sabit (kutu donmuyor)
    bool ok = meanMag > lo && meanMag < hi && vecMag > lo && vecMag < hi &&
              vecMag > 0.97f * meanMag && stdMag < CALIB_MAX_STD_G;
    LOG("IMU", "Kalibrasyon: n=%lu ort|a|=%d mg std=%d mg vektor=(%d, %d, %d) mg -> %s",
        (unsigned long)n, (int)(meanMag * 1000), (int)(stdMag * 1000), (int)(mx * 1000),
        (int)(my * 1000), (int)(mz * 1000), ok ? "OK" : "kutu hareketli, tekrar");
    if (ok) {
      up->x = mx / vecMag;
      up->y = my / vecMag;
      up->z = mz / vecMag;
      LOG("IMU", "Yukari vektoru = (%d, %d, %d) x1000", (int)(up->x * 1000), (int)(up->y * 1000),
          (int)(up->z * 1000));
#if ACCEL_AUTO_OFFSET
      // Gercek yercekimi 1 g, olculen yonde: aradaki fark sabit kaymadir
      s_bias = {mx - up->x, my - up->y, mz - up->z};
      LOG("IMU", "%sKayma (offset) = (%d, %d, %d) mg, her ornekten cikarilacak",
          (vecMag < STILL_MIN_G || vecMag > STILL_MAX_G) ? "UYARI: klon sensor. " : "",
          (int)(s_bias.x * 1000), (int)(s_bias.y * 1000), (int)(s_bias.z * 1000));
#endif
      s_nextUs = esp_timer_get_time();
      return true;
    }
  }
  *up = {0.0f, 0.0f, 1.0f};
  LOG("IMU", "UYARI: Kalibrasyon basarisiz, varsayilan yukari = +Z kabul edildi");
  s_nextUs = esp_timer_get_time();
  return false;
}

bool imuService(ImuSample* out) {
  uint32_t nowMs = millis();

  if (s_fault) {
    if (nowMs - s_lastRetryMs >= SENSOR_RETRY_MS) {
      s_lastRetryMs = nowMs;
      // Cihaz handle'i silinip yeniden eklenmez, bus elle resetlenmez:
      // surucu hata sonrasi hatti kendisi toparliyor.
      if (configure(true)) {
        s_fault      = false;
        s_recovered  = true;
        s_failCount  = 0;
        s_lastHealth = nowMs;
        s_nextUs     = esp_timer_get_time();
        LOG("IMU", "SENSOR_FAULT active=0 (MPU6050 toparlandi)");
        reportEvent(EVT_SENSOR_FAULT, 0);
      } else {
        LOG("IMU", "Yeniden baslatma basarisiz");
      }
    }
    return false;
  }

  if (nowMs - s_lastHealth >= IMU_HEALTH_MS) {
    s_lastHealth = nowMs;
    if (!healthCheck()) {
      enterFault("konfig kayip / cevap yok");
      return false;
    }
  }

  int64_t now = esp_timer_get_time();
  if (now < s_nextUs) return false;
  s_nextUs += PERIOD_US;
  if (now >= s_nextUs) s_nextUs = now + PERIOD_US;   // geride kaldiysak yeniden hizala

  if (!readSample(out)) {
    if (++s_failCount >= IMU_FAIL_LIMIT) enterFault("art arda okuma hatasi");
    return false;
  }
  s_failCount = 0;
  return true;
}

bool imuFaulted() { return s_fault; }

bool imuTakeRecovered() {
  bool r = s_recovered;
  s_recovered = false;
  return r;
}
