// The horde: every zombie in the world, from creation to death. Nothing here ever adds one.
//   senses.js  hearing, sight, moans, agitation      motion.js  what an awake body does each tick
//   combat.js  damage, rays, blasts, fire            flow.js    paths     population.js  who starts where
// Events passed to on() are for playback and gameplay. Zombies already hear their own moans, glass and door
// bashing: do not feed those events back into noise() (an echo of one is recognised and ignored).
import { ZS, ZT, ZSPEED, NF, EDGE, N, HALF, DX, DZ } from '../../shared/constants.js';
import { World } from '../../shared/world.js';
import { RNG } from '../../shared/rng.js';
import { Nav, N2 } from './nav.js';
import { Field, Solver, Coarse, COST } from './flow.js';
import { Spatial, CH, CHN, chunkOf } from './spatial.js';
import { populate, forbidden } from './population.js';
import { senses } from './senses.js';
import { motion } from './motion.js';
import { combat } from './combat.js';
import { swarm } from './swarm.js';

export const MODE = { CALM: 0, TURN: 1, SEEK: 2, SEARCH: 3 };
export const PH = { NONE: 0, FALL: 1, GETUP: 2, STAGGER: 3 };
export const SLOTS = 24, FIELD_R = 128, NEAR_R = 44, HP = [100, 80, 60, 260, 70]; // by ZT: walker, runner, crawler, brute, screamer
const POPS_PER_TICK = 24000, POPS_SLICE = 4000, FIELD_MS = 6, RING = 512, NOISES = 1024;

