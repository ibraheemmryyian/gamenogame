// Freeform timber, authoritative side: who carries what, what stands, what falls. The rules of shape and support live in shared/timber.js.
// Wood is always in exactly one place: this.T.pieces, this.loose, a player's carry list or an inventory. Each move between them is one call.
import { N, HALF, NF, SPEED, ZS } from '../../shared/constants.js';
import { ITEMS } from '../../shared/items.js';
import { BUILDABLES } from '../../shared/buildables.js';
import { ANIM } from '../../shared/protocol.js';
import { Timber, view, viewLoose, mass, load, segSeg, looseEnds, cutPiece, cutOut, openingAt, R, PT, QL, HP, BLOWS, CARRY, REACH } from '../../shared/timber.js';
import { weigh, capacity, GROAN } from './strain.js';
import * as Inv from './inv.js';
import { held, eyeY } from './combat.js';
import { hyp } from './util.js';

const MY_PLANS = 80, MAX_PLANS = 1500;
// the log sled: two full logs lashed together, a load of SLED_HOLD (sixteenths of a log, as mass() counts) and a rope to drag it by
const SLED_HOLD = 128, SLED_FRAME = 32, SLED_HALF = QL * 2, SLED_ARM = 2.4, SLED_TRAIL = 2.3, SLED_LOST = 7, MY_SLEDS = 2, MAX_SLEDS = 60;
/** how far somebody is from a sled: it is as long as a log, so measure to its middle line */
const sledAway = (s, p) => { const fx = Math.sin(s.yaw), fz = Math.cos(s.yaw), t = Math.max(-SLED_HALF, Math.min(SLED_HALF, (p.x - s.x) * fx + (p.z - s.z) * fz)); return hyp(s.x + fx * t, s.z + fz * t, p.x, p.z); };
const sledMass = s => s.load.reduce((n, c) => n + mass(c), 0);
/** what a dragged sled costs the one pulling it, shaped like load() for logs on the shoulder */
export const sledDrag = s => { const slow = Math.round((.2 + .25 * sledMass(s) / SLED_HOLD) * 100) / 100; return { slow, max: 3 * (1 - slow) * 1.25 }; };
const sledView = s => ({ id: s.id, x: +s.x.toFixed(2), y: +s.y.toFixed(2), z: +s.z.toFixed(2), yaw: +s.yaw.toFixed(3), load: s.load, by: s.by, own: s.own, ...(s.cr ? { cr: s.cr } : {}) });
const BRACE = { scrap: 1, nails: 4 }, maxHp = q => HP[q.k] * (q.rf ? 2 : 1);
const planView = q => ({ id: q.id, k: q.k, q: q.q, a: q.a, b: q.b, ...(q.u ? { u: q.u } : {}), own: q.own, ...(q.cr ? { cr: q.cr } : {}) });
const ARM = 3.1, MAX_PIECES = 6000, PILE_R = 3.6, FOOT_SHARE = .55, OUT_OF_REACH = 1.35, THROW = 5.2;
const item = c => ({ k: c.k, q: c.q, ...(c.sp ? { sp: 1 } : {}) });
const add = (a, b, k) => [a[0] + b[0] * k, a[1] + b[1] * k, a[2] + b[2] * k];

export class TimberYard {
  constructor(sim) { this.sim = sim; this.T = new Timber(sim.world); this.plans = new Map(); this.unweighed = new Set(); this.strain = new Map(); this.tStrain = 0; this.sleds = new Map(); this.tSled = 0; this.loose = new Map(); this.cuts = new Map(); this.falling = new Map(); this.hurtHp = new Set(); this.helping = new Map(); this.later = []; this.moved = false; this.tHp = 0; this.stats = { fell: 0, broken: 0 }; }
  carry(p) { return p.carry ||= []; }
  say(m) { if (this.sim.ready) this.sim.out.all({ t: 'timber', ...m }); }
  snapshot() { const carry = {}; for (const p of this.sim.players.all.values()) if (p.carry?.length && this.sim.actors.has(p.id)) carry[p.id] = p.carry; return { t: 'timber', full: true, pieces: [...this.T.pieces.values()].map(view), loose: [...this.loose.values()].map(viewLoose), carry, plans: [...this.plans.values()].map(planView), sleds: [...this.sleds.values()].map(sledView), stress: this._stressView(), help: Object.fromEntries([...this.helping].map(([id, h]) => [h.to, id])) }; }
  showCarry(p) { this.say({ carry: { [p.id]: this.carry(p) } }); }
  /** every sixteenth of a log there is, for tests and /health */
  wood() { let n = 0; for (const p of this.T.pieces.values()) n += mass(p); for (const l of this.loose.values()) n += mass(l); for (const p of this.sim.players.all.values()) for (const c of p.carry || []) n += mass(c); for (const s of this.sleds.values()) n += SLED_FRAME + sledMass(s); for (const s of this.sim.structs.all.values()) n += (s.logs || 0) * 16; return n; }

