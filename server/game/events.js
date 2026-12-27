// World events: reasons to cross the map, all built on noise. Nothing here creates a zombie: every event only makes
// sounds, or lures the dead that already walk, so the horde decides how bad it gets.
//   drop   a helicopter thunders in from the edge, drops a crate and leaves a burning flare. First to pry it open gets it.
//          One in five goes down instead: an explosion, a fire, and the crate in the wreck.
//   herd   a big herd walks across the map past the players. You hear it before you see it.
//   truce  a radio ceasefire at a site: nobody can hurt another player inside, relief rations for whoever arrives.
//          Whoever tries anyway is announced and loses the protection.
//   stash  a lockbox on a high floor of a downtown tower. Half of them are wired to a siren.
// Wire: `event {E}` / `eventGone {id}` / welcome `events:[E]`; client `interact {kind:'event', id}` pries a crate or lockbox.
import { HALF, N, NF } from '../../shared/constants.js';
import { NOISE } from '../../shared/noise.js';
import { ITEMS, LOOT } from '../../shared/items.js'; import { foundMeta } from '../../shared/loot.js';
import { EVENT, EVENT_LABEL, PRY_S, PRY_REACH, legPos } from '../../shared/events.js';
import { ANIM } from '../../shared/protocol.js';
import { RNG, hash32 } from '../../shared/rng.js';
import * as Inv from './inv.js';
import { hyp, log } from './util.js';

// helicopter drop
const LEAD = 40, HELI_SPEED = 42, HELI_ALT = 55, HELI_EVERY = 2, FLARE_EVERY = 4, FLARE_S = 150, DROP_LIFE = 900, OPEN_LINGER = 90, CRASH = 0.2, FUZZ = 110;
// herd
const HERD_SPEED = 1.05, HERD_LURE_EVERY = 12, HERD_SAY_EVERY = 6, HERD_SHOW_EVERY = 5;
// ceasefire and lockbox
const TRUCE_S = 300, STASH_LIFE = 1200, SIREN_S = 24, SIREN_EVERY = 2, PRY_NOISE_EVERY = 1.5;
/** [first after someone is online, then every], seconds, as [min,max] */
export const PLAN = { drop: [[240, 360], [1320, 1920]], herd: [[480, 720], [1080, 1560]], truce: [[900, 1200], [2100, 2700]], stash: [[600, 780], [1500, 2100]] };
const RETRY = 60, EDGE_PAD = 70;
const TRUCE_SITES = ['military', 'farm', 'lumber', 'camp', 'gas1', 'gas2'];
const SPOILS = { drop: ['military_armory', 'military', 'medical', 'military_armory'], stash: ['police_armory', 'pharmacy', 'military_armory'] };
const RATION = [['water', 1], ['beans', 1], ['bandage', 1]];
const COMPASS = ['north', 'north-east', 'east', 'south-east', 'south', 'south-west', 'west', 'north-west'];
/** compass word for the direction from a to b. North is -z. */
export const dirName = (ax, az, bx, bz) => COMPASS[Math.round(((Math.atan2(bx - ax, -(bz - az)) * 180 / Math.PI) + 360) % 360 / 45) % 8];

export class Events {
  constructor(sim) { this.sim = sim; this.rng = new RNG(hash32(sim.seed, 6161)); this.list = new Map(); this.next = {}; this.acc = 0; this.started = 0; } // its own dice, so events never shift anyone else's