export class Horde {
  /** opts: { seed, rng, on, count = target population, place = [{x,z,y?,type?}] explicit starting bodies instead of populate(),
   *          fluid = true: far and packed crowds move as one body (swarm.js); false keeps every zombie an individual everywhere } */
  constructor(world, opts = {}) {
    this.world = world; this.nav = new Nav(world); this.on = opts.on || (() => {});
    this.rng = opts.rng && typeof opts.rng.next === 'function' ? opts.rng : new RNG((opts.seed ?? world.seed ?? 1) + 4242);
    let pop = opts._pop;
    if (!pop && opts.place) pop = { node: Int32Array.from(opts.place, p => world.nodeAt(p.x, p.z, p.y ?? -1e9)), type: Uint8Array.from(opts.place, p => p.type ?? 0), herd: new Int16Array(opts.place.length).fill(-1), herds: [], pos: opts.place };
    if (!pop) pop = populate(world, this.nav, new RNG((opts.seed ?? world.seed ?? 1) + 991), opts.count);
    const n = this.count = pop.node.length, F = () => new Float32Array(n), I = () => new Int32Array(n), B = () => new Uint8Array(n); this.alive = n;
    // --- public, index = zombie id
    this.x = F(); this.y = F(); this.z = F(); this.yaw = F(); this.vx = F(); this.vz = F(); this.vy = F(); this.hp = F(); this.speed = F();
    this.state = B(); this.type = Uint8Array.from(pop.type); this.flags = B(); this.maim = B(); this.legHurt = F(); this.armHurt = F(); this.node = Int32Array.from(pop.node); this.target = I().fill(-1); // actor id
    // --- private
    this.mode = B(); this.hop = B(); this.ph = B(); this.phT = F(); this.heat = F(); this.until = F(); this.wakeT = F(); this.moanT = F(); this.moanCd = F();
    this.slot = new Int8Array(n).fill(-1); this.slotGen = new Uint16Array(n); this.spread = F(); this.gx = F(); this.gz = F(); this.hasGoal = B(); this.goalT = F();
    this.atkT = F(); this.atkCd = F(); this.lungeT = F(); this.lungeCd = F(); this.atkKind = B(); this.atkA = I(); this.atkD = B(); this.vaultT = F(); this.fallY = F(); this.burnT = F(); this.hitT = F(); this.last = F();
    this.side = new Int8Array(n); this.rand = F(); this.stuck = F(); this.stuckX = F(); this.stuckZ = F(); this.stuckT = F(); this.herdN = I(); this.jamT = F(); this.flank = B(); this.exitQ = new Int8Array(n).fill(-1); this.mx = F(); this.mz = F(); this.px = 0; this.pz = 0; this.press = new Int16Array(n).fill(-1); this.pressT = F(); this.rank = F(); this.herd = Int16Array.from(pop.herd);
    this.pendAt = new Float32Array(n); this.pendN = new Int16Array(n).fill(-1); this.pendC = F(); this.pendClear = F(); this.pendNext = I();
    this.droneKey = I(); this.droneN = B(); this.droneT = F();
    this.act = I(); this.actN = 0; this.actPos = I().fill(-1);
    this.sp = new Spatial(world.nodeCount, n);
    this.now = 0; this.tickN = 0; this.night = 0; this.haze = 1; this.cover = 1; this.watch = null; this.notes = new Map(); this.provider = null; this.actors = new Map(); this.actorList = []; this.herds = pop.herds; this.herdI = 0;
    this.doorHp = new Map(); this.fires = []; this.piles = []; this.pileOf = new Map(); this.pileFree = [];
    this.ringHead = new Int32Array(RING).fill(-1); this.ringPos = 0; this.noises = Array.from({ length: NOISES }, () => ({ x: 0, y: 0, z: 0, node: 0, r: 0, heat: 0, relay: false, slot: -1, gen: 0, kind: '', src: -1 })); this.noiseI = 0;
    this.echo = Array.from({ length: 24 }, () => ({ x: 0, z: 0, k: '', t: -9 })); this.echoI = 0;
    this.moanTokens = 8; this.glassTokens = 6; this.moansSince = 0; this.rays = 0;
    const nb = world.buildings.length; this.bAwake = new Uint16Array(nb); this.bPresent = new Uint16Array(nb); this.bLevel = new Float32Array(nb); this.bSent = new Float32Array(nb); this.bSentT = new Float32Array(nb).fill(-9); this.bRelease = new Float32Array(nb); this.bLastAwake = new Float32Array(nb).fill(-99);
    this.solver = new Solver(this.nav, this.sp.occ); this.solverB = new Solver(this.nav, this.sp.occ); this.solving = null; this.exitF = new Map(); this.exitWant = null; this.exitBudget = 0; this.coarse = new Coarse(this.nav); this.coarseBudget = 0;
    this.slots = Array.from({ length: SLOTS }, (_, i) => ({ i, used: false, gen: 0, actor: false, members: [], x: 0, y: 0, z: 0, node: 0, sx: 0, sz: 0, snode: -1, b: -1, src: -1, lastUse: 0, resp: 0, dirty: false, F: new Field(), N: new Field(), nx: 0, nz: 0, nnode: -1, C: null }));
    this.chunkLod = new Uint8Array(CHN * CHN).fill(3); this._swarmInit(n); this.fluidOn = opts.fluid !== false; this.tmp = [0, 0]; this.load = 0; this.tickMs = 0; this.lastMs = 0;
    this.fenceCost = (nd, d) => this._climbCost(nd, d); this.structCost = (nd, d) => this._structCost(nd, d); this.doorCost = (nd, d) => { const hp = this.doorHp.get(this.edgeKey(nd, d)); return COST.door * (hp === undefined ? 1 : 0.3 + 0.7 * hp / 120); };
    for (let i = 0; i < n; i++) {
      const nd = this.node[i], p = pop.pos ? pop.pos[i] : null, r = this.rng; this.rand[i] = r.next(); this.side[i] = r.next() < 0.5 ? 1 : -1;
      this.x[i] = p ? p.x : this.nav.wx(nd) + r.range(-0.15, 0.15); this.z[i] = p ? p.z : this.nav.wz(nd) + r.range(-0.15, 0.15);
      this.y[i] = this.nav.groundY(nd, this.x[i], this.z[i]); this.yaw[i] = r.range(-Math.PI, Math.PI); this.hp[i] = HP[this.type[i]]; this.sp.put(i, nd, this.x[i], this.z[i]);
      if (world.bOf[nd] >= 0) this.state[i] = ZS.DORMANT; else { this.state[i] = ZS.WANDER; this._activate(i); }
      if (world.bOf[nd] >= 0) this.bPresent[world.bOf[nd]]++;
    }
  }
  _activate(i) { if (this.actPos[i] < 0) { this.actPos[i] = this.actN; this.act[this.actN++] = i; this.last[i] = this.now; } }
  _sleep(i) { const p = this.actPos[i]; if (p < 0) return; const q = this.act[--this.actN]; this.act[p] = q; this.actPos[q] = p; this.actPos[i] = -1; }

