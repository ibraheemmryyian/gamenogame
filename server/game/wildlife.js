// Wild animals and birds. They have homes all over the map, worked out from what the land there is (trees, streets, water),
// and are only awake near a player. Nothing here creates a zombie: animals make noise, bleed and give people away.
//   deer, rabbits, foxes, rats   run from people, from the dead and from gunfire. A deer that sees you barks.
//   boar                         stand their ground: come too close and they charge.
//   dogs                         a pack barks at you, which the dead can hear, and goes for you if you are hurt.
//   birds                        a flock put up by running feet is loud, and everyone can see where it came from.
//                                Crows circle over bodies, so a body shows from far away.
// A wounded animal leaves a trail of blood, and the dead hunt it. A dead one can be butchered with a blade, or feeds them.
// Wire and numbers: shared/wildlife.js.
import { HALF, N, NF, ZS } from '../../shared/constants.js';
import { ANIMALS, SPECIES, BIRDS, BEAST, BIRD, CRY, CRY_QUIET, TRACE, TRACKS, BUTCHER_S, WILD_REACH, BLADES, SHY, flightAt } from '../../shared/wildlife.js';
import { ITEMS } from '../../shared/items.js';
import { ANIM } from '../../shared/protocol.js';
import { soft } from '../../shared/weather.js';
import { RNG, hash32 } from '../../shared/rng.js';
import * as Inv from './inv.js';
import { hyp, angDiff, clamp } from './util.js';

const TILE = 128, WAKE = 250, SLEEP = 310, FLOCK_WAKE = 440, FLOCK_SLEEP = 500, THINK = .25, SEND = .2, REGROW = 1800, KIN_CLEAR = 95;
const BODY_S = 1500, BLOOD_S = 700, BLOOD_EVERY = 6, MAX_TRACES = 260, MAX_TRACKS = 180, TRACK_SEE = 48, TRAIL_M = 75, TRACE_SEE = 240, BLOOD_SEE = 60, FLOCK_SEE = 470;
export const PREY0 = 1_000_000; // ids the horde knows wounded animals by: far above any person's
const LOUD = new Set(['pistol', 'rifle', 'shotgun', 'explosion', 'pistol_suppressed', 'rifle_suppressed', 'tree_fall', 'car_alarm', 'siren', 'helicopter', 'glass', 'door_bash', 'chop', 'hammer', 'scream', 'noisemaker', 'sawmill', 'tin_alarm']);
/** how noticeable a person is: running, walking, standing, creeping */
const loudness = a => (a.speed > 4 ? 1.4 : a.crouch ? .22 : a.speed > 2.1 ? 1 : a.speed > .3 ? .7 : .45);
const TURNS = [0, .35, -.35, .75, -.75, 1.2, -1.2, 1.7, -1.7, 2.4, -2.4];

/** what lives in one 128 m square, from what stands in it. A list of [kind, chance] */
export function habitat({ trees, paved, water, houses }) {
  const l = []; const add = (k, p) => l.push([k, p]);
  if (paved > .22) { add('pigeon', .95); add('pigeon', .5); add('rat', .8); add('rat', .45); add('crow', .4); add('dog', .2); add('starling', .15); return l; }
  if (water > .12) { add('duck', .95); add('duck', .4); }
  if (houses) { add('rat', .4); add('dog', .32); add('pigeon', .4); add('starling', .5); add('rabbit', .3); }
  if (trees > 90) { add('deer', .42); add('boar', .24); add('fox', .2); add('rabbit', .35); add('starling', .5); add('crow', .3); }
  else if (trees > 25) { add('deer', .36); add('rabbit', .55); add('fox', .14); add('starling', .42); add('crow', .35); }
  else { add('rabbit', .5); add('crow', .35); add('starling', .3); add('deer', .16); }
  return l;
}

export class Wildlife {
  constructor(sim) {
    this.sim = sim; this.rng = new RNG(hash32(sim.seed, 7117)); // its own dice, so animals never shift anyone else's
    this.groups = []; this.flocks = []; this.beasts = new Map(); this.traces = new Map(); this.known = new Map();
    this.shy = SHY; this.smells = []; this.prints = []; this.nextId = 1; this.acc = 0; this.wakeT = 0; this.crowT = 0; this.sendT = 0; this.stats = { startled: 0, barks: 0, killed: 0 };
    this._index(); this._settle();
  }

  // --- the land ------------------------------------------------------------------------------------
  _index() { // trees by 32 m cell: somewhere to land
    this.wood = new Map(); for (const t of this.sim.world.trees) { const k = this._cell(t.x, t.z); let l = this.wood.get(k); if (!l) this.wood.set(k, l = []); l.push(t); }
  }
  _cell(x, z) { return Math.floor((x + HALF) / 32) * 4096 + Math.floor((z + HALF) / 32); }
  _open(n) { const w = this.sim.world; return n >= 0 && n < N * N && w.bOf[n] < 0 && !(w.flags[n] & (NF.BLOCKED | NF.WATER | NF.HOLE | NF.HAZARD)); }
  /** places where people live and shoot at things that move: nothing wild settles there */
  _lived(x, z, pad = 40) { return this.sim.world.sites.some(s => s.faction && hyp(s.x - HALF, s.z - HALF, x, z) < s.r + pad); }
  _settle() {
    const w = this.sim.world, K = Math.floor(N / TILE), r = new RNG(hash32(this.sim.seed, 7118)), S = Array.from({ length: K * K }, () => ({ trees: 0, paved: 0, water: 0, houses: 0 }));
    const at = (x, z) => S[clamp(Math.floor(z / TILE), 0, K - 1) * K + clamp(Math.floor(x / TILE), 0, K - 1)];
    for (const t of w.trees) at(t.x + HALF, t.z + HALF).trees++;
    for (const b of w.buildings) at(b.x + b.w / 2, b.z + b.d / 2).houses++;
    for (let j = 0; j < K; j++) for (let i = 0; i < K; i++) {
      const q = S[j * K + i]; let street = 0, wet = 0; for (let v = 4; v < TILE; v += 8) for (let u = 4; u < TILE; u += 8) { const n = (j * TILE + v) * N + i * TILE + u, s = w.surface[n]; if (s === 1 || s === 4 || w.bOf[n] >= 0) street++; if (w.flags[n] & NF.WATER) wet++; } q.paved = street / 256; q.water = wet / 256;
      for (const [kind, p] of habitat(q)) {
        if (!r.chance(p)) continue; const bird = BIRDS[kind], wet = kind === 'duck'; let P = null;
        for (let k = 0; k < 24 && !P; k++) { const x = i * TILE + r.range(6, TILE - 6) - HALF, z = j * TILE + r.range(6, TILE - 6) - HALF, n = w.groundCell(x, z); if (Math.max(Math.abs(x), Math.abs(z)) > HALF - 24) continue; if (wet ? (w.flags[n] & NF.WATER) : this._open(n)) P = { x: w.worldX(n), z: w.worldZ(n) }; }
        if (!P || this._lived(P.x, P.z)) continue;
        if (bird) this.flocks.push({ id: this.nextId++, kind, n: r.int(...bird.n), hx: P.x, hz: P.z, x: P.x, z: P.z, y: 0, s: BIRD.PERCH, r: 5, awake: false, until: 0, nervous: 0, ver: 0 });
        else { const n = r.int(...SPECIES[kind].n); this.groups.push({ id: this.nextId++, kind, hx: P.x, hz: P.z, x: P.x, z: P.z, cap: n, n, grow: 0, awake: false }); }
      }
    }
  }

