// Base building: blueprint -> hammer blows -> a structure that changes the world's edges/cells.
import { N, HALF, EDGE, NF, ZS } from '../../shared/constants.js';
import { BUILDABLES, footprint, edgeRun } from '../../shared/buildables.js';
import { NOISE } from '../../shared/noise.js';
import { ITEMS } from '../../shared/items.js';
import { ANIM } from '../../shared/protocol.js';
import * as Inv from './inv.js';
import { hyp } from './util.js';

const REACH = 8, POWER_R = 30, GEN_TANK = ITEMS.fuel.fuel * 3, SAW_TIME = 4, MOB = 12, MOB_S = 3; // hands it takes to rock a tower off its legs, and how long a pair counts
const NO_HAMMER = new Set(['campfire', 'bed', 'tin_alarm', 'spikes']); // made by hand, quietly
const OPENINGS = new Set([EDGE.DOOR, EDGE.DOOR_OPEN, EDGE.WINDOW, EDGE.WINDOW_BROKEN]);
const need = def => Object.values(def.cost).reduce((a, b) => a + b, 0);
const DRY_TIME = 240, HOOKS = 6; // seconds a strip takes, and how many hang at once
const slotsFor = def => def.store || (def.converts ? 12 : 0);

export class Structs {
  constructor(sim) { this.sim = sim; this.all = new Map(); this.edgeOf = new Map(); this.cellOf = new Map(); this.dirty = new Set(); this.mobs = new Map(); this.tSlow = 0; this.tFast = 0; this.nextMigration = 90; this.migrations = 0; }
  view(s, withStore = false) {
    const v = { id: s.id, def: s.def, x: s.x, z: s.z, node: s.node, rot: s.rot, y: +s.y.toFixed(2), done: s.done, need: s.need, hp: Math.round(s.hp), on: !!s.on, owner: s.owner, open: !!s.open };
    if (s.fuel !== undefined) v.fuel = Math.round(s.fuel); if (s.stock !== undefined) v.stock = s.stock; if (s.queue) v.queue = s.queue; if (s.logs !== undefined) v.logs = s.logs;
    if (withStore && s.store) v.store = s.store; return v;
  }
  send(s) { if (this.sim.ready) this.sim.out.all({ t: 'struct', ...this.view(s) }); }
  complete(s) { return s.done >= s.need; }
  pos(s) { const def = BUILDABLES[s.def], w = def.place === 'cell' ? (s.rot & 1 ? def.d : def.w) : s.rot & 1 ? 0 : def.len, d = def.place === 'cell' ? (s.rot & 1 ? def.w : def.d) : s.rot & 1 ? def.len : 0; let x = s.x - HALF + w / 2, z = s.z - HALF + d / 2; if (def.place !== 'cell') { if (s.rot === 1) x += 1; if (s.rot === 2) z += 1; } return { x, z, y: s.y }; }
  /** distance from an actor to the nearest cell of the structure */
  dist(s, a) { let b = Infinity; const w = this.sim.world; for (const n of s.cells.length ? s.cells : s.edges.map(e => e[0])) b = Math.min(b, hyp(w.worldX(n), w.worldZ(n), a.x, a.z)); return Math.abs(a.y - s.y) > 6 ? Infinity : b; }

