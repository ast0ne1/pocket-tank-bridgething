import tailwindcss from '@tailwindcss/vite';
import react from '@vitejs/plugin-react';
import { resolve } from 'node:path';
import { defineConfig } from 'vite';

export default defineConfig({
  root: resolve(import.meta.dirname, '..'),
  plugins: [react(), tailwindcss()],
  resolve: {
    alias: [{ find: /^@bridgething\/client$/, replacement: resolve(import.meta.dirname, 'fake-client.ts') }],
  },
  cacheDir: resolve(import.meta.dirname, '../node_modules/.vite-preview'),
  server: { port: 5189, strictPort: true },
});