  /** hooks: hitEdge(node,dir,dmg,id), hitCell(node,dmg,id), hazardAt(node). Optional extras: edgeHp(node,dir), edgeH(node,dir) wall height */
  setStructProvider(p) { this.provider = p; }
  /** 1 on a clear day, less in fog and rain: how much of their range they see outdoors */
  setHaze(v) { this.haze = v < .2 ? .2 : v > 1 ? 1 : v; }
  setNight(v) { this.night = v < 0 ? 0 : v > 1 ? 1 : v; }
  /** the share of its reach a noise keeps in this rain and wind, for the calls the dead pass on (everything else arrives already cut: sim.noise) */
  setCover(v) { this.cover = v < .3 ? .3 : v > 1 ? 1 : v; }
  /** the hearing view: note what the dead near these spots hear. null or nothing turns it off */
  setWatch(spots) { this.watch = spots?.length ? spots : null; if (!this.watch) this.notes.clear(); }
  takeNotes() { const list = [...this.notes.values()]; this.notes.clear(); return list; }
  _structCost(n, d) {
    const p = this.provider, hp = p && p.edgeHp ? p.edgeHp(n, d) : 600, brk = 8 + (hp > 0 ? hp : 0) / 22;
    return Math.min(130, this.world.bOf[n] >= 0 ? brk : Math.min(brk, this._climbCost(n, d)));
  }
  /** a wall is a long detour until there are enough bodies to climb it; where a ramp is growing it gets cheap, which draws more */
  _climbCost(n, d) {
    if (!this._big) return COST.fence; const q = this.pileOf.get(n * 4 + d), p = q === undefined ? null : this.piles[q];
    return p && p.wall < Infinity ? 30 - 25 * Math.min(1, p.h / p.wall) : 30;
  }
  /** one key for both sides of an edge */
  edgeKey(n, d) { if (d === 0 || d === 3) { const m = this.nav.nbr(n, d); if (m >= 0 && !(n >= N2 && m < N2)) return m * 4 + ((d + 2) & 3); } return n * 4 + d; }

  invalidateNav(x, z) {
    const cx = x + HALF, cz = z + HALF;
    for (const s of this.slots) if (s.used && s.F.ready && cx >= s.F.x0 && cz >= s.F.z0 && cx < s.F.x0 + s.F.w && cz < s.F.z0 + s.F.d) s.dirty = true;
    const b = this.world.bOf[this.world.groundCell(x, z)]; if (b >= 0) for (let q = 0; q < 8; q++) { const e = this.exitF.get(b * 8 + q); if (e) e.time = -99; }
  }

  tick(dt, time, actors = []) {
    const t0 = performance.now(); this.now += dt; this.tickN++; this.rays = 140; this.exitBudget = 1; this.coarseBudget = 1;
    this.moanTokens = Math.min(12, this.moanTokens + dt * 10); this.glassTokens = Math.min(8, this.glassTokens + dt * 6);
    this._syncActors(actors); this._hearDue(); this._look();
    this._herds(); this._fields(); this._fire(dt); this._fluid(); this._bodies(dt);
    if (this.tickN % 5 === 0) { this._piles(0.25 * dt * 20); this._agitate(); }
    this.lastMs = performance.now() - t0; this.tickMs += (this.lastMs - this.tickMs) * 0.05;
    // under pressure bodies think less often instead of the server falling behind
    if (this.tickN % 20 === 0) { if (this.tickMs > 11 && this.load < 2) this.load++; else if (this.tickMs < 6 && this.load > 0) this.load--; }
  }

  _syncActors(list) {
    const L = this.actorList; L.length = 0;
    for (const a of list) {
      if (a.alive === false || a.hp <= 0) continue;
      let r = this.actors.get(a.id);
      if (!r) this.actors.set(a.id, r = { id: a.id, x: 0, y: 0, z: 0, node: 0, speed: 0, crouch: false, light: 0, visible: true, lx: 0, ly: 0, lz: 0, ln: 0, seenT: -99, slot: -1, gen: 0, stamp: 0, lookT: this.now + this.rng.next() * 0.25 });
      r.x = a.x; r.y = a.y; r.z = a.z; r.node = a.node ?? this.world.nodeAt(a.x, a.z, a.y); r.speed = +a.speed || 0; r.crouch = !!a.crouch; r.light = +a.light || 0; r.visible = a.visible !== false; r.stamp = this.tickN; L.push(r);
    }
    if (this.actors.size > L.length) for (const [id, r] of this.actors) if (r.stamp !== this.tickN) this.actors.delete(id);
    if (this.tickN % 10 === 1) {
      // 0: within 2 chunks of a player (about 32-48 m), every tick; 1: within 4, individuals; 2: within 7, the awake flow; 3: beyond
      const C = this.chunkLod; C.fill(3);
      for (const r of L) { const c = chunkOf(r.x, r.z), cx = c % CHN, cz = (c / CHN) | 0; for (let j = -7; j <= 7; j++) for (let i = -7; i <= 7; i++) { const q = cx + i, w = cz + j; if (q < 0 || w < 0 || q >= CHN || w >= CHN) continue; const m = Math.max(Math.abs(i), Math.abs(j)), v = m <= 2 ? 0 : m <= 4 ? 1 : 2; if (v < C[w * CHN + q]) C[w * CHN + q] = v; } }
    }
  }

