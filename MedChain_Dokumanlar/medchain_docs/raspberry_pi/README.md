# MedChain · Raspberry Pi: MQTT Broker, Kalıcı Kayıt ve Web Sunucu

Bu README, Raspberry Pi'nin sistemde **nasıl kurulacağını** adım adım anlatır. Pi üç iş yapar:

1. **Mosquitto (MQTT broker):** Node 3'ten gelen mesajları alır, abone olan herkese dağıtır.
2. **Logger:** Tüm mesajları **SQLite** veritabanına **silinemez** şekilde kaydeder (şartname 4.1).
3. **Web sunucu:** Dashboard'u tarayıcıya sunar.

---

## Kısaca

- Node 3, Wi-Fi üzerinden Pi'deki **Mosquitto**'ya (port **1883**) JSON mesajlar gönderir.
- Tarayıcıdaki dashboard aynı Mosquitto'ya **WebSocket** ile (port **9001**) bağlanıp canlı veriyi alır.
- **Logger** servisi `medchain/#` topic'lerinin hepsine abone olur, her mesajı SQLite'a yazar. Veritabanında güncelleme ve silme **tetikleyicilerle engellenir**.
- Dashboard'un derlenmiş dosyaları Pi'de **nginx** ile port **8080**'den sunulur.
- Sistem **internetsiz** çalışır. Pi bir router'a Ethernet ile bağlanır ya da kendisi Wi-Fi erişim noktası (hotspot) olur.

**Kim okumalı:** Pi'yi kuracak kişi ve Node 3'ün MQTT ayarlarını yapacak kişi.

> **Bağlantı değerleri henüz kesin değil.** Aşağıdaki IP, SSID ve şifreler **STUB**'tır. Kesinleşince bu README'deki "Ayar tablosu" ile Node 3'ün `config.h`'ı ve dashboard'un `config.ts`'i birlikte güncellenir.

---

## 1. Ayar tablosu (tek yerden)

| Ayar | Değer (STUB) | Nerede kullanılıyor |
|---|---|---|
| Wi-Fi SSID | `MedChain-AP` | AP / router, Node 3 `config.h` |
| Wi-Fi şifresi | `medchain1234` | AP / router, Node 3 `config.h` |
| Wi-Fi kanalı | **6 (sabit)** | AP / router, Node 3 ve Node 4 `ESPNOW_CHANNEL` |
| Pi IP adresi | `192.168.1.50` (router modu) · `10.42.0.1` (hotspot modu) | Node 3 `MQTT_HOST`, dashboard `MQTT_URL` |
| MQTT portu | `1883` | Node 3 |
| MQTT WebSocket portu | `9001` | Dashboard |
| Web portu | `8080` | Tarayıcı |
| Hostname | `medchain-pi` | SSH: `ssh pi@medchain-pi.local` |

---

## 2. Hangi Pi, hangi ağ düzeni?

| Pi modeli | Dahili Wi-Fi | Önerilen ağ düzeni |
|---|---|---|
| Pi 3B / 3B+ / 4 / 5 | ✅ | **B: Pi hotspot** (router gerekmez) veya A |
| Pi 1 Model B / Pi 2 | ❌ | **A: Router + Ethernet** (veya USB Wi-Fi adaptörü) |

### Düzen A: Router + Ethernet
```
Node 3 ── Wi-Fi ──► Router (SSID MedChain-AP, kanal 6) ◄── Ethernet ── Raspberry Pi (192.168.1.50)
Laptop ── Wi-Fi ──►
```
- Router'ın yönetim panelinde: SSID, şifre, **2.4 GHz kanal = 6 (Auto değil)**.
- Pi'ye sabit IP: router panelinden **DHCP rezervasyonu** (Pi'nin MAC'ine 192.168.1.50) en kolay yol.
- Router'ın internete bağlı olması gerekmez.

### Düzen B: Pi hotspot (Pi 3/4/5)
```
Node 3 ── Wi-Fi ──► Raspberry Pi (hotspot, 10.42.0.1, kanal 6)
Laptop ── Wi-Fi ──►
```
- Router yok, en az parça. Sunumda "harici hiçbir altyapıya bağımlı değiliz" denebilir.
- Dezavantaj: Pi'nin Wi-Fi'si hem AP hem iletişim. Birkaç cihaz için yeterli.

