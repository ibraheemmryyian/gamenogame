// What timber meets in the map itself: the walls, floors and roofs of its buildings.
// Pure and shared, like shared/timber.js: the ghost, the server's check, support and the dead's paths all ask these.
// A building is solid where its walls, floor slabs, foundation and roof are; its doors and windows are holes at their real heights.
// See docs/plans/2026-12-26-timber-building.md, "Building anywhere".
import { N, HALF, FLOOR_H, WALL_T, DOOR_H, SILL_H, WIN_TOP, EDGE, NF, DX, DZ } from './constants.js';

export const T2 = WALL_T / 2, SLAB = .2, RAIL_H = 1.05;
/** gable roofs, rise over run, as client/src/render/facade.js draws them. Every other type has a flat roof you can build on */
export const ROOF_PITCH = { house: .62, cabin: .7, barn: .75, barracks: .22, warehouse: .2 };
const OPENING = new Set([EDGE.DOOR, EDGE.DOOR_OPEN, EDGE.DOORWAY, EDGE.WINDOW, EDGE.WINDOW_BROKEN]);
const isWin = k => k === EDGE.WINDOW || k === EDGE.WINDOW_BROKEN;
export const isOpening = k => OPENING.has(k);
/** the solid height bands [y0,y1] of one storey's cell edge, from the storey's floor */
export function bands(k) {
  if (k === EDGE.OPEN) return []; if (k === EDGE.RAIL) return [[0, RAIL_H]];
  if (k === EDGE.DOOR || k === EDGE.DOOR_OPEN || k === EDGE.DOORWAY) return [[DOOR_H, FLOOR_H]]; if (isWin(k)) return [[0, SILL_H], [WIN_TOP, FLOOR_H]];
  return [[0, FLOOR_H]]; // walls, and an opening someone boarded with a blueprint
}
/** what an edge is underneath any timber that closes it */
export const baseKind = (w, n, d) => { const T = w.timber, o = T === null ? undefined : T.owned.get(n * 4 + d); return o !== undefined && o.orig !== undefined ? o.orig : w.edges[n * 4 + d]; };

export const roofPitch = b => ROOF_PITCH[b.type] || 0;
/** top of the roof over x,z (inside the footprint) */
export function roofY(b, x, z) {
  const p = roofPitch(b); if (!p) return b.topY; const ax = b.w >= b.d, run = (ax ? b.d : b.w) / 2, off = ax ? z + HALF - b.z - b.d / 2 : x + HALF - b.x - b.w / 2; return b.topY + p * Math.max(0, run - Math.abs(off));
}
export function inside(b, x, z, m = 0) { const lx = x + HALF - b.x, lz = z + HALF - b.z; return lx > -m && lz > -m && lx < b.w + m && lz < b.d + m; }
/** buildings whose footprint comes within m of x,z */
export function buildingsNear(w, x, z, m) {
  const out = [], x0 = Math.floor(x + HALF - m), x1 = Math.floor(x + HALF + m), z0 = Math.floor(z + HALF - m), z1 = Math.floor(z + HALF + m);
  for (let j = z0; j <= z1; j++) for (let i = x0; i <= x1; i++) { if (i < 0 || j < 0 || i >= N || j >= N) continue; const b = w.bOf[j * N + i]; if (b >= 0 && !out.includes(b)) out.push(b); } return out.map(i => w.buildings[i]);
}
const storeyOf = (b, y) => Math.floor((y - b.baseY) / FLOOR_H);
const node = (w, b, f, gx, gz) => w.bnode(b, f, gx - b.x, gz - b.z);
/** squared distance in plan from x,z to the border segment on side d of cell gx,gz */
function toBorder(gx, gz, d, x, z) {
  const X = gx - HALF, Z = gz - HALF; let ax, az, bx, bz; if (d === 0) { ax = X; az = Z; bx = X + 1; bz = Z; } else if (d === 2) { ax = X; az = Z + 1; bx = X + 1; bz = Z + 1; } else if (d === 1) { ax = X + 1; az = Z; bx = X + 1; bz = Z + 1; } else { ax = X; az = Z; bx = X; bz = Z + 1; }
  const ux = bx - ax, uz = bz - az, t = Math.max(0, Math.min(1, (x - ax) * ux + (z - az) * uz)), px = ax + ux * t - x, pz = az + uz * t - z; return px * px + pz * pz;
}

