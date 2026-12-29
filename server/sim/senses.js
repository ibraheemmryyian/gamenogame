// Hearing, sight, moans and the shaking of buildings. Mixed into Horde.
import { NOISE } from '../../shared/noise.js';
import { soundAt } from '../../shared/acoustics.js';
import { weatherHearing } from '../../shared/weather.js';
import { ZS, ZT, HALF, NF } from '../../shared/constants.js';
import { CH, CHN } from './spatial.js';

const CALM = 0, TURN = 1, SEEK = 2, SEARCH = 3, TICK = 0.05, SOUND = 340;
// how keen an ear is, by ZT (walker, runner, crawler, brute, screamer), give or take a tenth from one body to the next
const EAR = [1, 1.15, 0.85, 0.8, 1.15], KEENEST = 1.27;
// something this loud drowns out the small sounds for whoever stands near it, for a few seconds
const MASKS_FROM = 80, MASKED_BELOW = 50, MASK_NEAR = 0.35, MASKED = 0.6, MASK_S = 3;
// The horde's own racket, kept from feeding on itself. In the open only the ones that truly saw or heard something call out, a call stirs a few,
// and that patch of storey then stays hushed. Indoors they are packed, so a call may be passed on once more, but it never carries out of the building second-hand.
const CALL_REACH = 0.6, SMASH_REACH = 0.4, CALL_CAP = 4, HOPS_OUT = 1, HOPS_IN = 2, HUSH_S = 10, PATCH_M = 32;
const DRONE = { generator: 1, sawmill: 1, car_alarm: 1 }, FORGET_S = 30, DRONE_EACH = 0.7, DRONE_FLOOR = 0.08, MUFFLED_M = 12;
const WATCH_M = 60, RANK = { walled: 0, faint: 1, ignored: 2, turned: 3, busy: 3, hushed: 3, heard: 4, 'turned to it': 5, woke: 6 };
const OWN = { glass: 1, door_bash: 1, moan: 1, scream: 1, body_fall: 1 }, MOAN_HEAT = 0.5, CURIOUS = 0.3; // CURIOUS: share of the dead that drift towards a sound too faint to wake them

