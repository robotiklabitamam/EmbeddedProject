// gw_core.cpp – bkz. gw_core.h
// JSON'lar node3_gateway/README.md bolum 8 ve dashboard/README.md bolum 6 ile
// birebir. Sayi bicimleri tamsayi aritmetigiyle uretilir (float yuvarlama
// farki olmasin, PC ve ESP32 ayni ciktiyi versin).
#include "gw_core.h"
#include "config.h"
#include "can_protocol.h"
#include "espnow_protocol.h"
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <math.h>

// ---------------------------------------------------------------------
// Yardimcilar
// ---------------------------------------------------------------------
static GwHooks  H;
static uint32_t s_now = 0;

static void logf(const char* mod, const char* fmt, ...) {
  if (!H.log) return;
  char buf[200];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  H.log(mod, buf);
}

// Basit JSON tamponu
struct JB {
  char   b[600];
  size_t n = 0;
  void add(const char* fmt, ...) {
    if (n >= sizeof(b) - 1) return;
    va_list ap;
    va_start(ap, fmt);
    int w = vsnprintf(b + n, sizeof(b) - n, fmt, ap);
    va_end(ap);
    if (w > 0) n += (size_t)w;
    if (n > sizeof(b) - 1) n = sizeof(b) - 1;
  }
};

// value / div -> sabit ondalik metin. div = 10^dec
static void fixedStr(char* out, size_t len, int32_t value, int32_t div, int dec) {
  const char* sign = value < 0 ? "-" : "";
  uint32_t a = (uint32_t)(value < 0 ? -value : value);
  if (dec == 0) snprintf(out, len, "%s%lu", sign, (unsigned long)(a / div));
  else          snprintf(out, len, "%s%lu.%0*lu", sign, (unsigned long)(a / div), dec,
                         (unsigned long)(a % div));
}
static void tempStr(char* out, size_t len, int16_t cx100) { fixedStr(out, len, cx100, 100, 2); }
static void rhStr(char* out, size_t len, uint16_t x100)  { fixedStr(out, len, (x100 + 5) / 10, 10, 1); }
static void g1Str(char* out, size_t len, uint16_t mg)    { fixedStr(out, len, (mg + 50) / 100, 10, 1); }
static void g2Str(char* out, size_t len, uint16_t mg)    { fixedStr(out, len, (mg + 5) / 10, 100, 2); }

static void tsStr(char* out, size_t len) {
  int64_t e = H.epochMs ? H.epochMs() : -1;
  if (e < 0) snprintf(out, len, "null");
  else       snprintf(out, len, "%lld", (long long)e);
}

// Son gorulme (epoch) - saat senkron degilse null
static void lastSeenStr(char* out, size_t len, uint32_t lastSeenMs) {
  int64_t e = H.epochMs ? H.epochMs() : -1;
  if (e < 0) snprintf(out, len, "null");
  else       snprintf(out, len, "%lld", (long long)(e - (int64_t)(s_now - lastSeenMs)));
}

static void uidStr(char* out, size_t len, const uint8_t uid[4]) {
  if (!(uid[0] | uid[1] | uid[2] | uid[3])) { snprintf(out, len, "null"); return; }
  snprintf(out, len, "\"%02X%02X%02X%02X\"", uid[0], uid[1], uid[2], uid[3]);
}

static const char* B(bool v) { return v ? "true" : "false"; }

static void pub(const char* sub, const JB& j, int qos, bool retain) {
  char topic[64];
  snprintf(topic, sizeof(topic), TOPIC_ROOT "/%s", sub);
  if (H.publish) H.publish(topic, j.b, qos, retain);
}

// ---------------------------------------------------------------------
// Dugum tablosu (index: 0 = N1, 1 = N2, 2 = N4)
// ---------------------------------------------------------------------
enum { CT_ALARM = 0, CT_ENV, CT_ACCESS, CT_HB, CT_COUNT };

struct SeqTrack {
  bool     valid;
  uint16_t last;
};

struct Node {
  uint8_t     id;
  const char* link;
  uint32_t    timeoutMs;
  GwNodeView  v;
  uint32_t    lastStatusPubMs;
  SeqTrack    can[CT_COUNT];
  SeqTrack    esp;
  uint32_t    lastUptime;        // N1/N2: s, N4: ms
  bool        uptimeValid;
  float       lat[LATENCY_WINDOW];
  uint16_t    latN, latIdx;
};

