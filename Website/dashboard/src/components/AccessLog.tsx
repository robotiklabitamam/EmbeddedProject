import { accessEventInfo, DOOR_TEXT } from '../catalog';
import { CONFIG } from '../config';
import { useStore } from '../store/useStore';
import { downloadCsv } from '../utils/csv';
import { fmtDateTime, fmtTime } from '../utils/format';

const userName = (idx: number | null) => (idx === null ? '–' : CONFIG.USERS[idx] ?? `#${idx}`);

export default function AccessLog() {
  const rows = useStore((s) => s.access);

  const exportCsv = () => downloadCsv(
    'erisim',
    ['Zaman', 'receivedAt', 'Olay kodu', 'Olay', 'Kişi', 'Kart UID', 'Kapı', 'seq', 'ts'],
    rows.map((r) => [fmtDateTime(r.receivedAt), r.receivedAt, r.event, accessEventInfo(r.event).text,
      userName(r.user_idx), r.uid ?? '', DOOR_TEXT[r.door] ?? r.door, r.seq, r.ts]),
  );

  return (
    <section className="panel">
      <div className="panel-head">
        <h2>Erişim kayıtları</h2>
        <small style={{ color: 'var(--text-2)' }}>{rows.length} kayıt</small>
        <div className="spacer" />
        <button className="btn small" onClick={exportCsv}>CSV</button>
      </div>
      <div className="table-wrap">
        <table>
          <thead><tr><th>Saat</th><th>Olay</th><th>Kişi</th><th>Kart UID</th><th>Kapı</th></tr></thead>
          <tbody>
            {rows.length === 0 && <tr><td colSpan={5} className="empty">Henüz erişim kaydı yok</td></tr>}
            {rows.map((r) => {
              const info = accessEventInfo(r.event);
              return (
                <tr key={r.id} className={info.emphasis === 'red' ? 'red' : info.emphasis === 'faded' ? 'faded' : ''}>
                  <td className="num">{fmtTime(r.receivedAt)}</td>
                  <td>{info.icon} {info.text}</td>
                  <td>{userName(r.user_idx)}</td>
                  <td className="num">{r.uid ?? '–'}</td>
                  <td>{DOOR_TEXT[r.door] ?? r.door}</td>
                </tr>
              );
            })}
          </tbody>
        </table>
      </div>
    </section>
  );
}
