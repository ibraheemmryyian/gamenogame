// Everything that hurts the horde. Mixed into Horde.
import { ZS, ZT, ZMAIM, HALF } from '../../shared/constants.js';
import { CH, CHN } from './spatial.js';

const SEEK = 2, STAGGER = 3, FALL = 1, GETUP = 2, HP_CRAWL = 60;
// closest approach of a ray (o + d*t, |d| = 1) to segment a..a+e. Writes t to CL.t, returns squared distance
const CL = { t: 0 };
function raySeg(ox, oy, oz, dx, dy, dz, ax, ay, az, ex, ey, ez) {
  const wx = ox - ax, wy = oy - ay, wz = oz - az, b = dx * ex + dy * ey + dz * ez, c = ex * ex + ey * ey + ez * ez, d = dx * wx + dy * wy + dz * wz, e = ex * wx + ey * wy + ez * wz, D = c - b * b;
  let s = D > 1e-8 ? (e - b * d) / D : 0; s = s < 0 ? 0 : s > 1 ? 1 : s; let t = s * b - d; if (t < 0) { t = 0; s = c > 0 ? Math.min(1, Math.max(0, e / c)) : 0; }
  CL.t = t; const qx = wx + dx * t - ex * s, qy = wy + dy * t - ey * s, qz = wz + dz * t - ez * s; return qx * qx + qy * qy + qz * qz;
}

/** which part of a standing body a shot passed closest to: offsets from its feet, fx,fz the way it faces */
function partAt(x, y, z, fx, fz) {
  if (y < 0.78) return 'legs';
  const side = x * -fz + z * fx; // to its right
  return Math.abs(side) > 0.15 && y < 1.5 ? (side > 0 ? 'armR' : 'armL') : 'body';
}

