// HUSH server: static files (or Vite with --dev), WebSocket /ws, a 20 Hz loop, /health, /info and saving.
//   Settings: hush.config.json (see docs/hosting.md), overridden by PORT  SAVE_DIR  SEED  HUSH_NAME  HUSH_PASSWORD ...   flags: --dev  --fresh
import http from 'node:http'; import fs from 'node:fs'; import fsp from 'node:fs/promises'; import os from 'node:os'; import path from 'node:path'; import zlib from 'node:zlib';
import { fileURLToPath, pathToFileURL } from 'node:url'; import { promisify } from 'node:util';
import { N, TICK_HZ, WORLD_SEED } from '../shared/constants.js';
import { Sim } from './game/sim.js'; import { Net } from './game/net.js'; import { Store } from './game/persist.js'; import { log, warn, errText } from './game/util.js';
import { loadConfig, DEFAULTS } from './hosting/config.js'; import { serverInfo } from './hosting/info.js'; import { Announcer } from './hosting/announce.js';

const ROOT = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..'), AUTOSAVE_S = 60;
const MIME = { '.html': 'text/html; charset=utf-8', '.js': 'text/javascript; charset=utf-8', '.mjs': 'text/javascript; charset=utf-8', '.css': 'text/css; charset=utf-8', '.json': 'application/json; charset=utf-8', '.map': 'application/json; charset=utf-8', '.svg': 'image/svg+xml', '.txt': 'text/plain; charset=utf-8', '.png': 'image/png', '.jpg': 'image/jpeg', '.jpeg': 'image/jpeg', '.webp': 'image/webp', '.avif': 'image/avif', '.ico': 'image/x-icon', '.ktx2': 'image/ktx2', '.glb': 'model/gltf-binary', '.gltf': 'model/gltf+json', '.hdr': 'application/octet-stream', '.exr': 'application/octet-stream', '.bin': 'application/octet-stream', '.wasm': 'application/wasm', '.mp3': 'audio/mpeg', '.ogg': 'audio/ogg', '.wav': 'audio/wav', '.woff2': 'font/woff2', '.woff': 'font/woff', '.ttf': 'font/ttf' };
const TEXT = /^(text\/|application\/json|image\/svg|model\/gltf\+json)/, brotli = promisify(zlib.brotliCompress), gzip = promisify(zlib.gzip);

function staticHandler(roots) {
  const packed = new Map();
  return async (req, res) => {
    if (req.method !== 'GET' && req.method !== 'HEAD') { res.writeHead(405).end(); return; } let rel; try { rel = decodeURIComponent(new URL(req.url, 'http://x').pathname); } catch { res.writeHead(400).end('bad url'); return; } if (rel.endsWith('/')) rel += 'index.html'; if (rel.includes('\0')) { res.writeHead(400).end('bad url'); return; }
    let file = null, st = null; for (const r of roots) { const f = path.resolve(r, '.' + rel); if (!f.startsWith(r + path.sep)) continue; const s = await fsp.stat(f).catch(e => { if (e.code === 'ENOENT' || e.code === 'ENOTDIR') return null; throw e; }); if (s && s.isFile()) { file = f; st = s; break; } }
    if (!file) { const none = rel === '/index.html'; res.writeHead(none ? 503 : 404, { 'content-type': 'text/plain; charset=utf-8' }).end(none ? 'The client is not built yet. Run: npm run build  (or start with --dev)' : 'not found'); return; }
    const type = MIME[path.extname(file).toLowerCase()] || 'application/octet-stream', etag = `"${st.size.toString(36)}-${Math.round(st.mtimeMs).toString(36)}"`, hashed = /^\/assets\/.*-[\w-]{8,}\.\w+$/.test(rel), head = { 'content-type': type, etag, 'cache-control': hashed ? 'public, max-age=31536000, immutable' : 'no-cache', 'x-content-type-options': 'nosniff' };
    if (req.headers['if-none-match'] === etag) { res.writeHead(304, head).end(); return; } const acc = String(req.headers['accept-encoding'] || ''), enc = TEXT.test(type) && st.size > 1024 && st.size < 16e6 ? (/\bbr\b/.test(acc) ? 'br' : /\bgzip\b/.test(acc) ? 'gzip' : null) : null;
    if (enc) { const k = `${file}|${etag}|${enc}`; if (!packed.has(k)) { const raw = await fsp.readFile(file); packed.set(k, enc === 'br' ? await brotli(raw, { params: { [zlib.constants.BROTLI_PARAM_QUALITY]: 5 } }) : await gzip(raw)); if (packed.size > 200) packed.delete(packed.keys().next().value); } const b = packed.get(k); res.writeHead(200, { ...head, 'content-encoding': enc, vary: 'accept-encoding', 'content-length': b.length }); res.end(req.method === 'HEAD' ? undefined : b); return; }
    res.writeHead(200, { ...head, 'content-length': st.size }); if (req.method === 'HEAD') { res.end(); return; } const s = fs.createReadStream(file); s.on('error', e => { warn('http', `${rel}: ${e.message}`); res.destroy(); }); res.on('close', () => s.destroy()); s.pipe(res);
  };
}

