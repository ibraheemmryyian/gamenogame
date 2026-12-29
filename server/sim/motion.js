// What an active body does each tick: decide, route, steer, squeeze, climb, fall, bite. Mixed into Horde.
import { ZS, ZT, ZSPEED, EDGE, NF, HALF, DX, DZ, SILL_H } from '../../shared/constants.js';
import { NOISE } from '../../shared/noise.js';
import { N2, STEP, PASS } from './nav.js';
import { forbidden } from './population.js';

const CALM = 0, TURN = 1, SEEK = 2, SEARCH = 3, FALL = 1, GETUP = 2, STAGGER = 3;
export const R = 0.24, GAP = 0.5, FENCE_H = 2.6, STRUCT_H = 2.8, REACH = 1.15, DOOR_HP = 120;
const LUNGE_R = 2.6, LUNGE_T = 0.55, LUNGE_V = 3.6; // a lunge starts within LUNGE_R of someone it can see, lasts LUNGE_T s at LUNGE_V m/s or more
const G = 13, WINDUP = 0.4, DMG = [12, 9, 8, 22, 8], HIT = [11, 13, 5, 30, 9], PER_COLUMN = 14, PRESS_DEPTH = 3.5;
const wrap = a => a > Math.PI ? a - 2 * Math.PI : a < -Math.PI ? a + 2 * Math.PI : a;
// route() result, reused
const Q = { dx: 0, dz: 0, kind: 0, dir: -1, D: Infinity, slow: false }; // kind: 0 lost, 1 walk, 2 something in the way at edge dir
const DS = { v: Infinity, dir: -1, k: 0, gx: 0, gz: 0, self: Infinity };

