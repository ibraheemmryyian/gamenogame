// World = generated data + flat nav graph shared by server sim and client prediction.
// Node ids: 0..N*N-1 are ground cells (z*N+x). Storeys above ground are appended per building.
import { N, HALF, FLOOR_H, STAIR_LEN, EDGE, NF, DX, DZ, WALL_T, SILL_H, WIN_TOP, DOOR_H, WATER_Y } from './constants.js';
import { generateWorld } from './worldgen.js';
import { layoutBuilding } from './building.js';
import { baseKind } from './timber-world.js';

const PASS = new Uint8Array(16); for (const k of [EDGE.OPEN, EDGE.DOORWAY, EDGE.DOOR_OPEN, EDGE.WINDOW_BROKEN]) PASS[k] = 1;
export const passable = kind => PASS[kind] === 1;
const STEP = [-N, 1, N, -1];

export class World {
  constructor(seed) {
    const g = generateWorld(seed); Object.assign(this, g); this.seed = seed;
    this.timber = null;                     // shared/timber.js attaches itself: freeform pieces, collided with and seen as they really are
    let total = N * N;
    for (const b of this.buildings) {
      b.layout = layoutBuilding(b); b.nodeBase = total; total += (b.floors - 1) * b.w * b.d;
      b.topY = b.baseY + b.floors * FLOOR_H;
    }
    this.nodeCount = total;
    this.edges = new Uint8Array(total * 4);
    this.flags = new Uint8Array(total);
    this.ramp = new Uint8Array(total);      // rising dir + 1
    this.rampStep = new Uint8Array(total);
    this.bOf = new Int16Array(total).fill(-1); // building index
    this.links = new Map();                 // node*4+dir -> node
    this.treeAt = new Map();                // ground cell -> tree id
    for (const b of this.buildings) {
      b.layout.floors.forEach((F, f) => {
        for (let z = 0; z < b.d; z++) for (let x = 0; x < b.w; x++) {
          const i = z * b.w + x, n = this.bnode(b, f, x, z);
          this.flags[n] = F.flags[i]; this.ramp[n] = F.ramp[i]; this.rampStep[n] = F.rampStep[i]; this.bOf[n] = b.id;
          for (let q = 0; q < 4; q++) {
            const k = F.edges[i * 4 + q]; this.edges[n * 4 + q] = k;
            const nx = x + DX[q], nz = z + DZ[q];
            if (f === 0 && (nx < 0 || nz < 0 || nx >= b.w || nz >= b.d)) this.edges[(n + STEP[q]) * 4 + (q + 2) % 4] = k;
          }
        }
      });
      for (const l of b.layout.links) this.links.set(this.bnode(b, l.f, l.i % b.w, l.i / b.w | 0) * 4 + l.dir, this.bnode(b, l.f2, l.i2 % b.w, l.i2 / b.w | 0));
    }
    for (let i = 0; i < N * N; i++) if (this.surface[i] && this.bOf[i] < 0) this.flags[i] |= NF.ROAD;
    for (let z = 1; z < N - 1; z++) for (let x = 1; x < N - 1; x++) {
      const i = z * N + x; if (this.bOf[i] >= 0) continue;
      if ((x & 1) === 0 && (z & 1) === 0) {
        const h = this.cellHeight(x + 1, z + 1);
        const sl = Math.max(Math.abs(this.cellHeight(x + 3, z + 1) - h), Math.abs(this.cellHeight(x + 1, z + 3) - h)) / 2;
        const fl = h < WATER_Y - 0.9 ? NF.WATER | NF.BLOCKED : h < WATER_Y ? NF.WATER : sl > 1.5 ? NF.BLOCKED : 0;
        if (fl) for (const q of [i, i + 1, i + N, i + N + 1]) if (this.bOf[q] < 0) this.flags[q] |= fl;
      }
    }
    for (let i = 0; i < N; i++) for (const q of [i, (N - 1) * N + i, i * N, i * N + N - 1]) this.flags[q] |= NF.BLOCKED;
    for (const t of this.trees) { const c = this.groundCell(t.x, t.z); this.flags[c] |= NF.BLOCKED; this.treeAt.set(c, t.id); }
    for (const r of this.rocks) if (r.s > 1) this.flags[this.groundCell(r.x, r.z)] |= NF.BLOCKED;
    for (const p of this.props) if (p.blocks) { const c = this.groundCell(p.x, p.z); if (this.bOf[c] < 0) this.flags[c] |= NF.BLOCKED; }
    for (const l of this.landmarks) for (let j = -l.half; j <= l.half; j++) for (let i = -l.half; i <= l.half; i++) this.flags[this.groundCell(l.x + i + 0.5 - HALF, l.z + j + 0.5 - HALF)] |= NF.BLOCKED;
    for (const c of this.cars) for (let u = -1.6; u <= 1.6; u += 0.8) for (const v of [-0.5, 0.5]) {
      const n = this.groundCell(c.x + Math.sin(c.rot) * u + Math.cos(c.rot) * v, c.z + Math.cos(c.rot) * u - Math.sin(c.rot) * v);
      if (this.bOf[n] < 0) this.flags[n] |= NF.BLOCKED;
    }
    for (const f of this.fences) {
      const gate = (dir, at) => f.gates.some(g => g.dir === dir && at >= g.at && at < g.at + g.w);
      for (let x = f.x0; x < f.x1; x++) { if (!gate(0, x)) this.setEdge(f.z0 * N + x, 0, EDGE.FENCE); if (!gate(2, x)) this.setEdge((f.z1 - 1) * N + x, 2, EDGE.FENCE); }
      for (let z = f.z0; z < f.z1; z++) { if (!gate(3, z)) this.setEdge(z * N + f.x0, 3, EDGE.FENCE); if (!gate(1, z)) this.setEdge(z * N + f.x1 - 1, 1, EDGE.FENCE); }
    }
  }
  // --- node helpers
  bnode(b, f, x, z) { return f === 0 ? (b.z + z) * N + b.x + x : b.nodeBase + (f - 1) * b.w * b.d + z * b.w + x; }
  groundCell(x, z) { const cx = Math.min(N - 1, Math.max(0, Math.floor(x + HALF))), cz = Math.min(N - 1, Math.max(0, Math.floor(z + HALF))); return cz * N + cx; }
  floorOf(n) { if (n < N * N) return 0; const b = this.buildings[this.bOf[n]]; return 1 + Math.floor((n - b.nodeBase) / (b.w * b.d)); }
  cellX(n) { if (n < N * N) return n % N; const b = this.buildings[this.bOf[n]]; return b.x + (n - b.nodeBase) % (b.w * b.d) % b.w; }
  cellZ(n) { if (n < N * N) return n / N | 0; const b = this.buildings[this.bOf[n]]; return b.z + ((n - b.nodeBase) % (b.w * b.d) / b.w | 0); }
  worldX(n) { return this.cellX(n) + 0.5 - HALF; }
  worldZ(n) { return this.cellZ(n) + 0.5 - HALF; }
  heightAt(x, z) { return this.cellHeight(x + HALF, z + HALF); }
  /** ground height inside node n at world x,z (handles floors and ramps) */
  nodeY(n, x, z) {
    const bi = this.bOf[n]; if (bi < 0) return this.heightAt(x, z);
    const b = this.buildings[bi], y = b.baseY + this.floorOf(n) * FLOOR_H, r = this.ramp[n];
    if (!r) return y;
    const fx = x + HALF - this.cellX(n), fz = z + HALF - this.cellZ(n), d = r - 1;
    let t = d === 0 ? 1 - fz : d === 1 ? fx : d === 2 ? fz : 1 - fx; t = t < 0 ? 0 : t > 1 ? 1 : t;
    return y + (this.rampStep[n] + t) * FLOOR_H / STAIR_LEN;
  }
  /** what feet at height y stand on: the floor, or timber no more than a step above them */
  groundAt(n, x, z, y) { const g = this.nodeY(n, x, z); return this.timber === null ? g : Math.max(g, this.timber.surface(x, z, Math.max(y, g) + 0.46)); }
  /** node whose floor supports feet at height y */
  nodeAt(x, z, y = -1e9) {
    const c = this.groundCell(x, z), bi = this.bOf[c]; if (bi < 0) return c;
    const b = this.buildings[bi]; let f = Math.max(0, Math.min(b.floors - 1, Math.floor((y - b.baseY + 0.9) / FLOOR_H)));
    const lx = c % N - b.x, lz = (c / N | 0) - b.z; let n = this.bnode(b, f, lx, lz);
    while (f > 0 && (this.flags[n] & NF.HOLE)) n = this.bnode(b, --f, lx, lz);
    return n;
  }
  /** adjacent node ignoring edges. Leaving an upper storey lands on the ground cell outside (a drop). -1 = none */
  neighbor(n, dir) {
    const l = this.links.get(n * 4 + dir); if (l !== undefined && (this.ramp[n] || n >= N * N)) return l;
    const x = this.cellX(n) + DX[dir], z = this.cellZ(n) + DZ[dir];
    if (x < 0 || z < 0 || x >= N || z >= N) return -1;
    if (n < N * N) return z * N + x;
    const b = this.buildings[this.bOf[n]];
    if (x >= b.x && z >= b.z && x < b.x + b.w && z < b.z + b.d) return n + (DX[dir] + DZ[dir] * b.w);
    return z * N + x;
  }
  edge(n, dir) { return this.edges[n * 4 + dir]; }
  /** set both sides of an edge (upper-storey exterior edges have only one side) */
  setEdge(n, dir, kind) {
    this.edges[n * 4 + dir] = kind;
    if (this.links.has(n * 4 + dir)) return;
    const m = this.neighbor(n, dir);
    if (m >= 0 && !(n >= N * N && m < N * N)) this.edges[m * 4 + (dir + 2) % 4] = kind;
  }
  canPass(n, dir) { if (!PASS[this.edges[n * 4 + dir]]) return false; const m = this.neighbor(n, dir); return m >= 0 && !(this.flags[m] & NF.BLOCKED); }
  fellTree(id) { const t = this.trees[id]; if (!t || t.felled) return false; t.felled = true; const c = this.groundCell(t.x, t.z); this.treeAt.delete(c); this.flags[c] &= ~NF.BLOCKED; return true; }

