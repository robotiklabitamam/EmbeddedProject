import { defineConfig } from 'vite';
import react from '@vitejs/plugin-react';

// Sistem internetsiz çalışır: tüm bağımlılıklar dist/ içine paketlenir, CDN yok.
export default defineConfig({
  plugins: [react()],
  base: './',
  server: { host: true, port: 5173 },
  preview: { host: true, port: 4173 },
  build: { outDir: 'dist', sourcemap: false, chunkSizeWarningLimit: 1200 },
});
