// CSV dışa aktarma: ayırıcı ";", UTF-8 BOM'lu (Excel'de Türkçe karakterler düzgün açılsın).
import { fmtFileStamp } from './format';

type Cell = string | number | boolean | null | undefined;

function esc(v: Cell): string {
  if (v === null || v === undefined) return '';
  let s = typeof v === 'number' ? (Number.isFinite(v) ? String(v).replace('.', ',') : '') : String(v);
  if (/[";\r\n]/.test(s)) s = '"' + s.replace(/"/g, '""') + '"';
  return s;
}

export function toCsv(headers: string[], rows: Cell[][]): string {
  return [headers, ...rows].map((r) => r.map(esc).join(';')).join('\r\n');
}

/** medchain_<tablo>_<YYYY-MM-DD_HH-mm>.csv olarak indirir */
export function downloadCsv(table: string, headers: string[], rows: Cell[][]) {
  const blob = new Blob(['﻿' + toCsv(headers, rows)], { type: 'text/csv;charset=utf-8' });
  const url = URL.createObjectURL(blob);
  const a = document.createElement('a');
  a.href = url;
  a.download = `medchain_${table}_${fmtFileStamp(Date.now())}.csv`;
  document.body.appendChild(a);
  a.click();
  a.remove();
  setTimeout(() => URL.revokeObjectURL(url), 1000);
}
