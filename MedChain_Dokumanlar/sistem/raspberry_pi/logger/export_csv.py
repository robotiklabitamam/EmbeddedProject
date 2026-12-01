#!/usr/bin/env python3
"""MedChain kayitlarini CSV olarak disa aktarir (raspberry_pi/README.md bolum 7.3).

  python3 export_csv.py --kind alarm --from 2026-12-15 --to 2026-12-16 > alarmlar.csv
  python3 export_csv.py --kind telemetry --node 4 --db /yol/medchain.db > n4.csv

Ayirici ';', UTF-8 BOM (Excel'de Turkce karakterler duzgun acilsin).
Sutunlar: received_at;topic;node; + payload'daki alanlar (JSON acilarak,
ic ice nesneler 'flags.door_open' gibi noktali adla).
"""
import argparse
import csv
import json
import os
import sqlite3
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import config  # noqa: E402

KINDS = ("telemetry", "access", "event", "alarm", "status", "stats", "gateway")


def flatten(obj, prefix=""):
    out = {}
    for k, v in obj.items():
        key = f"{prefix}{k}"
        if isinstance(v, dict):
            out.update(flatten(v, key + "."))
        else:
            out[key] = v
    return out


def fmt(v):
    if v is None:
        return ""
    if isinstance(v, bool):
        return "true" if v else "false"
    if isinstance(v, float):
        return f"{v:g}".replace(".", ",")      # Excel (tr-TR) ondalik virgul
    return str(v)


def export(db_path, kind=None, date_from=None, date_to=None, node=None, out=sys.stdout):
    q = "SELECT received_at, topic, node, payload FROM messages WHERE 1=1"
    args = []
    if kind:
        q += " AND kind = ?"
        args.append(kind)
    if node is not None:
        q += " AND node = ?"
        args.append(node)
    if date_from:
        q += " AND received_at >= ?"
        args.append(date_from)
    if date_to:
        q += " AND received_at < ?"
        args.append(date_to)
    q += " ORDER BY id"
    db = sqlite3.connect(f"file:{db_path}?mode=ro", uri=True)
    rows = db.execute(q, args).fetchall()
    db.close()

    parsed, cols = [], []
    for rec, topic, nd, payload in rows:
        try:
            obj = json.loads(payload)
            flat = flatten(obj) if isinstance(obj, dict) else {"payload": payload}
        except json.JSONDecodeError:
            flat = {"payload": payload}
        for k in flat:
            if k not in cols and k != "node":
                cols.append(k)
        parsed.append((rec, topic, nd, flat))

    out.write("﻿")
    w = csv.writer(out, delimiter=";", lineterminator="\n")
    w.writerow(["received_at", "topic", "node"] + cols)
    for rec, topic, nd, flat in parsed:
        w.writerow([rec, topic, "" if nd is None else nd] + [fmt(flat.get(c)) for c in cols])
    return len(parsed)


def main():
    ap = argparse.ArgumentParser(description="MedChain CSV disa aktarma")
    ap.add_argument("--kind", choices=KINDS)
    ap.add_argument("--from", dest="date_from", help="YYYY-MM-DD (dahil)")
    ap.add_argument("--to", dest="date_to", help="YYYY-MM-DD (haric)")
    ap.add_argument("--node", type=int)
    ap.add_argument("--db", default=config.DB_PATH)
    a = ap.parse_args()
    n = export(a.db, a.kind, a.date_from, a.date_to, a.node)
    print(f"{n} satir", file=sys.stderr)


if __name__ == "__main__":
    main()
