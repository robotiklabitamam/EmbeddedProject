#!/usr/bin/env python3
# =====================================================================
#  MedChain Test Terminali
#
#  Node 3 (gateway) seri portundaki "@MQ <topic> <json>" satirlarini cozer
#  ve Raspberry Pi / dashboard olmadan sistemi canli izler:
#    * dugum durumlari (ONLINE / OFFLINE), sicaklik, kapi, RSSI
#    * aktif alarmlar, son olaylar (erisim, tasima, alarm)
#    * paket kaybi ve PING/PONG gecikmesi
#    * 3 dugumlu test listesi: olaylar gorulunce kendiliginden isaretlenir
#    * Node 2 / Node 4 portlari da bagliysa onlarin ham ciktisi
#  Tum ham ciktilar logs/ klasorune kaydedilir.
#
#  Kullanim:
#    python3 medchain_terminal.py                      # /dev/ttyUSB*, ttyACM* otomatik
#    python3 medchain_terminal.py --gw /dev/ttyUSB0 --n2 /dev/ttyUSB1 --n4 /dev/ttyUSB2
#    python3 medchain_terminal.py --replay ornek.log   # kayitli/mock ciktiyi oynat
#    python3 medchain_terminal.py --plain ...          # curses'siz, satir satir
#
#  Tuslar: q cikis | 1 GW  2 N2  3 N4  4 hepsi (ham log paneli) | p duraklat
#          R secili karti resetle | c olaylari temizle | s rapor kaydet
#
#  Gereksinim: Python 3.8+, pyserial (sudo apt install python3-serial)
# =====================================================================
import argparse
import curses
import glob
import json
import os
import queue
import re
import sys
import threading
import time
from collections import deque

try:
    import serial  # pyserial
except ImportError:  # replay modu pyserial'siz de calisir
    serial = None

HERE = os.path.dirname(os.path.abspath(__file__))
NODE2_CONFIG = os.path.join(HERE, "..", "RFID_MAGNETIC", "node2_access_idf", "main", "config.h")

SRC_NAMES = {"gw": "GW (Node 3)", "n2": "Node 2", "n4": "Node 4", "?": "?"}


def load_user_names(path=NODE2_CONFIG):
    """Node 2 config.h'taki AUTHORIZED_CARDS sirasiyla isimler (user_idx -> isim)."""
    names = []
    try:
        with open(path, encoding="utf-8", errors="replace") as f:
            txt = f.read()
        m = re.search(r"AUTHORIZED_CARDS\[\]\s*=\s*\{(.*?)\n\};", txt, re.S)
        if m:
            for line in m.group(1).splitlines():
                line = line.strip()
                if line.startswith("//"):
                    continue
                mm = re.search(r'\{\s*\{[^}]*\}\s*,\s*\d+\s*,\s*"([^"]*)"', line)
                if mm:
                    names.append(mm.group(1))
    except OSError:
        pass
    return names


# ---------------------------------------------------------------------
# Veri modeli
# ---------------------------------------------------------------------
class Check:
    def __init__(self, key, text, hint):
        self.key, self.text, self.hint = key, text, hint
        self.done_at = None