  // --- helpers ---------------------------------------------------------------------------------------
  /** A cry is a sound like any other, except that the quiet ones do not reach the dead. */
  cry(kind, x, y, z, { dead = !CRY_QUIET.includes(kind) } = {}) {
    const sim = this.sim, r = CRY[kind]; if (!r) throw new Error(`unknown cry ${kind}`); const node = sim.world.nodeAt(x, z, y);
    if (dead) { sim.horde.noise(x, y, z, r, { kind, node }); sim.people.hear(x, y, z, r, kind, node, 0); }
    sim.out.near(x, z, Math.max(30, r * 1.5), { t: 'sound', k: kind, x: +x.toFixed(1), y: +y.toFixed(1), z: +z.toFixed(1), r, by: 0 });
  }
  /** how well animals notice people in this weather: a wet day is a hunter's day */
  keen() { const w = this.sim.weather; return (w.carry + w.sight) / 2; }
  _players() { return [...this.sim.players.online()]; }
  /** how far you can go from x,z in a direction before something is in the way */
  _clear(x, z, a, max) { const w = this.sim.world, sx = Math.sin(a), sz = Math.cos(a); for (let d = 1.2; d <= max; d += 1.2) if (!this._open(w.groundCell(x + sx * d, z + sz * d))) return d - 1.2; return max; }
  _way(a, want, look) { let best = want, bd = -1; for (const t of TURNS) { const d = this._clear(a.x, a.z, want + t, look); if (d >= look) return want + t; if (d - Math.abs(t) * 2 > bd) { bd = d - Math.abs(t) * 2; best = want + t; } } return best; }
  _spot(x, z, r) { for (let k = 0; k < 14; k++) { const a = this.rng.range(0, 6.283), d = this.rng.range(0, r), n = this.sim.world.groundCell(x + Math.sin(a) * d, z + Math.cos(a) * d); if (this._open(n)) return n; } return -1; }
  /** the dead that are up and about near a point: how many, and where the nearest is */
  _deadNear(x, z, r) { const h = this.sim.horde; let n = 0, i = -1, bd = r; h.queryRadius(x, z, r, j => { const s = h.state[j]; if (s === ZS.DORMANT || s === ZS.DEAD) return; n++; const d = hyp(h.x[j], h.z[j], x, z); if (d <= bd) { bd = d; i = j; } }); return n ? { n, d: bd, x: h.x[i], z: h.z[i] } : null; }

  // --- a tick ----------------------------------------------------------------------------------------
  tick(dt) {
    const t = this.sim.time, ps = this._players();
    if ((this.wakeT -= dt) <= 0) { this.wakeT = 1; this._wake(ps, t); this._rot(t); }
    for (const a of this.beasts.values()) { if (t >= a.thinkAt) { a.thinkAt = t + THINK; this._think(a, t, ps); } if (this.beasts.has(a.id)) this._walk(a, dt, t); }
    for (const f of this.flocks) if (f.awake) this._bird(f, t);
    if ((this.crowT -= dt) <= 0) { this.crowT = 4; this._crows(t); }
    if ((this.sendT -= dt) <= 0) { this.sendT += SEND; for (const p of ps) this._tell(p, t); }
  }
  /** only the wild things near somebody are really there; the rest are a number and a place */
  _wake(ps, t) {
    const near = (x, z) => { let b = Infinity; for (const p of ps) { const d = hyp(p.x, p.z, x, z); if (d < b) b = d; } return b; };
    for (const g of this.groups) {
      if (g.n < g.cap && t > g.grow) { g.n++; g.grow = t + REGROW; }
      const d = near(g.x, g.z);
      if (!g.awake && g.n && d < WAKE && d > (SPECIES[g.kind].see > 100 ? KIN_CLEAR : 30)) this._rouse(g, t); // never popping up beside someone
      else if (g.awake && d > SLEEP) { for (const a of this._kin(g)) this.beasts.delete(a.id); g.awake = false; }
    }
    for (const f of this.flocks) { const d = near(f.x, f.z); if (!f.awake && d < FLOCK_WAKE) { f.awake = true; this._settleFlock(f, t); } else if (f.awake && d > FLOCK_SLEEP) { f.awake = false; f.x = f.hx; f.z = f.hz; f.s = BIRD.PERCH; } }
  }
  _kin(g) { const l = []; for (const a of this.beasts.values()) if (a.g === g) l.push(a); return l; }
  _rouse(g, t) {
    g.awake = true; g.flee = 0; g.mood = 0; this._trail(g); const S = SPECIES[g.kind], w = this.sim.world;
    for (let k = 0; k < g.n; k++) {
      const n = this._spot(g.x, g.z, 7); if (n < 0) continue; const id = this.nextId++, x = w.worldX(n), z = w.worldZ(n);
      this.beasts.set(id, { id, g, kind: g.kind, k: ANIMALS.indexOf(g.kind), S, x, z, y: w.nodeY(n, x, z), node: n, yaw: this.rng.range(-3, 3), hp: S.hp, st: BEAST.GRAZE, speed: 0, want: 0, until: t + this.rng.range(1, 9), thinkAt: t + this.rng.range(0, THINK), bleed: 0, alive: true, stuck: 0, nip: 0, lead: k === 0, size: this.rng.range(.88, 1.08) });
    }
  }
  _awakeHour(S) { const dark = this.sim.dark; return S.night === .5 || (S.night === 1) === dark; }

