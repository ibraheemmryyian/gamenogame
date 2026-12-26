// HUSH server list: game servers announce themselves here, players read the list. Tiny, in memory, no accounts.
//   node server/registry.js        REGISTRY_PORT=3100  TRUST_PROXY=1 (behind Fly, Render, nginx...)  ALLOW_PRIVATE=1 (LAN testing)
// A server is listed only after this list has opened its /info from outside, at the address the announcement came from.
// It drops off 90 seconds after its last announcement. Nobody can list an address other than their own.
import http from 'node:http'; import net from 'node:net'; import path from 'node:path'; import { pathToFileURL } from 'node:url';
import { log, warn, errText } from './game/util.js';

const clean = (s, n) => String(s ?? '').replace(/[\u0000-\u001f\u007f]/g, '').trim().slice(0, n);
const int = (v, a, b) => Number.isInteger(v) && v >= a && v <= b;

/** 1.2.3.4 or 2001:db8::1, with IPv4 written plainly even when the socket reports it as ::ffff:1.2.3.4 */
export function plainIp(ip) { ip = String(ip || '').trim(); const m = /^::ffff:(\d+\.\d+\.\d+\.\d+)$/i.exec(ip); return m ? m[1] : ip; }
/** addresses that only mean something inside a home, an office, or this machine */
export function isPrivate(ip) {
  ip = plainIp(ip); const v = net.isIP(ip); if (!v) return true;
  if (v === 4) { const [a, b] = ip.split('.').map(Number); return a === 10 || a === 127 || a === 0 || (a === 169 && b === 254) || (a === 172 && b >= 16 && b <= 31) || (a === 192 && b === 168) || (a === 100 && b >= 64 && b <= 127) || a >= 224; }
  const s = ip.toLowerCase(); return s === '::1' || s === '::' || /^f[cd]/.test(s) || /^fe[89ab]/.test(s) || /^ff/.test(s);
}
export const hostPort = (ip, port) => `${net.isIP(ip) === 6 ? `[${ip}]` : ip}:${port}`;

/** opens http://address/info and keeps only the fields a list shows */
export async function probe(address, { timeoutMs = 4000, fetch = globalThis.fetch } = {}) {
  const r = await fetch(`http://${address}/info`, { redirect: 'manual', signal: AbortSignal.timeout(timeoutMs) });
  if (!r.ok) throw new Error(`answered ${r.status}`); const text = await r.text(); if (text.length > 8192) throw new Error('answer too long');
  const i = JSON.parse(text); if (!i || i.game !== 'hush') throw new Error('that port is not a HUSH server');
  return { name: clean(i.name, 40) || 'HUSH server', motd: clean(i.motd, 200), players: int(i.players, 0, 1000) ? i.players : 0, maxPlayers: int(i.maxPlayers, 1, 1000) ? i.maxPlayers : 0, locked: !!i.locked, protocol: int(i.protocol, 0, 1e6) ? i.protocol : 0, version: clean(i.version, 20), day: int(i.day, 0, 1e7) ? i.day : 0 };
}

export class Registry {
  constructor({ allowPrivate = false, ttlS = 90, maxPerIp = 5, minGapS = 10, check = probe, now = () => Date.now() / 1000 } = {}) { Object.assign(this, { allowPrivate, ttlS, maxPerIp, minGapS, check, now }); this.list = new Map(); }
  sweep() { const t = this.now(); for (const [k, e] of this.list) if (t - e.seen > this.ttlS) this.list.delete(k); }
  servers() { this.sweep(); return [...this.list.values()].map(({ ip, seen, checked, ...e }) => ({ ...e, seenS: Math.round(this.now() - seen) })).sort((a, b) => b.players - a.players || a.name.localeCompare(b.name)); }
  /** -> {listed, address?, why?} */
  async announce(ipRaw, body) {
    const ip = plainIp(ipRaw); if (!body || !int(body.port, 1, 65535)) return { listed: false, why: 'the announcement needs a port number' };
    if (!this.allowPrivate && isPrivate(ip)) return { listed: false, why: `the announcement came from ${ip}, a private network address. The list only shows servers that people on the internet can reach.` };
    const address = hostPort(ip, body.port), k = address, t = this.now(), had = this.list.get(k);
    if (had && t - had.checked < this.minGapS) { had.seen = t; return { listed: true, address }; }
    if (!had && [...this.list.values()].filter(e => e.ip === ip).length >= this.maxPerIp) return { listed: false, why: `at most ${this.maxPerIp} servers per address` };
    let info; try { info = await this.check(address); } catch (e) { this.list.delete(k); return { listed: false, why: `the list could not open http://${address}/info from the internet (${e.cause?.code || e.message}). Forward TCP port ${body.port} on your router to this PC, and allow it through the firewall.` }; }
    this.list.set(k, { address, ...info, ip, seen: t, checked: t }); if (!had) log('list', `listed ${address} "${info.name}"`); return { listed: true, address };
  }
  leave(ipRaw, body) { if (body && int(body.port, 1, 65535)) this.list.delete(hostPort(plainIp(ipRaw), body.port)); }
}

