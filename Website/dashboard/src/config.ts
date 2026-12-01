export const CONFIG = {
  DATA_SOURCE: 'mock' as 'mock' | 'mqtt',       // ŞİMDİLİK 'mock'
  MQTT_URL: 'ws://192.168.1.50:9001',           // STUB: Raspberry Pi IP'si sonra girilecek
  MQTT_TOPIC_ROOT: 'medchain',
  MQTT_USERNAME: '',                            // STUB
  MQTT_PASSWORD: '',                            // STUB
  MQTT_RECONNECT_MS: 5000,

  TEMP_MIN_C: 2.0,
  TEMP_MAX_C: 8.0,
  CHART_WINDOW_MIN: 10,                         // grafikte gösterilen son süre
  CHART_MAX_POINTS: 600,
  NODE_TIMEOUT_MS: { 1: 2000, 2: 2000, 3: 3000, 4: 3000 } as Record<1 | 2 | 3 | 4, number>,  // bölüm 7.3
  // Gateway'in status yayın aralığı. Node 2'nin periyodik telemetrisi olmadığından
  // dashboard tarafı zaman aşımı için max(NODE_TIMEOUT_MS, 2 × STATUS_INTERVAL_MS) kullanılır.
  STATUS_INTERVAL_MS: 5000,
  MAX_LOG_ROWS: 500,                            // tablo başına bellekte tutulan kayıt

  // Node 2 config.h'taki AUTHORIZED_CARDS sırasıyla AYNI olmalı (user_idx → isim)
  USERS: ['Fatih', 'Hemşire Ayşe', 'Dr. Mehmet'],   // STUB
} as const;
