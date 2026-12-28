// How sound gets about. In the open it carries as a plain radius. The moment a building is involved it has to find its way: through
// doorways and windows, round corners, up stairwells, and at a price through shut doors, walls and floors. Loud sounds (shots, alarms)
// lose far less to a wall than a moan or a falling crate does.
//
// Every listener gets { len, T }: the metres the sound travelled and the share of its reach that got through. A sound of radius r
// is heard when len < r * T. unreal/Source/Z1/Audio/Rules/Z1Acoustics.cpp is the same thing in C++, checked against this file.
import { EDGE, NF, FLOOR_H, HALF, DX, DZ } from './constants.js';

/** share of the reach that survives each kind of edge, by EDGE: open, wall, doorway, shut door, open door, window, broken window, rail, built wall, fence */
export const THROUGH = [1, 0.45, 0.95, 0.6, 0.95, 0.7, 0.92, 1, 0.55, 0.85];
export const SLAB = 0.45, STAIRWELL = 0.9;
/** from this radius up a sound goes through buildings as a whole: no need to trace its way, it gets everywhere */
export const BOOMING = 90;
const BOOM_WALLS = 0.75, BOOM_FLOOR = 0.92;
/** 1 for quiet sounds (walls count in full), down to a quarter for loud ones */
export const softness = r => Math.min(1, Math.max(0.25, 40 / r));

/** best-first flood through one building. Highest margin (reach left) goes first */
class Heap {
  constructor() { this.m = []; this.i = []; }
  push(m, i) { const M = this.m, I = this.i; let k = M.length; M.push(m); I.push(i); while (k > 0) { const p = (k - 1) >> 1; if (M[p] >= m) break; M[k] = M[p]; I[k] = I[p]; k = p; } M[k] = m; I[k] = i; }
  pop() {
    const M = this.m, I = this.i, top = I[0], m = M.pop(), i = I.pop(), n = M.length; if (!n) return top;
    let k = 0; for (;;) { let c = k * 2 + 1; if (c >= n) break; if (c + 1 < n && M[c + 1] > M[c]) c++; if (M[c] <= m) break; M[k] = M[c]; I[k] = I[c]; k = c; }
    M[k] = m; I[k] = i; return top;
  }
}

/**
 * Spread a sound of reach r through building b from seeds [{ i, len, T }] (i = storey * w * d + z * w + x).
 * Returns per-cell margin, len, T, the cell each was reached from, and the ways out of the building.
 */
export function flood(world, b, r, seeds) {
  const B = world.buildings[b], W = B.w, D = B.d, A = W * D, size = A * B.floors, soft = softness(r);
  const margin = new Float64Array(size), len = new Float64Array(size), T = new Float64Array(size), from = new Int32Array(size).fill(-1), heap = new Heap(), done = new Uint8Array(size), exits = new Map();
  const through = k => (THROUGH[k] ?? 1) ** soft, slab = SLAB ** soft, well = STAIRWELL ** soft;
  const offer = (j, l, t, p) => { const m = r * t - l; if (m > margin[j]) { margin[j] = m; len[j] = l; T[j] = t; from[j] = p; heap.push(m, j); } };
  for (const s of seeds) offer(s.i, s.len, s.T, -1);
  while (heap.m.length) {
    const i = heap.pop(); if (done[i]) continue; done[i] = 1;
    const f = i / A | 0, c = i - f * A, x = c % W, z = c / W | 0, n = world.bnode(B, f, x, z), l = len[i], t = T[i];
    for (let d = 0; d < 4; d++) {
      const nx = x + DX[d], nz = z + DZ[d], k = through(world.edges[n * 4 + d]);
      if (nx >= 0 && nz >= 0 && nx < W && nz < D) { offer(f * A + nz * W + nx, l + 1, t * k, i); continue; }
      const out = { x: B.x + x + 0.5 - HALF + DX[d] * 0.6, y: B.baseY + f * FLOOR_H + 1.2, z: B.z + z + 0.5 - HALF + DZ[d] * 0.6, len: l + 0.6, T: t * k, cell: i };
      const m = r * out.T - out.len; if (m <= 0) continue;
      const key = `${f},${x >> 2},${z >> 2},${d}`, was = exits.get(key); if (!was || m > r * was.T - was.len) exits.set(key, out); // one way out per few metres of wall is plenty
    }
    if (f + 1 < B.floors) { const up = world.bnode(B, f + 1, x, z); offer(i + A, l + FLOOR_H, t * (world.flags[up] & NF.HOLE ? well : slab), i); }
    if (f > 0) offer(i - A, l + FLOOR_H, t * (world.flags[n] & NF.HOLE ? well : slab), i);
  }
  return { margin, len, T, from, exits: [...exits.values()] };
}

