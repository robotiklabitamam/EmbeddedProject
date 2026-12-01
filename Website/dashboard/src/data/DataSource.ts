import type { InboundMessage } from '../types';

export type ConnectionState = 'connecting' | 'connected' | 'disconnected' | 'mock';

export interface DataSource {
  start(): void;
  stop(): void;
  onMessage(cb: (msg: InboundMessage) => void): () => void;   // unsubscribe döner
  onConnection(cb: (s: ConnectionState) => void): () => void;
}

/** Abone listesi yönetimi için küçük yardımcı (mock ve mqtt ortak). */
export class Emitter<T> {
  private subs = new Set<(v: T) => void>();
  on(cb: (v: T) => void): () => void {
    this.subs.add(cb);
    return () => { this.subs.delete(cb); };
  }
  emit(v: T) {
    for (const cb of this.subs) {
      try { cb(v); } catch (e) { console.error('[DataSource] abone hatası', e); }
    }
  }
}
