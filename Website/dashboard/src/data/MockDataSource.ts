// Sahte veri üretici + demo senaryoları (bölüm 10).
// Gerçek sistemin ürettiği bölüm 6 JSON'unun AYNISINI üretir, JSON.stringify → parse.ts yolundan geçirir.
import { CONFIG } from '../config';
import type { InboundMessage } from '../types';
import { Emitter, type ConnectionState, type DataSource } from './DataSource';
import { parseMessage } from './parse';

export type ScenarioId =
  | 'auth' | 'denied' | 'forced' | 'leftOpen' | 'coldChain' | 'drop' | 'flip'
  | 'node2Cable' | 'node4Range' | 'gateway' | 'full';

export const SCENARIOS: { id: ScenarioId; label: string; test: string }[] = [
  { id: 'auth', label: 'Yetkili erişim', test: 'T3' },
  { id: 'denied', label: 'Yetkisiz kart', test: 'T4' },
  { id: 'forced', label: 'Kapı zorla açıldı', test: 'T4' },
  { id: 'leftOpen', label: 'Kapı açık unutuldu', test: '–' },
  { id: 'coldChain', label: 'Soğuk zincir ihlali', test: 'T5' },
  { id: 'drop', label: 'Kutu düşürüldü', test: 'T6' },
  { id: 'flip', label: 'Kutu ters döndü', test: '–' },
  { id: 'node2Cable', label: 'Node 2 kablo çekildi', test: 'T7' },
  { id: 'node4Range', label: 'Node 4 menzil dışı', test: 'T8' },
  { id: 'gateway', label: 'Gateway koptu', test: '–' },
  { id: 'full', label: 'Tam demo', test: 'T1–T8' },
];

/** Node 2 AUTHORIZED_CARDS ile aynı sırada (CONFIG.USERS) */
const AUTH_UIDS = ['7A3F91C2', 'B14C0D9E', '5E6F2A8B'];
const UNKNOWN_UID = '04A15B22';

/** Seed'li RNG (mulberry32) */
function mulberry32(seed: number) {
  let a = seed >>> 0;
  return () => {
    a = (a + 0x6d2b79f5) >>> 0;
    let t = a;
    t = Math.imul(t ^ (t >>> 15), t | 1);
    t ^= t + Math.imul(t ^ (t >>> 7), t | 61);
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
  };
}

class Cancelled extends Error {}

interface Ramp { from: number; to: number; start: number; dur: number }

export class MockDataSource implements DataSource {
  private msg = new Emitter<InboundMessage>();
  private conn = new Emitter<ConnectionState>();
  private runningEm = new Emitter<ScenarioId[]>();
  private timers: ReturnType<typeof setInterval>[] = [];
  private rand: () => number;
  readonly seed: number;

  speed: 1 | 5 = 1;
  private gen = 0;
  private running = new Set<ScenarioId>();

  // ---- simülasyon durumu ----
  private bootAt = Date.now();
  private n1 = { temp: 4.5, rh: 50, seq: 0, ramp: null as Ramp | null, high: false, low: false };
  private n4 = { temp: 5.5, rh: 48, seq: 0, flipped: false, spike: 0, high: false, low: false };
  private n2 = { seq: 0, door: 'CLOSED' as 'OPEN' | 'CLOSED', granted: false, alarm: false };
  private ev4Seq = 0;
  private alarmSeq: Record<number, number> = { 1: 0, 2: 0, 4: 0 };
  private cut = { n2: false, n4: false, gw: false };            // mesajlar kesik mi
  private reported = { 2: 'ONLINE', 4: 'ONLINE' } as Record<2 | 4, 'ONLINE' | 'OFFLINE'>;
  private stats = { n1rx: 0, n2rx: 0, n4rx: 0, n4lost: 0 };

  constructor(seed?: number) {
    const urlSeed = Number(new URLSearchParams(window.location.search).get('seed'));
    this.seed = seed ?? (Number.isFinite(urlSeed) && urlSeed !== 0 ? urlSeed : 42);
    this.rand = mulberry32(this.seed);
  }

  // ---- DataSource arayüzü ----
  onMessage(cb: (m: InboundMessage) => void) { return this.msg.on(cb); }
  onConnection(cb: (s: ConnectionState) => void) {
    const off = this.conn.on(cb);
    cb('mock');
    return off;
  }

