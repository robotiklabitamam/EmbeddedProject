// Tek zustand store: düğümler, seriler, kayıtlar, alarmlar, istatistik.
// Store'u besleyen tek şey DataSource'tur (App.tsx → ingest). Bileşenler sadece okur.
import { create } from 'zustand';
import { CONFIG } from '../config';
import { alarmInfo, LEVEL_INFO, type Level } from '../catalog';
import type { ConnectionState } from '../data/DataSource';
import type {
  AccessMsg, DoorState, InboundMessage, Node4EventMsg, NodeId, NodeState, StatsMsg,
} from '../types';
import { fmtTime } from '../utils/format';

export type EffectiveState = 'ONLINE' | 'OFFLINE' | 'UNKNOWN';

export interface NodeView {
  reported: NodeState | null;      // gateway'in bildirdiği durum
  lastSeen: number | null;         // düğümden son canlılık kanıtı (receivedAt)
  flags: Record<string, boolean>;
  effective: EffectiveState;       // ekranda gösterilen karar
}

export interface Point { t: number; temp: number; rh: number }

export interface AccessRow extends AccessMsg { id: number; receivedAt: number }
export interface TransportRow extends Node4EventMsg { id: number; receivedAt: number }

export interface AlarmRow {
  id: number;
  node: number;
  code: string;
  text: string;
  level: Level;
  momentary: boolean;
  startedAt: number;          // receivedAt
  endedAt: number | null;
  acknowledgedAt: number | null;
  lastAt: number;
  count: number;
  uid: string | null;
  value: number | null;
  detail: string | null;
}

export const isAlarmActive = (a: AlarmRow) => !a.momentary && a.endedAt === null;
/** Banner'da / rozette sayılanlar: aktif alarmlar + onaylanmamış anlık alarmlar */
export const isAlarmOpen = (a: AlarmRow) => isAlarmActive(a) || (a.momentary && a.acknowledgedAt === null);
export const needsAck = (a: AlarmRow) => a.acknowledgedAt === null && (isAlarmActive(a) || a.momentary);

export interface SeqCounter { rx: number; lost: number; last: number | null }

interface State {
  connection: ConnectionState;
  gateway: { online: boolean | null; uptime_s: number | null; wifi_rssi: number | null; uptimeAt: number | null };
  nodes: Record<NodeId, NodeView>;
  n1: { temp: number; rh: number; receivedAt: number } | null;
  n4: { temp: number; rh: number; accel: number; flipped: boolean; flags: Record<string, boolean>; receivedAt: number } | null;
  door: DoorState | null;
  series1: Point[];
  series4: Point[];
  access: AccessRow[];
  transport: TransportRow[];
  alarms: AlarmRow[];
  stats: (StatsMsg & { receivedAt: number }) | null;
  seq: Record<string, SeqCounter>;
  latency: { samples: number[]; lastDiff: number | null };
  /** Yeni (onaylanmamış) alarm geldiğinde artar; ses/başlık efektleri bunu dinler. */
  alarmSignal: { n: number; level: Level; at: number };
  bannerLatencyMs: number | null;

  setConnection: (s: ConnectionState) => void;
  ingest: (m: InboundMessage) => void;
  tick: (now: number) => void;
  acknowledge: (id: number) => void;
  acknowledgeAll: () => void;
  reportBannerLatency: (ms: number) => void;
  reset: () => void;
}

let nextId = 1;

const emptyNode = (): NodeView => ({ reported: null, lastSeen: null, flags: {}, effective: 'UNKNOWN' });

const initialData = () => ({
  gateway: { online: null, uptime_s: null, wifi_rssi: null, uptimeAt: null },
  nodes: { 1: emptyNode(), 2: emptyNode(), 3: emptyNode(), 4: emptyNode() } as Record<NodeId, NodeView>,
  n1: null, n4: null, door: null,
  series1: [] as Point[], series4: [] as Point[],
  access: [] as AccessRow[], transport: [] as TransportRow[], alarms: [] as AlarmRow[],
  stats: null,
  seq: {} as Record<string, SeqCounter>,
  latency: { samples: [] as number[], lastDiff: null },
  alarmSignal: { n: 0, level: 'ok' as Level, at: 0 },
  bannerLatencyMs: null,
});

/** Dashboard tarafı zaman aşımı. Node 2'nin (ve gateway'in) periyodik akışı yalnızca 5 s'lik status olduğundan
 *  bu düğümlerde en az 2 × STATUS_INTERVAL_MS beklenir; aksi halde kart sürekli OFFLINE'a düşerdi. */
