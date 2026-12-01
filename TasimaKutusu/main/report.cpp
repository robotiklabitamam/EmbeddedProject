// report.cpp – paket kurma + seq + tekrar deneme
#include "report.h"
#include "env.h"
#include "imu.h"
#include "impact.h"

static uint16_t s_seq = 0;   // her yeni mesajda (olay veya telemetri) bir artar

uint16_t reportNextSeq() { return s_seq++; }

void reportEvent(uint8_t event, uint8_t active, uint8_t severity, uint8_t saturated,
                 uint16_t peak_mg, uint16_t freefall_ms, uint16_t est_height_mm) {
  EventMsg m = {};
  m.msg_type      = MSG_EVENT;
  m.node_id       = NODE_ID;
  m.seq           = s_seq++;
  m.uptime_ms     = millis();
  m.event         = event;
  m.active        = active;
  m.severity      = severity;
  m.saturated     = saturated;
  m.peak_mg       = peak_mg;
  m.freefall_ms   = freefall_ms;
  m.est_height_mm = est_height_mm;
  m.temp_cx100    = envTempCx100();

  for (uint8_t attempt = 0; attempt <= TX_EVENT_RETRIES; attempt++) {
    if (transport_send(reinterpret_cast<const uint8_t*>(&m), sizeof(m))) return;
  }
  LOG("TX", "Olay gonderilemedi (seq=%u evt=0x%02X, %u deneme)", m.seq, event,
      TX_EVENT_RETRIES + 1);
}

void reportTelemetry(uint16_t accelMaxMg) {
  TelemetryMsg m = {};
  m.msg_type     = MSG_TELEMETRY;
  m.node_id      = NODE_ID;
  m.seq          = s_seq++;
  m.uptime_ms    = millis();
  m.temp_cx100   = envTempCx100();
  m.rh_x100      = envRhX100();
  m.accel_mag_mg = accelMaxMg;
  uint8_t f = 0;
  if (envTempAlarm())  f |= TFLAG_TEMP_ALARM;
  if (impactFlipped()) f |= TFLAG_FLIPPED;
  if (imuFaulted())    f |= TFLAG_IMU_FAULT;
  if (envFaulted())    f |= TFLAG_ENV_FAULT;
  m.flags = f;
  transport_send(reinterpret_cast<const uint8_t*>(&m), sizeof(m));   // telemetride tekrar yok
}