static Node s_nodes[3];

static int nodeIndex(uint8_t id) {
  switch (id) { case 1: return 0; case 2: return 1; case 4: return 2; default: return -1; }
}
static Node* nodeById(uint8_t id) {
  int i = nodeIndex(id);
  return i < 0 ? nullptr : &s_nodes[i];
}

const GwNodeView& gwNode(uint8_t n) {
  static GwNodeView empty = {};
  Node* nd = nodeById(n);
  return nd ? nd->v : empty;
}

// ---------------------------------------------------------------------
// Durum (status) yayini
// ---------------------------------------------------------------------
static void publishStatus(Node& n) {
  if (n.v.state == GW_UNKNOWN) return;
  char ls[24];
  lastSeenStr(ls, sizeof(ls), n.v.lastSeenMs);
  JB j;
  j.add("{\"node\":%u,\"state\":\"%s\",\"last_seen\":%s,\"flags\":{", n.id,
        n.v.state == GW_ONLINE ? "ONLINE" : "OFFLINE", n.v.everSeen ? ls : "null");
  uint8_t f = n.v.flags;
  if (n.id == 1) {
    j.add("\"temp_alarm\":%s,\"sd_fault\":%s,\"sensor_fault\":%s", B(f & N1F_TEMP_ALARM),
          B(f & N1F_SD_FAULT), B(f & N1F_SENSOR_FAULT));
  } else if (n.id == 2) {
    j.add("\"door_open\":%s,\"alarm\":%s,\"granted\":%s,\"rfid_fault\":%s", B(f & N2F_DOOR_OPEN),
          B(f & N2F_ALARM), B(f & N2F_GRANTED), B(f & N2F_RFID_FAULT));
  } else {
    j.add("\"temp_alarm\":%s,\"flipped\":%s,\"imu_fault\":%s,\"env_fault\":%s",
          B(f & TFLAG_TEMP_ALARM), B(f & TFLAG_FLIPPED), B(f & TFLAG_IMU_FAULT),
          B(f & TFLAG_ENV_FAULT));
  }
  j.add("}}");
  char sub[24];
  snprintf(sub, sizeof(sub), "node/%u/status", n.id);
  pub(sub, j, 1, true);
  n.lastStatusPubMs = s_now;
}

static void setState(Node& n, GwNodeState st) {
  if (n.v.state == st) return;
  static const char* names[] = {"UNKNOWN", "ONLINE", "OFFLINE"};
  logf("MON", "Node %u %s -> %s", n.id, names[n.v.state], names[st]);
  n.v.state = st;
  publishStatus(n);
}

// Dugumden mesaj geldi
static void touch(Node& n) {
  n.v.rx++;
  n.v.lastSeenMs = s_now;
  n.v.everSeen   = true;
  setState(n, GW_ONLINE);
}

static void setFlags(Node& n, uint8_t f) {
  if (n.v.flags == f) return;
  n.v.flags = f;
  publishStatus(n);
}

// ---------------------------------------------------------------------
// seq takibi. false -> tekrar (duplicate) paket, islenmez.
// ---------------------------------------------------------------------
static bool seq8(Node& n, int type, uint8_t seq) {
  SeqTrack& t = n.can[type];
  if (!t.valid) { t.valid = true; t.last = seq; return true; }
  if (seq == (uint8_t)t.last) return false;
  uint8_t diff = (uint8_t)(seq - (uint8_t)(t.last + 1));
  if (diff < 128) n.v.lost += diff;
  else logf("MON", "Node %u seq geri atladi (%u -> %u), sayac sifirlandi", n.id, t.last, seq);
  t.last = seq;
  return true;
}

static bool seq16(Node& n, uint16_t seq, uint32_t uptime_ms) {
  SeqTrack& t = n.esp;
  if (t.valid && n.uptimeValid && uptime_ms < n.lastUptime) {
    logf("MON", "Node %u yeniden basladi (uptime %lu -> %lu ms), seq sifirlandi", n.id,
         (unsigned long)n.lastUptime, (unsigned long)uptime_ms);
    t.valid = false;
  }
  n.lastUptime  = uptime_ms;
  n.uptimeValid = true;
  if (!t.valid) { t.valid = true; t.last = seq; return true; }
  if (seq == t.last) return false;
  uint16_t diff = (uint16_t)(seq - (uint16_t)(t.last + 1));
  if (diff < 0x8000) n.v.lost += diff;
  else logf("MON", "Node %u seq geri atladi (%u -> %u)", n.id, t.last, seq);
  t.last = seq;
  return true;
}