export const combat = {
  /** cb(id) for every living zombie within r of x,z on any storey */
  queryRadius(x, z, r, cb) {
    const S = this.sp, r2 = r * r, a0 = Math.max(0, Math.floor((x - r + HALF) / CH)), a1 = Math.min(CHN - 1, Math.floor((x + r + HALF) / CH)), b0 = Math.max(0, Math.floor((z - r + HALF) / CH)), b1 = Math.min(CHN - 1, Math.floor((z + r + HALF) / CH));
    for (let b = b0; b <= b1; b++) for (let a = a0; a <= a1; a++) for (let i = S.cHead[b * CHN + a]; i >= 0;) { const nx = S.cNext[i], dx = this.x[i] - x, dz = this.z[i] - z; if (dx * dx + dz * dz <= r2) cb(i); i = nx; } // nx first: cb may kill i
  },
  /** nearest zombie on a ray. Walls are not tested: compare dist with world.raycast. back = seconds to rewind the bodies (shooter's lag) */
  hitscan(ox, oy, oz, dx, dy, dz, maxDist, back = 0) {
    const l = Math.hypot(dx, dy, dz); if (!(l > 0)) return null; dx /= l; dy /= l; dz /= l;
    let best = -1, bt = maxDist, head = false, part = 'body'; const S = this.sp, h = Math.hypot(dx, dz), stamp = this.rayStamp ||= new Uint32Array(CHN * CHN), id = this.rayId = (this.rayId || 0) + 1;
    const steps = Math.ceil(maxDist * h / 6) + 1;
    for (let s = 0; s <= steps; s++) {
      const t = maxDist * s / steps; if (t - 14 / (h || 1) > bt) break; const px = ox + dx * t, pz = oz + dz * t;
      // sample every 6 m with a 4 m skirt: covers every chunk whose bodies can touch the ray
      const a0 = Math.max(0, Math.floor((px - 4 + HALF) / CH)), a1 = Math.min(CHN - 1, Math.floor((px + 4 + HALF) / CH)), b0 = Math.max(0, Math.floor((pz - 4 + HALF) / CH)), b1 = Math.min(CHN - 1, Math.floor((pz + 4 + HALF) / CH));
      for (let b = b0; b <= b1; b++) for (let a = a0; a <= a1; a++) {
        const c = b * CHN + a; if (stamp[c] === id) continue; stamp[c] = id;
        for (let i = S.cHead[c]; i >= 0; i = S.cNext[i]) {
          const X = this.x[i] - this.mx[i] * back, Z = this.z[i] - this.mz[i] * back, ex = X - ox, ez = Z - oz, side = ex * dz - ez * dx; if (side > 1.2 * h + 0.1 || side < -1.2 * h - 0.1) continue;
          const fx = Math.sin(this.yaw[i]), fz = Math.cos(this.yaw[i]), Y = this.y[i]; let d2, hx, hy, hz, rad;
          if (this.type[i] === ZT.CRAWLER && this.state[i] !== ZS.FALL || this.state[i] === ZS.GETUP) { d2 = raySeg(ox, oy, oz, dx, dy, dz, X - fx * 0.7, Y + 0.2, Z - fz * 0.7, fx * 1.2, 0.08, fz * 1.2); hx = X + fx * 0.72; hy = Y + 0.38; hz = Z + fz * 0.72; rad = 0.24; }
          else { const lean = this.state[i] === ZS.CLIMB ? 0.35 : this.state[i] === ZS.CHASE ? 0.14 : 0.06; d2 = raySeg(ox, oy, oz, dx, dy, dz, X, Y + 0.25, Z, fx * lean, 1.1, fz * lean); hx = X + fx * lean * 1.3; hy = Y + 1.6; hz = Z + fz * lean * 1.3; rad = 0.27; }
          if (d2 < rad * rad) { const t = Math.max(0, CL.t - Math.sqrt(rad * rad - d2)); if (t < bt) { bt = t; best = i; head = false; part = this.type[i] === ZT.CRAWLER ? 'body' : partAt(ox + dx * CL.t - X, oy + dy * CL.t - Y, oz + dz * CL.t - Z, fx, fz); } }
          const wx = hx - ox, wy = hy - oy, wz = hz - oz, th = wx * dx + wy * dy + wz * dz, q2 = wx * wx + wy * wy + wz * wz - th * th;
          if (th > 0 && q2 < 0.0225) { const t = Math.max(0, th - Math.sqrt(0.0225 - q2)); if (t < bt || (best === i && t < bt + 0.12)) { bt = Math.min(bt, t); best = i; head = true; } }
        }
      }
    }
    return best < 0 ? null : { id: best, dist: bt, head, part: head ? 'head' : part };
  },
  /** amount is final: the caller has already multiplied for head shots. from = actor id */
  damage(id, amount, o = {}) {
    if (!(id >= 0 && id < this.count) || this.state[id] === ZS.DEAD || !(amount > 0)) return { killed: false };
    this.hitT[id] = this.now + 0.25; this.flags[id] |= 4; if (o.fire) this.burnT[id] = Math.max(this.burnT[id], this.now + 4);
    if (this._hurt(id, amount)) return { killed: true };
    const brute = this.type[id] === ZT.BRUTE, kick = ((o.knock || 0) * 3 + Math.min(1.6, amount / 45)) * (brute ? 0.3 : 1);
    const down = this._maim(id, amount, o.part);
    if (!down && this.ph[id] !== FALL && this.ph[id] !== GETUP && (brute ? o.head || amount >= 60 : o.knock || o.head || amount >= 25 || (o.part === 'armL' || o.part === 'armR') && amount >= 14)) { this.ph[id] = STAGGER; this.phT[id] = this.now + 0.25 + Math.min(0.6, kick * 0.12); this.atkKind[id] = 0; this.atkT[id] = 0; }
    this.vx[id] += (o.dirX || 0) * kick; this.vz[id] += (o.dirZ || 0) * kick;
    this._provoke(id, o.from); if (down) this.state[id] = ZS.GETUP; // waking to the blow must not stand it straight back up
    return { killed: false };
  },
  /** what a blow to a limb does besides hurting: a leg knocked from under it, a leg or an arm gone for good. True if it went down */
  _maim(i, amount, part) {
    const t = this.type[i]; if (t === ZT.BRUTE || t === ZT.CRAWLER) return false;
    if (part === 'armL' || part === 'armR') {
      const bit = part === 'armL' ? ZMAIM.ARM_L : ZMAIM.ARM_R; if (this.maim[i] & bit) return false;
      if ((this.armHurt[i] += amount) >= 40) { this.armHurt[i] = 0; this.maim[i] |= bit; this.flags[i] |= bit; }
      return false;
    }
    if (part !== 'legs') return false;
    if ((this.legHurt[i] += amount) >= 55) { this.type[i] = ZT.CRAWLER; this.hp[i] = Math.min(this.hp[i], HP_CRAWL); } // it drags itself on
    else if (amount < 20) return false;
    if (this.ph[i] !== FALL && this.ph[i] !== GETUP) { this.ph[i] = GETUP; this.phT[i] = this.now + 1.1; this.state[i] = ZS.GETUP; this.atkKind[i] = 0; this.atkT[i] = 0; }
    return true;
  },
  /** hurt ones know where it came from */
  _provoke(i, from) {
    const r = from != null ? this.actors.get(from) : null; this.heat[i] = 1; this.until[i] = this.now + 40;
    if (r) { r.lx = r.x; r.ly = r.y; r.lz = r.z; r.ln = r.node; r.seenT = Math.max(r.seenT, this.now - 1); this.target[i] = from; this._join(i, this._actorSlot(r)); }
    if (this.mode[i] === 0) this._rouse(i, 0.15, r ? Math.atan2(r.x - this.x[i], r.z - this.z[i]) : this.yaw[i]); else if (r) this.mode[i] = SEEK;
  },
  /** true if it died of it */
  _hurt(i, amount) { this.hp[i] -= amount; if (this.hp[i] > 0) return false; this._bury(i); this.on('death', { id: i, x: this.x[i], y: this.y[i], z: this.z[i] }); return true; },
  _bury(i) { if (this.state[i] === ZS.DEAD) return; this.hp[i] = 0; this.state[i] = ZS.DEAD; this.mode[i] = 0; this.ph[i] = 0; this.heat[i] = 0; this.speed[i] = 0; this.flags[i] = 0; this.press[i] = -1; this.target[i] = -1; this.vx[i] = this.vz[i] = this.vy[i] = 0; this._sleep(i); this.sp.remove(i); this.alive--; },
  explode(x, y, z, r, dmg) {
    const hit = []; this.queryRadius(x, z, r, i => { const d = Math.hypot(this.x[i] - x, this.y[i] + 0.9 - y, this.z[i] - z); if (d < r && this.world.raycast(x, y + 0.4, z, this.x[i], this.y[i] + 1, this.z[i]) > 0.98) hit.push([i, d]); });
    let killed = 0; for (const [i, d] of hit) {
      const f = 1 - d / r, l = Math.hypot(this.x[i] - x, this.z[i] - z) || 1; if (this.damage(i, dmg * f * (0.8 + 0.4 * this.rng.next()), { knock: 1 }).killed) { killed++; continue; }
      this.vx[i] = (this.x[i] - x) / l * 7 * f; this.vz[i] = (this.z[i] - z) / l * 7 * f; if (f > 0.25) this._drop(i, 4.5 * f); if (f > 0.4 && this.rng.next() < 0.3) this.type[i] = ZT.CRAWLER;
      if (f > 0.55) this.flags[i] |= this.maim[i] |= i & 1 ? ZMAIM.ARM_L : ZMAIM.ARM_R; // close enough to take an arm off
    }
    return { hit: hit.length, killed };
  },
  igniteArea(x, y, z, r, seconds) { this.fires.push({ x, y, z, r, end: this.now + seconds, t: 0 }); },
  _fire() {
    for (let k = this.fires.length - 1; k >= 0; k--) {
      const f = this.fires[k]; if (this.now > f.end) { this.fires.splice(k, 1); continue; } if (this.now < f.t) continue; f.t = this.now + 0.2;
      this.queryRadius(f.x, f.z, f.r, i => { if (Math.abs(this.y[i] - f.y) > 1.5) return; this.burnT[i] = this.now + 4; if (this.mode[i] === 0) this._provoke(i, null); });
    }
  },
};