  // --- requests. handle() answers undefined when the message is none of its business, else an error text or null
  handle(p, m) {
    if (this.helping.has(p.id)) { // the far end of a log is in your arms
      if (m.t === 'fire' || m.t === 'throw' || m.t === 'melee' || m.t === 'reload') return null;
      if (m.t === 'tpick' || m.t === 'tplace' || m.t === 'ttake' || m.t === 'tcut' || m.t === 'tfix' || m.t === 'tdoor' || m.t === 'tdrop' || m.t === 'hammer' || m.t === 'tbrace' || m.t === 'tsled') { this.unhelp(p.id); if (m.t === 'tdrop') return null; }
    }
    switch (m.t) {
      case 'tlift': return this.lift(p, m.id);
      case 'tpick': return this.pick(p, m.id); case 'tplace': return this.place(p, m.p); case 'tplan': return this.plan(p, m.p); case 'tunplan': return this.unplan(p, m.id); case 'tdrop': return this.drop(p, m); case 'tcut': return this.cut(p, m); case 'ttake': return this.take(p, m.id); case 'tdoor': return this.door(p, m.id); case 'tfix': return this.fix(p, m.id); case 'tbrace': return this.brace(p, m.id); case 'tsled': return this.sled(p, m);
      case 'fire': case 'throw': case 'melee': case 'reload': return p.carry?.length || p.sled ? null : undefined; // both arms are full
      case 'hammer': return this.hammer(p, m.id); case 'interact': if (m.kind === 'struct') this.feedMill(p, m.id); return undefined;
    } return undefined;
  }
  reach(p, a, b, far) { const y = eyeY(p); return segSeg(a, b, [p.x, y - .8, p.z], [p.x, y, p.z]).d <= far; }
  room(p, k) { const c = this.carry(p); return c.length && c[0].k !== k ? 0 : CARRY[k] - c.length; }
  pick(p, id) {
    const l = this.loose.get(id), now = this.sim.clock(); if (!l) return 'Someone else has it already'; if (p.sled) return 'Let go of the sled first'; if (now < (p.nextLift || 0)) return null; if (!this.reach(p, ...looseEnds(l), ARM)) return 'Too far away'; let n = this.room(p, l.k); if (n < 1) return this.carry(p)[0].k !== l.k ? 'Put down what you carry first' : 'You cannot shoulder more';
    p.nextLift = now + .35; const got = [l]; if (l.k === 'plank') for (const q of this.loose.values()) if (got.length < Math.min(n, 4) && q !== l && q.k === 'plank' && q.q === l.q && hyp(q.x, q.z, l.x, l.z) < 1.3 && Math.abs(q.y - l.y) < .8) got.push(q); // a stack of boards comes up together
    for (const q of got) { this.loose.delete(q.id); this.cuts.delete(q.id); p.carry.push(item(q)); } this.sim.combat.anim(p, ANIM.USE, .45); this.sim.noise(p.x, p.y, p.z, 'loot', { by: p.id, node: p.node }); this.say({ lgone: got.map(q => q.id), carry: { [p.id]: p.carry }, why: 'pick', by: p.id }); return null;
  }
  place(p, m) {
    const c = this.carry(p), now = this.sim.clock(); if (now < (p.nextLay || 0)) return null; if (!m || typeof m !== 'object') return 'Unknown piece'; const door = m.k === 'door', P = { k: m.k, q: door ? 4 : m.q, a: m.a, b: m.b }; if (m.k === 'plank') P.u = m.u; if (door) { P.h = m.h; P.open = false; }
    const want = door ? 4 : 1, idx = []; for (let i = c.length - 1; i >= 0 && idx.length < want; i--) if (c[i].k === (door ? 'plank' : P.k) && c[i].q === P.q) idx.push(i); if (idx.length < want) return door ? 'A door takes four full planks' : 'You are not holding that'; if (this.T.pieces.size >= MAX_PIECES) return 'There is no more room for timber in this valley';
    if (c[idx[0]].sp) P.sp = 1; const why = this.T.check(P); if (why) return why; if (!this.reach(p, P.a, door ? add(P.b, [0, 1, 0], 1) : P.b, REACH)) return 'Too far away';
    for (const a of this.sim.actors.values()) if (a.alive && !a.perch && Math.abs(a.x - P.a[0]) < 5 && Math.abs(a.z - P.a[2]) < 5 && this.T.blocksBody(P, a)) return a === p ? 'You are standing there' : 'Someone is standing there'; const h = this.sim.horde, mid = [(P.a[0] + P.b[0]) / 2, 0, (P.a[2] + P.b[2]) / 2]; let dead = false; h?.queryRadius(mid[0], mid[2], 2.4, i => { if (h.state[i] !== ZS.DEAD && this.T.blocksBody(P, { x: h.x[i], y: h.y[i], z: h.z[i] }, .2)) dead = true; }); if (dead) return 'The dead are in the way';
    for (const i of idx) c.splice(i, 1); p.nextLay = now + .3; const q = this._add({ ...P, own: p.id, ...(p.crew ? { cr: p.crew } : {}) }); /* a crew member builds for the crew */ if (!p.record.built.includes('wall')) this.sim.players.note(p, r => r.built.push('wall')); /* a wall of real logs counts on the road */ this.sim.combat.anim(p, ANIM.WORK, .5); const loud = P.k !== 'log' || (!q.up && !q.flat) || q.peg; /* spiked or nailed to a house is hammered in */ this.sim.noise(mid[0], (P.a[1] + P.b[1]) / 2, mid[2], loud ? 'hammer' : 'place', { by: p.id, node: this.sim.world.groundCell(mid[0], mid[2]) }); this._steady(); this.say({ pieces: [view(q)], carry: { [p.id]: c }, why: 'place', by: p.id }); this._filled(q); return null;
  }
  // --- marking out: a plan is a piece that is not there yet. Anyone with the wood can fill it; no wood moves until they do
  plansNear(P) { return [...this.plans.values()].filter(q => Math.abs(q.a[0] - P.a[0]) < 8 && Math.abs(q.a[2] - P.a[2]) < 8); }
  plan(p, m) {
    const now = this.sim.clock(); if (now < (p.nextMark || 0)) return null; if (!m || (m.k !== 'log' && m.k !== 'plank')) return 'Only logs and boards can be marked out';
    if (!this.carry(p).some(q => q.k === m.k && q.q === m.q)) return 'Shoulder the kind of wood you want to mark out';
    if (this.plans.size >= MAX_PLANS || [...this.plans.values()].filter(q => q.own === p.id).length >= MY_PLANS) return 'Too much is marked out already';
    const P = { k: m.k, q: m.q, a: m.a, b: m.b }; if (m.k === 'plank') P.u = m.u;
    const why = Array.isArray(P.a) && Array.isArray(P.b) ? this.T.withPlans(this.plansNear(P), () => this.T.check({ ...P })) : 'Unknown piece'; if (why) return why; if (!this.reach(p, P.a, P.b, REACH)) return 'Too far away';
    const q = { ...P, id: this.sim.id(), own: p.id, ...(p.crew ? { cr: p.crew } : {}) }; p.nextMark = now + .2; this.plans.set(q.id, q); this.say({ plans: [planView(q)] }); return null;
  }
  unplan(p, id) {
    const q = this.plans.get(id); if (!q) return 'Nothing there'; if (!this.friendly(p, q)) return 'That is not your plan'; if (!this.reach(p, q.a, q.b, REACH)) return 'Too far away';
    this.plans.delete(id); this.say({ pgone: [id] }); return null;
  }
  /** wood now stands where something was marked out: that mark is done with */
  _filled(q) { const done = []; for (const [id, P] of this.plans) if (Math.abs(P.a[0] - q.a[0]) < 8 && Math.abs(P.a[2] - q.a[2]) < 8 && this.T.taken(q, P)) done.push(id); if (done.length) { for (const id of done) this.plans.delete(id); this.say({ pgone: done }); } }
  drop(p, m = {}) {
    const c = this.carry(p); if (!c.length) return 'Your hands are empty'; const n = Math.min(c.length, m.n === undefined ? (c[0].k === 'plank' ? 4 : 1) : m.n); if (!(n >= 1)) return 'Bad amount'; const fw = [Math.sin(p.yaw), 0, Math.cos(p.yaw)], out = [], fly = {};
    let v = null; if (m.v) { const l = Math.hypot(...m.v); if (l < 1e-3) return 'Bad direction'; v = [m.v[0] / l * THROW, m.v[1] / l * THROW + 1.9, m.v[2] / l * THROW]; }
    for (let i = 0; i < n; i++) { const q = c.pop(), yaw = v ? p.yaw + this.sim.rng.range(-.25, .25) : p.yaw + Math.PI / 2 + this.sim.rng.range(-.12, .12), from = [p.x + fw[0] * .5, p.y + 1.45, p.z + fw[2] * .5]; let at = [p.x + fw[0] * (.85 + i * .2), p.y + .8, p.z + fw[2] * (.85 + i * .2)], s = .32; if (v) { const t = this._throw(from, v); at = t.at; s = t.s; } const l = this._lay(q, at[0], at[1], at[2], yaw); out.push(l); fly[l.id] = v ? { o: from.map(x => +x.toFixed(2)), v: v.map(x => +x.toFixed(2)), s: +s.toFixed(2) } : { o: from.map(x => +x.toFixed(2)), s }; this.later.push({ at: this.sim.time + s, l, by: p.id, hit: !!v }); }
    if (v) this.sim.combat.anim(p, ANIM.USE, .4); this.say({ loose: out.map(viewLoose), fly, carry: { [p.id]: c }, why: v ? 'throw' : 'drop', by: p.id }); return null;
  }
  /** where a thrown log comes down */
  _throw(o, v) { let [x, y, z] = o, vy = v[1], s = 0; const w = this.sim.world; for (; s < 3; s += .05) { const nx = x + v[0] * .05, ny = y + vy * .05, nz = z + v[2] * .05; if (w.raycast(x, y, z, nx, ny, nz) < .999 || ny < w.heightAt(nx, nz) + R) break; x = nx; y = ny; z = nz; vy -= 9.81 * .05; } return { at: [x, y, z], s: Math.max(.2, s) }; }
  // --- two to a log: the wood stays on the carrier's shoulder, somebody else takes the far end and half the weight
  lift(p, id) {
    const had = this.helping.get(p.id); if (had) { this.unhelp(p.id); if (had.to === id) return null; } const q = this.sim.players.all.get(id); if (!q || q === p || !q.alive || !q.connected) return 'Nobody there';
    if (p.sled) return 'Let go of the sled first'; if (this.carry(p).length) return 'Your shoulder is full already'; if (this.helping.has(q.id) || q.carry?.at(-1)?.k !== 'log') return 'There is no log to take the end of'; if ([...this.helping.values()].some(h => h.to === q.id)) return 'Somebody has the other end already';
    if (p.perch || q.perch || hyp(p.x, p.z, q.x, q.z) > 2.8 || Math.abs(p.y - q.y) > 1.2) return 'Too far away'; this.helping.set(p.id, { to: q.id, n: q.carry.length }); this.say({ help: { [q.id]: p.id } }); return null;
  }
  unhelp(id) { const h = this.helping.get(id); if (!h) return; this.helping.delete(id); this.say({ help: { [h.to]: 0 } }); }
  /** walked apart, put down, or one of the two can no longer hold it */
  _partners() {
    for (const [id, h] of this.helping) { const p = this.sim.players.all.get(id), q = this.sim.players.all.get(h.to); if (!p?.alive || !p.connected || !q?.alive || !q.connected || p.perch || p.sled || q.carry?.length !== h.n || q.carry.at(-1).k !== 'log' || hyp(p.x, p.z, q.x, q.z) > 3.8 || Math.abs(p.y - q.y) > 1.6) this.unhelp(id); }
  }
  /** what somebody's shoulder costs them, with the other end held or holding it */
  burden(p) {
    const h = this.helping.get(p.id); if (h) { const top = this.sim.players.all.get(h.to)?.carry?.at(-1); return top ? load([top], mass(top) / 2) : load(); }
    const top = p.carry?.at(-1), held = top && [...this.helping.values()].some(q => q.to === p.id); return load(p.carry, held ? mass(top) / 2 : 0);
  }
  /** dead, or gone for good: everything on the shoulder lands at their feet */
  dropAll(p) { this._unhitch(p); const c = this.carry(p); if (!c.length) return; const out = c.map((q, i) => this._lay(q, p.x + (i % 4 - 1.5) * .3, p.y + 1, p.z + (i >> 2) * .3, p.yaw)); p.carry = []; this.say({ loose: out.map(viewLoose), carry: { [p.id]: [] }, why: 'drop' }); }
  // --- the sled
  sled(p, m) {
    const now = this.sim.clock(); if (now < (p.nextSled || 0)) return null; if (m.do === 'make') return this._lash(p);
    const s = this.sleds.get(m.id); if (!s) return 'Nothing there';
    if (m.do === 'let') { if (s.by !== p.id) return 'You are not pulling it'; this._unhitch(p); return null; }
    if (s.by && s.by !== p.id) return 'Someone else has the rope';
    if (sledAway(s, p) > SLED_ARM || Math.abs(s.y - p.y) > 2) return 'Too far away';
    if (!this.friendly(p, s)) return 'That is not your sled';
    if (p.sled) return 'Let go of the sled first'; p.nextSled = now + .3; const c = this.carry(p);
    if (m.do === 'grab') { if (c.length) return 'Put down what you carry first'; s.by = p.id; p.sled = s.id; this.sim.combat.anim(p, ANIM.USE, .4); this.say({ sleds: [sledView(s)], why: 'grab', by: p.id }); return null; }
    if (m.do === 'load') { if (!c.length) return 'Your hands are empty'; let n = 0; while (c.length && sledMass(s) + mass(c[c.length - 1]) <= SLED_HOLD) { s.load.push(c.pop()); n++; } if (!n) return 'The sled is full'; }
    else if (m.do === 'take') { const top = s.load[s.load.length - 1]; if (!top) return 'The sled is empty'; if (this.room(p, top.k) < 1) return c[0].k !== top.k ? 'Put down what you carry first' : 'You cannot shoulder more'; const want = top.k === 'plank' ? 4 : 1; for (let i = 0; i < want && s.load.length && s.load[s.load.length - 1].k === top.k && this.room(p, top.k) > 0; i++) c.push(s.load.pop()); }
    else if (m.do === 'break') { if (s.load.length) return 'Unload it first'; this.sleds.delete(s.id); const out = [0, 1].map(i => this._lay({ k: 'log', q: 4 }, s.x + Math.cos(s.yaw) * (i - .5) * .6, s.y + .5, s.z - Math.sin(s.yaw) * (i - .5) * .6, s.yaw)); this.sim.noise(s.x, s.y, s.z, 'place', { by: p.id }); this.say({ sgone: [s.id], loose: out.map(viewLoose), why: 'break', by: p.id }); return null; }
    else return 'Unknown request';
    this.sim.combat.anim(p, ANIM.USE, .45); this.sim.noise(s.x, s.y, s.z, 'place', { by: p.id }); this.say({ sleds: [sledView(s)], carry: { [p.id]: c }, why: m.do, by: p.id }); return null;
  }
  /** two whole logs off the shoulder, lashed side by side just ahead */
  _lash(p) {
    const c = this.carry(p), w = this.sim.world, logs = []; for (let i = c.length - 1; i >= 0 && logs.length < 2; i--) if (c[i].k === 'log' && c[i].q === 4 && !c[i].sp) logs.push(i);
    if (logs.length < 2) return 'A sled takes two full logs on your shoulder';
    if (this.sleds.size >= MAX_SLEDS || [...this.sleds.values()].filter(q => q.own === p.id).length >= MY_SLEDS) return 'Too many sleds already';
    const fx = Math.sin(p.yaw), fz = Math.cos(p.yaw), x = p.x + fx * SLED_TRAIL, z = p.z + fz * SLED_TRAIL; if (w.bOf[p.node] >= 0 || [-SLED_HALF, 0, SLED_HALF].some(t => { const n = w.groundCell(x + fx * t, z + fz * t); return w.bOf[n] >= 0 || (w.flags[n] & (NF.WATER | NF.BLOCKED)); })) return 'Not enough room here';
    for (const i of logs) c.splice(i, 1);
    const s = { id: this.sim.id(), x, y: p.y, z, yaw: p.yaw + Math.PI, load: [], by: 0, own: p.id, ...(p.crew ? { cr: p.crew } : {}) }; this.sleds.set(s.id, s); p.nextSled = this.sim.clock() + .5;
    this.sim.combat.anim(p, ANIM.WORK, .8); this.sim.noise(x, p.y, z, 'hammer', { by: p.id }); this.say({ sleds: [sledView(s)], carry: { [p.id]: c }, why: 'lash', by: p.id }); return null;
  }
  _unhitch(p) { const s = p.sled && this.sleds.get(p.sled); p.sled = 0; if (!s || s.by !== p.id) return; s.by = 0; this.say({ sleds: [sledView(s)], why: 'let', by: p.id }); }
  /** every pulled sled trails on its rope behind whoever has it */
  _haul(dt) {
    const moved = [];
    for (const s of this.sleds.values()) {
      if (!s.by) continue; const p = this.sim.actors.get(s.by);
      if (!p || !p.alive || p.sled !== s.id || p.perch || p.connected === false || hyp(s.x, s.z, p.x, p.z) > SLED_LOST) { if (p) p.sled = 0; s.by = 0; this.say({ sleds: [sledView(s)], why: 'let' }); continue; }
      const dx = s.x - p.x, dz = s.z - p.z, d = hyp(s.x, s.z, p.x, p.z); if (d <= SLED_TRAIL && Math.abs(s.y - p.y) < .05) continue;
      if (d > SLED_TRAIL) { s.x = p.x + dx / d * SLED_TRAIL; s.z = p.z + dz / d * SLED_TRAIL; s.yaw = Math.atan2(p.x - s.x, p.z - s.z); }
      if (!p.fall && !(p.jump > .25)) s.y = p.y; s.dirty = true;
    }
    if ((this.tSled -= dt) <= 0) { this.tSled = .1; for (const s of this.sleds.values()) if (s.dirty) { s.dirty = false; moved.push(sledView(s)); } if (moved.length) this.say({ sleds: moved }); }
  }
  take(p, id) {
    const q = this.T.pieces.get(id), now = this.sim.clock(); if (!q) return 'Nothing there'; if (p.sled) return 'Let go of the sled first'; if (now < (p.nextLift || 0)) return null; if (!this.friendly(p, q)) return 'That is not yours. An axe does not ask, though'; if (!this.reach(p, q.a, q.k === 'door' ? add(q.b, [0, 1, 0], 1) : q.b, ARM + .5)) return 'Too far away'; p.nextLift = now + .5;
    const parts = q.k === 'door' ? Array.from({ length: 4 }, () => ({ k: 'plank', q: 4 })) : [item(q)], room = this.room(p, parts[0].k), keep = parts.splice(0, Math.max(0, room)), under = this._take(q), m = [(q.a[0] + q.b[0]) / 2, Math.max(q.a[1], q.b[1]), (q.a[2] + q.b[2]) / 2]; p.carry.push(...keep);
    const left = parts.map((c, i) => this._lay(c, p.x + Math.sin(p.yaw) * (.8 + i * .2), p.y + .6, p.z + Math.cos(p.yaw) * (.8 + i * .2), p.yaw + 1.57)); this.sim.combat.anim(p, ANIM.USE, .5); this.sim.noise(m[0], m[1], m[2], q.k === 'log' ? 'place' : 'hammer', { by: p.id }); this.say({ gone: [id], loose: left.map(viewLoose), carry: { [p.id]: p.carry }, why: 'take', by: p.id }); this._shake(under, 'take'); return null;
  }
  friendly(p, q) { const P = this.sim.players; if (q.cr && P.crews.has(q.cr)) return P.inCrew(p, q.cr); return !q.own || q.own === p.id || P.allied(p.id, q.own); } // crew wood is the crew's: not a member's who left, and never a stranger's
  door(p, id) {
    const q = this.T.pieces.get(id); if (!q || q.k !== 'door') return 'Nothing there'; if (!this.reach(p, q.a, add(q.b, [0, 1, 0], 1), 3.2)) return 'Too far away'; if (!this.friendly(p, q)) return 'It is barred from the inside';
    // the two leaves of a gate meet in the middle and swing together
    const leaves = [q, ...[...this.T.pieces.values()].filter(o => o !== q && o.k === 'door' && o.open === q.open && Math.hypot(o.b[0] - q.b[0], o.b[1] - q.b[1], o.b[2] - q.b[2]) < .15 && this.friendly(p, o))];
    if (q.open) { const why = leaves.map(o => this._shut(o)).find(Boolean); if (why) { for (const o of leaves) o.open = true; return why; } } else for (const o of leaves) o.open = true;
    for (const o of leaves) this._nav(this.T.raster(o));
    this.sim.noise((q.a[0] + q.b[0]) / 2, q.a[1] + 1, (q.a[2] + q.b[2]) / 2, 'door', { by: p.id, scale: p.crouch ? 0 : 1 }); this.say({ pieces: leaves.map(view), why: 'door', by: p.id }); return null;
  }
  /** swing one door to. Null if it closed; otherwise what is standing in it */
  _shut(q) {
    q.open = false; const h = this.sim.horde; let who = null;
    for (const a of this.sim.actors.values()) if (a.alive && this.T.blocksBody(q, a)) who = 'Someone is in the doorway';
    h.queryRadius((q.a[0] + q.b[0]) / 2, (q.a[2] + q.b[2]) / 2, 1.6, i => { if (h.state[i] !== ZS.DEAD && this.T.blocksBody(q, { x: h.x[i], y: h.y[i], z: h.z[i] }, .22)) who = 'The dead are in the doorway'; });
    return who;
  }
  /** a few pegs and wedges put a battered piece right again: no wood, but every blow is heard */
  fix(p, id) {
    const q = this.T.pieces.get(id), now = this.sim.clock(); if (!q) return 'Nothing there'; if (now < (p.nextHammer || 0)) return null; if (held(p)?.[0] !== 'hammer') return 'You need a hammer in your hands'; if (!this.reach(p, q.a, q.b, ARM + .4)) return 'Too far away'; if (q.hp >= maxHp(q)) return null;
    p.nextHammer = now + .45; q.hp = Math.min(maxHp(q), q.hp + maxHp(q) * .2); this.hurtHp.add(q); this.sim.combat.anim(p, ANIM.WORK, .5); this.sim.noise(p.x, p.y + 1, p.z, 'hammer', { by: p.id, node: p.node }); return null;
  }

