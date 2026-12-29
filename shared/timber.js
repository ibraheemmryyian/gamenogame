// Freeform timber: geometry, contacts and support, nav rasterisation, collision, rays, snapping and cutting.
// Pure and shared: the client's ghost and the server's checks run exactly this code. See docs/plans/2026-12-26-timber-building.md
import { N, HALF, EDGE, NF, DX, DZ } from './constants.js';
import { solid, floorBelow, buildingsNear, faceAt, openingsOn, openingThrough, bands, isOpening, T2 } from './timber-world.js';

export const R = .175, D = R * 2, QL = .8, SINK = .4, PW = .3, PT = .06; // log radius, course height, a quarter of a log, how deep a post stands, plank width and thickness
export const CARRY = { log: 2, plank: 8 }, REACH = 5.6, STEP = .46, STAIR = .3, STAIR_LIFT = .08, SPAN = QL * 4 - .4; // STAIR: rise from one step to the next, well within STEP // SPAN: posts this far apart take one full log with .2 over each end
export const HP = { log: 480, plank: 90, door: 460 }, BLOWS = { cross: 3, split: 3, spike: 3, open: 2 };
const TOL = .07, GTOL = .26, EXT = .2, B = 2, BN = N / B, NOTCH = .2;
/** how shut an edge is: timber may only make the map's edges more shut, never less */
const RANK = { [EDGE.OPEN]: 0, [EDGE.DOORWAY]: 0, [EDGE.DOOR_OPEN]: 0, [EDGE.WINDOW_BROKEN]: 1, [EDGE.DOOR]: 2, [EDGE.WINDOW]: 2, [EDGE.STRUCT]: 3 };
const clamp = (v, a, b) => v < a ? a : v > b ? b : v, r3 = v => Math.round(v * 1000) / 1000, H = Math.hypot;
const add = (a, b, k = 1) => [a[0] + b[0] * k, a[1] + b[1] * k, a[2] + b[2] * k], sub = (a, b) => [a[0] - b[0], a[1] - b[1], a[2] - b[2]], dot = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
const cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]], norm = a => { const l = H(...a) || 1; return [a[0] / l, a[1] / l, a[2] / l]; }, mix = (a, b, t) => [a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t];

/** wood in a piece, in sixteenths of a log. Doors are four full planks. */
export const mass = p => p.k === 'log' ? p.q * 4 : p.k === 'plank' ? p.q : p.k === 'door' ? 16 : NaN;
/** what wood on the shoulder costs you: the share of walking speed lost, the most the server lets you move, and how much louder every step is. Runs are out of the question */
export function load(c, off = 0) { if (!c || !c.length) return { slow: 0, max: Infinity, step: 1 }; let m = -off; for (const q of c) m += mass(q); const k = Math.min(2, m / 16), /* off: what somebody else is taking of it */ slow = Math.round((.08 + k * .14) * 100) / 100; return { slow, max: 3 * (1 - slow) * 1.25, step: 1 + k * .35 }; }
export const lengthOf = p => p.k === 'door' ? H(p.b[0] - p.a[0], p.b[2] - p.a[2]) : p.q * QL;
export const sizeWord = p => p.k === 'plank' ? (p.q === 4 ? 'plank' : 'short plank') : ['', 'quarter log', 'half log', 'long log', 'log'][p.q];
/** the fields that travel and are saved */
export const view = p => { const v = { id: p.id, k: p.k, q: p.q, a: p.a, b: p.b, hp: Math.round(p.hp) }; if (p.u) v.u = p.u; if (p.sp) v.sp = 1; if (p.k === 'door') { v.h = p.h; v.open = !!p.open; } if (p.own) v.own = p.own; if (p.cr) v.cr = p.cr; if (p.rf) v.rf = 1; return v; };
export const viewLoose = l => { const v = { id: l.id, k: l.k, q: l.q, x: r3(l.x), y: r3(l.y), z: r3(l.z), yaw: r3(l.yaw), pit: r3(l.pit || 0) }; if (l.sp) v.sp = 1; return v; };

/** closest approach of two segments: distance and parameters */
export function segSeg(p1, q1, p2, q2) {
  const d1 = sub(q1, p1), d2 = sub(q2, p2), r = sub(p1, p2), a = dot(d1, d1), e = dot(d2, d2), f = dot(d2, r), c = dot(d1, r), b = dot(d1, d2), den = a * e - b * b;
  let s = den > 1e-9 * a * e ? clamp((b * f - c * e) / den, 0, 1) : .5, t = (b * s + f) / e;
  if (t < 0) { t = 0; s = clamp(-c / a, 0, 1); } else if (t > 1) { t = 1; s = clamp((b - c) / a, 0, 1); }
  const x = add(p1, d1, s), y = add(p2, d2, t); return { d: H(...sub(x, y)), s, t, x, y };
}
const shape = p => { p.len = lengthOf(p); p.dir = norm(sub(p.b, p.a)); p.up = Math.abs(p.dir[1]) > .97 && p.k !== 'door'; p.flat = Math.abs(p.dir[1]) < .26 && p.k !== 'door'; p.r = p.k === 'log' ? R : PT / 2; if (p.k === 'plank') { p.u = p.u || [0, 1, 0]; p.w = norm(cross(p.dir, p.u)); } if (p.up && p.b[1] < p.a[1]) { const a = p.a; p.a = p.b; p.b = a; p.dir = p.dir.map(v => -v); } return p; };
/** distance from a point to the surface of a piece (negative inside) */
function surf(S, x) {
  const m = sub(x, S.a), s = dot(m, S.dir);
  if (S.k === 'plank') { const n = S.u, a = Math.max(0, -s, s - S.len), b = Math.max(0, Math.abs(dot(m, S.w)) - PW / 2), c = Math.abs(dot(m, n)) - PT / 2; return a || b ? H(a, b, Math.max(0, c)) : c; }
  const c = add(S.a, S.dir, clamp(s, 0, S.len)); return H(...sub(x, c)) - S.r;
}

export class Timber {
  constructor(world) { this.world = world; this.pieces = new Map(); this.grid = new Map(); this.owned = new Map(); this.low = new Map(); this.stamp = 0; this.box = null; world.timber = this; }
  clear() { for (const [k, o] of this.owned) if (o.main) this.world.setEdge(k >> 2, k & 3, o.orig ?? EDGE.OPEN); this.pieces.clear(); this.grid.clear(); this.owned.clear(); this.low.clear(); this.box = null; }

  // --- index
  _cells(p, pad, cb) { const x0 = Math.min(p.a[0], p.b[0]) - pad + HALF, x1 = Math.max(p.a[0], p.b[0]) + pad + HALF, z0 = Math.min(p.a[2], p.b[2]) - pad + HALF, z1 = Math.max(p.a[2], p.b[2]) + pad + HALF; for (let j = Math.floor(z0 / B); j <= Math.floor(z1 / B); j++) for (let i = Math.floor(x0 / B); i <= Math.floor(x1 / B); i++) cb(j * BN + i); }
  /** pieces whose footprint comes within pad of the box */
  near(x0, z0, x1, z1, cb) {
    const st = ++this.stamp; for (let j = Math.floor((z0 + HALF) / B), J = Math.floor((z1 + HALF) / B); j <= J; j++) for (let i = Math.floor((x0 + HALF) / B), I = Math.floor((x1 + HALF) / B); i <= I; i++) { const g = this.grid.get(j * BN + i); if (g) for (const p of g) if (p.stamp !== st) { p.stamp = st; cb(p); } }
  }
  around(p, pad = .5) { const out = []; this.near(Math.min(p.a[0], p.b[0]) - pad, Math.min(p.a[2], p.b[2]) - pad, Math.max(p.a[0], p.b[0]) + pad, Math.max(p.a[2], p.b[2]) + pad, q => { if (q !== p) out.push(q); }); return out; }
  /** put a piece in; link its contacts; update nav. Returns nav cells that changed */
  add(p, { raster = true } = {}) {
    shape(p); this.pieces.set(p.id, p); p.on = new Map(); p.under = new Set(); p.ok = true; this._cells(p, .25, k => { let g = this.grid.get(k); if (!g) this.grid.set(k, g = new Set()); g.add(p); }); p.earth = this._earth(p);
    const b = this.box ||= [1e9, 1e9, -1e9, -1e9, -1e9]; b[0] = Math.min(b[0], p.a[0], p.b[0]); b[1] = Math.min(b[1], p.a[2], p.b[2]); b[2] = Math.max(b[2], p.a[0], p.b[0]); b[3] = Math.max(b[3], p.a[2], p.b[2]); b[4] = Math.max(b[4], p.a[1], p.b[1], p.k === 'door' ? p.a[1] + p.h : -1e9);
    for (const S of this.around(p)) { const c = this.contact(p, S); if (c) { p.on.set(S.id, c); S.under.add(p.id); } const e = this.contact(S, p); if (e) { S.on.set(p.id, e); p.under.add(S.id); } }
    return raster ? this.raster(p) : [];
  }
  remove(p, { raster = true } = {}) {
    this.pieces.delete(p.id); this._cells(p, .25, k => { const g = this.grid.get(k); g.delete(p); if (!g.size) this.grid.delete(k); }); for (const id of p.on.keys()) this.pieces.get(id)?.under.delete(p.id); for (const id of p.under) this.pieces.get(id)?.on.delete(p.id); return raster ? this.raster(p) : [];
  }