  start() {
    this.stop();
    this.conn.emit('mock');
    this.periodic();
    this.telemetry();
    this.timers.push(setInterval(() => this.telemetry(), 1000));
    this.timers.push(setInterval(() => this.periodic(), CONFIG.STATUS_INTERVAL_MS));
  }

  stop() {
    this.timers.forEach(clearInterval);
    this.timers = [];
  }

  // ---- demo paneli API'si ----
  onRunning(cb: (ids: ScenarioId[]) => void) {
    const off = this.runningEm.on(cb);
    cb([...this.running]);
    return off;
  }

  setSpeed(s: 1 | 5) { this.speed = s; }

  run(id: ScenarioId) {
    if (this.running.has(id)) return;
    this.running.add(id);
    this.runningEm.emit([...this.running]);
    const g = this.gen;
    this.scenario(id, g)
      .catch((e) => { if (!(e instanceof Cancelled)) console.error('[mock] senaryo hatası', e); })
      .finally(() => {
        if (g !== this.gen) return;
        this.running.delete(id);
        this.runningEm.emit([...this.running]);
      });
  }

  /** Tüm senaryoları iptal eder, simülasyonu başlangıç durumuna alır ve durumları yeniden yayınlar. */
  reset() {
    this.gen++;
    this.running.clear();
    this.runningEm.emit([]);
    this.n1.ramp = null; this.n1.temp = 4.5; this.n1.high = this.n1.low = false;
    this.n4.flipped = false; this.n4.spike = 0; this.n4.temp = 5.5; this.n4.high = this.n4.low = false;
    this.n2.door = 'CLOSED'; this.n2.granted = false; this.n2.alarm = false;
    this.cut = { n2: false, n4: false, gw: false };
    this.reported = { 2: 'ONLINE', 4: 'ONLINE' };
    this.periodic();
    this.telemetry();
  }

  // ---- yardımcılar ----
  private r(min: number, max: number) { return min + this.rand() * (max - min); }
  private round(v: number, d = 2) { const k = 10 ** d; return Math.round(v * k) / k; }
  /** Gateway'den çıkış zamanı: alıcıda gerçekçi gecikme görünsün diye birkaç ms geride */
  private ts() { return Date.now() - Math.round(this.r(4, 25)); }

  private emit(rel: string, obj: object, force = false) {
    if (this.cut.gw && !force) return;   // gateway kopukken hiçbir şey gelmez
    const m = parseMessage(`${CONFIG.MQTT_TOPIC_ROOT}/${rel}`, JSON.stringify(obj), Date.now());
    if (m) this.msg.emit(m);
  }

  private wait(ms: number, g: number) {
    return new Promise<void>((res, rej) => {
      setTimeout(() => (g === this.gen ? res() : rej(new Cancelled())), ms / this.speed);
    });
  }

  private alarm(node: 1 | 2 | 4, code: string, active: boolean, extra: { uid?: string | null; value?: number | null } = {}) {
    this.alarmSeq[node]++;
    this.emit('alarm', {
      node, code, active, uid: extra.uid ?? null, value: extra.value ?? null,
      seq: this.alarmSeq[node], ts: this.ts(),
    });
  }

  private n2Status() {
    if (this.cut.n2 && this.reported[2] === 'ONLINE') return;  // kablo çekik, gateway henüz fark etmedi
    this.emit('node/2/status', {
      node: 2, state: this.reported[2], last_seen: this.ts(),
      flags: { door_open: this.n2.door === 'OPEN', alarm: this.n2.alarm, granted: this.n2.granted, rfid_fault: false },
    });
  }

  private access(event: string, opts: { user?: number | null; door?: 'OPEN' | 'CLOSED'; uid?: string | null } = {}) {
    if (this.cut.n2) return;
    const prevDoor = this.n2.door;
    if (opts.door) this.n2.door = opts.door;
    const user = opts.user ?? null;
    const uid = opts.uid !== undefined ? opts.uid : user !== null ? AUTH_UIDS[user] ?? null : null;
    this.n2.seq++;
    this.emit('node/2/access', {
      node: 2, event, uid, user_idx: user, door: this.n2.door, seq: this.n2.seq, ts: this.ts(),
    });
    if (prevDoor !== this.n2.door || event === 'CARD_OK') this.n2Status();   // durum değişince status
  }

