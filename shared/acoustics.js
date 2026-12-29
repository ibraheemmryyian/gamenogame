// How sound gets about, in three pitch bands: low (about 125 Hz), middle (1 kHz) and high (4 kHz). Every noise has its own mix of
// the three, and everything in the way takes more from the high than the low: a helicopter or a shot's thump comes through a wall,
// breaking glass mostly does not, and what does arrive is dull.
//
//   indoors       a best-first search through the building, round corners, through doorways and windows, up stairwells
//   out of doors  a straight line, unless a building stands in it: then the sound bends round its corners and loses strength by
//                 Maekawa's barrier formula, the high band most
//
// Every listener gets { len, T, clear }: the metres the sound travelled, the share of its reach that got through (the three bands
// weighed by the noise's mix) and how much of its edge is left (high against low: 1 = crisp, 0 = a dull thud).
// A sound of radius r is heard when len < r * T.
// unreal/Source/Z1/Audio/Rules/Z1Acoustics.cpp is the same thing in C++, checked against this file.
import { N, NF, EDGE, FLOOR_H, HALF, DX, DZ } from './constants.js';

/** share of each noise's strength in the [low, middle, high] bands. Anything unlisted is DEFAULT_MIX */
export const MIX = {
  explosion: [0.7, 0.25, 0.05], helicopter: [0.75, 0.2, 0.05], tree_fall: [0.6, 0.3, 0.1], generator: [0.6, 0.3, 0.1], body_fall: [0.65, 0.25, 0.1], door_bash: [0.55, 0.35, 0.1], land: [0.55, 0.3, 0.15],
  pistol: [0.45, 0.35, 0.2], rifle: [0.45, 0.35, 0.2], shotgun: [0.55, 0.3, 0.15], pistol_suppressed: [0.3, 0.45, 0.25], rifle_suppressed: [0.3, 0.45, 0.25],
  moan: [0.4, 0.5, 0.1], herd: [0.5, 0.4, 0.1], scream: [0.1, 0.55, 0.35], glass: [0.05, 0.3, 0.65], tin_alarm: [0.05, 0.4, 0.55], car_alarm: [0.1, 0.55, 0.35], siren: [0.15, 0.6, 0.25],
  radio: [0.2, 0.6, 0.2], noisemaker: [0.05, 0.4, 0.55], sawmill: [0.2, 0.45, 0.35], chop: [0.3, 0.45, 0.25], hammer: [0.2, 0.45, 0.35], crate_pry: [0.2, 0.45, 0.35],
};
export const DEFAULT_MIX = [0.35, 0.4, 0.25];
/** share of the reach each band keeps through one of these, by EDGE: open, wall, doorway, shut door, open door, window, broken window, rail, built wall, fence */
export const THROUGH = [
  [1, 1, 1], [0.65, 0.42, 0.22], [0.98, 0.95, 0.92], [0.78, 0.58, 0.4], [0.98, 0.95, 0.92],
  [0.85, 0.68, 0.52], [0.96, 0.92, 0.88], [1, 1, 1], [0.72, 0.52, 0.34], [0.95, 0.85, 0.72],
];
export const SLAB = [0.62, 0.42, 0.24], STAIRWELL = [0.95, 0.9, 0.82];
/** from this radius up a sound is not traced through buildings: it gets everywhere, losing a fixed share per shell and storey */
export const BOOMING = 90;
const BOOM_WALLS = [0.9, 0.72, 0.55], BOOM_FLOOR = [0.96, 0.92, 0.86];
// bending round a building. Wavelengths of the three bands, metres. Streets bounce sound into the shadow, so only half the
// textbook loss (in decibels) is applied; a booming sound never loses more than BOOM_SHADOW of its reach to one building
const WAVE = [2.72, 0.34, 0.086], BOOM_SHADOW = 0.6, GRID = 64;
const WALL_TOP = 2.6, WALLS_COUNT = 2; // a fence or a built wall out in the open: this high, and past the second the sound goes over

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
 * Spread a sound of reach r and mix through building b from seeds [{ i, len, lo, mid, hi }] (i = storey * w * d + z * w + x).
 * Returns per-cell margin, len, the three bands, the cell each was reached from, and the ways out of the building.
 */
