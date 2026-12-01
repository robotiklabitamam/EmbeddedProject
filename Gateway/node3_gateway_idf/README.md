# MedChain · Node 3 – Gateway (ESP-IDF v6.1)

Şartname: [`MedChain_Dokumanlar/medchain_docs/node3_gateway/README.md`](../../MedChain_Dokumanlar/medchain_docs/node3_gateway/README.md) · Uygulama özeti ve test: [`MedChain_Dokumanlar/sistem/README.md`](../../MedChain_Dokumanlar/sistem/README.md) §3.3, §5.

```bash
source ~/.espressif/tools/activate_idf_v6.1.sh
idf.py build
idf.py -p /dev/ttyUSB0 flash monitor
```

| Bayrak (`main/config.h`) | Varsayılan | Anlamı |
|---|---|---|
| `MQTT_ENABLED` | **0** | 0: Wi-Fi'ye bağlanmaz, kanal 6 sabit, JSON sadece seri porta. 1: AP + Mosquitto |
| `CAN_SNIFFER` | 0 | Her CAN çerçevesi ham |
| `PING_ENABLED` | 1 | PING/PONG gecikme ölçümü (N1 → N2 → N4 sırayla, 1 s) |
| `LATENCY_LOG` | 0 | Her RTT: `node;link;rtt_us;one_way_us` |
| `ESPNOW_TEST_LOG` | 0 | Her ESP-NOW paketi: `seq;rssi;len` |
| `OLED_ENABLED` | 1 | SSD1306 0x3C (yoksa kendiliğinden kapanır) |

**Seri port:** `[ms] [MODUL] mesaj` log satırları + her yayın için `@MQ <topic> <json>` (test terminali bunları okur).

**Dosyalar:** `gw_core.*` donanımdan bağımsız çekirdek (PC mock testinde de derlenir) · `can_bus.*` TWAI · `espnow_rx.*` ESP-NOW · `mqtt_bridge.*` Wi-Fi/MQTT/SNTP · `oled.*` ekran · `can_protocol.h`, `espnow_protocol.h` ortak dosyalar (**burada değiştirmeyin**, `MedChain_Dokumanlar/sistem/ortak/` + `guncelle.sh`).
