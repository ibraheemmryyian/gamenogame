import { defineConfig } from 'vite';
import { fileURLToPath } from 'node:url';

const root = fileURLToPath(new URL('.', import.meta.url));

// The game server serves both dist/ and client/public, so the (large) public assets are not copied into dist.
export default defineConfig({
  root: fileURLToPath(new URL('./client', import.meta.url)),
  publicDir: fileURLToPath(new URL('./client/public', import.meta.url)),
  server: { fs: { allow: [root] } },
  build: {
    outDir: fileURLToPath(new URL('./dist', import.meta.url)),
    emptyOutDir: true,
    copyPublicDir: false,
    target: 'es2023',
    chunkSizeWarningLimit: 1500,
  },
  worker: { format: 'es' },
});
