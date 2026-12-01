// Tarih, süre, birim biçimlendirme (tr-TR, yerel saat dilimi)

const timeFmt = new Intl.DateTimeFormat('tr-TR', { hour: '2-digit', minute: '2-digit', second: '2-digit', hour12: false });
const hmFmt = new Intl.DateTimeFormat('tr-TR', { hour: '2-digit', minute: '2-digit', hour12: false });

const pad = (n: number, w = 2) => String(Math.floor(Math.abs(n))).padStart(w, '0');

/** HH:mm:ss */
export const fmtTime = (ms: number) => timeFmt.format(new Date(ms));
/** HH:mm */
export const fmtHM = (ms: number) => hmFmt.format(new Date(ms));

/** YYYY-MM-DD HH:mm:ss (yerel) — CSV için */
export function fmtDateTime(ms: number): string {
  const d = new Date(ms);
  return `${d.getFullYear()}-${pad(d.getMonth() + 1)}-${pad(d.getDate())} ${pad(d.getHours())}:${pad(d.getMinutes())}:${pad(d.getSeconds())}`;
}

/** YYYY-MM-DD_HH-mm — dosya adı için */
export function fmtFileStamp(ms: number): string {
  const d = new Date(ms);
  return `${d.getFullYear()}-${pad(d.getMonth() + 1)}-${pad(d.getDate())}_${pad(d.getHours())}-${pad(d.getMinutes())}`;
}

/** Süre: mm:ss, 1 saati geçerse hh:mm:ss */
export function fmtDuration(ms: number): string {
  const t = Math.max(0, Math.floor(ms / 1000));
  const h = Math.floor(t / 3600), m = Math.floor((t % 3600) / 60), s = t % 60;
  return h > 0 ? `${pad(h)}:${pad(m)}:${pad(s)}` : `${pad(m)}:${pad(s)}`;
}

/** Uptime: "1 sa 02 dk", "3 g 4 sa" */
export function fmtUptime(sec: number): string {
  const s = Math.max(0, Math.floor(sec));
  const d = Math.floor(s / 86400), h = Math.floor((s % 86400) / 3600), m = Math.floor((s % 3600) / 60);
  if (d > 0) return `${d} g ${h} sa`;
  if (h > 0) return `${h} sa ${pad(m)} dk`;
  return `${m} dk ${pad(s % 60)} sn`;
}

/** "2 s önce" */
export function fmtAgo(ms: number, now: number): string {
  const s = Math.max(0, Math.round((now - ms) / 1000));
  if (s < 60) return `${s} s önce`;
  if (s < 3600) return `${Math.floor(s / 60)} dk önce`;
  return `${Math.floor(s / 3600)} sa önce`;
}

const num1 = new Intl.NumberFormat('tr-TR', { minimumFractionDigits: 1, maximumFractionDigits: 1 });
const num2 = new Intl.NumberFormat('tr-TR', { maximumFractionDigits: 2 });

export const fmtTemp = (v: number | null | undefined) => (v === null || v === undefined || !Number.isFinite(v) ? '–' : `${num1.format(v)} °C`);
export const fmtRh = (v: number | null | undefined) => (v === null || v === undefined || !Number.isFinite(v) ? '–' : `%${Math.round(v)}`);
export const fmtNum = (v: number | null | undefined, unit = '') => (v === null || v === undefined || !Number.isFinite(v) ? '–' : `${num2.format(v)}${unit ? ' ' + unit : ''}`);
export const fmtPct = (v: number) => (Number.isFinite(v) ? `${num2.format(v)} %` : '–');

export const isOutOfRange = (t: number | null | undefined, min: number, max: number) =>
  t !== null && t !== undefined && Number.isFinite(t) && (t < min || t > max);
