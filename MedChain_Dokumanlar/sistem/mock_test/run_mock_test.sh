#!/usr/bin/env bash
# =====================================================================
#  MedChain · PC mock testi (donanim / Raspberry Pi gerekmez)
#    cd MedChain_Dokumanlar/sistem/mock_test && ./run_mock_test.sh
#  Adimlar:
#    0) Ortak protokol dosyalari tum projelerde AYNI mi?
#    1) Gateway cekirdegi (gercek gw_core.cpp) + Node 1/2/4 simulatoru
#    2) Uretilen JSON'lar dashboard'un parse.ts / catalog.ts kurallarina uyuyor mu?
#    3) Pi logger'i: SQLite kayit politikasi, silinemezlik, CSV
#    4) Test terminali gateway ciktisini cozup test listesini isaretleyebiliyor mu?
#  Ciktilar: mock_out/ (mqtt.jsonl, gateway_serial.log, medchain.db, alarmlar.csv)
#  Gereken: g++ (C++17), python3
# =====================================================================
set -u
cd "$(dirname "$0")"
ESP="$(cd ../../.. && pwd)"
GW="$ESP/Gateway/node3_gateway_idf/main"
ORTAK="../ortak"
OUT="mock_out"
mkdir -p "$OUT"
FAIL=0
step() { echo; echo "=== $* ==="; }

step "0) Ortak protokol dosyalari"
for f in can_protocol.h espnow_protocol.h temp_alarm.h; do
  for dst in "$GW" "$ESP/RFID_MAGNETIC/node2_access_idf/main" "$ESP/TasimaKutusu/main" "../node1_cold_idf/main"; do
    [[ -f "$dst/$f" ]] || continue
    if cmp -s "$ORTAK/$f" "$dst/$f"; then echo "  [OK ] $f == ${dst#$ESP/}"
    else echo "  [HATA] $f FARKLI: ${dst#$ESP/}  (sistem/guncelle.sh ile esitleyin)"; FAIL=1; fi
  done
done

step "1) Gateway cekirdegi + dugum simulatoru"
g++ -std=c++17 -O1 -Wall -Wextra -I"$GW" -I"$ORTAK" sim_main.cpp "$GW/gw_core.cpp" -o "$OUT/sim" || { echo "derleme hatasi"; exit 1; }
"$OUT/sim" "$OUT" || FAIL=1

step "2) Dashboard uyumlulugu"
python3 check_dashboard_compat.py "$OUT/mqtt.jsonl" || FAIL=1

step "3) Raspberry Pi logger"
python3 test_logger.py "$OUT/mqtt.jsonl" "$OUT/medchain.db" || FAIL=1

step "4) Test terminali (replay)"
python3 "$ESP/MedChain_Terminal/medchain_terminal.py" --replay "$OUT/gateway_serial.log" --speed 0 --report \
  > "$OUT/terminal_replay.txt" 2>&1 || FAIL=1
sed -n '/## Test listesi/,/## Ag/p' "$OUT/terminal_replay.txt" | grep -E '^\- \[' | sed 's/^/  /'
DONE=$(grep -c '^\- \[x\]' "$OUT/terminal_replay.txt")
# Senaryoda N2 kablosu bilerek cekildigi icin "kayip 0" maddesi isaretlenmez: 14/15 beklenir
if [[ "$DONE" -ge 14 ]]; then echo "  [OK ] terminal $DONE/15 maddeyi isaretledi"; else echo "  [HATA] terminal sadece $DONE/15"; FAIL=1; fi

echo
if [[ $FAIL == 0 ]]; then echo "##### MOCK TEST BASARILI #####"; else echo "##### MOCK TEST BASARISIZ #####"; fi
echo "Terminali mock veriyle canli izlemek icin:"
echo "  python3 $ESP/MedChain_Terminal/medchain_terminal.py --replay $PWD/$OUT/gateway_serial.log"
exit $FAIL
