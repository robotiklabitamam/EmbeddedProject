// Bölüm 8: Tüm alarm/olay metinleri, seviyeleri ve ikonları TEK YERDE.
import type { AccessEvent, TransportEvent } from './types';

export type Level = 'critical' | 'warning' | 'ok' | 'muted';

export const LEVEL_INFO: Record<Level, { label: string; icon: string; cssVar: string; rank: number }> = {
  critical: { label: 'Kritik', icon: '🔴', cssVar: '--c-critical', rank: 3 },
  warning: { label: 'Uyarı', icon: '🟠', cssVar: '--c-warning', rank: 2 },
  ok: { label: 'Normal', icon: '🟢', cssVar: '--c-ok', rank: 1 },
  muted: { label: 'Bilinmiyor', icon: '⚪', cssVar: '--c-muted', rank: 0 },
};

export const NODE_NAMES: Record<number, string> = {
  1: 'Soğuk dolap',
  2: 'Erişim kontrol',
  3: 'Gateway',
  4: 'Taşıma kutusu',
};

// ---- 8.1 Alarm kodları ----

interface AlarmDef {
  text: string;
  /** Sabit seviye veya şiddete (value) göre seviye. null = alarm değil. */
  level: Level | ((severity: number | null) => Level | null);
  momentary: boolean;
  source: string;
}

export const ALARMS: Record<string, AlarmDef> = {
  TEMP_HIGH: { text: 'Dolap sıcaklığı üst sınırın üzerinde', level: 'critical', momentary: false, source: 'Node 1' },
  TEMP_LOW: { text: 'Dolap sıcaklığı alt sınırın altında', level: 'critical', momentary: false, source: 'Node 1' },
  UNKNOWN_CARD: { text: 'Tanımsız kart okutuldu', level: 'warning', momentary: true, source: 'Node 2' },
  FORCED_OPEN: { text: 'Kapı kart okutulmadan açıldı', level: 'critical', momentary: false, source: 'Node 2' },
  DOOR_LEFT_OPEN: { text: 'Kapı açık unutuldu', level: 'warning', momentary: false, source: 'Node 2' },
  TRANSPORT_TEMP_HIGH: { text: 'Taşıma kutusu sıcaklığı üst sınırın üzerinde', level: 'critical', momentary: false, source: 'Node 4' },
  TRANSPORT_TEMP_LOW: { text: 'Taşıma kutusu sıcaklığı alt sınırın altında', level: 'critical', momentary: false, source: 'Node 4' },
  TRANSPORT_DROP: {
    text: 'Taşıma kutusu düşürüldü',
    level: (sev) => (sev === 3 ? 'critical' : 'warning'),
    momentary: true, source: 'Node 4',
  },
  TRANSPORT_SHOCK: {
    text: 'Taşıma kutusu darbe aldı',
    level: (sev) => (sev !== null && sev >= 2 ? 'warning' : sev === 1 ? null : 'warning'),
    momentary: true, source: 'Node 4',
  },
  TRANSPORT_FLIP: { text: 'Taşıma kutusu ters döndü', level: 'warning', momentary: false, source: 'Node 4' },
  SENSOR_FAULT: { text: 'Sensör hatası', level: 'warning', momentary: false, source: 'Node 1, 2, 4' },
  NODE_OFFLINE: { text: 'Düğüm erişilemiyor', level: 'critical', momentary: false, source: 'Dashboard' },
  GATEWAY_OFFLINE: { text: 'Gateway bağlantısı koptu', level: 'critical', momentary: false, source: 'Dashboard' },
  CAN_BUS_OFF: { text: 'CAN hattı devre dışı (bus-off)', level: 'critical', momentary: false, source: 'Gateway stats' },
};

export interface AlarmInfo { text: string; level: Level; momentary: boolean }

/**
 * Alarm bilgisini döner. `severity`: Node 4 DROP/SHOCK alarmlarında `value` alanı (şiddet 1–3).
 * Alarm sayılmayan durumda (SHOCK şiddet 1) null döner.
 * Bilinmeyen kod atılmaz: "Bilinmeyen alarm (KOD)" / Uyarı.
 */
