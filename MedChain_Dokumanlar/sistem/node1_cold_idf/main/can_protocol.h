// =====================================================================
//  MedChain · can_protocol.h  —  CAN mesaj sozlesmesi (TUM CAN dugumleri)
//  Kaynak: can_bus/README.md bolum 5–6.  SAF C++ (ESP-IDF / Arduino'ya
//  bagimli degil): Node 1, Node 2, Node 3 ve PC mock testi ayni dosyayi
//  kullanir. Formatta degisiklik olursa SADECE bu dosya degisir ve diger
//  projelere aynen kopyalanir (MedChain_Dokumanlar/sistem/guncelle.sh).
//
//  Tum cok byte'li alanlar little-endian, DLC her zaman 8, kullanilmayan
//  byte'lar 0.
// =====================================================================
#pragma once
#include <stdint.h>
#include <string.h>

// ---------------------------------------------------------------------
// ID haritasi (kucuk ID = yuksek oncelik)
// ---------------------------------------------------------------------
enum : uint16_t {
  CAN_ID_ALARM     = 0x010,
  CAN_ID_N1_ENV    = 0x100,
  CAN_ID_N2_ACCESS = 0x200,
  CAN_ID_HB_BASE   = 0x300,   // 0x300 + node_id  (0x301, 0x302, 0x303)
  CAN_ID_HB_N1     = 0x301,
  CAN_ID_HB_N2     = 0x302,
  CAN_ID_HB_N3     = 0x303,
  CAN_ID_PING      = 0x700,
  CAN_ID_PONG_BASE = 0x710,   // 0x710 + node_id  (0x711, 0x712)
  CAN_ID_PONG_N1   = 0x711,
  CAN_ID_PONG_N2   = 0x712,
};

constexpr uint8_t CAN_DLC = 8;

// ---------------------------------------------------------------------
// Alarm kodlari (0x010 byte 1)
// ---------------------------------------------------------------------
enum : uint8_t {
  CAN_ALM_TEMP_HIGH      = 0x01,   // Node 1
  CAN_ALM_TEMP_LOW       = 0x02,   // Node 1
  CAN_ALM_SENSOR_FAULT   = 0x0F,   // Node 1
  CAN_ALM_UNKNOWN_CARD   = 0x10,   // Node 2 (anlik, active hep 1)
  CAN_ALM_FORCED_OPEN    = 0x11,   // Node 2
  CAN_ALM_DOOR_LEFT_OPEN = 0x12,   // Node 2
};

// ---------------------------------------------------------------------
// Erisim olaylari (0x200 byte 0)
// ---------------------------------------------------------------------
enum : uint8_t {
  CAN_ACC_CARD_OK          = 1,
  CAN_ACC_CARD_DENIED      = 2,
  CAN_ACC_DOOR_OPEN_AUTH   = 3,
  CAN_ACC_DOOR_CLOSED      = 4,
  CAN_ACC_GRANT_TIMEOUT    = 5,
  CAN_ACC_DOOR_OPEN_FORCED = 6,
  CAN_ACC_ALARM_ACK        = 7,
};

constexpr uint8_t CAN_USER_IDX_UNKNOWN = 0xFF;

// ---------------------------------------------------------------------
// Heartbeat / telemetri bayrak bitleri
// ---------------------------------------------------------------------
enum : uint8_t {   // Node 1 (0x301 flags, 0x100 flags)
  N1F_TEMP_ALARM   = 1 << 0,
  N1F_SD_FAULT     = 1 << 1,
  N1F_SENSOR_FAULT = 1 << 2,
};
enum : uint8_t {   // Node 2 (0x302 flags)
  N2F_DOOR_OPEN  = 1 << 0,
  N2F_ALARM      = 1 << 1,
  N2F_GRANTED    = 1 << 2,
  N2F_RFID_FAULT = 1 << 3,
};
enum : uint8_t {   // Node 3 (0x303 flags)
  N3F_WIFI   = 1 << 0,
  N3F_MQTT   = 1 << 1,
  N3F_ESPNOW = 1 << 2,
};