  // --- support
  ground(x, z) { return this.world.heightAt(x, z); }
  /** where a piece touches the soil: true = planted, otherwise [s0,s1] or null */
  _earth(p) {
    const w = this.world; p.peg = false;
    const touch = s => { const q = mix(p.a, p.b, s); return solid(w, q[0], q[1], q[2], (p.k === 'log' ? R : .02) + TOL); }, ins = p.k === 'log' ? Math.min(.3, R / p.len) : 0, walls = () => { const m = mix(p.a, p.b, .5); return buildingsNear(w, m[0], m[2], p.len / 2 + .5).length > 0; };
    if (p.up) { // a post stands sunk in soil, or on a floor or a flat roof; a board stands nailed over an opening, its foot on the sill or the ground
      const f = floorBelow(w, p.a[0], p.a[1] + .3, p.a[2]), on = f.kind !== 'slope' && Math.abs(p.a[1] - f.y) < .1; if (f.kind === 'soil' ? p.a[1] < f.y - .12 : on) return true;
      if (walls() && touch(1 - ins) && (on || touch(ins))) { p.peg = true; return true; } return null; }
    if (p.k === 'door') return null;
    let lo = 2, hi = -1; const n = Math.max(2, Math.ceil(p.len / .4)), low = p.a[1] <= p.b[1] ? 0 : 1;
    for (let i = 0; i <= n; i++) { const s = i / n, q = mix(p.a, p.b, s), f = floorBelow(w, q[0], q[1], q[2]); if (f.kind === 'slope') continue; if (q[1] - p.r - f.y < (i === 0 || i === n || p.flat ? GTOL : .05)) { lo = Math.min(lo, s); hi = Math.max(hi, s); } }
    if (!p.flat && p.k === 'log') { const e = low ? p.b : p.a, f = floorBelow(w, e[0], e[1] + .5, e[2]); if (f.kind === 'soil' && e[1] < f.y - .25) return true; } // a stake: its foot driven into the soil
    if (!walls()) return hi < 0 ? null : [lo, hi];
    if (p.flat && touch(ins) && touch(1 - ins)) { p.peg = true; return [0, 1]; } // spiked or nailed to the walls at both ends: barring a door, boarding a window, a shelf
    if (!p.flat && hi >= 0 && touch(low ? ins : 1 - ins)) { const s = low ? 0 : 1; lo = Math.min(lo, s); hi = Math.max(hi, s); } // foot on the floor, top leaning on a wall
    return hi < 0 ? null : [lo, hi];
  }
  /** does P rest on or hang from S? -> [s0,s1] along P, 'peg' marks a slanted piece pegged into an upright */
  contact(P, S) {
    if (S.k === 'door') { // a hung door is a frame: the cut ends beside it are keyed into it
      if (P.k !== 'log' || !P.flat || Math.abs(dot(P.dir, S.dir)) < .97) return null;
      const end = [P.a, P.b].findIndex(e => e[1] > S.a[1] - .1 && e[1] < S.a[1] + S.h + .15 && [S.a, S.b].some(d => H(e[0] - d[0], e[2] - d[2]) < .25)); return end < 0 ? null : { s: [end, end] };
    }
    if (P.k === 'door') return [P.a, P.b].some(e => surf(S, [e[0], e[1] + .5, e[2]]) < .3 || surf(S, [e[0], e[1] + .16, e[2]]) < .22) ? { s: [0, 1] } : null;
    const co = Math.abs(dot(P.dir, S.dir));
    if (P.up) { const f = P.a, g = surf(S, f); return S.up ? (S.sp ? null : H(f[0] - S.b[0], f[2] - S.b[2]) < .2 && Math.abs(f[1] - S.b[1]) < .12 ? { s: [0, 0] } : null) : g < TOL + .02 && f[1] > S.a[1] + (S.b[1] - S.a[1]) * clamp(dot(sub(f, S.a), S.dir) / S.len, 0, 1) - .02 ? { s: [0, 0] } : null; }
    if (!S.up && co > .97) { // side by side along their length
      const s0 = dot(sub(S.a, P.a), P.dir), s1 = dot(sub(S.b, P.a), P.dir), lo = Math.max(0, Math.min(s0, s1)), hi = Math.min(P.len, Math.max(s0, s1)); if (hi - lo < .12) return null;
      const m = add(P.a, P.dir, (lo + hi) / 2), t = clamp(dot(sub(m, S.a), S.dir), 0, S.len), c = add(S.a, S.dir, t); return surf(S, m) < P.r + TOL && m[1] - c[1] > .25 * (P.r + S.r) ? { s: [lo / P.len, hi / P.len] } : null;
    }
    const c = segSeg(P.a, P.b, S.a, S.b); if (surf(S, c.x) > P.r + TOL) return null; const dy = c.x[1] - c.y[1];
    if (S.up) { if (!P.flat && (c.s * P.len < .3 || (1 - c.s) * P.len < .3)) return { s: [c.s, c.s], peg: true }; return { s: [c.s, c.s], lash: true }; }
    return dy > (P.flat && S.flat ? .25 * (P.r + S.r) : .02) ? { s: [c.s, c.s] } : null;
  }
  /** would these spans [s0,s1] hold a piece level? */
  _held(P, spans) {
    if (P.earth === true) return true; if (P.k === 'door') return spans.length > 0; if (P.up) return spans.length > 0; if (!P.flat && spans.some(c => c.peg)) return true;
    let lo = 2, hi = -1, mid = false; const see = (a, b) => { lo = Math.min(lo, a); hi = Math.max(hi, b); if (a <= .62 && b >= .38) mid = true; }; if (P.earth) see(P.earth[0], P.earth[1]); for (const c of spans) see(c.s[0], c.s[1]);
    return lo <= .55 && hi >= .45 && (hi - lo > .22 || mid);
  }
  stands(P) { const l = []; for (const [id, c] of P.on) if (this.pieces.get(id)?.ok) l.push(c); return this._held(P, l); }
  /** could this new piece stand where it is? It is not added. */
  wouldStand(P) { shape(P); P.earth = this._earth(P); const l = []; for (const S of this.around(P)) if (S.ok) { const c = this.contact(P, S); if (c) l.push(c); } return this._held(P, l); }
  /** everything that leans on these pieces, directly or not */
  dependents(ids) { const set = new Set(), q = [...ids]; while (q.length) for (const id of this.pieces.get(q.pop())?.under || []) if (!set.has(id)) { set.add(id); q.push(id); } return set; }
  /** settle the pieces that depended on `ids` from the ground up; returns those nothing holds any more */
  settle(ids) {
    const C = new Set(ids), q = [...ids]; while (q.length) for (const id of this.pieces.get(q.pop())?.under || []) if (!C.has(id)) { C.add(id); q.push(id); }
    const L = [...C].map(id => this.pieces.get(id)).filter(Boolean); for (const p of L) p.ok = false; const work = L.slice();
    while (work.length) { const p = work.pop(); if (p.ok || !this.stands(p)) continue; p.ok = true; for (const id of p.under) { const u = this.pieces.get(id); if (u && !u.ok) work.push(u); } } return L.filter(p => !p.ok);
  }
  /** planted pieces that in the end carry p */
  feet(p) { const seen = new Set([p.id]), q = [p], out = []; while (q.length) { const c = q.pop(); if (c.earth) out.push(c); for (const id of c.on.keys()) { const s = this.pieces.get(id); if (s && s.ok && !seen.has(id)) { seen.add(id); q.push(s); } } } return out; }
  braced(p) { for (const id of p.under) { const c = this.pieces.get(id)?.on.get(p.id); if (c && c.peg) return true; } return false; }

