// =====================================================================
//  MedChain · PC mock testi – Node 1, Node 2, Node 4 simulatoru + GERCEK
//  gateway cekirdegi (Gateway/node3_gateway_idf/main/gw_core.cpp).
//
//  Donanim yokken (Node 1 ve Raspberry Pi henuz yok) tum sistemi uctan uca
//  dener: sanal CAN hatti ve sanal ESP-NOW radyosu, Node 3'un firmware'inde
//  calisan kodun AYNISINA cerceve/paket verir. Cikti:
//    mock_out/mqtt.jsonl         – gateway'in yayinladigi her MQTT mesaji
//    mock_out/gateway_serial.log – gateway'in seri port ciktisinin aynisi
//                                  (test terminali --replay ile oynatilir)
//  Senaryo sonunda beklentiler kontrol edilir; hata varsa cikis kodu 1.
// =====================================================================
#include "gw_core.h"
#include "config.h"
#include "can_protocol.h"
#include "espnow_protocol.h"
#include "temp_alarm.h"
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <cmath>
#include <string>
#include <vector>
#include <deque>
#include <functional>

// ---------------------------------------------------------------------
// Sanal saat ve cikti dosyalari
// ---------------------------------------------------------------------
static uint32_t g_ms = 0;
static uint32_t nowUs() { return g_ms * 1000u + 137u; }
static FILE* g_jsonl  = nullptr;
static FILE* g_serial = nullptr;

struct Pub { uint32_t t; std::string topic, json; int qos; bool retain; };
static std::vector<Pub> g_pubs;
static std::vector<std::string> g_logs;

static void hookPublish(const char* topic, const char* json, int qos, bool retain) {
  g_pubs.push_back({g_ms, topic, json, qos, retain});
  fprintf(g_jsonl, "{\"t\":%u,\"topic\":\"%s\",\"qos\":%d,\"retain\":%s,\"payload\":%s}\n", g_ms,
          topic, qos, retain ? "true" : "false", json);
  fprintf(g_serial, "@MQ %s %s\n", topic, json);
}
static void hookLog(const char* mod, const char* text) {
  if (mod) fprintf(g_serial, "[%u] [%s] %s\n", g_ms, mod, text);
  else     fprintf(g_serial, "%s\n", text);
  g_logs.push_back(std::string(mod ? mod : "") + " " + text);
}
static int64_t hookEpoch() { return -1; }   // Pi/SNTP yok -> ts = null

// ---------------------------------------------------------------------
// Sanal hat: gecikmeli teslim kuyrugu
// ---------------------------------------------------------------------
struct Delivery { uint32_t at; std::function<void()> fn; };
static std::deque<Delivery> g_q;
static void later(uint32_t dt, std::function<void()> fn) { g_q.push_back({g_ms + dt, fn}); }

static bool g_n2CableOk   = true;    // Node 2 CAN kablosu takili mi
static bool g_n4RadioOk   = true;    // Node 4 menzilde mi
static int  g_n4DropEvery = 0;       // >0 -> her N. ESP-NOW paketini dusur (kayip testi)
static int  g_n4Counter   = 0;
static int  g_n4Dropped   = 0;

static void canTx(uint16_t id, const uint8_t d[8], bool fromN2 = false) {
  if (fromN2 && !g_n2CableOk) return;
  uint8_t c[8];
  memcpy(c, d, 8);
  later(0, [id, c]() { gwOnCanFrame(id, c, 8, g_ms, nowUs()); });
}

static void espTx(const void* p, int len, int rssi) {
  if (!g_n4RadioOk) return;
  if (g_n4DropEvery && (++g_n4Counter % g_n4DropEvery) == 0) { g_n4Dropped++; return; }
  std::vector<uint8_t> b((const uint8_t*)p, (const uint8_t*)p + len);
  static const uint8_t mac[6] = {0x24, 0x6F, 0x28, 0x11, 0x22, 0x44};
  later(3, [b, rssi]() { gwOnEspnow(mac, b.data(), (int)b.size(), rssi, g_ms, nowUs()); });
}