export function flood(world, b, r, mix, seeds) {
  const B = world.buildings[b], W = B.w, D = B.d, A = W * D, size = A * B.floors, [a, m2, c2] = mix;
  const margin = new Float64Array(size), len = new Float64Array(size), lo = new Float64Array(size), mid = new Float64Array(size), hi = new Float64Array(size), from = new Int32Array(size).fill(-1), heap = new Heap(), done = new Uint8Array(size), exits = new Map();
  const offer = (j, l, p, q, s, prev) => { const m = r * (a * p + m2 * q + c2 * s) - l; if (m > margin[j]) { margin[j] = m; len[j] = l; lo[j] = p; mid[j] = q; hi[j] = s; from[j] = prev; heap.push(m, j); } };
  for (const s of seeds) offer(s.i, s.len, s.lo, s.mid, s.hi, -1);
  while (heap.m.length) {
    const i = heap.pop(); if (done[i]) continue; done[i] = 1;
    const f = i / A | 0, c = i - f * A, x = c % W, z = c / W | 0, n = world.bnode(B, f, x, z), l = len[i], p = lo[i], q = mid[i], s = hi[i];
    for (let d = 0; d < 4; d++) {
      const nx = x + DX[d], nz = z + DZ[d], k = THROUGH[world.edges[n * 4 + d]] ?? THROUGH[0];
      if (nx >= 0 && nz >= 0 && nx < W && nz < D) { offer(f * A + nz * W + nx, l + 1, p * k[0], q * k[1], s * k[2], i); continue; }
      const out = { x: B.x + x + 0.5 - HALF + DX[d] * 0.6, y: B.baseY + f * FLOOR_H + 1.2, z: B.z + z + 0.5 - HALF + DZ[d] * 0.6, len: l + 0.6, lo: p * k[0], mid: q * k[1], hi: s * k[2] };
      const m = r * (a * out.lo + m2 * out.mid + c2 * out.hi) - out.len; if (m <= 0) continue;
      const key = `${f},${x >> 2},${z >> 2},${d}`, was = exits.get(key); if (!was || m > r * (a * was.lo + m2 * was.mid + c2 * was.hi) - was.len) exits.set(key, out); // one way out per few metres of wall is plenty
    }
    if (f + 1 < B.floors) { const k = world.flags[world.bnode(B, f + 1, x, z)] & NF.HOLE ? STAIRWELL : SLAB; offer(i + A, l + FLOOR_H, p * k[0], q * k[1], s * k[2], i); }
    if (f > 0) { const k = world.flags[n] & NF.HOLE ? STAIRWELL : SLAB; offer(i - A, l + FLOOR_H, p * k[0], q * k[1], s * k[2], i); }
  }
  return { margin, len, lo, mid, hi, from, exits: [...exits.values()] };
}

/** ways into building b from points outside it: every stretch of its outer wall, fed by whichever point reaches it best */
function seedsFrom(world, b, r, mix, points) {
  const B = world.buildings[b], W = B.w, D = B.d, A = W * D, [a, m2, c2] = mix, seeds = [];
  for (let f = 0; f < B.floors; f++) {
    const y = B.baseY + f * FLOOR_H + 1.2, near = points.filter(p => Math.abs(p.y - y) < r); if (!near.length) continue;
    for (let z = 0; z < D; z++) for (let x = 0; x < W; x += z === 0 || z === D - 1 || W === 1 ? 1 : W - 1) {
      for (let d = 0; d < 4; d++) {
        const nx = x + DX[d], nz = z + DZ[d]; if (nx >= 0 && nz >= 0 && nx < W && nz < D) continue;
        const k = THROUGH[world.edges[world.bnode(B, f, x, z) * 4 + d]] ?? THROUGH[0], wx = B.x + x + 0.5 - HALF, wz = B.z + z + 0.5 - HALF;
        let best = 0, got = null;
        for (const p of near) { const l = p.len + Math.hypot(p.x - wx, p.y - y, p.z - wz), m = r * (a * p.lo * k[0] + m2 * p.mid * k[1] + c2 * p.hi * k[2]) - l; if (m > best) { best = m; got = { i: f * A + z * W + x, len: l, lo: p.lo * k[0], mid: p.mid * k[1], hi: p.hi * k[2] }; } }
        if (got) seeds.push(got);
      }
    }
  }
  return seeds;
}

// --- out of doors: buildings cast sound shadows -------------------------------------------------------------------------------
const grids = new WeakMap();
/** building ids whose footprint may touch the square of side 2r round x,z, lowest first */
export function buildingsNear(world, x, z, r) {
  let G = grids.get(world);
  if (!G) {
    grids.set(world, G = new Map());
    for (const B of world.buildings) for (let j = Math.floor((B.z - HALF) / GRID); j <= Math.floor((B.z + B.d - HALF) / GRID); j++) for (let i = Math.floor((B.x - HALF) / GRID); i <= Math.floor((B.x + B.w - HALF) / GRID); i++) {
      const key = `${i},${j}`; let list = G.get(key); if (!list) G.set(key, list = []); list.push(B.id);
    }
  }
  const out = new Set();
  for (let j = Math.floor((z - r) / GRID); j <= Math.floor((z + r) / GRID); j++) for (let i = Math.floor((x - r) / GRID); i <= Math.floor((x + r) / GRID); i++) for (const id of G.get(`${i},${j}`) ?? []) out.add(id);
  return [...out].sort((p, q) => p - q);
}