  /** iron straps round a log or a board: twice the blows before it gives */
  brace(p, id) {
    const q = this.T.pieces.get(id), now = this.sim.clock(); if (!q) return 'Nothing there'; if (now < (p.nextHammer || 0)) return null; if (held(p)?.[0] !== 'hammer') return 'You need a hammer in your hands'; if (q.rf) return 'It is braced already'; if (!this.friendly(p, q)) return 'That is not yours'; if (!this.reach(p, q.a, q.b, ARM + .4)) return 'Too far away';
    if (Object.entries(BRACE).some(([k, n]) => Inv.count(p.inv, k) < n)) return `Bracing takes ${BRACE.scrap} scrap and ${BRACE.nails} nails`; for (const [k, n] of Object.entries(BRACE)) Inv.take(p.inv, k, n); p.invDirty = true;
    p.nextHammer = now + .6; q.rf = 1; q.hp += HP[q.k]; this.sim.combat.anim(p, ANIM.WORK, .8); this.sim.noise(p.x, p.y + 1, p.z, 'hammer', { by: p.id, node: p.node }); this.say({ pieces: [view(q)], why: 'brace', by: p.id }); return null;
  }

  // --- weight: once a second, what changed is weighed again, and whatever holds too much gives a little more
  _stressView() { return [...this.strain].map(([id, r]) => [id, Math.round(r * 100)]); }
  _weigh() {
    let changed = false;
    if (this.unweighed.size) {
      const carried = weigh(this.T.pieces, this.unweighed); this.unweighed.clear();
      for (const [q, w] of carried) { const r = w / capacity(q, maxHp(q) / (q.rf ? 2 : 1)); if (r > GROAN) { if (!this.strain.has(q.id) || Math.abs(this.strain.get(q.id) - r) > .05) changed = true; this.strain.set(q.id, r); } else if (this.strain.delete(q.id)) changed = true; }
    }
    for (const [id, r] of [...this.strain]) { const q = this.T.pieces.get(id); if (!q) { this.strain.delete(id); changed = true; continue; } if (r > 1) { this.damage(q, maxHp(q) * .04 * Math.min(3, r)); changed = true; } }
    if (changed) this.say({ stress: this._stressView() });
  }

