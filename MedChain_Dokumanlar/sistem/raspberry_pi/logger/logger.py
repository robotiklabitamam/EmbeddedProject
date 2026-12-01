#!/usr/bin/env python3
"""MedChain logger: medchain/# -> SQLite, silinemez/degistirilemez kayit.

raspberry_pi/README.md bolum 7. Veritabani mantigi (MessageStore) MQTT'den
bagimsizdir; PC'deki mock test onu paho olmadan dogrudan kullanir.

Calistirma (Pi):  python3 /opt/medchain/logger/logger.py
Gereksinim:       sudo apt install python3-paho-mqtt   (paho-mqtt 2.x)
"""
import json
import logging
import os
import sqlite3
import sys
import time
from datetime import datetime

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import config  # noqa: E402

SCHEMA = """
CREATE TABLE IF NOT EXISTS messages (
  id          INTEGER PRIMARY KEY AUTOINCREMENT,
  received_at TEXT    NOT NULL,
  topic       TEXT    NOT NULL,
  payload     TEXT    NOT NULL,
  node        INTEGER,
  kind        TEXT
);
CREATE INDEX IF NOT EXISTS idx_kind_time ON messages(kind, received_at);
CREATE TRIGGER IF NOT EXISTS no_update BEFORE UPDATE ON messages
BEGIN SELECT RAISE(ABORT, 'Kayitlar degistirilemez'); END;
CREATE TRIGGER IF NOT EXISTS no_delete BEFORE DELETE ON messages
BEGIN SELECT RAISE(ABORT, 'Kayitlar silinemez'); END;
"""

log = logging.getLogger("medchain-logger")


def kind_of(topic):
    """medchain/... -> 'telemetry','access','event','alarm','status','stats','gateway'"""
    p = topic.split("/")
    if len(p) < 2 or p[0] != "medchain":
        return None
    if p[1] == "alarm":
        return "alarm"
    if p[1] == "stats":
        return "stats"
    if p[1] == "gateway":
        return "gateway"
    if p[1] == "node" and len(p) == 4:
        return p[3] if p[3] in ("telemetry", "access", "event", "status") else None
    return None


def node_of(topic, payload_obj):
    if isinstance(payload_obj, dict) and isinstance(payload_obj.get("node"), int):
        return payload_obj["node"]
    p = topic.split("/")
    if len(p) >= 3 and p[1] == "node" and p[2].isdigit():
        return int(p[2])
    if len(p) >= 2 and p[1] == "gateway":
        return 3
    return None


def iso_now(ts=None):
    return datetime.fromtimestamp(ts if ts is not None else time.time()).isoformat(timespec="milliseconds")


class MessageStore:
    """Append-only SQLite deposu + kayit politikasi."""

    def __init__(self, path, stats_every_s=60, commit_every_n=50, commit_every_s=2.0):
        d = os.path.dirname(path)
        if d:
            os.makedirs(d, exist_ok=True)
        self.db = sqlite3.connect(path, check_same_thread=False)
        self.db.execute("PRAGMA journal_mode=WAL")
        self.db.executescript(SCHEMA)
        self.db.commit()
        self.stats_every_s = stats_every_s
        self.commit_every_n = commit_every_n
        self.commit_every_s = commit_every_s
        self.last_stats = -1e9
        self.pending = 0
        self.last_commit = time.time()
        self.received = 0
        self.written = 0
        self.skipped = 0

    def handle(self, topic, payload, now=None):
        """Bir MQTT mesajini isler. Yazildiysa True."""
        now = time.time() if now is None else now
        self.received += 1
        kind = kind_of(topic)
        if kind is None:
            self.skipped += 1
            return False
        if isinstance(payload, (bytes, bytearray)):
            payload = payload.decode("utf-8", errors="replace")
        if kind == "stats":
            if now - self.last_stats < self.stats_every_s:
                self.skipped += 1
                return False
            self.last_stats = now
        try:
            obj = json.loads(payload)
        except json.JSONDecodeError:
            obj = None                      # yine de ham haliyle kaydedilir
        self.db.execute(
            "INSERT INTO messages(received_at, topic, payload, node, kind) VALUES (?,?,?,?,?)",
            (iso_now(now), topic, payload, node_of(topic, obj), kind))
        self.written += 1
        self.pending += 1
        self.maybe_commit(now)
        return True

    def maybe_commit(self, now=None, force=False):
        now = time.time() if now is None else now
        if self.pending and (force or self.pending >= self.commit_every_n
                             or now - self.last_commit >= self.commit_every_s):
            self.db.commit()
            self.pending = 0
            self.last_commit = now

    def close(self):
        self.maybe_commit(force=True)
        self.db.close()


def main():
    logging.basicConfig(level=logging.INFO, format="%(asctime)s %(levelname)s %(message)s")
    try:
        import paho.mqtt.client as mqtt
    except ImportError:
        sys.exit("paho-mqtt yok: sudo apt install python3-paho-mqtt")

    store = MessageStore(config.DB_PATH, config.STATS_EVERY_S, config.COMMIT_EVERY_N,
                         config.COMMIT_EVERY_S)

    def on_connect(client, userdata, flags, reason_code, properties=None):
        log.info("Broker'a baglandi (%s), abone: %s", reason_code, config.TOPIC)
        client.subscribe(config.TOPIC, qos=1)

    def on_disconnect(client, userdata, *args):
        log.warning("Broker baglantisi koptu, %d s'de bir yeniden denenecek", config.RECONNECT_S)

    def on_message(client, userdata, msg):
        try:
            store.handle(msg.topic, msg.payload)
        except sqlite3.Error as e:
            log.error("SQLite hatasi: %s", e)

    client = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2, client_id=config.CLIENT_ID)
    client.on_connect = on_connect
    client.on_disconnect = on_disconnect
    client.on_message = on_message
    client.reconnect_delay_set(min_delay=config.RECONNECT_S, max_delay=config.RECONNECT_S)

    while True:
        try:
            client.connect(config.BROKER_HOST, config.BROKER_PORT, keepalive=30)
            break
        except OSError as e:
            log.warning("Broker'a baglanilamadi (%s), %d s sonra tekrar", e, config.RECONNECT_S)
            time.sleep(config.RECONNECT_S)

    client.loop_start()
    last_summary = time.time()
    try:
        while True:
            time.sleep(0.5)
            store.maybe_commit()
            if time.time() - last_summary >= config.SUMMARY_EVERY_S:
                last_summary = time.time()
                log.info("alindi=%d yazildi=%d atlandi=%d", store.received, store.written, store.skipped)
    except KeyboardInterrupt:
        pass
    finally:
        client.loop_stop()
        store.close()


if __name__ == "__main__":
    main()
