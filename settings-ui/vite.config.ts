import { defineConfig } from 'vite';
import react from '@vitejs/plugin-react';

export default defineConfig({
  plugins: [react()],
  base: './',
  build: {
    outDir: 'dist',
    // Keep JS and CSS as external files (loaded from the same folder as
    // index.html). WebView2 + file:// can't execute module scripts
    // delivered via inlined data: URLs.
    assetsInlineLimit: 4096,
  },
  server: {
    port: 5173,
    strictPort: true,
  },
});