  // --- nav: which cell edges the timber closes
  owns(n, d) { return this.owned.has(n * 4 + d); }
  raster(p) {
    const w = this.world, pad = 1.6, x0 = Math.floor(Math.min(p.a[0], p.b[0]) - pad + HALF), x1 = Math.floor(Math.max(p.a[0], p.b[0]) + pad + HALF), z0 = Math.floor(Math.min(p.a[2], p.b[2]) - pad + HALF), z1 = Math.floor(Math.max(p.a[2], p.b[2]) + pad + HALF), list = []; this.near(x0 - HALF, z0 - HALF, x1 + 1 - HALF, z1 + 1 - HALF, q => list.push(q)); const changed = [];
    const lines = this._lines(list); for (let z = z0; z <= z1; z++) for (let x = x0; x <= x1; x++) this._lowFloor(z * N + x, list);
    for (let z = z0; z <= z1; z++) for (let x = x0; x <= x1; x++) for (const d of [1, 2]) {
      const n = z * N + x, m = n + (d === 1 ? 1 : N); if (x < 1 || z < 1 || x >= N - 2 || z >= N - 2) continue; const k = n * 4 + d, was = this.owned.get(k), orig = was ? was.orig : w.edges[k], bld = w.bOf[n] >= 0 || w.bOf[m] >= 0;
      if (!was && orig !== EDGE.OPEN && !(bld && isOpening(orig))) continue; // open ground, a room's open floor, or a door or window of the map's buildings: never a wall
      let e = this._edge(n, d, lines, bld ? orig : EDGE.OPEN); if (e && RANK[e.kind] <= RANK[orig]) e = null; // timber never opens what the map had shut
      if (e) { e.main = true; e.orig = orig; this.owned.set(k, e); this.owned.set(m * 4 + (d + 2) % 4, { ...e, main: false }); } else if (was) { this.owned.delete(k); this.owned.delete(m * 4 + (d + 2) % 4); }
      const kind = e ? e.kind : orig; if ((was ? was.kind : orig) !== kind) { w.setEdge(n, d, kind); changed.push(n); }
    }
    return changed;
  }
  /** ground plan of a set of pieces as segments; uprights a body cannot pass between are joined */
  _lines(list) {
    const out = [], ups = []; for (const p of list) if (p.up) ups.push(p); else if (p.k !== 'door' || !p.open) out.push({ ax: p.a[0], az: p.a[2], bx: p.b[0], bz: p.b[2], ay: p.a[1], by: p.b[1], lo: p.k === 'door' ? 0 : -p.r, hi: p.k === 'door' ? p.h : p.r, ids: [p.id], ext: p.k === 'door' ? .05 : EXT });
    for (let i = 0; i < ups.length; i++) for (let j = i + 1; j < ups.length; j++) { const a = ups[i], b = ups[j], d = H(a.a[0] - b.a[0], a.a[2] - b.a[2]); if (d < .05 || d > .78 || Math.min(a.b[1], b.b[1]) < Math.max(a.a[1], b.a[1])) continue; const lo = Math.max(a.a[1], b.a[1]), hi = Math.min(a.b[1], b.b[1]); out.push({ ax: a.a[0], az: a.a[2], bx: b.a[0], bz: b.a[2], ay: lo, by: lo, lo: 0, hi: hi - lo, ids: [a.id, b.id], ext: EXT, up: true }); }
    return out;
  }
  _edge(n, d, lines, orig = EDGE.OPEN) {
    const w = this.world, x0 = w.worldX(n), z0 = w.worldZ(n), x1 = x0 + DX[d], z1 = z0 + DZ[d], iv = []; // from cell centre to cell centre
    for (const l of lines) {
      const ux = l.bx - l.ax, uz = l.bz - l.az, L = H(ux, uz); if (L < .05) continue; const s0 = (ux * (z0 - l.az) - uz * (x0 - l.ax)) / L, s1 = (ux * (z1 - l.az) - uz * (x1 - l.ax)) / L; if ((s0 >= 0) === (s1 >= 0)) continue; // one rule for a centre exactly on the line
      const k = s0 / (s0 - s1), px = x0 + (x1 - x0) * k, pz = z0 + (z1 - z0) * k, t = ((px - l.ax) * ux + (pz - l.az) * uz) / (L * L); if (t < -l.ext / L || t > 1 + l.ext / L) continue; const y = l.ay + (l.by - l.ay) * clamp(t, 0, 1); iv.push({ lo: y + l.lo, hi: y + l.hi, l, px, pz });
    }
    if (!iv.length) return null; const m = n + (d === 1 ? 1 : N), fl = c => w.bOf[c] >= 0 ? w.buildings[w.bOf[c]].baseY : this.ground(iv[0].px, iv[0].pz);
    if (orig !== EDGE.OPEN) { const y0 = Math.max(fl(n), fl(m)), mx = (x0 + x1) / 2, mz = (z0 + z1) / 2; for (const [a, b] of bands(orig)) iv.push({ lo: y0 + a, hi: y0 + b, l: { ids: [] }, px: mx, pz: mz }); } // the jambs, sill and lintel the map already has
    iv.sort((a, b) => a.lo - b.lo); const g = Math.max(fl(n), fl(m), Math.min(this.low.get(n) ?? -1e9, this.low.get(m) ?? -1e9)); let at = g, best = EDGE.STRUCT, top = g; const wall = [];
    const gap = (lo, hi) => { const h = hi - lo, b = lo - g; if (b <= .55 && h >= 1.35) best = EDGE.OPEN; else if (b <= 1.25 && h >= .65 && best !== EDGE.OPEN) best = EDGE.WINDOW_BROKEN; };
    for (const q of iv) { if (q.hi <= at) { if (q.hi > g + .1) wall.push(q); continue; } if (q.lo > at) { gap(at, q.lo); if (q.lo - at > .65 && at > g) break; } wall.push(q); at = q.hi; top = at; if (at > g + 6) break; } gap(at, at + 9); if (best === EDGE.OPEN) return null;
    return { kind: best, g, h: Math.max(.6, top - g), wall: wall.map(q => ({ y0: q.lo - g, y1: q.hi - g, ids: q.l.ids })), segs: wall.filter(q => q.lo - g < 1.7 && q.l.ids.length).slice(0, 4).map(q => [q.l.ax, q.l.az, q.l.bx, q.l.bz]), px: iv[0].px, pz: iv[0].pz };
  }
  /** a floor low enough for the dead to walk on lifts them */
  _lowFloor(n, list) { const w = this.world; if (n < 0 || n >= N * N) return; const x = w.worldX(n), z = w.worldZ(n), g = this.ground(x, z); let y = -1e9; for (const p of list) if (p.flat) { const t = this._top(p, x, z, 0); if (t !== null && t < g + .75 && t > g + .12) y = Math.max(y, t); } if (y > g) this.low.set(n, y); else this.low.delete(n); }
  /** what the dead hit in a closed edge: the weaker log of the weakest neighbouring pair, at chest height when all are alike */
  target(n, d) {
    const e = this.owned.get(n * 4 + d); if (!e) return null; const c = []; for (const q of e.wall) if (q.y1 > .25 && q.y0 < 1.75) for (const id of q.ids) { const p = this.pieces.get(id); if (p && !c.includes(p)) c.push(p); } if (!c.length) return null;
    if (c.length === 1 || c.some(p => p.up || p.k === 'door')) return c.reduce((a, b) => b.hp < a.hp || (b.hp === a.hp && b.id < a.id) ? b : a); let bi = 0, bv = Infinity; for (let i = 0; i + 1 < c.length; i++) { const v = c[i].hp + c[i + 1].hp + Math.abs(i + 1 - Math.min(3, c.length - 1)) * 6; if (v < bv) { bv = v; bi = i; } } return c[bi].hp <= c[bi + 1].hp ? c[bi] : c[bi + 1];
  }
  edgeHp(n, d) { const t = this.target(n, d); if (!t) return 0; return t.k === 'log' && !t.up ? t.hp * 2 : t.hp; }
  /** which side of the wall a cell belongs to, and how far a body in it is from the wood */
  _side(s, cx, cz, x, z) { const ux = s[2] - s[0], uz = s[3] - s[1], L = H(ux, uz) || 1, c = (ux * (cz - s[1]) - uz * (cx - s[0])) / L >= 0 ? 1 : -1; return { ux: ux / L, uz: uz / L, L, c, d: c * (ux * (z - s[1]) - uz * (x - s[0])) / L, t: ((x - s[0]) * ux + (z - s[1]) * uz) / L }; }
  /** distance to the wall as motion measures distance to a cell edge: .34 when touching */
  reach(n, d, x, z) { const e = this.owned.get(n * 4 + d); if (!e || e.kind !== EDGE.STRUCT) return Infinity; const w = this.world, cx = w.worldX(n), cz = w.worldZ(n); let b = Infinity; for (const s of e.segs) { const q = this._side(s, cx, cz, x, z); if (q.t > -.5 && q.t < q.L + .5) b = Math.min(b, q.d - R + .1); } return b; }
  /** keep one of the dead on its own side of the real wood. o = {x,z}, changed in place */
  hold(n, o, r) {
    const w = this.world, cx = w.worldX(n), cz = w.worldZ(n); for (let d = 0; d < 4; d++) { const e = this.owned.get(n * 4 + d); if (!e || e.kind !== EDGE.STRUCT) continue; for (const s of e.segs) { const q = this._side(s, cx, cz, o.x, o.z), need = r + R; if (q.t < -.1 || q.t > q.L + .1 || q.d >= need) continue; const k = (need - q.d) * q.c; o.x -= q.uz * k; o.z += q.ux * k; } }
    o.x = clamp(o.x, cx - .5, cx + .4999); o.z = clamp(o.z, cz - .5, cz + .4999);
  }