  // --- the axe
  cut(p, m) {
    const it = held(p), W = it && ITEMS[it[0]], now = this.sim.clock(); if (p.carry?.length) return 'Put down what you carry first'; if (p.sled) return 'Let go of the sled first'; if (!W?.chop) return 'You need an axe in your hands'; const q = this.T.pieces.get(m.id), l = q ? null : this.loose.get(m.id), t = q || l; if (!t) return 'Nothing to cut'; const theirs = q && !this.friendly(p, q); if (q?.k === 'door' && !theirs) return 'Take a door down with your hands';
    if (now < (p.nextSwing || 0) - .03 || p.busy) return null; if (p.stamina < W.stamina / 2) return 'Too tired'; const [a, b] = l ? looseEnds(l) : [q.a, q.b]; if (!this.reach(p, a, b, ARM + .3)) return 'Too far away'; if (theirs) return this._hack(p, q, W, now); // somebody else's timber: an axe breaks it, but never cuts it into wood to carry off
    const at = m.at | 0; let job = null, need, spot;
    if (m.m === 'door' || m.m === 'window') { job = q && openingAt(this.T, q, q.len / 2, m.m); if (!job) return 'That wall cannot be opened there'; need = BLOWS.open; const c = job.list[0]; spot = add(c.p.a, c.p.dir, (c.from + c.to) / 2 * QL); }
    else if (m.m === 'cross') { if (at < 1 || at >= t.q) return 'Bad cut'; need = BLOWS.cross; spot = add(a, [b[0] - a[0], b[1] - a[1], b[2] - a[2]], at / t.q); }
    else if (m.m === 'split') { if (t.k !== 'log' || q?.up) return 'That does not split'; need = BLOWS.split; const near = hyp(a[0], a[2], p.x, p.z) < hyp(b[0], b[2], p.x, p.z) ? a : b; spot = near; } else if (m.m === 'spike') { if (t.k !== 'log' || t.sp || (q && !q.up)) return 'That is sharp already'; need = BLOWS.spike; spot = q ? q.b : hyp(a[0], a[2], p.x, p.z) < hyp(b[0], b[2], p.x, p.z) ? a : b; } else return 'Bad cut';
    p.nextSwing = now + W.rate; p.stamina = Math.max(0, p.stamina - W.stamina * .7); this.sim.combat.anim(p, ANIM.MELEE, .7); this.sim.out.near(p.x, p.z, 90, { t: 'swing', id: p.id }); this.sim.noise(spot[0], spot[1], spot[2], 'chop', { by: p.id });
    const id = job ? job.list[0].p.id : t.id, key = `${m.m}:${at}`; let c = this.cuts.get(id); if (!c || c.key !== key) this.cuts.set(id, c = { key, n: 0 }); c.n++; this.sim.out.near(spot[0], spot[2], 90, { t: 'tcutfx', id, m: m.m, at, x: +spot[0].toFixed(2), y: +spot[1].toFixed(2), z: +spot[2].toFixed(2), n: c.n, of: need, by: p.id }); if (c.n < need) return null; this.cuts.delete(id);
    if (l && m.m === 'spike') { l.sp = 1; this.say({ loose: [viewLoose(l)], why: 'spike', by: p.id }); return null; } // a stake to drive in
    if (l) { this.loose.delete(l.id); const out = cutPiece({ ...l, a, b }, m.m, at).map((o, i) => this._layEnds(o, m.m === 'split' ? (i - 1.5) * .06 : 0)); this.say({ lgone: [l.id], loose: out.map(viewLoose), why: m.m, by: p.id }); return null; }
    if (m.m === 'spike') { q.sp = 1; q.b[1] = +q.b[1].toFixed(3); this.say({ pieces: [view(q)], why: 'spike', by: p.id }); this._shake([...q.under], 'cut'); return null; }
    const src = job ? job.list[0].p : q, own = src.own, cr = src.cr ? { cr: src.cr } : {}, f = Math.min(1, src.hp / HP.log), under = this._take(src), pieces = [], loose = []; if (job) { const o = cutOut(src, job.list[0].from, job.list[0].to); for (const k of o.keep) pieces.push(this._add({ ...k, own, ...cr, hp: HP.log * f })); loose.push(this._layEnds(o.out, 0, .55, p)); } else for (const o of cutPiece(src, m.m, at)) if (m.m === 'split') loose.push(this._layEnds(o)); else pieces.push(this._add({ ...o, own, ...cr, hp: Math.min(src.hp, HP[o.k]) }));
    this.say({ gone: [src.id], pieces: pieces.map(view), loose: loose.map(viewLoose), why: job ? 'open' : m.m, by: p.id }); this._shake([...under, ...pieces.map(o => o.id)], 'cut'); return null;
  }

