# MedChain Test Terminali

Node 3'ün (gateway) seri portundaki `@MQ <topic> <json>` satırlarını çözüp sistemi **Raspberry Pi ve dashboard olmadan** canlı gösterir. Node 2 ve Node 4 de USB'ye bağlıysa onların ham çıktısını da gösterir.

```bash
python3 medchain_terminal.py                     # /dev/ttyUSB*, ttyACM* otomatik bulunur ve etiketlenir
python3 medchain_terminal.py --gw /dev/ttyUSB0 --n2 /dev/ttyUSB1 --n4 /dev/ttyUSB2
python3 medchain_terminal.py --replay ../MedChain_Dokumanlar/sistem/mock_test/mock_out/gateway_serial.log
python3 medchain_terminal.py --plain             # curses'siz, olaylar satır satır
```

| Tuş | İş |
|---|---|
| `q` | Çık (rapor kaydedilir ve ekrana yazılır) |
| `1` `2` `3` `4` | Ham log paneli: GW / Node 2 / Node 4 / hepsi |
| `p` | Ham log panelini dondur |
| `R` | Seçili paneldeki kartı resetle (açılış satırları, MAC) |
| `c` | Son olaylar listesini temizle |
| `s` | Test raporunu şimdi kaydet |

**Ekran:** düğüm durumları (ONLINE/OFFLINE, sıcaklık, kapı, RSSI, gateway MAC) · ağ istatistiği (alınan, kayıp, kayıp %, gecikme ort/maks, PING kaybı, CAN hata durumu) · **test listesi** (olaylar görüldükçe kendiliğinden işaretlenir) · aktif alarmlar · son olaylar · ham çıktı.

**Kayıt:** her çalıştırmada `logs/<tarih_saat>/` altına her portun ham çıktısı (`ttyUSB0.log` …) ve `rapor_*.md` (test listesi + ölçüm tablosu) yazılır. `--nolog` ile kapatılır.

- Gereksinim: Python 3.8+, `pyserial` (`sudo apt install python3-serial`). Pencere en az 100×28.
- Portu açarken kartlar **resetlenmez** (DTR/RTS düşük tutulur).
- Kullanıcı adları Node 2'nin `config.h`'ındaki `AUTHORIZED_CARDS` listesinden okunur (`user_idx` → isim).
- Test adımları: [`MedChain_Dokumanlar/sistem/README.md` §5](../MedChain_Dokumanlar/sistem/README.md).
