// Flow fields. A field is "cost in metres to the target" per node, solved outward from the target with a
// bucketed fast-marching front, so open ground gets smooth straight-line gradients, not Manhattan staircases.
// The solver is resumable: the owner spends a number of pops per tick, zombies keep using the old field meanwhile.
import { N, HALF, EDGE, NF } from '../../shared/constants.js';
import { N2, STEP } from './nav.js';

const SQ = Math.sqrt, PER = 2; // buckets per metre of cost
export const MAX_COST = 460;
export const COST = { window: 4, broken: 1.5, dropFloor: 2, door: 5, fence: 140, structCell: 16 };

/** finished field: a ground window plus, optionally, the upper storeys of one building */
export class Field {
  constructor() { this.x0 = 0; this.z0 = 0; this.w = 0; this.d = 0; this.g = new Float32Array(0); this.b = -1; this.base = 0; this.u = new Float32Array(0); this.ready = false; this.barrier = false; this.time = 0; }
  get(n) {
    if (n < N2) {
      const x = n % N - this.x0, z = ((n / N) | 0) - this.z0;
      return x >= 0 && z >= 0 && x < this.w && z < this.d ? this.g[z * this.w + x] : Infinity;
    }
    const q = n - this.base; return this.b >= 0 && q >= 0 && q < this.u.length ? this.u[q] : Infinity;
  }
}