/** does a ball of radius r at x,y,z cut into any building? */
export function solid(w, x, y, z, r) {
  for (const b of buildingsNear(w, x, z, r + T2)) if (solidIn(w, b, x, y, z, r)) return true; return false;
}
export function solidIn(w, b, x, y, z, r, eps = .03) {
  const roof = b.topY, flat = !roofPitch(b);
  if (inside(b, x, z)) {
    if (y - r < b.baseY - eps && y + r > b.baseY - 3) return true; // the floor slab and the foundation under it
    if (!flat && y - r < roofY(b, x, z) - eps && y + r > roof - SLAB) return true;
    if (y - r < roof - eps && y + r > roof - SLAB + eps) return true; // the roof slab
    if (y > b.baseY && y < roof) { // floors between storeys: the slab under storey f+1 is [floor(f+1) - SLAB, floor(f+1)]
      const gx = Math.floor(x + HALF), gz = Math.floor(z + HALF);
      for (let f = 1; f < b.floors; f++) { const fy = b.baseY + f * FLOOR_H; if (y - r < fy - eps && y + r > fy - SLAB + eps && !(w.flags[node(w, b, f, gx, gz)] & NF.HOLE)) return true; }
    }
  }
  if (y + r < b.baseY || y - r > roof) return false;
  const rr = (r + T2 - eps) ** 2, gx0 = Math.max(b.x, Math.floor(x + HALF - r - T2)), gx1 = Math.min(b.x + b.w - 1, Math.floor(x + HALF + r + T2)), gz0 = Math.max(b.z, Math.floor(z + HALF - r - T2)), gz1 = Math.min(b.z + b.d - 1, Math.floor(z + HALF + r + T2));
  const f0 = Math.max(0, storeyOf(b, y - r)), f1 = Math.min(b.floors - 1, storeyOf(b, y + r));
  for (let f = f0; f <= f1; f++) { const fy = b.baseY + f * FLOOR_H, lo = y - r - fy, hi = y + r - fy;
    for (let gz = gz0; gz <= gz1; gz++) for (let gx = gx0; gx <= gx1; gx++) { const n = node(w, b, f, gx, gz); for (let d = 0; d < 4; d++) {
      const k = baseKind(w, n, d); if (k === EDGE.OPEN) continue; if (toBorder(gx, gz, d, x, z) >= rr) continue; for (const [a, c] of bands(k)) if (hi > a + eps && lo < c - eps) return true;
    } }
  }
  return false;
}

/** what a piece's underside at x,y,z can rest on: {y, kind: 'soil'|'floor'|'roof'} where y is the surface at or below y (+ a little) */
export function floorBelow(w, x, y, z) {
  const c = w.groundCell(x, z), bi = w.bOf[c]; if (bi < 0) return { y: w.heightAt(x, z), kind: 'soil' }; const b = w.buildings[bi];
  if (y >= b.topY - .05) return roofPitch(b) ? { y: roofY(b, x, z), kind: 'slope' } : { y: b.topY, kind: 'roof' };
  let f = Math.max(0, Math.min(b.floors - 1, storeyOf(b, y + .05))); const gx = c % N, gz = c / N | 0; while (f > 0 && (w.flags[node(w, b, f, gx, gz)] & NF.HOLE)) f--; return { y: b.baseY + f * FLOOR_H, kind: 'floor', b, f };
}
/** the nav node of the place a point is in (ground cell outdoors, the storey indoors) */
export function nodeAt(w, x, y, z) { return w.nodeAt(x, z, y); }

/**
 * The building face a point on (or just in front of) a wall belongs to, seen from `from`:
 * {b, f, n (node on the viewer's side or the wall's own cell), d (direction from the wall's cell to the viewer), nx, nz (normal towards the viewer), ux, uz (along), line (the border coordinate), y0 (storey floor)}
 */
