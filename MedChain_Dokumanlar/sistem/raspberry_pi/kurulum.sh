#!/usr/bin/env bash
# =====================================================================
#  MedChain · Raspberry Pi kurulum betigi (raspberry_pi/README.md 5–8)
#  Pi'de, bu klasorun icinden calistirin:
#      cd raspberry_pi && sudo ./kurulum.sh            # Mosquitto + logger + nginx
#      sudo ./kurulum.sh --chrony                      # + zaman sunucusu (bolum 6)
#  Ag ayari (router / hotspot) bu betikte YOK: README bolum 4'e gore elle yapin.
#  Bir kez internet gerekir (apt). Tekrar calistirmak zararsizdir.
# =====================================================================
set -euo pipefail

if [[ $EUID -ne 0 ]]; then
  echo "sudo ile calistirin: sudo ./kurulum.sh" >&2
  exit 1
fi
HERE="$(cd "$(dirname "$0")" && pwd)"
PI_USER="${SUDO_USER:-pi}"
WITH_CHRONY=0
[[ "${1:-}" == "--chrony" ]] && WITH_CHRONY=1

echo "==> Paketler"
apt-get update
apt-get install -y mosquitto mosquitto-clients python3-paho-mqtt sqlite3 nginx
[[ $WITH_CHRONY == 1 ]] && apt-get install -y chrony

echo "==> Mosquitto (1883 + websocket 9001)"
install -m 644 "$HERE/conf/medchain.conf" /etc/mosquitto/conf.d/medchain.conf
systemctl enable mosquitto
systemctl restart mosquitto

echo "==> Logger (/opt/medchain/logger, veritabani /var/lib/medchain)"
mkdir -p /opt/medchain/logger /var/lib/medchain
install -m 644 "$HERE/logger/config.py" "$HERE/logger/logger.py" "$HERE/logger/export_csv.py" /opt/medchain/logger/
chown -R "$PI_USER" /var/lib/medchain
sed "s/^User=pi$/User=$PI_USER/" "$HERE/logger/medchain-logger.service" > /etc/systemd/system/medchain-logger.service
systemctl daemon-reload
systemctl enable --now medchain-logger
systemctl restart medchain-logger

echo "==> nginx (dashboard, port 8080)"
mkdir -p /var/www/medchain
install -m 644 "$HERE/conf/nginx_medchain" /etc/nginx/sites-available/medchain
ln -sf /etc/nginx/sites-available/medchain /etc/nginx/sites-enabled/medchain
if [[ ! -f /var/www/medchain/index.html ]]; then
  echo "<h1>MedChain: dashboard henuz kopyalanmadi (README bolum 8)</h1>" > /var/www/medchain/index.html
fi
nginx -t && systemctl restart nginx

if [[ $WITH_CHRONY == 1 ]]; then
  echo "==> chrony (yerel zaman sunucusu)"
  mkdir -p /etc/chrony/conf.d
  install -m 644 "$HERE/conf/chrony_medchain.conf" /etc/chrony/conf.d/medchain.conf
  systemctl restart chrony
fi

echo
echo "Bitti. Kontrol:"
echo "  systemctl status mosquitto medchain-logger nginx"
echo "  mosquitto_sub -h localhost -t 'medchain/#' -v"
echo "  sqlite3 /var/lib/medchain/medchain.db 'SELECT COUNT(*) FROM messages;'"
echo "  Dashboard: http://$(hostname -I | awk '{print $1}'):8080"