export function effectiveTimeout(n: NodeId): number {
  const base = CONFIG.NODE_TIMEOUT_MS[n];
  return n === 2 || n === 3 ? Math.max(base, CONFIG.STATUS_INTERVAL_MS * 2) : base;
}

function pushCapped<T>(arr: T[], item: T, cap = CONFIG.MAX_LOG_ROWS): T[] {
  const out = [item, ...arr];
  if (out.length > cap) out.length = cap;
  return out;
}

function pushSeries(arr: Point[], p: Point): Point[] {
  const cutoff = p.t - CONFIG.CHART_WINDOW_MIN * 60_000;
  let i = 0;
  while (i < arr.length && arr[i].t < cutoff) i++;
  const out = arr.slice(i);
  out.push(p);
  if (out.length > CONFIG.CHART_MAX_POINTS) out.splice(0, out.length - CONFIG.CHART_MAX_POINTS);
  return out;
}

interface RaiseArgs {
  node: number; code: string; at: number;
  uid?: string | null; value?: number | null; severity?: number | null; detail?: string | null;
}

/** Alarm açar (veya mevcut aktif satırın sayacını artırır). Yeni dikkat gerektiriyorsa signal=true döner. */
function raise(alarms: AlarmRow[], a: RaiseArgs): { alarms: AlarmRow[]; signal: Level | null } {
  const info = alarmInfo(a.code, a.severity ?? null);
  if (!info) return { alarms, signal: null };   // örn. SHOCK şiddet 1: alarm değil
  if (!info.momentary) {
    const idx = alarms.findIndex((r) => r.node === a.node && r.code === a.code && r.endedAt === null);
    if (idx >= 0) {
      const r = alarms[idx];
      const upd: AlarmRow = {
        ...r, count: r.count + 1, lastAt: a.at,
        value: a.value ?? r.value, uid: a.uid ?? r.uid, detail: a.detail ?? r.detail,
      };
      const out = alarms.slice();
      out[idx] = upd;
      return { alarms: out, signal: r.acknowledgedAt === null ? info.level : null };
    }
  }
  const row: AlarmRow = {
    id: nextId++, node: a.node, code: a.code, text: info.text, level: info.level, momentary: info.momentary,
    startedAt: a.at, endedAt: info.momentary ? a.at : null, acknowledgedAt: null, lastAt: a.at, count: 1,
    uid: a.uid ?? null, value: a.value ?? null, detail: a.detail ?? null,
  };
  return { alarms: pushCapped(alarms, row), signal: info.level };
}

function clear(alarms: AlarmRow[], node: number, code: string, at: number): AlarmRow[] {
  const idx = alarms.findIndex((r) => r.node === node && r.code === code && r.endedAt === null && !r.momentary);
  if (idx < 0) return alarms;
  const out = alarms.slice();
  out[idx] = { ...alarms[idx], endedAt: at };
  return out;
}

function hasActive(alarms: AlarmRow[], node: number, code: string) {
  return alarms.some((r) => r.node === node && r.code === code && isAlarmActive(r));
}

function seqKey(m: InboundMessage): string | null {
  if (m.type === 'telemetry1' || m.type === 'telemetry4' || m.type === 'access' || m.type === 'event4' || m.type === 'alarm') {
    return Number.isFinite(m.data.seq) ? `${m.type}:${m.data.node}` : null;
  }
  return null;
}

function updateSeq(seq: Record<string, SeqCounter>, key: string, value: number): Record<string, SeqCounter> {
  const c = seq[key] ?? { rx: 0, lost: 0, last: null };
  let lost = c.lost;
  if (c.last !== null) {
    const gap = value - c.last - 1;
    if (gap > 0 && gap < 1000) lost += gap;     // seq geri giderse/çok atlarsa: kaynak yeniden başladı say
  }
  return { ...seq, [key]: { rx: c.rx + 1, lost, last: value } };
}