/** does the segment a->b pass through the box, on the ground plan? */
function crosses(x0, z0, x1, z1, L, R, T, Bt) {
  let t0 = 0, t1 = 1; const dx = x1 - x0, dz = z1 - z0;
  if (dx === 0) { if (x0 <= L || x0 >= R) return false; } else { let p = (L - x0) / dx, q = (R - x0) / dx; if (p > q) { const s = p; p = q; q = s; } if (p > t0) t0 = p; if (q < t1) t1 = q; }
  if (dz === 0) { if (z0 <= T || z0 >= Bt) return false; } else { let p = (T - z0) / dz, q = (Bt - z0) / dz; if (p > q) { const s = p; p = q; q = s; } if (p > t0) t0 = p; if (q < t1) t1 = q; }
  return t1 - t0 > 1e-6;
}

/**
 * The way round one building standing in the line from s to l: null if it is not in the way, else { extra, x, z } with the extra
 * metres over the straight line (ground plan) and the last corner passed, which is where the sound seems to come from.
 */
export function round(B, sx, sy, sz, lx, ly, lz) {
  const top = B.baseY + B.floors * FLOOR_H; if (sy > top && ly > top) return null;
  const L = B.x - HALF + 0.1, R = B.x + B.w - HALF - 0.1, T = B.z - HALF + 0.1, Bt = B.z + B.d - HALF - 0.1;
  if (!crosses(sx, sz, lx, lz, L, R, T, Bt)) return null;
  const cx = [L - 0.4, R + 0.4, R + 0.4, L - 0.4], cz = [T - 0.4, T - 0.4, Bt + 0.4, Bt + 0.4], direct = Math.hypot(lx - sx, lz - sz);
  const sees = (x, z, i) => !crosses(x, z, cx[i], cz[i], L, R, T, Bt);
  let best = Infinity, x = 0, z = 0;
  for (let i = 0; i < 4; i++) {
    if (!sees(sx, sz, i)) continue; const first = Math.hypot(cx[i] - sx, cz[i] - sz);
    if (sees(lx, lz, i)) { const d = first + Math.hypot(lx - cx[i], lz - cz[i]); if (d < best) { best = d; x = cx[i]; z = cz[i]; } }
    for (const j of [(i + 1) % 4, (i + 3) % 4]) { if (!sees(lx, lz, j)) continue; const d = first + Math.hypot(cx[j] - cx[i], cz[j] - cz[i]) + Math.hypot(lx - cx[j], lz - cz[j]); if (d < best) { best = d; x = cx[j]; z = cz[j]; } }
  }
  return best === Infinity ? null : { extra: Math.max(0, best - direct), x, z }; // no corner in sight: one of the two is inside the footprint, which is the indoor search's business
}
/** share of reach a band keeps after bending `extra` metres further: Maekawa, 10 log10(3 + 20N) dB with N = 2 extra / wavelength, halved */
export const bend = (extra, band) => Math.pow(10, -Math.log10(3 + 40 * extra / WAVE[band]) / 4);

/**
 * What fences and player-built walls let through along a straight run out of doors, as [low, middle, high]; null if nothing
 * stands in it. The run is from a source at sy to the ears of someone whose feet are at ly.
 */
export function wallsBetween(world, sx, sy, sz, lx, ly, lz) {
  const x0 = sx + HALF, z0 = sz + HALF, dx = lx - sx, dz = lz - sz, ex = Math.floor(lx + HALF), ez = Math.floor(lz + HALF);
  let cx = Math.floor(x0), cz = Math.floor(z0), out = null, count = 0;
  if (cx < 0 || cz < 0 || cx >= N || cz >= N || ex < 0 || ez < 0 || ex >= N || ez >= N) return null;
  let tx = dx > 0 ? (cx + 1 - x0) / dx : dx < 0 ? (x0 - cx) / -dx : Infinity, tz = dz > 0 ? (cz + 1 - z0) / dz : dz < 0 ? (z0 - cz) / -dz : Infinity;
  for (let left = Math.abs(ex - cx) + Math.abs(ez - cz); left > 0 && count < WALLS_COUNT; left--) {
    const alongX = cz === ez || (cx !== ex && tx < tz), t = alongX ? tx : tz;
    const d = alongX ? (dx > 0 ? 1 : 3) : (dz > 0 ? 2 : 0), k = world.edges[(cz * N + cx) * 4 + d];
    if (alongX) { cx += DX[d]; tx += 1 / Math.abs(dx); } else { cz += DZ[d]; tz += 1 / Math.abs(dz); }
    if (k !== EDGE.STRUCT && k !== EDGE.FENCE) continue;
    if (sy + (ly + 1.5 - sy) * t > world.heightAt(sx + dx * t, sz + dz * t) + WALL_TOP) continue; // over the top
    const w = THROUGH[k]; out ||= [1, 1, 1]; out[0] *= w[0]; out[1] *= w[1]; out[2] *= w[2]; count++;
  }
  return out;
}

