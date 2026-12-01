import type { ReactNode } from 'react';
import { CAN_BUS_TEXT, CONNECTION_TEXT, DOOR_TEXT, NODE_NAMES, accessEventInfo, transportEventInfo } from '../catalog';
import { CONFIG } from '../config';
import { useStore, type EffectiveState } from '../store/useStore';
import { fmtAgo, fmtRh, fmtTemp, fmtTime, fmtUptime, isOutOfRange } from '../utils/format';
import { useNow } from '../utils/useNow';

const STATE_UI: Record<EffectiveState, { text: string; cls: string }> = {
  ONLINE: { text: 'ONLINE', cls: 'lv-ok' },
  OFFLINE: { text: 'OFFLINE', cls: 'lv-critical' },
  UNKNOWN: { text: 'Bilinmiyor', cls: 'lv-muted' },
};

interface CardProps {
  title: string;
  subtitle: string;
  state: EffectiveState;
  lastSeen: number | null;
  children: ReactNode;
}

function Card({ title, subtitle, state, lastSeen, children }: CardProps) {
  const ui = STATE_UI[state];
  return (
    <div className={`card ${state === 'OFFLINE' ? 'offline' : state === 'UNKNOWN' ? 'unknown' : ''}`}>
      <div className="title"><b>{title}</b><small>{subtitle}</small></div>
      <div><span className={`badge ${ui.cls}`}><span className="dot" />{ui.text}</span></div>
      {children}
      {state === 'OFFLINE' && (
        <div className="row"><span>Son görülme</span><b className="num">{lastSeen ? fmtTime(lastSeen) : '–'}</b></div>
      )}
    </div>
  );
}

const Row = ({ k, v, cls }: { k: string; v: ReactNode; cls?: string }) => (
  <div className="row"><span>{k}</span><b className={`num ${cls ?? ''}`}>{v}</b></div>
);

export default function NodeCards() {
  const now = useNow(1000);
  const nodes = useStore((s) => s.nodes);
  const n1 = useStore((s) => s.n1);
  const n4 = useStore((s) => s.n4);
  const door = useStore((s) => s.door);
  const lastAccess = useStore((s) => s.access[0]);
  const lastTransport = useStore((s) => s.transport[0]);
  const gateway = useStore((s) => s.gateway);
  const stats = useStore((s) => s.stats);
  const connection = useStore((s) => s.connection);

  const { TEMP_MIN_C: lo, TEMP_MAX_C: hi } = CONFIG;
  const conn = CONNECTION_TEXT[connection];
  const uptime = gateway.uptime_s !== null && gateway.uptimeAt !== null && nodes[3].effective === 'ONLINE'
    ? gateway.uptime_s + (now - gateway.uptimeAt) / 1000 : null;
  const can = stats ? CAN_BUS_TEXT[stats.can.bus_state] : null;
  const userName = (idx: number | null) => (idx === null ? '–' : CONFIG.USERS[idx] ?? `#${idx}`);

  return (
    <div className="cards">
      <Card title="Node 1" subtitle={NODE_NAMES[1]} state={nodes[1].effective} lastSeen={nodes[1].lastSeen}>
        <div className={`big num ${isOutOfRange(n1?.temp, lo, hi) && nodes[1].effective === 'ONLINE' ? 'bad' : ''}`}>
          {fmtTemp(n1?.temp)}
        </div>
        <Row k="Nem" v={fmtRh(n1?.rh)} />
        <Row k="Güncelleme" v={n1 ? fmtAgo(n1.receivedAt, now) : '–'} />
      </Card>

      <Card title="Node 2" subtitle={NODE_NAMES[2]} state={nodes[2].effective} lastSeen={nodes[2].lastSeen}>
        <div className={`big ${door === 'OPEN' ? 'warn' : ''}`}>Kapı: {door ? DOOR_TEXT[door] : '–'}</div>
        <Row
          k="Son erişim"
          v={lastAccess ? `${userName(lastAccess.user_idx)} · ${fmtTime(lastAccess.receivedAt)}` : '–'}
        />
        <Row k="Son olay" v={lastAccess ? `${accessEventInfo(lastAccess.event).icon} ${accessEventInfo(lastAccess.event).text}` : '–'} />
        <Row
          k="RFID"
          v={nodes[2].flags.rfid_fault ? 'HATA' : nodes[2].reported ? 'OK' : '–'}
          cls={nodes[2].flags.rfid_fault ? 'bad' : ''}
        />
      </Card>

      <Card title="Node 3" subtitle={NODE_NAMES[3]} state={nodes[3].effective} lastSeen={nodes[3].lastSeen}>
        <div className="big num">{gateway.wifi_rssi !== null ? `${gateway.wifi_rssi} dBm` : "–"} <small style={{ fontSize: 13, fontWeight: 500, color: "var(--text-2)" }}>Wi-Fi RSSI</small></div>
        <Row k="Uptime" v={uptime !== null ? fmtUptime(uptime) : '–'} />
        <Row
          k="CAN bus"
          v={can ? can.text : '–'}
          cls={can?.level === 'critical' ? 'bad' : can?.level === 'warning' ? 'warn' : ''}
        />
      </Card>

      <Card title="Node 4" subtitle={NODE_NAMES[4]} state={nodes[4].effective} lastSeen={nodes[4].lastSeen}>
        <div className={`big num ${isOutOfRange(n4?.temp, lo, hi) && nodes[4].effective === 'ONLINE' ? 'bad' : ''}`}>
          {fmtTemp(n4?.temp)}
        </div>
        <Row k="Nem" v={fmtRh(n4?.rh)} />
        <Row k="Yön" v={n4 ? (n4.flipped ? 'TERS' : 'Düz') : '–'} cls={n4?.flipped ? 'bad' : ''} />
        <Row
          k="Son olay"
          v={lastTransport
            ? `${transportEventInfo(lastTransport.event, lastTransport.active).icon} ${transportEventInfo(lastTransport.event, lastTransport.active).text} · ${fmtTime(lastTransport.receivedAt)}`
            : '–'}
        />
      </Card>

      <div className="card">
        <div className="title"><b>Raspberry Pi</b><small>Broker</small></div>
        <div><span className={`badge lv-${conn.level}`}><span className="dot" />{conn.text}</span></div>
        <Row k="Kaynak" v={CONFIG.DATA_SOURCE === 'mock' ? 'Sahte veri (mock)' : 'MQTT / WebSocket'} />
        <Row k="Adres" v={CONFIG.DATA_SOURCE === 'mock' ? '–' : CONFIG.MQTT_URL} />
      </div>
    </div>
  );
}