  // --- attractors: shared goals, each with one flow field -------------------------------------------------
  _newSlot(actor, x, y, z, node) {
    let s = null; for (const q of this.slots) if (!q.used) { s = q; break; }
    if (!s) { // recycle the least interesting one; its followers fall back to searching where they are
      let bv = Infinity; for (const q of this.slots) { const v = q.resp * 4 - (this.now - q.lastUse) + (q.actor ? 60 : 0); if (v < bv) { bv = v; s = q; } }
    }
    s.used = true; s.gen = (s.gen + 1) & 0xffff; s.actor = actor; s.members.length = 0; s.src = -1; s.resp = 0; s.dirty = false; s.F.ready = false; s.N.ready = false; s.C = null; s.snode = -1; s.lastUse = this.now;
    this._place(s, x, y, z, node); return s;
  }
  _place(s, x, y, z, node) { s.x = x; s.y = y; s.z = z; s.node = node; s.b = this.world.bOf[node]; }
  _slotOk(i) { const s = this.slot[i]; return s >= 0 && this.slots[s].used && this.slots[s].gen === this.slotGen[i]; }
  _join(i, s) { this.slot[i] = s.i; this.slotGen[i] = s.gen; s.lastUse = this.now; s.resp++; }
  _actorSlot(r) {
    let s = r.slot >= 0 ? this.slots[r.slot] : null;
    if (s && (!s.used || s.gen !== r.gen)) s = null;
    if (s && s.members.length > 1 && s.members[0] !== r && Math.hypot(s.x - r.lx, s.z - r.lz) > 12) { s.members.splice(s.members.indexOf(r), 1); s = null; }
    if (!s) {
      const f = this.nav.floor(r.ln), b = this.world.bOf[r.ln];
      for (const q of this.slots) if (q.used && q.actor && q.b === b && this.nav.floor(q.node) === f && Math.hypot(q.x - r.lx, q.z - r.lz) < 7) { s = q; break; }
      if (!s) s = this._newSlot(true, r.lx, r.ly, r.lz, r.ln);
      s.members.push(r); r.slot = s.i; r.gen = s.gen;
    }
    if (s.members[0] === r) this._place(s, r.lx, r.ly, r.lz, r.ln);
    s.lastUse = this.now; return s;
  }
  _fields() {
    if (this.tickN % 10 === 0) {
      for (const s of this.slots) s.resp = 0;
      for (let k = 0; k < this.actN; k++) { const i = this.act[k]; if (this.mode[i] >= MODE.TURN && this.mode[i] <= MODE.SEEK && this._slotOk(i)) this.slots[this.slot[i]].resp++; }
      for (const s of this.slots) if (s.used) {
        if (s.actor) s.members = s.members.filter(r => this.actors.get(r.id) === r);
        if (s.resp > 0) s.lastUse = this.now; else if (this.now - s.lastUse > 6) s.used = false;
      }
    }
    const S = this.solver, t0 = performance.now(), late = () => performance.now() - t0 > FIELD_MS; let budget = this.load > 1 ? POPS_PER_TICK * 0.6 : POPS_PER_TICK;
    for (let g = 0; g < 4 && budget > 0 && !late(); g++) {
      if (!S.busy) {
        // two jobs per attractor: the wide field, and for moving actors a small one round them that is cheap to keep fresh
        let best = null, bp = 0, small = false;
        for (const s of this.slots) if (s.used) {
          const F = s.F, age = this.now - F.time, moved = Math.abs(s.x - s.sx) + Math.abs(s.z - s.sz) > 1.5 || (s.snode !== s.node && s.b >= 0); let p = 0, near = false;
          if (!F.ready) p = 1000 + s.resp; else if (moved && (!s.actor || age > 2.5 || s.b !== F.b)) p = 50 + age * 25 + s.resp * 0.05; else if (s.dirty && age > 0.4) p = 40 + age * 10; else if (s.resp > 60 ? age > 2.5 : age > 9) p = age;
          if (s.actor && F.ready && s.resp > 0 && (Math.abs(s.x - s.nx) + Math.abs(s.z - s.nz) > 1.2 || s.nnode !== s.node && s.b >= 0)) { const q = 60 + (this.now - Math.max(F.time, s.N.time)) * 80; if (q > p) { p = q; near = true; } }
          if (p > bp) { bp = p; best = s; small = near; }
        }
        if (!best) return;
        const s = best, cx = this.nav.cx(s.node), cz = this.nav.cz(s.node), seeds = [s.node, 0], R = small ? NEAR_R : FIELD_R;
        for (const r of s.members) if (r.ln !== s.node) seeds.push(r.ln, 0);
        this._big = s.resp >= 60; this.solving = s; this.solvingGen = s.gen; this.solvingInto = small ? s.N : s.F; s.nx = s.x; s.nz = s.z; s.nnode = s.node;
        if (!small) { s.dirty = false; s.sx = s.x; s.sz = s.z; s.snode = s.node; }
        S.start({ x0: cx - R, z0: cz - R, x1: cx + R, z1: cz + R, b: s.b, seeds, fenceCost: this.fenceCost, structCost: this.structCost, doorCost: this.doorCost });
      }
      for (;;) { const before = S.pops, done = S.run(Math.min(budget, POPS_SLICE)); budget -= S.pops - before; if (done) break; if (budget <= 0 || late()) return; } // the solver picks up where it stopped
      const s = this.solving; if (s.gen === this.solvingGen && s.used) S.finish(this.solvingInto, this.now); else S.finish(this._junk ||= new Field(), this.now);
    }
  }
  /** ways out of building b for someone heading towards direction dx,dz. null until solved (one per tick) */
  _exitField(b, dx, dz, i) {
    const an = Math.atan2(dx, dz); let q = Math.round(an / (Math.PI / 4)) & 7; const was = this.exitQ[i];
    if (was >= 0 && was !== q && Math.cos(an - was * Math.PI / 4) > 0.75) q = was; else this.exitQ[i] = q; // nobody dithers between two ways out
    const key = b * 8 + q; let F = this.exitF.get(key);
    if (F && (this.now - F.time < 3 || this.exitBudget <= 0)) return F;
    if (this.exitBudget <= 0) return null;
    this.exitBudget--; const B = this.world.buildings[b], a = q * Math.PI / 4, ux = Math.sin(a), uz = Math.cos(a), seeds = [], half = Math.abs(ux) * B.w / 2 + Math.abs(uz) * B.d / 2;
    const seed = (x, z) => { const n = z * N + x; if (!(this.world.flags[n] & 1) && this.world.bOf[n] < 0) seeds.push(n, 0.3 * Math.max(0, half + 1 - ((x + 0.5 - B.x - B.w / 2) * ux + (z + 0.5 - B.z - B.d / 2) * uz))); };
    for (let x = B.x; x < B.x + B.w; x++) { seed(x, B.z - 1); seed(x, B.z + B.d); } for (let z = B.z; z < B.z + B.d; z++) { seed(B.x - 1, z); seed(B.x + B.w, z); }
    this._big = true; const S = this.solverB; S.start({ x0: B.x - 1, z0: B.z - 1, x1: B.x + B.w + 1, z1: B.z + B.d + 1, b, seeds, structCost: this.structCost, doorCost: this.doorCost, fenceCost: this.fenceCost }); S.run(1e9);
    if (!F) this.exitF.set(key, F = new Field()); S.finish(F, this.now); return F;
  }
  _coarseDir(s, x, z, out) {
    if (!s.C || Math.abs(s.C.sx - s.x) + Math.abs(s.C.sz - s.z) > 30) { if (this.coarseBudget > 0) { this.coarseBudget--; s.C = this.coarse.solve(s.x, s.z); } else if (!s.C) return false; }
    return this.coarse.dir(s.C, x, z, out);
  }

