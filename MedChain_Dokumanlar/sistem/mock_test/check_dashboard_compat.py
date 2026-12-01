#!/usr/bin/env python3
"""Gateway'in urettigi her MQTT mesajini dashboard'un kurallarina gore denetler.

* Website/dashboard/src/data/parse.ts'teki zorunlu alan kurallarinin Python
  karsiligi (parse.ts degisirse bu dosya da guncellenmeli).
* Alarm / erisim / tasima olay kodlari dashboard'un catalog.ts dosyasindan
  OKUNUR: gateway'in gonderdigi her kod dashboard'da tanimli olmali.
Kullanim: python3 check_dashboard_compat.py mock_out/mqtt.jsonl [dashboard_src]
"""
import json
import os
import re
import sys
from collections import Counter

HERE = os.path.dirname(os.path.abspath(__file__))
DEFAULT_SRC = os.path.join(HERE, "..", "..", "..", "Website", "dashboard", "src")


def is_num(v):
    return isinstance(v, (int, float)) and not isinstance(v, bool)


def is_str(v):
    return isinstance(v, str)


def is_bool(v):
    return isinstance(v, bool)


def catalog_keys(src, const_name):
    txt = open(os.path.join(src, "catalog.ts"), encoding="utf-8").read()
    m = re.search(rf"export const {const_name}\b[^=]*=\s*\{{(.*?)\n\}};", txt, re.S)
    if not m:
        raise SystemExit(f"catalog.ts icinde {const_name} bulunamadi")
    return set(re.findall(r"^\s*([A-Z_]+)\s*:", m.group(1), re.M))


def check(topic, o, cat):
    """(tip, hata) -> hata None ise dashboard mesaji kabul eder."""
    p = topic.split("/")
    if p[0] != "medchain" or not isinstance(o, dict):
        return None, "topic/JSON"
    key = "/".join(p[1:])
    need = lambda fields: next((f for f, fn in fields.items() if not fn(o.get(f))), None)  # noqa: E731
    if key == "gateway/status":
        f = need({"online": is_bool})
        return "gateway_status", f and f"eksik {f}"
    if key == "stats":
        if not isinstance(o.get("per_node"), dict):
            return "stats", "per_node"
        for n, s in o["per_node"].items():
            if not (is_num(s.get("rx")) and is_num(s.get("lost"))):
                return "stats", f"per_node[{n}] rx/lost"
        bs = (o.get("can") or {}).get("bus_state", "OK")
        if bs not in ("OK", "WARNING", "ERROR_PASSIVE", "BUS_OFF"):
            return "stats", f"bus_state {bs}"
        return "stats", None
    if key == "alarm":
        f = need({"node": is_num, "code": is_str, "active": is_bool})
        if f:
            return "alarm", f"eksik {f}"
        if o["code"] not in cat["alarms"]:
            return "alarm", f"catalog.ts'te olmayan alarm kodu {o['code']}"
        return "alarm", None
    if p[1] == "node" and len(p) == 4:
        n, kind = int(p[2]), p[3]
        if kind == "status":
            f = o.get("state") in ("ONLINE", "OFFLINE")
            return "node_status", None if f else "state"
        if kind == "telemetry" and n in (1, 4):
            f = need({"temp_c": is_num, "rh": is_num, "seq": is_num})
            return f"telemetry{n}", f and f"eksik {f}"
        if kind == "access" and n == 2:
            f = need({"event": is_str, "seq": is_num})
            if f:
                return "access", f"eksik {f}"
            if o["event"] not in cat["access"]:
                return "access", f"catalog.ts'te olmayan erisim olayi {o['event']}"
            return "access", None
        if kind == "event" and n == 4:
            f = need({"event": is_str, "active": is_bool, "seq": is_num})
            if f:
                return "event4", f"eksik {f}"
            if o["event"] not in cat["transport"]:
                return "event4", f"catalog.ts'te olmayan tasima olayi {o['event']}"
            return "event4", None
    return None, "bilinmeyen topic"


def main():
    path = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, "mock_out", "mqtt.jsonl")
    src = sys.argv[2] if len(sys.argv) > 2 else DEFAULT_SRC
    cat = {"alarms": catalog_keys(src, "ALARMS"), "access": catalog_keys(src, "ACCESS_EVENTS"),
           "transport": catalog_keys(src, "TRANSPORT_EVENTS")}
    ok, bad = Counter(), []
    for line in open(path, encoding="utf-8"):
        rec = json.loads(line)
        typ, err = check(rec["topic"], rec["payload"], cat)
        if err:
            bad.append(f"{rec['topic']}: {err}  {json.dumps(rec['payload'])[:120]}")
        else:
            ok[typ] += 1
    print("Dashboard uyumlulugu (parse.ts kurallari + catalog.ts kodlari):")
    for k, v in sorted(ok.items()):
        print(f"  [OK ] {k:<15} {v} mesaj")
    for b in bad[:20]:
        print(f"  [HATA] {b}")
    print(f"{'BASARILI' if not bad else 'BASARISIZ'}: {sum(ok.values())} kabul, {len(bad)} red")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