export const motion = {
  _bodies(dt) {
    const A = this.act, T = this.tickN;
    for (let k = this.actN - 1; k >= 0; k--) { // backwards: an entry may put itself to sleep
      const i = A[k]; if (i === undefined || k >= this.actN) continue;
      if (this.moanT[i] !== 0 && this.now >= this.moanT[i] && this.mode[i] !== CALM) this._moan(i); // it has seen or heard you: it calls the others
      if (this.fl[i]) continue; // carried by the flow (swarm.js)
      const lod = this.chunkLod[this.sp.cAt[i]], calm = this.mode[i] === CALM;
      // the governor (load) only ever slows the distant ones: whoever is near a player always thinks every tick
      if (this.ph[i] === 0) { const every = calm ? (lod === 3 ? 8 : 2) : lod === 0 ? 1 : (lod === 3 ? 4 : 2) + this.load; if (every > 1 && (T + i) % every) continue; }
      if (calm && !this.hasGoal[i] && this.ph[i] === 0 && this.now < this.goalT[i] && this.burnT[i] < this.now) { this.last[i] = this.now; this.speed[i] = 0; continue; }
      const h = Math.min(0.45, this.now - this.last[i]) || dt; this.last[i] = this.now; this._body(i, h, lod);
    }
  },

  _body(i, dt, lod) {
    const now = this.now, ph = this.ph[i];
    this.flags[i] = (this.burnT[i] > now ? 2 : 0) | (this.hitT[i] > now ? 4 : 0) | this.maim[i];
    if (this.burnT[i] > now && this._hurt(i, 24 * dt)) return;
    if (this.provider && this.provider.hazardAt) { const hz = this.provider.hazardAt(this.node[i]); if (hz > 0) { this.hitT[i] = now + 0.2; if (this._hurt(i, hz * dt)) return; } }
    if (ph === FALL) return this._falling(i, dt);
    if (ph === GETUP) { this.speed[i] = 0; this.vx[i] = this.vz[i] = 0; if (now < this.phT[i]) { this.state[i] = ZS.GETUP; return; } this.ph[i] = 0; }
    if (ph === STAGGER) {
      if (now < this.phT[i]) { const f = Math.exp(-5 * dt); this.vx[i] *= f; this.vz[i] *= f; this.state[i] = ZS.STAGGER; this._advance(i, this.vx[i] * dt, this.vz[i] * dt, dt, 0); return; }
      this.ph[i] = 0;
    }
    // --- decide
    Q.D = Infinity;
    let sp = 0, dx = 0, dz = 0, lift = 0, st = ZS.ALERT, squeeze = false, around = false; const type = this.type[i], x = this.x[i], z = this.z[i], m = this.mode[i];
    if (m === TURN) { this._turn(i, this.gx[i], dt * 5); if (now >= this.wakeT[i]) this.mode[i] = SEEK; }
    else if (m === SEEK) {
      let rec = null, s = null;
      if (this.target[i] >= 0) { rec = this.actors.get(this.target[i]) || null; if (rec) { s = this._actorSlot(rec); if (this.slot[i] !== s.i || this.slotGen[i] !== s.gen) this._join(i, s); if (now - rec.seenT < 2) this.until[i] = now + 30; } else this.target[i] = -1; }
      if (!s && this._slotOk(i)) s = this.slots[this.slot[i]];
      if (!s || now > this.until[i]) this._search(i);
      else {
        const fresh = rec && now - rec.seenT < 1.5; let near = Infinity;
        if (fresh) { // eyes on it: go straight for it when the way is clear
          const ax = rec.x - x, az = rec.z - z; near = Math.sqrt(ax * ax + az * az);
          if (near < 7 && Math.abs(rec.y - this.y[i]) < 1.6 && (near < 0.4 || this.nav.walk(this.node[i], x, z, rec.x, rec.z) >= 0)) {
            Q.kind = 1; Q.dx = near > 0.01 ? ax / near : 0; Q.dz = near > 0.01 ? az / near : 0; Q.D = near; Q.slow = false;
            // the last couple of metres: it throws itself at you. Then it has to gather itself before it can again
            if (near < LUNGE_R && near > 1 && type !== ZT.CRAWLER && now > this.lungeCd[i] && this.ph[i] === 0) { this.lungeT[i] = now + LUNGE_T; this.lungeCd[i] = now + 3.2 + 2.4 * this.rand[i]; }
          } else near = Infinity;
        }
        if (near === Infinity) this._route(i, s);
        if (near === Infinity && !fresh && (Q.D < 2.5 + (rec ? 0 : this.spread[i]) || (Q.D < 16 && this.stuck[i] > 5))) this._search(i);
        else {
          if (now < this.vaultT[i]) lift = this._sill(i);
          if (Q.kind === 2) {
            const k = this.edges(i, Q.dir); let block = true;
            if (k === EDGE.FENCE || k === EDGE.STRUCT) { lift = Math.max(lift, this._pressing(i, Q.dir)); squeeze = true; if (this.ph[i] === FALL) return; if (lift > 0.35) st = ZS.CLIMB; }
            block = this._atEdge(i, Q.dir) < (squeeze ? 0.62 : 0.55);
            dx = DX[Q.dir]; dz = DZ[Q.dir]; const n = this.node[i], off = dx ? (this.nav.wz(n) - z) : (this.nav.wx(n) - x); if (dx) dz = off * 0.8; else dx = off * 0.8; // line up with the opening
            sp = block ? 0 : this._pace(i) * 0.8;
            if (block) { this._turn(i, Math.atan2(DX[Q.dir], DZ[Q.dir]), dt * 8); if (lift < 1.2) { this.flags[i] |= 1; if (this._bash(i, Q.dir, k) && st !== ZS.CLIMB) st = ZS.ATTACK; } }
          } else if (Q.kind === 1) {
            dx = Q.dx; dz = Q.dz; sp = this._pace(i); if (Q.slow) sp = Math.min(sp, 1.7);
            if (this.lungeT[i] > now) { sp = Math.max(sp * 1.25, LUNGE_V); this.flags[i] |= 8; }
            if (this.press[i] >= 0 && this._pressSoon(i)) { squeeze = true; lift = Math.max(lift, this._rampAt(i)); if (lift > 0.35) st = ZS.CLIMB; }
            else this.press[i] = -1;
          }
          if (near < 0.75) { sp = near < 0.55 ? 0.7 : 0; dx = -dx; dz = -dz; this.flank[i] = 0; }
          else if (near < 3.5 && this.flank[i] && Q.kind === 1) { const t = dx * this.side[i]; dx = dx * 0.25 - dz * this.side[i]; dz = dz * 0.25 + t; sp = Math.min(sp, 1.6); around = true; } // someone is in front: go round to a free flank
          if (st === ZS.ALERT && (this.heat[i] >= 0.45 || rec)) st = ZS.CHASE;
        }
      }
    } else if (m === SEARCH) {
      if (now > this.until[i]) return this._calm(i);
      this._stroll(i, 7, 1.2, 4); if (this.hasGoal[i]) { sp = this._goal(i, 0.45); dx = Q.dx; dz = Q.dz; }
    } else {
      st = ZS.WANDER; const hd = this.herd[i];
      if (hd >= 0 && this.goalT[i] < now) { const o = this.herds[hd]; if (o.n && this.herdN[i] !== o.n) { this.herdN[i] = o.n; const a = this.rand[i] * 40, q = 2 + (this.rand[i] * 977 % 1) * 7; this.gx[i] = o.x - HALF + Math.cos(a) * q; this.gz[i] = o.z - HALF + Math.sin(a) * q; this.hasGoal[i] = 1; } else if (!this.hasGoal[i]) this.goalT[i] = now + 1 + this.rand[i] * 2; }
      else if (hd < 0) this._stroll(i, 12, 9, 26);
      if (this.hasGoal[i]) { sp = this._goal(i, 0.36); dx = Q.dx; dz = Q.dz; }
    }
    if (sp > 0 && !squeeze && Q.kind === 1 && this.mode[i] === SEEK && this.node[i] < N2 && this.world.bOf[this.node[i]] < 0) { const P = this._packed(i, dx, dz, sp); dx = P.ux; dz = P.uz; sp = P.rho; }
    if (lod === 0 && this.mode[i] >= SEEK && this._bite(i, dt)) { sp = 0; st = ZS.ATTACK; }
    // --- momentum
    if (this.ph[i] !== 0 || this.state[i] === ZS.DEAD) return; // a hook may have thrown or killed it (electric fence)
    const l = Math.sqrt(dx * dx + dz * dz); if (l > 1e-4) { dx /= l; dz /= l; } else sp = 0;
    const want = sp; if (this.jamT[i] !== 0 && !squeeze) sp = this.jamT[i] > now ? 0 : sp * 0.5;
    const acc = Math.min(1, dt * (sp > 0 ? 5 : 14)); this.vx[i] += (dx * sp - this.vx[i]) * acc; this.vz[i] += (dz * sp - this.vz[i]) * acc;
    if (around) this._turn(i, Math.atan2(dx * 0.25 + dz * this.side[i], dz * 0.25 - dx * this.side[i]), dt * 6); else if (want > 0) this._turn(i, Math.atan2(dx, dz), dt * (type === ZT.RUNNER ? 9 : 5.5));
    this.state[i] = st;
    this._crowd(i, dt, squeeze, want > 0 ? dx : 0, want > 0 ? dz : 0);
    const ox = this.x[i], oz = this.z[i]; this._advance(i, this.vx[i] * dt + this.px, this.vz[i] * dt + this.pz, dt, lift);
    // speed = smoothed net displacement, so being jostled on the spot does not read as walking
    const q = Math.min(1, dt * 4); this.mx[i] += ((this.x[i] - ox) / dt - this.mx[i]) * q; this.mz[i] += ((this.z[i] - oz) / dt - this.mz[i]) * q;
    const mv = Math.sqrt(this.mx[i] * this.mx[i] + this.mz[i] * this.mz[i]); this.speed[i] = mv < 0.08 ? 0 : Math.min(mv, 7);
    if (now > this.stuckT[i]) { // progress check, once a second
      const g = Math.abs(this.x[i] - this.stuckX[i]) + Math.abs(this.z[i] - this.stuckZ[i]);
      if (want > 0 && g < 0.25) { this.stuck[i]++; if (this.rng.next() < 0.5) this.side[i] = -this.side[i]; if (this.mode[i] === CALM || this.mode[i] === SEARCH) this.hasGoal[i] = 0; } else this.stuck[i] = 0;
      this.stuckX[i] = this.x[i]; this.stuckZ[i] = this.z[i]; this.stuckT[i] = now + 1;
    }
  },
  edges(i, d) { return this.world.edges[this.node[i] * 4 + d]; },
  _pace(i) {
    const t = this.type[i], r = this.rand[i], h = this.heat[i]; if (t === ZT.CRAWLER) return ZSPEED.crawl * (0.8 + 0.4 * r);
    if (t === ZT.BRUTE) return ZSPEED.walk * (0.72 + 0.16 * r); // slow, and nothing much stops it
    const top = t === ZT.RUNNER ? ZSPEED.run * (0.84 + 0.16 * r) : ZSPEED.walk + (ZSPEED.jog - ZSPEED.walk) * r * r; // most walk, some jog
    return h >= 0.75 ? top : h >= 0.4 ? top * 0.8 : Math.min(top * 0.55, 1.6);
  },
  _turn(i, a, k) { this.yaw[i] = wrap(this.yaw[i] + Math.max(-k, Math.min(k, wrap(a - this.yaw[i])))); },

  // --- routing ---------------------------------------------------------------------------------------------
  _descend(F, n) {
    const E = this.world.edges, fl = this.nav.flags, D = F.get(n); let bv = Infinity, bd = -1, bk = 0, gx = 0, gz = 0;
    for (let d = 0; d < 4; d++) {
      const k = E[n * 4 + d]; if (k === EDGE.WALL || k === EDGE.RAIL) continue;
      const m = this.nav.nbr(n, d); if (m < 0) continue; const bl = fl[m] & 1; if (bl && this.nav.solid(m)) continue;
      let v = F.get(m); if (v === Infinity) continue;
      if (k === EDGE.OPEN && !bl) { const g = D - v; if (g > 0 && g < Infinity) { if (d & 1) { if (g > Math.abs(gx)) gx = d === 1 ? g : -g; } else if (g > Math.abs(gz)) gz = d === 2 ? g : -g; } }
      else { v += this._cross(n, d, k); if (bl) v += 16; }
      if (v < bv) { bv = v; bd = d; bk = bl ? EDGE.STRUCT : k; }
    }
    DS.v = bv; DS.dir = bd; DS.k = bk; DS.gx = gx; DS.gz = gz; DS.self = D;
  },
  _cross(n, d, k) {
    if (PASS[k]) return k === EDGE.WINDOW_BROKEN ? 1.5 : 0; if (k === EDGE.WINDOW) return 4; if (k === EDGE.DOOR) return this.doorCost(n, d); if (k === EDGE.FENCE) return this._climbCost(n, d); return this._structCost(n, d);
  },
  /** _route, returning its result (shared and reused: read it at once) */
  _routeQ(i, s) { this._route(i, s); return Q; },
  _route(i, s) {
    const n = this.node[i], b = this.world.bOf[n], x = this.x[i], z = this.z[i]; let F = null; Q.kind = 0; Q.D = Infinity; Q.slow = false; Q.dir = -1;
    if (s.N.ready && s.N.time >= s.F.time && s.N.get(n) < Infinity) F = s.N; else if (s.F.ready && s.F.get(n) < Infinity) F = s.F; // own cell unknown = off the map of this field
    else if (n >= N2 || (b >= 0 && s.F.ready)) F = this._exitField(b, s.x - x, s.z - z, i);
    if (F) {
      this._descend(F, n); if (F === s.F || F === s.N) Q.D = DS.self;
      if (DS.dir >= 0 && (DS.v < DS.self || DS.self === Infinity)) {
        const d = DS.dir, k = DS.k; Q.dir = d;
        if (k === EDGE.OPEN) { let gx = DS.gx, gz = DS.gz; if (gx === 0 && gz === 0) { gx = DX[d]; gz = DZ[d]; } const l = Math.sqrt(gx * gx + gz * gz); Q.dx = gx / l; Q.dz = gz / l; Q.kind = 1;
          const off = d & 1 ? z - this.nav.wz(n) : x - this.nav.wx(n); // hugging a wall end: slide back to the middle of the cell first
          if ((off > 0.15 || off < -0.15) && !this.nav.open(this.nav.nbr(n, d), d & 1 ? (off > 0 ? 2 : 0) : off > 0 ? 1 : 3)) { if (d & 1) { if (Q.dz * off >= -0.1) Q.dz = -Math.sign(off) * 0.7; } else if (Q.dx * off >= -0.1) Q.dx = -Math.sign(off) * 0.7; }
          return;
        }
        if (PASS[k]) {
          const cx = this.nav.wx(n), cz = this.nav.wz(n), off = DX[d] ? z - cz : x - cx, e = this._atEdge(i, d);
          let gx = cx + DX[d] * 0.95 - x, gz = cz + DZ[d] * 0.95 - z;
          if (Math.abs(off) > 0.5 - R - 0.09 && e < 0.62) { // beside the opening: one at a time, the rest step back
            let wait = false; for (let j = this.sp.nHead[n]; j >= 0; j = this.sp.nNext[j]) if (j !== i && this.mode[j] >= SEEK && this.ph[j] === 0) { const f = this._atEdge(j, d); if (f < e - 0.02 || (f < e + 0.02 && j < i)) { wait = true; break; } }
            gx = DX[d] ? (wait ? -DX[d] : 0) : wait ? 0 : cx - x; gz = DZ[d] ? (wait ? -DZ[d] : 0) : wait ? 0 : cz - z;
          }
          const l = Math.sqrt(gx * gx + gz * gz) || 1; Q.dx = gx / l; Q.dz = gz / l; Q.kind = 1;
          if (k === EDGE.WINDOW_BROKEN) { Q.slow = e < 0.8; if (e < 0.6) this.vaultT[i] = this.now + 0.9; }
          return;
        }
        Q.kind = 2; return;
      }
      if (DS.self < 1.5) { this._steer(i, s.x - x, s.z - z); return; }
    }
    if (n >= N2) return; // no way out known yet: wait for it
    if (b < 0 && this._coarseDir(s, x, z, this.tmp)) this._steer(i, this.tmp[0], this.tmp[1]); else this._steer(i, s.x - x, s.z - z);
  },
  /** head dx,dz, feeling round trees, cars and house corners. Keeps to one side until the way is clear again */
  _steer(i, dx, dz) {
    const l = Math.sqrt(dx * dx + dz * dz); if (l < 0.05) { Q.kind = 0; return; } dx /= l; dz /= l;
    const x = this.x[i], z = this.z[i], n = this.node[i], s = this.side[i], L = Math.min(l, 1.3); Q.kind = 1; Q.slow = false;
    if (this.stuck[i] < 1 && this.nav.walk(n, x, z, x + dx * L, z + dz * L) >= 0) { Q.dx = dx; Q.dz = dz; return; }
    for (let k = 1; k <= 7; k++) {
      const a = (k <= 4 ? k * 0.6 : -(k - 4) * 0.6) * s, c = Math.cos(a), q = Math.sin(a), ex = dx * c - dz * q, ez = dx * q + dz * c;
      if (this.nav.walk(n, x, z, x + ex * 1.1, z + ez * 1.1) >= 0) { Q.dx = ex; Q.dz = ez; return; }
    }
    Q.dx = -dx; Q.dz = -dz;
  },
  /** distance from the body to edge d of its cell */
  _atEdge(i, d) { const n = this.node[i], fx = this.x[i] - this.nav.wx(n), fz = this.z[i] - this.nav.wz(n), e = 0.5 - (d === 0 ? -fz : d === 1 ? fx : d === 2 ? fz : -fx), T = this.world.timber; return T !== null && T.owns(n, d) ? Math.min(e, T.reach(n, d, this.x[i], this.z[i])) : e; },
  _sill(i) { const n = this.node[i]; let v = 0; for (let d = 0; d < 4; d++) if (this.world.edges[n * 4 + d] === EDGE.WINDOW_BROKEN) { const e = this._atEdge(i, d); if (e < 0.5) v = Math.max(v, SILL_H * Math.min(1, (0.5 - e) * 3)); } return v; },

  // --- calm and searching
  _search(i) { this.mode[i] = SEARCH; this.target[i] = -1; this.hasGoal[i] = 0; this.goalT[i] = this.now + this.rand[i] * 2; this.until[i] = this.now + 14 + 26 * this.heat[i] * (0.6 + 0.8 * this.rng.next()); this.press[i] = -1; this.stuck[i] = 0; Q.kind = 0; },
  _calm(i) {
    this.mode[i] = CALM; this.heat[i] = 0; this.slot[i] = -1; this.target[i] = -1; this.hasGoal[i] = 0; this.moanT[i] = 0; this.speed[i] = 0; this.vx[i] = this.vz[i] = 0; this.press[i] = -1; this.herd[i] = -1; this.goalT[i] = this.now + this.rng.range(2, 14); this.stuck[i] = 0;
    if (this.world.bOf[this.node[i]] >= 0 && this.nav.ramp[this.node[i]] === 0) { this.state[i] = ZS.DORMANT; this._sleep(i); } else this.state[i] = ZS.WANDER;
  },
  _stroll(i, r, p0, p1) {
    if (this.hasGoal[i] || this.now < this.goalT[i]) return; const x = this.x[i], z = this.z[i];
    for (let k = 0; k < 3; k++) {
      const a = this.rng.next() * 6.283, q = r * (0.3 + 0.7 * this.rng.next()), gx = x + Math.cos(a) * q, gz = z + Math.sin(a) * q;
      if (this.mode[i] === CALM && forbidden(this.world, gx + HALF, gz + HALF)) continue;
      if (this.nav.walk(this.node[i], x, z, gx, gz) < 0) continue; this.gx[i] = gx; this.gz[i] = gz; this.hasGoal[i] = 1; break;
    }
    this.goalT[i] = this.now + this.rng.range(p0, p1);
  },
  _goal(i, f) {
    const dx = this.gx[i] - this.x[i], dz = this.gz[i] - this.z[i], t = this.type[i]; if (dx * dx + dz * dz < 0.5) { this.hasGoal[i] = 0; return 0; }
    this._steer(i, dx, dz); return t === ZT.CRAWLER ? 0.4 : ZSPEED.walk * f * (0.7 + 0.8 * this.rand[i]);
  },

  // --- bodies against bodies ------------------------------------------------------------------------------
  /** hx,hz: where it wants to go (0,0 = nowhere). Queues behind slower bodies in front, not into them */
  _crowd(i, dt, squeeze, hx, hz) {
    const S = this.sp, H = S.nHead, NX = S.nNext, X = this.x, Z = this.z, Y = this.y, n = this.node[i], nav = this.nav, gap = squeeze ? 0.4 : GAP, x = X[i], z = Z[i], y = Y[i]; let px = 0, pz = 0, jam = false, touch = 0; const g2 = gap * gap, far = squeeze ? g2 : g2 * 1.25, go = hx !== 0 || hz !== 0, awake = this.mode[i] >= SEEK && this.heat[i] > 0.3;
    const plain = n < N2 && nav.ramp[n] === 0;
    for (let c = 0; c < 9; c++) {
      let m; if (c === 0) m = n; else if (plain) m = n + NB9[c]; else { const d = (c - 1) & 3; m = nav.nbr(n, d); if (c > 4 && m >= 0) m = nav.nbr(m, (d + 1) & 3); } if (m < 0 || m >= H.length) continue;
      for (let j = H[m]; j >= 0; j = NX[j]) {
        if (j === i) continue; let dx = x - X[j], dz = z - Z[j], d2 = dx * dx + dz * dz; if (d2 >= far) continue; const dy = y - Y[j]; if (dy > 0.75 || dy < -0.75) continue;
        if (d2 < 1e-6) { dx = 0.01 * (i > j ? 1 : -1); dz = 0.01 * (this.rand[i] - 0.5); d2 = dx * dx + dz * dz; }
        const d = Math.sqrt(d2); if (go && !squeeze && this.speed[j] < 0.35 && -(dx * hx + dz * hz) > 0.6 * d) jam = true; if (d >= gap) continue; touch++; const w = (gap - d) / d * (this.ph[j] === GETUP ? 0.25 : this.mode[j] === CALM ? 0.9 : 0.5); px += dx * w; pz += dz * w;
        if (awake && this.mode[j] === CALM && this.ph[j] === 0 && this.rng.next() < dt * 2.5) this._jostle(i, j);
      }
    }
    // jamT > now: queueing (stands). When it runs out, a moment of shoving, rarer in a dense press, never right at the target where there is nothing to gain
    if (this.flank[i]) { if (jam) { this.flank[i] = 0; this.side[i] = -this.side[i]; this.jamT[i] = this.now + 1.2 + this.rand[i]; } else if (Q.D > 4) this.flank[i] = 0; }
    else if (!jam) this.jamT[i] = 0; else if (Q.D < 3.5 && !squeeze && (this.jamT[i] === 0 || this.now > this.jamT[i])) { this.flank[i] = 1; this.jamT[i] = 0; } else if (Q.D < 3.5) { /* wait out jamT, then try the other flank */ }
    else if (this.jamT[i] === 0 || Q.D < 9) this.jamT[i] = this.now + (touch > 3 ? 2 : 0.8) + 1.6 * this.rand[i]; else if (this.now > this.jamT[i] + 0.6) this.jamT[i] = 0;
    const l = Math.sqrt(px * px + pz * pz); if (l < 0.02) { this.px = this.pz = 0; return; }
    const c = Math.min(0.12, l * 0.6) / l; this.px = px * c; this.pz = pz * c;
    const v = (this.vx[i] * px + this.vz[i] * pz) / l; if (v < 0) { this.vx[i] -= px / l * v * 0.7; this.vz[i] -= pz / l * v * 0.7; } // stop leaning into the one in front
  },
  /** shoved by a neighbour on the hunt */
  _jostle(i, j) {
    if (this.pendN[j] >= 0) return; const h = this.heat[i] * 0.72; if (h < 0.12) return;
    this.heat[j] = h; this.hop[j] = Math.min(2, this.hop[i] + 1); this.target[j] = -1; if (this._slotOk(i)) this._join(j, this.slots[this.slot[i]]); this.spread[j] = this.rng.next() * 4; this.until[j] = this.now + 22 + 30 * h; this._rouse(j, this.rng.range(0.1, 0.6), this.yaw[i]);
  },
  _advance(i, dx, dz, dt, lift) {
    const nav = this.nav, was = this.node[i]; nav.move(this.x, this.z, this.node, i, dx, dz, R); const n = this.node[i];
    const fell = nav.dropped, dir = nav.crossDir, win = nav.crossKind === EDGE.WINDOW_BROKEN; this.sp.put(i, n, this.x[i], this.z[i]);
    if (win) {
      const b = this.world.bOf[was]; this.vaultT[i] = this.now + 0.6;
      if (b >= 0 && this.world.bOf[n] < 0) { this.on('pour', { b, x: this.x[i], y: this.y[i], z: this.z[i], id: i }); if (this.state[i] === ZS.DEAD) return; }
    }
    if (fell) { const d = dir, v = 1.3 + 1.4 * this.rand[i]; this.vx[i] = DX[d] * v + this.vx[i] * 0.4; this.vz[i] = DZ[d] * v + this.vz[i] * 0.4; return this._drop(i, 0.6); }
    const g = nav.groundY(n, this.x[i], this.z[i]) + lift, e = g - this.y[i];
    if (e < -1.1) return this._drop(i, 0);
    this.y[i] += Math.max(-7 * dt, Math.min((lift > 0.95 ? 2.6 : 7) * dt, e));
  },
  _drop(i, vy) { this.ph[i] = FALL; this.vy[i] = vy; this.fallY[i] = this.y[i]; this.state[i] = ZS.FALL; this.press[i] = -1; },
  _falling(i, dt) {
    this.state[i] = ZS.FALL; this.vy[i] -= G * dt; const y = this.y[i] + this.vy[i] * dt; this.nav.move(this.x, this.z, this.node, i, this.vx[i] * dt, this.vz[i] * dt, R); this.sp.put(i, this.node[i], this.x[i], this.z[i]);
    if (y > this.fallY[i]) this.fallY[i] = y;
    if (this.nav.dropped) { this.y[i] = y; return; }
    const g = this.nav.groundY(this.node[i], this.x[i], this.z[i]); if (y > g) { this.y[i] = y; return; }
    this.y[i] = g; this.vy[i] = 0; this.vx[i] = this.vz[i] = 0; this.speed[i] = 0; const h = this.fallY[i] - g; this.ph[i] = 0; this.stuck[i] = 0; this.state[i] = ZS.GETUP;
    if (h > 1) { this.ph[i] = GETUP; this.phT[i] = this.now + (h < 2 ? 0.4 : this.rng.range(0.8, 1.9)); }
    if (h > 3.4) {
      const soft = this.sp.occ[this.node[i]] > 2 ? 0.5 : 1; // landing on the ones before you
      if (this.type[i] !== ZT.CRAWLER && this.rng.next() < (h - 3.4) * 0.03 * soft) { this.type[i] = ZT.CRAWLER; this.hp[i] = Math.min(this.hp[i], 60); }
      this._hurt(i, (h - 3.4) * 5 * soft * this.rng.range(0.4, 1.5));
    }
  },

  // --- teeth and fists ------------------------------------------------------------------------------------
  /** attack whichever actor is in reach. true while busy with it */
  _bite(i, dt) {
    const now = this.now;
    if (this.atkKind[i] === 1) {
      const r = this.actors.get(this.atkA[i]);
      if (r) this._turn(i, Math.atan2(r.x - this.x[i], r.z - this.z[i]), dt * 9);
      if (this.atkT[i] > 0 && now >= this.atkT[i]) { this.atkT[i] = 0; if (r && this._inReach(i, r, REACH + 0.35)) this.on('attack', { zombie: i, actorId: r.id, dmg: this.maim[i] === 48 ? Math.round(DMG[this.type[i]] * 0.6) : DMG[this.type[i]] }); }
      if (now < this.atkCd[i] - 0.5) return true; this.atkKind[i] = 0;
    }
    if (now < this.atkCd[i]) return false;
    for (const r of this.actorList) if (this._inReach(i, r, REACH)) {
      this.atkKind[i] = 1; this.atkA[i] = r.id; this.atkT[i] = now + WINDUP; this.atkCd[i] = now + 1.25 + 0.3 * this.rand[i];
      if (this.target[i] !== r.id && r.visible) { r.lx = r.x; r.ly = r.y; r.lz = r.z; r.ln = r.node; r.seenT = now; this._spot(i, r, r.x - this.x[i], r.z - this.z[i]); } return true;
    }
    return false;
  },
  _inReach(i, r, q) {
    const dx = r.x - this.x[i], dz = r.z - this.z[i]; if (dx * dx + dz * dz > q * q || Math.abs(r.y - this.y[i]) > (this.type[i] === ZT.CRAWLER ? 0.9 : 1.4)) return false;
    return r.node === this.node[i] || this._armsThrough(this.node[i], this.x[i], this.z[i], r);
  },
  // arms go through open sides and broken windows, and reach someone hugging a tree or car
  _armsThrough(n, x, z, r) { const m = this.nav.walk(n, x, z, r.x, r.z); if (m >= 0) return true; for (let d = 0; d < 4; d++) if (this.nav.nbr(n, d) === r.node) return PASS[this.world.edges[n * 4 + d]] === 1; return false; },

  /** strike what blocks edge d. true while swinging */
  _bash(i, d, k) {
    const now = this.now; if (this.atkKind[i] === 2 && this.atkT[i] > 0) { if (now < this.atkT[i]) return true; this.atkT[i] = 0; if (this.atkD[i] === d) this._strike(i, d, k); return true; }
    if (now >= this.atkCd[i]) { this.atkKind[i] = 2; this.atkD[i] = d; this.atkT[i] = now + (k === EDGE.WINDOW ? 0.22 : WINDUP) * (0.8 + 0.5 * this.rand[i]); this.atkCd[i] = now + 1.1 + 0.4 * this.rand[i]; }
    return now < this.atkCd[i] - 0.3;
  },
  _strike(i, d, k) {
    const n = this.node[i], W = this.world, dmg = HIT[this.type[i]], m = this.nav.nbr(n, d);
    if (k !== EDGE.FENCE && m >= 0 && PASS[k]) { if ((W.flags[m] & NF.BLOCKED) && !this.nav.solid(m) && this.provider && this.provider.hitCell) this.provider.hitCell(m, dmg, i); return; }
    if (k === EDGE.WINDOW) {
      const b = W.bOf[n]; if (b >= 0 && this.now < this.bRelease[b]) return; // pounding on the glass: the building shakes before it gives
      W.setEdge(n, d, EDGE.WINDOW_BROKEN); this.on('glass', { node: n, dir: d }); if (this.glassTokens >= 1) { this.glassTokens--; this._relay(i, NOISE.glass, 'glass'); }
    } else if (k === EDGE.DOOR) {
      const key = this.edgeKey(n, d), hp = (this.doorHp.get(key) ?? DOOR_HP) - dmg;
      if (hp > 0) this.doorHp.set(key, hp); else { this.doorHp.delete(key); W.setEdge(n, d, EDGE.DOOR_OPEN); this.invalidateNav(this.x[i], this.z[i]); }
      this.on('door', { node: n, dir: d, hp: Math.max(0, hp) }); if (this.glassTokens >= 1) { this.glassTokens--; this._relay(i, NOISE.door_bash, 'door_bash'); }
    } else if (k === EDGE.STRUCT && this.provider) this.provider.hitEdge(n, d, dmg, i);
  },

  // --- piles: bodies against a wall become the ramp for the ones behind ------------------------------------
  _wallH(n, d) {
    const k = this.world.edges[n * 4 + d]; if (k === EDGE.FENCE) return FENCE_H; if (this.world.bOf[n] >= 0) return Infinity; const m = this.nav.nbr(n, d); if (m < 0 || this.world.bOf[m] >= 0) return Infinity;
    const p = this.provider; return p && p.edgeH ? p.edgeH(n, d) || STRUCT_H : STRUCT_H;
  },
  _pile(n, d) {
    const key = n * 4 + d; let q = this.pileOf.get(key);
    if (q === undefined) { q = this.pileFree.length ? this.pileFree.pop() : this.piles.length; this.piles[q] = { key, n, d, cnt: 0, h: 0, wall: this._wallH(n, d), over: 0, sent: 0, sentT: -9, seen: this.now }; this.pileOf.set(key, q); }
    return q;
  },
  _enter(i, q) { if (this.press[i] !== q) { if (this.press[i] < 0) this.rank[i] = Math.min(1, this.piles[q].cnt / PER_COLUMN) * (0.6 + 0.4 * this.rng.next()); this.press[i] = q; } this.pressT[i] = this.now; },
  /** at the wall itself. Returns height above ground, or tips the body over the top */
  _pressing(i, d) {
    this._enter(i, this._pile(this.node[i], d)); const p = this.piles[this.press[i]], lift = this._rampAt(i);
    if (p.h >= p.wall - 0.05 && this._atEdge(i, d) < 0.6 && this.y[i] - this.nav.groundY(this.node[i], this.x[i], this.z[i]) > p.wall - 0.45 && this.now > p.over) this._tumble(i, p);
    return lift;
  },
  _tumble(i, p) {
    const m = this.nav.nbr(p.n, p.d); if (m < 0 || (this.nav.flags[m] & 1)) return; p.over = this.now + 0.22 + 0.2 * this.rng.next();
    const d = p.d, wx = this.nav.wx(p.n) + DX[d] * 0.5, wz = this.nav.wz(p.n) + DZ[d] * 0.5, t = R + 0.12, lim = 0.5 - R - 0.11;
    const ax = Math.max(-lim, Math.min(lim, this.x[i] - wx)), az = Math.max(-lim, Math.min(lim, this.z[i] - wz));
    this.x[i] = wx + (DX[d] ? DX[d] * t : ax); this.z[i] = wz + (DZ[d] ? DZ[d] * t : az); this.node[i] = m; this.sp.put(i, m, this.x[i], this.z[i]);
    this.y[i] = Math.max(this.y[i], this.nav.groundY(p.n, this.x[i], this.z[i]) + p.wall); this.vx[i] = DX[d] * 1.6; this.vz[i] = DZ[d] * 1.6; this._drop(i, 0.8);
  },
  /** still behind the wall we were pressing towards? */
  _pressSoon(i) {
    const p = this.piles[this.press[i]]; if (!p || PASS[this.world.edges[p.key]] === 1 || this._wallDist(i, p) > PRESS_DEPTH) return false;
    this.pressT[i] = this.now; return true;
  },
  _wallDist(i, p) { const d = p.d, wx = this.nav.wx(p.n) + DX[d] * 0.5, wz = this.nav.wz(p.n) + DZ[d] * 0.5, s = (wx - this.x[i]) * DX[d] + (wz - this.z[i]) * DZ[d], a = Math.abs(DX[d] ? this.z[i] - wz : this.x[i] - wx); return s < 0 || a > 1.6 ? 1e9 : s; },
  _rampAt(i) {
    const p = this.piles[this.press[i]]; if (!p || p.wall === Infinity) return 0; const s = this._wallDist(i, p); if (s > 9) return 0;
    return Math.max(0, Math.min(p.h, p.h - (s - 0.45))) * this.rank[i];
  },
  _piles(dt) {
    if (this.pileOf.size === 0 && !this.slots.some(s => s.used && s.F.barrier)) return; const P = this.piles;
    for (const p of P) if (p) p.cnt = 0;
    // anyone whose route meets a wall within a few steps belongs to the crowd in front of it
    for (let k = 0; k < this.actN; k++) {
      const i = this.act[k]; if (this.mode[i] !== SEEK || this.ph[i] !== 0) continue;
      if (this.press[i] >= 0 && this.now - this.pressT[i] > 0.6) this.press[i] = -1;
      if (this.press[i] < 0 && this._slotOk(i)) { const F = this.slots[this.slot[i]].F; if (F.ready && F.barrier && F.get(this.node[i]) < Infinity) this._foresee(i, F); }
      if (this.press[i] >= 0) P[this.press[i]].cnt++;
    }
    for (let q = 0; q < P.length; q++) {
      const p = P[q]; if (!p) continue; if (p.cnt) p.seen = this.now; else if (this.now - p.seen > 4) { this.pileOf.delete(p.key); P[q] = null; this.pileFree.push(q); continue; }
      let side = 0; const e = p.d & 1 ? 2 : 1, k = this.world.edges[p.key];
      if (k !== EDGE.FENCE && k !== EDGE.STRUCT) p.wall = Infinity;
      for (const sd of [e, (e + 2) & 3]) { const m = this.nav.nbr(p.n, sd), o = m >= 0 ? this.pileOf.get(m * 4 + p.d) : undefined; if (o !== undefined && P[o]) side += P[o].cnt; }
      const eff = Math.max(0.5 * p.cnt + 0.25 * side, 0), want = p.wall === Infinity ? 0 : Math.min(p.wall + 0.25, Math.sqrt(0.5 * eff)); p.h += Math.max(-dt, Math.min(0.42 * dt, want - p.h));
      if (p.h > 0.9 && p.h > p.sent + 0.4 && this.now - p.sentT > 1) { p.sent = p.h; p.sentT = this.now; const x = this.nav.wx(p.n) + DX[p.d] * 0.5, z = this.nav.wz(p.n) + DZ[p.d] * 0.5; this.on('pile', { x, y: this.nav.groundY(p.n, x, z), z, h: p.h }); } else if (p.h < p.sent - 0.8) p.sent = p.h;
    }
    for (let k = 0; k < this.actN; k++) { const i = this.act[k], q = this.press[i]; if (q >= 0 && P[q]) { const p = P[q]; if (p.h > p.wall * 0.8 && this.rank[i] < 1) this.rank[i] = Math.min(1, this.rank[i] + dt * 0.14); } } // the lowest work their way up
  },
  _foresee(i, F) {
    let n = this.node[i]; for (let s = 0; s < 4; s++) {
      this._descend(F, n); if (DS.dir < 0 || DS.v >= DS.self) return; const k = this.world.edges[n * 4 + DS.dir];
      if (k === EDGE.FENCE || k === EDGE.STRUCT) { this._enter(i, this._pile(n, DS.dir)); return; } if (!PASS[k]) return; n = this.nav.nbr(n, DS.dir); if (n < 0) return;
    }
  },
};
const NB9 = [0, STEP[0], STEP[1], STEP[2], STEP[3], STEP[0] + STEP[1], STEP[1] + STEP[2], STEP[2] + STEP[3], STEP[3] + STEP[0]];