---

## 3. İşletim sistemi

1. **Raspberry Pi Imager** ile **Raspberry Pi OS Lite (64-bit, Bookworm)** yazın. Pi 1/2 için 32-bit.
2. Imager'ın ayarlar ekranında: hostname `medchain-pi`, kullanıcı `pi` + şifre, **SSH açık**, (Düzen A ise) Wi-Fi ayarı **boş**.
3. Pi'yi açın, SSH ile bağlanın:
   ```bash
   ssh pi@medchain-pi.local
   sudo apt update && sudo apt full-upgrade -y
   ```
   Kurulum sırasında bir kez internet gerekir (paket indirmek için). Sonra internetsiz çalışır.

---

## 4. Ağ ayarı

### Düzen A: sabit IP (router'da DHCP rezervasyonu yapılamıyorsa)
```bash
sudo nmcli con mod "Wired connection 1" ipv4.method manual \
  ipv4.addresses 192.168.1.50/24 ipv4.gateway 192.168.1.1 ipv4.dns 192.168.1.1
sudo nmcli con up "Wired connection 1"
```

### Düzen B: Pi hotspot, kanal 6
```bash
sudo nmcli con add type wifi ifname wlan0 con-name medchain-ap autoconnect yes ssid MedChain-AP \
  802-11-wireless.mode ap 802-11-wireless.band bg 802-11-wireless.channel 6 \
  ipv4.method shared ipv4.addresses 10.42.0.1/24 \
  wifi-sec.key-mgmt wpa-psk wifi-sec.psk "medchain1234"
sudo nmcli con up medchain-ap
```
- Pi açılınca hotspot otomatik başlar. Node 3 ve laptop `MedChain-AP`'ye bağlanır, IP'leri DHCP ile `10.42.0.x` olur.
- Bu düzende Node 3 `MQTT_HOST = "10.42.0.1"`, dashboard `MQTT_URL = "ws://10.42.0.1:9001"`.
- Kontrol: `nmcli dev wifi` ve `iw dev wlan0 info` → `channel 6`.

---

## 5. Mosquitto (MQTT broker)

```bash
sudo apt install -y mosquitto mosquitto-clients
sudo nano /etc/mosquitto/conf.d/medchain.conf
```

```conf
# /etc/mosquitto/conf.d/medchain.conf
# ESP32 (Node 3) için
listener 1883
protocol mqtt

# Tarayıcı (dashboard) için
listener 9001
protocol websockets

# Laboratuvar ortamı: şifresiz. Sunumdan sonra kapatılacaksa bölüm 10'a bakın.
allow_anonymous true

# Retained mesajlar (düğüm durumları) Pi yeniden başlasa da kalsın
persistence true
persistence_location /var/lib/mosquitto/
```

```bash
sudo systemctl restart mosquitto
sudo systemctl enable mosquitto
sudo systemctl status mosquitto      # active (running) görünmeli
```

### Test
İki ayrı SSH penceresinde:
```bash
# 1. pencere: her şeyi dinle
mosquitto_sub -h localhost -t 'medchain/#' -v

# 2. pencere: sahte alarm gönder
mosquitto_pub -h localhost -t medchain/alarm -q 1 \
  -m '{"node":2,"code":"FORCED_OPEN","active":true,"uid":null,"value":null,"seq":1,"ts":null}'
```
1. pencerede mesaj görünüyorsa broker çalışıyor. Node 3 bağlandığında gerçek mesajlar da burada akar.

Laptoptan test (Mosquitto istemcisi kuruluysa): `mosquitto_sub -h 192.168.1.50 -t 'medchain/#' -v`

---

## 6. Saat (opsiyonel ama önerilir)

Pi'de pil destekli saat (RTC) yok. İnternet de olmadığı için açıldığında saati **yanlış** olabilir. Kayıtların sıralaması doğru olsun diye:

1. Sunum öncesi saati elle ayarlayın: `sudo date -s "2026-12-15 14:00:00"`
2. Pi'yi düğümler için **zaman sunucusu** yapın:
   ```bash
   sudo apt install -y chrony
   sudo nano /etc/chrony/conf.d/medchain.conf
   ```
   ```conf
   allow 192.168.1.0/24
   allow 10.42.0.0/24
   local stratum 10
   ```
   ```bash
   sudo systemctl restart chrony
   ```