  private pickUser() { return Math.floor(this.rand() * CONFIG.USERS.length); }

  // ---- sürekli veri ----
  private telemetry() {
    const now = Date.now();

    // Node 1: 4.5 °C civarı rastgele yürüyüş (±0.05, 3.5–5.5) veya senaryo rampası
    const ramp = this.n1.ramp;
    if (ramp) {
      const k = Math.min(1, Math.max(0, (now - ramp.start) / ramp.dur));
      this.n1.temp = ramp.from + (ramp.to - ramp.from) * k + this.r(-0.04, 0.04);
    } else {
      this.n1.temp += this.r(-0.05, 0.05);
      if (this.n1.temp > 5.5) this.n1.temp = Math.max(5.5, this.n1.temp - 0.3);
      if (this.n1.temp < 3.5) this.n1.temp = Math.min(3.5, this.n1.temp + 0.3);
    }
    this.n1.rh = Math.min(53, Math.max(47, this.n1.rh + this.r(-0.4, 0.4)));
    this.n1.seq++;
    this.emit('node/1/telemetry', { node: 1, temp_c: this.round(this.n1.temp), rh: this.round(this.n1.rh, 1), seq: this.n1.seq, ts: this.ts() });
    if (!this.cut.gw) this.stats.n1rx++;
    this.n1Alarms();

    // Node 4: 5.5 °C civarı, accel 0.98–1.05, ara sıra seq atlar (kayıp simülasyonu)
    this.n4.temp = Math.min(6.2, Math.max(4.8, this.n4.temp + this.r(-0.05, 0.05)));
    this.n4.rh = Math.min(52, Math.max(44, this.n4.rh + this.r(-0.3, 0.3)));
    this.n4.seq++;
    let lostNow = false;
    if (this.rand() < 0.003) { this.n4.seq++; lostNow = true; }
    const accel = this.n4.spike > 0 ? this.n4.spike : this.r(0.98, 1.05);
    this.n4.spike = 0;
    if (!this.cut.n4 && !this.cut.gw) {
      this.emit('node/4/telemetry', {
        node: 4, temp_c: this.round(this.n4.temp), rh: this.round(this.n4.rh, 1), accel_peak_g: this.round(accel),
        flags: { temp_alarm: this.n4.high || this.n4.low, flipped: this.n4.flipped, imu_fault: false, env_fault: false },
        seq: this.n4.seq, ts: this.ts(),
      });
      this.stats.n4rx++;
      if (lostNow) this.stats.n4lost++;
    } else {
      this.stats.n4lost++;
    }
    this.n4Alarms();

    // Node 2 heartbeat'leri (CAN) gateway sayacına
    if (!this.cut.n2 && !this.cut.gw) this.stats.n2rx += 10;
  }

  private n1Alarms() {
    const t = this.n1.temp;
    if (!this.n1.high && t > CONFIG.TEMP_MAX_C) { this.n1.high = true; this.alarm(1, 'TEMP_HIGH', true, { value: this.round(t) }); }
    else if (this.n1.high && t < CONFIG.TEMP_MAX_C - 0.5) { this.n1.high = false; this.alarm(1, 'TEMP_HIGH', false, { value: this.round(t) }); }
    if (!this.n1.low && t < CONFIG.TEMP_MIN_C) { this.n1.low = true; this.alarm(1, 'TEMP_LOW', true, { value: this.round(t) }); }
    else if (this.n1.low && t > CONFIG.TEMP_MIN_C + 0.5) { this.n1.low = false; this.alarm(1, 'TEMP_LOW', false, { value: this.round(t) }); }
  }

  private n4Alarms() {
    const t = this.n4.temp;
    if (!this.n4.high && t > CONFIG.TEMP_MAX_C) { this.n4.high = true; this.alarm(4, 'TRANSPORT_TEMP_HIGH', true, { value: this.round(t) }); }
    else if (this.n4.high && t < CONFIG.TEMP_MAX_C - 0.5) { this.n4.high = false; this.alarm(4, 'TRANSPORT_TEMP_HIGH', false, { value: this.round(t) }); }
    if (!this.n4.low && t < CONFIG.TEMP_MIN_C) { this.n4.low = true; this.alarm(4, 'TRANSPORT_TEMP_LOW', true, { value: this.round(t) }); }
    else if (this.n4.low && t > CONFIG.TEMP_MIN_C + 0.5) { this.n4.low = false; this.alarm(4, 'TRANSPORT_TEMP_LOW', false, { value: this.round(t) }); }
  }

