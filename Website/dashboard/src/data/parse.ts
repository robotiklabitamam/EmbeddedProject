// JSON payload doğrulama/parse. MockDataSource ve MqttDataSource ORTAK kullanır.
// Bilinmeyen alanlar yok sayılır; zorunlu alanı eksik mesaj atılır ve konsola uyarı yazılır.
import { CONFIG } from '../config';
import type { InboundMessage } from '../types';

type Obj = Record<string, unknown>;

const isNum = (v: unknown): v is number => typeof v === 'number' && Number.isFinite(v);
const isStr = (v: unknown): v is string => typeof v === 'string';
const isBool = (v: unknown): v is boolean => typeof v === 'boolean';
const isObj = (v: unknown): v is Obj => typeof v === 'object' && v !== null && !Array.isArray(v);
const numOrNull = (v: unknown): number | null => (isNum(v) ? v : null);
const strOrNull = (v: unknown): string | null => (isStr(v) ? v : null);
// Gateway saati SNTP ile senkron degilse "ts": null gonderir (node3_gateway/README 8.1).
// Mesaj atilmaz; ts = NaN olur (gecikme hesabi atlanir, ekranda alis zamani kullanilir).
const tsOf = (o: Obj): number => (isNum(o.ts) ? o.ts : NaN);

function need(o: Obj, topic: string, fields: Record<string, (v: unknown) => boolean>): boolean {
  for (const [k, check] of Object.entries(fields)) {
    if (!check(o[k])) {
      console.warn(`[parse] ${topic}: zorunlu alan eksik/hatalı "${k}" → mesaj atıldı`, o);
      return false;
    }
  }
  return true;
}

function boolFlags(v: unknown): Record<string, boolean> {
  const out: Record<string, boolean> = {};
  if (isObj(v)) for (const [k, b] of Object.entries(v)) if (isBool(b)) out[k] = b;
  return out;
}

/** Topic kökü sonrası yol: "medchain/node/1/telemetry" → ["node","1","telemetry"] */
function relPath(topic: string): string[] | null {
  const root = CONFIG.MQTT_TOPIC_ROOT + '/';
  if (!topic.startsWith(root)) return null;
  return topic.slice(root.length).split('/');
}

