// The far horde moves like water. Mixed into Horde.
//
// Up close every zombie is a person: it routes, queues at doorways, shoves, flanks, bites (motion.js). Further than
// FLUID_LOD from every player, an awake crowd on its way somewhere is instead moved as one continuous body, the way
// dense crowds are simulated in film and research (particles carried by a grid, as in "Aggregate dynamics for dense
// crowd simulation", Narain et al. 2009):
//   1. each body drops its wanted velocity and its weight onto a 2 m grid (cloud-in-cell, so the field is smooth)
//   2. each body reads back the crowd round it: how packed it is, which way the mass is flowing, where it thins out
//   3. it moves with the flow: slower where packed, pushed down the density slope so a horde spreads and pours
//      along streets instead of stacking on one line, and pulled into step with its neighbours so it moves as a mass
// Nothing about identity changes. Every body keeps its id, hp, type, heat, target and attractor, still hears every
// noise through senses.js and still sees. Walls still hold: the step goes through nav.move like everyone else's.
// When it comes within FLUID_LOD of a player (or meets a door, a wall, a pile, a building, stairs) it is simply
// handed back to motion.js with the velocity it had, and from then on it is an individual again.
import { N, HALF, ZT, ZS, EDGE } from '../../shared/constants.js';
import { N2 } from './nav.js';

const SEEK = 2, G = 2, GN = N / G, AREA = G * G;
export const FLUID_LOD = 2;          // chunk lod at which awake travellers go fluid (2 = beyond about 64 m of every player)
export const FLUID_EVERY = 2;        // the grid is rebuilt every 2 ticks; bodies within 7 chunks move every 2, beyond every 4
const RHO_EASY = 0.55, RHO_JAM = 3.2, RHO_MAX = 5.4, SHOVE = 0.6; // SHOVE: the dead push through a crowd that would stop the living // bodies per square metre: free walking below EASY, packed solid at JAM
/** share of its own pace a body keeps in a crowd this dense (Weidmann's walking speed against density) */
const walkable = rho => rho <= 0.6 ? 1 : Math.max(0.08, (1 - Math.exp(-1.913 * (1 / rho - 1 / RHO_MAX))) / 0.94);
const PUSH = 0.9, ALIGN = 0.55, ROUTE_AGE = 1.6, ARRIVE = 4, RHO_PACK = 1.4, IDENT_R = 5; // near a player only crowds denser than RHO_PACK per square metre flow
const SAMPLE = { rho: 0, ux: 0, uz: 0, gx: 0, gz: 0 };

