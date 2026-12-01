#!/usr/bin/env python3
"""Raspberry Pi logger'inin mock testi (paho/Mosquitto gerekmez).

Gateway simulasyonunun yayinladigi mesajlar (mock_out/mqtt.jsonl) sanal
zamanla MessageStore'a verilir; sonra kayit politikasi, silinemezlik
tetikleyicileri ve CSV disa aktarma denetlenir.
Kullanim: python3 test_logger.py mock_out/mqtt.jsonl mock_out/medchain.db
"""
import io
import json
import os
import sqlite3
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "raspberry_pi", "logger"))
import logger  # noqa: E402
import export_csv  # noqa: E402

fails = 0


def check(ok, text):
    global fails
    print(f"  [{'OK ' if ok else 'HATA'}] {text}")
    if not ok:
        fails += 1


def main():
    src = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, "mock_out", "mqtt.jsonl")
    db = sys.argv[2] if len(sys.argv) > 2 else os.path.join(HERE, "mock_out", "medchain.db")
    for ext in ("", "-wal", "-shm"):
        if os.path.exists(db + ext):
            os.remove(db + ext)

    recs = [json.loads(line) for line in open(src, encoding="utf-8")]
    base = 1765800000.0                               # sanal Pi saati
    store = logger.MessageStore(db)
    for r in recs:
        store.handle(r["topic"], json.dumps(r["payload"], separators=(",", ":")), now=base + r["t"] / 1000)
    store.close()

    con = sqlite3.connect(db)
    cnt = dict(con.execute("SELECT kind, COUNT(*) FROM messages GROUP BY kind").fetchall())
    n_stats_in = sum(1 for r in recs if r["topic"] == "medchain/stats")
    n_alarm_in = sum(1 for r in recs if r["topic"] == "medchain/alarm")
    n_tel_in = sum(1 for r in recs if r["topic"].endswith("/telemetry"))
    print("Logger (SQLite) testi:")
    print(f"  kayitlar: {cnt}")
    check(cnt.get("alarm") == n_alarm_in, f"tum alarmlar yazildi ({n_alarm_in})")
    check(cnt.get("telemetry") == n_tel_in, f"tum telemetri yazildi ({n_tel_in})")
    check(1 <= cnt.get("stats", 0) <= 3 and n_stats_in > 10,
          f"stats dakikada bir ({n_stats_in} geldi, {cnt.get('stats')} yazildi)")
    nodes = {r[0] for r in con.execute("SELECT DISTINCT node FROM messages WHERE kind='status'")}
    check(nodes == {1, 2, 4}, f"status kayitlarinda node alani dolu {sorted(nodes)}")
    for sql, what in (("DELETE FROM messages WHERE id=1", "silinemez"),
                      ("UPDATE messages SET payload='x' WHERE id=1", "degistirilemez")):
        try:
            con.execute(sql)
            con.commit()
            check(False, f"kayitlar {what}")
        except sqlite3.DatabaseError as e:
            check("Kayitlar" in str(e), f"kayitlar {what} ({e})")
    con.close()

    buf = io.StringIO()
    n = export_csv.export(db, kind="alarm", out=buf)
    csv = buf.getvalue()
    head = csv.splitlines()[0] if csv else ""
    check(csv.startswith("﻿") and head.startswith("﻿received_at;topic;node;code;active"),
          f"CSV: BOM + basliklar ({head[1:60]}...)")
    check(n == n_alarm_in, f"CSV alarm satir sayisi {n}")
    with open(os.path.join(os.path.dirname(db), "alarmlar.csv"), "w", encoding="utf-8") as f:
        f.write(csv)
    print(f"{'BASARILI' if not fails else 'BASARISIZ'}: {fails} hata")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
