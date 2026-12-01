import { useEffect, useState } from 'react';

/** Belirli aralıkla yenilenen "şimdi" (canlı saat, "2 s önce", canlı süre için) */
export function useNow(intervalMs = 1000): number {
  const [now, setNow] = useState(() => Date.now());
  useEffect(() => {
    const id = setInterval(() => setNow(Date.now()), intervalMs);
    return () => clearInterval(id);
  }, [intervalMs]);
  return now;
}