/** Düğüm durumlarını yeniden hesaplar, geçişlerde NODE_OFFLINE / GATEWAY_OFFLINE alarmlarını üretir/bitirir. */
function computeNodes(s: State, now: number): Partial<State> | null {
  const conn = s.connection;
  const linkUp = conn === 'mock' || conn === 'connected';
  const timedOut = (n: NodeId) => {
    const ls = s.nodes[n].lastSeen;
    return ls === null || now - ls > effectiveTimeout(n);
  };

  const next: Record<NodeId, EffectiveState> = { 1: 'UNKNOWN', 2: 'UNKNOWN', 3: 'UNKNOWN', 4: 'UNKNOWN' };
  if (linkUp) {
    const gw = s.gateway.online;
    next[3] = gw === null ? 'UNKNOWN' : !gw ? 'OFFLINE' : timedOut(3) ? 'OFFLINE' : 'ONLINE';
    for (const n of [1, 2, 4] as NodeId[]) {
      if (next[3] !== 'ONLINE') { next[n] = 'UNKNOWN'; continue; }   // gateway yokken bilinemez
      const rep = s.nodes[n].reported;
      if (rep === 'OFFLINE') next[n] = 'OFFLINE';
      else if (rep === 'ONLINE') next[n] = timedOut(n) ? 'OFFLINE' : 'ONLINE';
      else next[n] = s.nodes[n].lastSeen !== null && !timedOut(n) ? 'ONLINE' : 'UNKNOWN';
    }
  }

  let changed = false;
  let alarms = s.alarms;
  let signal: Level | null = null;
  const nodes = { ...s.nodes };
  for (const n of [1, 2, 3, 4] as NodeId[]) {
    const prev = s.nodes[n].effective;
    const cur = next[n];
    if (prev === cur) continue;
    changed = true;
    nodes[n] = { ...nodes[n], effective: cur };
    const code = n === 3 ? 'GATEWAY_OFFLINE' : 'NODE_OFFLINE';
    if (cur === 'OFFLINE' && !hasActive(alarms, n, code)) {
      const ls = s.nodes[n].lastSeen;
      const r = raise(alarms, { node: n, code, at: now, detail: ls ? `Son görülme ${fmtTime(ls)}` : null });
      alarms = r.alarms;
      if (r.signal && (!signal || LEVEL_INFO[r.signal].rank > LEVEL_INFO[signal].rank)) signal = r.signal;
    } else if (cur === 'ONLINE') {
      alarms = clear(alarms, n, code, now);
    }
  }
  if (!changed) return null;
  const out: Partial<State> = { nodes, alarms };
  if (signal) out.alarmSignal = { n: s.alarmSignal.n + 1, level: signal, at: now };
  return out;
}