const PAGE = `<!doctype html><html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1"><title>HUSH servers</title>
<style>body{background:#1b1e18;color:#e4e4d6;font:16px/1.5 system-ui,sans-serif;margin:0;padding:2rem}main{max-width:52rem;margin:auto}h1{font-weight:600;letter-spacing:.04em}table{width:100%;border-collapse:collapse}td,th{text-align:left;padding:.55rem .5rem;border-bottom:1px solid #3a3d33}th{color:#a9aa9a;font-weight:500}a{color:#e4e4d6}.dim{color:#a9aa9a}.go{border:1px solid #e4e4d6;padding:.2rem .8rem;text-decoration:none}</style></head>
<body><main><h1>HUSH servers</h1><p class="dim">Servers that are running now. Open one to play in your browser. To join from the Windows game, copy its address.</p>
<table><thead><tr><th>Server</th><th>Players</th><th>Address</th><th></th></tr></thead><tbody id="rows"><tr><td colspan="4" class="dim">Loading</td></tr></tbody></table></main>
<script>
const rows = document.getElementById('rows'), td = (t, c) => { const e = document.createElement('td'); e.textContent = t; if (c) e.className = c; return e; };
async function load() {
  try { const { servers } = await (await fetch('/api/servers', { cache: 'no-store' })).json(); rows.replaceChildren();
    if (!servers.length) { const r = document.createElement('tr'); r.append(td('No servers are listed right now.', 'dim')); r.firstChild.colSpan = 4; rows.append(r); }
    for (const s of servers) { const r = document.createElement('tr'), name = td(s.name + (s.locked ? '  (password)' : '')); if (s.motd) { const m = document.createElement('div'); m.className = 'dim'; m.textContent = s.motd; name.append(m); }
      const go = document.createElement('td'), a = document.createElement('a'); a.className = 'go'; a.href = 'http://' + s.address + '/'; a.textContent = 'Play'; go.append(a);
      r.append(name, td(s.players + ' / ' + s.maxPlayers), td(s.address, 'dim'), go); rows.append(r); }
  } catch (e) { rows.replaceChildren(); const r = document.createElement('tr'); r.append(td('The list could not be loaded: ' + e.message, 'dim')); rows.append(r); }
}
load(); setInterval(load, 15000);
</script></body></html>`;

export async function startRegistry({ port = 3100, trustProxy = false, ...opts } = {}) {
  const reg = new Registry(opts), sweep = setInterval(() => reg.sweep(), 15000); sweep.unref();
  const ipOf = req => { if (trustProxy) { const f = String(req.headers['x-forwarded-for'] || '').split(',').map(s => s.trim()).filter(Boolean); if (f.length) return f[f.length - 1]; } return req.socket.remoteAddress; }; // the right-most entry is the one our own proxy added
  const send = (res, code, body, type = 'application/json; charset=utf-8') => res.writeHead(code, { 'content-type': type, 'cache-control': 'no-store', 'access-control-allow-origin': '*', 'x-content-type-options': 'nosniff' }).end(typeof body === 'string' ? body : JSON.stringify(body));
  const readJson = req => new Promise((ok, no) => { let s = '', n = 0; req.setEncoding('utf8'); req.on('data', d => { n += d.length; if (n <= 1024) s += d; else if (n > 65536) req.destroy(); }); req.on('end', () => { if (n > 1024) return no(new Error('too large')); try { ok(JSON.parse(s)); } catch { no(new Error('not JSON')); } }); req.on('error', no); });
  const server = http.createServer(async (req, res) => {
    try {
      const p = new URL(req.url, 'http://x').pathname;
      if (req.method === 'GET' && p === '/api/servers') return send(res, 200, { servers: reg.servers() });
      if (req.method === 'GET' && p === '/health') return send(res, 200, { ok: true, servers: reg.list.size, uptime: Math.round(process.uptime()) });
      if (req.method === 'GET' && (p === '/' || p === '/index.html')) return send(res, 200, PAGE, 'text/html; charset=utf-8');
      if (req.method === 'POST' && p === '/api/announce') { const b = await readJson(req).catch(e => ({ bad: e.message })); if (b.bad) return send(res, 400, { listed: false, why: b.bad }); const r = await reg.announce(ipOf(req), b); return send(res, r.listed ? 200 : 422, r); }
      if (req.method === 'POST' && p === '/api/leave') { const b = await readJson(req).catch(() => null); reg.leave(ipOf(req), b); return send(res, 200, { ok: true }); }
      send(res, 404, { error: 'not found' });
    } catch (e) { warn('list', errText(e)); if (!res.headersSent) send(res, 500, { error: 'server error' }); }
  });
  await new Promise((ok, no) => { server.once('error', no); server.listen(port, '0.0.0.0', () => { server.off('error', no); ok(); }); });
  return { reg, server, port: server.address().port, close: () => new Promise(r => { clearInterval(sweep); server.close(r); server.closeAllConnections(); }) };
}

if (process.argv[1] && import.meta.url === pathToFileURL(path.resolve(process.argv[1])).href) {
  const port = Number(process.env.REGISTRY_PORT || process.env.PORT || 3100), flag = v => ['1', 'true', 'yes'].includes(String(v || '').toLowerCase());
  if (!Number.isInteger(port)) { warn('list', 'REGISTRY_PORT must be a whole number'); process.exit(1); }
  const R = await startRegistry({ port, trustProxy: flag(process.env.TRUST_PROXY), allowPrivate: flag(process.env.ALLOW_PRIVATE) }).catch(e => { warn('list', `cannot start: ${errText(e)}`); process.exit(1); });
  log('list', `HUSH server list is running: http://localhost:${R.port}`); for (const s of ['SIGINT', 'SIGTERM', 'SIGBREAK']) process.on(s, () => R.close().then(() => process.exit(0)));
}