  // --- what an animal decides, four times a second ------------------------------------------------------
  _think(a, t, ps) {
    const S = a.S, g = a.g; if (a.bleed > 0) { a.hp -= THINK * .35; if (hyp(a.x, a.z, a.bx ?? 1e9, a.bz ?? 1e9) > BLOOD_EVERY) { a.bx = a.x; a.bz = a.z; this.bleedOn(a.x, a.y, a.z, .5); } if (a.hp <= 0) return this._die(a, a.by || 0); }
    const Z = S.dead ? this._deadNear(a.x, a.z, S.dead) : null; let who = null, wd = 1e9;
    for (const p of this.sim.actors.values()) { if (!p.alive || Math.abs(p.y - a.y) > 6) continue; const d = hyp(p.x, p.z, a.x, a.z); if (d < 60 && d < wd) { wd = d; who = p; } }
    if (Z) { a.scared = 'dead'; return this._bolt(a, Z.x, Z.z, t); }
    if (g.flee > t && a.st !== BEAST.RUN) return this._bolt(a, g.fx, g.fz, t, true);
    if (this.shy && who && wd < this.shy && a.kind !== 'rat' && a.st !== BEAST.RUN) { a.scared = 'person'; a.foe = 0; if (a.kind === 'boar') this.cry('boar_grunt', a.x, a.y + .6, a.z); return this._bolt(a, who.x, who.z, t); }
    if (a.kind === 'dog') return this._dog(a, who, wd, t, ps); if (a.kind === 'boar') return this._boar(a, who, wd, t);
    if (a.st === BEAST.RUN) { if (t < a.until || (who && wd < S.fear * 1.3 * loudness(who))) { this._keepRunning(a, t); return; } this._calm(a, t, true); return; }
    if (who) {
      const R = S.fear * loudness(who) * (a.bleed ? 1.5 : 1) * this.keen(); if (wd < R) { if (a.kind === 'deer' && t > (g.barkAt || 0)) { g.barkAt = t + 9; this.cry('deer_alarm', a.x, a.y + 1, a.z); } a.scared = 'person'; return this._bolt(a, who.x, who.z, t); }
      if (wd < R * 1.6) { a.st = BEAST.ALERT; a.want = 0; a.yaw = Math.atan2(who.x - a.x, who.z - a.z); a.until = t + this.rng.range(1.5, 4); return; } // head up, looking straight at you: the last warning
    }
    this._idle(a, t);
  }
  _idle(a, t) {
    if (t < a.until) return; const S = a.S, g = a.g, r = this.rng;
    if ((!this._awakeHour(S) && r.chance(.7)) || (a.kind !== 'boar' && r.chance(this.sim.weather.now.rain * .8))) { a.st = BEAST.REST; a.want = 0; a.until = t + r.range(12, 40); return; }
    const far = hyp(a.x, a.z, g.x, g.z), meal = a.kind === 'fox' || a.kind === 'dog' || a.kind === 'boar' || a.kind === 'rat' ? this._meal(a, 55) : null;
    if (meal && hyp(meal.x, meal.z, a.x, a.z) < 1.4) { a.st = BEAST.GRAZE; a.want = 0; a.yaw = Math.atan2(meal.x - a.x, meal.z - a.z); a.until = t + r.range(4, 12); return; }
    if (a.lead && r.chance(.2)) { const n = this._spot(g.hx, g.hz, 45); if (n >= 0) { g.x = this.sim.world.worldX(n); g.z = this.sim.world.worldZ(n); } } // the herd follows its leader's idea of better grass
    if (meal || far > 9 || r.chance(.45)) { const T = meal || (far > 9 ? g : { x: a.x + r.range(-7, 7), z: a.z + r.range(-7, 7) }); a.st = BEAST.WALK; a.want = S.walk * r.range(.8, 1.2); a.dir = this._way(a, Math.atan2(T.x - a.x, T.z - a.z), 4); a.until = t + r.range(1.5, 5); return; }
    a.st = BEAST.GRAZE; a.want = 0; a.yaw += r.range(-.5, .5); a.until = t + r.range(3, 12); if (a.kind === 'boar' && r.chance(.25)) this.cry('boar_grunt', a.x, a.y + .5, a.z); if (a.kind === 'fox' && this.sim.dark && r.chance(.08)) this.cry('fox_call', a.x, a.y + .4, a.z);
  }
  _calm(a, t, moved) { a.st = BEAST.ALERT; a.want = 0; a.until = t + this.rng.range(2, 6); if (moved && a.lead && this._open(a.node)) { a.g.x = a.x; a.g.z = a.z; } }
  /** run from a point, and take the others along */
  _bolt(a, x, z, t, told = false) {
    const S = a.S, g = a.g; if (!told && g.flee < t) { g.flee = t + 1.2; g.fx = x; g.fz = z; }
    const was = a.st === BEAST.RUN; a.st = BEAST.RUN; a.want = S.run * (a.hp < S.hp * .5 ? .62 : 1) * this.rng.range(.93, 1.04); a.fx = x; a.fz = z; if (!was || a.until < t + 1) a.until = t + S.far / S.run * this.rng.range(.8, 1.3);
    if (!was || t > (a.turnAt || 0)) { a.turnAt = t + .7; a.dir = this._way(a, Math.atan2(a.x - x, a.z - z) + this.rng.range(-.3, .3), 9); }
  }
  _keepRunning(a, t) { if (t > (a.turnAt || 0)) { a.turnAt = t + .6; const away = Math.atan2(a.x - a.fx, a.z - a.fz); a.dir = this._way(a, a.dir + clamp(angDiff(away, a.dir), -.4, .4), 9); } }
  _boar(a, who, wd, t) {
    if (a.st === BEAST.RUN) { if (t < a.until) this._keepRunning(a, t); else this._calm(a, t, true); return; }
    if (a.foe) { // charging, or about to
      const p = this.sim.actors.get(a.foe); if (!p || !p.alive || t > a.until || hyp(p.x, p.z, a.x, a.z) > 26) { a.foe = 0; if (p) return this._bolt(a, p.x, p.z, t); return this._calm(a, t); }
      if (t < a.chargeAt) { a.yaw = Math.atan2(p.x - a.x, p.z - a.z); return; } if (a.st !== BEAST.BITE) this.cry('boar_charge', a.x, a.y + .6, a.z);
      a.st = BEAST.BITE; a.want = a.S.run; a.dir = Math.atan2(p.x - a.x, p.z - a.z);
      if (hyp(p.x, p.z, a.x, a.z) < 1.35 && Math.abs(p.y - a.y) < 1.4) { this._hurtPerson(p, 19, a); a.foe = 0; this._bolt(a, p.x, p.z, t); } return;
    }
    if (!this.shy && who && wd < 7.5 * (who.crouch ? .6 : 1) && t > a.nip) { a.foe = who.id; a.nip = t + 9; a.st = BEAST.THREAT; a.want = 0; a.chargeAt = t + 1.3; a.until = t + 5; a.yaw = Math.atan2(who.x - a.x, who.z - a.z); this.cry('boar_grunt', a.x, a.y + .6, a.z); return; }
    if (who && wd < (this.shy ? 18 : 14) && a.st !== BEAST.THREAT) { a.st = this.shy ? BEAST.THREAT : BEAST.ALERT; a.want = 0; a.yaw = Math.atan2(who.x - a.x, who.z - a.z); a.until = t + 2; return; }
    this._idle(a, t);
  }
  /** A pack follows you at a distance and barks. It comes in when you are hurt, or when you walk into the middle of it. */
  _dog(a, who, wd, t, ps) {
    const g = a.g, kin = g.n; if (a.st === BEAST.RUN && a.scared !== 'heel') { if (t < a.until) this._keepRunning(a, t); else this._calm(a, t); return; }
    if (g.cowed > t) return this._idle(a, t); let foe = g.foe ? this.sim.actors.get(g.foe) : null;
    if (a.lead || !this.beasts.has(g.leader)) {
      g.leader = a.id; let best = null, bd = 46; for (const p of ps) { const d = hyp(p.x, p.z, a.x, a.z); if (p.alive && this.sim.world.bOf[p.node] < 0 && !p.perch && d < bd * (p.crouch ? .5 : 1)) { bd = d; best = p; } }
      if (best && hyp(best.x, best.z, g.hx, g.hz) < 120) { if (g.foe !== best.id) { g.foe = best.id; g.bold = 0; } foe = best; g.lost = t + 8; } else if (foe && t > (g.lost || 0)) { g.foe = 0; foe = null; }
      if (foe) { const weak = foe.hp < 45 || foe.bleed > 0, close = hyp(foe.x, foe.z, a.x, a.z) < 5; if (!this.shy && kin >= 2 && t > (g.rest || 0) && !(g.bold > t) && (weak || close || (this.sim.dark && kin >= 4 && this.rng.chance(.01)))) { g.bold = t + 12; g.rest = t + 24; this.cry('dog_growl', a.x, a.y + .5, a.z); } }
    }
    if (!foe || !foe.alive) { if (this.sim.dark && a.lead && this.rng.chance(.0012)) this.cry('dog_howl', a.x, a.y + .5, a.z); return this._idle(a, t); }
    const d = hyp(foe.x, foe.z, a.x, a.z), to = Math.atan2(foe.x - a.x, foe.z - a.z);
    if (g.bold > t) {
      if (d < 1.25 && Math.abs(foe.y - a.y) < 1.2) { if (t > a.nip) { a.nip = t + 1.3; a.st = BEAST.BITE; a.want = 0; a.yaw = to; this._hurtPerson(foe, 8, a); } return; }
      a.st = BEAST.RUN; a.scared = 'heel'; a.want = a.S.run; a.dir = this._way(a, to, Math.min(3, d)); return;
    }
    a.scared = null; const ring = (this.shy ? this.shy + 4.5 : 11) + (a.id % 4) * 2.2, side = a.id % 2 ? 1 : -1; // circling: never quite in reach
    if (d < ring - 3) { a.st = BEAST.WALK; a.want = 3.2; a.dir = this._way(a, to + Math.PI, 3); } else if (d > ring + 5) { a.st = BEAST.WALK; a.want = d > 26 ? 5.5 : 2.6; a.dir = this._way(a, to, 3); } else if (this.rng.chance(.3)) { a.st = BEAST.WALK; a.want = 1.5; a.dir = this._way(a, to + side * 1.45, 3); } else { a.st = BEAST.THREAT; a.want = 0; a.yaw = to; }
    if (t > (g.barkAt || 0) && a.want < 3) { g.barkAt = t + this.rng.range(2.2, 5.5); this.stats.barks++; a.st = BEAST.THREAT; a.yaw = to; this.cry('dog_bark', a.x, a.y + .5, a.z); }
  }
  _hurtPerson(p, dmg, a) { const l = hyp(p.x, p.z, a.x, a.z) || 1; this.sim.combat.hurt(p, dmg, { kind: 'beast', dx: (p.x - a.x) / l, dz: (p.z - a.z) / l }); this.sim.combat._blood(p.x, p.y + .7, p.z, (p.x - a.x) / l, (p.z - a.z) / l, false); }
  _walk(a, dt, t) {
    const k = a.want > a.speed ? 14 : 18; a.speed += clamp(a.want - a.speed, -k * dt, k * dt); if (a.speed < .05) { a.speed = 0; return; }
    const w = this.sim.world, turn = angDiff(a.dir ?? a.yaw, a.yaw), rate = (a.st === BEAST.RUN || a.st === BEAST.BITE ? 6 : 3) * dt; a.yaw += clamp(turn, -rate, rate); const go = a.speed * dt * (Math.abs(turn) > 1.2 ? .5 : 1), ox = a.x, oz = a.z, on = a.node;
    w.move(a, Math.sin(a.yaw) * go, Math.cos(a.yaw) * go, a.S.r); if (!this._open(a.node) && this._open(on)) { a.x = ox; a.z = oz; a.node = on; } // not into houses, not into the lake
    a.y = w.nodeY(a.node, a.x, a.z); if (TRACKS.every[a.kind]) this.step(a, a.kind); if (hyp(a.x, a.z, ox, oz) < go * .3) { if (++a.stuck > 4) { a.stuck = 0; a.dir = a.yaw + (this.rng.chance(.5) ? 1 : -1) * this.rng.range(1, 2.4); a.turnAt = t + .5; } } else a.stuck = 0;
  }

