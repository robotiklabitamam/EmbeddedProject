// env.cpp – BME280 register seviyesinde surulur (README bolum 3.2)
//   Normal mod, t_standby 500 ms, sicaklik/nem oversampling x1, basinc atlanir,
//   IIR filtre kapali. 1 Hz okunur. Kompanzasyon: Bosch datasheet int32 formulleri.
#include "env.h"
#include "i2c_bus.h"
#include "report.h"
#include "transport.h"

constexpr uint8_t REG_CALIB_00  = 0x88;   // 0x88..0xA1 (26 byte)
constexpr uint8_t REG_CHIP_ID   = 0xD0;
constexpr uint8_t REG_CALIB_26  = 0xE1;   // 0xE1..0xE7 (7 byte, sadece BME280)
constexpr uint8_t REG_CTRL_HUM  = 0xF2;
constexpr uint8_t REG_CTRL_MEAS = 0xF4;
constexpr uint8_t REG_CONFIG    = 0xF5;

constexpr uint8_t CHIP_ID_BME280 = 0x60;
constexpr uint8_t CHIP_ID_BMP280 = 0x58;

constexpr uint8_t VAL_CTRL_HUM  = 0x01;                         // osrs_h x1
constexpr uint8_t VAL_CTRL_MEAS = (0x01 << 5) | (0x00 << 2) | 0x03;  // osrs_t x1, osrs_p atla, normal
constexpr uint8_t VAL_CONFIG    = (0x04 << 5) | (0x00 << 2);    // t_sb 500 ms, filtre kapali

struct Calib {
  uint16_t T1; int16_t T2, T3;
  uint8_t  H1; int16_t H2; uint8_t H3; int16_t H4, H5; int8_t H6;
};

// Iki olasi adres icin handle'lar acilista bir kez eklenir, sonra hic
// silinmez (sil/ekle + zaman asimi IDF surucusunu cokertiyordu).
static i2c_master_dev_handle_t s_devAt[2] = { nullptr, nullptr };
static const uint8_t           ADDRS[2]   = { BME280_ADDR_1, BME280_ADDR_2 };
static i2c_master_dev_handle_t s_dev = nullptr;   // aktif olan
static uint8_t  s_addr        = 0;
static bool     s_isBme       = false;
static Calib    s_cal         = {};
static bool     s_fault       = false;
static uint8_t  s_failCount   = 0;
static uint32_t s_lastRead    = 0;
static uint32_t s_lastRetryMs = 0;

static int16_t  s_tCx100  = 0;
static uint16_t s_rhX100  = 0;
static bool     s_valid   = false;   // en az bir gecerli olcum var
static bool     s_high    = false;
static bool     s_low     = false;

// ---------------------------------------------------------------------
static bool readCalib() {
  uint8_t c[26];
  if (!i2cReadRegs(s_dev, REG_CALIB_00, c, sizeof(c))) return false;
  s_cal.T1 = (uint16_t)(c[0] | (c[1] << 8));
  s_cal.T2 = (int16_t)(c[2] | (c[3] << 8));
  s_cal.T3 = (int16_t)(c[4] | (c[5] << 8));
  if (!s_isBme) return true;

  s_cal.H1 = c[25];   // 0xA1
  uint8_t h[7];
  if (!i2cReadRegs(s_dev, REG_CALIB_26, h, sizeof(h))) return false;
  s_cal.H2 = (int16_t)(h[0] | (h[1] << 8));
  s_cal.H3 = h[2];
  s_cal.H4 = (int16_t)(((int16_t)(int8_t)h[3] * 16) | (h[4] & 0x0F));
  s_cal.H5 = (int16_t)(((int16_t)(int8_t)h[5] * 16) | (h[4] >> 4));
  s_cal.H6 = (int8_t)h[6];
  return true;
}