export class Solver {
  /** occ: Uint8Array bodies per node (crowded cells cost more, so hordes spread over many openings) */
  constructor(nav, occ) {
    this.nav = nav; this.occ = occ; const T = nav.w.nodeCount;
    this.dist = new Float32Array(T).fill(-1); // -1 = outside the region being solved
    this.closed = new Uint8Array(T);
    this.head = new Int32Array(MAX_COST * PER + 2).fill(-1);
    this.eN = new Int32Array(1 << 17); this.eX = new Int32Array(1 << 17); this.free = -1; this.used = 0; this.live = 0; this.cur = 0;
    this.busy = false; this.pops = 0; this.kc = new Float32Array(16);
  }
  /** o: {x0,z0,x1,z1 ground rect in cells, b building whose upper storeys take part or -1, seeds [node,cost,...],
   *      fence, structCost, doorCost, fenceCost: (node,dir)->metres} */
  start(o) {
    const { nav, dist, closed } = this; this.busy = true; this.barrier = false;
    this.x0 = Math.max(0, o.x0); this.z0 = Math.max(0, o.z0); this.x1 = Math.min(N, o.x1); this.z1 = Math.min(N, o.z1);
    for (let z = this.z0; z < this.z1; z++) { const a = z * N + this.x0, e = z * N + this.x1; dist.fill(Infinity, a, e); closed.fill(0, a, e); }
    this.b = o.b; const B = o.b >= 0 ? nav.w.buildings[o.b] : null; this.B = B;
    this.uA = B ? B.nodeBase : 0; this.uE = B ? B.nodeBase + (B.floors - 1) * B.w * B.d : 0;
    if (B) { dist.fill(Infinity, this.uA, this.uE); closed.fill(0, this.uA, this.uE); }
    this.structCost = o.structCost; this.doorCost = o.doorCost; this.fenceCost = o.fenceCost;
    const k = this.kc; k.fill(-1); k[EDGE.OPEN] = k[EDGE.DOORWAY] = k[EDGE.DOOR_OPEN] = 0;
    k[EDGE.WINDOW] = COST.window; k[EDGE.WINDOW_BROKEN] = COST.broken; k[EDGE.DOOR] = COST.door; k[EDGE.FENCE] = COST.fence;
    k[EDGE.STRUCT] = 40;
    this.head.fill(-1); this.free = -1; this.used = 0; this.live = 0; this.cur = 0;
    for (let i = 0; i < o.seeds.length; i += 2) this.put(o.seeds[i], o.seeds[i + 1]);
  }
  put(n, v) {
    if (!(v < this.dist[n]) || v >= MAX_COST) return; // also rejects -1 (outside)
    this.dist[n] = v; let e = this.free;
    if (e >= 0) this.free = this.eX[e];
    else {
      if (this.used === this.eN.length) { const a = new Int32Array(this.used * 2), c = new Int32Array(this.used * 2); a.set(this.eN); c.set(this.eX); this.eN = a; this.eX = c; }
      e = this.used++;
    }
    const q = Math.max(this.cur, (v * PER) | 0); this.eN[e] = n; this.eX[e] = this.head[q]; this.head[q] = e; this.live++;
  }
  /** returns true once the front is exhausted */
  run(maxPops) {
    const { nav, dist, closed, head, occ, kc } = this, { edges, flags, bOf, ramp } = nav; let left = maxPops;
    while (this.live > 0) {
      const e = head[this.cur]; if (e < 0) { this.cur++; continue; }
      if (left-- <= 0) { this.pops += maxPops; return false; }
      const n = this.eN[e]; head[this.cur] = this.eX[e]; this.eX[e] = this.free; this.free = e; this.live--;
      if (closed[n]) continue; closed[n] = 1;
      let dn = dist[n]; const upper = n >= N2;
      if ((flags[n] & 1) && dn > 0 && !nav.solid(n)) dn += COST.structCell; // someone's construction stands here: must be smashed
      for (let d = 0; d < 4; d++) {
        const m = nav.nbr(n, d); if (m < 0 || dist[m] === -1 || closed[m]) continue;
        if ((flags[m] & 1) && nav.solid(m)) continue;
        if (upper && m < N2 && ramp[m] === 0) continue; // nobody climbs in from the street to an upper floor
        const o = (d + 2) & 3; if (ramp[m] && nav.nbr(m, o) !== n) continue; // the top of a flight leads upstairs, not to the cell behind it
        const k = edges[m * 4 + o]; let ec = kc[k]; if (ec < 0) continue;
        if (k === EDGE.STRUCT) { ec = this.structCost ? this.structCost(m, o) : ec; this.barrier = true; } else if (k === EDGE.FENCE) { if (this.fenceCost) ec = this.fenceCost(m, o); this.barrier = true; }
        else if (k === EDGE.DOOR && this.doorCost) ec = this.doorCost(m, o);
        const fl = flags[m], c = 1 + occ[m] * 0.22 + (fl & NF.HAZARD ? 4 : 0) + (fl & NF.WATER ? 2 : 0), a = dn + ec; let v = a + c;
        if (k === EDGE.OPEN) { // two-sided upwind update when a perpendicular neighbour is known too
          let b = Infinity;
          for (let p = (d + 1) & 3, t = 0; t < 2; t++, p = (p + 2) & 3) if (edges[m * 4 + p] === EDGE.OPEN) { const q = nav.nbr(m, p); if (q >= 0 && dist[q] >= 0 && dist[q] < b) b = dist[q]; }
          const df = a - b; if (df < c && df > -c) { const t = (a + b + SQ(2 * c * c - df * df)) / 2; if (t < v) v = t; }
        }
        if (v < dist[m]) this.put(m, v);
      }
      // outside cell next to our building: every storey above can drop onto it through its windows
      if (!upper && this.B && bOf[n] < 0) for (let d = 0; d < 4; d++) {
        const g = n + STEP[d]; if (g < 0 || g >= N2 || bOf[g] !== this.b) continue;
        const B = this.B, li = (((g / N) | 0) - B.z) * B.w + g % N - B.x, o = (d + 2) & 3;
        for (let f = 1; f < B.floors; f++) {
          const m = B.nodeBase + (f - 1) * B.w * B.d + li; if (closed[m] || (flags[m] & 1)) continue;
          const k = edges[m * 4 + o]; let ec = kc[k]; if (ec < 0 || k === EDGE.FENCE) continue;
          if (k === EDGE.STRUCT && this.structCost) ec = this.structCost(m, o);
          this.put(m, dn + ec + f * COST.dropFloor + 1 + occ[m] * 0.22);
        }
      }
    }
    this.pops += maxPops - left; return true;
  }
  /** copy the solution out and release the region */
  finish(F, time) {
    const { dist } = this, w = this.x1 - this.x0, d = this.z1 - this.z0;
    if (F.g.length !== w * d) F.g = new Float32Array(w * d);
    for (let z = 0; z < d; z++) { const a = (this.z0 + z) * N + this.x0; F.g.set(dist.subarray(a, a + w), z * w); dist.fill(-1, a, a + w); }
    F.x0 = this.x0; F.z0 = this.z0; F.w = w; F.d = d; F.b = this.b; F.base = this.uA; const ul = this.uE - this.uA;
    if (F.u.length !== ul) F.u = new Float32Array(ul);
    if (ul) { F.u.set(dist.subarray(this.uA, this.uE)); dist.fill(-1, this.uA, this.uE); }
    F.ready = true; F.barrier = this.barrier; F.time = time; this.busy = false;
  }
}

