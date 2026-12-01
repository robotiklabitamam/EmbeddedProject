import { useMemo } from 'react';
import {
  Chart as ChartJS, Filler, LinearScale, LineElement, PointElement, Tooltip,
  type ChartData, type ChartOptions, type ScriptableContext, type TooltipItem,
} from 'chart.js';
import annotationPlugin, { type AnnotationOptions } from 'chartjs-plugin-annotation';
import { Line } from 'react-chartjs-2';
import { CHART_MARKER_EVENTS, SEVERITY_TEXT, transportEventInfo } from '../catalog';
import { CONFIG } from '../config';
import { useStore, type TransportRow } from '../store/useStore';
import { downloadCsv } from '../utils/csv';
import { fmtDateTime, fmtHM, fmtNum, fmtTemp, fmtTime } from '../utils/format';
import { useNow } from '../utils/useNow';
import type { Theme } from '../App';

ChartJS.register(LinearScale, PointElement, LineElement, Tooltip, Filler, annotationPlugin);

interface P { x: number; y: number; ev?: TransportRow }

function cssVar(name: string) {
  return getComputedStyle(document.documentElement).getPropertyValue(name).trim();
}

export default function TempChart({ node, title, theme }: { node: 1 | 4; title: string; theme: Theme }) {
  const now = useNow(1000);
  const series = useStore((s) => (node === 1 ? s.series1 : s.series4));
  const transport = useStore((s) => s.transport);
  const { TEMP_MIN_C: lo, TEMP_MAX_C: hi, CHART_WINDOW_MIN } = CONFIG;
  const xMin = now - CHART_WINDOW_MIN * 60_000;

  const colors = useMemo(() => ({
    line: cssVar('--chart-line'), critical: cssVar('--c-critical'), ok: cssVar('--c-ok'),
    okBg: cssVar('--c-ok-bg'), grid: cssVar('--chart-grid'), text: cssVar('--text-2'), warning: cssVar('--c-warning'),
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }), [theme]);

  const out = (y: number) => y < lo || y > hi;

  // Node 4: SHOCK/DROP/FLIP olay işaretleri
  const events: P[] = useMemo(() => {
    if (node !== 4) return [];
    return transport
      .filter((e) => e.active && CHART_MARKER_EVENTS.includes(e.event) && e.receivedAt >= xMin)
      .map((e) => {
        let y = e.temp_c ?? NaN;
        if (!Number.isFinite(y)) {
          const near = series.reduce<P | null>((b, p) => (!b || Math.abs(p.t - e.receivedAt) < Math.abs(b.x - e.receivedAt) ? { x: p.t, y: p.temp } : b), null);
          y = near?.y ?? (lo + hi) / 2;
        }
        return { x: e.receivedAt, y, ev: e };
      });
  }, [node, transport, series, xMin, lo, hi]);

  const data: ChartData<'line', P[]> = {
    datasets: [
      {
        label: 'Sıcaklık',
        data: series.map((p) => ({ x: p.t, y: p.temp })),
        borderColor: colors.line,
        borderWidth: 2,
        pointRadius: (c: ScriptableContext<'line'>) => (out((c.raw as P)?.y) ? 2.5 : 0),
        pointHoverRadius: 4,
        pointBackgroundColor: (c: ScriptableContext<'line'>) => (out((c.raw as P)?.y) ? colors.critical : colors.line),
        pointBorderColor: (c: ScriptableContext<'line'>) => (out((c.raw as P)?.y) ? colors.critical : colors.line),
        segment: {
          borderColor: (c) => (out(c.p0.parsed.y ?? NaN) || out(c.p1.parsed.y ?? NaN) ? colors.critical : undefined),
        },
        tension: 0.2,
      },
      ...(node === 4 ? [{
        label: 'Olaylar',
        data: events,
        showLine: false,
        pointStyle: 'triangle' as const,
        pointRadius: 8,
        pointHoverRadius: 10,
        pointBackgroundColor: colors.warning,
        pointBorderColor: colors.warning,
      }] : []),
    ],
  };

  const annotations: Record<string, AnnotationOptions> = {
    band: { type: 'box', yMin: lo, yMax: hi, backgroundColor: colors.okBg, borderWidth: 0, drawTime: 'beforeDatasetsDraw' },
    lo: { type: 'line', yMin: lo, yMax: lo, borderColor: colors.ok, borderWidth: 1.5, borderDash: [6, 4] },
    hi: { type: 'line', yMin: hi, yMax: hi, borderColor: colors.ok, borderWidth: 1.5, borderDash: [6, 4] },
  };
  events.forEach((e, i) => {
    annotations[`ev${i}`] = {
      type: 'line', xMin: e.x, xMax: e.x, borderColor: colors.warning, borderWidth: 1.5, borderDash: [4, 4],
      drawTime: 'beforeDatasetsDraw',
    };
  });

  const options: ChartOptions<'line'> = {
    animation: false,
    responsive: true,
    maintainAspectRatio: false,
    parsing: false,
    normalized: true,
    interaction: { mode: 'nearest', intersect: false },
    scales: {
      x: {
        type: 'linear', min: xMin, max: now,
        ticks: { color: colors.text, maxTicksLimit: 6, callback: (v) => fmtHM(Number(v)) },
        grid: { color: colors.grid },
      },
      y: {
        suggestedMin: 0, suggestedMax: 12,
        ticks: { color: colors.text, callback: (v) => `${v} °C` },
        grid: { color: colors.grid },
      },
    },
    plugins: {
      legend: { display: false },
      annotation: { annotations },
      tooltip: {
        callbacks: {
          title: (items) => (items[0] ? fmtTime(items[0].parsed.x ?? 0) : ''),
          label: (item: TooltipItem<'line'>) => {
            const raw = item.raw as P;
            if (raw.ev) {
              const e = raw.ev;
              const info = transportEventInfo(e.event, e.active);
              const parts = [`${info.icon} ${info.text}`];
              if (e.severity) parts.push(`Şiddet: ${SEVERITY_TEXT[e.severity] ?? e.severity}`);
              if (e.peak_g !== null && e.peak_g !== undefined) parts.push(`Tepe: ${e.saturated ? '≥ 16 g' : fmtNum(e.peak_g, 'g')}`);
              if (e.freefall_ms) parts.push(`Düşme: ${e.freefall_ms} ms`);
              if (e.est_height_cm) parts.push(`Yükseklik: ~${e.est_height_cm} cm`);
              return parts;
            }
            return fmtTemp(raw.y);
          },
        },
      },
    },
  };

  const exportCsv = () => {
    const name = node === 1 ? 'dolap_sicaklik' : 'kutu_sicaklik';
    downloadCsv(name, ['Zaman', 'receivedAt', 'Düğüm', 'Sıcaklık (°C)', 'Nem (%)'],
      series.map((p) => [fmtDateTime(p.t), p.t, `Node ${node}`, p.temp, p.rh]));
  };

  const last = series[series.length - 1];

  return (
    <section className="panel">
      <div className="panel-head">
        <h2>{title} <small style={{ color: 'var(--text-2)', fontWeight: 500 }}>(Node {node} · son {CHART_WINDOW_MIN} dk)</small></h2>
        <div className="spacer" />
        {last && <b className={`num ${out(last.temp) ? 'bad' : ''}`}>{fmtTemp(last.temp)}</b>}
        <button className="btn small" onClick={exportCsv}>CSV</button>
      </div>
      <div className="chart-box">
        <Line data={data} options={options} />
      </div>
    </section>
  );
}