  /** Move a circle with sliding. e = {x,z,node}; mutates x,z,node. Vertical motion is the caller's job:
   *  compare e.y with nodeY(e.node,...) (after stepping through an upper window node is the ground outside). */
  move(e, dx, dz, r = 0.32) {
    const dist = Math.hypot(dx, dz), steps = Math.max(1, Math.ceil(dist / 0.3));
    for (let s = 0; s < steps; s++) { e.x += dx / steps; e.z += dz / steps; if (this.timber !== null && e.y !== undefined && !e.vault) this.timber.push(e, r, e.y, e.kind !== undefined); this._resolve(e, r); }
    return e;
  }
  _resolve(e, r) {
    const rr = r + WALL_T / 2;
    for (let it = 0; it < 2; it++) {
      const cx = this.cellX(e.node) - HALF, cz = this.cellZ(e.node) - HALF;
      let fx = e.x - cx, fz = e.z - cz;
      const n = e.node, open = [this._open(n, 0), this._open(n, 1), this._open(n, 2), this._open(n, 3)];
      if (!open[3] && fx < rr) fx = rr; if (!open[1] && fx > 1 - rr) fx = 1 - rr;
      if (!open[0] && fz < rr) fz = rr; if (!open[2] && fz > 1 - rr) fz = 1 - rr;
      // wall ends poking into this cell's corners
      for (const [a, b, px, pz] of [[0, 3, 0, 0], [0, 1, 1, 0], [2, 3, 0, 1], [2, 1, 1, 1]]) {
        if (!open[a] || !open[b]) continue;
        const na = this.neighbor(n, a), nb = this.neighbor(n, b);
        if (this._open(na, b) && this._open(nb, a)) continue;
        const ox = fx - px, oz = fz - pz, d = Math.hypot(ox, oz);
        if (d < rr && d > 1e-5) { fx = px + ox / d * rr; fz = pz + oz / d * rr; }
      }
      // trees are round
      if (n < N * N) for (let j = -1; j <= 1; j++) for (let i = -1; i <= 1; i++) {
        const t = this.treeAt.get(n + j * N + i); if (t === undefined) continue;
        const T = this.trees[t], ox = cx + fx - T.x, oz = cz + fz - T.z, d = Math.hypot(ox, oz), R = r + 0.28 * T.s;
        if (d < R && d > 1e-5) { fx += ox / d * (R - d); fz += oz / d * (R - d); }
      }
      e.x = cx + fx; e.z = cz + fz;
      let dir = -1;
      if (fx < 0) dir = 3; else if (fx >= 1) dir = 1; else if (fz < 0) dir = 0; else if (fz >= 1) dir = 2;
      if (dir < 0) return;
      if (open[dir]) e.node = this.neighbor(n, dir);
      else { e.x = cx + Math.min(1 - rr, Math.max(rr, fx)); e.z = cz + Math.min(1 - rr, Math.max(rr, fz)); return; }
    }
  }
  _open(n, dir) {
    if (n < 0) return false; if (this.timber !== null && this.timber.owns(n, dir)) { if (!PASS[baseKind(this, n, dir)]) return false; } else if (!PASS[this.edges[n * 4 + dir]]) return false; // timber stops bodies by its real shape, not by cells; a shut door behind it is still shut
    const m = this.neighbor(n, dir); if (m < 0) return false;
    return !(this.flags[m] & NF.BLOCKED) || (m < N * N && this.treeAt.has(m)); // trees use round collision
  }
  // node containing a point in mid-air; -1 = open air above roofs
  _nodeAtAir(cx, cz, y) {
    if (cx < 0 || cz < 0 || cx >= N || cz >= N) return -2;
    const c = cz * N + cx, bi = this.bOf[c]; if (bi < 0) return c;
    const b = this.buildings[bi], f = Math.floor((y - b.baseY) / FLOOR_H);
    return f >= b.floors ? -1 : this.bnode(b, Math.max(0, f), cx - b.x, cz - b.z);
  }
  _seeEdge(n, dir, y) {
    const k = baseKind(this, n, dir); // timber is seen by its real shape (raycast), what the map has behind it by its own
    if (k === EDGE.OPEN || k === EDGE.RAIL) return true;
    const h = y - (this.bOf[n] < 0 ? this.heightAt(this.worldX(n), this.worldZ(n)) : this.buildings[this.bOf[n]].baseY + this.floorOf(n) * FLOOR_H);
    if (k === EDGE.WINDOW || k === EDGE.WINDOW_BROKEN) return h > SILL_H && h < WIN_TOP;
    if (k === EDGE.DOORWAY || k === EDGE.DOOR_OPEN) return h < DOOR_H;
    if (k === EDGE.FENCE || k === EDGE.STRUCT) return h > 2.6;
    return false;
  }
  /** 3D line test against walls, floors and terrain. Returns fraction travelled in [0,1]; 1 = clear. */
  raycast(x0, y0, z0, x1, y1, z1) { const f = this._raycast(x0, y0, z0, x1, y1, z1), h = this.timber !== null ? this.timber.hit(x0, y0, z0, x1, y1, z1) : null; return h !== null && h.f < f ? h.f : f; }
  _raycast(x0, y0, z0, x1, y1, z1) {
    const dx = x1 - x0, dz = z1 - z0, dy = y1 - y0;
    let cx = Math.floor(x0 + HALF), cz = Math.floor(z0 + HALF);
    const sx = Math.sign(dx), sz = Math.sign(dz), ix = dx ? Math.abs(1 / dx) : Infinity, iz = dz ? Math.abs(1 / dz) : Infinity;
    let tx = dx ? (sx > 0 ? cx + 1 - (x0 + HALF) : x0 + HALF - cx) * ix : Infinity, tz = dz ? (sz > 0 ? cz + 1 - (z0 + HALF) : z0 + HALF - cz) * iz : Infinity;
    let cur = this._nodeAtAir(cx, cz, y0), last = 0;
    for (let g = 0; g < 4000; g++) {
      const t = Math.min(tx, tz), y = y0 + dy * Math.min(1, t);
      // floors crossed while staying inside this column
      if (cur >= 0 && this.bOf[cur] >= 0) {
        const n2 = this._nodeAtAir(cx, cz, y);
        if (n2 !== cur) {
          const upper = n2 === -1 ? -1 : Math.max(cur, n2);
          if (upper === -1 || !(this.flags[upper] & NF.HOLE)) return (last + Math.min(1, t)) / 2;
          cur = n2;
        }
      } else if (cur >= 0) { const m = Math.min(1, t); if (y < this.heightAt(x0 + dx * m, z0 + dz * m) - 0.05) return m; }
      else if (cur === -1) { const n2 = this._nodeAtAir(cx, cz, y); if (n2 >= 0) return Math.min(1, t); }
      if (t >= 1) return 1;
      const dir = tx < tz ? (sx > 0 ? 1 : 3) : (sz > 0 ? 2 : 0);
      cx += DX[dir]; cz += DZ[dir]; if (tx < tz) tx += ix; else tz += iz;
      const nx = this._nodeAtAir(cx, cz, y); if (nx === -2) return t;
      if (cur >= 0 && this.bOf[cur] >= 0) { if (!this._seeEdge(cur, dir, y)) return t; }
      else if (nx >= 0 && this.bOf[nx] >= 0) { if (!this._seeEdge(nx, (dir + 2) % 4, y)) return t; }
      else if (cur >= 0 && !this._seeEdge(cur, dir, y)) return t;
      cur = nx; last = t;
    }
    return 1;
  }
}
