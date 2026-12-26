// Finding other servers: typed addresses, saved favourites, a public server list, and each server's own /info.
// Joining another server means opening its page: every server serves its own copy of the game, and the browser keeps
// each server's saved identity apart by itself (endpoint.js), so no token ever travels to another server.

/** "1.2.3.4:3000", "game.example.com", "http://x:3000/", "ws://x:3000/ws" -> {origin, address} or null */
export function parseAddress(text) {
  let s = String(text || '').trim(); if (!s || s.length > 200 || /\s/.test(s)) return null;
  s = s.replace(/^ws:\/\//i, 'http://').replace(/^wss:\/\//i, 'https://'); if (!/^[a-z][a-z0-9+.-]*:\/\//i.test(s)) s = 'http://' + s;
  let u; try { u = new URL(s); } catch { return null; }
  if ((u.protocol !== 'http:' && u.protocol !== 'https:') || !u.hostname || u.username || u.password) return null;
  return { origin: u.origin, address: u.host };
}
/** the address the Windows (Godot) game takes after server= */
export const socketUrl = origin => origin.replace(/^http/, 'ws') + '/ws';

const KEY = 'hush.servers', MAX = 30;
export class Favourites {
  constructor(store) { this.store = store; let v = null; try { v = JSON.parse(store.get(KEY) || '[]'); } catch (e) { console.warn('[servers] saved list unreadable:', e.message); } this.list = Array.isArray(v) ? v.filter(f => f && parseAddress(f.origin)).slice(0, MAX) : []; }
  has(origin) { return this.list.some(f => f.origin === origin); }
  add(origin, name = '') { if (!parseAddress(origin) || this.has(origin)) return false; this.list.unshift({ origin, name: String(name).slice(0, 40) }); this.list.length = Math.min(this.list.length, MAX); this._save(); return true; }
  remove(origin) { const n = this.list.length; this.list = this.list.filter(f => f.origin !== origin); if (n !== this.list.length) this._save(); }
  rename(origin, name) { const f = this.list.find(q => q.origin === origin); if (f && name && f.name !== name) { f.name = String(name).slice(0, 40); this._save(); } }
  _save() { this.store.set(KEY, JSON.stringify(this.list)); }
}

/** a server's /info, with how long it took. Never throws: {ok:false, why} instead */
export async function fetchInfo(origin, { fetch = globalThis.fetch, timeoutMs = 4000, now = () => performance.now() } = {}) {
  const t0 = now();
  try {
    const r = await fetch(`${origin}/info`, { cache: 'no-store', signal: AbortSignal.timeout(timeoutMs) }); if (!r.ok) return { ok: false, why: `answered ${r.status}` };
    const i = await r.json(); if (!i || i.game !== 'hush') return { ok: false, why: 'not a HUSH server' };
    return { ok: true, ms: Math.round(now() - t0), name: String(i.name || 'HUSH server').slice(0, 40), motd: String(i.motd || '').slice(0, 200), players: +i.players || 0, maxPlayers: +i.maxPlayers || 0, locked: !!i.locked, protocol: +i.protocol || 0, registry: typeof i.registry === 'string' ? i.registry : null };
  } catch (e) { return { ok: false, why: e.name === 'TimeoutError' ? 'no answer' : 'cannot reach it' }; }
}
/** the public list's servers as {origin, ...}; throws with a readable message */
export async function fetchList(registry, { fetch = globalThis.fetch, timeoutMs = 5000 } = {}) {
  const r = await fetch(`${registry}/api/servers`, { cache: 'no-store', signal: AbortSignal.timeout(timeoutMs) }); if (!r.ok) throw new Error(`the server list answered ${r.status}`);
  const { servers } = await r.json(); return (Array.isArray(servers) ? servers : []).map(s => ({ ...s, ...parseAddress(s.address) })).filter(s => s.origin && s.origin.startsWith('http://'));
}
export const playersText = i => i.maxPlayers ? `${i.players} / ${i.maxPlayers}` : `${i.players} playing`;