// ---------------------------------------------------------------------
// Node 1 simulatoru (soguk dolap) – gercek alarm mantigi temp_alarm.h
// ---------------------------------------------------------------------
struct Node1 {
  bool on = true;
  float temp = 4.5f;
  TempAlarm ta;
  bool sensorFault = false;
  uint8_t seqEnv = 0, seqHb = 0, seqAlm = 0;
  uint32_t lastEnv = 0, lastHb = 0, lastRepeat = 0;
  uint32_t boot = 0;

  void alarm(uint8_t code, bool active) {
    CanAlarm a{};
    a.node_id = 1; a.code = code; a.active = active; a.seq = seqAlm++;
    canAlarmSetTemp(a, (int16_t)lroundf(temp * 100));
    uint8_t d[8]; canPackAlarm(a, d); canTx(CAN_ID_ALARM, d);
  }
  void tick() {
    if (!on) return;
    if (g_ms - lastHb >= 500) {
      lastHb = g_ms;
      CanHeartbeat h{1, (uint8_t)((ta.high || ta.low ? N1F_TEMP_ALARM : 0) |
                                  (sensorFault ? N1F_SENSOR_FAULT : 0)),
                     (g_ms - boot) / 1000, 0, seqHb++};
      uint8_t d[8]; canPackHeartbeat(h, d); canTx(CAN_ID_HB_N1, d);
    }
    if (g_ms - lastEnv >= 1000) {
      lastEnv = g_ms;
      if (sensorFault) return;
      uint8_t ch = tempAlarmUpdate(ta, temp, 2.0f, 8.0f, 0.5f);
      if (ch & TA_HIGH_ON)  { alarm(CAN_ALM_TEMP_HIGH, true);  lastRepeat = g_ms; }
      if (ch & TA_HIGH_OFF) alarm(CAN_ALM_TEMP_HIGH, false);
      if (ch & TA_LOW_ON)   { alarm(CAN_ALM_TEMP_LOW, true);   lastRepeat = g_ms; }
      if (ch & TA_LOW_OFF)  alarm(CAN_ALM_TEMP_LOW, false);
      if ((ta.high || ta.low) && !ch && g_ms - lastRepeat >= 10000) {   // 10 s tekrar
        lastRepeat = g_ms;
        alarm(ta.high ? CAN_ALM_TEMP_HIGH : CAN_ALM_TEMP_LOW, true);
      }
      CanEnv e{(int16_t)lroundf(temp * 100), 5130, (uint8_t)(ta.high || ta.low ? N1F_TEMP_ALARM : 0),
               seqEnv++};
      uint8_t d[8]; canPackEnv(e, d); canTx(CAN_ID_N1_ENV, d);
    }
  }
  void setSensorFault(bool f) {
    if (f == sensorFault) return;
    sensorFault = f;
    alarm(CAN_ALM_SENSOR_FAULT, f);
  }
  void onPing(const uint8_t d[8]) {
    if (!on || d[0] != 1) return;
    canTx(CAN_ID_PONG_N1, d);
  }
} n1;

// ---------------------------------------------------------------------
// Node 2 simulatoru (erisim kontrol) – CAN cikisi gercek firmware ile ayni
// ---------------------------------------------------------------------
struct Node2 {
  uint8_t flags = 0, seqHb = 0, seqAcc = 0, seqAlm = 0;
  uint32_t lastHb = 0, boot = 0;
  bool door = false;

  void access(uint8_t ev, const uint8_t uid[4], uint8_t idx) {
    CanAccess a{};
    a.event = ev; if (uid) memcpy(a.uid, uid, 4);
    a.user_idx = idx; a.door = door; a.seq = seqAcc++;
    uint8_t d[8]; canPackAccess(a, d); canTx(CAN_ID_N2_ACCESS, d, true);
  }
  void alarm(uint8_t code, bool active, const uint8_t uid[4]) {
    CanAlarm a{};
    a.node_id = 2; a.code = code; a.active = active; a.seq = seqAlm++;
    if (uid) memcpy(a.detail, uid, 4);
    uint8_t d[8]; canPackAlarm(a, d); canTx(CAN_ID_ALARM, d, true);
  }
  void tick() {
    if (g_ms - lastHb >= 500) {
      lastHb = g_ms;
      uint8_t f = flags | (door ? N2F_DOOR_OPEN : 0);
      CanHeartbeat h{2, f, (g_ms - boot) / 1000, 0, seqHb++};
      uint8_t d[8]; canPackHeartbeat(h, d); canTx(CAN_ID_HB_N2, d, true);
    }
  }
  void onPing(const uint8_t d[8]) {
    if (d[0] != 2 || !g_n2CableOk) return;
    canTx(CAN_ID_PONG_N2, d, true);
  }
} n2;