class Model:
    def __init__(self, users):
        self.t0 = time.time()
        self.cur = None          # son satirin zamani (replay'de sanal saat)
        self.users = users
        self.nodes = {n: {"state": "--", "flags": {}, "last": None, "online_since": None,
                          "went_offline": False} for n in (1, 2, 4)}
        self.gw = {"online": None, "uptime_s": None, "last_line": None, "mac": None,
                   "channel": None, "mq_count": 0, "mode": None}
        self.n1 = {}
        self.n4 = {}
        self.n2_door = None
        self.tel4_times = deque(maxlen=30)
        self.tel1_times = deque(maxlen=30)
        self.stats = {}
        self.can = {}
        self.active_alarms = {}          # (node, code) -> dict
        self.events = deque(maxlen=300)  # (t, renk, metin)
        self.raw = {k: deque(maxlen=400) for k in ("gw", "n2", "n4", "?", "all")}
        self.n4_learned_mac = None
        self.bad_json = 0
        self.checks = [
            Check("gw_mq", "Gateway seri ciktisi geliyor (@MQ)", "GW portunu kontrol edin, kart acik mi?"),
            Check("n2_online", "Node 2 CAN heartbeat -> ONLINE", "CANH/CANL, 100 ohm, GND, Node 2 CAN_ENABLED 1"),
            Check("n2_card_ok", "Node 2 yetkili kart (CARD_OK)", "Yetkili karti okutun"),
            Check("n2_auth_open", "Yetkili acilis + kapanis", "Kart sonrasi 10 s icinde kapiyi acip kapatin"),
            Check("n2_denied", "Yetkisiz kart (UNKNOWN_CARD)", "Listede olmayan karti okutun"),
            Check("n2_forced_on", "FORCED_OPEN alarmi basladi", "Kart okutmadan kapiyi acin"),
            Check("n2_forced_off", "FORCED_OPEN alarmi bitti", "Yetkili kart okutun"),
            Check("n4_online", "Node 4 ESP-NOW -> ONLINE", "Kanal 6, Node 4 ESPNOW_ENABLED 1"),
            Check("n4_rate", "Node 4 telemetri ~1 Hz", "En az 10 telemetri bekleyin"),
            Check("n4_event", "Node 4 olayi (SHOCK/DROP/FLIP)", "Kutuyu masaya vurun / sungere dusurun"),
            Check("lat_can", "CAN gecikmesi olculdu (N2)", "Node 3 PING_ENABLED 1"),
            Check("lat_esp", "ESP-NOW gecikmesi olculdu (N4)", "Node 4 PING'e PONG veriyor mu?"),
            Check("n2_recover", "Node 2 OFFLINE -> ONLINE", "CAN kablosunu cekip geri takin"),
            Check("n4_recover", "Node 4 OFFLINE -> ONLINE", "Node 4'u kapatip acin"),
            Check("n2_noloss", "Node 2 CAN kaybi 0 (>= 200 mesaj)", "Kayip varsa sonlandirma/GND"),
        ]
        self.check_by = {c.key: c for c in self.checks}

    # -- yardimcilar
    def now(self):
        return self.cur if self.cur is not None else time.time()

    def tick(self, key):
        c = self.check_by[key]
        if c.done_at is None:
            c.done_at = self.now()
            self.event("green", f"TEST OK: {c.text}")

    def event(self, color, text):
        self.events.appendleft((self.now(), color, text))

    def user(self, idx):
        if idx is None:
            return "-"
        if 0 <= idx < len(self.users):
            return f"{self.users[idx]} (#{idx})"
        return f"#{idx}"

    # -- satir isleme
    def feed(self, src, line, t=None):
        if t is not None:
            if self.cur is None:
                self.t0 = t
            self.cur = t
        line = line.rstrip("\r\n")
        if not line:
            return
        self.raw[src].append(line)
        self.raw["all"].append(f"{src.upper():>3}| {line}")
        if src == "gw":
            self.gw["last_line"] = self.now()
            if line.startswith("@MQ "):
                self.on_mq(line)
                return
            m = re.search(r"STA MAC: ([0-9A-F:]{17})", line)
            if m:
                self.gw["mac"] = m.group(1)
            m = re.search(r"\[ESPNOW\] Kanal: (\d+)", line)
            if m:
                self.gw["channel"] = int(m.group(1))
            if "MQTT_ENABLED" in line:
                m = re.search(r"MQTT_ENABLED=(\d)", line)
                if m:
                    self.gw["mode"] = "MQTT" if m.group(1) == "1" else "seri"
            if "ESPNOW_CHANNEL ile AYNI DEGIL" in line:
                self.event("red", "GW: AP kanali 6 degil! Node 4 kopar")
            if "[SIM] ---" in line:
                self.event("blue", line.split("---")[1].strip())
        elif src == "n4":
            m = re.search(r"Gateway MAC ogrenildi: ([0-9A-F:]{17})", line)
            if m:
                self.n4_learned_mac = m.group(1)
                self.event("cyan", f"Node 4 gateway MAC'ini ogrendi: {m.group(1)}")

    def on_mq(self, line):
        parts = line.split(" ", 2)
        if len(parts) < 3:
            return
        topic, payload = parts[1], parts[2]
        try:
            d = json.loads(payload)
        except json.JSONDecodeError:
            self.bad_json += 1
            return
        self.gw["mq_count"] += 1
        self.tick("gw_mq")
        p = topic.split("/")
        if p[:1] != ["medchain"]:
            return
        rest = p[1:]
        if rest == ["gateway", "status"]:
            self.gw["online"] = d.get("online")
            self.gw["uptime_s"] = d.get("uptime_s")
        elif rest == ["stats"]:
            self.stats = d.get("per_node", {})
            self.can = d.get("can", {})
            s2 = self.stats.get("2", {})
            s4 = self.stats.get("4", {})
            if isinstance(s2.get("latency_ms_avg"), (int, float)):
                self.tick("lat_can")
            if isinstance(s4.get("latency_ms_avg"), (int, float)):
                self.tick("lat_esp")
            if s2.get("rx", 0) >= 200 and s2.get("lost", 1) == 0:
                self.tick("n2_noloss")
        elif rest == ["alarm"]:
            self.on_alarm(d)
        elif len(rest) == 3 and rest[0] == "node":
            n, kind = int(rest[1]), rest[2]
            if kind == "status":
                self.on_status(n, d)
            elif kind == "telemetry" and n == 1:
                self.n1 = d
                self.tel1_times.append(self.now())
            elif kind == "telemetry" and n == 4:
                self.n4 = d
                self.tel4_times.append(self.now())
                if len(self.tel4_times) >= 10:
                    span = self.tel4_times[-1] - self.tel4_times[-10]
                    if 7.0 <= span <= 11.5:
                        self.tick("n4_rate")
            elif kind == "access" and n == 2:
                self.on_access(d)
            elif kind == "event" and n == 4:
                self.on_n4_event(d)

    def on_status(self, n, d):
        nd = self.nodes.get(n)
        if nd is None:
            return
        st = d.get("state", "--")
        old = nd["state"]
        nd["flags"] = d.get("flags", {}) or {}
        nd["last"] = self.now()
        if st != old:
            nd["state"] = st
            color = "green" if st == "ONLINE" else "red"
            if old != "--" or st == "ONLINE":
                self.event(color, f"Node {n} {old} -> {st}")
            if st == "OFFLINE" and old == "ONLINE":
                nd["went_offline"] = True
            if st == "ONLINE":
                if n == 2:
                    self.tick("n2_online")
                if n == 4:
                    self.tick("n4_online")
                if nd["went_offline"]:
                    if n == 2:
                        self.tick("n2_recover")
                    if n == 4:
                        self.tick("n4_recover")
        if n == 2:
            self.n2_door = nd["flags"].get("door_open")

    def on_access(self, d):
        ev = d.get("event")
        uid = d.get("uid") or "-"
        who = self.user(d.get("user_idx"))
        door = d.get("door")
        self.n2_door = door == "OPEN"
        color = {"CARD_OK": "green", "CARD_DENIED": "red", "DOOR_OPEN_FORCED": "red",
                 "ALARM_ACK": "yellow", "GRANT_TIMEOUT": "yellow"}.get(ev, "white")
        self.event(color, f"N2 {ev:<16} uid={uid} {who} kapi={door}")
        if ev == "CARD_OK":
            self.tick("n2_card_ok")
        if ev == "DOOR_CLOSED" and self._saw_auth_open:
            self.tick("n2_auth_open")
        if ev == "DOOR_OPEN_AUTH":
            self._saw_auth_open = True

    _saw_auth_open = False

    def on_n4_event(self, d):
        ev = d.get("event")
        extra = ""
        if ev == "DROP":
            extra = f" h~{d.get('est_height_cm')}cm ff={d.get('freefall_ms')}ms"
        if ev in ("DROP", "SHOCK"):
            extra += f" peak={d.get('peak_g')}g sev={d.get('severity')}" + \
                     (" DOYUM" if d.get("saturated") else "")
        if ev in ("FLIP", "TEMP_HIGH", "TEMP_LOW", "SENSOR_FAULT"):
            extra = f" active={d.get('active')}"
        self.event("magenta", f"N4 {ev}{extra}")
        if ev in ("SHOCK", "DROP", "FLIP"):
            self.tick("n4_event")

    def on_alarm(self, d):
        node, code, active = d.get("node"), d.get("code"), d.get("active")
        key = (node, code)
        val = d.get("value")
        desc = f"N{node} {code}" + (f" value={val}" if val is not None else "") + \
               (f" uid={d.get('uid')}" if d.get("uid") else "") + \
               (f" sev={d.get('severity')}" if d.get("severity") else "")
        momentary = code in ("UNKNOWN_CARD", "TRANSPORT_DROP", "TRANSPORT_SHOCK")
        if active:
            if momentary:
                self.active_alarms[key] = {"desc": desc, "t": self.now(), "momentary": True}
            else:
                self.active_alarms[key] = {"desc": desc, "t": self.now(), "momentary": False}
            self.event("red", f"ALARM  {desc}")
        else:
            self.active_alarms.pop(key, None)
            self.event("yellow", f"ALARM BITTI  N{node} {code}")
        if code == "FORCED_OPEN":
            self.tick("n2_forced_on" if active else "n2_forced_off")
        if code == "UNKNOWN_CARD":
            self.tick("n2_denied")

    def visible_alarms(self):
        now = self.now()
        out = []
        for k, a in list(self.active_alarms.items()):
            if a["momentary"] and now - a["t"] > 15:
                del self.active_alarms[k]
                continue
            out.append(a)
        return sorted(out, key=lambda a: -a["t"])

    def report(self):
        lines = ["# MedChain 3 dugum test raporu", "",
                 f"Tarih: {time.strftime('%Y-%m-%d %H:%M:%S')}  Sure: {int(self.now() - self.t0)} s", "",
                 "## Test listesi", ""]
        for c in self.checks:
            mark = "x" if c.done_at else " "
            at = f" (+{int(c.done_at - self.t0)} s)" if c.done_at else ""
            lines.append(f"- [{mark}] {c.text}{at}")
        lines += ["", "## Ag istatistikleri", "",
                  "| Dugum | Baglanti | Alinan | Kayip | Kayip % | Gecikme ort (ms) | Gecikme max (ms) | PING kayip | RSSI |",
                  "|---|---|---|---|---|---|---|---|---|"]
        for n in ("1", "2", "4"):
            s = self.stats.get(n)
            if not s:
                continue
            rx, lost = s.get("rx", 0), s.get("lost", 0)
            pct = f"{100.0 * lost / (rx + lost):.2f}" if rx + lost else "-"
            lines.append(f"| {n} | {s.get('link')} | {rx} | {lost} | {pct} | {s.get('latency_ms_avg')} | "
                         f"{s.get('latency_ms_max')} | {s.get('ping_lost', '-')} | {s.get('rssi', '-')} |")
        if self.can:
            lines += ["", f"CAN: {self.can.get('bus_state')} tx_err={self.can.get('tx_err')} "
                          f"rx_err={self.can.get('rx_err')}"]
        if self.gw.get("mac"):
            lines += ["", f"Gateway MAC: {self.gw['mac']}"]
        return "\n".join(lines) + "\n"