// ---------------------------------------------------------------------
// Alarm tablosu
// ---------------------------------------------------------------------
struct AlarmEntry {
  uint8_t     node;
  const char* code;
  bool        active;
};
static AlarmEntry s_alarms[24];
static uint8_t    s_alarmCount = 0;
static char       s_lastAlarm[32] = "";
static char       s_lastMomentary[32] = "";
static uint32_t   s_lastMomentaryMs = 0;
constexpr uint32_t MOMENTARY_SHOW_MS = 10000;

static AlarmEntry* alarmEntry(uint8_t node, const char* code) {
  for (uint8_t i = 0; i < s_alarmCount; i++)
    if (s_alarms[i].node == node && strcmp(s_alarms[i].code, code) == 0) return &s_alarms[i];
  if (s_alarmCount >= sizeof(s_alarms) / sizeof(s_alarms[0])) return nullptr;
  s_alarms[s_alarmCount] = {node, code, false};
  return &s_alarms[s_alarmCount++];
}

static void refreshLastAlarm() {
  s_lastAlarm[0] = 0;
  for (int i = s_alarmCount - 1; i >= 0; i--) {
    if (s_alarms[i].active) {
      snprintf(s_lastAlarm, sizeof(s_lastAlarm), "N%u %s", s_alarms[i].node, s_alarms[i].code);
      return;
    }
  }
}

const char* gwLastActiveAlarm() {
  if (s_lastMomentary[0] && s_now - s_lastMomentaryMs < MOMENTARY_SHOW_MS) return s_lastMomentary;
  return s_lastAlarm[0] ? s_lastAlarm : nullptr;
}

// value: nullptr -> null. severity: 0 -> alan yok
static void publishAlarm(uint8_t node, const char* code, bool active, bool momentary,
                         const char* uid, const char* value, uint8_t severity, int seq) {
  bool repeat = false;
  if (momentary) {
    snprintf(s_lastMomentary, sizeof(s_lastMomentary), "N%u %s", node, code);
    s_lastMomentaryMs = s_now;
  } else {
    AlarmEntry* e = alarmEntry(node, code);
    if (e) {
      repeat    = e->active && active;
      e->active = active;
      // listede en sona tasi (en yeni aktif alarm OLED'de gorunsun)
      if (active && !repeat) {
        AlarmEntry tmp = *e;
        size_t idx = (size_t)(e - s_alarms);
        memmove(&s_alarms[idx], &s_alarms[idx + 1], (s_alarmCount - idx - 1) * sizeof(AlarmEntry));
        s_alarms[s_alarmCount - 1] = tmp;
      }
    }
    refreshLastAlarm();
  }

  char ts[24];
  tsStr(ts, sizeof(ts));
  JB j;
  j.add("{\"node\":%u,\"code\":\"%s\",\"active\":%s,\"uid\":%s,\"value\":%s", node, code,
        B(active), uid ? uid : "null", value ? value : "null");
  if (severity) j.add(",\"severity\":%u", severity);
  if (seq >= 0) j.add(",\"seq\":%d", seq);
  else          j.add(",\"seq\":null");
  j.add(",\"ts\":%s}", ts);
  pub("alarm", j, 1, false);
  logf("ALARM", "N%u %s active=%d%s", node, code, active ? 1 : 0, repeat ? " (tekrar)" : "");
}

// ---------------------------------------------------------------------
// Gecikme (PING/PONG)
// ---------------------------------------------------------------------
struct PingState {
  bool     pending;
  uint8_t  target;
  uint16_t seq;
  uint32_t tSendUs;
  uint32_t sentMs;
};
static PingState s_ping = {};
static uint16_t  s_pingSeq = 0;
static uint8_t   s_pingRr  = 0;
static uint32_t  s_lastPingMs = 0;

