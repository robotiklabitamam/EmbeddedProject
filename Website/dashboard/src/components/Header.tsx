import { useState } from 'react';
import { CONNECTION_TEXT } from '../catalog';
import { isAlarmOpen, useStore } from '../store/useStore';
import { disableSound, enableSound } from '../utils/sound';
import { fmtTime } from '../utils/format';
import { useNow } from '../utils/useNow';
import type { Theme } from '../App';

export default function Header({ theme, onToggleTheme }: { theme: Theme; onToggleTheme: () => void }) {
  const now = useNow(1000);
  const connection = useStore((s) => s.connection);
  const openCount = useStore((s) => s.alarms.filter(isAlarmOpen).length);
  const [sound, setSound] = useState(false);
  const conn = CONNECTION_TEXT[connection];

  const toggleSound = async () => {
    if (sound) { disableSound(); setSound(false); return; }
    setSound(await enableSound());
  };

  return (
    <header className="header">
      <h1>MedChain <span>· Soğuk Zincir İzleme</span></h1>
      <span className={`badge lv-${conn.level}`} title="Veri kaynağı bağlantısı">
        <span className="dot" />{conn.text}
      </span>
      <div className="spacer" />
      <a href="#alarmlar" className={`badge ${openCount > 0 ? 'lv-critical' : 'lv-muted'}`} style={{ textDecoration: 'none' }} title="Aktif alarm sayısı">
        🔔 {openCount}
      </a>
      <button className="btn" onClick={toggleSound} title="Alarm sesi">
        {sound ? '🔊' : '🔇 Sesi etkinleştir'}
      </button>
      <button className="btn" onClick={onToggleTheme} title="Tema">
        {theme === 'light' ? '🌙' : '☀️'}
      </button>
      <span className="clock num">{fmtTime(now)}</span>
    </header>
  );
}