3. Node 3 `SNTP_SERVER`'ı Pi'nin IP'sine ayarlıysa saatini buradan alır ve mesajlara `ts` koyar. Böylece Node 3 → dashboard gecikmesi ölçülebilir.

---

## 7. Logger: kalıcı ve silinemez kayıt

Şartname, kayıtların **zaman damgalı** tutulmasını ve **değiştirilememesini** istiyor. Bunu küçük bir Python servisi yapar.

### 7.1 Ne yapar?
- `medchain/#` topic'lerine abone olur.
- Her mesajı, **Pi'ye ulaştığı an** zaman damgasıyla SQLite'a ekler.
- Veritabanında `UPDATE` ve `DELETE` **tetikleyicilerle engellenir**. Kayıt sadece eklenebilir (append-only).
- İstenen tabloyu CSV olarak dışa aktaran bir komut sunar.

### 7.2 Veritabanı şeması

```sql
-- /var/lib/medchain/medchain.db
CREATE TABLE IF NOT EXISTS messages (
  id          INTEGER PRIMARY KEY AUTOINCREMENT,
  received_at TEXT    NOT NULL,          -- Pi saati, ISO 8601 (YYYY-MM-DDTHH:MM:SS.mmm)
  topic       TEXT    NOT NULL,
  payload     TEXT    NOT NULL,          -- ham JSON
  node        INTEGER,                   -- payload'dan, yoksa NULL
  kind        TEXT                       -- 'telemetry','access','event','alarm','status','stats','gateway'
);
CREATE INDEX IF NOT EXISTS idx_kind_time ON messages(kind, received_at);

-- Kayıtlar değiştirilemez ve silinemez
CREATE TRIGGER IF NOT EXISTS no_update BEFORE UPDATE ON messages
BEGIN SELECT RAISE(ABORT, 'Kayitlar degistirilemez'); END;
CREATE TRIGGER IF NOT EXISTS no_delete BEFORE DELETE ON messages
BEGIN SELECT RAISE(ABORT, 'Kayitlar silinemez'); END;
```

### 7.3 Gereksinimler (Claude Code için)
- **Dil:** Python 3.11+, kütüphane `paho-mqtt` 2.x (`sudo apt install python3-paho-mqtt`), veritabanı için standart `sqlite3`.
- **Dosyalar:**
  ```
  /opt/medchain/logger/
  ├── logger.py          # MQTT → SQLite
  ├── export_csv.py      # CSV dışa aktarma
  ├── config.py          # broker adresi, db yolu, kayıt politikası
  └── medchain-logger.service
  ```
