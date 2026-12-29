// Things lying about: building loot, dropped items, corpses, cars, doors and trees.
import { HALF, EDGE, TICK_HZ } from '../../shared/constants.js';
import { ITEMS } from '../../shared/items.js';
import { zoneOf, zoneAt, fillOf, roll, tierOf } from '../../shared/loot.js';
import { RNG, hash32 } from '../../shared/rng.js';
import { ANIM } from '../../shared/protocol.js';
import * as Inv from './inv.js';
import { hyp, d2 } from './util.js';

const CELL = 32, SHOW = 66, HIDE = 84, DROP0 = 10000, RESTOCK = 3600, REACH = 2.7, ALARM_S = 25, VIEW_TICKS = TICK_HZ / 2;
const key = (x, z) => Math.floor((x + HALF) / CELL) * 64 + Math.floor((z + HALF) / CELL);

export class Loot {
  constructor(sim) {
    this.sim = sim; const w = sim.world; this.spots = []; this.grid = new Map(); this.taken = new Map(); this.drops = new Map(); this.nextDrop = DROP0;
    this.corpses = new Map(); this.cars = new Map(); this.alarms = new Map(); this.hits = new Map(); this.lean = new Map(); this.doorHp = new Map(); this.known = new Map(); this.rolls = new Map(); this.stale = false; this.viewN = 0; this.tRestock = 60;
    for (const b of w.buildings) for (const s of b.layout.loot) {
      const n = w.bnode(b, s.f, s.x, s.z), i = this.spots.length, h = hash32(sim.seed, i, 5), x = w.worldX(n) + ((h & 255) / 255 - .5) * .5, z = w.worldZ(n) + ((h >>> 8 & 255) / 255 - .5) * .5;
      this.spots.push({ n, x, z, y: w.nodeY(n, x, z), table: s.table, b: b.id, own: b.site === 'haven' ? 'haven' : null, zone: zoneOf(b), f: s.f }); this._grid(x, z, i);
    }
    this.carAt = new Map(); // same footprint loop as World, so a bullet or a shoulder finds the car it hit
    for (const c of w.cars) for (let u = -1.6; u <= 1.6; u += 0.8) for (const v of [-0.5, 0.5]) { const n = w.groundCell(c.x + Math.sin(c.rot) * u + Math.cos(c.rot) * v, c.z + Math.cos(c.rot) * u - Math.sin(c.rot) * v); if (w.bOf[n] < 0) this.carAt.set(n, c.id); }
  }
  _grid(x, z, id) { const k = key(x, z); let s = this.grid.get(k); if (!s) this.grid.set(k, s = new Set()); s.add(id); }
  /** loot spot ids inside a building */
  spotsOf(b) { if (!this.byB) { this.byB = new Map(); this.spots.forEach((s, i) => { const l = this.byB.get(s.b); if (l) l.push(i); else this.byB.set(s.b, [i]); }); } return this.byB.get(b) || []; }
  /** what a spot holds in an epoch never changes, and views ask for it over and over */
  _roll(i, epoch) { const c = this.rolls.get(i); if (c && c.epoch === epoch) return c.r; const r = this._rollNew(i, epoch); this.rolls.set(i, { epoch, r }); return r; }
  _rollNew(i, epoch) {
    const s = this.spots[i], rng = new RNG(hash32(this.sim.seed, i + 7919, epoch)); if (!rng.chance(fillOf(s.zone, s.f))) return null;
    return roll(rng, s.table, s.zone, s.f); // shared/loot.js: the building says what, the zone and the storey say how good
  }
  /** current item for a loot id, or null */
  get(id) {
    if (id >= DROP0) return this.drops.get(id) || null; const s = this.spots[id]; if (!s) return null;
    const st = this.taken.get(id); if (st && !st.left) return st.at === undefined ? this._full(id, s, st.e) : null; const L = this._full(id, s, st ? st.e : 0); if (L && st) L.n = st.left; return L;
  }
  _full(id, s, e) { const r = this._roll(id, e); return r && { id, ...r, x: s.x, y: s.y, z: s.z, own: s.own, node: s.n }; }
  view(L) { const v = { id: L.id, item: L.item, n: L.n, x: +L.x.toFixed(2), y: +L.y.toFixed(2), z: +L.z.toFixed(2) }; if (L.meta) v.meta = L.meta; if (L.own) v.own = L.own; return v; }
  drop(item, n, meta, x, y, z, node) {
    const def = ITEMS[item], w = this.sim.world; if (node === undefined) node = w.nodeAt(x, z, y);
    while (n > 0) {
      const k = Math.min(n, def.stack), id = this.nextDrop++, a = this.sim.rng.range(0, 6.28), e = { x, z, node }; n -= k; w.move(e, Math.cos(a) * .5, Math.sin(a) * .5, .2);
      const L = { id, item, n: k, x: e.x, z: e.z, y: w.nodeY(e.node, e.x, e.z), node: e.node, at: this.sim.time }; if (meta) L.meta = { ...meta };
      this.drops.set(id, L); this._grid(L.x, L.z, id);
    }
    this.stale = true;
  }
  _gone(id, L) { if (id >= DROP0) { this.drops.delete(id); this.grid.get(key(L.x, L.z))?.delete(id); } for (const [pid, set] of this.known) if (set.delete(id)) this.sim.out.to(pid, { t: 'lootGone', id }); }
  /** move a loot item into an inventory. Returns the number taken. */
  takeInto(id, inv, maxW) {
    const L = this.get(id); if (!L) return 0; const left = Inv.add(inv, L.item, L.n, L.meta, maxW), got = L.n - left; if (!got) return 0;
    if (id >= DROP0) { if (left) L.n = left; } else { const st = this.taken.get(id); this.taken.set(id, { e: st ? st.e : 0, at: this.sim.time, left }); }
    this._gone(id, left ? { ...L, x: NaN, z: NaN } : L); if (left && id >= DROP0) { this.drops.set(id, L); } this.stale = true; return got;
  }
  pickup(p, id) {
    const L = this.get(id); if (!L) return 'Already gone'; if (hyp(L.x, L.z, p.x, p.z) > REACH || Math.abs(L.y - p.y) > 2.2) return 'Too far away';
    if (!this.sim.sees(p.x, p.y + 1.4, p.z, L.x, L.y + 0.35, L.z)) return 'You cannot reach that';
    const got = this.takeInto(id, p.inv); if (!got) return 'You cannot carry more';
    p.invDirty = true; this.sim.combat.anim(p, ANIM.USE, 0.5); this.sim.noise(p.x, p.y, p.z, 'loot', { by: p.id, node: p.node });
    if (id < DROP0) { this.sim.players.searched(p, this.spots[id].zone, 2); if (tierOf(L.item) >= 2) this.sim.players.note(p, r => r.rare++); } // only finds in the world teach scavenging, never a dropped stack picked up again
    if (L.own) this.sim.society.crime('theft', p, { faction: L.own, x: L.x, y: L.y, z: L.z, item: L.item, n: got }); return null;
  }
  nearest(x, z, r, test = () => true) {
    let best = null, bd = r; const k = Math.ceil(r / CELL);
    for (let i = -k; i <= k; i++) for (let j = -k; j <= k; j++) for (const id of this.grid.get(key(x + i * CELL, z + j * CELL)) || []) { const L = this.get(id); if (!L) continue; const d = hyp(L.x, L.z, x, z); if (d < bd && test(L)) { bd = d; best = L; } } return best;
  }