export const useStore = create<State>()((set, get) => ({
  connection: 'connecting',
  ...initialData(),

  setConnection: (connection) => {
    set({ connection });
    get().tick(Date.now());
  },

  ingest: (m) => {
    const s = get();
    const at = m.receivedAt;
    const patch: Partial<State> = {};
    let nodes = s.nodes;
    let alarms = s.alarms;
    let signal: Level | null = null;
    const bump = (lv: Level | null) => {
      if (lv && (!signal || LEVEL_INFO[lv].rank > LEVEL_INFO[signal].rank)) signal = lv;
    };
    const touch = (n: NodeId, extra?: Partial<NodeView>) => {
      nodes = { ...nodes, [n]: { ...nodes[n], lastSeen: at, ...extra } };
    };

    // Gecikme (receivedAt - ts) ve seq kayıp sayacı
    const ts = (m.data as { ts?: number }).ts;
    if (typeof ts === 'number' && Number.isFinite(ts)) {
      const d = at - ts;
      const samples = s.latency.samples.length >= 200 ? s.latency.samples.slice(-199) : s.latency.samples.slice();
      samples.push(d);
      patch.latency = { samples, lastDiff: d };
    }
    const sk = seqKey(m);
    if (sk) patch.seq = updateSeq(s.seq, sk, (m.data as { seq: number }).seq);

    // Gateway üzerinden gelen her mesaj gateway'in canlı olduğunu gösterir (LWT hariç)
    if (!(m.type === 'gateway_status' && !m.data.online)) touch(3);

    switch (m.type) {
      case 'gateway_status': {
        const d = m.data;
        patch.gateway = {
          online: d.online,
          uptime_s: d.uptime_s ?? (d.online ? s.gateway.uptime_s : null),
          wifi_rssi: d.wifi_rssi ?? (d.online ? s.gateway.wifi_rssi : null),
          uptimeAt: d.uptime_s !== undefined ? at : s.gateway.uptimeAt,
        };
        nodes = { ...nodes, 3: { ...nodes[3], reported: d.online ? 'ONLINE' : 'OFFLINE' } };
        break;
      }
      case 'node_status': {
        const d = m.data;
        const n = d.node as NodeId;
        if (n === 3) { nodes = { ...nodes, 3: { ...nodes[3], flags: d.flags ?? {} } }; break; }
        const prev = nodes[n];
        const becameOnline = d.state === 'ONLINE' && (prev.reported !== 'ONLINE' || prev.lastSeen === null);
        nodes = { ...nodes, [n]: {
          ...prev, reported: d.state, flags: d.flags ?? prev.flags,
          // ONLINE'a geçişte zaman aşımı sayacı sıfırlanır; Node 2 için status ONLINE canlılık kanıtıdır
          lastSeen: becameOnline || (n === 2 && d.state === 'ONLINE') ? at : prev.lastSeen,
        } };
        if (n === 2 && d.flags && typeof d.flags.door_open === 'boolean') patch.door = d.flags.door_open ? 'OPEN' : 'CLOSED';
        break;
      }
      case 'telemetry1': {
        const d = m.data;
        touch(1);
        patch.n1 = { temp: d.temp_c, rh: d.rh, receivedAt: at };
        patch.series1 = pushSeries(s.series1, { t: at, temp: d.temp_c, rh: d.rh });
        break;
      }
      case 'telemetry4': {
        const d = m.data;
        touch(4);
        patch.n4 = { temp: d.temp_c, rh: d.rh, accel: d.accel_peak_g, flipped: d.flags.flipped, flags: d.flags, receivedAt: at };
        patch.series4 = pushSeries(s.series4, { t: at, temp: d.temp_c, rh: d.rh });
        break;
      }
      case 'access': {
        touch(2);
        patch.access = pushCapped(s.access, { ...m.data, id: nextId++, receivedAt: at });
        patch.door = m.data.door;
        break;
      }
      case 'event4': {
        touch(4);
        patch.transport = pushCapped(s.transport, { ...m.data, id: nextId++, receivedAt: at });
        break;
      }
      case 'alarm': {
        // Alarmlar SADECE medchain/alarm'dan oluşturulur (node/4/event iki kez sayılmasın)
        const d = m.data;
        if (d.node === 1 || d.node === 2 || d.node === 4) touch(d.node);
        if (d.active) {
          const isTransportImpact = d.code === 'TRANSPORT_DROP' || d.code === 'TRANSPORT_SHOCK';
          const r = raise(alarms, {
            node: d.node, code: d.code, at, uid: d.uid, value: d.value,
            severity: isTransportImpact ? d.value : null,
          });
          alarms = r.alarms;
          bump(r.signal);
        } else {
          alarms = clear(alarms, d.node, d.code, at);
        }
        break;
      }
      case 'stats': {
        patch.stats = { ...m.data, receivedAt: at };
        if (m.data.can.bus_state === 'BUS_OFF') {
          if (!hasActive(alarms, 3, 'CAN_BUS_OFF')) {
            const r = raise(alarms, { node: 3, code: 'CAN_BUS_OFF', at });
            alarms = r.alarms;
            bump(r.signal);
          }
        } else {
          alarms = clear(alarms, 3, 'CAN_BUS_OFF', at);
        }
        break;
      }
    }

    patch.nodes = nodes;
    patch.alarms = alarms;
    if (signal) patch.alarmSignal = { n: s.alarmSignal.n + 1, level: signal, at };
    set(patch);

    const extra = computeNodes(get(), at);
    if (extra) set(extra);
  },

  tick: (now) => {
    const extra = computeNodes(get(), now);
    if (extra) set(extra);
  },

  acknowledge: (id) => {
    const now = Date.now();
    set((s) => ({ alarms: s.alarms.map((a) => (a.id === id && a.acknowledgedAt === null ? { ...a, acknowledgedAt: now } : a)) }));
  },

  acknowledgeAll: () => {
    const now = Date.now();
    set((s) => ({ alarms: s.alarms.map((a) => (needsAck(a) ? { ...a, acknowledgedAt: now } : a)) }));
  },

  reportBannerLatency: (ms) => set({ bannerLatencyMs: ms }),

  reset: () => set({ ...initialData() }),
}));

/** Banner için: onay bekleyen alarmlar, önce en yüksek seviye, sonra en yeni */
export function pendingAlarms(alarms: AlarmRow[]): AlarmRow[] {
  return alarms
    .filter(needsAck)
    .sort((a, b) => LEVEL_INFO[b.level].rank - LEVEL_INFO[a.level].rank || b.lastAt - a.lastAt);
}