  // --- director ----------------------------------------------------------------------------------
  tick(dt) {
    const sim = this.sim, t = sim.time;
    for (const E of [...this.list.values()]) this['_' + E.kind](E, t, dt);
    if ((this.acc += dt) < 1) return; this.acc = 0;
    if (!sim.players.onlineCount()) return; // the world waits for someone to see it
    for (const k of Object.keys(PLAN)) {
      if (this.next[k] === undefined) { this.next[k] = t + this.rng.range(...PLAN[k][0]); continue; }
      if (t < this.next[k] || this.active(k)) continue;
      const E = this.start(k); this.next[k] = t + (E ? this.rng.range(...PLAN[k][1]) * (k === 'drop' && sim.story?.done ? .5 : 1) : RETRY);
    }
  }
  active(kind) { for (const E of this.list.values()) if (E.kind === kind) return E; return null; }
  /** start one now. opts let tests and admins say where. Returns the event or null when no place fits. */
  start(kind, opts = {}) {
    const E = this['_start_' + kind]?.(opts); if (!E) return null;
    E.id = this.sim.id(); E.kind = kind; E.t0 = this.sim.time; E.name ||= EVENT_LABEL[kind]; this.list.set(E.id, E); this.started++;
    log('event', `${kind} ${E.id} at ${Math.round(E.x)},${Math.round(E.z)}: ${E.text}`); this.show(E); return E;
  }
  end(E) { if (this.list.delete(E.id)) this.sim.out.all({ t: 'eventGone', id: E.id }); }
  show(E) { this.sim.out.all({ t: 'event', ...this.view(E) }); }
  /** what clients see. Positions are world metres; `ends` is seconds left (0 = open-ended), `at` seconds into the flight. */
  view(E) {
    const t = this.sim.time, v = { id: E.id, kind: E.kind, phase: E.phase, name: E.name, text: E.text, x: +E.x.toFixed(1), y: +(E.y ?? 0).toFixed(1), z: +E.z.toFixed(1), r: E.r || 0, ends: E.until ? Math.max(0, +(E.until - t).toFixed(1)) : 0 };
    if (E.kind === EVENT.DROP) { v.open = !!E.open; v.crash = !!E.crash; if (E.legs && t < E.t0 + LEAD + E.flight) { v.legs = E.legs; v.alt = HELI_ALT; v.at = +(t - E.t0 - LEAD).toFixed(2); } if (E.landed !== undefined) v.flare = Math.max(0, +(FLARE_S - (t - E.landed)).toFixed(1)); }
    if (E.kind === EVENT.STASH) { v.open = !!E.open; v.floor = E.floor + 1; v.b = E.b; }
    if (E.kind === EVENT.HERD) v.dir = +E.dir.toFixed(3);
    return v;
  }
  views() { return [...this.list.values()].map(E => this.view(E)); }