static bool configureAt(uint8_t idx, bool verbose) {
  const uint8_t addr = ADDRS[idx];
  if (!s_devAt[idx] && !i2cAddDevice(addr, &s_devAt[idx])) return false;
  s_dev = s_devAt[idx];

  uint8_t id = 0;
  if (!i2cReadReg(s_dev, REG_CHIP_ID, &id)) {
    s_dev = nullptr;
    return false;
  }
  if (id == CHIP_ID_BME280) {
    s_isBme = true;
    if (verbose) LOG("ENV", "0x%02X: chip ID=0x60 (BME280) OK", addr);
  } else if (id == CHIP_ID_BMP280) {
    s_isBme = false;
    if (verbose) LOG("ENV", "UYARI: 0x%02X: chip ID=0x58 -> sensor BMP280, NEM OLCMEZ! Sadece sicaklikla devam", addr);
  } else {
    if (verbose) LOG("ENV", "0x%02X: chip ID=0x%02X beklenmedik, BME280 degil", addr, id);
    s_dev = nullptr;
    return false;
  }

  bool ok = readCalib();
  if (ok && s_isBme) ok = i2cWriteReg(s_dev, REG_CTRL_HUM, VAL_CTRL_HUM);   // ctrl_meas'tan ONCE
  ok = ok && i2cWriteReg(s_dev, REG_CONFIG, VAL_CONFIG) &&
       i2cWriteReg(s_dev, REG_CTRL_MEAS, VAL_CTRL_MEAS);
  uint8_t chk = 0;
  ok = ok && i2cReadReg(s_dev, REG_CTRL_MEAS, &chk) && chk == VAL_CTRL_MEAS;
  if (!ok) {
    if (verbose) LOG("ENV", "Kalibrasyon/ayar register'lari okunamadi/yazilamadi");
    s_dev = nullptr;
    return false;
  }
  s_addr = addr;
  return true;
}

static bool configure(bool verbose) {
  s_dev = nullptr;
  if (configureAt(0, verbose)) return true;
  if (configureAt(1, verbose)) return true;
  if (verbose) LOG("ENV", "BME280 0x%02X/0x%02X adreslerinde bulunamadi", BME280_ADDR_1, BME280_ADDR_2);
  return false;
}

// Bosch BME280 datasheet 4.2.3 (int32 versiyonu)
static int32_t compensateT(int32_t adcT, int32_t* tFine) {
  int32_t var1 = ((((adcT >> 3) - ((int32_t)s_cal.T1 << 1))) * ((int32_t)s_cal.T2)) >> 11;
  int32_t var2 = (((((adcT >> 4) - ((int32_t)s_cal.T1)) * ((adcT >> 4) - ((int32_t)s_cal.T1))) >> 12) *
                  ((int32_t)s_cal.T3)) >> 14;
  *tFine = var1 + var2;
  return (*tFine * 5 + 128) >> 8;   // 0.01 °C
}

static uint32_t compensateH(int32_t adcH, int32_t tFine) {
  int32_t v = tFine - 76800;
  v = (((((adcH << 14) - (((int32_t)s_cal.H4) << 20) - (((int32_t)s_cal.H5) * v)) + 16384) >> 15) *
       (((((((v * ((int32_t)s_cal.H6)) >> 10) * (((v * ((int32_t)s_cal.H3)) >> 11) + 32768)) >> 10) +
          2097152) * ((int32_t)s_cal.H2) + 8192) >> 14));
  v = v - (((((v >> 15) * (v >> 15)) >> 7) * ((int32_t)s_cal.H1)) >> 4);
  if (v < 0) v = 0;
  if (v > 419430400) v = 419430400;
  return (uint32_t)(v >> 12);   // Q22.10 %RH
}

// 0xF4..0xFE tek seferde: ctrl_meas'i de okuyup sensorun yeniden baslamadigini
// (kablo cekilip takilinca uyku moduna doner) kontrol ederiz.
static bool readMeasurement() {
  uint8_t b[11];
  size_t len = s_isBme ? 11 : 9;
  if (!i2cReadRegs(s_dev, REG_CTRL_MEAS, b, len)) return false;
  if (b[0] != VAL_CTRL_MEAS) return false;                       // sensor resetlenmis
  int32_t adcT = ((int32_t)b[6] << 12) | ((int32_t)b[7] << 4) | (b[8] >> 4);
  if (adcT == 0x80000) return false;                             // henuz olcum yok
  int32_t tFine;
  int32_t t = compensateT(adcT, &tFine);
  if (t < -4000 || t > 8500) return false;                       // sensor araligi disi = bozuk okuma
  s_tCx100 = (int16_t)t;

  if (s_isBme) {
    int32_t adcH = ((int32_t)b[9] << 8) | b[10];
    if (adcH == 0x8000) return false;
    uint32_t hq = compensateH(adcH, tFine);
    s_rhX100 = (uint16_t)((hq * 100 + 512) / 1024);
  } else {
    s_rhX100 = 0;
  }
  s_valid = true;
  return true;
}