  // --- corpses
  corpse(a) {
    const c = { id: this.sim.id(), x: a.x, y: this.sim.world.nodeY(a.node, a.x, a.z), z: a.z, yaw: a.yaw, name: a.name, look: a.look, npc: a.kind === 'npc', faction: a.faction || null, inv: a.inv, at: this.sim.time };
    this.corpses.set(c.id, c); if (this.corpses.size > 150) this.dropCorpse(this.corpses.keys().next().value); this.sim.out.all({ t: 'corpse', ...this.corpseView(c) }); return c;
  }
  dropCorpse(id) { if (this.corpses.delete(id)) this.sim.out.all({ t: 'corpseGone', id }); }
  corpseView(c, store = false) { const v = { id: c.id, x: +c.x.toFixed(2), y: +c.y.toFixed(2), z: +c.z.toFixed(2), yaw: c.yaw, name: c.name, look: c.look, npc: c.npc, empty: c.inv.every(s => !s) }; if (store) v.store = c.inv; return v; }
  openCorpse(p, id) { const c = this.corpses.get(id); if (!c) return 'Nothing there'; if (hyp(c.x, c.z, p.x, p.z) > REACH || Math.abs(c.y - p.y) > 2) return 'Too far away'; p.openStore = id; this.sim.noise(p.x, p.y, p.z, 'loot', { by: p.id, node: p.node }); this.sim.out.to(p.id, { t: 'corpse', ...this.corpseView(c, true) }); return null; }
  /** move items between a player and an open container (structure or corpse) */
  store(p, m) {
    const s = this.sim.structs.all.get(m.id), c = this.corpses.get(m.id); if (m.dir !== 'in' && m.dir !== 'out') return 'Bad direction';
    if (s) { if (!s.store) return 'Nothing to store there'; if (this.sim.structs.dist(s, p) > 3.6) return 'Too far away'; if (!this.sim.structs.friendly(p, s)) return 'Locked. It belongs to someone else'; } else if (!c) return 'Nothing there'; else if (hyp(c.x, c.z, p.x, p.z) > REACH + .5 || Math.abs(c.y - p.y) > 2) return 'Too far away';
    const box = s ? s.store : c.inv, src = m.dir === 'in' ? p.inv : box, dst = m.dir === 'in' ? box : p.inv, slot = Inv.slotOk(src, m.i) ? src[m.i] : null; if (!slot) return 'Nothing in that slot';
    if (s && m.dir === 'in' && s.def === 'sawmill') return 'Put logs in with your hands'; const n = m.n === undefined ? slot[1] : m.n; if (!Number.isInteger(n) || n < 1) return 'Bad amount';
    if (!Inv.transfer(src, m.i, n, dst, m.dir === 'in' ? Infinity : undefined)) return m.dir === 'in' ? 'No room in there' : 'You cannot carry more';
    p.invDirty = true; if (s) this.sim.structs.storeChanged(s); else { for (const q of this.sim.players.online()) if (q.openStore === c.id) this.sim.out.to(q.id, { t: 'corpse', ...this.corpseView(c, true) }); } return null;
  }

