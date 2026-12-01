// transport_stub.cpp – ESPNOW_ENABLED 0 iken transport_send: paketi seri porta ozetler.
// (Eskiden weak'ti; IDF bileseni statik kutuphane oldugu icin weak govde
// gercek espnow_tx.o'nun baglanmasini engelliyordu -> derleme bayragiyla secilir.)
#include "transport.h"
#include "config.h"

#if !ESPNOW_ENABLED

bool transport_send(const uint8_t* data, uint8_t len) {
  if (data == nullptr || len == 0) return false;

  if (data[0] == MSG_EVENT && len == sizeof(EventMsg)) {
    EventMsg m;
    memcpy(&m, data, sizeof(m));
    LOG("TX", "EVENT seq=%u evt=0x%02X active=%u sev=%u sat=%u peak=%umg ff=%ums h=%umm T=%d.%02dC len=%u",
        m.seq, m.event, m.active, m.severity, m.saturated, m.peak_mg,
        m.freefall_ms, m.est_height_mm, m.temp_cx100 / 100,
        (m.temp_cx100 < 0 ? -m.temp_cx100 : m.temp_cx100) % 100, len);
    return true;
  }

  if (data[0] == MSG_TELEMETRY && len == sizeof(TelemetryMsg)) {
#if TX_STUB_LOG_TELEMETRY
    TelemetryMsg m;
    memcpy(&m, data, sizeof(m));
    LOG("TX", "TELEM seq=%u T=%d.%02dC RH=%u.%02u%% amax=%umg flags=0x%02X",
        m.seq, m.temp_cx100 / 100,
        (m.temp_cx100 < 0 ? -m.temp_cx100 : m.temp_cx100) % 100,
        m.rh_x100 / 100, m.rh_x100 % 100, m.accel_mag_mg, m.flags);
#endif
    return true;
  }

  LOG("TX", "Bilinmeyen paket type=0x%02X len=%u", data[0], len);
  return false;
}

// ESPNOW_ENABLED 0 iken radyo hic acilmaz
void transportBegin() {
  LOG("TX", "ESPNOW_ENABLED 0 -> radyo kapali, paketler sadece seri porta ozetlenir");
}
void transportService() {}

#endif  // !ESPNOW_ENABLED
