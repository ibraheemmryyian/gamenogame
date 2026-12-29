// Client message schemas. parse() never throws; the caller counts and logs every rejection.
export const MAX_BYTES = 4096;
const num = v => typeof v === 'number' && Number.isFinite(v) && Math.abs(v) < 1e6;
const T = {
  n: num, i: v => Number.isInteger(v) && Math.abs(v) < 1e9, b: v => typeof v === 'boolean' || v === 0 || v === 1,
  s: v => typeof v === 'string' && v.length <= 300, id: v => (Number.isInteger(v) && Math.abs(v) < 1e9) || (typeof v === 'string' && v.length <= 40),
  v3: v => Array.isArray(v) && v.length === 3 && v.every(num),
  wood: v => !!v && typeof v === 'object' && !Array.isArray(v) && ['log', 'plank', 'door'].includes(v.k) && T.i(v.q) && T.v3(v.a) && T.v3(v.b) && (v.u === undefined || T.v3(v.u)) && (v.h === undefined || num(v.h)),
  target: v => T.i(v) || (Array.isArray(v) && v.length === 2 && v.every(T.i)),
  pairs: v => Array.isArray(v) && v.length <= 24 && v.every(p => Array.isArray(p) && p.length === 2 && p.every(T.i)),
};
export const SCHEMA = {
  join: { name: 's', token: 's?', password: 's?' },
  state: { x: 'n', y: 'n', z: 'n', yaw: 'n', pitch: 'n', mv: 'i', crouch: 'b?', aim: 'b?', light: 'b?', block: 'b?', seq: 'i?' },
  fire: { o: 'v3', d: 'v3', seed: 'i?', v: 'i?', at: 'n?' }, melee: { yaw: 'n', pitch: 'n?', v: 'i?', shove: 'b?', at: 'n?' }, reload: { v: 'i?' }, equip: { slot: 'i' }, throw: { d: 'v3' },
  use: { i: 'i' }, move: { from: 'i', to: 'i', n: 'i?' }, drop: { i: 'i', n: 'i?' }, craft: { id: 's' }, attach: { i: 'i' },
  interact: { kind: 's', id: 'target' }, store: { id: 'i', dir: 's', i: 'i', n: 'i?' },
  build: { id: 's', x: 'i', z: 'i', node: 'i?', rot: 'i' }, hammer: { id: 'i' }, demolish: { id: 'i' },
  dialog: { npc: 'i', choice: 's?' }, trade: { npc: 'i', give: 'pairs', take: 'pairs' }, order: { npc: 'i', job: 's' },
  respawn: { at: 'id?' }, chat: { text: 's' }, hearing: { on: 'b' },
  tpick: { id: 'i' }, tplace: { p: 'wood' }, tdrop: { n: 'i?', v: 'v3?' }, tcut: { id: 'i', m: 's', at: 'i' }, ttake: { id: 'i' }, tdoor: { id: 'i' }, tfix: { id: 'i' }, tbrace: { id: 'i' }, tplan: { p: 'wood' }, tunplan: { id: 'i' }, tsled: { do: 's', id: 'i?' }, tlift: { id: 'i' },
};
/** -> {msg} | {err} */
export function parse(raw) {
  const text = typeof raw === 'string' ? raw : raw.toString('utf8');
  if (text.length > MAX_BYTES) return { err: `too large (${text.length})` };
  let m; try { m = JSON.parse(text); } catch (e) { return { err: `not json: ${e.message}` }; }
  if (!m || typeof m !== 'object' || Array.isArray(m)) return { err: 'not an object' };
  const sch = typeof m.t === 'string' && Object.hasOwn(SCHEMA, m.t) ? SCHEMA[m.t] : null; if (!sch) return { err: `unknown type ${JSON.stringify(m.t)}` };
  const out = { t: m.t };
  for (const [k, spec] of Object.entries(sch)) {
    const opt = spec.endsWith('?'), v = m[k];
    if (v === undefined || v === null) { if (opt) continue; return { err: `${m.t}.${k} missing` }; }
    if (!T[opt ? spec.slice(0, -1) : spec](v)) return { err: `${m.t}.${k} invalid` };
    out[k] = v;
  }
  return { msg: out };
}
// tokens per second, burst
const RATE = { state: [45, 90], fire: [25, 30], hammer: [8, 12], chat: [1, 5], join: [0.5, 3], other: [15, 30] };
export class Limiter {
  constructor(now) { this.now = now; this.b = {}; }
  ok(type) {
    const k = RATE[type] ? type : 'other', [r, burst] = RATE[k], t = this.now(), b = this.b[k] || (this.b[k] = { n: burst, t });
    b.n = Math.min(burst, b.n + (t - b.t) * r); b.t = t; if (b.n < 1) return false; b.n--; return true;
  }
}