  // --- cars
  car(p, id) {
    const c = this.sim.world.cars[id]; if (!c) return 'No such car'; if (hyp(c.x, c.z, p.x, p.z) > 3.6 || Math.abs(c.y - p.y) > 2.5) return 'Too far away';
    const st = this.cars.get(id); if (st && this.sim.time - st < RESTOCK * 2) { return 'Already searched'; }
    if (c.alarm && !this.alarmDead(id)) this.alarm(id, p.id); const e = st === undefined ? 0 : Math.floor(st); this.cars.set(id, this.sim.time); this.sim.noise(p.x, p.y, p.z, 'loot', { by: p.id, node: p.node }); this.sim.combat.anim(p, ANIM.USE, 1);
    const rng = new RNG(hash32(this.sim.seed, id + 31337, e)), zone = zoneAt(c.x + HALF, c.z + HALF), k = rng.weighted([[0, 3], [1, 5], [2, 2]]); this.sim.players.searched(p, zone, 3, true); if (!k) return 'Nothing useful';
    for (let i = 0; i < k; i++) { const { item, n, meta } = roll(rng, rng.pick(['home', 'tools', 'fuel', 'food']), zone), left = Inv.add(p.inv, item, n, meta); if (left) this.drop(item, left, meta, p.x, p.y, p.z, p.node); this.sim.out.to(p.id, { t: 'toast', text: `Found ${n} ${ITEMS[item].name}`, tone: 'good' }); }
    p.invDirty = true; return null;
  }
  alarmDead(id) { const a = this.alarms.get(id); return !!a && this.sim.time < a.until + 600; }
  alarm(id, by = 0) { const c = this.sim.world.cars[id]; if (!c || !c.alarm || this.alarmDead(id)) return false; this.alarms.set(id, { until: this.sim.time + ALARM_S, next: this.sim.time, by }); return true; }

