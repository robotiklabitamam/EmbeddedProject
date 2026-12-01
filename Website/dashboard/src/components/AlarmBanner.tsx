import { useEffect } from 'react';
import { pendingAlarms, useStore } from '../store/useStore';

export default function AlarmBanner() {
  const alarms = useStore((s) => s.alarms);
  const signal = useStore((s) => s.alarmSignal);
  const acknowledge = useStore((s) => s.acknowledge);
  const report = useStore((s) => s.reportBannerLatency);

  const pending = pendingAlarms(alarms);
  const top = pending[0];

  // Ölçüm: mesajın DataSource'a ulaşması (receivedAt) → banner'ın boyanması (şart: < 200 ms)
  useEffect(() => {
    if (signal.n === 0) return;
    const raf = requestAnimationFrame(() => report(Date.now() - signal.at));
    return () => cancelAnimationFrame(raf);
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [signal.n]);

  if (!top) return null;
  const nodeLabel = top.node === 3 ? 'Gateway' : `Node ${top.node}`;

  return (
    <div className={`banner ${top.level}`} role="alert">
      <span>🚨</span>
      <span className="grow">
        {nodeLabel} · {top.text}
        {top.count > 1 && ` ×${top.count}`}
        {pending.length > 1 && <span className="more"> &nbsp;+{pending.length - 1} alarm daha</span>}
      </span>
      <button className="btn" onClick={() => acknowledge(top.id)}>Onayla</button>
    </div>
  );
}
