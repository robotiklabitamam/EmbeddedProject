import { CAN_BUS_TEXT } from '../catalog';
import { useStore, type SeqCounter } from '../store/useStore';
import { fmtNum, fmtPct, fmtTime } from '../utils/format';

const SOURCES: { id: '1' | '2' | '4'; label: string; link: string }[] = [
  { id: '1', label: 'Node 1', link: 'CAN' },
  { id: '2', label: 'Node 2', link: 'CAN' },
  { id: '4', label: 'Node 4', link: 'ESP-NOW' },
];

/** Dashboard'un seq boşluklarından tuttuğu kayıp sayacı (düğüm bazında toplam) */
function dashSeq(seq: Record<string, SeqCounter>, node: string) {
  let rx = 0, lost = 0;
  for (const [k, c] of Object.entries(seq)) {
    if (k.endsWith(`:${node}`)) { rx += c.rx; lost += c.lost; }
  }
  return { rx, lost };
}

export default function NetStats() {
  const stats = useStore((s) => s.stats);
  const seq = useStore((s) => s.seq);
  const latency = useStore((s) => s.latency);

  // Gateway → Dashboard gecikmesi: receivedAt - ts. Fark < 0 veya > 60 s ise saatler senkron değil.
  const unsynced = latency.lastDiff !== null && (latency.lastDiff < 0 || latency.lastDiff > 60_000);
  const valid = latency.samples.filter((d) => d >= 0 && d <= 60_000);
  const avg = valid.length ? valid.reduce((a, b) => a + b, 0) / valid.length : NaN;
  const max = valid.length ? Math.max(...valid) : NaN;
  const can = stats ? CAN_BUS_TEXT[stats.can.bus_state] : null;

  return (
    <section className="panel">
      <div className="panel-head">
        <h2>Ağ istatistikleri</h2>
        <div className="spacer" />
        {stats && <small style={{ color: 'var(--text-2)' }}>güncelleme {fmtTime(stats.receivedAt)}</small>}
      </div>
      <div className="table-wrap">
        <table>
          <thead>
            <tr>
              <th>Kaynak</th><th>Bağlantı</th><th>Alınan</th><th>Kayıp</th><th>Kayıp %</th>
              <th>Ort. gecikme</th><th>Maks. gecikme</th><th>RSSI</th><th title="Dashboard'un seq boşluklarından saydığı kayıp">Kayıp (dashboard)</th>
            </tr>
          </thead>
          <tbody>
            {SOURCES.map((src) => {
              const s = stats?.per_node[src.id];
              const d = dashSeq(seq, src.id);
              const pct = s && s.rx + s.lost > 0 ? (s.lost / (s.rx + s.lost)) * 100 : NaN;
              const dpct = d.rx + d.lost > 0 ? (d.lost / (d.rx + d.lost)) * 100 : NaN;
              return (
                <tr key={src.id}>
                  <td><b>{src.label}</b></td>
                  <td>{src.link}</td>
                  <td className="num">{s ? s.rx : '–'}</td>
                  <td className={`num ${s && s.lost > 0 ? 'warn' : ''}`}>{s ? s.lost : '–'}</td>
                  <td className="num">{s ? fmtPct(pct) : '–'}</td>
                  <td className="num">{s ? fmtNum(s.latency_ms_avg, 'ms') : '–'}</td>
                  <td className="num">{s ? fmtNum(s.latency_ms_max, 'ms') : '–'}</td>
                  <td className="num">{s?.rssi !== undefined ? `${s.rssi} dBm` : '–'}</td>
                  <td className="num">{d.rx > 0 ? `${d.lost} / ${d.rx + d.lost} (${fmtPct(dpct)})` : '–'}</td>
                </tr>
              );
            })}
            <tr>
              <td><b>Gateway → Dashboard</b></td>
              <td>MQTT</td>
              <td>–</td><td>–</td><td>–</td>
              {unsynced ? (
                <td colSpan={2} className="warn">saat senkron değil</td>
              ) : (
                <>
                  <td className="num">{fmtNum(avg, 'ms')}</td>
                  <td className="num">{fmtNum(max, 'ms')}</td>
                </>
              )}
              <td>–</td><td>–</td>
            </tr>
          </tbody>
        </table>
      </div>
      <div className="footer-badges">
        CAN bus:
        {can ? <span className={`badge lv-${can.level}`}><span className="dot" />{can.text}</span> : <span className="badge lv-muted">–</span>}
        {stats && <span className="num">TX hata {stats.can.tx_err} · RX hata {stats.can.rx_err}</span>}
      </div>
    </section>
  );
}