static void addLatency(Node& n, uint32_t rttUs) {
  float oneWayMs = rttUs / 2000.0f;
  n.lat[n.latIdx] = oneWayMs;
  n.latIdx = (uint16_t)((n.latIdx + 1) % LATENCY_WINDOW);
  if (n.latN < LATENCY_WINDOW) n.latN++;
  float sum = 0, mx = 0;
  for (uint16_t i = 0; i < n.latN; i++) {
    sum += n.lat[i];
    if (n.lat[i] > mx) mx = n.lat[i];
  }
  n.v.latAvgMs = sum / n.latN;
  n.v.latMaxMs = mx;
#if LATENCY_LOG
  char line[64];
  snprintf(line, sizeof(line), "%u;%s;%lu;%lu", n.id, n.link, (unsigned long)rttUs,
           (unsigned long)(rttUs / 2));
  if (H.log) H.log(nullptr, line);
#endif
}

static void onPong(uint8_t node, uint16_t seq, uint32_t tSendUs, uint32_t now_us) {
  if (!s_ping.pending || s_ping.target != node) return;
  bool seqOk = node == 4 ? seq == s_ping.seq : (uint8_t)seq == (uint8_t)s_ping.seq;
  if (!seqOk || tSendUs != s_ping.tSendUs) return;
  s_ping.pending = false;
  Node* n = nodeById(node);
  if (n) addLatency(*n, now_us - tSendUs);
}

static void pingService(uint32_t now_us) {
#if PING_ENABLED
  if (s_ping.pending && s_now - s_ping.sentMs >= PING_TIMEOUT_MS) {
    s_ping.pending = false;
    Node* n = nodeById(s_ping.target);
    if (n) n->v.pingLost++;
  }
  if (s_ping.pending || s_now - s_lastPingMs < PING_INTERVAL_MS) return;
  s_lastPingMs = s_now;
  static const uint8_t order[3] = {1, 2, 4};
  for (int k = 0; k < 3; k++) {
    uint8_t id = order[s_pingRr];
    s_pingRr = (uint8_t)((s_pingRr + 1) % 3);
    Node* n = nodeById(id);
    if (!n || n->v.state != GW_ONLINE) continue;
    uint16_t seq = ++s_pingSeq;
    bool ok = id == 4 ? (H.sendEspnowPing && H.sendEspnowPing(seq, now_us))
                      : (H.sendCanPing && H.sendCanPing(id, now_us, (uint8_t)seq));
    if (ok) {
      s_ping  = {true, id, seq, now_us, s_now};
      n->v.pingSent++;
    }
    return;
  }
#else
  (void)now_us;
#endif
}

// ---------------------------------------------------------------------
// CAN alimi
// ---------------------------------------------------------------------
static uint32_t s_unknownCan = 0;
static uint16_t s_unknownIds[8];
static uint8_t  s_unknownIdN = 0;
static uint32_t s_badEspnow  = 0;

static void unknownCan(uint16_t id, const char* why) {
  s_unknownCan++;
  for (uint8_t i = 0; i < s_unknownIdN; i++) if (s_unknownIds[i] == id) return;
  if (s_unknownIdN < 8) s_unknownIds[s_unknownIdN++] = id;
  logf("CAN", "Tanimsiz/bozuk cerceve 0x%03X (%s) - atildi (bu ID icin bir kez yazilir)", id, why);
}

static void canAlarm(const uint8_t* d) {
  CanAlarm a = canUnpackAlarm(d);
  Node* n = (a.node_id == 1 || a.node_id == 2) ? nodeById(a.node_id) : nullptr;
  if (!n) { unknownCan(CAN_ID_ALARM, "node_id"); return; }
  touch(*n);
  if (!seq8(*n, CT_ALARM, a.seq)) return;
  const char* code = canAlarmName(a.code);
  if (!code) { unknownCan(CAN_ID_ALARM, "alarm kodu"); return; }

  char val[16], uid[16];
  const char* valp = nullptr;
  const char* uidp = nullptr;
  bool momentary = a.code == CAN_ALM_UNKNOWN_CARD;
  if (a.node_id == 1 && (a.code == CAN_ALM_TEMP_HIGH || a.code == CAN_ALM_TEMP_LOW)) {
    tempStr(val, sizeof(val), canAlarmTempCx100(a));
    valp = val;
  }
  if (a.node_id == 2) {
    uidStr(uid, sizeof(uid), a.detail);
    uidp = uid;
  }
  publishAlarm(a.node_id, code, a.active != 0, momentary, uidp, valp, 0, a.seq);
}