  // --- doors
  door(p, id) {
    if (!Array.isArray(id)) return 'Bad door'; const [n, d] = id, w = this.sim.world; if (n < 0 || n >= w.nodeCount || d < 0 || d > 3) return 'Bad door';
    const q = this.sim.edgePos(n, d); if (hyp(q.x, q.z, p.x, p.z) > 2.6 || Math.abs(q.y - 1 - p.y) > 1.6) return 'Too far away'; const k = w.edge(n, d);
    if (k === EDGE.STRUCT || this.sim.structs.edgeOf.has(this.sim.ekey(n, d)) && k !== EDGE.DOOR && k !== EDGE.DOOR_OPEN) { const s = this.sim.structs.edgeOf.get(this.sim.ekey(n, d)); return s ? this.sim.structs.interact(p, s.id) : 'Boarded up'; }
    const s = this.sim.structs.edgeOf.get(this.sim.ekey(n, d)); if (s && this.sim.structs.complete(s)) return this.sim.structs.interact(p, s.id);
    if (k === EDGE.DOOR) { this.setDoor(n, d, true, p.id); return null; }
    if (k === EDGE.DOOR_OPEN) { if (this.sim.isBroken(n, d)) return 'The door is broken'; return this.setDoor(n, d, false, p.id) ? null : 'Something is in the doorway'; } return 'That does not open';
  }
  setDoor(n, d, open, by = 0) {
    const k = this.sim.world.edge(n, d); if (k !== (open ? EDGE.DOOR : EDGE.DOOR_OPEN) || (!open && this.sim.isBroken(n, d))) return false;
    if (!open) { const q = this.sim.edgePos(n, d); if (this.sim.structs._onEdge(n, d)) return false; let z = false; this.sim.horde.queryRadius(q.x, q.z, 0.6, i => { if (Math.abs(this.sim.horde.y[i] + 1 - q.y) < 2) z = true; }); if (z) return false; }
    this.sim.setEdge(n, d, open ? EDGE.DOOR_OPEN : EDGE.DOOR, open ? 'open' : 'close'); this.sim.edgeNoise(n, d, 'door', by, false, this.sim.actors.get(by)?.crouch ? 0 : 1); return true;
  }
  breakGlass(n, d, by = 0) { if (this.sim.world.edge(n, d) !== EDGE.WINDOW) return false; this.sim.setEdge(n, d, EDGE.WINDOW_BROKEN, 'glass', 1); this.sim.edgeNoise(n, d, 'glass', by); return true; }
  bashDoor(n, d, dmg, by = 0) { if (this.sim.world.edge(n, d) !== EDGE.DOOR) return false; const k = this.sim.ekey(n, d), hp = (this.doorHp.get(k) ?? 160) - dmg; this.doorHp.set(k, hp); if (hp <= 0) { this.doorHp.delete(k); this.sim.setEdge(n, d, EDGE.DOOR_OPEN, 'door', 1); } this.sim.wearEdge(n, d, hp / 160); this.sim.edgeNoise(n, d, 'door_bash', by); return true; }

  // --- trees
  chop(a, id, dmg) {
    const t = this.sim.world.trees[id]; if (!t || t.felled) return 'Nothing to chop'; if (hyp(t.x, t.z, a.x, a.z) > 2.6) return 'Too far away';
    const full = Math.round(240 * t.s), hp = (this.hits.get(id) ?? full) - dmg; this.hits.set(id, hp);
    // every blow leans the tree away from where it landed: it goes over the way you cut it, taken over all the blows
    const far = Math.hypot(t.x - a.x, t.z - a.z) || 1, cut = this.lean.get(id) || [0, 0]; cut[0] += (t.x - a.x) / far * dmg; cut[1] += (t.z - a.z) / far * dmg; this.lean.set(id, cut);
    const dir = Math.hypot(cut[0], cut[1]) > dmg * .25 ? Math.atan2(cut[0], cut[1]) : Math.atan2(t.x - a.x, t.z - a.z); // blows that cancel out: the last one decides
    this.sim.noise(t.x, t.y + 1, t.z, 'chop', { by: a.id }); this.sim.out.near(t.x, t.z, 200, { t: 'treehit', id, by: a.id, left: +(Math.max(0, hp) / full).toFixed(2), dir: +dir.toFixed(3) });
    if (hp > 0) return null; this.hits.delete(id); this.lean.delete(id); this.sim.world.fellTree(id); this.sim.navChanged(this.sim.world.groundCell(t.x, t.z));
    this.sim.out.all({ t: 'felled', id, dir: +dir.toFixed(3) }); this.sim.noise(t.x, t.y + 1, t.z, 'tree_fall', { by: a.id }); const logs = t.kind === 'dead' ? 2 : 3 + (t.s > 1.05 ? 1 : 0);
    if (a.kind === 'player') { this.sim.timber.felled(t, dir, logs); return null; } // real logs to carry; people of the camps bundle theirs into packs
    for (let i = 0; i < logs; i++) this.drop('log', 1, null, t.x + Math.sin(dir) * (1 + i * 1.3), t.y, t.z + Math.cos(dir) * (1 + i * 1.3)); return null;
  }