export function alarmInfo(code: string, severity: number | null = null): AlarmInfo | null {
  const def = ALARMS[code];
  if (!def) return { text: `Bilinmeyen alarm (${code})`, level: 'warning', momentary: false };
  const level = typeof def.level === 'function' ? def.level(severity) : def.level;
  if (level === null) return null;
  return { text: def.text, level, momentary: def.momentary };
}

// ---- 8.2 Erişim olayları ----

export type Emphasis = 'normal' | 'red' | 'faded';

export const ACCESS_EVENTS: Record<AccessEvent, { text: string; icon: string; emphasis: Emphasis }> = {
  CARD_OK: { text: 'Yetkili kart okutuldu', icon: '✅', emphasis: 'normal' },
  CARD_DENIED: { text: 'Yetkisiz kart', icon: '❌', emphasis: 'red' },
  DOOR_OPEN_AUTH: { text: 'Kapı açıldı (yetkili)', icon: '🚪', emphasis: 'normal' },
  DOOR_CLOSED: { text: 'Kapı kapandı', icon: '🔒', emphasis: 'normal' },
  GRANT_TIMEOUT: { text: 'Onay süresi doldu, kapı açılmadı', icon: '⏱️', emphasis: 'faded' },
  DOOR_OPEN_FORCED: { text: 'Kapı kart okutulmadan açıldı', icon: '🚨', emphasis: 'red' },
  ALARM_ACK: { text: 'Alarm yetkili kartla kapatıldı', icon: '✔️', emphasis: 'normal' },
};

export function accessEventInfo(ev: string) {
  return (ACCESS_EVENTS as Record<string, { text: string; icon: string; emphasis: Emphasis }>)[ev]
    ?? { text: `Bilinmeyen olay (${ev})`, icon: '❔', emphasis: 'faded' as Emphasis };
}

export const DOOR_TEXT: Record<string, string> = { OPEN: 'AÇIK', CLOSED: 'KAPALI' };

// ---- Node 4 taşıma olayları (bölüm 7.7) ----

export const TRANSPORT_EVENTS: Record<TransportEvent, { text: string; icon: string; endText?: string; endIcon?: string }> = {
  SHOCK: { text: 'Darbe', icon: '💥' },
  DROP: { text: 'Düşme', icon: '⬇️' },
  FLIP: { text: 'Ters döndü', icon: '🙃', endText: 'Düz konuma döndü', endIcon: '↩️' },
  TEMP_HIGH: { text: 'Sıcaklık yüksek', icon: '🌡️', endText: 'Sıcaklık normale döndü', endIcon: '🌡️' },
  TEMP_LOW: { text: 'Sıcaklık düşük', icon: '❄️', endText: 'Sıcaklık normale döndü', endIcon: '🌡️' },
  SENSOR_FAULT: { text: 'Sensör hatası', icon: '⚠️', endText: 'Sensör hatası giderildi', endIcon: '✔️' },
};

export function transportEventInfo(ev: string, active: boolean) {
  const def = (TRANSPORT_EVENTS as Record<string, { text: string; icon: string; endText?: string; endIcon?: string }>)[ev];
  if (!def) return { text: `Bilinmeyen olay (${ev})`, icon: '❔' };
  if (!active && def.endText) return { text: def.endText, icon: def.endIcon ?? def.icon };
  return { text: def.text, icon: def.icon };
}

export const SEVERITY_TEXT: Record<number, string> = { 1: 'Hafif', 2: 'Orta', 3: 'Şiddetli' };

/** Grafikte dikey işaretle gösterilecek Node 4 olayları */
export const CHART_MARKER_EVENTS: TransportEvent[] = ['SHOCK', 'DROP', 'FLIP'];

// ---- Diğer ----

export const CAN_BUS_TEXT: Record<string, { text: string; level: Level }> = {
  OK: { text: 'OK', level: 'ok' },
  WARNING: { text: 'WARNING', level: 'warning' },
  ERROR_PASSIVE: { text: 'ERROR PASSIVE', level: 'warning' },
  BUS_OFF: { text: 'BUS OFF', level: 'critical' },
};

export const CONNECTION_TEXT: Record<string, { text: string; level: Level }> = {
  mock: { text: 'MOCK', level: 'muted' },
  connecting: { text: 'Bağlanıyor…', level: 'warning' },
  connected: { text: 'Bağlı', level: 'ok' },
  disconnected: { text: 'Bağlantı yok', level: 'critical' },
};