// ---------------------------------------------------------------------
// Node 4 simulatoru (tasima kutusu)
// ---------------------------------------------------------------------
struct Node4 {
  uint16_t seq = 0;
  uint32_t lastTel = 0, boot = 0;
  uint8_t flags = 0;
  int16_t temp = 510;
  int rssi = -58;

  void telemetry() {
    TelemetryMsg m{};
    m.msg_type = MSG_TELEMETRY; m.node_id = 4; m.seq = seq++; m.uptime_ms = g_ms - boot;
    m.temp_cx100 = temp; m.rh_x100 = 4780; m.accel_mag_mg = 1040; m.flags = flags;
    espTx(&m, sizeof(m), rssi);
  }
  void event(uint8_t ev, uint8_t active, uint8_t sev = 0, uint16_t peak = 0, uint16_t ff = 0,
             uint16_t hmm = 0, bool duplicate = false) {
    EventMsg m{};
    m.msg_type = MSG_EVENT; m.node_id = 4; m.seq = seq++; m.uptime_ms = g_ms - boot;
    m.event = ev; m.active = active; m.severity = sev; m.saturated = peak >= 15900;
    m.peak_mg = peak; m.freefall_ms = ff; m.est_height_mm = hmm; m.temp_cx100 = temp;
    espTx(&m, sizeof(m), rssi);
    if (duplicate) espTx(&m, sizeof(m), rssi);   // ACK kayboldu, ayni seq ile tekrar
  }
  void tick() {
    if (g_ms - lastTel >= 1000) { lastTel = g_ms; telemetry(); }
  }
  void restart() { seq = 0; boot = g_ms; lastTel = g_ms; }
  void onPing(const PingMsg& p) {
    PingMsg r = p;
    r.msg_type = MSG_PONG; r.node_id = 4;
    espTx(&r, sizeof(r), rssi);
  }
} n4;

// ---------------------------------------------------------------------
// Gateway -> dugum PING'leri
// ---------------------------------------------------------------------
static bool hookCanPing(uint8_t target, uint32_t t, uint8_t seq) {
  CanPing p{target, t, seq};
  uint8_t d[8];
  canPackPing(p, d);
  later(1, [d]() { n1.onPing(d); n2.onPing(d); });
  return true;
}
static bool hookEspPing(uint16_t seq, uint32_t t) {
  PingMsg p{MSG_PING, 3, seq, t};
  if (!g_n4RadioOk) return true;          // gonderildi ama cevap gelmeyecek
  later(4, [p]() { n4.onPing(p); });
  return true;
}

// ---------------------------------------------------------------------
// Senaryo
// ---------------------------------------------------------------------
static const uint8_t UID_OK[4]  = {0x13, 0xC0, 0x4A, 0x06};
static const uint8_t UID_BAD[4] = {0xDE, 0xAD, 0xBE, 0xEF};

struct Step { uint32_t at; const char* what; std::function<void()> fn; };

