import { SEVERITY_TEXT, transportEventInfo } from '../catalog';
import { useStore, type TransportRow } from '../store/useStore';
import { downloadCsv } from '../utils/csv';
import { fmtDateTime, fmtNum, fmtTemp, fmtTime } from '../utils/format';

const peak = (r: TransportRow) =>
  r.saturated ? '≥ 16 g' : r.peak_g !== null && r.peak_g !== undefined ? fmtNum(r.peak_g, 'g') : '–';
const sev = (r: TransportRow) => (r.severity ? SEVERITY_TEXT[r.severity] ?? String(r.severity) : '–');

export default function TransportEvents() {
  const rows = useStore((s) => s.transport);

  const exportCsv = () => downloadCsv(
    'tasima_olaylari',
    ['Zaman', 'receivedAt', 'Olay kodu', 'Olay', 'Aktif', 'Şiddet', 'Tepe ivme (g)', 'Doygun', 'Düşme süresi (ms)', 'Tahmini yükseklik (cm)', 'Sıcaklık (°C)', 'seq', 'ts'],
    rows.map((r) => [fmtDateTime(r.receivedAt), r.receivedAt, r.event, transportEventInfo(r.event, r.active).text,
      r.active ? 'evet' : 'hayır', sev(r), r.peak_g ?? '', r.saturated ? 'evet' : 'hayır',
      r.freefall_ms ?? '', r.est_height_cm ?? '', r.temp_c ?? '', r.seq, r.ts]),
  );

  return (
    <section className="panel">
      <div className="panel-head">
        <h2>Taşıma olayları</h2>
        <small style={{ color: 'var(--text-2)' }}>Node 4 · {rows.length} kayıt</small>
        <div className="spacer" />
        <button className="btn small" onClick={exportCsv}>CSV</button>
      </div>
      <div className="table-wrap">
        <table>
          <thead>
            <tr><th>Saat</th><th>Olay</th><th>Şiddet</th><th>Tepe ivme</th><th>Düşme süresi</th><th>Tahmini yükseklik</th><th>Sıcaklık</th></tr>
          </thead>
          <tbody>
            {rows.length === 0 && <tr><td colSpan={7} className="empty">Henüz taşıma olayı yok</td></tr>}
            {rows.map((r) => {
              const info = transportEventInfo(r.event, r.active);
              return (
                <tr key={r.id} className={r.active ? '' : 'faded'}>
                  <td className="num">{fmtTime(r.receivedAt)}</td>
                  <td>{info.icon} {info.text}</td>
                  <td>{sev(r)}</td>
                  <td className="num">{peak(r)}</td>
                  <td className="num">{r.freefall_ms ? `${r.freefall_ms} ms` : '–'}</td>
                  <td className="num">{r.est_height_cm ? `${r.est_height_cm} cm` : '–'}</td>
                  <td className="num">{fmtTemp(r.temp_c)}</td>
                </tr>
              );
            })}
          </tbody>
        </table>
      </div>
    </section>
  );
}
