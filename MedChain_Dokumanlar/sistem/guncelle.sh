#!/usr/bin/env bash
# =====================================================================
#  MedChain · guncelle.sh
#  1) ortak/ altindaki protokol dosyalarini (TEK KAYNAK) tum projelere kopyalar
#  2) Calisma klasorlerindeki firmware'lerin, terminalin ve dashboard'un kaynak kodunu
#     sistem/kopya/ altina alir: MedChain_Dokumanlar tek basina paylasilinca
#     da sistemin tamami icinde olsun (build/, sdkconfig, logs/ alinmaz).
#  Kullanim:  ./guncelle.sh          (her ikisi)
#             ./guncelle.sh --sadece-protokol
# =====================================================================
set -euo pipefail
cd "$(dirname "$0")"
SISTEM="$PWD"
ESP="$(cd ../.. && pwd)"

N2="$ESP/RFID_MAGNETIC/node2_access_idf"
N3="$ESP/Gateway/node3_gateway_idf"
N4="$ESP/TasimaKutusu"
N1="$SISTEM/node1_cold_idf"
TERM_DIR="$ESP/MedChain_Terminal"
DASH="$ESP/Website/dashboard"

echo "==> Protokol dosyalari (ortak/ -> projeler)"
cp_if() { [[ -d "$2" ]] && cp "ortak/$1" "$2/" && echo "  $1 -> ${2#$ESP/}"; }
cp_if can_protocol.h    "$N1/main"
cp_if can_protocol.h    "$N2/main"
cp_if can_protocol.h    "$N3/main"
cp_if espnow_protocol.h "$N3/main"
cp_if espnow_protocol.h "$N4/main"
cp_if temp_alarm.h      "$N1/main"

[[ "${1:-}" == "--sadece-protokol" ]] && exit 0

echo "==> Kaynak kopyalari (sistem/kopya/)"
snap() {   # $1 kaynak proje, $2 hedef ad
  local src="$1" dst="$SISTEM/kopya/$2"
  [[ -d "$src" ]] || { echo "  (yok) $src"; return; }
  rm -rf "$dst"
  mkdir -p "$dst"
  (cd "$src" && find . -type f \
      ! -path './build/*' ! -path './managed_components/*' ! -path './logs/*' \
      ! -path './node_modules/*' ! -path './dist/*' ! -name 'claude.md' ! -name '*.tsbuildinfo' \
      ! -path '*/__pycache__/*' ! -name 'sdkconfig' ! -name 'sdkconfig.old' \
      ! -name 'dependencies.lock' -print0 | xargs -0 -I{} cp --parents {} "$dst/")
  echo "  ${src#$ESP/} -> kopya/$2"
}
snap "$N2" node2_access_idf
snap "$N3" node3_gateway_idf
snap "$N4" node4_transport_idf
snap "$TERM_DIR" medchain_terminal
snap "$DASH" dashboard
date '+%Y-%m-%d %H:%M' > "$SISTEM/kopya/KOPYA_TARIHI.txt"
echo "Bitti. (Asil calisilan yerler: RFID_MAGNETIC/, Gateway/, TasimaKutusu/, MedChain_Terminal/, Website/)"