  /** 5 s'de bir: gateway status, düğüm durumları, istatistik */
  private periodic() {
    const ts = this.ts();
    this.emit('gateway/status', {
      online: true, uptime_s: Math.floor((Date.now() - this.bootAt) / 1000) + 3600,
      wifi_rssi: Math.round(this.r(-58, -50)), ts,
    });
    this.emit('node/1/status', { node: 1, state: 'ONLINE', last_seen: ts, flags: { alarm: this.n1.high || this.n1.low, sensor_fault: false } });
    this.n2Status();
    this.emit('node/3/status', { node: 3, state: 'ONLINE', last_seen: ts, flags: {} });
    if (!(this.cut.n4 && this.reported[4] === 'ONLINE')) {
      this.emit('node/4/status', {
        node: 4, state: this.reported[4], last_seen: ts,
        flags: { temp_alarm: this.n4.high || this.n4.low, flipped: this.n4.flipped, imu_fault: false, env_fault: false },
      });
    }
    this.emit('stats', {
      per_node: {
        '1': { rx: this.stats.n1rx, lost: 0, latency_ms_avg: this.round(this.r(2.6, 3.6), 1), latency_ms_max: this.round(this.r(6, 9), 1) },
        '2': { rx: this.stats.n2rx, lost: 0, latency_ms_avg: this.round(this.r(2.4, 3.2), 1), latency_ms_max: this.round(this.r(5, 7.5), 1) },
        '4': {
          rx: this.stats.n4rx, lost: this.stats.n4lost,
          latency_ms_avg: this.round(this.r(8, 11), 1), latency_ms_max: this.round(this.r(25, 45), 1),
          rssi: Math.round(this.r(-66, -58)),
        },
      },
      can: { bus_state: 'OK', tx_err: 0, rx_err: 0 },
      ts,
    });
  }

