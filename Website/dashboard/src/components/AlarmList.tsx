import { useState } from 'react';
import { LEVEL_INFO } from '../catalog';
import { isAlarmActive, isAlarmOpen, needsAck, useStore, type AlarmRow } from '../store/useStore';
import { downloadCsv } from '../utils/csv';
import { fmtDateTime, fmtDuration, fmtNum, fmtTemp, fmtTime } from '../utils/format';
import { useNow } from '../utils/useNow';

const nodeLabel = (n: number) => (n === 3 ? 'Gateway' : `Node ${n}`);

function detailOf(a: AlarmRow): string {
  const parts: string[] = [];
  if (a.detail) parts.push(a.detail);
  if (a.uid) parts.push(`UID ${a.uid}`);
  if (a.value !== null) {
    if (/TEMP/.test(a.code)) parts.push(fmtTemp(a.value));
    else if (a.code === 'TRANSPORT_DROP' || a.code === 'TRANSPORT_SHOCK') parts.push(`Şiddet ${a.value}`);
    else parts.push(fmtNum(a.value));
  }
  return parts.join(' · ') || '–';
}

function statusOf(a: AlarmRow): string {
  const ack = a.acknowledgedAt !== null ? 'Onaylandı' : 'Onay bekliyor';
  if (a.momentary) return `ANLIK · ${ack}`;
  if (isAlarmActive(a)) return `AKTİF · ${ack}`;
  return 'BİTTİ';
}

function sortAlarms(list: AlarmRow[]) {
  return [...list].sort((a, b) => {
    const oa = isAlarmOpen(a) ? 1 : 0, ob = isAlarmOpen(b) ? 1 : 0;
    if (oa !== ob) return ob - oa;
    if (oa && ob) {
      const r = LEVEL_INFO[b.level].rank - LEVEL_INFO[a.level].rank;
      if (r) return r;
    }
    return b.startedAt - a.startedAt;
  });
}

export default function AlarmList() {
  const now = useNow(1000);
  const alarms = useStore((s) => s.alarms);
  const acknowledge = useStore((s) => s.acknowledge);
  const [tab, setTab] = useState<'active' | 'all'>('active');

  const list = sortAlarms(tab === 'active' ? alarms.filter(isAlarmOpen) : alarms);
  const activeCount = alarms.filter(isAlarmOpen).length;

  const exportCsv = () => downloadCsv(
    'alarmlar',
    ['Başlangıç', 'receivedAt', 'Bitiş', 'Bitiş receivedAt', 'Süre', 'Seviye', 'Düğüm', 'Kod', 'Alarm', 'Detay', 'Tekrar', 'Onay zamanı', 'Durum'],
    sortAlarms(alarms).map((a) => [
      fmtDateTime(a.startedAt), a.startedAt,
      a.endedAt !== null ? fmtDateTime(a.endedAt) : '', a.endedAt ?? '',
      a.momentary ? 'Anlık' : fmtDuration((a.endedAt ?? Date.now()) - a.startedAt),
      LEVEL_INFO[a.level].label, nodeLabel(a.node), a.code, a.text, detailOf(a), a.count,
      a.acknowledgedAt !== null ? fmtDateTime(a.acknowledgedAt) : '', statusOf(a),
    ]),
  );

  return (
    <section className="panel" id="alarmlar">
      <div className="panel-head">
        <h2>Alarmlar</h2>
        <div className="tabs">
          <button className={tab === 'active' ? 'on' : ''} onClick={() => setTab('active')}>Aktif ({activeCount})</button>
          <button className={tab === 'all' ? 'on' : ''} onClick={() => setTab('all')}>Tümü ({alarms.length})</button>
        </div>
        <div className="spacer" />
        <button className="btn small" onClick={exportCsv}>CSV</button>
      </div>
      <div className="table-wrap">
        <table>
          <thead>
            <tr><th>Seviye</th><th>Başlangıç</th><th>Bitiş</th><th>Süre</th><th>Düğüm</th><th>Alarm</th><th>Detay</th><th>Durum</th></tr>
          </thead>
          <tbody>
            {list.length === 0 && (
              <tr><td colSpan={8} className="empty">{tab === 'active' ? 'Aktif alarm yok' : 'Henüz alarm yok'}</td></tr>
            )}
            {list.map((a) => {
              const active = isAlarmActive(a);
              const lv = LEVEL_INFO[a.level];
              return (
                <tr key={a.id} className={isAlarmOpen(a) ? `lv-row-${a.level}` : ''}>
                  <td>{lv.icon} {lv.label}</td>
                  <td className="num">{fmtTime(a.startedAt)}</td>
                  <td className="num">{a.momentary ? 'Anlık' : a.endedAt !== null ? fmtTime(a.endedAt) : '–'}</td>
                  <td className="num">
                    {a.momentary ? '–' : fmtDuration((a.endedAt ?? now) - a.startedAt)}
                    {active && <small style={{ color: 'var(--text-2)' }}> (canlı)</small>}
                  </td>
                  <td>{nodeLabel(a.node)}</td>
                  <td>{a.text}{a.count > 1 && <b> ×{a.count}</b>}</td>
                  <td className="num">{detailOf(a)}</td>
                  <td>
                    <span className={active || (a.momentary && needsAck(a)) ? (needsAck(a) ? 'bad' : '') : ''}>{statusOf(a)}</span>
                    {needsAck(a) && <> <button className="btn small" onClick={() => acknowledge(a.id)}>Onayla</button></>}
                  </td>
                </tr>
              );
            })}
          </tbody>
        </table>
      </div>
    </section>
  );
}