  // --- helpers -----------------------------------------------------------------------------------
  _rng() { return this.rng; }
  _inMap(x, z, pad = EDGE_PAD) { return Math.abs(x) < HALF - pad && Math.abs(z) < HALF - pad; }
  /** an open outdoor ground cell near x,z, or null */
  _ground(x, z) {
    const w = this.sim.world; if (!this._inMap(x, z)) return null; const n = this.sim.nav.free(w.groundCell(x, z));
    if (n < 0 || n >= N * N || w.bOf[n] >= 0 || (w.flags[n] & (NF.BLOCKED | NF.WATER | NF.INDOOR | NF.HOLE | NF.HAZARD))) return null;
    const X = w.worldX(n), Z = w.worldZ(n); if (hyp(X, Z, x, z) > 30) return null; return { n, x: X, z: Z, y: w.nodeY(n, X, Z) };
  }
  _players() { return [...this.sim.players.online()].filter(p => p.alive); }
  /** a spot some way off from one player and not on top of anyone */
  _awayFrom(min, max, clear) {
    const ps = this._players(), r = this._rng(); if (!ps.length) return null;
    for (let k = 0; k < 40; k++) {
      const p = r.pick(ps), a = r.range(0, Math.PI * 2), d = r.range(min, max), g = this._ground(p.x + Math.sin(a) * d, p.z + Math.cos(a) * d);
      if (g && ps.every(q => hyp(q.x, q.z, g.x, g.z) >= clear)) return g;
    } return null;
  }
  /** a name for a place, for the radio */
  place(x, z) {
    const w = this.sim.world; let best = null, bd = 260; for (const s of w.sites) { const d = hyp(s.x - HALF, s.z - HALF, x, z); if (d < bd) { bd = d; best = s; } }
    if (best) return bd < best.r + 20 ? best.name : `the ${dirName(best.x - HALF, best.z - HALF, x, z)} side of ${best.name}`;
    const c = w.city; if (x > c.x0 - HALF && x < c.x0 + c.size - HALF && z > c.z0 - HALF && z < c.z0 + c.size - HALF) return 'the city';
    return `the ${dirName(0, 0, x, z)} of the map`;
  }
  _spill(E) {
    const sim = this.sim, r = this._rng(), got = [];
    for (const k of SPOILS[E.kind]) {
      const table = LOOT[k]; if (!table) throw new Error(`no loot table ${k}`); const [item, , a, b] = r.weighted(table.map(e => [e, e[1]])), def = ITEMS[item], n = Math.min(def.stack, r.int(a, b));
      sim.loot.drop(item, n, def.kind === 'weapon' ? { mag: r.int(Math.ceil(def.mag / 2), def.mag), cond: r.int(60, 100) } : foundMeta(r, item, 'military') || null, E.x, E.y + .3, E.z, E.node); got.push(item); // a drop's schematic is readable, its blades as good as its guns
    } return got;
  }
  _pryNoise(E, t) {
    for (const id of [...E.pry]) { const p = this.sim.players.all.get(id); if (!p || !p.alive || p.busy?.pry !== E.id) { E.pry.delete(id); continue; } if (t >= (p.pryNoise || 0)) { p.pryNoise = t + PRY_NOISE_EVERY; this.sim.noise(E.x, E.y + .5, E.z, 'crate_pry', { by: p.id, node: E.node }); } }
  }

  // --- prying a crate or lockbox -----------------------------------------------------------------
  interact(p, id) {
    const E = this.list.get(id); if (!E || !PRY_S[E.kind]) return 'Nothing there'; if (E.open) return 'Already open';
    if (E.kind === EVENT.DROP && E.phase !== 'down') return 'It has not landed yet';
    if (hyp(E.x, E.z, p.x, p.z) > PRY_REACH || Math.abs(E.y - p.y) > 1.8) return 'Too far away'; if (p.busy) return null;
    const s = PRY_S[E.kind]; this.sim.combat.anim(p, ANIM.WORK, s); E.pry.add(p.id); p.pryNoise = 0;
    p.busy = { until: this.sim.time + s, pry: E.id, done: () => this._opened(E, p) };
    this.sim.out.to(p.id, { t: 'pry', id: E.id, s }); return null;
  }
  _opened(E, p) {
    if (E.open || !this.list.has(E.id)) return 'Someone got there first'; E.open = true; E.openAt = this.sim.time; E.by = p.id; E.pry.clear(); E.phase = 'open';
    const got = this._spill(E); this.sim.noise(E.x, E.y + .5, E.z, 'crate_pry', { by: p.id, node: E.node });
    if (E.kind === EVENT.STASH && E.wired) { E.siren = this.sim.time + SIREN_S; this.sim.out.to(p.id, { t: 'toast', text: 'It was wired to a siren', tone: 'bad' }); }
    E.text = E.kind === EVENT.DROP ? `${p.name} got the crate open` : `${p.name} opened the lockbox`; this.show(E);
    log('event', `${E.kind} ${E.id} opened by ${p.name}: ${got.join(', ')}`); return null;
  }