  // --- geometry
  _node(x, z, node) { const w = this.sim.world; if (x < 1 || z < 1 || x >= N - 1 || z >= N - 1) return -1; if (Number.isInteger(node) && node >= 0 && node < w.nodeCount && w.cellX(node) === x && w.cellZ(node) === z) return node; return z * N + x; }
  _geometry(def, x, z, node, rot) {
    const w = this.sim.world, start = this._node(x, z, node); if (start < 0) return { err: 'Out of bounds' };
    const fl = w.floorOf(start), bi = w.bOf[start], at = (cx, cz) => { if (bi < 0 || fl === 0) return cz * N + cx; const b = w.buildings[bi]; return cx < b.x || cz < b.z || cx >= b.x + b.w || cz >= b.z + b.d ? -1 : w.bnode(b, fl, cx - b.x, cz - b.z); };
    if (def.place === 'open') return { edges: [[start, rot]], cells: [], start };
    if (def.place === 'edge') { const edges = edgeRun(def, x, z, rot).map(([cx, cz, d]) => [at(cx, cz), d]); return edges.some(e => e[0] < 0) ? { err: 'No floor there' } : { edges, cells: [], start }; }
    const cells = footprint(def, x, z, rot).map(([cx, cz]) => at(cx, cz)); return cells.some(n => n < 0) ? { err: 'No floor there' } : { edges: [], cells, start };
  }
  /** why this blueprint may not stand here, or null */
  refuse(def, g, by) {
    const w = this.sim.world, sim = this.sim, ys = [];
    const nodes = g.cells.length ? g.cells : g.edges.map(e => e[0]);
    for (const n of nodes) {
      if (w.cellX(n) < 2 || w.cellZ(n) < 2 || w.cellX(n) > N - 3 || w.cellZ(n) > N - 3) return 'Out of bounds';
      const f = w.flags[n]; if (def.place !== 'open' && (f & NF.WATER)) return 'Too wet to build'; if (def.place !== 'open' && (f & (NF.RAMP | NF.HOLE))) return 'Not on stairs';
      if (def.climb && w.bOf[n] >= 0) return 'A tower needs open sky'; ys.push(w.nodeY(n, w.worldX(n), w.worldZ(n)));
      for (const s of w.sites) if (s.id === 'haven') {
        const cx = w.cellX(n), cz = w.cellZ(n), fence = w.fences.find(q => q.site === 'haven');
        if (Math.abs(cx - s.x) < s.r && Math.abs(cz - s.z) < s.r && by && by.faction !== 'haven') {
          if (n < N * N && w.surface[n]) return 'Haven keeps its roads clear';
          for (const q of fence.gates) if (Math.abs(cz - (q.at + q.w / 2)) < 5 && Math.abs(cx - fence.x1) < 7) return 'Haven keeps its gate clear';
        }
      }
    }
    if (Math.max(...ys) - Math.min(...ys) > 1.4) return 'Too steep';
    if (def.place === 'cell') {
      for (const n of g.cells) {
        if (w.flags[n] & NF.BLOCKED) return 'Something is in the way'; if (this.cellOf.has(n)) return 'Another structure is there';
        for (let d = 0; d < 4; d++) { const m = w.neighbor(n, d); if (g.cells.includes(m) && (w.edge(n, d) !== EDGE.OPEN || this.edgeOf.has(sim.ekey(n, d)))) return 'A wall is in the way'; }
      }
      if (def.blocks) { const o = this.occupied(g.cells); if (o) return o; }
    } else for (const [n, d] of g.edges) {
      const k = w.edge(n, d); if (this.edgeOf.has(sim.ekey(n, d))) return 'Another structure is there'; if (this._logs(n, d)) return 'A log wall stands there';
      if (def.place === 'open') { if (!OPENINGS.has(k)) return 'Boards need a door or window'; continue; }
      if (k !== EDGE.OPEN) return 'A wall is there already';
      const m = w.neighbor(n, d); if (m < 0) return 'Out of bounds'; if (w.links.has(n * 4 + d)) return 'Not on stairs';
      const s = this.cellOf.get(n); if (s && s === this.cellOf.get(m)) return 'Another structure is there'; // would cut a structure in half
      if (this._onEdge(n, d)) return 'Someone is standing there';
    }
    return null;
  }
  /** freeform timber holds this edge: a structure may neither claim it nor turn it into its own wall or gate */
  _logs(n, d) { return !!this.sim.timber?.T.owns(n, d); }
  _onEdge(n, d) {
    const p = this.sim.edgePos(n, d), ax = d & 1 ? 0.3 : 0.6, az = d & 1 ? 0.6 : 0.3;
    for (const a of this.sim.actors.values()) if (a.alive && Math.abs(a.x - p.x) < ax && Math.abs(a.z - p.z) < az && Math.abs(a.y + 1 - p.y) < 2) return a; return null;
  }
  occupied(cells) {
    const w = this.sim.world, set = new Set(cells);
    for (const a of this.sim.actors.values()) { if (!a.alive || a.perch) continue; for (const n of cells) if (Math.abs(a.x - w.worldX(n)) < 0.82 && Math.abs(a.z - w.worldZ(n)) < 0.82 && Math.abs(a.y - w.nodeY(n, a.x, a.z)) < 2) return 'Someone is standing there'; }
    let z = false; const h = this.sim.horde; if (h) for (const n of cells) h.queryRadius(w.worldX(n), w.worldZ(n), 0.8, id => { if (set.has(h.node[id])) z = true; });
    return z ? 'The dead are in the way' : null;
  }
  // --- lifecycle
  create(defId, x, z, node, rot, owner, { by = null, done = 0 } = {}) {
    const def = Object.hasOwn(BUILDABLES, defId) ? BUILDABLES[defId] : null; if (!def) return { err: 'Unknown structure' };
    if (rot < 0 || rot > 3) return { err: 'Bad rotation' };
    const g = this._geometry(def, x, z, node, rot); if (g.err) return g; const no = this.refuse(def, g, by); if (no) return { err: no };
    const w = this.sim.world, s = { id: this.sim.id(), def: defId, x, z, node: g.start, rot, y: w.nodeY(g.start, w.worldX(g.start), w.worldZ(g.start)), done: 0, need: need(def), hp: 1, on: false, open: false, owner, got: {}, under: g.edges.map(([n, d]) => w.edge(n, d)), edges: g.edges, cells: g.cells };
    this._index(s);
    if (done) { s.got = { ...def.cost }; s.done = s.need; s.hp = def.hp; this._finish(s); }
    this.send(s); return { s };
  }
  _index(s) { this.all.set(s.id, s); for (const [n, d] of s.edges) this.edgeOf.set(this.sim.ekey(n, d), s); for (const n of s.cells) this.cellOf.set(n, s); }
  place(p, m) {
    const def = Object.hasOwn(BUILDABLES, m.id) ? BUILDABLES[m.id] : null; if (!def) return 'Unknown structure';
    if (hyp(m.x + .5 - HALF, m.z + .5 - HALF, p.x, p.z) > REACH) return 'Too far away';
    let open = 0, own = 0; for (const s of this.all.values()) if (s.owner === p.id) { own++; if (!this.complete(s)) open++; }
    if (open >= 40) return 'Finish some blueprints first'; if (own >= 600) return 'You own too many structures';
    const n = this._node(m.x, m.z, m.node); if (n >= 0 && Math.abs(this.sim.world.nodeY(n, p.x, p.z) - p.y) > 4) return 'Too far away';
    return this.create(m.id, m.x, m.z, m.node, m.rot, p.id, { by: p }).err || null;
  }
  /** make a finished structure real */
  _apply(s) {
    const def = BUILDABLES[s.def], w = this.sim.world;
    for (const [n, d] of s.edges) this.sim.layerEdge(n, d, s.open ? EDGE.DOOR_OPEN : EDGE.STRUCT);
    for (const n of s.cells) { if (def.blocks) w.flags[n] |= NF.BLOCKED; if (def.hazard) w.flags[n] |= NF.HAZARD; if (def.blocks || def.hazard) this.sim.navChanged(n); }
  }
  _finish(s) {
    const def = BUILDABLES[s.def]; const k = slotsFor(def); if (k) s.store = Inv.empty(k);
    if (def.power) { s.fuel = ITEMS.fuel.fuel; s.on = false; } if (def.grows || def.gives) { s.stock = 0; s.t = 0; } if (def.converts) { s.queue = 0; s.t = 0; } if (def.cook || (def.light && !def.needs)) s.on = true; if (def.logs) s.logs = 0; if (def.trap) s.on = true; if (def.dries) { s.queue = 0; s.stock = 0; s.t = 0; }
    this._apply(s);
  }
  /** one unit of material, or one repair. a = any actor with an inventory. Returns an error text or null. */
  hammer(a, id) {
    const s = this.all.get(id), now = this.sim.clock(); if (!s) return 'Nothing to build';
    if (now < (a.nextHammer || 0)) return null; if (this.dist(s, a) > 4) return 'Too far away';
    const def = BUILDABLES[s.def], bare = NO_HAMMER.has(s.def); if (!bare && !Inv.count(a.inv, 'hammer')) return 'You need a hammer';
    if (this.complete(s) && s.hp >= def.hp) return null;
    let mat;
    if (!this.complete(s)) {
      mat = Object.keys(def.cost).find(m => (s.got[m] || 0) < def.cost[m] && Inv.count(a.inv, m) > 0);
      if (!mat) return 'Missing ' + Object.keys(def.cost).filter(m => (s.got[m] || 0) < def.cost[m]).map(m => `${def.cost[m] - (s.got[m] || 0)} ${ITEMS[m].name}`).join(', ');
      if (s.done + 1 === s.need) { // about to become solid
        if (def.blocks) { const o = this.occupied(s.cells); if (o) return o; }
        for (const [n, d] of s.edges) { if (this._onEdge(n, d)) return 'Someone is standing there'; if (this._logs(n, d)) return 'A log wall stands in the way'; } // logs laid across the blueprint since it was placed keep the edge
        s.under = s.edges.map(([n, d]) => this.sim.world.edge(n, d));
      }
      Inv.take(a.inv, mat, 1); s.got[mat] = (s.got[mat] || 0) + 1; s.done++; s.hp = Math.min(def.hp, s.hp + def.hp / s.need); if (s.done === s.need) { this._finish(s); this.sim.players.built(s, def); }
    } else {
      mat = Object.keys(def.cost).find(m => Inv.count(a.inv, m) > 0); if (!mat) return 'No materials to repair with';
      Inv.take(a.inv, mat, 1); s.hp = Math.min(def.hp, s.hp + def.hp / s.need * 1.5);
    }
    a.nextHammer = now + 0.4; a.invDirty = true; this.sim.combat.anim(a, ANIM.WORK, 0.6); const c = this.pos(s);
    this.sim.noise(c.x, s.y + 1, c.z, bare ? 'place' : 'hammer', { by: a.id, node: s.node }); this.send(s); return null;
  }
  remove(s) {
    this.all.delete(s.id); this.dirty.delete(s); this.mobs.delete(s.id); const w = this.sim.world, def = BUILDABLES[s.def];
    for (const [n, d] of s.edges) this.edgeOf.delete(this.sim.ekey(n, d)); for (const n of s.cells) this.cellOf.delete(n);
    if (this.complete(s)) { s.edges.forEach(([n, d], i) => this.sim.layerEdge(n, d, s.under[i])); for (const n of s.cells) { w.flags[n] &= ~((def.blocks ? NF.BLOCKED : 0) | (def.hazard ? NF.HAZARD : 0)); this.sim.navChanged(n); } }
    this.sim.out.all({ t: 'structGone', id: s.id }); for (const p of this.sim.players.all.values()) if (p.perch === s.id) { p.node = w.groundCell(p.x, p.z); this.sim.players.letFall(p); } // after structGone: the client must not stand on a deck that is no longer there
  }
  /** take down what has dried, then hang as much raw as there is room for */
  _rack(p, s, def) {
    const [raw, dried] = def.dries; let did = false;
    if (s.stock) { const left = Inv.add(p.inv, dried, s.stock); if (left < s.stock) { s.stock = left; did = true; } }
    const k = Math.min(HOOKS - s.queue, Inv.count(p.inv, raw)); if (k > 0) { if (!s.queue) s.t = 0; Inv.take(p.inv, raw, k); s.queue += k; did = true; }
    if (!did) return s.stock ? 'You cannot carry more' : s.queue >= HOOKS ? 'The rack is full' : s.queue ? 'Not dry yet' : 'You need raw meat to hang';
    p.invDirty = true; this.sim.noise(p.x, p.y, p.z, 'loot', { by: p.id, node: p.node }); this.send(s); return null;
  }
  _spill(s, share) { const c = this.pos(s), L = this.sim.loot; for (const [m, n] of Object.entries(s.got)) { const k = Math.floor(n * share); if (k) L.drop(m, k, null, c.x, s.y, c.z, s.node); } if (s.store) for (const q of s.store) if (q) L.drop(q[0], q[1], q[2], c.x, s.y, c.z, s.node); const D = BUILDABLES[s.def].dries; if (s.queue) L.drop(D ? D[0] : 'log', s.queue, null, c.x, s.y, c.z, s.node); if (D && s.stock) L.drop(D[1], s.stock, null, c.x, s.y, c.z, s.node); this.sim.timber?.spillRack(s, c); }
  demolish(p, id) {
    const s = this.all.get(id); if (!s) return 'Nothing there'; if (this.dist(s, p) > 5) return 'Too far away'; if (!this.friendly(p, s)) return 'That is not yours';
    const c = this.pos(s); this.remove(s); this._spill(s, this.complete(s) ? 0.5 : 1); this.sim.noise(c.x, s.y + 1, c.z, 'hammer', { by: p.id }); return null;
  }
  damage(s, dmg, by = 0) {
    if (!(dmg > 0) || !this.all.has(s.id)) return 0; s.hp -= dmg; const c = this.pos(s);
    if (by && typeof s.owner === 'string') { const a = this.sim.actors.get(by); if (a) this.sim.society.crime('vandal', a, { faction: s.owner, x: c.x, y: s.y, z: c.z }); }
    if (typeof s.owner === 'number') s.hitAt = this.sim.time;
    const left = s.hp / BUILDABLES[s.def].hp; for (const [n, d] of s.edges) this.sim.wearEdge(n, d, left); // what zombies and axes have done to it shows
    if (s.hp <= 0) { this.remove(s); this._spill(s, 0.3); this.sim.noise(c.x, s.y + 1, c.z, 'door_bash', { by }); return 0; }
    this.dirty.add(s); return s.hp;
  }
  friendly(a, s) {
    if (s.owner === a.id || (a.kind === 'npc' && s.owner === a.faction)) return true; const boss = a.kind === 'npc' ? a.boss : a.id;
    return typeof s.owner === 'number' && !!boss && (s.owner === boss || this.sim.players.allied(boss, s.owner));
  }
  walkCost(n, dir, who) { const s = this.edgeOf.get(this.sim.ekey(n, dir)); if (!s || !who) return -1; if (BUILDABLES[s.def].gate && this.friendly(who, s)) return 2; return who.siege ? 8 + s.hp / 90 : -1; }
  setOpen(s, open, by = 0) {
    if (!!s.open === open) return true; if (!open) for (const [n, d] of s.edges) if (this._onEdge(n, d)) return false;
    s.open = open; for (const [n, d] of s.edges) this.sim.layerEdge(n, d, open ? EDGE.DOOR_OPEN : EDGE.STRUCT); const c = this.pos(s); this.sim.noise(c.x, s.y + 1, c.z, 'door', { by, node: s.node }); this.send(s); return true;
  }
  interact(p, id) {
    const s = this.all.get(id); if (!s) return 'Nothing there'; if (p.perch === s.id) { this.climb(p, s); return null; } if (this.dist(s, p) > 3.4) return 'Too far away';
    if (!this.complete(s)) return this.hammer(p, id); const def = BUILDABLES[s.def];
    if (!this.friendly(p, s)) return def.gate ? 'The gate is barred' : 'Locked. It belongs to someone else';
    if (def.logs) return this.sim.timber.rack(p, s); if (def.trap) return this.reset(p, s); if (def.gate) return this.setOpen(s, !s.open, p.id) ? null : 'Someone is in the gateway'; if (def.climb) { this.climb(p, s); return null; }
    if (def.power) {
      if (s.fuel < GEN_TANK - ITEMS.fuel.fuel && (s.fuel < 60 || p.inv[p.slot]?.[0] === 'fuel') && Inv.take(p.inv, 'fuel', 1)) { s.fuel += ITEMS.fuel.fuel; p.invDirty = true; this.send(s); return null; }
      if (!s.on && s.fuel <= 0) return 'Out of fuel'; s.on = !s.on; if (s.on) s.nextNoise = 0; this._power(); this.send(s); return null;
    }
    if (def.dries) return this._rack(p, s, def);
    if (def.grows || def.gives) { const item = def.grows || def.gives; if (!s.stock) return 'Nothing ready yet'; const left = Inv.add(p.inv, item, s.stock); if (left === s.stock) return 'You cannot carry more'; s.stock = left; p.invDirty = true; this.sim.noise(p.x, p.y, p.z, 'loot', { by: p.id, node: p.node }); this.send(s); return null; }
    if (def.converts) { const k = Math.min(12 - s.queue, Inv.count(p.inv, def.converts[0])); if (k > 0) { Inv.take(p.inv, def.converts[0], k); s.queue += k; p.invDirty = true; this.send(s); } }
    if (s.store) { p.openStore = s.id; this.sim.out.to(p.id, { t: 'struct', ...this.view(s, true) }); return null; }
    if (def.cook || (def.light && !def.needs)) { if (def.cook && !s.on) { const c = this.pos(s); if (this.sim.weather.douses(c.x, c.z, s.node)) return 'Too wet to light. It needs a roof over it'; } s.on = !s.on; this.send(s); return null; } if (def.spawn) return 'You can wake up here'; return null;
  }
  climb(p, s) {
    const w = this.sim.world, def = BUILDABLES[s.def];
    if (p.perch === s.id) { const g = this.sim.nav.free(this._beside(s)); p.perch = 0; p.x = w.worldX(g); p.z = w.worldZ(g); p.node = g; p.y = w.nodeY(g, p.x, p.z); } else { const c = this.pos(s); p.perch = s.id; p.x = c.x; p.z = c.z; p.node = w.groundCell(c.x, c.z); p.y = s.y + def.deckY; }
    p.gy = w.nodeY(p.node, p.x, p.z); p.fall = null; this.sim.players.correct(p, true);
  }
  _beside(s) { const w = this.sim.world, set = new Set(s.cells); for (const n of s.cells) for (let d = 0; d < 4; d++) { const m = w.neighbor(n, d); if (m >= 0 && !set.has(m) && w.canPass(n, d)) return m; } return s.cells[0]; }
  /** clamp a perched player to the deck */
  deck(p) { const s = this.all.get(p.perch); if (!s) { p.perch = 0; return; } const c = this.pos(s); p.x = Math.max(c.x - 1.2, Math.min(c.x + 1.2, p.x)); p.z = Math.max(c.z - 1.2, Math.min(c.z + 1.2, p.z)); p.y = s.y + BUILDABLES[s.def].deckY; }
  near(x, z, r, test) { for (const s of this.all.values()) if (this.complete(s) && test(BUILDABLES[s.def], s)) { const c = this.pos(s); if (hyp(c.x, c.z, x, z) < r) return s; } return null; }

