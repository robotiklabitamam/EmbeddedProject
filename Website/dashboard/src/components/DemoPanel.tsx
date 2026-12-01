// Sadece mock modda görünür. Senaryolar şartnamedeki kabul testlerine karşılık gelir (bölüm 10.2).
import { useEffect, useState } from 'react';
import { SCENARIOS, type MockDataSource, type ScenarioId } from '../data/MockDataSource';
import { useStore } from '../store/useStore';

export default function DemoPanel({ mock }: { mock: MockDataSource }) {
  const [open, setOpen] = useState(false);
  const [running, setRunning] = useState<ScenarioId[]>([]);
  const [speed, setSpeed] = useState<1 | 5>(mock.speed);
  const bannerLatency = useStore((s) => s.bannerLatencyMs);

  useEffect(() => mock.onRunning(setRunning), [mock]);

  const changeSpeed = (s: 1 | 5) => { mock.setSpeed(s); setSpeed(s); };
  const reset = () => { useStore.getState().reset(); mock.reset(); };

  return (
    <>
      <button className="btn primary demo-toggle" onClick={() => setOpen((o) => !o)}>
        🎬 Demo {running.length > 0 && `(${running.length})`}
      </button>
      {open && (
        <div className="demo">
          <div className="panel-head">
            <h3>Demo paneli</h3>
            <div className="spacer" />
            <div className="tabs">
              <button className={speed === 1 ? 'on' : ''} onClick={() => changeSpeed(1)}>Hız ×1</button>
              <button className={speed === 5 ? 'on' : ''} onClick={() => changeSpeed(5)}>×5</button>
            </div>
          </div>
          <div className="grid">
            {SCENARIOS.map((s) => {
              const isRunning = running.includes(s.id);
              return (
                <button
                  key={s.id}
                  className={`btn ${isRunning ? 'running' : ''}`}
                  onClick={() => mock.run(s.id)}
                  disabled={isRunning}
                  style={s.id === 'full' ? { gridColumn: '1 / -1', fontWeight: 800 } : undefined}
                >
                  <span>{s.label}</span>
                  <small>{isRunning ? 'çalışıyor…' : s.test}</small>
                </button>
              );
            })}
          </div>
          <button className="btn" onClick={reset}>↺ Sıfırla (bellek, alarmlar, kayıtlar)</button>
          <div className="meta">
            <span>Seed: <b>{mock.seed}</b> (URL'de <code>?seed=42</code> ile değiştir)</span>
            <span>Son alarm → banner gecikmesi: <b>{bannerLatency !== null ? `${bannerLatency} ms` : '–'}</b> (şart: &lt; 200 ms)</span>
          </div>
        </div>
      )}
    </>
  );
}
