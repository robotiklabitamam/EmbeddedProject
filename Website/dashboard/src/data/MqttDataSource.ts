// İSKELET: topic → parse → store. Bağlantı sonraki aşamada test edilecek.
// Broker yoksa arayüz çökmez; "Bağlantı yok" gösterilir ve 5 s'de bir yeniden denenir.
import type { MqttClient } from 'mqtt';
import { CONFIG } from '../config';
import type { InboundMessage } from '../types';
import { Emitter, type ConnectionState, type DataSource } from './DataSource';
import { parseMessage, subscribeTopics } from './parse';

export class MqttDataSource implements DataSource {
  private msg = new Emitter<InboundMessage>();
  private conn = new Emitter<ConnectionState>();
  private client: MqttClient | null = null;
  private stopped = false;
  private state: ConnectionState = 'connecting';

  onMessage(cb: (m: InboundMessage) => void) { return this.msg.on(cb); }
  onConnection(cb: (s: ConnectionState) => void) {
    const off = this.conn.on(cb);
    cb(this.state);
    return off;
  }

  private setState(s: ConnectionState) {
    if (s === this.state) return;
    this.state = s;
    this.conn.emit(s);
  }

  start() {
    this.stopped = false;
    this.setState('connecting');
    // mqtt.js sadece mqtt modunda yüklensin (mock paketini şişirmesin)
    import('mqtt')
      .then((mod) => {
        if (this.stopped) return;
        const mqtt = (mod as unknown as { default?: typeof mod }).default ?? mod;
        const client = mqtt.connect(CONFIG.MQTT_URL, {
          username: CONFIG.MQTT_USERNAME || undefined,
          password: CONFIG.MQTT_PASSWORD || undefined,
          reconnectPeriod: CONFIG.MQTT_RECONNECT_MS,
          connectTimeout: 4000,
          clean: true,
          clientId: 'medchain-dash-' + Math.random().toString(16).slice(2, 10),
        });
        this.client = client;

        client.on('connect', () => {
          this.setState('connected');
          for (const t of subscribeTopics()) {
            client.subscribe(t.topic, { qos: t.qos }, (err) => {
              if (err) console.warn('[mqtt] abonelik hatası', t.topic, err);
            });
          }
        });
        client.on('reconnect', () => this.setState('connecting'));
        client.on('close', () => { if (!this.stopped) this.setState('disconnected'); });
        client.on('offline', () => this.setState('disconnected'));
        client.on('error', (e) => { console.warn('[mqtt] hata', e?.message ?? e); this.setState('disconnected'); });
        client.on('message', (topic, payload) => {
          const m = parseMessage(topic, payload, Date.now());
          if (m) this.msg.emit(m);
        });
      })
      .catch((e) => {
        console.error('[mqtt] kütüphane yüklenemedi', e);
        this.setState('disconnected');
      });
  }

  stop() {
    this.stopped = true;
    this.client?.end(true);
    this.client = null;
  }
}