export function parseMessage(topic: string, payload: string | Uint8Array, receivedAt = Date.now()): InboundMessage | null {
  const p = relPath(topic);
  if (!p) return null;

  let o: unknown;
  try {
    o = JSON.parse(typeof payload === 'string' ? payload : new TextDecoder().decode(payload));
  } catch {
    console.warn(`[parse] ${topic}: geçersiz JSON → mesaj atıldı`);
    return null;
  }
  if (!isObj(o)) { console.warn(`[parse] ${topic}: JSON nesne değil`); return null; }

  const base = { topic, receivedAt };
  const key = p.join('/');

  // medchain/gateway/status
  if (key === 'gateway/status') {
    if (!need(o, topic, { online: isBool })) return null;
    return { ...base, type: 'gateway_status', data: {
      online: o.online as boolean,
      uptime_s: isNum(o.uptime_s) ? o.uptime_s : undefined,
      wifi_rssi: isNum(o.wifi_rssi) ? o.wifi_rssi : undefined,
      ts: isNum(o.ts) ? o.ts : undefined,
    } };
  }

  // medchain/stats
  if (key === 'stats') {
    if (!need(o, topic, { per_node: isObj })) return null;
    const per: Obj = o.per_node as Obj;
    const per_node: Record<string, { rx: number; lost: number; latency_ms_avg: number; latency_ms_max: number; rssi?: number }> = {};
    for (const id of ['1', '2', '4']) {
      const s = per[id];
      if (isObj(s) && isNum(s.rx) && isNum(s.lost)) {
        per_node[id] = {
          rx: s.rx, lost: s.lost,
          latency_ms_avg: isNum(s.latency_ms_avg) ? s.latency_ms_avg : NaN,
          latency_ms_max: isNum(s.latency_ms_max) ? s.latency_ms_max : NaN,
          rssi: isNum(s.rssi) ? s.rssi : undefined,
        };
      }
    }
    const can = isObj(o.can) ? o.can : {};
    const bus = isStr(can.bus_state) ? can.bus_state : 'OK';
    return { ...base, type: 'stats', data: {
      per_node,
      can: {
        bus_state: (['OK', 'WARNING', 'ERROR_PASSIVE', 'BUS_OFF'].includes(bus) ? bus : 'OK') as 'OK',
        tx_err: isNum(can.tx_err) ? can.tx_err : 0,
        rx_err: isNum(can.rx_err) ? can.rx_err : 0,
      },
      ts: isNum(o.ts) ? o.ts : NaN,
    } };
  }

  // medchain/alarm
  if (key === 'alarm') {
    if (!need(o, topic, { node: isNum, code: isStr, active: isBool })) return null;
    return { ...base, type: 'alarm', data: {
      node: o.node as number, code: o.code as string, active: o.active as boolean,
      uid: strOrNull(o.uid), value: numOrNull(o.value),
      seq: isNum(o.seq) ? o.seq : NaN, ts: isNum(o.ts) ? o.ts : NaN,
    } };
  }

  // medchain/node/{n}/...
  if (p[0] === 'node' && p.length === 3) {
    const n = Number(p[1]);
    const kind = p[2];

    if (kind === 'status' && [1, 2, 3, 4].includes(n)) {
      if (!need(o, topic, { state: (v) => v === 'ONLINE' || v === 'OFFLINE' })) return null;
      return { ...base, type: 'node_status', data: {
        node: n as 1, state: o.state as 'ONLINE',
        last_seen: isNum(o.last_seen) ? o.last_seen : undefined,
        flags: boolFlags(o.flags),
      } };
    }

    if (kind === 'telemetry' && n === 1) {
      if (!need(o, topic, { temp_c: isNum, rh: isNum, seq: isNum })) return null;
      return { ...base, type: 'telemetry1', data: {
        node: 1, temp_c: o.temp_c as number, rh: o.rh as number, seq: o.seq as number, ts: tsOf(o),
      } };
    }

    if (kind === 'telemetry' && n === 4) {
      if (!need(o, topic, { temp_c: isNum, rh: isNum, seq: isNum })) return null;
      const f = boolFlags(o.flags);
      return { ...base, type: 'telemetry4', data: {
        node: 4, temp_c: o.temp_c as number, rh: o.rh as number,
        accel_peak_g: isNum(o.accel_peak_g) ? o.accel_peak_g : NaN,
        flags: { temp_alarm: !!f.temp_alarm, flipped: !!f.flipped, imu_fault: !!f.imu_fault, env_fault: !!f.env_fault },
        seq: o.seq as number, ts: tsOf(o),
      } };
    }

    if (kind === 'access' && n === 2) {
      if (!need(o, topic, { event: isStr, seq: isNum })) return null;
      return { ...base, type: 'access', data: {
        node: 2, event: o.event as 'CARD_OK', uid: strOrNull(o.uid),
        user_idx: numOrNull(o.user_idx),
        door: o.door === 'OPEN' ? 'OPEN' : 'CLOSED',
        seq: o.seq as number, ts: tsOf(o),
      } };
    }

    if (kind === 'event' && n === 4) {
      if (!need(o, topic, { event: isStr, active: isBool, seq: isNum })) return null;
      return { ...base, type: 'event4', data: {
        node: 4, event: o.event as 'DROP', active: o.active as boolean,
        severity: isNum(o.severity) ? o.severity : undefined,
        saturated: isBool(o.saturated) ? o.saturated : false,
        peak_g: numOrNull(o.peak_g), freefall_ms: numOrNull(o.freefall_ms),
        est_height_cm: numOrNull(o.est_height_cm), temp_c: numOrNull(o.temp_c),
        seq: o.seq as number, ts: tsOf(o),
      } };
    }
  }

  console.warn(`[parse] bilinmeyen topic: ${topic}`);
  return null;
}

/** MqttDataSource'un abone olacağı topic listesi (bölüm 6.1) */
export function subscribeTopics(): { topic: string; qos: 0 | 1 }[] {
  const r = CONFIG.MQTT_TOPIC_ROOT;
  return [
    { topic: `${r}/gateway/status`, qos: 1 },
    { topic: `${r}/node/+/status`, qos: 1 },
    { topic: `${r}/node/1/telemetry`, qos: 0 },
    { topic: `${r}/node/4/telemetry`, qos: 0 },
    { topic: `${r}/node/2/access`, qos: 1 },
    { topic: `${r}/node/4/event`, qos: 1 },
    { topic: `${r}/alarm`, qos: 1 },
    { topic: `${r}/stats`, qos: 0 },
  ];
}