static std::vector<Step> scenario() {
  return {
    {10000, "N2 yetkili kart -> kapi acildi -> kapandi", [] {
       n2.flags |= N2F_GRANTED; n2.access(CAN_ACC_CARD_OK, UID_OK, 0); }},
    {12000, "", [] { n2.flags &= ~N2F_GRANTED; n2.door = true; n2.access(CAN_ACC_DOOR_OPEN_AUTH, UID_OK, 0); }},
    {15000, "", [] { n2.door = false; n2.access(CAN_ACC_DOOR_CLOSED, UID_OK, 0); }},
    {20000, "N2 kart okutulmadan kapi acildi (FORCED_OPEN)", [] {
       n2.door = true; n2.flags |= N2F_ALARM;
       n2.access(CAN_ACC_DOOR_OPEN_FORCED, nullptr, 0xFF); n2.alarm(CAN_ALM_FORCED_OPEN, true, nullptr); }},
    {25000, "N2 yetkili kart ile alarm onayi", [] {
       n2.flags &= ~N2F_ALARM;
       n2.alarm(CAN_ALM_FORCED_OPEN, false, UID_OK); n2.access(CAN_ACC_ALARM_ACK, UID_OK, 0); }},
    {27000, "", [] { n2.door = false; n2.access(CAN_ACC_DOOR_CLOSED, UID_OK, 0); }},
    {30000, "N2 yetkisiz kart", [] {
       n2.access(CAN_ACC_CARD_DENIED, UID_BAD, 0xFF); n2.alarm(CAN_ALM_UNKNOWN_CARD, true, UID_BAD); }},
    {35000, "N1 dolap isiniyor (TEMP_HIGH, 10 s tekrar, histerezis)", [] { n1.temp = 8.6f; }},
    {50000, "", [] { n1.temp = 7.8f; }},          // 7.5 ustu: alarm surer
    {55000, "", [] { n1.temp = 7.2f; }},          // biter
    {40000, "N4 DROP (31 cm, siddet 2)", [] { n4.event(EVT_DROP, 1, 2, 8700, 251, 310); }},
    {42000, "N4 hafif SHOCK (alarm degil) + siddetli SHOCK (alarm)", [] {
       n4.event(EVT_SHOCK, 1, 1, 3400); }},
    {43500, "", [] { n4.event(EVT_SHOCK, 1, 3, 15950); }},
    {45000, "N4 ters dondu / duzeltildi (ACK kaybi -> ayni seq tekrar)", [] {
       n4.flags |= TFLAG_FLIPPED; n4.event(EVT_FLIP, 1, 0, 0, 0, 0, true); }},
    {48000, "", [] { n4.flags &= ~TFLAG_FLIPPED; n4.event(EVT_FLIP, 0); }},
    {60000, "N4 her 4. paket kayboluyor (menzil)", [] { g_n4DropEvery = 4; }},
    {70000, "", [] { g_n4DropEvery = 0; }},
    {72000, "N2 CAN kablosu cekildi (5 s)", [] { g_n2CableOk = false; }},
    {77000, "", [] { g_n2CableOk = true; }},
    {80000, "N2 RFID hatasi (heartbeat bit3) -> SENSOR_FAULT", [] { n2.flags |= N2F_RFID_FAULT; }},
    {84000, "", [] { n2.flags &= ~N2F_RFID_FAULT; }},
    {86000, "N4 menzil disi (5 s) -> OFFLINE", [] { g_n4RadioOk = false; }},
    {91000, "N4 yeniden basladi (seq 0)", [] { g_n4RadioOk = true; n4.restart(); }},
    {95000, "N1 BME280 hatasi", [] { n1.setSensorFault(true); }},
    {98000, "", [] { n1.setSensorFault(false); }},
    {100000, "Bozuk paketler: tanimsiz CAN ID, yanlis boyutlu ESP-NOW", [] {
       uint8_t d[8] = {1, 2, 3, 4, 5, 6, 7, 8};
       canTx(0x555, d);
       uint8_t junk[5] = {MSG_TELEMETRY, 4, 0, 0, 0};
       espTx(junk, sizeof(junk), -60); }},
    {104000, "CAN BUS_OFF ve toparlanma", [] { gwSetCanStatus("BUS_OFF", 255, 0); gwSetCanBusOff(true); }},
    {105000, "", [] { gwSetCanStatus("OK", 0, 0); gwSetCanBusOff(false); }},
    {108000, "N4 TEMP_HIGH basladi / bitti", [] {
       n4.temp = 860; n4.flags |= TFLAG_TEMP_ALARM; n4.event(EVT_TEMP_HIGH, 1); }},
    {112000, "", [] { n4.temp = 720; n4.flags &= ~TFLAG_TEMP_ALARM; n4.event(EVT_TEMP_HIGH, 0); }},
  };
}