  // --- per tick
  tick(dt) {
    const sim = this.sim, t = sim.time;
    for (const [id, a] of this.alarms) if (t < a.until && t >= a.next) { a.next = t + 2; const c = sim.world.cars[id]; sim.noise(c.x, c.y + 1, c.z, 'car_alarm', { by: 0 }); }
    const all = this.stale; this.stale = false; this.viewN++; for (const p of sim.players.online()) if (all || (this.viewN + p.id) % VIEW_TICKS === 0) this.updateView(p, false); // twice a second each, not all in the same tick
    if ((this.tRestock -= dt) <= 0) { this.tRestock = 60; this._restock(); }
  }
  _restock() {
    const t = this.sim.time;
    for (const [i, st] of this.taken) { if (st.at === undefined || t - st.at < RESTOCK) continue; const s = this.spots[i]; if (this.sim.playersNear(s.x, s.z, 260)) continue; this.taken.set(i, { e: st.e + 1 }); }
    for (const [id, L] of this.drops) if (t - L.at > RESTOCK * 2 && !this.sim.playersNear(L.x, L.z, 200)) this._gone(id, L);
    for (const [id, c] of this.corpses) if (t - c.at > RESTOCK * 2 && !this.sim.playersNear(c.x, c.z, 200)) this.dropCorpse(id);
  }
  /** per-player loot interest. Returns the full list when `silent` (used for welcome). */
  updateView(p, silent) {
    let set = this.known.get(p.id); if (!set) this.known.set(p.id, set = new Set()); const out = [], k = Math.ceil(SHOW / CELL);
    if (silent) set.clear();
    for (let i = -k; i <= k; i++) for (let j = -k; j <= k; j++) for (const id of this.grid.get(key(p.x + i * CELL, p.z + j * CELL)) || []) { if (set.has(id)) continue; const at = id >= DROP0 ? this.drops.get(id) : this.spots[id]; if (!at || d2(at.x, at.z, p.x, p.z) > SHOW * SHOW) continue; const L = this.get(id); if (!L) continue; set.add(id); if (silent) out.push(this.view(L)); else this.sim.out.to(p.id, { t: 'loot', ...this.view(L) }); }
    if (!silent) for (const id of set) { const L = id >= DROP0 ? this.drops.get(id) : this.spots[id]; if (!L || hyp(L.x, L.z, p.x, p.z) > HIDE) { set.delete(id); this.sim.out.to(p.id, { t: 'lootGone', id }); } }
    return out;
  }
  forget(pid) { this.known.delete(pid); }
  serialize() { return { taken: [...this.taken], drops: [...this.drops.values()], nextDrop: this.nextDrop, corpses: [...this.corpses.values()], cars: [...this.cars], alarms: [...this.alarms], hits: [...this.hits], doorHp: [...this.doorHp] }; }
  restore(d) {
    this.taken = new Map(d.taken); this.nextDrop = d.nextDrop; for (const L of d.drops) { if (!ITEMS[L.item]) throw new Error(`unknown item ${L.item} in save`); this.drops.set(L.id, L); this._grid(L.x, L.z, L.id); }
    for (const c of d.corpses) { Inv.check(c.inv, `corpse ${c.id}`); this.corpses.set(c.id, c); } this.cars = new Map(d.cars); this.alarms = new Map(d.alarms); this.hits = new Map(d.hits); this.doorHp = new Map(d.doorHp);
  }
}