// ---------------------------------------------------------------------
// Little-endian yardimcilari
// ---------------------------------------------------------------------
static inline void canPutU16(uint8_t* p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static inline void canPutU32(uint8_t* p, uint32_t v) {
  p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}
static inline uint16_t canGetU16(const uint8_t* p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static inline uint32_t canGetU32(const uint8_t* p) {
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

// ---------------------------------------------------------------------
// 0x010 ALARM
// ---------------------------------------------------------------------
struct CanAlarm {
  uint8_t node_id;
  uint8_t code;
  uint8_t active;
  uint8_t detail[4];   // N1: [0..1] temp_cx100 (int16 LE) · N2: uid[0..3]
  uint8_t seq;
};
static inline void canPackAlarm(const CanAlarm& m, uint8_t out[8]) {
  out[0] = m.node_id; out[1] = m.code; out[2] = m.active;
  memcpy(out + 3, m.detail, 4);
  out[7] = m.seq;
}
static inline CanAlarm canUnpackAlarm(const uint8_t in[8]) {
  CanAlarm m;
  m.node_id = in[0]; m.code = in[1]; m.active = in[2];
  memcpy(m.detail, in + 3, 4);
  m.seq = in[7];
  return m;
}
static inline int16_t canAlarmTempCx100(const CanAlarm& m) { return (int16_t)canGetU16(m.detail); }
static inline void canAlarmSetTemp(CanAlarm& m, int16_t t) {
  memset(m.detail, 0, 4);
  canPutU16(m.detail, (uint16_t)t);
}

// ---------------------------------------------------------------------
// 0x100 Node 1 sicaklik + nem
// ---------------------------------------------------------------------
struct CanEnv {
  int16_t  temp_cx100;
  uint16_t rh_x100;
  uint8_t  flags;
  uint8_t  seq;
};
static inline void canPackEnv(const CanEnv& m, uint8_t out[8]) {
  memset(out, 0, 8);
  canPutU16(out, (uint16_t)m.temp_cx100);
  canPutU16(out + 2, m.rh_x100);
  out[4] = m.flags;
  out[7] = m.seq;
}
static inline CanEnv canUnpackEnv(const uint8_t in[8]) {
  CanEnv m;
  m.temp_cx100 = (int16_t)canGetU16(in);
  m.rh_x100    = canGetU16(in + 2);
  m.flags      = in[4];
  m.seq        = in[7];
  return m;
}

// ---------------------------------------------------------------------
// 0x200 Node 2 erisim olayi
// ---------------------------------------------------------------------
struct CanAccess {
  uint8_t event;
  uint8_t uid[4];
  uint8_t user_idx;
  uint8_t door;      // 0 kapali, 1 acik
  uint8_t seq;
};
static inline void canPackAccess(const CanAccess& m, uint8_t out[8]) {
  out[0] = m.event;
  memcpy(out + 1, m.uid, 4);
  out[5] = m.user_idx; out[6] = m.door; out[7] = m.seq;
}
static inline CanAccess canUnpackAccess(const uint8_t in[8]) {
  CanAccess m;
  m.event = in[0];
  memcpy(m.uid, in + 1, 4);
  m.user_idx = in[5]; m.door = in[6]; m.seq = in[7];
  return m;
}

// ---------------------------------------------------------------------
// 0x301 / 0x302 / 0x303 Heartbeat
// ---------------------------------------------------------------------
struct CanHeartbeat {
  uint8_t  node_id;
  uint8_t  flags;
  uint32_t uptime_s;
  uint8_t  tx_err;
  uint8_t  seq;
};
static inline void canPackHeartbeat(const CanHeartbeat& m, uint8_t out[8]) {
  out[0] = m.node_id; out[1] = m.flags;
  canPutU32(out + 2, m.uptime_s);
  out[6] = m.tx_err; out[7] = m.seq;
}
static inline CanHeartbeat canUnpackHeartbeat(const uint8_t in[8]) {
  CanHeartbeat m;
  m.node_id = in[0]; m.flags = in[1];
  m.uptime_s = canGetU32(in + 2);
  m.tx_err = in[6]; m.seq = in[7];
  return m;
}

// ---------------------------------------------------------------------
// 0x700 PING / 0x71x PONG (PONG = PING payload'i aynen)
// ---------------------------------------------------------------------
struct CanPing {
  uint8_t  target_node;
  uint32_t t_send_us;
  uint8_t  ping_seq;
};
static inline void canPackPing(const CanPing& m, uint8_t out[8]) {
  memset(out, 0, 8);
  out[0] = m.target_node;
  canPutU32(out + 1, m.t_send_us);
  out[7] = m.ping_seq;
}
static inline CanPing canUnpackPing(const uint8_t in[8]) {
  CanPing m;
  m.target_node = in[0];
  m.t_send_us   = canGetU32(in + 1);
  m.ping_seq    = in[7];
  return m;
}

// ---------------------------------------------------------------------
// Isimler (log / JSON icin)
// ---------------------------------------------------------------------
static inline const char* canAlarmName(uint8_t code) {
  switch (code) {
    case CAN_ALM_TEMP_HIGH:      return "TEMP_HIGH";
    case CAN_ALM_TEMP_LOW:       return "TEMP_LOW";
    case CAN_ALM_SENSOR_FAULT:   return "SENSOR_FAULT";
    case CAN_ALM_UNKNOWN_CARD:   return "UNKNOWN_CARD";
    case CAN_ALM_FORCED_OPEN:    return "FORCED_OPEN";
    case CAN_ALM_DOOR_LEFT_OPEN: return "DOOR_LEFT_OPEN";
    default:                     return nullptr;
  }
}

static inline const char* canAccessName(uint8_t ev) {
  switch (ev) {
    case CAN_ACC_CARD_OK:          return "CARD_OK";
    case CAN_ACC_CARD_DENIED:      return "CARD_DENIED";
    case CAN_ACC_DOOR_OPEN_AUTH:   return "DOOR_OPEN_AUTH";
    case CAN_ACC_DOOR_CLOSED:      return "DOOR_CLOSED";
    case CAN_ACC_GRANT_TIMEOUT:    return "GRANT_TIMEOUT";
    case CAN_ACC_DOOR_OPEN_FORCED: return "DOOR_OPEN_FORCED";
    case CAN_ACC_ALARM_ACK:        return "ALARM_ACK";
    default:                       return nullptr;
  }
}