const cellOf = (world, b, n) => { const B = world.buildings[b]; return world.floorOf(n) * B.w * B.d + (world.cellZ(n) - B.z) * B.w + (world.cellX(n) - B.x); };

/**
 * One sound of `kind`, then as many listeners as you like. reach = the most any listener could need (its radius times the keenest ear).
 * Returns hear(x, y, z, node) -> { len, T, clear } or null when nothing arrives. The object is reused: read it before the next call.
 */
export function soundAt(world, sx, sy, sz, snode, r, reach = r, kind = '') {
  const sb = world.bOf[snode], sf = world.floorOf(snode), booming = r >= BOOMING, mix = MIX[kind] ?? DEFAULT_MIX, [a, m2, c2] = mix, out = { len: 0, T: 1, clear: 1 }, inside = new Map();
  let home = null, points = [{ x: sx, y: sy, z: sz, len: 0, lo: 1, mid: 1, hi: 1 }], near = null;
  if (sb >= 0 && !booming) { home = flood(world, sb, reach, mix, [{ i: cellOf(world, sb, snode), len: 0, lo: 1, mid: 1, hi: 1 }]); points = home.exits; }
  const give = (len, lo, mid, hi) => { out.len = len; out.T = a * lo + m2 * mid + c2 * hi; out.clear = lo > 0 ? Math.min(1, hi / lo) : 0; return out; };
  return (x, y, z, node) => {
    const b = world.bOf[node];
    if (sb < 0 && b < 0) {
      const len = Math.hypot(x - sx, y - sy, z - sz); let worst = null;
      if (len < reach) { // only worth asking for those the straight line could reach
        near ??= buildingsNear(world, sx, sz, reach).map(id => world.buildings[id]);
        for (const B of near) { const w = round(B, sx, sy, sz, x, y, z); if (w && (!worst || w.extra > worst.extra)) worst = w; }
      }
      const walls = !booming && len < reach ? wallsBetween(world, sx, sy, sz, x, y, z) : null; // a shot or a blast goes over the top
      if (!worst) return walls ? give(len, ...walls) : give(len, 1, 1, 1);
      let lo = bend(worst.extra, 0), mid = bend(worst.extra, 1), hi = bend(worst.extra, 2);
      if (booming) { lo = Math.max(lo, BOOM_SHADOW); mid = Math.max(mid, BOOM_SHADOW * 0.8); hi = Math.max(hi, BOOM_SHADOW * 0.6); }
      if (walls) { lo *= walls[0]; mid *= walls[1]; hi *= walls[2]; }
      return give(len + worst.extra, lo, mid, hi);
    }
    if (booming) {
      const len = Math.hypot(x - sx, y - sy, z - sz);
      if (b === sb) { const n = Math.abs(world.floorOf(node) - sf); return give(len, BOOM_FLOOR[0] ** n, BOOM_FLOOR[1] ** n, BOOM_FLOOR[2] ** n); }
      const [p, q, s] = BOOM_WALLS; return sb >= 0 && b >= 0 ? give(len, p * p, q * q, s * s) : give(len, p, q, s);
    }
    if (b >= 0) {
      let F = home; if (b !== sb) { F = inside.get(b); if (F === undefined) { const seeds = seedsFrom(world, b, reach, mix, points); inside.set(b, F = seeds.length ? flood(world, b, reach, mix, seeds) : null); } }
      if (!F) return null; const i = cellOf(world, b, node); return F.margin[i] > 0 ? give(F.len[i], F.lo[i], F.mid[i], F.hi[i]) : null;
    }
    let best = -Infinity, len = 0, got = null; // out in the open: by whichever way out serves best
    for (const p of points) { const l = p.len + Math.hypot(x - p.x, y - p.y, z - p.z), m = reach * (a * p.lo + m2 * p.mid + c2 * p.hi) - l; if (m > best) { best = m; len = l; got = p; } }
    if (!(best > 0)) return null;
    const walls = len < reach ? wallsBetween(world, got.x, got.y, got.z, x, y, z) : null;
    return walls ? give(len, got.lo * walls[0], got.mid * walls[1], got.hi * walls[2]) : give(len, got.lo, got.mid, got.hi);
  };
}