  /** an axe on a stranger's piece: every blow is heard and wears it down as the dead do, and what breaks is splinters, not logs */
  _hack(p, q, W, now) {
    p.nextSwing = now + W.rate; p.stamina = Math.max(0, p.stamina - W.stamina * .7); this.sim.combat.anim(p, ANIM.MELEE, .7); this.sim.out.near(p.x, p.z, 90, { t: 'swing', id: p.id }); const y = eyeY(p), spot = segSeg(q.a, q.k === 'door' ? add(q.b, [0, 1, 0], 1) : q.b, [p.x, y - .8, p.z], [p.x, y, p.z]).x;
    this.sim.noise(spot[0], spot[1], spot[2], 'chop', { by: p.id }); this.sim.out.near(spot[0], spot[2], 90, { t: 'tcutfx', id: q.id, m: 'hack', at: 0, x: +spot[0].toFixed(2), y: +spot[1].toFixed(2), z: +spot[2].toFixed(2), n: 0, of: 0, by: p.id }); this.damage(q, W.dmg, p.id); return null;
  }

  // --- wood changes hands here and nowhere else
  _add(P) { const q = { ...P, id: this.sim.id(), hp: P.hp ?? HP[P.k] }; this._nav(this.T.add(q)); this.unweighed.add(q.id); return q; }
  _take(q) { const under = [...q.under]; for (const id of q.on.keys()) this.unweighed.add(id); for (const id of under) this.unweighed.add(id); this.strain.delete(q.id); this._nav(this.T.remove(q)); this.falling.delete(q.id); this.cuts.delete(q.id); this.hurtHp.delete(q); this.sim.structs.mobs.delete(q.id); this.moved = true; const back = []; for (const l of this.loose.values()) if (Math.abs(l.x - q.a[0]) < 5 && Math.abs(l.z - q.a[2]) < 5 && l.y > this.sim.world.heightAt(l.x, l.z) + .4) { const y = l.y; this._rest(l, l.x, l.y, l.z); if (y - l.y > .1) back.push(l); } if (back.length) this.say({ loose: back.map(viewLoose), why: 'slump' }); return under; }
  _nav(cells) { const seen = new Set(); for (const n of cells) { const k = (n % N >> 2) * 1000 + (n / N >> 2); if (!seen.has(k)) { seen.add(k); this.sim.navChanged(n); } } }
  /** lay loose wood down on whatever is below x,y,z */
  _lay(c, x, y, z, yaw) { const l = { ...item(c), id: this.sim.id(), x, y, z, yaw, pit: 0 }; this._rest(l, x, y, z); this.loose.set(l.id, l); return l; }
  _rest(l, x, y, z) {
    const w = this.sim.world, r = l.k === 'log' ? R : PT / 2, lim = HALF - 4, h = l.q * QL / 2; x = Math.max(-lim, Math.min(lim, x)); z = Math.max(-lim, Math.min(lim, z)); let c = w.groundCell(x, z); if (w.bOf[c] >= 0) c = w.nodeAt(x, z, y); else if (w.flags[c] & 1 && !w.treeAt.has(c)) { c = this.sim.nav.free(c); if (w.bOf[c] < 0) { x = w.worldX(c); z = w.worldZ(c); } } const g = w.nodeY(c, x, z), s = this.T.surface(x, z, y + .15); l.x = x; l.z = z; if (s > g + .3 || w.bOf[c] >= 0) { l.y = Math.max(s, g) + r; l.pit = 0; return l; } // indoors it lies on the floor of the storey it was dropped in
    const a = w.heightAt(x - Math.sin(l.yaw) * h, z - Math.cos(l.yaw) * h), b = w.heightAt(x + Math.sin(l.yaw) * h, z + Math.cos(l.yaw) * h); l.pit = Math.atan2(b - a, h * 2); l.y = Math.max(g, (a + b) / 2) + r - .02; return l;
  }
  _layEnds(o, side = 0, out = 0, p = null) { const dx = o.b[0] - o.a[0], dz = o.b[2] - o.a[2], flat = Math.hypot(dx, dz) > .3, yaw = flat ? Math.atan2(dx, dz) : this.sim.rng.range(0, 6.28); let x = (o.a[0] + o.b[0]) / 2, z = (o.a[2] + o.b[2]) / 2; const y = Math.max(o.a[1], o.b[1]); if (out && p) { const nx = Math.cos(yaw), nz = -Math.sin(yaw), g = (p.x - x) * nx + (p.z - z) * nz > 0 ? 1 : -1; x += nx * out * g; z += nz * out * g; } return this._lay(o, x + Math.cos(yaw) * side, y, z - Math.sin(yaw) * side, yaw); }
  /** a felled tree lies where it fell, as logs in a row */
  felled(t, dir, n) { const out = [], w = this.sim.world, s = Math.sin(dir), c = Math.cos(dir); for (let i = 0; i < n; i++) { let d = 2 + i * 3.3, x = t.x + s * d, z = t.z + c * d; while (d > 1 && w.bOf[w.groundCell(x, z)] >= 0) { d -= 1; x = t.x + s * d; z = t.z + c * d; } out.push(this._lay({ k: 'log', q: 4 }, x + this.sim.rng.range(-.25, .25), t.y + 2, z + this.sim.rng.range(-.25, .25), dir + this.sim.rng.range(-.14, .14))); } this.say({ loose: out.map(viewLoose), why: 'felled', tree: t.id }); return out; }