  /** Whatever carries people shrugs off a few fists and gives way to a crowd pushing together: the share of zombie id's blow that counts, by how
   *  many struck lately. s is anything with an id (structure, timber support); forget it with mobs.delete(s.id) when it goes. */
  _mob(s, id) { let m = this.mobs.get(s.id); if (!m) this.mobs.set(s.id, m = new Map()); const t = this.sim.time; m.set(id, t); for (const [k, at] of m) if (t - at > MOB_S) m.delete(k); return Math.min(1, m.size / MOB); }

  provider() {
    return {
      edgeHp: (node, dir) => this.edgeOf.get(this.sim.ekey(node, dir))?.hp ?? 0,
      edgeH: (node, dir) => { const s = this.edgeOf.get(this.sim.ekey(node, dir)); return s ? BUILDABLES[s.def].h || 2.6 : 2.6; },
      hitEdge: (node, dir, dmg, id) => { const s = this.edgeOf.get(this.sim.ekey(node, dir)); if (!s || !this.complete(s)) return 0; const def = BUILDABLES[s.def]; if (def.shock && s.on) this.sim.horde.damage(id, def.shock, { knock: 1 }); return this.damage(s, dmg); },
      hitCell: (node, dmg, id) => { const s = this.cellOf.get(node); return s && this.complete(s) ? this.damage(s, BUILDABLES[s.def].deckY ? dmg * this._mob(s, id) : dmg) : 0; },
      hazardAt: node => { const s = this.cellOf.get(node); return s && this.complete(s) ? BUILDABLES[s.def].hazard || 0 : 0; },
    };
  }
  _power() {
    const gens = [], use = [];
    for (const s of this.all.values()) if (this.complete(s)) { const d = BUILDABLES[s.def]; if (d.power && s.on) gens.push({ s, left: d.power, p: this.pos(s) }); else if (d.needs) use.push({ s, n: d.needs, p: this.pos(s) }); }
    for (const u of use) { let g = null, bd = POWER_R; for (const q of gens) { const d = hyp(q.p.x, q.p.z, u.p.x, u.p.z); if (q.left >= u.n && d < bd) { bd = d; g = q; } } const on = !!g; if (g) g.left -= u.n; if (!!u.s.on !== on) { u.s.on = on; this.send(u.s); } }
  }
  /** everything that keeps making noise right now */
  loudSources() { const out = []; for (const s of this.all.values()) { const d = BUILDABLES[s.def]; if (d.noise && s.on && this.complete(s) && (!d.converts || s.queue)) out.push({ s, kind: d.noise, ...this.pos(s) }); } return out; }
  tick(dt) {
    const sim = this.sim, t = sim.time;
    if ((this.tFast -= dt) <= 0) { this.tFast = 0.3; this._fast(); for (const s of this.dirty) this.send(s); this.dirty.clear(); }
    if ((this.tSlow -= dt) > 0) return; this.tSlow = 1;
    for (const s of this.all.values()) {
      if (!this.complete(s)) continue; const def = BUILDABLES[s.def];
      if (def.power && s.on) { s.fuel -= def.fuelUse; if (s.fuel <= 0) { s.fuel = 0; s.on = false; this.send(s); } }
      if (def.converts && s.on && s.queue) { if (++s.t >= SAW_TIME) { s.t = 0; if (!Inv.add(Inv.clone(s.store), def.converts[1], def.converts[2], null, Infinity)) { Inv.add(s.store, def.converts[1], def.converts[2], null, Infinity); s.queue--; this.send(s); this.storeChanged(s); } } }
      if (def.dries && s.queue && ++s.t >= DRY_TIME) { s.t = 0; s.queue--; s.stock += def.dries[2]; this.send(s); }
      if (def.grows && s.stock < 6 && ++s.t >= 300) { s.t = 0; s.stock++; this.send(s); } if (def.gives && s.stock < 4 && ++s.t >= 240) { s.t = 0; s.stock++; this.send(s); }
    }
    this._power();
    for (const q of this.loudSources()) if (t >= (q.s.nextNoise || 0)) { q.s.nextNoise = t + (q.kind === 'radio' ? 8 : 3.5); sim.noise(q.x, q.s.y + 1, q.z, q.kind, { by: 0, node: q.s.node }); }
    if (t >= this.nextMigration) { this.nextMigration = t + 150 + sim.rng.range(0, 120); this._migrate(); }
  }
  /** Distant herds drift toward sustained noise. Only zombies that already exist move; the horde decides which. */
  _migrate() {
    const src = this.loudSources(); if (!src.length || typeof this.sim.horde.lure !== 'function') return;
    const w = new Map(src.map(q => [q, NOISE[q.kind]])), q = this.sim.rng.weighted([...w]); const base = src.filter(o => hyp(o.x, o.z, q.x, q.z) < 60).reduce((a, o) => a + w.get(o), 0);
    const n = this.sim.horde.lure(q.x, q.z, { maxDist: Math.min(600, base * 3), max: Math.round(10 + base / 5) }); if (n) this.migrations++;
  }
  _fast() {
    const h = this.sim.horde, t = this.sim.time;
    for (const s of this.all.values()) {
      const def = BUILDABLES[s.def]; if (def.trap && s.on && this.complete(s)) this._spring(s, def); if (!(def.tin || def.hazard) || !this.complete(s)) continue; let hit = 0; const set = new Set(s.cells), c = this.pos(s);
      h.queryRadius(c.x, c.z, 1.6, id => { if (set.has(h.node[id])) hit++; });
      if (def.hazard && hit) this.damage(s, hit);
      if (def.hazard) for (const a of this.sim.actors.values()) if (a.alive && !a.crouch && set.has(a.node) && a.speed > 1) this.sim.combat.hurt(a, def.hazard * 0.3, { kind: 'spikes' });
      if (def.tin && t >= (s.nextTin || 0)) { for (const a of this.sim.actors.values()) if (a.alive && a.speed > 0.3 && set.has(a.node) && !this.friendly(a, s)) hit++; if (hit) { s.nextTin = t + 6; this.sim.noise(c.x, s.y, c.z, 'tin_alarm', { node: s.node }); } }
    }
  }
  /** a set trap goes off when one of the dead is under it: everything in the footprint takes the log, once */
  _spring(s, def) {
    const h = this.sim.horde, set = new Set(s.cells), c = this.pos(s), under = []; h.queryRadius(c.x, c.z, 1.8, i => { if (h.state[i] !== ZS.DEAD && set.has(h.node[i])) under.push(i); }); if (!under.length) return;
    s.on = false; const by = typeof s.owner === 'number' ? s.owner : 0; for (const i of under) h.damage(i, def.trap, { from: by, knock: 1 }); this.sim.noise(c.x, s.y + .5, c.z, 'door_bash', { node: s.node }); this.send(s);
  }
  /** lifting the log back onto its stick: a moment's work, and it can be heard */
  reset(p, s) {
    if (s.on) return 'It is set already'; const now = this.sim.clock(); if (now < (p.nextHammer || 0)) return null; p.nextHammer = now + 1; s.on = true; this.sim.combat.anim(p, ANIM.WORK, .9); this.sim.noise(p.x, p.y, p.z, 'place', { by: p.id, node: p.node }); this.send(s); return null;
  }
  storeChanged(s) { for (const p of this.sim.players.online()) if (p.openStore === s.id) { if (this.dist(s, p) > 4) p.openStore = 0; else this.sim.out.to(p.id, { t: 'struct', ...this.view(s, true) }); } }
  basesOf(id) { return [...this.all.values()].filter(s => s.owner === id && this.complete(s)); }
  serialize() { return [...this.all.values()].map(({ edges, cells, nextNoise, nextTin, ...s }) => ({ ...s, edges, cells })); }
  restore(list) { for (const s of list) { if (!BUILDABLES[s.def]) throw new Error(`unknown structure ${s.def} in save`); if (s.store) Inv.check(s.store, `struct ${s.id}`); this._index(s); if (this.complete(s)) this._apply(s); } }
}