- **Kayıt politikası:** `stats` mesajları her 5 s'de geldiği için sadece **dakikada bir** kaydedilir. `telemetry` her saniye kaydedilir (günde ~170.000 satır, SQLite için sorun değil). Diğer her şey (alarm, access, event, status, gateway) **her zaman** kaydedilir.
- **Dayanıklılık:** Broker bağlantısı koparsa 5 s'de bir yeniden bağlanır. SQLite `WAL` modunda açılır, her 50 kayıtta veya 2 s'de bir `commit`.
- **Log:** `journalctl`'a, her dakika bir özet satırı (`alındı=…, yazıldı=…`).
- **`export_csv.py`:** `python3 export_csv.py --kind alarm --from 2026-12-15 --to 2026-12-16 > alarmlar.csv`. Ayırıcı `;`, UTF-8 BOM (Excel'de Türkçe karakterler düzgün açılsın), sütunlar: `received_at;topic;node;` + payload'daki alanlar (JSON açılarak).

### 7.4 Servis
```ini
# /etc/systemd/system/medchain-logger.service
[Unit]
Description=MedChain MQTT logger
After=network-online.target mosquitto.service
Wants=network-online.target

[Service]
ExecStart=/usr/bin/python3 /opt/medchain/logger/logger.py
Restart=always
User=pi

[Install]
WantedBy=multi-user.target
```
```bash
sudo mkdir -p /var/lib/medchain && sudo chown pi /var/lib/medchain
sudo systemctl daemon-reload
sudo systemctl enable --now medchain-logger
journalctl -u medchain-logger -f
```

### 7.5 Silinemezliği göstermek (sunum için)
```bash
sqlite3 /var/lib/medchain/medchain.db "DELETE FROM messages WHERE id=1;"
# Error: Kayitlar silinemez
```

### 7.6 (Faz 2) Geçmiş verisi API'si
Dashboard şu an sadece canlı veriyi gösterir, sayfa yenilenince geçmiş kaybolur. İleride logger'a küçük bir HTTP API eklenebilir (`GET /api/history?kind=alarm&limit=500`) ve dashboard açılışta geçmişi buradan çeker. Bu aşamada kapsam dışı.

---

## 8. Dashboard'u yayınlamak

Dashboard laptopta derlenir, çıktısı (`dist/`) Pi'ye kopyalanır.

```bash
# laptopta, dashboard klasöründe — önce config.ts'te:
#   DATA_SOURCE: 'mqtt', MQTT_URL: 'ws://192.168.1.50:9001'
npm run build
scp -r dist/* pi@medchain-pi.local:/tmp/medchain-dist/
```

```bash
# Pi'de
sudo apt install -y nginx
sudo mkdir -p /var/www/medchain
sudo cp -r /tmp/medchain-dist/* /var/www/medchain/
sudo nano /etc/nginx/sites-available/medchain
```
```nginx
server {
    listen 8080;
    root /var/www/medchain;
    index index.html;
    location / { try_files $uri /index.html; }
}
```
```bash
sudo ln -s /etc/nginx/sites-available/medchain /etc/nginx/sites-enabled/
sudo nginx -t && sudo systemctl restart nginx
```
Tarayıcıdan: **`http://192.168.1.50:8080`** (hotspot düzeninde `http://10.42.0.1:8080`).

**nginx kurmak istemezseniz:** `cd /var/www/medchain && python3 -m http.server 8080` (test için yeterli, kalıcı değil).

---

## 9. Açılış sırası ve kontrol listesi

Pi açılınca servisler kendiliğinden başlar: Mosquitto → logger → nginx (ve hotspot düzeninde AP).

**Sunum öncesi kontrol:**
1. [ ] `systemctl status mosquitto medchain-logger nginx` → hepsi `active (running)`.
2. [ ] `date` doğru (değilse bölüm 6).
3. [ ] `mosquitto_sub -h localhost -t 'medchain/#' -v` → Node 3 mesajları akıyor.
4. [ ] `iw dev wlan0 info` (hotspot) veya router paneli → **kanal 6**.
5. [ ] Laptop tarayıcısında dashboard açık, header'da **Bağlı**.
6. [ ] `sqlite3 /var/lib/medchain/medchain.db "SELECT COUNT(*) FROM messages;"` sayısı artıyor.

---

## 10. Güvenlik (opsiyonel, sunumdan sonra)

Laboratuvarda `allow_anonymous true` kabul edilebilir. Kapatmak isterseniz:
```bash
sudo mosquitto_passwd -c /etc/mosquitto/passwd medchain
```
`medchain.conf`'a `allow_anonymous false` ve `password_file /etc/mosquitto/passwd` ekleyin. Node 3'ün `MQTT_USER` / `MQTT_PASS` ve dashboard'un kullanıcı/şifre alanları da güncellenir.

---

## 11. Sorun giderme

| Belirti | Olası sebep / çözüm |
|---|---|
| Node 3 MQTT'ye bağlanamıyor | IP yanlış (`hostname -I` ile kontrol), Mosquitto çalışmıyor, `listener 1883` satırı yok |
| Dashboard "Bağlantı yok" diyor | `listener 9001` + `protocol websockets` yok, `MQTT_URL` yanlış, laptop farklı ağda |
| `mosquitto_sub` boş | Node 3 farklı topic kökü kullanıyor (`medchain/…` olmalı) |
| Logger yazmıyor | `journalctl -u medchain-logger` hatasına bakın, `/var/lib/medchain` izni |
| Kayıtların saati saçma | Pi saati yanlış (bölüm 6) |
| Node 4 Pi'nin hotspot'u açılınca kayboldu | Hotspot kanalı 6 değil (`iw dev wlan0 info`) |
| Pi 1/2 çok yavaş | Dashboard Pi'de **derlenmez**, sadece sunulur. Tarayıcı laptopta çalışır, Pi'ye yük binmez |