export const senses = {
  /** A sound happened. Radii come from shared/noise.js; opts: { kind, node, srcActor } */
  noise(x, y, z, radius, opts = {}) {
    if (!(radius > 0)) return;
    if (OWN[opts.kind] && opts.srcActor == null) for (const e of this.echo) if (e.k === opts.kind && this.now - e.t < 0.6 && Math.abs(e.x - x) < 2 && Math.abs(e.z - z) < 2) return;
    this._emit(x, y, z, radius, opts.node ?? this.world.nodeAt(x, z, y), opts.kind || '', Math.min(1, 0.3 + radius / 120), false, -1, 0, opts.srcActor ?? -1, 0);
    if (radius >= MASKS_FROM) { this.maskers = (this.maskers || []).filter(m => m.until > this.now && Math.hypot(m.x - x, m.z - z) > 4); this.maskers.push({ x, z, r: radius, until: this.now + MASK_S }); }
  },
  /** how much of a quiet sound gets through at x,z over whatever is blaring nearby */
  _masked(x, z, r) {
    if (r < MASKED_BELOW && this.maskers) for (const m of this.maskers) if (m.until > this.now && (m.x - x) ** 2 + (m.z - z) ** 2 < (m.r * MASK_NEAR) ** 2) return MASKED;
    return 1;
  },
  /** sound made by zombie i: it passes on what i is after, weaker at every hop, so chains need density to survive */
  _relay(i, radius, kind) {
    const b = this.world.bOf[this.node[i]]; if (this.hop[i] >= (b >= 0 ? HOPS_IN : HOPS_OUT)) return; // second-hand excitement only travels so far
    const smash = kind === 'glass' || kind === 'door_bash';
    const e = this.echo[this.echoI = (this.echoI + 1) % this.echo.length]; e.x = this.x[i]; e.z = this.z[i]; e.k = kind; e.t = this.now;
    const c = `${b},${b >= 0 ? this.nav.floor(this.node[i]) : 0},${Math.floor(this.x[i] / PATCH_M)},${Math.floor(this.z[i] / PATCH_M)}`; this.called ||= new Map(); if (this.now - (this.called.get(c) ?? -1e9) < HUSH_S) return; this.called.set(c, this.now);
    let s = -1; if (this._slotOk(i)) s = this.slot[i];
    this._emit(this.x[i], this.y[i], this.z[i], radius * (smash ? SMASH_REACH : kind === 'moan' ? 1 : CALL_REACH), this.node[i], kind, this.heat[i], true, s, s >= 0 ? this.slots[s].gen : 0, -1, this.hop[i] + 1);
  },
  _emit(x, y, z, r, node, kind, heat, relay, slot, gen, src, hop) {
    const W = this.world, bs = W.bOf[node], S = this.sp, reach = r * KEENEST, far2 = reach * reach, hear = soundAt(W, x, y, z, node, r, reach, kind); let q = -1, stirred = 0;
    const outdoors = weatherHearing(this.rain, this.wind, false, r), indoors = weatherHearing(this.rain, this.wind, true, r); // rain and wind drown the edge of every sound
    const a0 = Math.max(0, Math.floor((x - reach + HALF) / CH)), a1 = Math.min(CHN - 1, Math.floor((x + reach + HALF) / CH)), b0 = Math.max(0, Math.floor((z - reach + HALF) / CH)), b1 = Math.min(CHN - 1, Math.floor((z + reach + HALF) / CH));
    for (let b = b0; b <= b1; b++) for (let a = a0; a <= a1; a++) for (let i = S.cHead[b * CHN + a]; i >= 0; i = S.cNext[i]) {
      const dx = this.x[i] - x, dz = this.z[i] - z, dy = this.y[i] - y, d2 = dx * dx + dy * dy + dz * dz; if (d2 > far2) continue;
      if (relay && this.heat[i] >= heat) continue; // already at least as excited
      const n = this.node[i], bl = W.bOf[n];
      if (relay && hop > 1 && bs >= 0 && bl !== bs) continue; // a building's chatter stays in the building
      const got = hear(this.x[i], this.y[i], this.z[i], n); if (!got) { if (this.watch && d2 < r * r) this._note(i, x, y, z, kind, r, -1, 0, 0, 'walled'); continue; }
      const er = r * got.T * EAR[this.type[i]] * (0.9 + 0.2 * this.rand[i]) * this._masked(this.x[i], this.z[i], r) * (bl >= 0 ? indoors : outdoors), d = got.len; if (d >= er) { if (this.watch && d2 < r * r) this._note(i, x, y, z, kind, r, d, got.T, er, 'faint'); continue; }
      if (relay && this.mode[i] === CALM && ++stirred > CALL_CAP) { if (this.watch) this._note(i, x, y, z, kind, r, d, got.T, er, 'hushed'); continue; }
      if (this.watch) this._note(i, x, y, z, kind, r, d, got.T, er, 'heard');
      if (q < 0) { q = this.noiseI = (this.noiseI + 1) % this.noises.length; const o = this.noises[q]; o.x = x; o.y = y; o.z = z; o.node = node; o.r = r; o.heat = heat; o.relay = relay; o.slot = slot; o.gen = gen; o.kind = kind; o.src = src; o.hop = hop; }
      const c = 1 - d / er;
      if (this.pendN[i] >= 0) { if (this.noises[this.pendN[i]].heat * (0.3 + this.pendC[i]) < heat * (0.3 + c)) { this.pendN[i] = q; this.pendC[i] = c; this.pendClear[i] = got.clear; } continue; }
      this.pendN[i] = q; this.pendC[i] = c; this.pendClear[i] = got.clear;
      const at = (this.ringPos + Math.min(this.ringHead.length - 1, 1 + ((d / SOUND / TICK) | 0))) % this.ringHead.length;
      this.pendNext[i] = this.ringHead[at]; this.ringHead[at] = i;
    }
  },
  /** for the hearing view: what reached zombie i near a watcher and what came of it. Costs nothing while nobody watches */
  _note(i, x, y, z, kind, r, len, T, er, out) {
    if (!this.watch.some(q => (q.x - this.x[i]) ** 2 + (q.z - this.z[i]) ** 2 < WATCH_M * WATCH_M)) return;
    const was = this.notes.get(i), one = v => Math.round(v * 10) / 10;
    if (was ? RANK[was.out] > RANK[out] : this.notes.size >= 200) return;
    this.notes.set(i, { i, k: kind || 'noise', s: [one(x), one(y), one(z)], z: [one(this.x[i]), one(this.y[i]), one(this.z[i])], r: one(r), len: one(len), T: Math.round(T * 100) / 100, er: one(er), out });
  },
  _outcome(i, o, out) { const n = this.notes.get(i); if (n && n.k === (o.kind || 'noise') && Math.abs(n.s[0] - o.x) < 0.2 && Math.abs(n.s[2] - o.z) < 0.2) n.out = out; },
  _hearDue() {
    this.ringPos = (this.ringPos + 1) % this.ringHead.length; let i = this.ringHead[this.ringPos]; this.ringHead[this.ringPos] = -1;
    while (i >= 0) { const nx = this.pendNext[i], q = this.pendN[i]; this.pendN[i] = -1; if (this.state[i] !== ZS.DEAD) this._heard(i, this.noises[q], this.pendC[i], this.pendClear[i]); i = nx; }
  },
  /** 1 for a sound that is news. A machine that has been running on the same spot draws less each time it is heard again, never nothing */
  _used(i, o) {
    if (!DRONE[o.kind]) return 1;
    const key = 1 + Math.floor((o.x + HALF) / 16) + 128 * Math.floor((o.z + HALF) / 16), again = this.droneKey[i] === key && this.now - this.droneT[i] < FORGET_S;
    const n = again ? Math.min(20, this.droneN[i] + 1) : 0; this.droneKey[i] = key; this.droneN[i] = n; this.droneT[i] = this.now;
    return Math.max(DRONE_FLOOR, DRONE_EACH ** n);
  },
  _heard(i, o, c, clear = 1) {
    const calm = this.mode[i] === CALM, h = o.relay ? o.heat * (0.68 + 0.17 * c) : o.heat * (0.35 + 0.65 * c);
    const face = Math.atan2(o.x - this.x[i], o.z - this.z[i]);
    if (calm) {
      const used = this._used(i, o);
      if (h < 0.08 || this.rng.next() > (0.25 + 1.3 * c) * used) { // a head turns, nothing more. The curious ones shuffle a few steps towards it
        if (this.watch) this._outcome(i, o, this.ph[i] === 0 && c > 0.05 ? 'turned' : 'ignored');
        if (this.ph[i] === 0 && c > 0.05) { this.yaw[i] = face; if (this.rand[i] < CURIOUS && o.src >= 0 && !o.relay && this.state[i] !== ZS.DORMANT) this._drift(i, o.x, o.z, 2 + 5 * c); } return;
      }
    } else {
      const r = this.target[i] >= 0 ? this.actors.get(this.target[i]) : null; if (r && this.now - r.seenT < 6) { if (this.watch) this._outcome(i, o, 'busy'); return; }
      if (h < this.heat[i] * 0.7) { if (this.watch) this._outcome(i, o, 'busy'); return; }
    }
    const s = this._noiseSlot(o); if (!s) return;
    if (this.watch) this._outcome(i, o, calm ? 'woke' : 'turned to it');
    this.hop[i] = calm ? o.hop : Math.min(this.hop[i], o.hop);
    // a faint sound is hard to place, and one that lost its high notes on the way harder still: they search a wider patch
    const lost = (1 - clear) * Math.min(MUFFLED_M, Math.hypot(o.x - this.x[i], o.z - this.z[i]) * 0.25);
    this.target[i] = -1; this._join(i, s); this.spread[i] = ((1 - c) * Math.min(20, o.r * 0.14) + lost) * this.rng.next();
    this.heat[i] = calm ? h : Math.max(this.heat[i], h); const d = Math.hypot(s.x - this.x[i], s.z - this.z[i]), u = this.now + 26 + 34 * h + d / 1.4; this.until[i] = calm ? u : Math.max(this.until[i], u); // the walk is to where it leads, not to who moaned
    if (calm) this._rouse(i, (0.25 + 1.6 * (1 - c)) * this.rng.range(0.6, 1.4), face); else { this.mode[i] = SEEK; this.hasGoal[i] = 0; }
  },
  /** Slow migration towards a long-lasting noise: idle outdoor wanderers within maxDist start walking there, nearest first.
   *  Returns how many set out. Nobody is created. */
  lure(x, z, { maxDist = 300, max = 30 } = {}) {
    const c = []; for (let k = 0; k < this.actN; k++) { const i = this.act[k]; if (this.mode[i] !== CALM || this.ph[i] !== 0 || this.world.bOf[this.node[i]] >= 0) continue; const d = Math.hypot(this.x[i] - x, this.z[i] - z); if (d < maxDist && d > 12) c.push([d * (0.7 + 0.6 * this.rng.next()), i, d]); }
    if (!c.length) return 0; c.sort((a, b) => a[0] - b[0]); const n = this.world.nodeAt(x, z), s = this._noiseSlot({ x, y: this.nav.groundY(n, x, z), z, node: n, relay: false, slot: -1, gen: 0, src: -1 }); let k = 0;
    for (const [, i, d] of c) { if (k >= max) break; k++; this.target[i] = -1; this.heat[i] = 0.2; this.hop[i] = 0; this._join(i, s); this.spread[i] = this.rng.next() * 18; this.until[i] = this.now + 60 + d / 0.5; this._rouse(i, this.rng.range(0.5, 12), Math.atan2(x - this.x[i], z - this.z[i])); }
    return k;
  },
  /** A siege: calm outdoor bodies far from x,z are moved to a ring around it and set walking in. Nobody is created, and
   *  nobody appears within `keep` metres of anyone in `clear`. `side` is the compass angle they come from. Returns how many came. */
  gather(x, z, { max = 30, from = 108, to = 140, away = 320, keep = 70, side = null, clear = [] } = {}) {
    if (!this.actN) return 0; const start = this.rng.next() * this.actN | 0, near = (q, a, b, r) => Math.hypot(q.x - a, q.z - b) < r; let s = null, k = 0;
    const ids = []; for (let j = 0; j < this.actN && ids.length < max; j++) { const i = this.act[(start + j) % this.actN]; if (this.mode[i] !== CALM || this.ph[i] !== 0 || this.state[i] === ZS.DEAD || this.world.bOf[this.node[i]] >= 0 || Math.hypot(this.x[i] - x, this.z[i] - z) < away || clear.some(q => near(q, this.x[i], this.z[i], away * .6))) continue; ids.push(i); }
    for (const i of ids) {
      let n = -1, px = 0, pz = 0;
      for (let t = 0; t < 12 && n < 0; t++) {
        const a = side === null ? this.rng.next() * Math.PI * 2 : side + (this.rng.next() - 0.5) * 1.1, d = from + this.rng.next() * (to - from); px = x + Math.sin(a) * d; pz = z + Math.cos(a) * d;
        if (Math.abs(px) > HALF - 4 || Math.abs(pz) > HALF - 4 || clear.some(q => near(q, px, pz, keep))) continue;
        const c = this.world.groundCell(px, pz); if (this.world.bOf[c] < 0 && !(this.world.flags[c] & (NF.BLOCKED | NF.WATER))) n = c;
      }
      if (n < 0) continue;
      this.node[i] = n; this.x[i] = px; this.z[i] = pz; this.y[i] = this.nav.groundY(n, px, pz); this.sp.put(i, n, px, pz); this.herd[i] = -1; this.hasGoal[i] = 0;
      if (!s) { const c = this.world.nodeAt(x, z); s = this._noiseSlot({ x, y: this.nav.groundY(c, x, z), z, node: c, relay: false, slot: -1, gen: 0, src: -1 }); }
      const d = Math.hypot(px - x, pz - z); this.target[i] = -1; this.heat[i] = 0.75; this.hop[i] = 0; this._join(i, s); this.spread[i] = this.rng.next() * 14; this.until[i] = this.now + 120 + d / 0.5; this._rouse(i, this.rng.range(0.5, 8), Math.atan2(x - px, z - pz)); k++;
    }
    return k;
  },
  /** the calm ones within r of x,z stay round it, a step or two away: there is something on the ground there */
  keepAt(x, z, r) { for (const i of this._within(x, z, r)) if (this.mode[i] === CALM && this.ph[i] === 0 && this.state[i] === ZS.WANDER && this.world.bOf[this.node[i]] < 0) this._drift(i, x, z, r); },
  _within(x, z, r) { const l = []; this.queryRadius(x, z, r, i => l.push(i)); return l; },
  /** calm and unaroused, it wanders a few metres towards x,z at its calm pace. It may well end up next to you */
  _drift(i, x, z, d) {
    const dx = x - this.x[i], dz = z - this.z[i], l = Math.hypot(dx, dz); if (l < 1.5) return; const q = Math.min(d, l - 1), gx = this.x[i] + dx / l * q, gz = this.z[i] + dz / l * q;
    if (this.nav.walk(this.node[i], this.x[i], this.z[i], gx, gz) < 0) return;
    this._activate(i); if (this.state[i] === ZS.DORMANT) this.state[i] = ZS.WANDER; this.gx[i] = gx; this.gz[i] = gz; this.hasGoal[i] = 1; this.goalT[i] = this.now + 8; this.herd[i] = -1;
  },
  /** calm -> aroused: the only transition that moans, which is what makes excitement percolate */
  _rouse(i, delay, face) {
    this._activate(i); this.mode[i] = TURN; this.state[i] = ZS.ALERT; this.wakeT[i] = this.now + delay; this.gx[i] = face; this.hasGoal[i] = 0; this.stuckT[i] = this.now + 1;
    if (this.heat[i] > MOAN_HEAT && this.hop[i] < (this.world.bOf[this.node[i]] >= 0 ? HOPS_IN : HOPS_OUT) && this.now > this.moanCd[i]) this.moanT[i] = this.now + this.rng.range(0.6, 4); // a faint sound only turns heads; a close loud one, and they call out
    const b = this.world.bOf[this.node[i]];
    if (b >= 0) { if (this.now - this.bLastAwake[b] > 15) this.bRelease[b] = this.now + (this.bPresent[b] > 25 ? this.rng.range(2.4, 3.8) : 0.6); this.bLastAwake[b] = this.now; }
  },
  _noiseSlot(o) {
    if (o.relay && o.slot >= 0) { const s = this.slots[o.slot]; if (s.used && s.gen === o.gen) return s; }
    const f = this.nav.floor(o.node), b = this.world.bOf[o.node];
    for (const s of this.slots) if (s.used && !s.actor) {
      const d = Math.hypot(s.x - o.x, s.z - o.z), same = s.b === b && this.nav.floor(s.node) === f;
      if ((same && d < 10) || (o.src >= 0 && s.src === o.src && d < 40)) { if (d > 2 || !same) this._place(s, o.x, o.y, o.z, o.node); s.lastUse = this.now; return s; }
    }
    const s = this._newSlot(false, o.x, o.y, o.z, o.node); s.src = o.src; return s;
  },
  _moan(i) {
    if (this.moanTokens < 1) { this.moanT[i] = this.now + this.rng.range(0.2, 0.9); return; }
    this.moanTokens--; this.moanT[i] = 0; const cry = this.type[i] === ZT.SCREAMER; this.moanCd[i] = this.now + (cry ? this.rng.range(6, 11) : this.rng.range(9, 20));
    const run = cry || this.type[i] === ZT.RUNNER; this._relay(i, cry ? NOISE.scream * 1.6 : run ? NOISE.scream : NOISE.moan, run ? 'scream' : 'moan');
    this.on('moan', { x: this.x[i], y: this.y[i], z: this.z[i], n: 1, scream: run });
  },

  // --- sight, driven from the actors so sleeping zombies cost nothing
  _look() {
    for (const r of this.actorList) {
      if (this.now < r.lookT) continue; r.lookT = this.now + 0.25; if (!r.visible) continue;
      const lit = r.light > 0 && this.night > 0.2; let range = 34 * (r.crouch ? 0.5 : 1) * (r.speed > 4 ? 1.3 : r.speed < 0.3 ? 0.75 : 1) * (1 - 0.6 * this.night); if (lit) range = Math.max(range, 34 + 26 * this.night);
      const R = range * 1.25, S = this.sp, bA = this.world.bOf[r.node], fA = this.nav.floor(r.node); let quota = 26, fresh = false;
      const a0 = Math.max(0, Math.floor((r.x - R + HALF) / CH)), a1 = Math.min(CHN - 1, Math.floor((r.x + R + HALF) / CH)), b0 = Math.max(0, Math.floor((r.z - R + HALF) / CH)), b1 = Math.min(CHN - 1, Math.floor((r.z + R + HALF) / CH));
      for (let b = b0; b <= b1; b++) for (let a = a0; a <= a1; a++) for (let i = S.cHead[b * CHN + a]; i >= 0 && quota > 0 && this.rays > 0; i = S.cNext[i]) {
        const on = this.mode[i] >= SEEK && this.target[i] === r.id; if (on && fresh) continue;
        const dx = r.x - this.x[i], dz = r.z - this.z[i], d = Math.sqrt(dx * dx + dz * dz), eff = range * (this.state[i] === ZS.DORMANT ? 0.4 : this.mode[i] === CALM ? 0.8 : 1.25); if (d > eff) continue;
        const n = this.node[i]; if (bA >= 0 && this.world.bOf[n] === bA && this.nav.floor(n) !== fA) continue;
        const dot = (Math.sin(this.yaw[i]) * dx + Math.cos(this.yaw[i]) * dz) / (d || 1), close = d < (r.crouch ? 1.2 : 2.6);
        if (!close && dot < (this.mode[i] === CALM ? 0.1 : -0.35)) continue;
        if (this.mode[i] === CALM && this.rng.next() > 0.12 + 1.2 * (1 - d / eff)) continue;
        // someone already busy with a nearer, freshly seen actor keeps to it
        if (this.target[i] >= 0 && !on) { const o = this.actors.get(this.target[i]); if (o && this.now - o.seenT < 1.5 && Math.hypot(o.x - this.x[i], o.z - this.z[i]) < d * 1.3) continue; }
        quota--; this.rays--; const ey = this.y[i] + (this.type[i] === ZT.CRAWLER ? 0.45 : 1.55), ty = r.y + (r.crouch ? 0.8 : 1.45);
        if (this.world.raycast(this.x[i], ey, this.z[i], r.x, ty, r.z) < 0.999) continue;
        fresh = true; r.lx = r.x; r.ly = r.y; r.lz = r.z; r.ln = r.node; r.seenT = this.now; this._spot(i, r, dx, dz);
      }
    }
  },
  _spot(i, r, dx, dz) {
    const calm = this.mode[i] === CALM; if (this.target[i] !== r.id) { this.target[i] = r.id; this.hasGoal[i] = 0; }
    this.heat[i] = 1; this.hop[i] = 0; this.until[i] = this.now + 30; this._join(i, this._actorSlot(r));
    if (calm) this._rouse(i, this.rng.range(0.15, 0.7), Math.atan2(dx, dz)); else if (this.mode[i] !== TURN) this.mode[i] = SEEK;
    if (!calm && this.moanT[i] === 0 && this.now > this.moanCd[i]) this.moanT[i] = this.now + this.rng.range(0.5, 5) * (this.type[i] === ZT.SCREAMER ? 0.15 : 1); // it can see you: it calls the others
  },

  // --- a building's share of aroused residents. Runs 4x a second
  _agitate() {
    const A = this.bAwake, P = this.bPresent; A.fill(0);
    for (let k = 0; k < this.actN; k++) { const i = this.act[k]; if (this.mode[i] === CALM) continue; const b = this.world.bOf[this.node[i]]; if (b >= 0) A[b]++; }
    if (this.tickN % 20 === 0) { P.fill(0); for (let i = 0; i < this.count; i++) if (this.state[i] !== ZS.DEAD) { const b = this.world.bOf[this.node[i]]; if (b >= 0) P[b]++; } }
    for (let b = 0; b < A.length; b++) {
      if (A[b]) this.bLastAwake[b] = this.now; else if (this.bSent[b] === 0) continue;
      let v = A[b] >= 3 ? Math.min(1, A[b] / Math.max(12, P[b] * 0.8)) : 0; v = Math.round(v * 20) / 20;
      if (Math.abs(v - this.bSent[b]) < 0.1 && !(v === 0 && this.bSent[b] > 0)) continue; if (this.now - this.bSentT[b] < 0.5) continue;
      this.bSent[b] = v; this.bSentT[b] = this.now; this.on('agitation', { b, level: v, count: A[b] });
    }
  },
};
export { SEARCH };
