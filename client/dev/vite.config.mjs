import { defineConfig } from 'vite'; import { fileURLToPath } from 'node:url';
const u = p => fileURLToPath(new URL(p, import.meta.url));
export default defineConfig({ root: u('..'), publicDir: u('../public'), cacheDir: u('../../node_modules/.vite-render'), server: { port: 3210, strictPort: true, host: '127.0.0.1', fs: { allow: [u('../..')] }, watch: { ignored: ['**/node_modules/**'] }, hmr: false } });