  // ---- senaryolar (bölüm 10.2) ----
  private async scenario(id: ScenarioId, g: number): Promise<void> {
    const w = (ms: number) => this.wait(ms, g);
    switch (id) {
      case 'auth': {
        const u = this.pickUser();
        this.n2.granted = true;
        this.access('CARD_OK', { user: u, door: 'CLOSED' });
        await w(2000);
        this.access('DOOR_OPEN_AUTH', { user: u, door: 'OPEN' });
        await w(5000);
        this.n2.granted = false;
        this.access('DOOR_CLOSED', { user: u, door: 'CLOSED' });
        return;
      }
      case 'denied': {
        this.access('CARD_DENIED', { user: null, uid: UNKNOWN_UID });
        this.alarm(2, 'UNKNOWN_CARD', true, { uid: UNKNOWN_UID });
        return;
      }
      case 'forced': {
        this.n2.alarm = true;
        this.access('DOOR_OPEN_FORCED', { user: null, uid: null, door: 'OPEN' });
        this.alarm(2, 'FORCED_OPEN', true);
        await w(6000);
        this.access('DOOR_CLOSED', { user: null, uid: null, door: 'CLOSED' });
        await w(5000);
        const u = this.pickUser();
        this.access('CARD_OK', { user: u, door: 'CLOSED' });
        this.access('ALARM_ACK', { user: u, door: 'CLOSED' });
        this.n2.alarm = false;
        this.alarm(2, 'FORCED_OPEN', false, { uid: AUTH_UIDS[u] });
        this.n2Status();
        return;
      }
      case 'leftOpen': {
        const u = this.pickUser();
        this.n2.granted = true;
        this.access('CARD_OK', { user: u, door: 'CLOSED' });
        await w(1500);
        this.access('DOOR_OPEN_AUTH', { user: u, door: 'OPEN' });
        this.n2.granted = false;
        await w(30000);
        this.n2.alarm = true;
        this.alarm(2, 'DOOR_LEFT_OPEN', true);
        this.n2Status();
        await w(5000);
        this.access('DOOR_CLOSED', { user: u, door: 'CLOSED' });
        this.n2.alarm = false;
        this.alarm(2, 'DOOR_LEFT_OPEN', false);
        this.n2Status();
        return;
      }
      case 'coldChain': {
        // 20 s'de 9.5 °C'ye çık → 15 s tepe → 20 s'de 4.5 °C'ye in. Alarmları n1Alarms() eşik geçişinde üretir.
        const now = () => Date.now();
        this.n1.ramp = { from: this.n1.temp, to: 9.5, start: now(), dur: 20000 / this.speed };
        await w(20000);
        this.n1.ramp = { from: 9.5, to: 9.5, start: now(), dur: 1 };
        await w(15000);
        this.n1.ramp = { from: 9.5, to: 4.5, start: now(), dur: 20000 / this.speed };
        await w(20000);
        this.n1.ramp = null;
        this.n1.temp = 4.5;
        return;
      }
      case 'drop': {
        this.n4.spike = 8.7;
        this.ev4Seq++;
        this.emit('node/4/event', {
          node: 4, event: 'DROP', active: true, severity: 2, saturated: false,
          peak_g: 8.7, freefall_ms: 251, est_height_cm: 31, temp_c: this.round(this.n4.temp, 1),
          seq: this.ev4Seq, ts: this.ts(),
        });
        this.alarm(4, 'TRANSPORT_DROP', true, { value: 2 });
        return;
      }
      case 'flip': {
        this.n4.flipped = true;
        this.ev4Seq++;
        this.emit('node/4/event', {
          node: 4, event: 'FLIP', active: true, severity: null, saturated: false,
          peak_g: null, freefall_ms: null, est_height_cm: null, temp_c: this.round(this.n4.temp, 1),
          seq: this.ev4Seq, ts: this.ts(),
        });
        this.alarm(4, 'TRANSPORT_FLIP', true);
        await w(8000);
        this.n4.flipped = false;
        this.ev4Seq++;
        this.emit('node/4/event', {
          node: 4, event: 'FLIP', active: false, severity: null, saturated: false,
          peak_g: null, freefall_ms: null, est_height_cm: null, temp_c: this.round(this.n4.temp, 1),
          seq: this.ev4Seq, ts: this.ts(),
        });
        this.alarm(4, 'TRANSPORT_FLIP', false);
        return;
      }
      case 'node2Cable': {
        this.cut.n2 = true;
        await w(2000);
        this.reported[2] = 'OFFLINE';
        this.n2Status();
        await w(6000);
        this.cut.n2 = false;
        this.reported[2] = 'ONLINE';
        this.n2Status();
        return;
      }
      case 'node4Range': {
        this.cut.n4 = true;
        await w(3000);                       // gateway heartbeat zaman aşımı (3 s)
        this.reported[4] = 'OFFLINE';
        this.emit('node/4/status', { node: 4, state: 'OFFLINE', last_seen: this.ts(), flags: {} });
        await w(5000);                       // toplam 8 s kesinti
        this.cut.n4 = false;
        this.reported[4] = 'ONLINE';
        this.telemetry();
        this.emit('node/4/status', { node: 4, state: 'ONLINE', last_seen: this.ts(), flags: { temp_alarm: false, flipped: this.n4.flipped, imu_fault: false, env_fault: false } });
        return;
      }
      case 'gateway': {
        this.cut.gw = true;
        this.emit('gateway/status', { online: false }, true);   // broker'ın LWT mesajı
        await w(5000);
        this.cut.gw = false;
        this.periodic();
        return;
      }
      case 'full': {
        const order: ScenarioId[] = ['auth', 'denied', 'forced', 'leftOpen', 'coldChain', 'drop', 'flip', 'node2Cable', 'node4Range', 'gateway'];
        for (let i = 0; i < order.length; i++) {
          const sid = order[i];
          this.running.add(sid);
          this.runningEm.emit([...this.running]);
          try { await this.scenario(sid, g); } finally {
            if (g === this.gen) { this.running.delete(sid); this.runningEm.emit([...this.running]); }
          }
          if (i < order.length - 1) await w(8000);
        }
        return;
      }
    }
  }
}