  // --- bodies
  /** height of the top of a piece under x,z or null */
  _top(p, x, z, slack = .1) {
    if (p.k === 'door') return null; if (p.up) return !p.sp && H(x - p.b[0], z - p.b[2]) < R + slack ? p.b[1] : null;
    const ux = p.b[0] - p.a[0], uz = p.b[2] - p.a[2], L2 = ux * ux + uz * uz, L = Math.sqrt(L2); if (L < .05) return null; const s = ((x - p.a[0]) * ux + (z - p.a[2]) * uz) / L2, off = Math.abs((x - p.a[0]) * uz - (z - p.a[2]) * ux) / L, half = p.k === 'plank' ? PW / 2 * Math.abs(p.u[1]) : p.flat ? R : .4; if (off > half + slack || s < -slack / L || s > 1 + slack / L) return null;
    const c = clamp(s, 0, 1); return p.a[1] + (p.b[1] - p.a[1]) * c + p.r / Math.max(.35, Math.abs(H(p.dir[0], p.dir[2])));
  }
  /** highest wood a person at x,z can stand on without it being above `max`; -Infinity if none. Sets this.stood */
  surface(x, z, max) { let y = -Infinity; this.stood = null; if (!this.pieces.size) return y; this.near(x - .45, z - .45, x + .45, z + .45, p => { const t = this._top(p, x, z); if (t !== null && t <= max && t > y) { y = t; this.stood = p; } }); return y; }
  /** push a living body (feet at y) out of solid wood. e = {x,z}; true if it moved. lenient: sills and windows are the client's business */
  push(e, r, y, lenient = false) {
    if (!this.pieces.size) return false; let moved = false; const lo = y + (lenient ? .95 : STEP), hi = y + (e.crouch ? 1.15 : 1.62);
    for (let it = 0; it < 3; it++) {
      let any = false; this.near(e.x - .6, e.z - .6, e.x + .6, e.z + .6, p => {
        if (p.k === 'door' && p.open) return; const ux = p.b[0] - p.a[0], uz = p.b[2] - p.a[2], L2 = p.up ? 0 : ux * ux + uz * uz, t = L2 > .0025 ? clamp(((e.x - p.a[0]) * ux + (e.z - p.a[2]) * uz) / L2, 0, 1) : 0, cy = p.a[1] + (p.b[1] - p.a[1]) * t;
        const y0 = p.up || p.k === 'door' ? p.a[1] : cy - p.r, y1 = p.up ? p.b[1] : p.k === 'door' ? p.a[1] + p.h : cy + p.r; if (y1 <= lo || y0 >= hi) return; if (lenient && !p.up && p.k !== 'door' && this._window(e.x, e.z)) return;
        const dx = e.x - (p.a[0] + ux * t), dz = e.z - (p.a[2] + uz * t), d = H(dx, dz), need = r + (p.k === 'log' ? R : p.k === 'plank' ? .1 : .06); if (d >= need) return; any = moved = true; if (d < 1e-4) { const l = H(ux, uz) || 1; e.x += -uz / l * need; e.z += ux / l * need; return; } e.x += dx / d * (need - d); e.z += dz / d * (need - d);
      }); if (!any) break;
    } return moved;
  }
  _window(x, z) { const n = this.world.groundCell(x, z); for (let d = 0; d < 4; d++) { const e = this.owned.get(n * 4 + d); if (e && e.kind === EDGE.WINDOW_BROKEN && H(e.px - x, e.pz - z) < .85) return true; } return false; }
  /** nearest wood on a segment -> {f,id,p,s} (s metres along the piece) or null */
  hit(x0, y0, z0, x1, y1, z1, skip = null) {
    const b = this.box; if (!this.pieces.size || !b || Math.max(x0, x1) < b[0] - .3 || Math.min(x0, x1) > b[2] + .3 || Math.max(z0, z1) < b[1] - .3 || Math.min(z0, z1) > b[3] + .3 || Math.min(y0, y1) > b[4] + .3) return null;
    const o = [x0, y0, z0], d = [x1 - x0, y1 - y0, z1 - z0], st = ++this.stamp; let best = null, i = Math.floor((x0 + HALF) / B), j = Math.floor((z0 + HALF) / B); const I = Math.floor((x1 + HALF) / B), J = Math.floor((z1 + HALF) / B), sx = Math.sign(d[0]), sz = Math.sign(d[2]), ix = d[0] ? B / Math.abs(d[0]) : Infinity, iz = d[2] ? B / Math.abs(d[2]) : Infinity;
    let tx = d[0] ? ((sx > 0 ? i + 1 : i) * B - HALF - x0) / d[0] : Infinity, tz = d[2] ? ((sz > 0 ? j + 1 : j) * B - HALF - z0) / d[2] : Infinity;
    for (let g = 0; g < 2000; g++) {
      const c = this.grid.get(j * BN + i); if (c) for (const p of c) { if (p.stamp === st || p === skip) continue; p.stamp = st; const h = p.k === 'log' ? rayLog(o, d, p) : rayBox(o, d, p); if (h && (!best || h.f < best.f)) best = { f: h.f, id: p.id, p, s: h.s }; }
      if (best && best.f <= Math.min(tx, tz)) break; if (i === I && j === J) break; if (tx < tz) { i += sx; tx += ix; } else { j += sz; tz += iz; } if (Math.min(tx, tz) > 1 + Math.max(ix === Infinity ? 0 : ix, iz === Infinity ? 0 : iz)) break;
    } return best;
  }
  /** solid wood between two bodies at both knee and chest height -> the piece in the way, or null */
  between(ax, ay, az, bx, by, bz) { const lo = this.hit(ax, ay + .55, az, bx, by + .55, bz), hi = lo && this.hit(ax, ay + 1.15, az, bx, by + 1.15, bz); return lo && hi ? hi.p.k === 'door' || lo.p.hp < hi.p.hp ? lo.p : hi.p : null; }
  /** the cell the dead should think this person is in: one whose centre is on the same side of every wall */
  nodeFor(a) {
    const w = this.world, n = a.node; if (!this.pieces.size || n >= N * N || w.bOf[n] >= 0) return n; const free = m => !this.between(a.x, a.y, a.z, w.worldX(m), a.y, w.worldZ(m)); let near = false; for (let d = 0; d < 4 && !near; d++) near = this.owned.has(n * 4 + d); if (!near || free(n)) return n; let best = n, bd = 9;
    for (let j = -1; j <= 1; j++) for (let i = -1; i <= 1; i++) { const m = n + j * N + i; if (m === n || w.bOf[m] >= 0 || (w.flags[m] & NF.BLOCKED)) continue; const d = H(w.worldX(m) - a.x, w.worldZ(m) - a.z); if (d < bd && free(m)) { bd = d; best = m; } } return best;
  }

  // --- may this piece go here
  overlap(P, S) {
    if (S.k === 'door' || P.k === 'door') return false; const co = Math.abs(dot(P.dir, S.dir));
    if (co > .94) {
      const s0 = dot(sub(S.a, P.a), P.dir), s1 = dot(sub(S.b, P.a), P.dir), lo = Math.max(0, Math.min(s0, s1)), hi = Math.min(P.len, Math.max(s0, s1)); if (hi - lo < .12) return false; const m = add(P.a, P.dir, (lo + hi) / 2);
      if (P.k === 'plank' && S.k === 'plank') { const q = sub(m, S.a); return Math.abs(dot(q, S.u)) < PT * .8 && Math.abs(dot(q, S.w)) < PW * .9; } const c = add(S.a, S.dir, clamp(dot(sub(m, S.a), S.dir), 0, S.len)); return H(...sub(m, c)) < .84 * (P.r + S.r);
    }
    const c = segSeg(P.a, P.b, S.a, S.b); if (P.up !== S.up) { const F = P.up ? S : P, s = P.up ? c.t : c.s; if (s * F.len < .28 || (1 - s) * F.len < .28) return false; } return c.d < .4 * (P.r + S.r);
  }
  /** null when it may stand there, else the reason to show */
  check(P) {
    const w = this.world; if (!P || !['log', 'plank', 'door'].includes(P.k)) return 'Unknown piece'; for (const e of [P.a, P.b]) if (!Array.isArray(e) || e.length !== 3 || !e.every(Number.isFinite) || Math.abs(e[0]) > HALF - 6 || Math.abs(e[2]) > HALF - 6) return 'Out of bounds';
    if (P.k === 'door') { const l = lengthOf(P); if (!(l > .7 && l < 2.3 && P.h > 1.3 && P.h <= 2.3) || Math.abs(P.a[1] - P.b[1]) > .3) return 'That opening does not take a door'; } else if (!Number.isInteger(P.q) || P.q < 1 || P.q > 4 || Math.abs(H(...sub(P.b, P.a)) - P.q * QL) > .02) return 'Wrong length'; if (P.k === 'plank' && (!Array.isArray(P.u) || P.u.length !== 3 || !P.u.every(Number.isFinite) || Math.abs(H(...P.u) - 1) > .02 || Math.abs(dot(P.u, norm(sub(P.b, P.a)))) > .03)) return 'A plank needs a flat side'; shape(P);
    if (!P.up && !P.flat && P.k !== 'door' && P.dir[1] ** 2 > .75 && P.k === 'plank') return 'Too steep'; const haven = w.sites.find(s => s.id === 'haven'), n = Math.ceil(P.len / .4), mid = mix(P.a, P.b, .5);
    if (buildingsNear(w, mid[0], mid[2], P.len / 2 + .6).length) { // the map's walls, floors and roofs: lean on them, never through them
      const r = P.k === 'log' ? R * .92 : .025, k = Math.ceil(P.len / .14), ins = P.k === 'log' ? R / P.len : 0, ys = P.k === 'door' ? [.12, P.h / 2, P.h - .12] : [0];
      for (let i = 0; i <= k; i++) { const q = mix(P.a, P.b, ins + (1 - 2 * ins) * i / k); for (const dy of ys) if (solid(w, q[0], q[1] + dy, q[2], r)) return 'A wall is in the way'; }
    }
    for (let i = 0; i <= n; i++) {
      const [x, y, z] = mix(P.a, P.b, i / n), c = w.groundCell(x, z), fb = floorBelow(w, x, y, z), g = fb.y, nd = w.bOf[c] >= 0 ? w.nodeAt(x, z, y) : c; if (haven && Math.abs(c % N - haven.x) < haven.r + 3 && Math.abs((c / N | 0) - haven.z) < haven.r + 3) return 'Haven keeps this ground clear';
      if (y - g < 1.4) { if (w.flags[nd] & NF.WATER) return 'Too wet to build'; if ((w.flags[nd] & NF.BLOCKED) && !w.treeAt.has(c)) return 'Something is in the way'; } if (!P.up && P.k !== 'door' && y + P.r < g + .03 && !(P.sp && fb.kind === 'soil' && Math.min(H(x - P.a[0], z - P.a[2]), H(x - P.b[0], z - P.b[2])) < .5)) return 'It would be buried';
      if (y - g < 9) for (let j = -1; j <= 1; j++) for (let k = -1; k <= 1; k++) { const t = w.treeAt.get(c + j * N + k); if (t === undefined) continue; const T = w.trees[t]; if (H(T.x - x, T.z - z) < .24 * T.s + P.r) return 'A tree is in the way'; }
    }
    if (P.up) { const f = P.a, g = floorBelow(w, f[0], f[1] + .5, f[2]).y; if (f[1] < g - SINK - .25) return 'Too deep'; }
    if (P.k === 'door') for (const S of this.pieces.values()) if (S.k === 'door' && H(S.a[0] - P.a[0], S.a[2] - P.a[2], S.a[1] - P.a[1]) < .8 && H(S.b[0] - P.b[0], S.b[2] - P.b[2]) < .8) return 'A door hangs there already';
    for (const S of this.around(P)) if (this.overlap(P, S)) return 'Another piece is there'; return this.wouldStand(P) ? null : 'Nothing holds it up there';
  }