# ---------------------------------------------------------------------
# Kaynaklar: seri port / replay
# ---------------------------------------------------------------------
def classify(line):
    if line.startswith("@MQ ") or "[MON]" in line or "Gateway" in line and "Node 3" in line:
        return "gw"
    if any(t in line for t in ("[RFID]", "[FSM]", "[EVT]", "Node 2 - Erisim", "[NVS]")):
        return "n2"
    if any(t in line for t in ("[IMU]", "[ENV]", "[TX]", "Node 4 - Tasima", "[I2C]")):
        return "n4"
    return None


class SerialReader(threading.Thread):
    def __init__(self, port, label, baud, outq, logdir):
        super().__init__(daemon=True)
        self.port, self.label, self.baud, self.q = port, label, baud, outq
        self.ser = None
        self.alive = True
        self.connected = False
        self.err = None
        self.logf = None
        if logdir:
            name = os.path.basename(port)
            self.logf = open(os.path.join(logdir, f"{name}.log"), "a", encoding="utf-8")

    def open(self):
        s = serial.Serial()
        s.port, s.baudrate, s.timeout = self.port, self.baud, 0.2
        s.dtr = False      # acarken kart resetlenmesin
        s.rts = False
        s.open()
        self.ser = s
        self.connected = True
        self.err = None

    def reset_board(self):
        if self.ser:
            try:
                self.ser.dtr = False
                self.ser.rts = True
                time.sleep(0.12)
                self.ser.rts = False
            except Exception as e:  # noqa
                self.err = str(e)

    def run(self):
        buf = b""
        while self.alive:
            if not self.ser:
                try:
                    self.open()
                except Exception as e:  # port yok / mesgul: 2 s'de bir dene
                    self.err = str(e)
                    self.connected = False
                    time.sleep(2)
                    continue
            try:
                chunk = self.ser.read(512)
            except Exception as e:
                self.err = str(e)
                self.connected = False
                try:
                    self.ser.close()
                except Exception:
                    pass
                self.ser = None
                continue
            if not chunk:
                continue
            buf += chunk
            while b"\n" in buf:
                raw, buf = buf.split(b"\n", 1)
                line = raw.decode("utf-8", errors="replace").rstrip("\r")
                if self.logf:
                    self.logf.write(f"{time.strftime('%H:%M:%S')} {line}\n")
                    self.logf.flush()
                if self.label == "?":
                    c = classify(line)
                    if c:
                        self.label = c
                self.q.put((self.label, line, time.time()))