  // --- being shot, bitten, butchered --------------------------------------------------------------------
  /** the nearest animal on a ray, for bullets: {a, dist, head} or null */
  ray(ox, oy, oz, dx, dy, dz, max) {
    let best = null; const hor = dx * dx + dz * dz; if (hor < 1e-6) return null;
    for (const a of this.beasts.values()) { const rx = a.x - ox, rz = a.z - oz, T = (rx * dx + rz * dz) / hor; if (T < 0 || T > max || (best && T >= best.dist)) continue; const off = Math.hypot(rx - dx * T, rz - dz * T), y = oy + dy * T - a.y; if (off > a.S.r * 1.25 || y < 0 || y > a.S.h * 1.1) continue; best = { a, dist: T, head: y > a.S.h * .82 && off < a.S.r * .6 }; } return best;
  }
  /** animals within reach of a swing */
  reach(p, reach, yaw, cone) { const l = []; for (const a of this.beasts.values()) { const d = hyp(a.x, a.z, p.x, p.z) - a.S.r * .6; if (d > reach || Math.abs(a.y - p.y) > 1.5) continue; const dir = Math.atan2(a.x - p.x, a.z - p.z); if (Math.abs(angDiff(dir, yaw)) < cone) l.push({ d, w: a, dir }); } return l; }
  hurt(a, dmg, by = 0) {
    if (!a.alive || !(dmg > 0)) return; const t = this.sim.time, src = by ? this.sim.actors.get(by) : null; a.hp -= dmg; a.bleed = 1; a.by = by;
    if (a.hp <= 0) return this._die(a, by); if (a.kind === 'dog') this.cry('dog_yelp', a.x, a.y + .4, a.z);
    if (a.kind === 'boar' && src && !a.foe && hyp(src.x, src.z, a.x, a.z) < 24) { a.foe = src.id; a.chargeAt = t + .3; a.until = t + 7; a.st = BEAST.THREAT; a.want = 0; return; }
    a.scared = 'person'; const S = src || { x: a.x + this.rng.range(-1, 1), z: a.z + this.rng.range(-1, 1) }; if (a.kind === 'dog') { a.g.bold = 0; a.g.rest = t + 30; } this._bolt(a, S.x, S.z, t);
  }
  _die(a, by) {
    a.alive = false; this.beasts.delete(a.id); const g = a.g, t = this.sim.time; g.n--; if (g.grow < t) g.grow = t + REGROW; this.stats.killed++; if (g.kind === 'dog') { g.cowed = t + 40; g.foe = 0; g.flee = t + 1.2; g.fx = a.x; g.fz = a.z; } if (g.n <= 0) g.awake = false;
    if (a.S.hp > 10) this.cry('animal_die', a.x, a.y + .4, a.z); this.carcass(a.kind, a.x, a.y, a.z, a.yaw, by); this.bleedOn(a.x, a.y, a.z, 1.2);
  }
  /** a body on the ground. Returns the trace */
  carcass(kind, x, y, z, yaw, by = 0) { const S = SPECIES[kind]; return this.mark(TRACE.CARCASS, x, y, z, { k: kind, yaw, left: S.meat ? S.meat[1] : 0, hide: S.hide, by }, BODY_S); }
  /** the horde caught it */
  bitten(id, dmg, zombie) { const a = this.beasts.get(id - PREY0); if (!a) return; this.sim.combat._blood(a.x, a.y + .5, a.z, 0, 0, false); this.hurt(a, dmg * 1.6); }
  /** Wounded animals near a player, for the horde to hunt: they smell the blood. Few at a time, since each costs the horde a path. */
  prey(list) {
    let n = 0; for (const a of this.beasts.values()) { if (!a.bleed || a.S.hp < 30) continue; let near = false; for (const p of this.sim.players.online()) if (hyp(p.x, p.z, a.x, a.z) < 110) { near = true; break; } if (!near) continue; if (++n > 4) break; list.push({ id: PREY0 + a.id, x: a.x, y: a.y, z: a.z, node: a.node, speed: a.speed, crouch: false, light: 0, visible: true, alive: true, hp: a.hp }); }
    return list;
  }
  interact(p, id) {
    const T = this.traces.get(id); if (!T || T.kind === TRACE.BLOOD || T.kind === TRACE.TRACK) return 'Nothing there'; if (hyp(T.x, T.z, p.x, p.z) > WILD_REACH || Math.abs(T.y - p.y) > 2) return 'Too far away'; if (p.busy) return null;
    if (T.kind === TRACE.SCENE) return this.sim.happen.search(p, T); if (!T.left) return 'Nothing left on it'; if (!BLADES.some(b => Inv.count(p.inv, b))) return 'You need a knife for that';
    this.sim.combat.anim(p, ANIM.WORK, BUTCHER_S); this.sim.noise(p.x, p.y, p.z, 'loot', { by: p.id, node: p.node }); this.sim.out.to(p.id, { t: 'wildwork', id, s: BUTCHER_S });
    p.busy = { until: this.sim.time + BUTCHER_S, done: () => {
      if (!this.traces.has(id) || !T.left) return 'Someone got there first'; const [meat] = SPECIES[T.k].meat, got = [[meat, T.left]]; if (T.hide) got.push(['cloth', T.hide]); T.left = 0; T.hide = 0; T.ver++; T.until = Math.min(T.until, this.sim.time + 420);
      for (const [item, n] of got) { const left = Inv.add(p.inv, item, n); if (left) this.sim.loot.drop(item, left, null, p.x, p.y, p.z, p.node); this.sim.out.to(p.id, { t: 'toast', text: `${n} ${ITEMS[item].name}`, tone: 'good' }); } p.invDirty = true; this.bleedOn(T.x, T.y, T.z, 1.4); return null; } }; return null;
  }

