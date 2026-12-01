# MedChain · CAN Bus ve Kablosuz Ağ Tabanlı Soğuk Zincir İzleme Sistemi

Hastane ilaç deposundaki soğuk dolabı, dolabın kapısını ve bölümler arası taşınan ilaç kutusunu izleyen 4 düğümlü ESP32 sistemi: CAN bus (Node 1, Node 2 → Node 3), ESP-NOW (Node 4 → Node 3), Wi-Fi/MQTT (Node 3 → Raspberry Pi → web dashboard).

![Sistem mimarisi](MedChain_Dokumanlar/medchain_docs/sistem_mimarisi.png)

## Branch'ler

| Branch | İçerik |
|---|---|
| **`calisan-sistem`** | Şu an kartlarda kurulu olan 3 düğüm: Node 2 (RFID + CAN), Node 3 (gateway), Node 4 (taşıma kutusu + ESP-NOW), test terminali, dashboard, tüm şartname README'leri ve devre şemaları |
| **`mock-tam-sistem`** | `calisan-sistem` + donanımı henüz olmayan kısımlar: Node 1 firmware'i, Raspberry Pi (Mosquitto, logger, kurulum), PC'de uçtan uca mock test |

## Nereden başlamalı?

1. **Şartname (ne yapılacak):** [`MedChain_Dokumanlar/medchain_docs/README.md`](MedChain_Dokumanlar/medchain_docs/README.md): her düğümün README'si ve devre şeması kendi klasöründe.
2. **Uygulama (ne yapıldı, nasıl derlenir ve test edilir):** [`MedChain_Dokumanlar/sistem/README.md`](MedChain_Dokumanlar/sistem/README.md).

## Klasörler

| Klasör | İçerik |
|---|---|
| `MedChain_Dokumanlar/medchain_docs/` | Şartname README'leri + devre şemaları (PNG/SVG) |
| `MedChain_Dokumanlar/sistem/` | Uygulama dokümanı, ortak protokol dosyaları (`ortak/`), `guncelle.sh`; mock branch'inde ayrıca `node1_cold_idf/`, `raspberry_pi/`, `mock_test/` |
| `RFID_MAGNETIC/node2_access_idf/` | Node 2: erişim kontrol + CAN (ESP-IDF). `node2_access/` önceki Arduino sürümü |
| `Gateway/node3_gateway_idf/` | Node 3: gateway (ESP-IDF) |
| `TasimaKutusu/` | Node 4: taşıma kutusu + ESP-NOW (ESP-IDF) |
| `MedChain_Terminal/` | Pi/dashboard olmadan test için seri port terminali (Python) |
| `Website/dashboard/` | Web dashboard (React + TypeScript + Vite) |

## Hızlı başlangıç

```bash
source ~/.espressif/tools/activate_idf_v6.1.sh            # ESP-IDF v6.1
cd Gateway/node3_gateway_idf      && idf.py -p /dev/ttyUSB0 flash
cd RFID_MAGNETIC/node2_access_idf && idf.py -p /dev/ttyUSB1 flash
cd TasimaKutusu                   && idf.py -p /dev/ttyUSB2 flash
python3 MedChain_Terminal/medchain_terminal.py           # canlı izleme + test listesi
```
