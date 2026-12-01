// Bölüm 6: MQTT payload tipleri (gateway ile birebir)

export type NodeId = 1 | 2 | 3 | 4;
export type NodeState = 'ONLINE' | 'OFFLINE';
export type DoorState = 'OPEN' | 'CLOSED';
export type CanBusState = 'OK' | 'WARNING' | 'ERROR_PASSIVE' | 'BUS_OFF';

export type AccessEvent =
  | 'CARD_OK' | 'CARD_DENIED' | 'DOOR_OPEN_AUTH' | 'DOOR_CLOSED'
  | 'GRANT_TIMEOUT' | 'DOOR_OPEN_FORCED' | 'ALARM_ACK';

export type TransportEvent = 'SHOCK' | 'DROP' | 'FLIP' | 'TEMP_HIGH' | 'TEMP_LOW' | 'SENSOR_FAULT';

export interface GatewayStatusMsg {
  online: boolean;
  uptime_s?: number;
  wifi_rssi?: number;
  ts?: number;
}

export interface NodeStatusMsg {
  node: NodeId;
  state: NodeState;
  last_seen?: number;
  flags?: Record<string, boolean>;
}

export interface Node1TelemetryMsg {
  node: 1;
  temp_c: number;
  rh: number;
  seq: number;
  ts: number;
}

export interface Node4TelemetryMsg {
  node: 4;
  temp_c: number;
  rh: number;
  accel_peak_g: number;
  flags: { temp_alarm: boolean; flipped: boolean; imu_fault: boolean; env_fault: boolean };
  seq: number;
  ts: number;
}

export interface AccessMsg {
  node: 2;
  event: AccessEvent;
  uid: string | null;
  user_idx: number | null;
  door: DoorState;
  seq: number;
  ts: number;
}

export interface Node4EventMsg {
  node: 4;
  event: TransportEvent;
  active: boolean;
  severity?: number;
  saturated?: boolean;
  peak_g?: number | null;
  freefall_ms?: number | null;
  est_height_cm?: number | null;
  temp_c?: number | null;
  seq: number;
  ts: number;
}

export interface AlarmMsg {
  node: number;
  code: string;
  active: boolean;
  uid: string | null;
  value: number | null;
  seq: number;
  ts: number;
}

export interface NodeStats {
  rx: number;
  lost: number;
  latency_ms_avg: number;
  latency_ms_max: number;
  rssi?: number;
}

export interface StatsMsg {
  per_node: Partial<Record<'1' | '2' | '4', NodeStats>>;
  can: { bus_state: CanBusState; tx_err: number; rx_err: number };
  ts: number;
}

interface Base { topic: string; receivedAt: number }

export type InboundMessage =
  | (Base & { type: 'gateway_status'; data: GatewayStatusMsg })
  | (Base & { type: 'node_status'; data: NodeStatusMsg })
  | (Base & { type: 'telemetry1'; data: Node1TelemetryMsg })
  | (Base & { type: 'telemetry4'; data: Node4TelemetryMsg })
  | (Base & { type: 'access'; data: AccessMsg })
  | (Base & { type: 'event4'; data: Node4EventMsg })
  | (Base & { type: 'alarm'; data: AlarmMsg })
  | (Base & { type: 'stats'; data: StatsMsg });