static void logAlarm(const char* name, bool active) {
  int t10 = (s_tCx100 >= 0 ? s_tCx100 + 5 : s_tCx100 - 5) / 10;   // 0.1 °C, yuvarlanmis
  int a10 = t10 < 0 ? -t10 : t10;
  if (s_isBme)
    LOG("ENV", "%s active=%d  T=%s%d.%dC  RH=%u%%", name, active ? 1 : 0, t10 < 0 ? "-" : "",
        a10 / 10, a10 % 10, (unsigned)((s_rhX100 + 50) / 100));
  else
    LOG("ENV", "%s active=%d  T=%s%d.%dC  RH=--", name, active ? 1 : 0, t10 < 0 ? "-" : "",
        a10 / 10, a10 % 10);
}

// Histerezis: 8.0 ustu -> basla, 7.5 alti -> bit. Alt sinirda simetrik.
static void updateAlarms() {
  float T = s_tCx100 / 100.0f;

  if (!s_high && T > TEMP_MAX_C) {
    s_high = true;
    logAlarm("TEMP_HIGH", true);
    reportEvent(EVT_TEMP_HIGH, 1);
  } else if (s_high && T < TEMP_MAX_C - TEMP_HYST_C) {
    s_high = false;
    logAlarm("TEMP_HIGH", false);
    reportEvent(EVT_TEMP_HIGH, 0);
  }

  if (!s_low && T < TEMP_MIN_C) {
    s_low = true;
    logAlarm("TEMP_LOW", true);
    reportEvent(EVT_TEMP_LOW, 1);
  } else if (s_low && T > TEMP_MIN_C + TEMP_HYST_C) {
    s_low = false;
    logAlarm("TEMP_LOW", false);
    reportEvent(EVT_TEMP_LOW, 0);
  }
}

static void enterFault(const char* why) {
  s_fault       = true;
  s_lastRetryMs = millis();
  LOG("ENV", "SENSOR_FAULT active=1 (%s). %lu ms'de bir yeniden denenecek", why,
      (unsigned long)SENSOR_RETRY_MS);
  reportEvent(EVT_SENSOR_FAULT, 1);
}

// ---------------------------------------------------------------------
bool envBegin() {
  s_fault    = false;
  s_lastRead = millis();
  if (!configure(true)) {
    enterFault("acilista bulunamadi");
    return false;
  }
  LOG("ENV", "%s hazir (0x%02X), alarm araligi %d.%d–%d.%d C%s", s_isBme ? "BME280" : "BMP280",
      s_addr, (int)TEMP_MIN_C, (int)(TEMP_MIN_C * 10) % 10, (int)TEMP_MAX_C,
      (int)(TEMP_MAX_C * 10) % 10, DEMO_TEMP_RANGE ? " (DEMO)" : "");
  return true;
}

void envService() {
  uint32_t now = millis();

  if (s_fault) {
    if (now - s_lastRetryMs >= SENSOR_RETRY_MS) {
      s_lastRetryMs = now;
      if (configure(true)) {
        s_fault     = false;
        s_failCount = 0;
        s_lastRead  = now;
        LOG("ENV", "SENSOR_FAULT active=0 (%s toparlandi)", s_isBme ? "BME280" : "BMP280");
        reportEvent(EVT_SENSOR_FAULT, 0);
      } else {
        LOG("ENV", "Yeniden baslatma basarisiz");
      }
    }
    return;
  }

  if (now - s_lastRead < ENV_PERIOD_MS) return;
  s_lastRead += ENV_PERIOD_MS;
  if (now - s_lastRead >= ENV_PERIOD_MS) s_lastRead = now;

  if (readMeasurement()) {
    s_failCount = 0;
    updateAlarms();
  } else if (++s_failCount >= ENV_FAIL_LIMIT) {
    enterFault("okuma hatasi / sensor resetlenmis");
  }
}

bool     envFaulted()     { return s_fault; }
bool     envHasHumidity() { return s_isBme && !s_fault; }
int16_t  envTempCx100()   { return s_tCx100; }
uint16_t envRhX100()      { return (s_isBme && !s_fault) ? s_rhX100 : 0; }
bool     envTempAlarm()   { return s_high || s_low; }