// ---------------------------------------------------------------------
// Kontroller
// ---------------------------------------------------------------------
static int g_fail = 0;
static void check(bool ok, const char* what) {
  printf("  [%s] %s\n", ok ? "OK " : "HATA", what);
  if (!ok) g_fail++;
}
static int countPub(const char* topic, const char* needle = nullptr) {
  int c = 0;
  for (auto& p : g_pubs)
    if (p.topic == topic && (!needle || p.json.find(needle) != std::string::npos)) c++;
  return c;
}
static bool hasLog(const char* needle) {
  for (auto& l : g_logs) if (l.find(needle) != std::string::npos) return true;
  return false;
}
static std::string lastPub(const char* topic) {
  for (auto it = g_pubs.rbegin(); it != g_pubs.rend(); ++it) if (it->topic == topic) return it->json;
  return "";
}

int main(int argc, char** argv) {
  const char* outDir = argc > 1 ? argv[1] : "mock_out";
  std::string j = std::string(outDir) + "/mqtt.jsonl", s = std::string(outDir) + "/gateway_serial.log";
  g_jsonl  = fopen(j.c_str(), "w");
  g_serial = fopen(s.c_str(), "w");
  if (!g_jsonl || !g_serial) { fprintf(stderr, "cikti klasoru yok: %s\n", outDir); return 2; }

  // Firmware'in acilis satirlari (terminal ayni bicimi gorur)
  fprintf(g_serial, "[0] [SYS] MedChain Node 3 - Gateway (MOCK SIMULASYON)\n");
  fprintf(g_serial, "[0] [ESPNOW] STA MAC: 24:6F:28:AA:BB:CC  (Node 4 config.h -> GATEWAY_MAC)\n");
  fprintf(g_serial, "[0] [ESPNOW] Kanal: 6\n");

  GwHooks h{hookPublish, hookLog, hookEpoch, hookCanPing, hookEspPing};
  gwInit(h, 0);
  gwSetLinks(false, false, true, 0);

  auto steps = scenario();
  const uint32_t END_MS = 120000;
  for (g_ms = 0; g_ms <= END_MS; g_ms++) {
    for (auto& st : steps)
      if (st.at == g_ms) {
        if (st.what[0]) {
          fprintf(g_serial, "[%u] [SIM] --- %s ---\n", g_ms, st.what);
          printf("  t=%3us  %s\n", g_ms / 1000, st.what);
        }
        st.fn();
      }
    n1.tick();
    n2.tick();
    n4.tick();
    // teslim zamani gelenleri isle
    for (size_t i = 0; i < g_q.size();) {
      if (g_q[i].at <= g_ms) { auto fn = g_q[i].fn; g_q.erase(g_q.begin() + i); fn(); }
      else i++;
    }
    gwTick(g_ms, nowUs());
  }
  fclose(g_jsonl);
  fclose(g_serial);

  printf("\nKontroller (%zu MQTT mesaji):\n", g_pubs.size());
  const GwNodeView& v1 = gwNode(1);
  const GwNodeView& v2 = gwNode(2);
  const GwNodeView& v4 = gwNode(4);

  check(countPub("medchain/node/1/telemetry") >= 100, "Node 1 telemetrisi ~1 Hz yayinlandi");
  check(countPub("medchain/node/4/telemetry") >= 90, "Node 4 telemetrisi ~1 Hz yayinlandi");
  check(countPub("medchain/node/2/access", "\"CARD_OK\"") == 1, "CARD_OK erisim kaydi");
  check(countPub("medchain/node/2/access", "\"uid\":\"13C04A06\",\"user_idx\":0") >= 1,
        "UID hex + user_idx donusumu");
  check(countPub("medchain/alarm", "\"FORCED_OPEN\",\"active\":true") == 1, "FORCED_OPEN basladi");
  check(countPub("medchain/alarm", "\"FORCED_OPEN\",\"active\":false") == 1, "FORCED_OPEN bitti");
  check(countPub("medchain/alarm", "\"UNKNOWN_CARD\",\"active\":true,\"uid\":\"DEADBEEF\"") == 1,
        "UNKNOWN_CARD + uid");
  check(countPub("medchain/alarm", "\"TEMP_HIGH\",\"active\":true") >= 2,
        "N1 TEMP_HIGH basladi + 10 s'de bir tekrarlandi");
  check(countPub("medchain/alarm", "\"TEMP_HIGH\",\"active\":false") == 1,
        "N1 TEMP_HIGH histerezisle tek kez bitti");
  check(countPub("medchain/alarm", "\"TEMP_HIGH\",\"active\":true,\"uid\":null,\"value\":8.60") >= 1,
        "TEMP_HIGH value = sicaklik");
  check(countPub("medchain/alarm", "\"TRANSPORT_DROP\",\"active\":true,\"uid\":null,\"value\":31,\"severity\":2") == 1,
        "TRANSPORT_DROP value=31 cm, severity=2");
  check(countPub("medchain/node/4/event", "\"SHOCK\"") == 2, "iki SHOCK olayi node/4/event'te");
  check(countPub("medchain/alarm", "TRANSPORT_SHOCK") == 1, "sadece siddet>=2 SHOCK alarm oldu");
  check(countPub("medchain/node/4/event", "\"saturated\":true") == 1, "doyum bayragi");
  check(countPub("medchain/node/4/event", "\"FLIP\",\"active\":true") == 1,
        "ayni seq ile tekrar gelen FLIP bir kez yayinlandi");
  check(countPub("medchain/alarm", "\"TRANSPORT_FLIP\",\"active\":false") == 1, "FLIP bitti");
  check(countPub("medchain/node/2/status", "\"OFFLINE\"") == 1, "Node 2 kablo cekilince OFFLINE");
  check(countPub("medchain/node/4/status", "\"OFFLINE\"") == 1, "Node 4 menzil disinda OFFLINE");
  check(countPub("medchain/alarm", "{\"node\":2,\"code\":\"SENSOR_FAULT\",\"active\":true") == 1 &&
        countPub("medchain/alarm", "{\"node\":2,\"code\":\"SENSOR_FAULT\",\"active\":false") == 1,
        "N2 RFID hatasi -> SENSOR_FAULT ac/kapa");
  check(countPub("medchain/alarm", "{\"node\":1,\"code\":\"SENSOR_FAULT\",\"active\":true") == 1,
        "N1 SENSOR_FAULT");
  check(countPub("medchain/alarm", "CAN_BUS_OFF\",\"active\":true") == 1 &&
        countPub("medchain/alarm", "CAN_BUS_OFF\",\"active\":false") == 1, "CAN_BUS_OFF ac/kapa");
  check(countPub("medchain/alarm", "TRANSPORT_TEMP_HIGH\",\"active\":true,\"uid\":null,\"value\":8.60") == 1,
        "N4 TEMP_HIGH -> TRANSPORT_TEMP_HIGH");
  check(v1.lost == 0, "Node 1 CAN kaybi 0");
  printf("        N4 surucu dusurulen paket=%d, gateway kayip=%u\n", g_n4Dropped, v4.lost);
  check(v4.lost > 0 && v4.lost <= (uint32_t)g_n4Dropped, "Node 4 kayip sayaci dusurulenlerle uyumlu");
  check(hasLog("yeniden basladi"), "Node 4 yeniden baslamasi algilandi");
  check(!std::isnan(v1.latAvgMs) && !std::isnan(v2.latAvgMs) && !std::isnan(v4.latAvgMs),
        "uc dugum icin de gecikme olculdu");
  check(gwUnknownCanCount() == 1 && gwBadEspnowCount() == 1, "bozuk paketler sayildi ve atildi");
  std::string st = lastPub("medchain/stats");
  check(st.find("\"1\":{\"link\":\"CAN\"") != std::string::npos &&
        st.find("\"4\":{\"link\":\"ESP-NOW\"") != std::string::npos &&
        st.find("\"rssi\":-58") != std::string::npos, "stats formati + RSSI");
  check(countPub("medchain/gateway/status") >= 20, "gateway/status periyodik");
  for (auto& p : g_pubs)
    if (p.topic.find("/status") != std::string::npos && !p.retain) { check(false, "status retained degil"); break; }

  printf("\nGecikme (tek yon, ms): N1 ort %.2f  N2 ort %.2f  N4 ort %.2f\n", v1.latAvgMs, v2.latAvgMs,
         v4.latAvgMs);
  printf("%s: %d hata\n", g_fail ? "BASARISIZ" : "BASARILI", g_fail);
  return g_fail ? 1 : 0;
}
