// Shared by test/game*.test.js: a horde stub with the contract's surface, and a sim whose outgoing messages are recorded.
import { N, HALF } from '../../shared/constants.js';
import { Sim } from './sim.js'; import { setQuiet } from './util.js'; import * as Inv from './inv.js';
setQuiet(true);
export class StubHorde {
  constructor(world, opts = {}) { this.world = world; this.on = opts.on; this.count = 0; this.alive = 0; for (const k of ['x', 'y', 'z', 'yaw', 'hp', 'speed', 'state', 'type', 'node', 'flags', 'target']) this[k] = []; this.heard = []; this.nav = 0; for (const p of opts.place || []) this.put(p.x, p.z, p.state ?? 1); }
  put(x, z, state = 1) { const i = this.count++, n = this.world.nodeAt(x, z); this.alive++; this.x[i] = x; this.z[i] = z; this.node[i] = n; this.y[i] = this.world.nodeY(n, x, z); this.yaw[i] = 0; this.hp[i] = 100; this.speed[i] = 0; this.state[i] = state; this.type[i] = 0; this.flags[i] = 0; this.target[i] = -1; return i; }
  noise(x, y, z, r, o) { this.heard.push({ x, y, z, r, ...o }); } tick() {} setStructProvider(p) { this.provider = p; } invalidateNav() { this.nav++; } igniteArea() {} explode() {}
  damage(i, n) { if (this.state[i] === 9) return { killed: false }; this.hp[i] -= n; if (this.hp[i] <= 0) { this.state[i] = 9; this.alive--; return { killed: true }; } return { killed: false }; }
  hitscan(ox, oy, oz, dx, dy, dz, max) { let b = null; for (let i = 0; i < this.count; i++) { if (this.state[i] === 9) continue; const t = (this.x[i] - ox) * dx + (this.z[i] - oz) * dz; if (t < 0 || t > max || Math.hypot(ox + dx * t - this.x[i], oz + dz * t - this.z[i]) > .35) continue; if (!b || t < b.dist) b = { id: i, dist: t, head: false }; } return b; }
  queryRadius(x, z, r, cb) { for (let i = 0; i < this.count; i++) if (Math.hypot(this.x[i] - x, this.z[i] - z) <= r) cb(i); }
  serialize() { return { x: this.x, z: this.z, state: this.state }; } static restore(w, d, o) { const h = new StubHorde(w, o); d.x.forEach((x, i) => h.put(x, d.z[i], d.state[i])); return h; }
  stats() { return { alive: this.alive, dead: this.count - this.alive, awake: 0, chasing: 0, fields: 0, tickMs: 0 }; }
}
export function makeSim({ data = null, npcs = false, seed = 1337, Horde = StubHorde, weather = 'clear' } = {}) {
  const sent = [], out = { to: (id, m) => sent.push({ to: id, ...m }), near: (x, z, r, m) => sent.push({ near: r, ...m }), all: m => sent.push({ all: 1, ...m }) };
  const sim = new Sim({ seed, Horde, out, data, npcs }); sim.sent = sent; sim.weather.hold(weather); return sim;
}
export const run = (sim, s, each) => { for (let i = 0, n = Math.round(s * 20); i < n; i++) { if (each) each(i); sim.tick(.05); } };
/** put a player on a clear, flat, open spot */
export function spawn(sim, name, x = -700, z = -33) { const { p } = sim.players.join(name, null); return teleport(sim, p, x, z); }
export function teleport(sim, p, x, z) { const n = sim.nav.free(sim.world.nodeAt(x, z)); sim.players._place(p, n); p.trail = { x: p.x, z: p.z, t: sim.time }; p.hist = []; return p; }
export function give(p, ...items) { for (const [id, n, meta] of items) if (Inv.add(p.inv, id, n, meta, Infinity)) throw new Error(`cannot give ${id}`); return p; }
/** an open flat square of size r around some place near x,z: returns the centre cell */
export function flat(sim, x, z, r = 6) {
  const w = sim.world, c = w.groundCell(x, z), cx = c % N, cz = c / N | 0;
  for (let k = 0; k < 90; k++) for (let a = 0; a < 16; a++) { const X = cx + Math.round(Math.cos(a / 16 * 6.283) * k), Z = cz + Math.round(Math.sin(a / 16 * 6.283) * k); let ok = true, lo = 1e9, hi = -1e9; for (let j = -r; j <= r && ok; j++) for (let i = -r; i <= r; i++) { const n = (Z + j) * N + X + i; if ((w.flags[n] & (1 | 64)) || w.bOf[n] >= 0) { ok = false; break; } const h = w.heightAt(w.worldX(n), w.worldZ(n)); lo = Math.min(lo, h); hi = Math.max(hi, h); } if (ok && hi - lo < 1.2) return { x: X, z: Z, wx: X + .5 - HALF, wz: Z + .5 - HALF, node: Z * N + X }; }
  throw new Error('no flat ground');
}
export const count = Inv.count;
