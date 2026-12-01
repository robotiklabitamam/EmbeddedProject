// Web Audio ile alarm sesi. Tarayıcı, kullanıcı etkileşimi olmadan ses çalmaya izin vermez:
// enable() bir tıklama içinden çağrılmalıdır.

let ctx: AudioContext | null = null;

export function isSoundEnabled() {
  return ctx !== null && ctx.state === 'running';
}

export async function enableSound(): Promise<boolean> {
  try {
    const AC = window.AudioContext ?? (window as unknown as { webkitAudioContext?: typeof AudioContext }).webkitAudioContext;
    if (!AC) return false;
    if (!ctx) ctx = new AC();
    if (ctx.state !== 'running') await ctx.resume();
    beep(1, 660);
    return ctx.state === 'running';
  } catch {
    return false;
  }
}

export function disableSound() {
  if (ctx) { void ctx.close(); ctx = null; }
}

/** count adet bip: kritik 3, uyarı 1 */
export function beep(count: number, freq = 880) {
  if (!ctx || ctx.state !== 'running') return;
  const t0 = ctx.currentTime + 0.02;
  for (let i = 0; i < count; i++) {
    const start = t0 + i * 0.32;
    const osc = ctx.createOscillator();
    const gain = ctx.createGain();
    osc.type = 'square';
    osc.frequency.value = freq;
    gain.gain.setValueAtTime(0, start);
    gain.gain.linearRampToValueAtTime(0.18, start + 0.01);
    gain.gain.setValueAtTime(0.18, start + 0.18);
    gain.gain.linearRampToValueAtTime(0, start + 0.22);
    osc.connect(gain).connect(ctx.destination);
    osc.start(start);
    osc.stop(start + 0.25);
  }
}