// ---- coarse guidance beyond field range: 6 m cells over the whole map, roads cheap, buildings and water dear
export const CG = 6, CN = Math.ceil(N / CG), CR = 50;
export class Coarse {
  constructor(nav) {
    const { flags, bOf } = nav, bad = new Uint16Array(CN * CN), blg = new Uint16Array(CN * CN), road = new Uint16Array(CN * CN);
    for (let z = 0; z < N; z++) for (let x = 0; x < N; x++) {
      const n = z * N + x, c = ((z / CG) | 0) * CN + ((x / CG) | 0); if (bOf[n] >= 0) blg[c]++; else if (flags[n] & 1) bad[c]++; if (flags[n] & NF.ROAD) road[c]++;
    }
    this.cost = new Float32Array(CN * CN); const A = CG * CG;
    for (let c = 0; c < CN * CN; c++) { const f = bad[c] / A, b = blg[c] / A; this.cost[c] = (road[c] > A / 2 ? 0.75 : 1) + f * 5 + (f > 0.6 ? 40 : 0) + b * 24; }
    this.heapK = new Float32Array(1 << 16); this.heapV = new Int32Array(1 << 16); this.n = 0; this.tmp = new Float32Array(CN * CN).fill(Infinity);
  }
  push(k, v) { const K = this.heapK, V = this.heapV; let i = this.n++; while (i > 0) { const p = (i - 1) >> 1; if (K[p] <= k) break; K[i] = K[p]; V[i] = V[p]; i = p; } K[i] = k; V[i] = v; }
  pop() {
    const K = this.heapK, V = this.heapV, r = V[0], k = K[--this.n], v = V[this.n]; let i = 0;
    for (;;) { let c = i * 2 + 1; if (c >= this.n) break; if (c + 1 < this.n && K[c + 1] < K[c]) c++; if (K[c] >= k) break; K[i] = K[c]; V[i] = V[c]; i = c; }
    K[i] = k; V[i] = v; return r;
  }
  /** Dijkstra around world x,z into a {x0,z0,w,g} window */
  solve(x, z) {
    const tx = Math.min(CN - 1, Math.max(0, ((x + HALF) / CG) | 0)), tz = Math.min(CN - 1, Math.max(0, ((z + HALF) / CG) | 0));
    const x0 = Math.max(0, tx - CR), x1 = Math.min(CN, tx + CR), z0 = Math.max(0, tz - CR), z1 = Math.min(CN, tz + CR), w = x1 - x0, D = this.tmp, C = this.cost;
    this.n = 0; D[tz * CN + tx] = 0; this.push(0, tz * CN + tx);
    while (this.n) {
      const k = this.heapK[0], c = this.pop(); if (k > D[c]) continue; const cx = c % CN, cz = (c / CN) | 0;
      for (let j = -1; j <= 1; j++) for (let i = -1; i <= 1; i++) {
        const nx = cx + i, nz = cz + j; if ((!i && !j) || nx < x0 || nz < z0 || nx >= x1 || nz >= z1) continue;
        const m = nz * CN + nx, v = k + (i && j ? 1.414 : 1) * (C[m] + C[c]) / 2; if (v < D[m] - 1e-4 && this.n < 65535) { D[m] = v; this.push(v, m); }
      }
    }
    const g = new Float32Array(w * (z1 - z0));
    for (let q = z0; q < z1; q++) { g.set(D.subarray(q * CN + x0, q * CN + x1), (q - z0) * w); D.fill(Infinity, q * CN + x0, q * CN + x1); }
    return { x0, z0, w, d: z1 - z0, g, sx: x, sz: z };
  }
  /** writes the heading at x,z into out[0..1]; false outside the window */
  dir(F, x, z, out) {
    const cx = ((x + HALF) / CG | 0) - F.x0, cz = ((z + HALF) / CG | 0) - F.z0; if (cx < 0 || cz < 0 || cx >= F.w || cz >= F.d) return false;
    let best = F.g[cz * F.w + cx], bx = -1, bz = -1; if (best === 0) return false;
    for (let j = -1; j <= 1; j++) for (let i = -1; i <= 1; i++) {
      const nx = cx + i, nz = cz + j; if (nx < 0 || nz < 0 || nx >= F.w || nz >= F.d) continue;
      const v = F.g[nz * F.w + nx]; if (v < best) { best = v; bx = nx; bz = nz; }
    }
    if (bx < 0) return false;
    const dx = (F.x0 + bx + 0.5) * CG - HALF - x, dz = (F.z0 + bz + 0.5) * CG - HALF - z, l = Math.hypot(dx, dz) || 1; out[0] = dx / l; out[1] = dz / l; return true;
  }
}