static void canEnv(const uint8_t* d) {
  Node& n = s_nodes[0];
  touch(n);
  CanEnv e = canUnpackEnv(d);
  if (!seq8(n, CT_ENV, e.seq)) return;
  n.v.hasTemp   = true;
  n.v.tempCx100 = e.temp_cx100;
  n.v.rhX100    = e.rh_x100;
  char t[16], rh[16], ts[24];
  tempStr(t, sizeof(t), e.temp_cx100);
  rhStr(rh, sizeof(rh), e.rh_x100);
  tsStr(ts, sizeof(ts));
  JB j;
  j.add("{\"node\":1,\"temp_c\":%s,\"rh\":%s,\"seq\":%u,\"ts\":%s}", t, rh, e.seq, ts);
  pub("node/1/telemetry", j, 0, false);
}

static void canAccess(const uint8_t* d) {
  Node& n = s_nodes[1];
  touch(n);
  CanAccess a = canUnpackAccess(d);
  if (!seq8(n, CT_ACCESS, a.seq)) return;
  const char* ev = canAccessName(a.event);
  if (!ev) { unknownCan(CAN_ID_N2_ACCESS, "olay kodu"); return; }
  n.v.door = a.door ? 1 : 0;
  char uid[16], ts[24], idx[8];
  uidStr(uid, sizeof(uid), a.uid);
  tsStr(ts, sizeof(ts));
  if (a.user_idx == CAN_USER_IDX_UNKNOWN) snprintf(idx, sizeof(idx), "null");
  else                                    snprintf(idx, sizeof(idx), "%u", a.user_idx);
  JB j;
  j.add("{\"node\":2,\"event\":\"%s\",\"uid\":%s,\"user_idx\":%s,\"door\":\"%s\",\"seq\":%u,\"ts\":%s}",
        ev, uid, idx, a.door ? "OPEN" : "CLOSED", a.seq, ts);
  pub("node/2/access", j, 1, false);
  logf("ACC", "%s uid=%s user=%s kapi=%s", ev, uid, idx, a.door ? "ACIK" : "KAPALI");
}

static void canHeartbeat(uint16_t id, const uint8_t* d) {
  CanHeartbeat hb = canUnpackHeartbeat(d);
  uint8_t node = (uint8_t)(id - CAN_ID_HB_BASE);
  Node* n = (node == 1 || node == 2) ? nodeById(node) : nullptr;
  if (!n) return;                         // 0x303 = kendimiz
  touch(*n);
  if (n->uptimeValid && hb.uptime_s + 2 < n->lastUptime) {
    logf("MON", "Node %u yeniden basladi (uptime %lu -> %lu s), seq sayaclari sifirlandi", node,
         (unsigned long)n->lastUptime, (unsigned long)hb.uptime_s);
    for (auto& t : n->can) t.valid = false;
  }
  n->lastUptime  = hb.uptime_s;
  n->uptimeValid = true;
  if (!seq8(*n, CT_HB, hb.seq)) return;

  uint8_t old = n->v.flags;
  if (node == 2) n->v.door = (hb.flags & N2F_DOOR_OPEN) ? 1 : 0;
  setFlags(*n, hb.flags);
  // Node 2 RFID hatasi (bit3) -> SENSOR_FAULT (node 2)
  if (node == 2 && ((old ^ hb.flags) & N2F_RFID_FAULT)) {
    publishAlarm(2, "SENSOR_FAULT", (hb.flags & N2F_RFID_FAULT) != 0, false, nullptr, nullptr, 0, -1);
  }
}

