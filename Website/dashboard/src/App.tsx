import { useEffect, useMemo, useState } from 'react';
import { CONFIG } from './config';
import type { DataSource } from './data/DataSource';
import { MockDataSource } from './data/MockDataSource';
import { MqttDataSource } from './data/MqttDataSource';
import { pendingAlarms, useStore } from './store/useStore';
import { beep } from './utils/sound';
import Header from './components/Header';
import AlarmBanner from './components/AlarmBanner';
import NodeCards from './components/NodeCard';
import TempChart from './components/TempChart';
import AlarmList from './components/AlarmList';
import AccessLog from './components/AccessLog';
import TransportEvents from './components/TransportEvents';
import NetStats from './components/NetStats';
import DemoPanel from './components/DemoPanel';

export type Theme = 'light' | 'dark';

function readTheme(): Theme {
  try { return localStorage.getItem('medchain.theme') === 'dark' ? 'dark' : 'light'; } catch { return 'light'; }
}

function faviconHref(color: string) {
  const svg = `<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 32 32"><circle cx="16" cy="16" r="14" fill="${color}"/><path d="M13 8h6v5h5v6h-5v5h-6v-5H8v-6h5z" fill="#fff"/></svg>`;
  return 'data:image/svg+xml,' + encodeURIComponent(svg);
}

/** Yeni alarm → ses; onay bekleyen alarm → sekme başlığı + (arka plandaysa) kırmızı favicon */
function useAlarmSideEffects() {
  const signal = useStore((s) => s.alarmSignal);
  const pending = useStore((s) => pendingAlarms(s.alarms).length);
  const [hidden, setHidden] = useState(() => document.hidden);

  useEffect(() => {
    if (signal.n === 0) return;
    beep(signal.level === 'critical' ? 3 : 1, signal.level === 'critical' ? 880 : 660);
  }, [signal]);

  useEffect(() => {
    const onVis = () => setHidden(document.hidden);
    document.addEventListener('visibilitychange', onVis);
    return () => document.removeEventListener('visibilitychange', onVis);
  }, []);

  useEffect(() => {
    document.title = pending > 0 ? '(!) MedChain' : 'MedChain';
    const link = document.getElementById('favicon') as HTMLLinkElement | null;
    if (link) link.href = faviconHref(pending > 0 && hidden ? '#d0191f' : '#158a3e');
  }, [pending, hidden]);
}

export default function App() {
  const source: DataSource = useMemo(
    () => (CONFIG.DATA_SOURCE === 'mock' ? new MockDataSource() : new MqttDataSource()),
    [],
  );
  const [theme, setTheme] = useState<Theme>(readTheme);

  useEffect(() => {
    document.documentElement.dataset.theme = theme;
    try { localStorage.setItem('medchain.theme', theme); } catch { /* yok say */ }
  }, [theme]);

  useEffect(() => {
    const st = useStore.getState();
    const offMsg = source.onMessage((m) => useStore.getState().ingest(m));
    const offConn = source.onConnection((c) => st.setConnection(c));
    source.start();
    const tick = setInterval(() => useStore.getState().tick(Date.now()), 250);
    return () => { offMsg(); offConn(); source.stop(); clearInterval(tick); };
  }, [source]);

  useAlarmSideEffects();

  return (
    <div className="app">
      <Header theme={theme} onToggleTheme={() => setTheme((t) => (t === 'light' ? 'dark' : 'light'))} />
      <AlarmBanner />
      <NodeCards />
      <div className="grid2">
        <TempChart node={1} title="Dolap sıcaklığı" theme={theme} />
        <TempChart node={4} title="Taşıma kutusu sıcaklığı" theme={theme} />
      </div>
      <div className="grid2">
        <AlarmList />
        <AccessLog />
      </div>
      <div className="grid2">
        <TransportEvents />
        <NetStats />
      </div>
      {source instanceof MockDataSource && <DemoPanel mock={source} />}
    </div>
  );
}