/** ways into building b from points outside it: every stretch of its outer wall, fed by whichever point reaches it best */
function seedsFrom(world, b, r, points) {
  const B = world.buildings[b], W = B.w, D = B.d, A = W * D, soft = softness(r), seeds = [];
  for (let f = 0; f < B.floors; f++) {
    const y = B.baseY + f * FLOOR_H + 1.2, near = points.filter(p => Math.abs(p.y - y) < r); if (!near.length) continue;
    for (let z = 0; z < D; z++) for (let x = 0; x < W; x += z === 0 || z === D - 1 || W === 1 ? 1 : W - 1) {
      for (let d = 0; d < 4; d++) {
        const nx = x + DX[d], nz = z + DZ[d]; if (nx >= 0 && nz >= 0 && nx < W && nz < D) continue;
        const k = (THROUGH[world.edges[world.bnode(B, f, x, z) * 4 + d]] ?? 1) ** soft, wx = B.x + x + 0.5 - HALF, wz = B.z + z + 0.5 - HALF;
        let best = 0, len = 0, T = 0;
        for (const p of near) { const l = p.len + Math.hypot(p.x - wx, p.y - y, p.z - wz), m = r * p.T * k - l; if (m > best) { best = m; len = l; T = p.T * k; } }
        if (best > 0) seeds.push({ i: f * A + z * W + x, len, T });
      }
    }
  }
  return seeds;
}

const cellOf = (world, b, n) => { const B = world.buildings[b]; return world.floorOf(n) * B.w * B.d + (world.cellZ(n) - B.z) * B.w + (world.cellX(n) - B.x); };

/**
 * One sound, then as many listeners as you like. reach = the most any listener could need (its radius times the keenest ear).
 * Returns hear(x, y, z, node) -> { len, T } or null when nothing arrives. The object is reused: read it before the next call.
 */
export function soundAt(world, sx, sy, sz, snode, r, reach = r) {
  const sb = world.bOf[snode], sf = world.floorOf(snode), booming = r >= BOOMING, out = { len: 0, T: 1 }, inside = new Map();
  let home = null, points = [{ x: sx, y: sy, z: sz, len: 0, T: 1 }];
  if (sb >= 0 && !booming) { home = flood(world, sb, reach, [{ i: cellOf(world, sb, snode), len: 0, T: 1 }]); points = home.exits; }
  const give = (len, T) => { out.len = len; out.T = T; return out; };
  return (x, y, z, node) => {
    const b = world.bOf[node];
    if (booming || (sb < 0 && b < 0)) {
      const len = Math.hypot(x - sx, y - sy, z - sz); if (sb < 0 && b < 0) return give(len, 1);
      if (b === sb) return give(len, BOOM_FLOOR ** Math.abs(world.floorOf(node) - sf));
      return give(len, sb >= 0 && b >= 0 ? BOOM_WALLS * BOOM_WALLS : BOOM_WALLS);
    }
    if (b >= 0) {
      let F = home; if (b !== sb) { F = inside.get(b); if (F === undefined) { const seeds = seedsFrom(world, b, reach, points); inside.set(b, F = seeds.length ? flood(world, b, reach, seeds) : null); } }
      if (!F) return null; const i = cellOf(world, b, node); return F.margin[i] > 0 ? give(F.len[i], F.T[i]) : null;
    }
    let best = -Infinity, len = 0, T = 0; // out in the open: by whichever way out serves best
    for (const p of points) { const l = p.len + Math.hypot(x - p.x, y - p.y, z - p.z), m = reach * p.T - l; if (m > best) { best = m; len = l; T = p.T; } }
    return best > 0 ? give(len, T) : null;
  };
}