class ReplayReader(threading.Thread):
    """Kayitli gateway ciktisini [ms] zaman damgalarina gore oynatir."""

    def __init__(self, path, speed, outq, label="gw"):
        super().__init__(daemon=True)
        self.path, self.speed, self.q, self.label = path, speed, outq, label
        self.port, self.connected, self.err = path, True, None
        self.finished = False

    def reset_board(self):
        pass

    def run(self):
        start = time.time()
        vt = 0.0                     # kayittaki zaman (s)
        with open(self.path, encoding="utf-8", errors="replace") as f:
            for line in f:
                m = re.match(r"\[(\d+)\]", line)
                if m:
                    vt = int(m.group(1)) / 1000.0
                    if self.speed > 0:
                        dt = start + vt / self.speed - time.time()
                        if dt > 0:
                            time.sleep(dt)
                # Sanal saat: hiz ne olursa olsun kayittaki zaman akisi korunur
                self.q.put((self.label, line.rstrip("\n"), start + vt))
        self.finished = True


# ---------------------------------------------------------------------
# Curses arayuzu
# ---------------------------------------------------------------------
COLORS = {}


def init_colors():
    curses.start_color()
    try:
        curses.use_default_colors()
        bg = -1
    except curses.error:
        bg = curses.COLOR_BLACK
    pairs = {"green": curses.COLOR_GREEN, "red": curses.COLOR_RED, "yellow": curses.COLOR_YELLOW,
             "blue": curses.COLOR_BLUE, "magenta": curses.COLOR_MAGENTA, "cyan": curses.COLOR_CYAN,
             "white": curses.COLOR_WHITE}
    for i, (k, c) in enumerate(pairs.items(), start=1):
        curses.init_pair(i, c, bg)
        COLORS[k] = curses.color_pair(i)
    curses.init_pair(20, curses.COLOR_BLACK, curses.COLOR_CYAN)
    COLORS["title"] = curses.color_pair(20)
    curses.init_pair(21, curses.COLOR_WHITE, curses.COLOR_RED)
    COLORS["alarmbar"] = curses.color_pair(21) | curses.A_BOLD