  // --- planned wood: marked out but not built. It holds nothing and stops nobody
  /** run fn as though the plans stood, so that a plan can rest on a plan */
  withPlans(plans, fn) {
    const added = [];
    for (const p of plans) if (!this.pieces.has(p.id)) { const q = { ...p }; this.add(q, { raster: false }); added.push(q); }
    try { return fn(); } finally { while (added.length) this.remove(added.pop(), { raster: false }); }
  }
  /** does this real piece stand where P was marked out? */
  taken(q, P) { const C = shape({ ...P }); return this.overlap(C, q); }
  /** the plan under the eye that the held wood would fill, or null */
  planAt(plans, held, o, d) {
    const end = add(o, d, 6.2), wall = this.hit(...o, ...end); let best = null, bc = 1e9;
    for (const p of plans) { if (p.k !== held.k || p.q !== held.q) continue; const c = segSeg(p.a, p.b, o, end), score = c.d + c.t * .7; if (c.d < .4 && score < bc && !(wall && wall.f < c.t - .06)) { best = p; bc = score; } }
    return best;
  }

  // --- what would the held piece do here
  /** held {k,q,n}, mode 'lay'|'stand', o eye, d unit view direction, yaw, turn (radians added by the player) -> {piece,label,why,ends} */
  propose(look) {
    const near = (look.plans || []).filter(p => H(p.a[0] - look.o[0], p.a[2] - look.o[2]) < 11); if (!near.length) { const r = this._propose(look); if (r) r.mark = !r.why && r.piece.k !== 'door'; return r; }
    const why = P => { const e = this.check({ ...P }); return e === 'Nothing holds it up there' ? 'Build what is under it first' : e; }, P = this.planAt(near, look.held, look.o, look.d);
    if (P) { const piece = { k: P.k, q: P.q, a: P.a, b: P.b, ...(P.u ? { u: P.u } : {}), ...(look.held.sp ? { sp: 1 } : {}) }; return { piece, label: 'Fill the plan', why: look.feet && this.blocksBody({ ...piece }, look.feet) ? 'You are standing there' : why(piece), cost: 0, plan: P.id, mark: false }; }
    const r = this.withPlans(near, () => this._propose(look)); if (!r) return r;
    r.mark = !r.why && r.piece.k !== 'door'; if (!r.why) r.why = why(r.piece); // it may be marked out on top of a plan before it can be built
    return r;
  }
  _propose({ held, mode, o, d, yaw, turn = 0, feet = null }) {
    const w = this.world, far = 7, hit = this.hit(...o, ...add(o, d, far)); let f = w._raycast(...o, ...add(o, d, far)); if (f < .999) f = this._soil(o, d, far, f); if (hit) f = Math.min(f, hit.f); let A = add(o, d, far * f), open = f >= .999; const px = o[0], pz = o[2], rp = held.k === 'log' ? R : PT / 2; { const dx = A[0] - px, dz = A[2] - pz, l = H(dx, dz); if (l > 4.4 || open) { const k = Math.min(l, 4.4) / (l || 1); A = [px + dx * k, 0, pz + dz * k]; A[1] = floorBelow(w, A[0], o[1] - 1, A[2]).y; } }
    const onPeg = hit && hit.f <= f + 1e-6 && hit.p.peg; let face = !open && (!(hit && hit.f <= f + 1e-6) || onPeg) ? faceAt(w, A, o) : null; if (!face || !isOpening(face.k)) { const t = openingThrough(w, o, d, Math.min(4.6, far * f)); if (t && !(hit && hit.f * far < H(...sub(t.p, o)))) { face = t.F; A = t.p; } } let fw = [Math.sin(yaw + turn), Math.cos(yaw + turn)], want = [-fw[1], fw[0]];
    if (face) { const off = T2 + rp + .015; if (face.d === 1 || face.d === 3) A[0] = face.line + face.nx * off; else A[2] = face.line + face.nz * off; if (!turn) want = [face.ux, face.uz]; } // a wall of the map: work along its face
    const ray = [o, add(o, d, 6.2)], cands = [], len = held.q * QL, pool = [], refY = A[1] + .25; this.near(A[0] - 3.6, A[2] - 3.6, A[0] + 3.6, A[2] + 3.6, p => { if (p.ok) pool.push(p); }); const on = hit && hit.f <= f + 1e-6 ? hit : null;
    const put = (a, b, label, cost, { lo = .25, hi = .75, extra = {}, aim = null, turnK = 0, verb = 0 } = {}) => { const s = aim ? { d: H(aim[0] - A[0], (aim[1] - A[1]) * .5, aim[2] - A[2]) } : segSeg(mix(a, b, lo), mix(a, b, hi), ray[0], ray[1]); let c = cost + s.d + (s.t || 0) * .12; if (turnK) { const l = H(b[0] - a[0], b[2] - a[2]) || 1; c += turnK * (1 - Math.abs((b[0] - a[0]) * want[0] + (b[2] - a[2]) * want[1]) / l); } cands.push({ c, label, p: { k: held.k, q: held.q, a: a.map(r3), b: b.map(r3), ...extra } }); };
    const gy = (x, z, up) => floorBelow(w, x, refY, z).y + up, sinkY = (x, z) => { const f = floorBelow(w, x, refY, z); return f.kind === 'soil' ? f.y - SINK : f.y; }, flats = pool.filter(p => p.flat), logs = flats.filter(p => p.k === 'log'), ups = pool.filter(p => p.up && p.k === 'log');
    /** a piece from start point along a horizontal direction, its far end following the ground */
    const follow = (s, ux, uz, up) => { let e = null, y = gy(s[0] + ux * len, s[2] + uz * len, up); for (let i = 0; i < 4; i++) { const dy = clamp(y - s[1], -len * .6, len * .6), h = Math.sqrt(len * len - dy * dy); e = [s[0] + ux * h, s[1] + dy, s[2] + uz * h]; y = gy(e[0], e[2], up); } return e; };
    const fix = (a, b) => { const v = norm(sub(b, a)); return add(a, v, len); }; // exact length
    if (mode === 'stand' && held.k === 'log') {
      const post = (x, z, y, label, cost) => { const a = [x, y, z], b = [x, y + len, z]; put(a, b, label, cost, { aim: [x, A[1], z] }); };
      if (!on || on.p.up) post(A[0], A[2], sinkY(A[0], A[2]), floorBelow(w, A[0], refY, A[2]).kind === 'soil' ? 'Stand it in the ground' : 'Stand it on the floor', .42);
      for (const S of ups) {
        const dx = A[0] - S.a[0], dz = A[2] - S.a[2], l = H(dx, dz) || 1; let ux = dx / l, uz = dz / l; const row = ups.find(q => q !== S && H(q.a[0] - S.a[0], q.a[2] - S.a[2]) < .5);
        if (S.earth === true && l < .95) { if (row) { const rx = S.a[0] - row.a[0], rz = S.a[2] - row.a[2], q = H(rx, rz); if (Math.abs(ux * rx + uz * rz) / q > .75) { const g = Math.sign(ux * rx + uz * rz); ux = rx / q * g; uz = rz / q * g; } } post(S.a[0] + ux * D * .985, S.a[2] + uz * D * .985, sinkY(S.a[0] + ux * D, S.a[2] + uz * D), 'Stand it tight beside the last', -.15); }
        if (S.earth === true && Math.abs(l - SPAN) < .6) { let ang = null; for (const q of pool) { const v = q.up ? (q !== S && q.earth === true && H(q.a[0] - S.a[0], q.a[2] - S.a[2]) > 1 ? [q.a[0] - S.a[0], q.a[2] - S.a[2]] : null) : q.flat ? [q.dir[0], q.dir[2]] : null; if (!v) continue; const b = Math.atan2(v[0], v[1]), t = Math.atan2(ux, uz); for (let k = 0; k < 4; k++) { let e = t - b - k * Math.PI / 2; e = Math.atan2(Math.sin(e), Math.cos(e)); if (Math.abs(e) < .3 && (ang === null || Math.abs(e) < Math.abs(ang.e))) ang = { e, v: t - e }; } } if (ang) { ux = Math.sin(ang.v); uz = Math.cos(ang.v); } const x = S.a[0] + ux * SPAN, z = S.a[2] + uz * SPAN; post(x, z, sinkY(x, z), 'Stand it one log away', -.1); }
        if (!S.sp && S.b[1] > A[1] - .3) put([...S.b], add(S.b, [0, len, 0]), 'Stand it on the post', .1, { aim: on && on.p === S && on.s > S.len - .5 ? A : [S.b[0], S.b[1] + .4, S.b[2]] });
      }
      if (on && !on.p.up && on.p.k !== 'door') { const S = on.p, y = q => S.a[1] + S.dir[1] * q + (S.k === 'plank' ? PT / 2 : R), spots = S.k === 'plank' ? [] : [NOTCH, S.len / 2, S.len - NOTCH]; let s = clamp(on.s, .1, S.len - .1), bd = .42; if (S.k === 'log') for (const id of S.on.keys()) { const q = this.pieces.get(id); if (q?.up) spots.push(dot(sub(q.b, S.a), S.dir)); } for (const q of spots) if (Math.abs(q - on.s) < bd) { bd = Math.abs(q - on.s); s = q; } const c = add(S.a, S.dir, s); put([c[0], y(s), c[2]], [c[0], y(s) + len, c[2]], S.k === 'plank' ? 'Stand it on the floor' : 'Stand it on the log', 0, { aim: A }); }
      if (on && on.p.k === 'plank') { const y = this.surface(A[0], A[2], A[1] + .2); if (y > -1e8) put([A[0], y, A[2]], [A[0], y + len, A[2]], 'Stand it on the floor', -.05, { aim: A }); }
    } else {
      const wide = held.k === 'plank' ? PW : D;
      if (!on) { const h = len / 2, a = [A[0] - want[0] * h, 0, A[2] - want[1] * h]; a[1] = gy(a[0], a[2], rp - .03); let b = follow(a, want[0], want[1], rp - .03); let up = 0; for (let i = 1; i < 6; i++) { const q = mix(a, b, i / 6); up = Math.max(up, gy(q[0], q[2], rp - .05) - q[1]); } a[1] += up; b = add(b, [0, up, 0]); const v = norm(sub(b, a)), u = norm(cross(cross(v, [0, 1, 0]), v)); put(a, b, 'Lay it on the ground', .62, { aim: A, extra: held.k === 'plank' ? { u } : {} }); }
      if (held.k === 'log') {
        for (const S of logs) { // course on course, sliding by quarters when the lengths differ
          let ridge = 0; if (!S.earth) for (const id of S.on.keys()) if (this.pieces.get(id)?.up) ridge = .22; // on a beam or ridge people mean the floor or the roof first
          for (let k = Math.min(0, S.q - held.q); k <= Math.max(0, S.q - held.q); k++) { let a = add(S.a, S.dir, k * QL), b = add(a, S.dir, len), g = 0; do { a = add(a, [0, D, 0]); b = add(b, [0, D, 0]); } while (++g < 14 && pool.some(q => q.flat && q.k === 'log' && this.overlap(shape({ k: 'log', q: held.q, a, b }), q))); put(a, b, g > 1 || S.under.size || !S.earth ? 'Lay the next course' : 'Stack it on the log', .02 + (on && on.p === S ? -.12 : 0) + g * .015 + ridge, { lo: .05, hi: .95 }); }
          for (const e of [0, 1]) {
            const E = e ? S.b : S.a, out = e ? 1 : -1, ux = S.dir[0] * out, uz = S.dir[2] * out, l = H(ux, uz) || 1, soil = !!S.earth && E[1] - R - this.ground(E[0], E[2]) < .3;
            { const b = soil ? follow(E, ux / l, uz / l, R - .03) : add(E, S.dir, out * len); put([...E], fix(E, b), 'Carry the line on', .16, { turnK: .15 }); }
            const X = add(S.a, S.dir, e ? S.len - NOTCH : NOTCH); for (const g of [-1, 1]) for (const lift of [R, -R]) { // notched corner, half a course up or down
              const nx = -uz / l * g, nz = ux / l * g, a = [X[0] - nx * NOTCH, X[1] + lift, X[2] - nz * NOTCH]; let y = a[1]; const fx = X[0] + nx * (len - NOTCH), fz = X[2] + nz * (len - NOTCH), low = gy(fx, fz, R - .03); if (y < low || (soil && lift < 0)) y = low;
              const T = logs.find(q => q !== S && Math.abs(q.dir[0] * nx + q.dir[2] * nz) < .35 && [q.a, q.b].some(v => H(v[0] - fx, v[2] - fz) < .5) && Math.abs(q.a[1] - S.a[1]) < .25); if (T) { const s = clamp((fx - T.a[0]) * T.dir[0] + (fz - T.a[2]) * T.dir[2], 0, T.len); y = T.a[1] + T.dir[1] * s + lift; }
              if (Math.abs(y - a[1]) > .7) continue; put(a, fix(a, [fx, y, fz]), 'Notch it over the corner', .1 + (lift < 0 ? .04 : 0) + (T ? -.08 : 0), { turnK: .1 });
            }
          }
        }
        for (let i = 0; i < ups.length; i++) for (let j = i + 1; j < ups.length; j++) {
          const S = ups[i], T = ups[j], dx = T.b[0] - S.b[0], dz = T.b[2] - S.b[2], l = H(dx, dz); if (l < Math.max(.6, len * .4) || l > len - .1) continue; const c = mix(S.b, T.b, .5), v = norm([dx, T.b[1] - S.b[1], dz]);
          if (!S.sp && !T.sp && Math.abs(S.b[1] - T.b[1]) < .55) { const m = add(c, [0, R, 0]); put(add(m, v, -len / 2), add(m, v, len / 2), 'Lay it across the posts', -.05, { lo: .1, hi: .9 }); }
          const g = this.ground(c[0], c[2]), y = segSeg(S.a, S.b, ...ray).x[1]; if (on && (on.p === S || on.p === T) && y > g + .3 && y < Math.min(S.b[1], T.b[1]) - .15) { const nx = -dz / l, nz = dx / l, q = (px - c[0]) * nx + (pz - c[2]) * nz > 0 ? 1 : -1, m = [c[0] + nx * q * D * .97, y, c[2] + nz * q * D * .97], h = [dx / l, 0, dz / l]; put(add(m, h, -len / 2), add(m, h, len / 2), 'Lash it across the posts', .2, { lo: .2, hi: .8 }); }
        }
        if (held.q <= 2) for (const P of ups) for (const id of P.under) { // a brace from the post up to what it carries
          const S = this.pieces.get(id); if (!S?.flat || S.k !== 'log') continue; const h = len / Math.SQRT2, s = dot(sub(P.b, S.a), S.dir); for (const g of [-1, 1]) { const q = s + g * (h + .1); if (q < .1 || q > S.len - .1) continue; const top = add(S.a, S.dir, q), b = [top[0], top[1] - R - .03, top[2]], u = [S.dir[0] * g, 0, S.dir[2] * g], a = add([b[0], b[1] - h, b[2]], norm(u), -h); put(a, fix(a, b), 'Brace the corner', -.05, { lo: .3, hi: .7 }); }
        }
      }
      const topped = p => { for (const id of p.under) { const q = this.pieces.get(id); if (q && !q.up && q.k === 'log' && Math.abs(dot(q.dir, p.dir)) > .97) return true; } return false; }, beams = pool.filter(p => p.k === 'log' && !p.up && !topped(p)); for (let i = 0; i < beams.length; i++) for (let j = i + 1; j < beams.length; j++) {
        const S = beams[i], T0 = beams[j], sg = dot(S.dir, T0.dir); if (Math.abs(sg) < .97) continue; const c = segSeg(S.a, S.b, ...ray), ta = clamp(dot(sub(c.x, T0.a), T0.dir), 0, T0.len), tp = add(T0.a, T0.dir, ta), gap = sub(tp, c.x), hz = norm(cross(S.dir, [0, 1, 0])), sep = Math.abs(dot(gap, hz)); if (sep < .5) continue;
        const side = Math.sign(dot(gap, hz)), v = norm(sub(gap, S.dir.map(x => x * dot(gap, S.dir)))), span = H(...sub(gap, S.dir.map(x => x * dot(gap, S.dir))));
        const bridged = Math.abs(v[1]) < .16 && span < len - .06 && span > len * .28;
        if (bridged && !S.flat && !T0.flat && S.earth && T0.earth && Math.abs(S.dir[1]) < .9 && Math.abs(Math.sin(turn)) < .7) { // two logs leaned up side by side from the ground: steps across them. Turned a quarter, a board lies along the slope instead
          const up = S.a[1] <= S.b[1], low = up ? S.a : S.b, dir = up ? S.dir : S.dir.map(x => -x), drop = R * .6 / H(S.dir[0], S.dir[2]), /* notched into the two logs, not perched on them */ foot = gy(low[0], low[2], 0), hz2 = norm([v[0], 0, v[2]]), at = Math.round((segSeg(low, add(low, dir, S.len), ...ray).x[1] - foot - STAIR_LIFT) / STAIR);
          for (const q of [0, -1, 1]) { const k = at + q, s = (foot + STAIR_LIFT + k * STAIR - rp - drop - low[1]) / dir[1]; if (k < 1 || s < .15 || s > S.len - .1) continue; const on1 = add(low, dir, s), far1 = dot(sub(add(on1, v, span), T0.a), T0.dir); if (far1 < 0 || far1 > T0.len) continue; const m = add(add(on1, v, span / 2), [0, drop, 0]); put(add(m, hz2, -len / 2), add(m, hz2, len / 2), 'Set it as a step', q ? .1 : -.04, { lo: .2, hi: .8, extra: held.k === 'plank' ? { u: [0, 1, 0] } : {} }); }
        } else if (bridged) { // across two: floor, joist or roof cover
          const n = norm(cross(S.dir, v)), up = n[1] < 0 ? n.map(x => -x) : n; const s0 = Math.max(0, Math.min(dot(sub(T0.a, S.a), S.dir), dot(sub(T0.b, S.a), S.dir))), s1 = Math.min(S.len, Math.max(dot(sub(T0.a, S.a), S.dir), dot(sub(T0.b, S.a), S.dir))); if (s1 - s0 < wide * .8) continue;
          const kk = Math.floor((s1 - s0 + .02) / wide), pad = (s1 - s0 - kk * wide) / 2, mr = segSeg(add(S.a, v, span / 2), add(S.b, v, span / 2), ...ray); for (const q of [0, -1, 1]) { const k = clamp(Math.floor((mr.s * S.len - s0 - pad) / wide) + q, 0, kk - 1), m = add(add(add(S.a, S.dir, s0 + pad + (k + .5) * wide), v, span / 2), up, R + rp); put(add(m, v, -len / 2), add(m, v, len / 2), S.flat ? (held.k === 'plank' ? 'Peg it down as floor' : 'Lay it across the beams') : 'Peg it on the rafters', q ? .12 : .03, { lo: .1, hi: .9, extra: held.k === 'plank' ? { u: up.map(r3) } : {} }); }
        }
        const [U, V] = gap[1] > 0 ? [T0, S] : [S, T0], rise = Math.abs(gap[1]); if (held.k === 'log' && S.flat && T0.flat && rise > .35 && rise < 2.6 && sep < 2.7) { // rafter from ridge to plate
          const s = clamp(Math.round((segSeg(U.a, U.b, ...ray).s * U.len - NOTCH) / .7) * .7 + NOTCH, NOTCH, U.len - NOTCH), top = add(U.a, U.dir, s), t = clamp(dot(sub(top, V.a), V.dir), 0, V.len), bot = add(V.a, V.dir, t), dn = norm(sub(bot, top)); if (H(...sub(bot, top)) > len - .02 || Math.abs(dn[1]) > .9) continue; let nn = cross(U.dir, dn); if (nn[1] < 0) nn = nn.map(x => -x); nn = norm(nn); const a = add(top, nn, D - .02), b = add(a, dn, len); put(a, b, 'Lean it as a rafter', -.02, { lo: .1, hi: .7 });
        }
      }
      for (const S of beams) { // climbing log or ramp up to something raised
        if (!S.flat) continue; const c = segSeg(S.a, S.b, ...ray), top = c.x, sx = -S.dir[2], sz = S.dir[0], g = Math.sign((px - top[0]) * sx + (pz - top[2]) * sz) || 1, rise = top[1] + R + rp - gy(top[0] + sx * g * 1.5, top[2] + sz * g * 1.5, 0); if (rise < .75 || rise > len * .95) continue;
        const run = Math.sqrt(Math.max(.01, len * len - rise * rise)), rest = rise > run * .9 ? .08 : -.12, b = [top[0] + sx * g * rest, top[1] + R + rp, top[2] + sz * g * rest] /* a steep one rests against the near shoulder: run past the top and it would go through what it leans on */, q = [b[0] + sx * g * run, 0, b[2] + sz * g * run]; q[1] = gy(q[0], q[2], rp * .4); const a = fix(b, q), v = norm(sub(b, a)); put(a, b, held.k === 'plank' ? 'Lean it as a ramp' : rise / run > 1 ? 'Lean it as a climbing log' : 'Lean it as a ramp', .3, { lo: .05, hi: .6, turnK: -.12, extra: held.k === 'plank' ? { u: norm(cross(cross(v, [0, 1, 0]), v)).map(r3) } : {} });
      }
      if (face && (!on || onPeg)) for (const O of openingsOn(w, face)) { // bar a doorway or board up a window of the map's own buildings, from either side
        const W = O.len, cx = (O.a[0] + O.b[0]) / 2, cz = (O.a[1] + O.b[1]) / 2; const off = T2 + rp + .015, ox = cx + face.nx * off, oz = cz + face.nz * off, h = len / 2, vh = held.k === 'log' ? R : PW / 2, step = held.k === 'log' ? D : PW + .08, top = O.y0 + O.hi + .05;
        const y0 = O.kind === 'door' ? Math.max(floorBelow(w, ox, O.y0 + .5, oz).y, O.y0 - .6) + vh : O.y0 + O.lo - .04 + vh, extra = held.k === 'plank' ? { u: [face.nx, 0, face.nz] } : {};
        if (len >= W + .2 && len <= W + 2.5) for (let y = y0; y - vh < top; y += step) { const a = [ox - face.ux * h, y, oz - face.uz * h], b = [ox + face.ux * h, y, oz + face.uz * h], S = shape({ k: held.k, q: held.q, a, b, ...extra }); if (pool.some(q => this.overlap(S, q))) continue;
          put(a, b, held.k === 'log' ? (O.kind === 'door' ? 'Bar the doorway' : 'Bar the window') : O.kind === 'door' ? 'Board up the doorway' : 'Board up the window', -.35, { lo: .1, hi: .9, extra }); break; }
        if (held.k === 'plank') { // boards stood side by side over the gap: any width, foot on the sill or the ground, top nailed above the opening
          const ax = O.a[0] + face.nx * off, az = O.a[1] + face.nz * off, vx = (O.b[0] - O.a[0]) / W, vz = (O.b[1] - O.a[1]) / W, foot = O.kind === 'door' ? floorBelow(w, ox, O.y0 + .5, oz).y : O.y0 + O.lo - .1, need = O.y0 + O.hi + .1 - foot; if (len < need - .03 || len > need + 1.6) continue;
          const sa = clamp((A[0] - ax) * vx + (A[2] - az) * vz, 0, W), order = Array.from({ length: Math.floor((W + .01) / PW) }, (_, i) => (i + .5) * PW + (W - Math.floor((W + .01) / PW) * PW) / 2).sort((p, q) => Math.abs(p - sa) - Math.abs(q - sa));
          for (const s of order) { const a = [ax + vx * s, foot, az + vz * s], b = [a[0], foot + len, a[2]], ex = { u: [face.nx, 0, face.nz] }, S = shape({ k: 'plank', q: held.q, a, b, ...ex }); if (pool.some(q => this.overlap(S, q))) continue; put(a, b, O.kind === 'door' ? 'Board up the doorway' : 'Board up the window', -.3, { aim: [a[0], A[1], a[2]], extra: ex }); break; }
        }
      }
      if (held.k === 'log' && held.sp && held.q <= 2 && !on) { const fb = floorBelow(w, A[0], refY, A[2]); if (fb.kind === 'soil') { const t = .68, a = [A[0] - fw[0] * .2, fb.y - .38, A[2] - fw[1] * .2], v = [fw[0] * Math.sin(t), Math.cos(t), fw[1] * Math.sin(t)]; put(a, add(a, v, len), 'Drive it in as a stake', -.12, { aim: A, extra: { sp: 1 } }); } } // leaning away from you, towards whatever comes
      if (held.k === 'plank' && held.q === 4 && held.n >= 4) for (const p of this.openings(A)) cands.push({ c: segSeg(add(mix(p.a, p.b, .5), [0, .3, 0]), add(mix(p.a, p.b, .5), [0, p.h - .3, 0]), ...ray).d - .3, label: 'Hang a door here', p });
    }
    cands.sort((a, b) => a.c - b.c); this.lastCands = cands; let first = null; for (const c of cands.slice(0, 24)) { if (c.c > 1.05 && first) break; const e = feet && this.blocksBody(c.p, feet) ? 'You are standing there' : this.check(c.p); if (!e) return { piece: c.p, label: c.label, why: null, cost: c.c }; if (!first) first = { piece: c.p, label: c.label, why: e, cost: c.c }; } return first;
  }
  /** world rays stop at cell borders; find where this one really enters the ground */
  _soil(o, d, far, f) { let lo = Math.max(0, f - 1.5 / far), hi = f; const under = t => { const p = add(o, d, far * t); return p[1] < this.ground(p[0], p[2]); }; if (!under(hi) || under(lo)) return f; for (let i = 0; i < 12; i++) { const m = (lo + hi) / 2; if (under(m)) hi = m; else lo = m; } return hi; }
  /** would the piece appear inside someone? */
  blocksBody(P, a, r = .3) { const lo = a.y + STEP, hi = a.y + 1.7; if (P.k === 'door') { const s = segSeg(P.a, P.b, [a.x, P.a[1], a.z], [a.x, P.a[1] + .01, a.z]); return s.d < r && P.a[1] < hi && P.a[1] + P.h > lo; } const ux = P.b[0] - P.a[0], uz = P.b[2] - P.a[2], L2 = ux * ux + uz * uz, t = L2 > .01 ? clamp(((a.x - P.a[0]) * ux + (a.z - P.a[2]) * uz) / L2, 0, 1) : 0, rp = P.k === 'log' ? R : PT / 2, up = L2 <= .01, y = P.a[1] + (P.b[1] - P.a[1]) * t, y0 = up ? Math.min(P.a[1], P.b[1]) : y - rp, y1 = up ? Math.max(P.a[1], P.b[1]) : y + rp; return y1 > lo && y0 < hi && H(a.x - P.a[0] - ux * t, a.z - P.a[2] - uz * t) < r + (P.k === 'log' ? R : PW / 2) - .04; }
  /** gaps between jambs that a door would close, near a point */
  openings(A) {
    const logs = [], ups = [], out = []; this.near(A[0] - 3, A[2] - 3, A[0] + 3, A[2] + 3, p => { if (p.k !== 'log' || !p.ok) return; if (p.up) ups.push(p); else if (p.flat) logs.push(p); });
    const tryIt = (a, b) => { const l = H(b[0] - a[0], b[2] - a[2]); if (l < .75 || l > 2.2) return; const mx = (a[0] + b[0]) / 2, mz = (a[2] + b[2]) / 2, base = Math.max(this.ground(mx, mz), Math.min(this.surface(mx, mz, Math.min(a[1], b[1]) + .3), 1e9)), y = Number.isFinite(base) ? base : this.ground(mx, mz); if (this.hit(a[0] + (b[0] - a[0]) * .1, y + 1, a[2] + (b[2] - a[2]) * .1, b[0] - (b[0] - a[0]) * .1, y + 1, b[2] - (b[2] - a[2]) * .1)) return; const up = this.hit(mx, y + .2, mz, mx, y + 3.2, mz), h = Math.min(2.15, up ? .2 + up.f * 3 - .03 : 2.15); if (h < 1.45 || out.some(o => H(o.a[0] - a[0], o.a[2] - a[2]) < .2 && H(o.b[0] - b[0], o.b[2] - b[2]) < .2)) return; out.push({ k: 'door', q: 4, a: [a[0], y + .03, a[2]].map(r3), b: [b[0], y + .03, b[2]].map(r3), h: r3(h) }); };
    // a gap too wide for one door takes two, each hinged on its own side and meeting in the middle: a gate
    const span = (a, b) => { const l = H(b[0] - a[0], b[2] - a[2]); if (l <= 2.2) tryIt(a, b); else if (l <= 4.4) { const m = mix(a, b, .5); tryIt(a, m); tryIt(b, m); } };
    for (let i = 0; i < logs.length; i++) for (let j = 0; j < logs.length; j++) { const S = logs[i], T = logs[j]; if (i === j || Math.abs(dot(S.dir, T.dir)) < .985 || Math.abs(S.a[1] - T.a[1]) > .3 || S.id > T.id) continue; const v = sub(T.a, S.a), off = Math.abs(v[0] * S.dir[2] - v[2] * S.dir[0]); if (off > .15) continue; let best = null; for (const p of [S.a, S.b]) for (const q of [T.a, T.b]) { const l = H(p[0] - q[0], p[2] - q[2]); if (!best || l < best.l) best = { l, p, q }; } span(best.p, best.q); }
    for (let i = 0; i < ups.length; i++) for (let j = i + 1; j < ups.length; j++) { const S = ups[i].a, T = ups[j].a, l = H(T[0] - S[0], T[2] - S[2]); if (l < 1.1 || l > 4.7) continue; const ux = (T[0] - S[0]) / l * R, uz = (T[2] - S[2]) / l * R; span([S[0] + ux, S[1] + 1, S[2] + uz], [T[0] - ux, T[1] + 1, T[2] - uz]); } return out;
  }
}