void gwOnCanFrame(uint16_t id, const uint8_t* d, uint8_t dlc, uint32_t now_ms, uint32_t now_us) {
  s_now = now_ms;
  if (dlc != CAN_DLC) { unknownCan(id, "DLC != 8"); return; }
  switch (id) {
    case CAN_ID_ALARM:     canAlarm(d); break;
    case CAN_ID_N1_ENV:    canEnv(d); break;
    case CAN_ID_N2_ACCESS: canAccess(d); break;
    case CAN_ID_HB_N1:
    case CAN_ID_HB_N2:
    case CAN_ID_HB_N3:     canHeartbeat(id, d); break;
    case CAN_ID_PING:      break;                       // baska bir gateway? yok say
    case CAN_ID_PONG_N1:
    case CAN_ID_PONG_N2: {
      uint8_t node = (uint8_t)(id - CAN_ID_PONG_BASE);
      Node* n = nodeById(node);
      if (n) touch(*n);
      CanPing p = canUnpackPing(d);
      if (p.target_node == node) onPong(node, p.ping_seq, p.t_send_us, now_us);
      break;
    }
    default: unknownCan(id, "ID tabloda yok"); break;
  }
}

// ---------------------------------------------------------------------
// ESP-NOW alimi (Node 4)
// ---------------------------------------------------------------------
static void badEspnow(const char* why, int len, uint8_t type) {
  s_badEspnow++;
  logf("ESPNOW", "Gecersiz paket (%s) type=0x%02X len=%d - atildi", why, type, len);
}

static void n4Telemetry(const TelemetryMsg& m, int rssi) {
  Node& n = s_nodes[2];
  touch(n);
  n.v.rssiEma = (n.v.rssiEma == 0) ? (float)rssi
                                   : RSSI_EMA_ALPHA * rssi + (1 - RSSI_EMA_ALPHA) * n.v.rssiEma;
  if (!seq16(n, m.seq, m.uptime_ms)) return;
  n.v.hasTemp   = true;
  n.v.tempCx100 = m.temp_cx100;
  n.v.rhX100    = m.rh_x100;
  setFlags(n, m.flags);
  char t[16], rh[16], g[16], ts[24];
  tempStr(t, sizeof(t), m.temp_cx100);
  rhStr(rh, sizeof(rh), m.rh_x100);
  g2Str(g, sizeof(g), m.accel_mag_mg);
  tsStr(ts, sizeof(ts));
  JB j;
  j.add("{\"node\":4,\"temp_c\":%s,\"rh\":%s,\"accel_peak_g\":%s,\"flags\":{\"temp_alarm\":%s,"
        "\"flipped\":%s,\"imu_fault\":%s,\"env_fault\":%s},\"seq\":%u,\"ts\":%s}",
        t, rh, g, B(m.flags & TFLAG_TEMP_ALARM), B(m.flags & TFLAG_FLIPPED),
        B(m.flags & TFLAG_IMU_FAULT), B(m.flags & TFLAG_ENV_FAULT), m.seq, ts);
  pub("node/4/telemetry", j, 0, false);
}

static void n4Event(const EventMsg& m, int rssi) {
  Node& n = s_nodes[2];
  touch(n);
  n.v.rssiEma = (n.v.rssiEma == 0) ? (float)rssi
                                   : RSSI_EMA_ALPHA * rssi + (1 - RSSI_EMA_ALPHA) * n.v.rssiEma;
  if (!seq16(n, m.seq, m.uptime_ms)) {
    logf("ESPNOW", "Tekrar gelen olay paketi seq=%u atildi", m.seq);
    return;
  }
  const char* ev = espnowEventName(m.event);
  if (!ev) { badEspnow("olay kodu", sizeof(m), m.event); return; }

  bool isImpact = m.event == EVT_SHOCK || m.event == EVT_DROP;
  bool active   = isImpact ? true : m.active != 0;
  char pk[16], t[16], ts[24], ff[16], h[16];
  g1Str(pk, sizeof(pk), m.peak_mg);
  tempStr(t, sizeof(t), m.temp_cx100);
  tsStr(ts, sizeof(ts));
  if (m.event == EVT_DROP) {
    snprintf(ff, sizeof(ff), "%u", m.freefall_ms);
    snprintf(h, sizeof(h), "%u", m.est_height_mm / 10);
  } else {
    snprintf(ff, sizeof(ff), "null");
    snprintf(h, sizeof(h), "null");
  }
  JB j;
  j.add("{\"node\":4,\"event\":\"%s\",\"active\":%s,\"severity\":%u,\"saturated\":%s,"
        "\"peak_g\":%s,\"freefall_ms\":%s,\"est_height_cm\":%s,\"temp_c\":%s,\"seq\":%u,\"ts\":%s}",
        ev, B(active), m.severity, B(m.saturated), isImpact ? pk : "null", ff, h, t, m.seq, ts);
  pub("node/4/event", j, 1, false);
  logf("N4", "EVENT %s active=%d sev=%u peak=%sg h=%scm T=%sC", ev, active ? 1 : 0, m.severity,
       pk, h, t);

  // Alarm esleme (README bolum 8.3)
  switch (m.event) {
    case EVT_TEMP_HIGH:
      publishAlarm(4, "TRANSPORT_TEMP_HIGH", active, false, nullptr, t, 0, m.seq); break;
    case EVT_TEMP_LOW:
      publishAlarm(4, "TRANSPORT_TEMP_LOW", active, false, nullptr, t, 0, m.seq); break;
    case EVT_DROP:
      publishAlarm(4, "TRANSPORT_DROP", true, true, nullptr, h, m.severity ? m.severity : 1, m.seq);
      break;
    case EVT_SHOCK:
      if (m.severity >= 2)
        publishAlarm(4, "TRANSPORT_SHOCK", true, true, nullptr, pk, m.severity, m.seq);
      break;
    case EVT_FLIP:
      publishAlarm(4, "TRANSPORT_FLIP", active, false, nullptr, nullptr, 0, m.seq); break;
    case EVT_SENSOR_FAULT:
      publishAlarm(4, "SENSOR_FAULT", active, false, nullptr, nullptr, 0, m.seq); break;
  }
}