export function faceAt(w, p, from) {
  let best = null; for (const b of buildingsNear(w, p[0], p[2], .4)) { if (p[1] < b.baseY - .2 || p[1] > b.topY + .1) continue; const f = Math.max(0, Math.min(b.floors - 1, storeyOf(b, p[1]))), gx = Math.floor(p[0] + HALF), gz = Math.floor(p[2] + HALF);
    for (let j = -1; j <= 1; j++) for (let i = -1; i <= 1; i++) { const cx = gx + i, cz = gz + j; if (cx < b.x || cz < b.z || cx >= b.x + b.w || cz >= b.z + b.d) continue; const n = node(w, b, f, cx, cz);
      for (let d = 0; d < 4; d++) { const k = baseKind(w, n, d); if (k === EDGE.OPEN || k === EDGE.RAIL) continue; const s = Math.sqrt(toBorder(cx, cz, d, p[0], p[2])); if (s > T2 + .25) continue;
        const nx = DX[d], nz = DZ[d], line = d === 1 || d === 3 ? cx - HALF + (d === 1 ? 1 : 0) : cz - HALF + (d === 2 ? 1 : 0), side = (d === 1 || d === 3 ? from[0] - line : from[2] - line) * (nx + nz) > 0 ? 1 : -1; // the viewer is on the outside of this edge (side 1) or inside the wall's cell
        const sc = s - (side > 0 ? 0 : .01); if (!best || sc < best.s) best = { s: sc, b, f, cx, cz, d, k, nx: nx * side, nz: nz * side, ux: -nz, uz: nx, line, y0: b.baseY + f * FLOOR_H };
      } } }
  return best;
}
/** runs of openings along the wall line of a face, as [{t0,t1,k,cells}] in metres along (ux,uz) from the face's cell corner, at its storey */
export function openingsOn(w, F, reach = 3) {
  const { b, f, d } = F, alongX = d === 0 || d === 2, out = []; let run = null;
  const at = i => alongX ? [F.cx + i, F.cz] : [F.cx, F.cz + i];
  for (let i = -reach; i <= reach; i++) { const [cx, cz] = at(i); let k = -1; if (cx >= b.x && cz >= b.z && cx < b.x + b.w && cz < b.z + b.d) k = baseKind(w, node(w, b, f, cx, cz), d);
    const kind = isOpening(k) ? (isWin(k) ? 'window' : 'door') : null; if (kind && run && run.kind === kind && run.i1 === i - 1) { run.i1 = i; run.ks.push(k); continue; } if (run) out.push(run); run = kind ? { kind, i0: i, i1: i, ks: [k] } : null; }
  if (run) out.push(run);
  return out.map(r => { const [ax, az] = at(r.i0), [bx, bz] = at(r.i1); const x0 = (alongX ? ax : ax) - HALF, z0 = az - HALF, len = r.i1 - r.i0 + 1; // the gap, from jamb to jamb
    const a = alongX ? [x0, F.line] : [F.line, z0], b2 = alongX ? [bx + 1 - HALF, F.line] : [F.line, bz + 1 - HALF]; return { kind: r.kind, a, b: b2, len, ks: r.ks, y0: F.y0, lo: r.kind === 'door' ? 0 : SILL_H, hi: r.kind === 'door' ? DOOR_H : WIN_TOP }; });
}
/** the first door or window of a building a sight line passes through, within `far` metres: {F, p} or null. Rays see through openings, so a look at a window lands behind it */
export function openingThrough(w, o, d, far) {
  if (!buildingsNear(w, o[0], o[2], far + 1).length) return null;
  for (let t = .3; t < far; t += .07) { const p = [o[0] + d[0] * t, o[1] + d[1] * t, o[2] + d[2] * t], F = faceAt(w, p, o); if (!F || F.s > T2 + .05 || !isOpening(F.k)) continue; const h = p[1] - F.y0; if (isWin(F.k) ? h > SILL_H - .1 && h < WIN_TOP + .1 : h > -.1 && h < DOOR_H + .1) return { F, p }; }
  return null;
}