  // --- what happens when something no longer holds
  _shake(ids, why) { const L = this.T.settle(ids.filter(i => this.T.pieces.has(i))), fresh = []; for (const q of L) if (!this.falling.has(q.id)) { const h = Math.min(q.a[1], q.b[1]) - this.sim.world.heightAt(q.a[0], q.a[2]); this.falling.set(q.id, this.sim.time + .65 + Math.max(0, h) * .12 + this.sim.rng.range(0, .35)); fresh.push(q.id); } if (fresh.length) this.say({ creak: fresh, why }); }
  /** something new was put in: maybe it caught what was about to fall */
  _steady() { if (!this.falling.size) return; const bad = new Set(this.T.settle([...this.falling.keys()]).map(q => q.id)), saved = []; for (const id of this.falling.keys()) if (!bad.has(id)) { this.falling.delete(id); saved.push(id); } if (saved.length) this.say({ steady: saved }); }
  _collapse(due) {
    const sim = this.sim, h = sim.horde, list = due.map(id => this.T.pieces.get(id)).filter(q => q && !q.ok); if (!list.length) return; list.sort((a, b) => Math.min(a.a[1], a.b[1]) - Math.min(b.a[1], b.b[1])); const under = new Set(), loose = [], fall = {}; for (const q of list) for (const u of this._take(q)) under.add(u);
    for (const q of list) {
      const m = [(q.a[0] + q.b[0]) / 2, (q.a[1] + q.b[1]) / 2, (q.a[2] + q.b[2]) / 2], turn = sim.rng.range(-.35, .35), parts = q.k === 'door' ? [0, 1, 2, 3].map(() => ({ k: 'plank', q: 4 })) : [item(q)], yaw = (q.up ? sim.rng.range(0, 6.28) : Math.atan2(q.b[0] - q.a[0], q.b[2] - q.a[2])) + turn, made = parts.map((c, i) => this._lay(c, m[0] + sim.rng.range(-.3, .3) + i * .1, m[1], m[2] + sim.rng.range(-.3, .3), yaw)); loose.push(...made); fall[q.id] = made.map(l => l.id); this.stats.fell++;
      const drop = m[1] - made[0].y, dmg = (q.k === 'log' ? q.q / 4 : .25) * Math.min(75, 14 + drop * 16); if (drop < .5) continue; const e = [m[0], 0, m[2]], v = [Math.sin(yaw) * q.len / 2, 0, Math.cos(yaw) * q.len / 2], s0 = add(e, v, -1), s1 = add(e, v, 1), beneath = (x, y, z) => y < m[1] - .6 && y > made[0].y - 1.2 && segSeg(s0, s1, [x, 0, z], [x, .01, z]).d < .55;
      for (const a of [...sim.actors.values()]) if (a.alive && beneath(a.x, a.y, a.z)) sim.combat.hurt(a, dmg, { kind: 'melee', dx: 0, dz: 0 }); const hit = []; h.queryRadius(m[0], m[2], q.len / 2 + .6, i => { if (h.state[i] !== ZS.DEAD && beneath(h.x[i], h.y[i], h.z[i])) hit.push(i); }); for (const i of hit) h.damage(i, dmg * 1.6, { knock: 1, dirX: Math.cos(yaw), dirZ: -Math.sin(yaw) });
    }
    const c = list[0]; sim.noise((c.a[0] + c.b[0]) / 2, loose[0].y, (c.a[2] + c.b[2]) / 2, 'door_bash', { by: 0 }); this.say({ gone: list.map(q => q.id), loose: loose.map(viewLoose), fall, why: 'fall' }); this._shake([...under], 'fall');
  }
  damage(q, dmg, by = 0) {
    if (!(dmg > 0) || !this.T.pieces.has(q.id)) return 0; if (this.T.braced(q)) dmg *= .6; q.hp -= dmg; if (q.hp > 0) { this.hurtHp.add(q); return q.hp; }
    const m = [(q.a[0] + q.b[0]) / 2, (q.a[1] + q.b[1]) / 2, (q.a[2] + q.b[2]) / 2], under = this._take(q); this.stats.broken++; this.sim.noise(m[0], m[1], m[2], 'door_bash', { by }); this.say({ gone: [q.id], why: 'break' }); this._shake(under, 'break'); return 0;
  }
  blast(x, y, z, r, dmg, by) { if (!this.T.pieces.size) return; const hit = []; this.T.near(x - r, z - r, x + r, z + r, q => { const d = segSeg(q.a, q.b, [x, y, z], [x, y + .01, z]).d; if (d < r) hit.push([q, dmg * (1 - d / r)]); }); for (const [q, d] of hit) this.damage(q, d, by); }

