// Allocation-free navigation primitives over World's layered node graph.
// world.edges / world.flags stay the single truth: nothing about walls is cached here,
// only immutable topology (neighbours, cell coordinates, storeys).
import { N, HALF, TGRID, TN, FLOOR_H, STAIR_LEN, EDGE, NF, DX, DZ, WALL_T } from '../../shared/constants.js';
import { passable } from '../../shared/world.js';

export const N2 = N * N;
export const STEP = [-N, 1, N, -1];
export const PASS = new Uint8Array(16); for (let k = 0; k < 16; k++) PASS[k] = passable(k) ? 1 : 0;

const HOLD = { x: 0, z: 0 };
export class Nav {
  constructor(world) {
    this.w = world; this.edges = world.edges; this.flags = world.flags; this.bOf = world.bOf; this.ramp = world.ramp; this.H = world.H;
    const U = world.nodeCount - N2; this.U = U;
    this.ux = new Uint16Array(U); this.uz = new Uint16Array(U); this.uf = new Uint8Array(U); this.unb = new Int32Array(U * 4);
    this.rampLink = new Map();
    for (const b of world.buildings) for (let f = 0; f < b.floors; f++) for (let z = 0; z < b.d; z++) for (let x = 0; x < b.w; x++) {
      const n = world.bnode(b, f, x, z);
      if (f === 0) { if (this.ramp[n]) for (let d = 0; d < 4; d++) this.rampLink.set(n * 4 + d, world.neighbor(n, d)); continue; }
      const u = n - N2; this.ux[u] = b.x + x; this.uz[u] = b.z + z; this.uf[u] = f;
      for (let d = 0; d < 4; d++) this.unb[u * 4 + d] = world.neighbor(n, d);
    }
    this.baseY = Float32Array.from(world.buildings, b => b.baseY);
    // cells blocked by the generated world. Anything blocked later was put there by a player and can be broken.
    this.natural = Nav.blockedBy(world); // 0 free, 1 terrain or furniture, 2 a tree, which may be felled later
    this.crossDir = -1; this.crossKind = 0; this.dropped = false; // results of the last move()
  }
  static blockedBy(world) { const a = new Uint8Array(world.nodeCount); for (let i = 0; i < a.length; i++) a[i] = world.flags[i] & NF.BLOCKED; for (const c of world.treeAt.keys()) a[c] = 2; return a; }
  /** a blocked cell nobody can smash. False for player structures, also where a tree used to stand */
  solid(n) { const v = this.natural[n]; return v === 1 || (v === 2 && this.w.treeAt.has(n)); }
  cx(n) { return n < N2 ? n % N : this.ux[n - N2]; }
  cz(n) { return n < N2 ? (n / N) | 0 : this.uz[n - N2]; }
  floor(n) { return n < N2 ? 0 : this.uf[n - N2]; }
  wx(n) { return this.cx(n) + 0.5 - HALF; }
  wz(n) { return this.cz(n) + 0.5 - HALF; }
  /** adjacent node ignoring edges (same meaning as world.neighbor). -1 = none */
  nbr(n, d) {
    if (n >= N2) return this.unb[(n - N2) * 4 + d];
    if (this.ramp[n]) return this.rampLink.get(n * 4 + d);
    const m = n + STEP[d]; if (m < 0 || m >= N2 || (d === 1 && m % N === 0) || (d === 3 && n % N === 0)) return -1;
    return m;
  }
  open(n, d) {
    if (n < 0 || PASS[this.edges[n * 4 + d]] === 0) return false;
    const m = this.nbr(n, d); return m >= 0 && (this.flags[m] & 1) === 0;
  }
  terrain(x, z) {
    let gx = (x + HALF) / TGRID, gz = (z + HALF) / TGRID; const M = TN - 1.001;
    gx = gx < 0 ? 0 : gx > M ? M : gx; gz = gz < 0 ? 0 : gz > M ? M : gz;
    const i = gx | 0, j = gz | 0, u = gx - i, v = gz - j, q = j * TN + i, H = this.H;
    return (H[q] * (1 - u) + H[q + 1] * u) * (1 - v) + (H[q + TN] * (1 - u) + H[q + TN + 1] * u) * v;
  }
  /** floor height under x,z inside node n */
  groundY(n, x, z) {
    const bi = this.bOf[n]; if (bi < 0) { const t = this.terrain(x, z), T = this.w.timber, q = T !== null && T.low.size ? T.low.get(n) : undefined; return q > t ? q : t; } // low timber floors carry the dead
    const y = this.baseY[bi] + this.floor(n) * FLOOR_H, r = this.ramp[n]; if (!r) return y;
    const fx = x + HALF - this.cx(n), fz = z + HALF - this.cz(n);
    let t = r === 1 ? 1 - fz : r === 2 ? fx : r === 3 ? fz : 1 - fx; t = t < 0 ? 0 : t > 1 ? 1 : t;
    return y + (this.w.rampStep[n] + t) * FLOOR_H / STAIR_LEN;
  }
  /** Slide a circle through the world. X, Z, ND are arrays indexed by i. Unlike world.move, tree cells are solid,
   *  and the step ends the moment a body leaves an upper storey (this.dropped). */
  move(X, Z, ND, i, dx, dz, r) {
    this.crossDir = -1; this.crossKind = 0; this.dropped = false;
    const dist = Math.sqrt(dx * dx + dz * dz); if (dist < 1e-6) return;
    const steps = Math.ceil(dist / 0.3), rr = r + WALL_T / 2, E = this.edges; dx /= steps; dz /= steps;
    let x = X[i], z = Z[i], n = ND[i];
    for (let s = 0; s < steps && !this.dropped; s++) {
      x += dx; z += dz;
      for (let it = 0; it < 2; it++) {
        const cx = this.cx(n) - HALF, cz = this.cz(n) - HALF; let fx = x - cx, fz = z - cz;
        const o0 = this.open(n, 0), o1 = this.open(n, 1), o2 = this.open(n, 2), o3 = this.open(n, 3);
        if (!o3 && fx < rr) fx = rr; if (!o1 && fx > 1 - rr) fx = 1 - rr;
        if (!o0 && fz < rr) fz = rr; if (!o2 && fz > 1 - rr) fz = 1 - rr;
        // only the nearest corner can touch us (rr < 0.5)
        const px = fx < 0.5 ? 0 : 1, pz = fz < 0.5 ? 0 : 1, a = pz ? 2 : 0, b = px ? 1 : 3;
        if ((a ? o2 : o0) && (b === 1 ? o1 : o3)) {
          const ox = fx - px, oz = fz - pz, d2 = ox * ox + oz * oz;
          if (d2 < rr * rr && d2 > 1e-10 && !(this.open(this.nbr(n, a), b) && this.open(this.nbr(n, b), a))) {
            const d = Math.sqrt(d2); fx = px + ox / d * rr; fz = pz + oz / d * rr;
          }
        }
        x = cx + fx; z = cz + fz; if (this.w.timber !== null && this.w.timber.owned.size && (E[n * 4] | E[n * 4 + 1] | E[n * 4 + 2] | E[n * 4 + 3]) !== 0 && x >= cx && x < cx + 1 && z >= cz && z < cz + 1) { HOLD.x = x; HOLD.z = z; this.w.timber.hold(n, HOLD, r); x = HOLD.x; z = HOLD.z; fx = x - cx; fz = z - cz; } // the wood stands where it stands, not on the cell border
        let dir = -1; if (fx < 0) dir = 3; else if (fx >= 1) dir = 1; else if (fz < 0) dir = 0; else if (fz >= 1) dir = 2;
        if (dir < 0) break;
        if (dir === 0 ? o0 : dir === 1 ? o1 : dir === 2 ? o2 : o3) {
          const k = E[n * 4 + dir], m = this.nbr(n, dir); this.crossDir = dir;
          if (k === EDGE.WINDOW_BROKEN || (n >= N2 && m < N2 && !this.ramp[m])) this.crossKind = EDGE.WINDOW_BROKEN;
          if (n >= N2 && m < N2 && !this.ramp[m]) { n = m; this.dropped = true; break; }
          n = m;
        } else { x = cx + (fx < rr ? rr : fx > 1 - rr ? 1 - rr : fx); z = cz + (fz < rr ? rr : fz > 1 - rr ? 1 - rr : fz); break; }
      }
      // two crossings in one substep can leave the body a hair outside its cell: pull it back in
      const cx = this.cx(n) - HALF, cz = this.cz(n) - HALF;
      if (x < cx) x = cx; else if (x > cx + 0.9999) x = cx + 0.9999; if (z < cz) z = cz; else if (z > cz + 0.9999) z = cz + 0.9999;
    }
    X[i] = x; Z[i] = z; ND[i] = n;
  }
  /** walk a straight line on the graph (no windows, no blocked cells). Returns the node reached or -1 */
  walk(n, x0, z0, x1, z1) {
    const dx = x1 - x0, dz = z1 - z0, sx = dx > 0 ? 1 : 3, sz = dz > 0 ? 2 : 0;
    const ix = dx ? Math.abs(1 / dx) : 1e9, iz = dz ? Math.abs(1 / dz) : 1e9;
    const fx = x0 + HALF - this.cx(n), fz = z0 + HALF - this.cz(n);
    let tx = (dx > 0 ? 1 - fx : fx) * ix, tz = (dz > 0 ? 1 - fz : fz) * iz;
    for (let g = 0; g < 400; g++) {
      const alongX = tx < tz; if ((alongX ? tx : tz) >= 1) return n;
      const d = alongX ? sx : sz; if (alongX) tx += ix; else tz += iz;
      if (this.edges[n * 4 + d] === EDGE.WINDOW_BROKEN || !this.open(n, d)) return -1;
      n = this.nbr(n, d);
    }
    return -1;
  }
}
export { DX, DZ };