  // --- ceasefire -----------------------------------------------------------------------------------
  /** true when this hit must not land: both inside a ceasefire. The first try marks the attacker for everyone. */
  blocks(src, a) {
    for (const E of this.list.values()) {
      if (E.kind !== EVENT.TRUCE || E.broken.includes(a.id)) continue; if (hyp(src.x, src.z, E.x, E.z) > E.r || hyp(a.x, a.z, E.x, E.z) > E.r) continue;
      if (!E.broken.includes(src.id)) { E.broken.push(src.id); this.sim.out.near(E.x, E.z, E.r + 160, { t: 'toast', text: `${src.name} broke the ceasefire at ${E.name}. They are fair game`, tone: 'bad' }); this.show(E); }
      return true;
    } return false;
  }
  _start_truce({ site } = {}) {
    const w = this.sim.world, ps = this._players(), cand = w.sites.filter(s => TRUCE_SITES.includes(s.id)); let s = site ? w.sites.find(q => q.id === site) : null;
    if (!s) { const ok = cand.filter(q => ps.some(p => { const d = hyp(q.x - HALF, q.z - HALF, p.x, p.z); return d > 200 && d < 750; })); s = this._rng().pick(ok.length ? ok : cand); }
    if (!s) return null; const x = s.x - HALF, z = s.z - HALF, g = this._ground(x, z);
    return { phase: 'on', name: `Ceasefire at ${s.name}`, site: s.id, x, z, y: g ? g.y : this.sim.world.heightAt(x, z), r: s.r + 6, until: this.sim.time + TRUCE_S, got: [], broken: [], inside: [],
      text: `Radio: ceasefire at ${s.name} for five minutes. Nobody gets hurt inside the fence, and there are relief rations for whoever makes it. The dead have not agreed to anything` };
  }
  _truce(E, t) {
    if (t >= E.until) { for (const id of E.inside) this.sim.out.to(id, { t: 'toast', text: 'The ceasefire is over', tone: 'bad' }); this.end(E); return; }
    const inside = [];
    for (const p of this._players()) {
      if (hyp(p.x, p.z, E.x, E.z) > E.r) continue; inside.push(p.id); if (E.inside.includes(p.id)) continue;
      this.sim.out.to(p.id, { t: 'toast', text: E.broken.includes(p.id) ? 'You broke the ceasefire. Nobody here owes you anything' : 'Inside the ceasefire. Nobody can hurt you in here', tone: E.broken.includes(p.id) ? 'bad' : 'good' });
      if (!E.got.includes(p.id)) { E.got.push(p.id); for (const [item, n] of RATION) { const left = Inv.add(p.inv, item, n); if (left) this.sim.loot.drop(item, left, null, p.x, p.y, p.z, p.node); } p.invDirty = true; this.sim.out.to(p.id, { t: 'toast', text: 'Relief ration: water, beans and a bandage', tone: 'good' }); }
    }
    for (const id of E.inside) if (!inside.includes(id)) this.sim.out.to(id, { t: 'toast', text: 'You left the ceasefire', tone: 'warn' }); E.inside = inside;
  }