void gwOnEspnow(const uint8_t* mac, const uint8_t* data, int len, int rssi,
                uint32_t now_ms, uint32_t now_us) {
  (void)mac;
  s_now = now_ms;
  if (len < 1) { badEspnow("bos", len, 0); return; }
  uint8_t type = data[0];
  switch (type) {
    case MSG_TELEMETRY: {
      if (len != (int)sizeof(TelemetryMsg)) { badEspnow("boyut", len, type); return; }
      TelemetryMsg m;
      memcpy(&m, data, sizeof(m));
      if (m.node_id != 4) { badEspnow("node_id", len, type); return; }
      n4Telemetry(m, rssi);
      break;
    }
    case MSG_EVENT: {
      if (len != (int)sizeof(EventMsg)) { badEspnow("boyut", len, type); return; }
      EventMsg m;
      memcpy(&m, data, sizeof(m));
      if (m.node_id != 4) { badEspnow("node_id", len, type); return; }
      n4Event(m, rssi);
      break;
    }
    case MSG_PONG: {
      if (len != (int)sizeof(PingMsg)) { badEspnow("boyut", len, type); return; }
      PingMsg m;
      memcpy(&m, data, sizeof(m));
      touch(s_nodes[2]);
      onPong(4, m.seq, m.t_send_us, now_us);
      break;
    }
    default: badEspnow("msg_type", len, type); break;
  }
}

// ---------------------------------------------------------------------
// Gateway durumu, CAN durumu, istatistik
// ---------------------------------------------------------------------
static char     s_busState[16] = "OK";
static uint32_t s_txErr = 0, s_rxErr = 0;
static bool     s_wifi = false, s_mqtt = false, s_espnow = false;
static int      s_wifiRssi = 0;
static uint32_t s_lastStatsMs = 0;
static uint32_t s_bootMs = 0;
static bool     s_busOff = false;

void gwSetCanStatus(const char* busState, uint32_t txErr, uint32_t rxErr) {
  snprintf(s_busState, sizeof(s_busState), "%s", busState);
  s_txErr = txErr;
  s_rxErr = rxErr;
}

void gwSetCanBusOff(bool busOff) {
  if (busOff == s_busOff) return;
  s_busOff = busOff;
  publishAlarm(3, "CAN_BUS_OFF", busOff, false, nullptr, nullptr, 0, -1);
}

void gwSetLinks(bool wifi, bool mqtt, bool espnow, int wifiRssi) {
  s_wifi = wifi; s_mqtt = mqtt; s_espnow = espnow; s_wifiRssi = wifiRssi;
}

uint8_t gwLinkFlags() {
  return (s_wifi ? N3F_WIFI : 0) | (s_mqtt ? N3F_MQTT : 0) | (s_espnow ? N3F_ESPNOW : 0);
}