  /** somebody cooked by a fire: it can be smelt, by dogs, foxes and now and then by the dead */
  cooked(p) {
    const t = this.sim.time; this.cry('sizzle', p.x, p.y + .3, p.z); this.smells = this.smells.filter(q => q.until > t && hyp(q.x, q.z, p.x, p.z) > 8); this.smells.push({ x: p.x, z: p.z, until: t + 150 });
    if (this.sim.horde.lure && t > (this.smeltAt || 0)) { this.smeltAt = t + 40; this.sim.horde.lure(p.x, p.z, { maxDist: 60, max: 1 }); }
  }

  // --- traces on the ground -----------------------------------------------------------------------------
  mark(kind, x, y, z, more = {}, life = 0) { const T = { id: this.nextId++, kind, x, y, z, yaw: 0, ver: 1, until: life ? this.sim.time + life : 0, ...more }; this.traces.set(T.id, T); return T; }
  /** prints: where the ground is bare or grown over, not on a road, and in dry weather only on dirt */
  _print(kind, x, z, yaw, life = 1) {
    const w = this.sim.world, n = w.groundCell(x, z), s = w.surface[n]; if (!this._open(n) || s === 1 || s === 2 || s === 4) return null; const wet = soft(this.sim.weather.now); if (!wet && s !== 3 && kind === 'boot') return null;
    const l = this.prints; while (l.length >= MAX_TRACKS) this.traces.delete(l.shift()); const T = this.mark(TRACE.TRACK, x, w.heightAt(x, z), z, { k: kind, yaw }, (wet ? TRACKS.wet : TRACKS.dry) * life); l.push(T.id); return T;
  }
  /** somebody or something has moved: leave a print every few metres */
  step(a, kind) { if (hyp(a.x, a.z, a.trackX ?? 1e9, a.trackZ ?? 1e9) < TRACKS.every[kind]) return; const x = a.trackX ?? a.x - Math.sin(a.yaw), z = a.trackZ ?? a.z - Math.cos(a.yaw); a.trackX = a.x; a.trackZ = a.z; this._print(kind, a.x, a.z, hyp(x, z, a.x, a.z) < 12 ? Math.atan2(a.x - x, a.z - z) : a.yaw); }
  /** where a herd came from before anyone was near enough to see: a trail that leads to it, oldest at the far end */
  _trail(g) {
    if (!TRACKS.every[g.kind]) return; const r = this.rng, e = TRACKS.every[g.kind], n = Math.floor(TRAIL_M / e); let x = g.x, z = g.z, a = r.range(0, 6.283); for (let k = 0; k < n; k++) { a += r.range(-.3, .3); const X = x + Math.sin(a) * e, Z = z + Math.cos(a) * e; this._print(g.kind, X, Z, Math.atan2(x - X, z - Z), 1 - .6 * k / n); x = X; z = Z; }
  }
  bleedOn(x, y, z, size) { let n = 0, old = null; for (const T of this.traces.values()) if (T.kind === TRACE.BLOOD) { n++; old ||= T; } if (n >= MAX_TRACES) this.traces.delete(old.id); return this.mark(TRACE.BLOOD, x, y, z, { size, yaw: this.rng.range(0, 6.28) }, BLOOD_S); }
  _rot(t) {
    for (const T of this.traces.values()) if (T.until && t > T.until) this.traces.delete(T.id); if (this.prints.length && !this.traces.has(this.prints[0])) this.prints = this.prints.filter(id => this.traces.has(id));
    for (const p of this.sim.actors.values()) if (p.alive && p.speed > .3 && this.sim.world.bOf[p.node] < 0 && (p.kind === 'player' || p.party || p.lame)) this.step(p, 'boot'); // so do your boots, for whoever comes after
    for (const p of this.sim.players.online()) if (p.bleed > 0 && p.alive && this.sim.world.bOf[p.node] < 0 && hyp(p.x, p.z, p.bledX ?? 1e9, p.bledZ ?? 1e9) > BLOOD_EVERY) { p.bledX = p.x; p.bledZ = p.z; this.bleedOn(p.x, p.y, p.z, .4 + .15 * p.bleed); } // you leave a trail too
    const h = this.sim.horde; for (const T of this.traces.values()) if (T.kind === TRACE.CARCASS && T.left && t > (T.fed || 0)) { T.fed = t + 6; let n = 0; h.queryRadius(T.x, T.z, 3, i => { if (h.state[i] !== ZS.DEAD && h.state[i] !== ZS.DORMANT) n++; }); if (n) { this.cry('feeding', T.x, T.y + .3, T.z); T.left = Math.max(0, T.left - 1); if (!T.left) T.ver++; } }
  }
  _meal(a, r) { let b = null, bd = r; for (const T of this.traces.values()) { if (T.kind !== TRACE.CARCASS || !T.left) continue; const d = hyp(T.x, T.z, a.x, a.z); if (d < bd) { bd = d; b = T; } }
    if (!b && this.smells.length && (a.kind === 'dog' || a.kind === 'fox')) for (const q of this.smells) { const d = hyp(q.x, q.z, a.x, a.z); if (q.until > this.sim.time && d < r * 1.6 && d > 14) return q; } return b; } // meat on a fire: they come as near as they dare