function rayLog(o, d, p) {
  const u = p.dir, m = sub(o, p.a), du = dot(d, u), mu = dot(m, u), A = dot(d, d) - du * du, C = dot(m, m) - mu * mu - R * R; if (C < 0 && mu > 0 && mu < p.len) return null; // starts inside
  if (A > 1e-9) { const b = dot(d, m) - du * mu, q = b * b - A * C; if (q >= 0) { const t = (-b - Math.sqrt(q)) / A, s = mu + du * t; if (t >= 0 && t <= 1 && s >= 0 && s <= p.len) return { f: t, s }; } }
  if (Math.abs(du) > 1e-9) for (const s of du > 0 ? [0] : [p.len]) { const t = (s - mu) / du; if (t < 0 || t > 1) continue; const x = add(m, d, t); if (dot(x, x) - s * s <= R * R) return { f: t, s }; } return null;
}
function rayBox(o, d, p) { // planks and doors
  let ax, c, h; if (p.k === 'door') { if (p.open) return null; const w = norm([p.b[0] - p.a[0], 0, p.b[2] - p.a[2]]); ax = [w, [0, 1, 0], [-w[2], 0, w[0]]]; c = add(mix(p.a, p.b, .5), [0, p.h / 2, 0]); h = [p.len / 2, p.h / 2, .04]; } else { ax = [p.dir, p.u, p.w]; c = mix(p.a, p.b, .5); h = [p.len / 2, PT / 2, PW / 2]; }
  const m = sub(o, c); let lo = 0, hi = 1; for (let i = 0; i < 3; i++) { const a = dot(m, ax[i]), b = dot(d, ax[i]); if (Math.abs(b) < 1e-9) { if (Math.abs(a) > h[i]) return null; continue; } let t0 = (-h[i] - a) / b, t1 = (h[i] - a) / b; if (t0 > t1) [t0, t1] = [t1, t0]; lo = Math.max(lo, t0); hi = Math.min(hi, t1); if (lo > hi) return null; } if (lo <= 0) return null; return { f: lo, s: dot(add(m, d, lo), ax[0]) + h[0] };
}