  // --- the dead
  provider(base) {
    const T = this.T; return { ...base,
      edgeHp: (n, d) => T.owns(n, d) ? T.edgeHp(n, d) : base.edgeHp(n, d), edgeH: (n, d) => { const e = T.owned.get(n * 4 + d); return e ? e.h : base.edgeH(n, d); },
      hitEdge: (n, d, dmg, id) => { if (!T.owns(n, d)) return base.hitEdge(n, d, dmg, id); const q = T.target(n, d); if (!q) return 0; if (q.sp) this.sim.horde.damage(id, 4, {}); return this.damage(q, dmg); } };
  }
  /** somebody on raised timber stands, for the dead, at the foot of what carries them; somebody beside a slanting wall stands on their own side of it */
  actorView(a) {
    a.foot = 0; const T = this.T, w = this.sim.world; if (!T.pieces.size || a.perch || a.node >= N * N || w.bOf[a.node] >= 0) return a;
    if (a.y - w.heightAt(a.x, a.z) > OUT_OF_REACH && T.surface(a.x, a.z, a.y + .3) > a.y - .9 && T.stood) {
      const h = this.sim.horde; let f = a.footAt && T.pieces.get(a.footAt.id), t = this.sim.time; if (!f || !f.ok || t > a.footAt.until || a.footAt.on !== T.stood.id) { let n = 0, x = 0, z = 0; h.queryRadius(a.x, a.z, 14, i => { if (h.state[i] !== ZS.DEAD) { n++; x += h.x[i]; z += h.z[i]; } }); if (n) { x /= n; z /= n; } else { x = a.x; z = a.z; } const L = T.feet(T.stood); if (!L.length) return a; f = L.reduce((p, q) => { const s = c => hyp(c.a[0], c.a[2], x, z) + c.hp / 100 + (c.up ? 0 : 2); return s(q) < s(p) ? q : p; }); a.footAt = { id: f.id, on: T.stood.id, until: t + 6 }; }
      a.foot = f.id; const s = f.up ? f.a : segSeg(f.a, f.b, [a.x, f.a[1], a.z], [a.x, f.a[1] + .01, a.z]).x, v = Object.create(a); v.x = s[0]; v.z = s[2]; v.y = w.heightAt(s[0], s[2]); v.node = w.groundCell(s[0], s[2]); v.visible = !a.crouch; return v;
    }
    const n = T.nodeFor(a); if (n === a.node) return a; const v = Object.create(a); v.node = n; return v;
  }
  /** a bite that lands on wood instead: true when it did */
  bite({ zombie: i, actorId, dmg }) {
    const a = this.sim.actors.get(actorId), h = this.sim.horde, T = this.T; if (!a || !a.alive || !T.pieces.size || a.perch) return false; if (a.foot) { const f = T.pieces.get(a.foot); if (f) this.damage(f, dmg * this.sim.structs._mob(f, i) * FOOT_SHARE); return true; }
    const q = T.between(h.x[i], h.y[i], h.z[i], a.x, a.y, a.z); if (!q) return false; this.damage(q, dmg); return true;
  }

  // --- blueprints, the mill and errands take real logs too: from the shoulder, or from a pile at your feet
  _grab(p, k, r = PILE_R) { const c = this.carry(p), i = c.findLastIndex(q => q.k === k && q.q === 4 && !q.sp); if (i >= 0) { const [q] = c.splice(i, 1); this.showCarry(p); return () => { c.push(q); this.showCarry(p); }; } for (const l of this.loose.values()) if (l.k === k && l.q === 4 && !l.sp && hyp(l.x, l.z, p.x, p.z) < r && Math.abs(l.y - p.y) < 2.5) { this.loose.delete(l.id); this.cuts.delete(l.id); this.say({ lgone: [l.id] }); return () => { this.loose.set(l.id, l); this.say({ loose: [viewLoose(l)] }); }; } const S = this.sim.structs; if (k === 'log') for (const s of S.all.values()) if (s.logs > 0 && S.complete(s) && S.friendly(p, s) && S.dist(s, p) < r) { s.logs--; S.send(s); return () => { s.logs++; S.send(s); }; } return null; }