void gwPublishGatewayStatus() {
  char ts[24];
  tsStr(ts, sizeof(ts));
  JB j;
  j.add("{\"online\":true,\"uptime_s\":%lu", (unsigned long)((s_now - s_bootMs) / 1000));
  if (s_wifi) j.add(",\"wifi_rssi\":%d", s_wifiRssi);
  j.add(",\"ts\":%s}", ts);
  pub("gateway/status", j, 1, true);
}

static void latStr(char* out, size_t len, float v) {
  if (isnan(v)) { snprintf(out, len, "null"); return; }
  fixedStr(out, len, (int32_t)(v * 10.0f + 0.5f), 10, 1);
}

static void publishStats() {
  char ts[24];
  tsStr(ts, sizeof(ts));
  JB j;
  j.add("{\"per_node\":{");
  bool first = true;
  for (auto& n : s_nodes) {
    char avg[16], mx[16];
    latStr(avg, sizeof(avg), n.v.latAvgMs);
    latStr(mx, sizeof(mx), n.v.latMaxMs);
    j.add("%s\"%u\":{\"link\":\"%s\",\"rx\":%lu,\"lost\":%lu,\"latency_ms_avg\":%s,"
          "\"latency_ms_max\":%s,\"ping_sent\":%lu,\"ping_lost\":%lu",
          first ? "" : ",", n.id, n.link, (unsigned long)n.v.rx, (unsigned long)n.v.lost, avg, mx,
          (unsigned long)n.v.pingSent, (unsigned long)n.v.pingLost);
    if (n.id == 4 && n.v.everSeen) j.add(",\"rssi\":%d", (int)lroundf(n.v.rssiEma));
    j.add("}");
    first = false;
  }
  j.add("},\"can\":{\"bus_state\":\"%s\",\"tx_err\":%lu,\"rx_err\":%lu},\"ts\":%s}", s_busState,
        (unsigned long)s_txErr, (unsigned long)s_rxErr, ts);
  pub("stats", j, 0, false);
}

void gwRepublishAll() {
  for (auto& n : s_nodes) publishStatus(n);
  gwPublishGatewayStatus();
}

// ---------------------------------------------------------------------
// Baslatma ve periyodik isler
// ---------------------------------------------------------------------
void gwInit(const GwHooks& hooks, uint32_t now_ms) {
  H = hooks;
  s_now = s_bootMs = s_lastStatsMs = s_lastPingMs = now_ms;
  const uint8_t ids[3] = {1, 2, 4};
  for (int i = 0; i < 3; i++) {
    Node& n = s_nodes[i];
    memset(&n, 0, sizeof(n));
    n.id        = ids[i];
    n.link      = ids[i] == 4 ? "ESP-NOW" : "CAN";
    n.timeoutMs = ids[i] == 4 ? NODE_TIMEOUT_ESPNOW_MS : NODE_TIMEOUT_CAN_MS;
    n.v.state   = GW_UNKNOWN;
    n.v.latAvgMs = n.v.latMaxMs = NAN;
    n.lastStatusPubMs = now_ms;
  }
  s_alarmCount = 0;
  s_lastAlarm[0] = s_lastMomentary[0] = 0;
  s_ping = {};
}

void gwTick(uint32_t now_ms, uint32_t now_us) {
  s_now = now_ms;
  for (auto& n : s_nodes) {
    // Zaman asimi: hic gorulmemis dugum de acilistan timeout sonra OFFLINE olur
    uint32_t ref = n.v.everSeen ? n.v.lastSeenMs : s_bootMs;
    if (n.v.state != GW_OFFLINE && now_ms - ref >= n.timeoutMs) setState(n, GW_OFFLINE);
    if (n.v.state != GW_UNKNOWN && now_ms - n.lastStatusPubMs >= STATUS_REPUBLISH_MS)
      publishStatus(n);
  }
  pingService(now_us);
  if (now_ms - s_lastStatsMs >= STATS_MS) {
    s_lastStatsMs = now_ms;
    publishStats();
    gwPublishGatewayStatus();
  }
}

uint32_t gwUnknownCanCount() { return s_unknownCan; }
uint32_t gwBadEspnowCount()  { return s_badEspnow; }
