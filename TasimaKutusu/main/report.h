// report.h – EventMsg / TelemetryMsg paketlerini kurar, seq yonetir,
// transport_send() ile disari verir (README bolum 9).
#pragma once
#include "config.h"
#include "transport.h"

// Olay paketini hemen gonderir. transport_send false donerse en fazla
// TX_EVENT_RETRIES kez daha dener.
void reportEvent(uint8_t event, uint8_t active,
                 uint8_t severity = 0, uint8_t saturated = 0,
                 uint16_t peak_mg = 0, uint16_t freefall_ms = 0,
                 uint16_t est_height_mm = 0);

// 1 Hz telemetri paketi (accelMaxMg: son periyottaki en yuksek |a|, mg)
void reportTelemetry(uint16_t accelMaxMg);

// Ortak 16-bit seq sayacindan yeni deger (espnow_tx: kuyrukta bekleyip baglanti
// donunce gonderilen olaylar yeni seq alir, bkz. espnow_tx.cpp)
uint16_t reportNextSeq();