  // --- herd --------------------------------------------------------------------------------------
  _start_herd({ x, z, tx, tz } = {}) {
    const r = this._rng(); let T;
    if (tx !== undefined) T = { x: tx, z: tz }; else { const ps = this._players(); if (!ps.length) return null; const p = r.pick(ps), a = r.range(0, Math.PI * 2), o = r.range(40, 80); T = { x: p.x + Math.sin(a) * o, z: p.z + Math.cos(a) * o }; }
    let S = null;
    if (x !== undefined) S = { x, z }; else for (let k = 0; k < 30 && !S; k++) { const a = r.range(0, Math.PI * 2), d = r.range(400, 480), q = { x: T.x + Math.sin(a) * d, z: T.z + Math.cos(a) * d }; if (this._inMap(q.x, q.z) && this._players().every(p => hyp(p.x, p.z, q.x, q.z) > 260)) S = q; }
    if (!S) return null; const L = hyp(S.x, S.z, T.x, T.z) || 1, ux = (T.x - S.x) / L, uz = (T.z - S.z) / L;
    let past = 160; while (past > 0 && !this._inMap(T.x + ux * past, T.z + uz * past)) past -= 20; const len = L + past;
    const from = dirName(T.x, T.z, S.x, S.z), to = this.place(T.x, T.z);
    return { phase: 'moving', x: S.x, z: S.z, y: this.sim.world.heightAt(S.x, S.z), sx: S.x, sz: S.z, ux, uz, len, dir: Math.atan2(ux, uz), r: 60, until: this.sim.time + len / HERD_SPEED, pulled: 0, nextLure: 0, nextSay: 0, nextShow: 0,
      text: `Radio: a big herd is walking in from the ${from}, heading for ${to}. Get off the road or let it pass` };
  }
  _herd(E, t) {
    if (t >= E.until) { this.end(E); return; }
    const s = Math.min(E.len, (t - E.t0) * HERD_SPEED); E.x = E.sx + E.ux * s; E.z = E.sz + E.uz * s; E.y = this.sim.world.heightAt(E.x, E.z); const h = this.sim.horde;
    if (t >= E.nextLure && h.lure) { // the front keeps calling the idle dead a little ahead of itself. The first call gathers the body of the herd.
      const first = E.nextLure === 0; E.nextLure = t + HERD_LURE_EVERY; E.pulled += h.lure(E.x + E.ux * 35, E.z + E.uz * 35, first ? { maxDist: 220, max: 45 } : { maxDist: 85, max: 18 });
    }
    if (t >= E.nextSay) { E.nextSay = t + HERD_SAY_EVERY; this.sim.out.near(E.x, E.z, NOISE.herd * 5, { t: 'sound', k: 'herd', x: +E.x.toFixed(1), y: +(E.y + 1).toFixed(1), z: +E.z.toFixed(1), r: NOISE.herd, by: 0 }); } // their own din: heard by players, not fed back to the dead
    if (t >= E.nextShow) { E.nextShow = t + HERD_SHOW_EVERY; this.show(E); }
  }

  // --- helicopter drop ---------------------------------------------------------------------------
  _start_drop({ x, z, crash } = {}) {
    const r = this._rng(), g = x !== undefined ? this._ground(x, z) : this._awayFrom(220, 430, 110); if (!g) return null;
    const a = r.range(0, Math.PI * 2), edge = (ang, d) => { let k = d; while (k > 60 && !this._inMap(g.x + Math.sin(ang) * k, g.z + Math.cos(ang) * k, 20)) k -= 20; return { x: g.x + Math.sin(ang) * k, z: g.z + Math.cos(ang) * k }; };
    const A = edge(a, 720), B = edge(a + Math.PI + r.range(-.5, .5), 720), leg = (p, q) => ({ x0: +p.x.toFixed(1), z0: +p.z.toFixed(1), x1: +q.x.toFixed(1), z1: +q.z.toFixed(1), dur: +(hyp(p.x, p.z, q.x, q.z) / HELI_SPEED).toFixed(2) });
    const down = crash ?? r.chance(CRASH), legs = down ? [leg(A, g)] : [leg(A, g), leg(g, B)], f = r.range(.15, .6) * FUZZ, fa = r.range(0, Math.PI * 2);
    return { phase: 'radio', crash: down, legs, flight: legs.reduce((s, L) => s + L.dur, 0), land: legs[0].dur, x: g.x + Math.sin(fa) * f, z: g.z + Math.cos(fa) * f, y: g.y, r: FUZZ, gx: g.x, gz: g.z, gy: g.y, node: g.n,
      nextHeli: 0, nextFlare: 0, pry: new Set(), until: this.sim.time + LEAD + legs[0].dur + DROP_LIFE,
      text: `Radio: a supply helicopter is coming in over ${this.place(g.x, g.z)}. It will be loud, and so will the flare` };
  }
  _drop(E, t, dt) {
    const sim = this.sim, fly = t - E.t0 - LEAD;
    if (E.phase === 'radio' && fly >= 0) { E.phase = 'inbound'; E.text = 'The helicopter is in the air. Listen for it'; this.show(E); }
    if (fly >= 0 && fly < E.flight && t >= E.nextHeli) { E.nextHeli = t + HELI_EVERY; const q = legPos(E.legs, fly), w = sim.world; sim.noise(q.x, w.heightAt(q.x, q.z) + 2, q.z, 'helicopter', { by: 0, node: w.groundCell(q.x, q.z), quiet: true }); } // clients fly it from the legs
    if (E.phase === 'inbound' && fly >= E.land) { // the crate is down
      E.phase = 'down'; E.x = E.gx; E.z = E.gz; E.y = E.gy; E.r = 0; E.landed = t;
      if (E.crash) { sim.combat.explode(E.x, E.y + 1, E.z, 9, 90, 0); sim.combat.ignite(E.x + 2, E.y, E.z + 1, { radius: 4, burn: 70 }, 0); E.text = 'The helicopter went down. The crate is in the wreck'; }
      else E.text = 'The crate is down. The flare is burning and everything can hear it';
      this.show(E);
    }
    if (E.phase === 'down' && t - E.landed < FLARE_S && t >= E.nextFlare) { E.nextFlare = t + FLARE_EVERY; sim.noise(E.x, E.y + .4, E.z, 'flare', { by: 0, node: E.node }); }
    if (E.pry.size) this._pryNoise(E, t);
    if (E.open && t - E.openAt > OPEN_LINGER) this.end(E); else if (!E.open && t >= E.until) this.end(E);
  }