/** host: settings from hush.config.json (name, motd, maxPlayers, password, public, registry); port, saveDir and seed come as their own options */
export async function startServer({ port = 3000, saveDir = path.join(ROOT, 'save'), seed, fresh = false, dev = false, Horde, host = {}, fetch } = {}) {
  const cfg = { ...DEFAULTS, maxPlayers: 0, ...host, port }; // no player cap unless the host set one
  if (!Horde) ({ Horde } = await import('./sim/horde.js')); const store = new Store(saveDir); if (fresh) { const to = store.archive(); if (to) log('save', `old world kept as ${to}`); }
  let data = store.load(); if (data && (data.size ?? 1536) !== N) { log('save', `the map is now ${N} m a side, so the old world is kept as ${store.archive()} and a new one starts`); data = null; }
  const t0 = performance.now(), net = new Net(), sim = new Sim({ seed: seed ?? (data ? data.seed : WORLD_SEED), Horde, out: net.out, data, clock: () => performance.now() / 1000 }); net.attach(sim); net.dev = dev; if (cfg.password || cfg.maxPlayers) net.gate = { password: cfg.password, maxPlayers: cfg.maxPlayers };
  log('sim', `${data ? 'world restored' : 'new world'} seed ${sim.seed} in ${Math.round(performance.now() - t0)} ms: ${sim.horde.alive} dead walking, ${sim.people.npcs.size} people alive, day ${sim.day}`);
  const ring = new Float64Array(TICK_HZ * 60); let ticks = 0, late = 0, tickErrors = 0, streak = 0, stopped = false, timer = null, lastSave = null;
  const health = () => { const n = Math.min(ticks, ring.length), a = Float64Array.from(ring.subarray(0, n)).sort(), h = sim.horde.stats(); return { ok: !stopped, tick: { avg: n ? +(a.reduce((s, v) => s + v, 0) / n).toFixed(2) : 0, p99: n ? +a[Math.min(n - 1, Math.floor(n * .99))].toFixed(2) : 0, max: n ? +a[n - 1].toFixed(2) : 0, count: ticks, late, errors: tickErrors }, alive: h.alive, awake: h.awake, horde: h, players: sim.players.onlineCount(), npcs: sim.people.npcs.size, structs: sim.structs.all.size, day: sim.day, hour: +sim.hour.toFixed(2), net: net.stats, lastSave, uptime: Math.round(process.uptime()), rssMb: Math.round(process.memoryUsage().rss / 1048576) }; };
  const server = http.createServer(); let vite = null;
  if (dev) { const { createServer } = await import('vite'), cfg = ['vite.config.js', 'vite.config.mjs'].map(f => path.join(ROOT, f)).find(f => fs.existsSync(f)); vite = await createServer({ configFile: cfg || false, root: path.join(ROOT, 'client'), appType: 'spa', server: { middlewareMode: true, hmr: { server }, fs: { allow: [ROOT] } } }); }
  const files = staticHandler([path.join(ROOT, 'dist'), path.join(ROOT, 'client', 'public')]);
  server.on('request', (req, res) => { if (req.url === '/info' && (req.method === 'GET' || req.method === 'HEAD')) { res.writeHead(200, { 'content-type': 'application/json', 'cache-control': 'no-store', 'access-control-allow-origin': '*' }).end(req.method === 'HEAD' ? undefined : JSON.stringify(serverInfo(sim, cfg))); return; } if (req.url === '/health') { res.writeHead(200, { 'content-type': 'application/json', 'cache-control': 'no-store' }).end(JSON.stringify(health())); return; } if (vite) { vite.middlewares(req, res); return; } files(req, res).catch(e => { warn('http', `${req.url}: ${errText(e)}`); if (!res.headersSent) res.writeHead(500); res.end(); }); });
  server.on('upgrade', (req, sock, head) => { const p = String(req.url).split('?')[0]; if (p === '/ws') net.wss.handleUpgrade(req, sock, head, ws => net.wss.emit('connection', ws, req)); else if (!vite) sock.destroy(); });
  await new Promise((ok, no) => { server.once('error', no); server.listen(port, '0.0.0.0', () => { server.off('error', no); ok(); }); }); server.on('error', e => warn('http', e.message));

  const dt = 1 / TICK_HZ, ms = 1000 / TICK_HZ; let next = performance.now() + ms;
  const step = () => {
    if (stopped) return; let now = performance.now(), n = 0;
    while (now >= next && n < 4) { const a = performance.now(); try { sim.tick(dt); net.tick(dt); streak = 0; } catch (e) { tickErrors++; streak++; if (streak <= 3) warn('sim', `tick failed: ${errText(e)}`); if (streak >= 100) { warn('sim', 'the simulation keeps failing; stopping without saving, the last good save is untouched'); process.exit(1); } } ring[ticks++ % ring.length] = performance.now() - a; next += ms; n++; now = performance.now(); }
    if (now - next > 250) { late++; if (late <= 3 || late % 50 === 0) warn('sim', `behind by ${Math.round(now - next)} ms, skipping ahead (${late})`); next = now + ms; } timer = setTimeout(step, Math.max(0, next - performance.now()));
  }; timer = setTimeout(step, ms);
  const save = async why => { const a = performance.now(), d = sim.serialize(), p = store.save(d), stall = performance.now() - a, bytes = await p; lastSave = { at: new Date().toISOString(), bytes, stallMs: Math.round(stall) }; log('save', `${why}: ${Math.round(bytes / 1024)} KB, blocked ${Math.round(stall)} ms`); };
  const listing = cfg.public && cfg.registry ? new Announcer({ registry: cfg.registry, port: server.address().port, fetch }).start() : null;
  const auto = setInterval(() => save('autosave').catch(e => warn('save', `AUTOSAVE FAILED: ${errText(e)}`)), AUTOSAVE_S * 1000);
  let closing = null; const close = ({ keep = true } = {}) => closing || (closing = (async () => { stopped = true; clearTimeout(timer); clearInterval(auto); await listing?.stop(); if (keep) await save('shutdown'); net.close(); if (vite) await vite.close(); await new Promise(r => { server.close(r); server.closeAllConnections(); }); })());
  return { sim, net, server, health, save, close, listing, cfg, port: server.address().port };
}