  // --- the log holder
  /** with whole logs on the shoulder they go on the holder; empty-handed, as many come off as a shoulder takes */
  rack(p, s) {
    const max = BUILDABLES[s.def].logs, c = this.carry(p), now = this.sim.clock(); if (now < (p.nextRack || 0)) return null; let how = 'load';
    if (c.length) {
      if (c[0].k !== 'log') return 'Only logs go on the holder';
      let n = 0; for (let i = c.length - 1; i >= 0 && s.logs < max; i--) if (c[i].k === 'log' && c[i].q === 4 && !c[i].sp) { c.splice(i, 1); s.logs++; n++; }
      if (!n) return s.logs >= max ? 'The holder is full' : 'Only whole logs go on the holder';
    } else {
      if (p.sled) return 'Let go of the sled first'; if (!s.logs) return 'The holder is empty'; how = 'take';
      while (s.logs > 0 && this.room(p, 'log') > 0) { s.logs--; c.push({ k: 'log', q: 4 }); }
    }
    p.nextRack = now + .4; this.sim.combat.anim(p, ANIM.USE, .45); this.sim.noise(p.x, p.y + 1, p.z, 'place', { by: p.id, node: p.node }); this.say({ carry: { [p.id]: c }, why: how, by: p.id }); this.sim.structs.send(s); return null;
  }
  /** a holder knocked down or taken apart: the stack rolls out as real logs */
  spillRack(s, at) { if (!s.logs) return; const out = []; for (let i = 0; i < s.logs; i++) out.push(this._lay({ k: 'log', q: 4 }, at.x + (i % 4 - 1.5) * .4, s.y + 1, at.z + (i >> 2) * .3 - .3, Math.PI / 2)); s.logs = 0; this.say({ loose: out.map(viewLoose), why: 'slump' }); }
  hammer(p, id) {
    const s = this.sim.structs.all.get(id), S = this.sim.structs; if (!s || this.sim.clock() < (p.nextHammer || 0)) return S.hammer(p, id); const cost = BUILDABLES[s.def].cost, k = S.complete(s) ? null : ['log', 'plank'].find(m => (s.got[m] || 0) < (cost[m] || 0) && !Inv.count(p.inv, m)); if (!k || Object.keys(cost).some(m => m !== k && (s.got[m] || 0) < cost[m] && Inv.count(p.inv, m))) return S.hammer(p, id);
    const slot = p.inv.indexOf(null), back = slot < 0 ? null : this._grab(p, k); if (!back) return S.hammer(p, id); p.inv[slot] = [k, 1]; const e = S.hammer(p, id); if (Inv.count(p.inv, k)) { Inv.take(p.inv, k, 1); back(); } p.invDirty = true; return e;
  }
  feedMill(p, id) { const s = this.sim.structs.all.get(id), def = s && BUILDABLES[s.def]; if (!def?.converts || !this.sim.structs.complete(s) || !this.sim.structs.friendly(p, s) || this.sim.structs.dist(s, p) > 3.4) return; let n = 0; while (s.queue < 12 && this._grab(p, 'log')) { s.queue++; n++; } if (n) this.sim.structs.send(s); }
  /** all or nothing: n whole logs from pack, shoulder and the ground around */
  takeLogs(p, n) { const inv = Math.min(n, Inv.count(p.inv, 'log')), undo = []; while (undo.length < n - inv) { const u = this._grab(p, 'log', 9); if (!u) { for (const b of undo.reverse()) b(); return false; } undo.push(u); } if (inv) { Inv.take(p.inv, 'log', inv); p.invDirty = true; } return true; }

  tick(dt) {
    const sim = this.sim, t = sim.time; if (this.sleds.size) this._haul(dt); if (this.helping.size) this._partners(); if ((this.tStrain -= dt) <= 0) { this.tStrain = 1; this._weigh(); } if (this.falling.size) { const due = []; for (const [id, at] of this.falling) if (t >= at) due.push(id); if (due.length) { for (const id of due) this.falling.delete(id); this._collapse(due); } }
    if (this.later.length) { const now = this.later.filter(q => t >= q.at); if (now.length) { this.later = this.later.filter(q => t < q.at); for (const q of now) { sim.noise(q.l.x, q.l.y, q.l.z, 'place', { by: q.by }); if (q.hit && q.l.k === 'log') { const h = sim.horde, hit = []; h.queryRadius(q.l.x, q.l.z, 1.1, i => { if (h.state[i] !== ZS.DEAD && Math.abs(h.y[i] - q.l.y) < 1.4) hit.push(i); }); for (const i of hit.slice(0, 3)) h.damage(i, 42, { from: q.by, knock: 1, dirX: Math.sin(q.l.yaw), dirZ: Math.cos(q.l.yaw) }); } } } }
    if (this.moved) { this.moved = false; for (const p of sim.players.all.values()) if (p.alive && !p.perch && !p.fall) { const g = sim.world.groundAt(p.node, p.x, p.z, p.y); if (p.gy - g > 1.3 && (p.connected || p.lingerUntil)) p.fall = { top: p.y, v: 0 }; else if (g < p.gy) p.gy = p.y = g; } }
    if ((this.tHp -= dt) <= 0) { this.tHp = .3; if (this.hurtHp.size) { this.say({ hp: [...this.hurtHp].map(q => [q.id, Math.round(q.hp)]) }); this.hurtHp.clear(); } }
  }
  maxSpeed(p) { const s = p?.sled && this.sleds.get(p.sled); return s ? sledDrag(s).max : this.burden(p).max; } // nobody runs with a log on the shoulder, and two are slower than one
  serialize() { return { pieces: [...this.T.pieces.values()].map(q => ({ ...view(q), hp: q.hp })), loose: [...this.loose.values()], plans: [...this.plans.values()].map(planView), sleds: [...this.sleds.values()].map(s => ({ ...sledView(s), by: 0 })) }; }
  restore(d) {
    for (const q of d.plans || []) this.plans.set(q.id, q); // saves from before plans have none
    for (const s of d.sleds || []) { if (!s.load.every(c => mass(c) > 0) || !Number.isFinite(s.x + s.y + s.z + s.yaw)) throw new Error(`bad sled ${JSON.stringify(s).slice(0, 120)} in save`); this.sleds.set(s.id, { ...s, by: 0 }); }
    for (const v of d.pieces) { if (!HP[v.k] || !(mass(v) > 0)) throw new Error(`bad timber ${JSON.stringify(v).slice(0, 120)} in save`); this.T.add({ ...v }); } for (const l of d.loose) { if (!(mass(l) > 0) || !Number.isFinite(l.x + l.y + l.z)) throw new Error(`bad loose timber ${JSON.stringify(l).slice(0, 120)} in save`); this.loose.set(l.id, l); }
    for (const id of this.T.pieces.keys()) this.unweighed.add(id);
    const at = this.sim.time + 1; for (const q of this.T.settle([...this.T.pieces.keys()])) this.falling.set(q.id, at); // whatever was coming down when the lights went out still does
  }
}