def put(win, y, x, text, attr=0, maxw=None):
    h, w = win.getmaxyx()
    if y < 0 or y >= h or x >= w:
        return
    room = w - x - 1 if maxw is None else min(maxw, w - x - 1)
    if room <= 0:
        return
    try:
        win.addstr(y, x, text[:room], attr)
    except curses.error:
        pass


def box(win, y, x, h, w, title):
    for i in range(h):
        put(win, y + i, x, "|", COLORS["blue"])
        put(win, y + i, x + w - 1, "|", COLORS["blue"])
    put(win, y, x, "+" + "-" * (w - 2) + "+", COLORS["blue"])
    put(win, y + h - 1, x, "+" + "-" * (w - 2) + "+", COLORS["blue"])
    put(win, y, x + 2, f" {title} ", COLORS["cyan"] | curses.A_BOLD)


def ago(t, now=None):
    if t is None:
        return "-"
    d = max(0.0, (now if now is not None else time.time()) - t)
    return f"{d:.0f}s" if d < 100 else f"{d / 60:.0f}dk"


def draw(scr, model, readers, sel, paused):
    scr.erase()
    H, W = scr.getmaxyx()
    if H < 28 or W < 100:
        put(scr, 0, 0, f"Pencere cok kucuk ({W}x{H}). En az 100x28 olmali. q: cikis", COLORS["yellow"])
        scr.refresh()
        return
    # Baslik
    src = "  ".join(f"{SRC_NAMES.get(r.label, r.label)}:{os.path.basename(r.port)}"
                    f"{'' if r.connected else ' (YOK)'}" for r in readers)
    put(scr, 0, 0, f" MedChain Test Terminali | {src} | {int(time.time() - model.t0)} s ".ljust(W),
        COLORS["title"])
    put(scr, 1, 0, " q cikis  1 GW 2 N2 3 N4 4 hepsi  p duraklat  R reset  c temizle  s rapor", COLORS["cyan"])

    alarms = model.visible_alarms()
    if alarms:
        put(scr, 2, 0, (" ALARM: " + " | ".join(a["desc"] for a in alarms)).ljust(W), COLORS["alarmbar"])

    LW = 58
    RW = W - LW - 1
    # --- Dugumler
    y = 3
    box(scr, y, 0, 8, LW, "DUGUMLER")

    def st_attr(st):
        return COLORS["green"] if st == "ONLINE" else COLORS["red"] if st == "OFFLINE" else COLORS["yellow"]

    g = model.gw
    gw_alive = g["last_line"] and time.time() - g["last_line"] < 3
    gw_txt = "CANLI" if gw_alive else "SESSIZ"
    put(scr, y + 1, 2, "N3 GW", curses.A_BOLD)
    put(scr, y + 1, 9, f"{gw_txt:<8}", COLORS["green"] if gw_alive else COLORS["red"])
    put(scr, y + 1, 18, f"up {g['uptime_s'] or '-'}s  mod {g['mode'] or '?'}  "
                        f"kanal {g['channel'] or '?'}  @MQ {g['mq_count']}")
    rows = [(1, "N1 dolap", y + 2), (2, "N2 erisim", y + 3), (4, "N4 kutu", y + 4)]
    for n, name, yy in rows:
        nd = model.nodes[n]
        put(scr, yy, 2, name, curses.A_BOLD)
        st = nd["state"] if not (n == 1 and nd["state"] != "ONLINE") else (nd["state"] + " (kurulmadi)")
        put(scr, yy, 13, f"{st:<10}", st_attr(nd["state"]))
        if n == 1 and model.n1:
            put(scr, yy, 30, f"{model.n1.get('temp_c')} C  %{model.n1.get('rh')}")
        if n == 2:
            f = nd["flags"]
            door = "ACIK" if model.n2_door else "KAPALI" if model.n2_door is not None else "-"
            put(scr, yy, 24, f"kapi {door:<6}", COLORS["yellow"] if model.n2_door else 0)
            fl = [k for k in ("alarm", "granted", "rfid_fault") if f.get(k)]
            put(scr, yy, 37, " ".join(fl) if fl else "", COLORS["red"])
        if n == 4 and model.n4:
            d = model.n4
            rssi = model.stats.get("4", {}).get("rssi", "-")
            put(scr, yy, 24, f"{d.get('temp_c')}C %{d.get('rh')} {d.get('accel_peak_g')}g RSSI {rssi}")
            fl = [k for k, v in (d.get("flags") or {}).items() if v]
            put(scr, yy + 1, 13, " ".join(fl), COLORS["red"])
    if model.gw.get("mac"):
        put(scr, y + 6, 2, f"GW MAC {model.gw['mac']}" +
            (f"  (N4 ogrendi)" if model.n4_learned_mac else ""), COLORS["cyan"])

    # --- Istatistik
    y = 11
    box(scr, y, 0, 7, LW, "AG ISTATISTIGI (5 s)")
    put(scr, y + 1, 2, "Dugum Bag.     Alinan  Kayip    %  Gecikme ort/max Pkayip", curses.A_BOLD)
    for i, n in enumerate(("1", "2", "4")):
        s = model.stats.get(n)
        if not s:
            put(scr, y + 2 + i, 2, f"N{n}    -")
            continue
        rx, lost = s.get("rx", 0), s.get("lost", 0)
        pct = 100.0 * lost / (rx + lost) if rx + lost else 0
        la, lm = s.get("latency_ms_avg"), s.get("latency_ms_max")
        lat = f"{la:.1f}/{lm:.1f} ms" if isinstance(la, (int, float)) else "-"
        put(scr, y + 2 + i, 2, f"N{n}    {s.get('link', ''):<8} {rx:>7} {lost:>6} {pct:>5.1f}  "
                               f"{lat:<15} {s.get('ping_lost', '-')}",
            COLORS["red"] if lost else 0)
    can = model.can
    if can:
        bs = can.get("bus_state")
        put(scr, y + 5, 2, f"CAN {bs} tx_err={can.get('tx_err')} rx_err={can.get('rx_err')}",
            COLORS["green"] if bs == "OK" else COLORS["red"])

    # --- Test listesi (sag ust)
    n_ok = sum(1 for c in model.checks if c.done_at)
    ch_h = len(model.checks) + 2
    box(scr, 3, LW + 1, ch_h, RW, f"TEST LISTESI {n_ok}/{len(model.checks)}")
    for i, c in enumerate(model.checks):
        mark = "[x]" if c.done_at else "[ ]"
        attr = COLORS["green"] if c.done_at else 0
        txt = f"{mark} {c.text}"
        if not c.done_at:
            txt += f"  - {c.hint}"
        put(scr, 4 + i, LW + 3, txt, attr, RW - 4)

    # --- Son olaylar (sol alt, istatistigin altinda) ve sag alt
    ey = 18
    eh = max(4, (H - ey) // 2)
    box(scr, ey, 0, eh, LW, "SON OLAYLAR")
    for i, (t, color, text) in enumerate(list(model.events)[: eh - 2]):
        put(scr, ey + 1 + i, 2, f"{time.strftime('%H:%M:%S', time.localtime(t))} {text}",
            COLORS.get(color, 0), LW - 3)

    # --- Ham log (alt, tam genislik)
    ry = ey + eh
    rh = H - ry
    title = {"gw": "GW ham cikti", "n2": "Node 2 ham cikti", "n4": "Node 4 ham cikti",
             "all": "Tum portlar"}[sel] + (" (DURAKLATILDI)" if paused else "")
    if rh >= 3:
        box(scr, ry, 0, rh, W, title)
        lines = list(model.raw[sel])[-(rh - 2):]
        for i, l in enumerate(lines):
            attr = COLORS["red"] if ("HATA" in l or "ALARM" in l) else \
                COLORS["cyan"] if l.lstrip().startswith(("@MQ", "GW| @MQ")) else 0
            put(scr, ry + 1 + i, 2, l, attr, W - 4)

    # Sag taraf: alarm listesi (test listesinin altinda)
    ay = 3 + ch_h
    ah = ey + eh - ay
    if ah >= 3:
        box(scr, ay, LW + 1, ah, RW, "AKTIF ALARMLAR")
        if not alarms:
            put(scr, ay + 1, LW + 3, "Alarm yok", COLORS["green"])
        for i, a in enumerate(alarms[: ah - 2]):
            put(scr, ay + 1 + i, LW + 3, f"{ago(a['t'], model.now()):>4} {a['desc']}", COLORS["red"], RW - 4)
    scr.refresh()


def run_curses(scr, model, readers, q, logdir):
    curses.curs_set(0)
    scr.nodelay(True)
    init_colors()
    sel, paused = "gw", False
    frozen = None
    last_draw = 0
    while True:
        try:
            while True:
                src, line, t = q.get_nowait()
                model.feed(src, line, t)
        except queue.Empty:
            pass
        ch = scr.getch()
        if ch in (ord("q"), ord("Q")):
            break
        if ch in (ord("1"), ord("2"), ord("3"), ord("4")):
            sel = {ord("1"): "gw", ord("2"): "n2", ord("3"): "n4", ord("4"): "all"}[ch]
        if ch == ord("p"):
            paused = not paused
            frozen = {k: deque(v, maxlen=400) for k, v in model.raw.items()} if paused else None
        if ch == ord("c"):
            model.events.clear()
        if ch == ord("R"):
            for r in readers:
                if r.label == sel or (sel == "all"):
                    r.reset_board()
            model.event("yellow", f"Reset gonderildi: {sel}")
        if ch == ord("s"):
            path = save_report(model, logdir)
            model.event("cyan", f"Rapor kaydedildi: {path}")
        if time.time() - last_draw > 0.1:
            raw_backup = None
            if paused and frozen:
                raw_backup, model.raw = model.raw, frozen
            draw(scr, model, readers, sel, paused)
            if raw_backup is not None:
                model.raw = raw_backup
            last_draw = time.time()
        time.sleep(0.02)


def save_report(model, logdir):
    d = logdir or HERE
    path = os.path.join(d, f"rapor_{time.strftime('%Y%m%d_%H%M%S')}.md")
    with open(path, "w", encoding="utf-8") as f:
        f.write(model.report())
    return path


def run_plain(model, readers, q, until_done=False):
    """curses'siz mod: islenen olaylari satir satir yazar."""
    shown = 0
    try:
        while True:
            try:
                src, line, t = q.get(timeout=0.2)
                model.feed(src, line, t)
            except queue.Empty:
                if until_done and all(getattr(r, "finished", False) for r in readers) and q.empty():
                    break
            ev = list(model.events)
            new = len(ev) - shown
            if new > 0:
                for t, color, text in reversed(ev[:new]):
                    print(f"{time.strftime('%H:%M:%S', time.localtime(t))}  {text}")
                shown = len(ev)
    except KeyboardInterrupt:
        pass


def main():
    ap = argparse.ArgumentParser(description="MedChain test terminali")
    ap.add_argument("--gw", help="Node 3 gateway seri portu (or. /dev/ttyUSB0)")
    ap.add_argument("--n2", help="Node 2 seri portu (opsiyonel)")
    ap.add_argument("--n4", help="Node 4 seri portu (opsiyonel)")
    ap.add_argument("--baud", type=int, default=115200)
    ap.add_argument("--replay", help="kayitli gateway ciktisini oynat (or. mock_out/gateway_serial.log)")
    ap.add_argument("--speed", type=float, default=10.0, help="replay hizi (0 = beklemeden)")
    ap.add_argument("--plain", action="store_true", help="curses'siz, satir satir cikti")
    ap.add_argument("--report", action="store_true", help="bitince test raporunu yazdir (replay)")
    ap.add_argument("--nolog", action="store_true", help="ham ciktilari logs/ altina kaydetme")
    args = ap.parse_args()

    users = load_user_names()
    model = Model(users)
    q = queue.Queue()
    readers = []
    logdir = None
    if not args.nolog and not args.replay:
        logdir = os.path.join(HERE, "logs", time.strftime("%Y%m%d_%H%M%S"))
        os.makedirs(logdir, exist_ok=True)

    if args.replay:
        readers.append(ReplayReader(args.replay, args.speed, q))
    else:
        if serial is None:
            sys.exit("pyserial yok: sudo apt install python3-serial  (veya pip install pyserial)")
        ports = []
        if args.gw or args.n2 or args.n4:
            for label, p in (("gw", args.gw), ("n2", args.n2), ("n4", args.n4)):
                if p:
                    ports.append((p, label))
        else:
            found = sorted(glob.glob("/dev/ttyUSB*") + glob.glob("/dev/ttyACM*"))
            if not found:
                sys.exit("Seri port bulunamadi. Kartlari takin veya --gw /dev/ttyUSB0 verin.")
            ports = [(p, "?") for p in found]
            print("Otomatik: " + ", ".join(found) + "  (portlar ciktilarina gore GW/N2/N4 olarak etiketlenir)")
        for p, label in ports:
            readers.append(SerialReader(p, label, args.baud, q, logdir))
    for r in readers:
        r.start()

    try:
        if args.plain or args.replay and args.report:
            run_plain(model, readers, q, until_done=bool(args.replay))
        else:
            curses.wrapper(run_curses, model, readers, q, logdir)
    finally:
        for r in readers:
            r.alive = False
    if logdir:
        path = save_report(model, logdir)
        print(f"Ham loglar ve rapor: {logdir}  ({os.path.basename(path)})")
    print(model.report())


if __name__ == "__main__":
    main()