  // --- birds --------------------------------------------------------------------------------------------
  /** a place for this flock to be, near x,z: {x,y,z,r,s} */
  _landing(f, x, z, far = 45) {
    const w = this.sim.world, r = this.rng, sit = this.sim.dark;
    if (f.kind === 'duck') { for (let k = 0; k < 24; k++) { const X = x + r.range(-far, far), Z = z + r.range(-far, far), n = w.groundCell(X, Z); if (w.flags[n] & NF.WATER && w.flags[n] & NF.BLOCKED) return { x: X, z: Z, y: .02, r: 6, s: BIRD.SWIM }; } return { x: f.hx, z: f.hz, y: Math.max(.02, w.heightAt(f.hx, f.hz)), r: 4, s: BIRD.SWIM }; }
    if (f.kind === 'pigeon' && (sit || r.chance(.5))) { let b = null, bd = far + 40; for (const q of w.buildings) { const d = hyp(q.x + q.w / 2 - HALF, q.z + q.d / 2 - HALF, x, z) * r.range(.6, 1.4); if (d < bd && q.floors < 8) { bd = d; b = q; } } if (b) return { x: b.x + b.w / 2 - HALF, z: (r.chance(.5) ? b.z + .4 : b.z + b.d - .4) - HALF, y: b.topY + .05, r: Math.min(5, b.w / 2 - 1), s: BIRD.PERCH, line: 1 }; }
    if (f.kind !== 'pigeon' && (sit || r.chance(.6))) { let b = null, bd = 1e9; for (let i = -1; i <= 1; i++) for (let j = -1; j <= 1; j++) for (const t of this.wood.get(this._cell(x + i * 32, z + j * 32)) || []) { if (t.felled) continue; const d = hyp(t.x, t.z, x, z) * r.range(.5, 1.5); if (d < bd) { bd = d; b = t; } } if (b) return { x: b.x, z: b.z, y: b.y + 7.5 * b.s, r: 2.2, s: BIRD.PERCH, tree: b.id }; }
    const n = this._spot(x, z, far); if (n < 0) return { x: f.hx, z: f.hz, y: w.heightAt(f.hx, f.hz), r: 4, s: BIRD.FEED }; const X = w.worldX(n), Z = w.worldZ(n); return { x: X, z: Z, y: w.heightAt(X, Z), r: 2 + f.n * .18, s: BIRD.FEED };
  }
  _settleFlock(f, t) { Object.assign(f, { tree: undefined, line: undefined }, this._landing(f, f.hx, f.hz)); f.until = t + this.rng.range(8, 50); f.body = 0; f.ver++; }
  _flyTo(f, L, t, up = false) {
    const from = this.at(f, t); f.x0 = from.x; f.y0 = from.y; f.z0 = from.z; f.next = L; f.x = L.x; f.y = L.y; f.z = L.z; f.r = L.r; f.s = BIRD.FLY; f.t0 = t; f.dur = Math.max(1.5, hyp(f.x0, f.z0, f.x, f.z) / BIRDS[f.kind].speed); f.up = up ? 1 : 0; f.until = t + f.dur; f.ver++;
  }
  /** where the flock is now */
  at(f, t = this.sim.time) { return f.s === BIRD.FLY ? flightAt(f, (t - f.t0) / f.dur) : { x: f.x, y: f.y, z: f.z }; }
  /** put a flock up. `dead`: the dead did it, so they are not told again */
  startle(f, x, z, t, { dead = false } = {}) {
    if (f.s === BIRD.FLY && t - f.t0 < f.dur * .7) return false; const c = this.at(f, t), away = Math.atan2(c.x - x, c.z - z) + this.rng.range(-.6, .6), d = this.rng.range(55, 110); let X = c.x + Math.sin(away) * d, Z = c.z + Math.cos(away) * d;
    if (hyp(X, Z, f.hx, f.hz) > 170) { X = f.hx + this.rng.range(-40, 40); Z = f.hz + this.rng.range(-40, 40); } X = clamp(X, -HALF + 20, HALF - 20); Z = clamp(Z, -HALF + 20, HALF - 20);
    f.body = 0; f.nervous = t + 40; this.stats.startled++; this.cry('birds_up', c.x, c.y, c.z, { dead: !dead }); this._flyTo(f, this._landing(f, X, Z, 25), t, true); return true;
  }
  _bird(f, t) {
    if (f.s === BIRD.FLY) { if (t >= f.until) { const L = f.next; Object.assign(f, { tree: undefined, line: undefined }, L); f.next = null; f.until = t + (L.s === BIRD.CIRCLE ? this.rng.range(45, 100) : this.rng.range(18, 75)); f.ver++; } return; }
    if (t >= (f.lookAt || 0)) {
      f.lookAt = t + THINK; const B = BIRDS[f.kind], up = f.s === BIRD.CIRCLE; if (!up) {
        const k = (f.nervous > t ? 1.3 : 1) * this.keen(); for (const p of this.sim.actors.values()) { if (!p.alive) continue; const dy = f.y - p.y, d = Math.hypot(p.x - f.x, p.z - f.z, dy * .8); if (d < B.fear * loudness(p) * k && !(p.kind === 'npc' && p.speed < .3)) { this.startle(f, p.x, p.z, t); return; } }
        if (f.y - this.sim.world.heightAt(f.x, f.z) < 3 && f.s !== BIRD.SWIM) { const Z = this._deadNear(f.x, f.z, 7); if (Z) { this.startle(f, Z.x, Z.z, t, { dead: true }); return; } }
        if (f.tree !== undefined && this.sim.world.trees[f.tree]?.felled) { this.startle(f, f.x + .1, f.z, t, { dead: true }); return; }
      }
    }
    if (t < f.until) return; f.until = t + this.rng.range(18, 75); if (f.body && f.s === BIRD.CIRCLE) { const T = f.over; this._flyTo(f, { x: T.x + this.rng.range(-1, 1), z: T.z + this.rng.range(-1, 1), y: T.y, r: 2.2, s: BIRD.FEED }, t); return; }
    f.body = 0; if ((this.sim.dark || (this.sim.weather.now.rain > .5 && f.kind !== 'duck')) && f.s === BIRD.PERCH) return; if (this.rng.chance(.6)) this._flyTo(f, this._landing(f, f.hx, f.hz), t);
  }
  /** by day a flock of crows finds each body, circles over it, and comes down when nobody is standing there */
  _crows(t) {
    if (this.sim.dark) return; const w = this.sim.world, bodies = []; for (const T of this.traces.values()) if (T.kind === TRACE.CARCASS || (T.kind === TRACE.SCENE && T.crows)) bodies.push(T); for (const c of this.sim.loot.corpses.values()) if (t - c.at < BODY_S && w.bOf[w.nodeAt(c.x, c.z, c.y)] < 0) bodies.push({ id: -c.id, x: c.x, y: c.y, z: c.z });
    for (const T of bodies) { if (this.flocks.some(f => f.body === T.id)) continue; let b = null, bd = 260; for (const f of this.flocks) { if (f.kind !== 'crow' || !f.awake || f.body || f.nervous > t || f.s === BIRD.FLY) continue; const d = hyp(f.x, f.z, T.x, T.z); if (d < bd) { bd = d; b = f; } } if (!b) continue; b.body = T.id; b.over = { x: T.x, y: T.y, z: T.z }; this.cry('crow_call', b.x, b.y, b.z); this._flyTo(b, { x: T.x, z: T.z, y: T.y + 17, r: 9, s: BIRD.CIRCLE }, t); }
  }