// --- the axe
/** what a blow at s metres along a piece would begin: {m:'cross'|'split'|'spike', at, blows}. at = quarters from the a end */
export function cutAt(p, s) {
  const len = p.q * QL; if (p.k === 'door') return null; if (p.k === 'log' && p.up && !p.sp && s > len - .75) return { m: 'spike', at: 0, blows: BLOWS.spike };
  const end = Math.min(s, len - s); if (p.k === 'log' && !p.up && (p.q === 1 || end < .3)) return { m: 'split', at: 0, blows: BLOWS.split }; if (p.q < 2) return null; return { m: 'cross', at: clamp(Math.round(s / QL), 1, p.q - 1), blows: BLOWS.cross };
}
/** ends after a cut. Mass in = mass out, always. */
export function cutPiece(p, m, at) {
  const piece = (k, q, a, b, x = {}) => ({ k, q, a: a.map(r3), b: b.map(r3), ...x });
  if (m === 'spike') return [{ ...piece('log', p.q, p.a, p.b), sp: 1 }];
  if (m === 'cross') { const c = mix(p.a, p.b, at / p.q), u = p.u ? { u: p.u } : {}; return [piece(p.k, at, p.a, c, u), { ...piece(p.k, p.q - at, c, p.b, u), ...(p.sp ? { sp: 1 } : {}) }]; }
  if (m === 'split') { const v = norm(sub(p.b, p.a)), w = norm(cross(v, Math.abs(v[1]) > .9 ? [1, 0, 0] : [0, 1, 0])), u = norm(cross(w, v)); return [0, 1, 2, 3].map(i => { const o = add(w.map(x => x * (i - 1.5) * .3), u, -R + .04); return piece('plank', p.q, add(p.a, o), add(p.b, o), { u: u.map(r3) }); }); } return null;
}
/** the courses of a wall that a doorway or window at this spot goes through, top first: [{p, from, to}] quarters to take out */
export function openingAt(T, p, s, kind) {
  if (!p || p.k !== 'log' || !p.flat || p.q < 3) return null; const from = p.q === 4 ? 1 : 1, to = p.q - 1, c = add(p.a, p.dir, (from + to) / 2 * QL), g = Math.max(T.ground(c[0], c[2]), Math.min(1e9, T.surface(c[0] - p.dir[2] * .6, c[2] + p.dir[0] * .6, p.a[1] - 3))), base = Math.max(g, T.ground(c[0], c[2])), col = [];
  T.near(c[0] - .1, c[2] - .1, c[0] + .1, c[2] + .1, q => { if (q.k !== 'log' || !q.flat || Math.abs(dot(q.dir, p.dir)) < .985) return; const t = dot(sub(c, q.a), q.dir), o = add(q.a, q.dir, t); if (t < 0 || t > q.len || H(o[0] - c[0], o[2] - c[2]) > .15) return; col.push({ p: q, y: o[1] - base, t }); }); col.sort((a, b) => a.y - b.y); if (col.length < 2) return null;
  const [lo, hi] = kind === 'door' ? [-1, 2.02] : [.75, 1.72], list = []; for (const q of col) { if (q.y < lo || q.y > hi || q === col[col.length - 1]) continue; const mid = Math.round(q.t / QL), w = (to - from) / 2, a = Math.round(q.t / QL - w), b = a + (to - from); if (q.p.q < 3 || a < 1 || b > q.p.q - 1) continue; list.push({ p: q.p, from: a, to: b }); } if (!list.length) return null;
  const h = (to - from) / 2 * QL, ys = col.filter(q => q.y >= lo && q.y <= hi && q !== col[col.length - 1]).map(q => q.y); return { list: list.reverse(), tall: col.length, c, h, dir: p.dir, y0: base + Math.max(0, Math.min(...ys) - R), y1: base + Math.max(...ys) + R };
}
export const cutOut = (p, from, to) => { const at = i => mix(p.a, p.b, i / p.q).map(r3); return { keep: [{ k: 'log', q: from, a: at(0), b: at(from) }, { k: 'log', q: p.q - to, a: at(to), b: at(p.q) }], out: { k: 'log', q: to - from, a: at(from), b: at(to) } }; };
/** a log or plank lying free: its two ends */
export function looseEnds(l) { const h = l.q * QL / 2, c = Math.cos(l.pit || 0), v = [Math.sin(l.yaw) * c, Math.sin(l.pit || 0), Math.cos(l.yaw) * c]; return [add([l.x, l.y, l.z], v, -h), add([l.x, l.y, l.z], v, h)]; }
export function hitLoose(list, o, d, far) { let best = null; for (const l of list) { const [a, b] = looseEnds(l), c = segSeg(a, b, o, add(o, d, far)), r = l.k === 'log' ? R + .06 : .16; if (c.d < r && (!best || c.t < best.f)) best = { f: c.t, l, s: c.s * l.q * QL }; } return best; }