export const swarm = {
  _swarmInit(n) {
    this.fl = new Uint8Array(n); this.rdx = new Float32Array(n); this.rdz = new Float32Array(n); this.rD = new Float32Array(n); this.rn = new Int32Array(n).fill(-1); this.rT = new Float32Array(n); this.solo = new Float32Array(n);
    this.gRho = new Float32Array(GN * GN); this.gUx = new Float32Array(GN * GN); this.gUz = new Float32Array(GN * GN); this.gMark = new Uint8Array(GN * GN); this.gTouched = new Int32Array(4096); this.gT = 0;
    this.fList = new Int32Array(n); this.fN = 0; this.fluidN = 0;
  },
  /** may body i be carried by the flow? Far away: any awake traveller in the open. Nearer: only one deep inside a
   *  packed crowd, more than IDENT_R from every player; the front ranks are always individuals. Refreshes its cached route */
  _fluidOk(i, lod) {
    if (this.mode[i] !== SEEK || this.ph[i] !== 0 || this.press[i] >= 0 || this.state[i] === ZS.DEAD || this.solo[i] > this.now) return false;
    const n = this.node[i]; if (n >= N2 || this.world.bOf[n] >= 0 || this.nav.ramp[n] || this.now > this.until[i] || !this._slotOk(i)) return false;
    if (lod < FLUID_LOD) { const x = this.x[i], z = this.z[i]; for (const r of this.actorList) { const dx = r.x - x, dz = r.z - z; if (dx * dx + dz * dz < IDENT_R * IDENT_R) return false; } }
    return true;
  },
  /** second half of the test, once the grid is filled: near players only the packed flow; and the way must be open walking */
  _fluidRoute(i, lod) {
    if (lod < FLUID_LOD && this._sample(this.x[i], this.z[i]).rho < RHO_PACK) return false;
    const n = this.node[i];
    if (this.rn[i] !== n || this.now - this.rT[i] > ROUTE_AGE) {
      const Q = this._routeQ(i, this.slots[this.slot[i]]); // walking in the open only: doors, glass, walls and piles need the individual
      if (Q.kind !== 1 || Q.slow || Q.D < ARRIVE + this.spread[i] || (Q.dir >= 0 && this.world.edges[n * 4 + Q.dir] !== EDGE.OPEN)) { this.rn[i] = -1; return false; }
      this.rdx[i] = Q.dx; this.rdz[i] = Q.dz; this.rD[i] = Q.D; this.rn[i] = n; this.rT[i] = this.now;
    }
    return true;
  },
  _deposit(x, z, vx, vz) {
    const gx = (x + HALF) / G - 0.5, gz = (z + HALF) / G - 0.5, ix = Math.floor(gx), iz = Math.floor(gz), fx = gx - ix, fz = gz - iz;
    for (let k = 0; k < 4; k++) {
      const cx = ix + (k & 1), cz = iz + (k >> 1); if (cx < 0 || cz < 0 || cx >= GN || cz >= GN) continue;
      const w = (k & 1 ? fx : 1 - fx) * (k >> 1 ? fz : 1 - fz), c = cz * GN + cx; if (w <= 0) continue;
      if (!this.gMark[c]) { this.gMark[c] = 1; if (this.gT === this.gTouched.length) { const t = new Int32Array(this.gT * 2); t.set(this.gTouched); this.gTouched = t; } this.gTouched[this.gT++] = c; }
      this.gRho[c] += w; this.gUx[c] += w * vx; this.gUz[c] += w * vz;
    }
  },
  /** bilinear read of the grid at x,z into SAMPLE: rho in bodies per square metre, u = mean velocity, gx/gz = slope of rho per metre */
  _sample(x, z) {
    const gx = (x + HALF) / G - 0.5, gz = (z + HALF) / G - 0.5; let ix = Math.floor(gx), iz = Math.floor(gz), fx = gx - ix, fz = gz - iz;
    if (ix < 0) { ix = 0; fx = 0; } else if (ix > GN - 2) { ix = GN - 2; fx = 1; } if (iz < 0) { iz = 0; fz = 0; } else if (iz > GN - 2) { iz = GN - 2; fz = 1; }
    const c = iz * GN + ix, R = this.gRho, UX = this.gUx, UZ = this.gUz, a = R[c], b = R[c + 1], d = R[c + GN], e = R[c + GN + 1];
    const r = (a * (1 - fx) + b * fx) * (1 - fz) + (d * (1 - fx) + e * fx) * fz;
    const ux = (UX[c] * (1 - fx) + UX[c + 1] * fx) * (1 - fz) + (UX[c + GN] * (1 - fx) + UX[c + GN + 1] * fx) * fz, uz = (UZ[c] * (1 - fx) + UZ[c + 1] * fx) * (1 - fz) + (UZ[c + GN] * (1 - fx) + UZ[c + GN + 1] * fx) * fz;
    SAMPLE.rho = r / AREA; SAMPLE.ux = r > 1e-4 ? ux / r : 0; SAMPLE.uz = r > 1e-4 ? uz / r : 0;
    SAMPLE.gx = ((b - a) * (1 - fz) + (e - d) * fz) / (G * AREA); SAMPLE.gz = ((d - a) * (1 - fx) + (e - b) * fx) / (G * AREA); return SAMPLE;
  },
  /** for an individual heading dx,dz (unit) at speed sp: the crowd round it is water too. Where it is packed solid it
   *  cannot push further in, only along or out, so a horde surrounds a player in ranks instead of stacking into one
   *  heap. Writes the corrected heading and speed into SAMPLE.ux/uz/rho (reused). Piles at walls do not ask. */
  _packed(i, dx, dz, sp) {
    const S = this._sample(this.x[i], this.z[i]), rho = S.rho, g2 = S.gx * S.gx + S.gz * S.gz; let wx = dx * sp, wz = dz * sp;
    if (rho > RHO_JAM && g2 > 1e-6) { const into = wx * S.gx + wz * S.gz; if (into > 0) { wx -= S.gx * into / g2; wz -= S.gz * into / g2; } const k = 0.5 * Math.min(1, (rho - RHO_JAM) / RHO_JAM); wx -= k * S.gx / Math.sqrt(g2); wz -= k * S.gz / Math.sqrt(g2); }
    const l = Math.sqrt(wx * wx + wz * wz); S.ux = l > 1e-4 ? wx / l : 0; S.uz = l > 1e-4 ? wz / l : 0; S.rho = l; return S;
  },
  _fluid() {
    const A = this.act, T = this.tickN;
    if (T % (FLUID_EVERY + this.load) === 0) { // rebuild the grid: who flows, and what they want. Under load, less often
      for (let t = 0; t < this.gT; t++) { const c = this.gTouched[t]; this.gRho[c] = 0; this.gUx[c] = 0; this.gUz[c] = 0; this.gMark[c] = 0; } this.gT = 0; this.fN = 0;
      let c = 0; const C = this.fCand || (this.fCand = new Int32Array(this.count));
      for (let k = 0; k < this.actN; k++) { // everyone in the open weighs on the grid, with the velocity they have
        const i = A[k]; this.fl[i] = 0; if (this.ph[i] !== 0 || this.node[i] >= N2 || this.world.bOf[this.node[i]] >= 0) continue;
        this._deposit(this.x[i], this.z[i], this.vx[i], this.vz[i]); if (this.fluidOn && this._fluidOk(i, this.chunkLod[this.sp.cAt[i]])) C[c++] = i;
      }
      for (let k = 0; k < c; k++) { const i = C[k]; if (this._fluidRoute(i, this.chunkLod[this.sp.cAt[i]])) { this.fl[i] = 1; this.fList[this.fN++] = i; } }
    }
    this.fluidN = this.fN; const now = this.now;
    // 2. and 3. read the crowd round you, move with it
    for (let q = 0; q < this.fN; q++) {
      const i = this.fList[q]; if (!this.fl[i]) continue;
      if (this.ph[i] !== 0 || this.mode[i] !== SEEK || this.state[i] === ZS.DEAD) { this.fl[i] = 0; continue; } // shot, thrown or lost interest since the grid was built: the individual takes over
      const lod = this.chunkLod[this.sp.cAt[i]], every = (lod <= FLUID_LOD ? FLUID_EVERY : 4) + this.load; if ((T + i) % every) continue;
      const x = this.x[i], z = this.z[i], dt = Math.min(0.45, now - this.last[i]) || 0.1; this.last[i] = now;
      this.flags[i] = (this.burnT[i] > now ? 2 : 0) | (this.hitT[i] > now ? 4 : 0) | this.maim[i];
      if (this.burnT[i] > now && this._hurt(i, 24 * dt)) continue;
      const S = this._sample(x, z), rho = S.rho - 0.25 / AREA, ux = S.ux, uz = S.uz; // minus a little of its own weight
      const pace = this._pace(i), free = walkable(rho * SHOVE);
      const a = Math.min(ALIGN, Math.max(0, rho) / RHO_JAM * ALIGN * 1.6); // in a thick crowd you walk at the crowd's pace and heading
      let wx = (this.rdx[i] * pace * (1 - a) + ux * a) * free, wz = (this.rdz[i] * pace * (1 - a) + uz * a) * free;
      if (rho > RHO_JAM) { const g2 = S.gx * S.gx + S.gz * S.gz, into = wx * S.gx + wz * S.gz; if (g2 > 1e-6 && into > 0) { wx -= S.gx * into / g2; wz -= S.gz * into / g2; } } // packed solid: nobody squeezes further in, they spill sideways
      if (rho > RHO_EASY * 0.5) { const k = PUSH * pace * (rho > RHO_JAM ? 1.8 : 1); wx -= k * S.gx; wz -= k * S.gz; } // down the density slope: the mass spreads to fill the street
      const l = Math.sqrt(wx * wx + wz * wz), cap = pace * 1.05; if (l > cap) { wx *= cap / l; wz *= cap / l; }
      const acc = Math.min(1, dt * 4); this.vx[i] += (wx - this.vx[i]) * acc; this.vz[i] += (wz - this.vz[i]) * acc;
      const v = Math.hypot(this.vx[i], this.vz[i]); if (v > 0.15) this._turn(i, Math.atan2(this.vx[i], this.vz[i]), dt * (this.type[i] === ZT.RUNNER ? 7 : 4));
      this.state[i] = this.heat[i] >= 0.45 ? ZS.CHASE : ZS.ALERT;
      const ox = this.x[i], oz = this.z[i], on = this.node[i], oy = this.y[i]; this._advance(i, this.vx[i] * dt, this.vz[i] * dt, dt, 0); if (this.ph[i] !== 0 || this.state[i] === ZS.DEAD) continue;
      if (this.world.bOf[this.node[i]] >= 0) { this.x[i] = ox; this.z[i] = oz; this.node[i] = on; this.y[i] = oy; this.sp.put(i, on, ox, oz); this.vx[i] *= -0.3; this.vz[i] *= -0.3; this.fl[i] = 0; this.rn[i] = -1; } // the press does not shove it in through a doorway: going inside is a choice the individual makes
      const qq = Math.min(1, dt * 4); this.mx[i] += ((this.x[i] - ox) / dt - this.mx[i]) * qq; this.mz[i] += ((this.z[i] - oz) / dt - this.mz[i]) * qq;
      const mv = Math.hypot(this.mx[i], this.mz[i]); this.speed[i] = mv < 0.08 ? 0 : Math.min(mv, 7);
      if (now > this.stuckT[i]) { // a body that makes no headway against a corner is handed back: the individual knows how to go round
        const g = Math.abs(this.x[i] - this.stuckX[i]) + Math.abs(this.z[i] - this.stuckZ[i]);
        if (free > 0.4 && g < 0.25) { if (++this.stuck[i] >= 2) { this.solo[i] = now + 4; this.rn[i] = -1; } } else this.stuck[i] = 0;
        this.stuckX[i] = this.x[i]; this.stuckZ[i] = this.z[i]; this.stuckT[i] = now + 1;
      }
    }
  },
  /** the outdoor horde in coarse cells for far-away clients: flat [cell, bodies, awake, vx, vz, ...] where cell = gz << 8 | gx.
   *  One pass over everyone; call about once a second and share the result between clients */
  swarmCells(size) {
    const W = Math.ceil(N / size), cnt = this.sCnt && this.sCnt.length === W * W ? this.sCnt : (this.sCnt = new Uint16Array(W * W), this.sAw = new Uint16Array(W * W), this.sVx = new Float32Array(W * W), this.sVz = new Float32Array(W * W), this.sCnt);
    const aw = this.sAw, vx = this.sVx, vz = this.sVz, out = []; cnt.fill(0); aw.fill(0); vx.fill(0); vz.fill(0);
    for (let i = 0; i < this.count; i++) {
      if (this.state[i] === ZS.DEAD) continue; const n = this.node[i]; if (n >= N2 || this.world.bOf[n] >= 0) continue;
      const gx = Math.min(W - 1, ((this.x[i] + HALF) / size) | 0), gz = Math.min(W - 1, ((this.z[i] + HALF) / size) | 0), c = gz * W + gx; cnt[c]++; if (this.mode[i] !== 0) aw[c]++; vx[c] += this.mx[i]; vz[c] += this.mz[i];
    }
    for (let c = 0; c < W * W; c++) if (cnt[c]) out.push((((c / W) | 0) << 8) | (c % W), cnt[c], aw[c], vx[c] / cnt[c], vz[c] / cnt[c]);
    return out;
  },
};