  // --- loose herds drifting between nearby open spots
  _herds() {
    const H = this.herds; if (!H.length) return;
    for (let k = 0; k < 4; k++) {
      const h = H[this.herdI = (this.herdI + 1) % H.length]; if (this.now < h.t) continue; h.t = this.now + this.rng.range(25, 80);
      for (let q = 0; q < 6; q++) {
        const a = this.rng.range(0, 6.283), d = this.rng.range(8, 34), x = h.x + Math.cos(a) * d, z = h.z + Math.sin(a) * d;
        if (Math.hypot(x - h.hx, z - h.hz) > 60 || forbidden(this.world, x, z)) continue;
        const n = this.world.groundCell(h.x - HALF, h.z - HALF); if (this.world.bOf[n] >= 0 || this.nav.walk(n, h.x - HALF, h.z - HALF, x - HALF, z - HALF) < 0) continue;
        h.x = x; h.z = z; h.n = (h.n || 0) + 1; break;
      }
    }
  }

  serialize() {
    const n = this.count, R = 16, b = new ArrayBuffer(n * R), v = new DataView(b);
    for (let i = 0, o = 0; i < n; i++, o += R) {
      v.setInt16(o, Math.round(this.x[i] * 32), true); v.setInt16(o + 2, Math.round(this.y[i] * 32), true); v.setInt16(o + 4, Math.round(this.z[i] * 32), true); v.setInt32(o + 6, this.node[i], true);
      v.setUint8(o + 10, this.type[i] | this.maim[i] | (this.state[i] === ZS.DEAD ? 128 : 0)); v.setUint8(o + 11, Math.max(0, Math.min(255, Math.ceil(this.hp[i])))); v.setInt16(o + 12, this.herd[i], true); v.setInt16(o + 14, Math.round(this.yaw[i] * 1000), true);
    }
    return { v: 1, n, z: Buffer.from(b).toString('base64'), herds: this.herds.map(h => [Math.round(h.x), Math.round(h.z), Math.round(h.hx), Math.round(h.hz)]), doors: [...this.doorHp] };
  }
  /** Everyone is where they were. Survivors come back calm; the dead stay dead. */
  static restore(world, data, opts = {}) {
    if (!data || data.v !== 1) throw new Error('horde save: unknown version ' + (data && data.v));
    const n = data.n, raw = Buffer.from(data.z, 'base64'); if (raw.length !== n * 16) throw new Error('horde save: truncated');
    const v = new DataView(raw.buffer, raw.byteOffset, raw.length), node = new Int32Array(n), type = new Uint8Array(n), herd = new Int16Array(n), pos = [];
    for (let i = 0, o = 0; i < n; i++, o += 16) { node[i] = v.getInt32(o + 6, true); type[i] = v.getUint8(o + 10) & 15; herd[i] = v.getInt16(o + 12, true); pos.push({ x: v.getInt16(o, true) / 32, z: v.getInt16(o + 4, true) / 32 }); }
    const H = new Horde(world, { ...opts, _pop: { node, type, herd, pos, herds: data.herds.map(h => ({ x: h[0], z: h[1], hx: h[2], hz: h[3], t: 0 })) } });
    // a loaded world may already carry player structures: compare with a pristine one to tell them from trees and cars
    H.nav.natural = Nav.blockedBy(new World(world.seed));
    for (let i = 0, o = 0; i < n; i++, o += 16) {
      // keep quantised positions inside their cell
      const cx = H.nav.cx(node[i]) - HALF, cz = H.nav.cz(node[i]) - HALF; H.x[i] = Math.min(cx + 0.999, Math.max(cx, H.x[i])); H.z[i] = Math.min(cz + 0.999, Math.max(cz, H.z[i])); H.sp.put(i, node[i], H.x[i], H.z[i]);
      H.y[i] = H.nav.groundY(node[i], H.x[i], H.z[i]); H.hp[i] = v.getUint8(o + 11); H.yaw[i] = v.getInt16(o + 14, true) / 1000; H.maim[i] = H.flags[i] = v.getUint8(o + 10) & 48;
      if (v.getUint8(o + 10) & 128) { H.y[i] = v.getInt16(o + 2, true) / 32; H._bury(i); }
    }
    for (const [k, hp] of data.doors || []) H.doorHp.set(k, hp);
    return H;
  }
  stats() {
    let awake = 0, chasing = 0; for (let k = 0; k < this.actN; k++) { const i = this.act[k]; if (this.mode[i] > 0) awake++; if (this.state[i] === ZS.CHASE || this.state[i] === ZS.ATTACK || this.state[i] === ZS.CLIMB) chasing++; }
    let fields = 0; for (const s of this.slots) if (s.used) fields++;
    return { alive: this.alive, dead: this.count - this.alive, awake, chasing, fields, fluid: this.fluidN, tickMs: this.tickMs, load: this.load };
  }
}
Object.assign(Horde.prototype, senses, motion, combat, swarm);
export { ZS, ZT, ZSPEED, NF, EDGE, DX, DZ, CH };