  // --- hearing: every noise in the world comes past here (sim.noise) ----------------------------------------
  hear(x, y, z, r, kind) {
    if (!LOUD.has(kind)) return; const t = this.sim.time;
    for (const f of this.flocks) if (f.awake && f.s !== BIRD.CIRCLE) { const c = f.s === BIRD.FLY ? this.at(f, t) : f, d = hyp(c.x, c.z, x, z); if (d < Math.min(190, r * .55)) this.startle(f, x, z, t, { dead: true }); } // the dead heard the shot itself
    for (const g of this.groups) if (g.awake && g.flee < t) { const d = hyp(g.x, g.z, x, z); if (d < Math.min(170, r * .55)) { g.flee = t + 1.2; g.fx = x; g.fz = z; if (g.kind === 'dog') { g.bold = 0; g.rest = t + 20; g.foe = 0; } } }
  }

  // --- what each player is told -----------------------------------------------------------------------------
  forget(pid) { this.known.delete(pid); }
  _tell(p, t) {
    const out = this.sim.out; let K = this.known.get(p.id); if (!K) this.known.set(p.id, K = { flocks: new Map(), traces: new Map(), had: false }); const a = [];
    for (const q of this.beasts.values()) { const d = hyp(q.x, q.z, p.x, p.z); if (d < q.S.see) a.push(q.id, q.k, Math.round(q.x * 10), Math.round(q.z * 10), Math.round(angDiff(q.yaw, 0) * 100), q.st, Math.round(q.speed * 10)); }
    if (a.length || K.had) { K.had = a.length > 0; out.to(p.id, { t: 'fauna', a }); }
    for (const f of this.flocks) { const ver = K.flocks.get(f.id); if (!f.awake) { if (ver !== undefined) { K.flocks.delete(f.id); out.to(p.id, { t: 'flockGone', id: f.id }); } continue; } const c = this.at(f, t), d = hyp(c.x, c.z, p.x, p.z); if (d > FLOCK_SEE + (ver === undefined ? 0 : 30)) { if (ver !== undefined) { K.flocks.delete(f.id); out.to(p.id, { t: 'flockGone', id: f.id }); } } else if (ver !== f.ver) { K.flocks.set(f.id, f.ver); out.to(p.id, { t: 'flock', ...this.flockView(f, t) }); } }
    for (const T of this.traces.values()) { const d = hyp(T.x, T.z, p.x, p.z), ver = K.traces.get(T.id), see = T.kind === TRACE.BLOOD ? BLOOD_SEE : T.kind === TRACE.TRACK ? TRACK_SEE : TRACE_SEE; if (d < see && ver !== T.ver) { K.traces.set(T.id, T.ver); out.to(p.id, { t: 'trace', ...this.traceView(T) }); } else if (ver !== undefined && d > see + 25) { K.traces.delete(T.id); out.to(p.id, { t: 'traceGone', id: T.id }); } }
    for (const id of K.traces.keys()) if (!this.traces.has(id)) { K.traces.delete(id); out.to(p.id, { t: 'traceGone', id }); }
  }
  flockView(f, t) { const r1 = v => +v.toFixed(1), v = { id: f.id, kind: f.kind, n: f.n, s: f.s, x: r1(f.x), y: r1(f.y), z: r1(f.z), r: r1(f.r) }; if (f.line) v.line = 1; if (f.s === BIRD.FLY) Object.assign(v, { x0: r1(f.x0), y0: r1(f.y0), z0: r1(f.z0), dur: +f.dur.toFixed(2), at: +(t - f.t0).toFixed(2), up: f.up, to: f.next.s }); return v; }
  traceView(T) { const v = { id: T.id, kind: T.kind, x: +T.x.toFixed(2), y: +T.y.toFixed(2), z: +T.z.toFixed(2), yaw: +T.yaw.toFixed(2) }; if (T.k) v.k = T.k; if (T.size) v.size = +T.size.toFixed(2); if (T.kind !== TRACE.BLOOD && T.kind !== TRACE.TRACK) v.left = T.left ? 1 : 0; return v; }

  // --- saving: how many are left in each home, and the bodies ---------------------------------------------------
  serialize() { return { rng: this.rng.s, homes: this.groups.length, groups: this.groups.filter(g => g.n < g.cap).map(g => [g.id, g.n, Math.round(g.grow)]), bodies: [...this.traces.values()].filter(T => T.kind === TRACE.CARCASS).map(T => [T.k, +T.x.toFixed(2), +T.y.toFixed(2), +T.z.toFixed(2), +T.yaw.toFixed(2), T.left, T.hide, Math.round(T.until)]) }; }
  restore(d) {
    this.rng.s = d.rng; if (d.homes === this.groups.length) { const by = new Map(this.groups.map(g => [g.id, g])); for (const [id, n, grow] of d.groups) { const g = by.get(id); if (g) { g.n = clamp(n, 0, g.cap); g.grow = grow; } } } // a map that has changed since starts with full woods
    for (const [k, x, y, z, yaw, left, hide, until] of d.bodies) if (SPECIES[k]) Object.assign(this.carcass(k, x, y, z, yaw), { left, hide, until });
  }
}