  // --- lockbox in a tower ------------------------------------------------------------------------
  _start_stash({ b, floor } = {}) {
    const w = this.sim.world, r = this._rng(), towers = w.buildings.filter(q => q.type === 'tower' || q.type === 'highrise'); if (!towers.length) return null;
    const B = b !== undefined ? w.buildings[b] : r.pick(towers), high = B.layout.loot.filter(s => floor !== undefined ? s.f === floor : s.f >= Math.max(2, Math.floor(B.floors * .5))); if (!high.length) return null;
    const s = r.pick(high), n = w.bnode(B, s.f, s.x, s.z), x = w.worldX(n), z = w.worldZ(n), hosp = w.buildings.find(q => q.type === 'hospital');
    const hx = hosp ? hosp.x + hosp.w / 2 - HALF : 0, hz = hosp ? hosp.z + hosp.d / 2 - HALF : 0, where = hosp && hyp(hx, hz, x, z) < 45 ? 'next to the hospital' : hosp ? `${dirName(hx, hz, x, z)} of the hospital` : 'downtown';
    return { phase: 'waiting', b: B.id, floor: s.f, node: n, x, z, y: w.nodeY(n, x, z), r: 0, wired: r.chance(.5), pry: new Set(), nextSiren: 0, until: this.sim.time + STASH_LIFE,
      text: `Radio: someone left a lockbox on floor ${s.f + 1} of the ${B.type === 'tower' ? 'glass office tower' : 'high-rise'} ${where}. They say the stairs are not empty` };
  }
  _stash(E, t) {
    if (E.pry.size) this._pryNoise(E, t);
    if (E.siren && t < E.siren && t >= E.nextSiren) { E.nextSiren = t + SIREN_EVERY; this.sim.noise(E.x, E.y + 1, E.z, 'siren', { by: 0, node: E.node }); }
    if (E.open ? t - E.openAt > SIREN_S + OPEN_LINGER : t >= E.until) this.end(E);
  }

  // --- saving ------------------------------------------------------------------------------------
  serialize() { return { rng: this.rng.s, next: this.next, started: this.started, list: [...this.list.values()].map(E => ({ ...E, pry: undefined })) }; }
  restore(d) { if (d.rng) this.rng.s = d.rng; this.next = d.next || {}; this.started = d.started || 0; for (const E of d.list || []) { if (!PLAN[E.kind]) throw new Error(`unknown event ${E.kind} in save`); if (PRY_S[E.kind]) E.pry = new Set(); this.list.set(E.id, E); } }
}