if (process.argv[1] && import.meta.url === pathToFileURL(path.resolve(process.argv[1])).href) {
  try {
    const file = process.env.HUSH_CONFIG ? path.resolve(process.env.HUSH_CONFIG) : path.join(ROOT, 'hush.config.json'), cfg = loadConfig({ file }), saveDir = cfg.saveDir ? path.resolve(ROOT, cfg.saveDir) : path.join(ROOT, 'save');
    if (fs.existsSync(file)) log('http', `settings from ${file}`);
    const S = await startServer({ port: cfg.port, seed: cfg.seed ?? undefined, saveDir, host: cfg, fresh: process.argv.includes('--fresh'), dev: process.argv.includes('--dev') });
    log('http', `"${cfg.name}" is running: http://localhost:${S.port}  (up to ${cfg.maxPlayers} players${cfg.password ? ', password needed' : ''})`); for (const l of Object.values(os.networkInterfaces()).flat()) if (l && l.family === 'IPv4' && !l.internal) log('http', `friends on your network: http://${l.address}:${S.port}`);
    log('http', `friends elsewhere: forward TCP port ${S.port} on your router to this PC, then share http://<your public IP>:${S.port}  (docs/hosting.md)`); if (process.send) process.send({ ready: S.port });
    const stop = why => { log('sim', `${why}: saving and closing`); S.close().then(() => process.exit(0), e => { warn('save', `SAVE FAILED ON EXIT: ${errText(e)}`); process.exit(1); }); };
    for (const s of ['SIGINT', 'SIGTERM', 'SIGBREAK', 'SIGHUP']) process.on(s, () => stop(s)); process.on('message', m => { if (m === 'shutdown') stop('shutdown'); });
  } catch (e) { warn('sim', `cannot start: ${e.code === 'EADDRINUSE' ? `port ${e.port} is already in use. Is another server running? Close it, or set "port" in hush.config.json.` : errText(e)}`); process.exit(1); }
}
