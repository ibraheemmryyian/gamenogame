// Static outdoor things: cars, street furniture, rocks, perimeter fences.
import * as THREE from 'three';
import { HALF, N, EDGE } from '../../../shared/constants.js';
import { RNG, hash32 } from '../../../shared/rng.js';
import { Geo } from './geo.js';
import { L } from './materials.js';
import { patch } from './core.js';

/** A parked car rests on its four wheels: it pitches and rolls with the ground under the axles (up to about 24 degrees),
 *  and rises if the ground under a bumper would cut into the body. H(x, z) = rendered ground height. Returns a column-major
 *  matrix for PropField.add, its basis (right, up, forward) and the ground height under the middle of the car. */
export function carPose(H, x, z, rot, size) {
  const [sx, , sz] = size, s = Math.sin(rot), k = Math.cos(rot), wx = sx * .4, lz = sz * .3, bz = sz * .47;
  const at = (u, v) => H(x + k * u + s * v, z - s * u + k * v);
  const fl = at(-wx, lz), fr = at(wx, lz), rl = at(-wx, -lz), rr = at(wx, -lz);
  // forward and right along the ground, then up = forward x right
  let F = [s * 2 * lz, (fl + fr - rl - rr) / 2, k * 2 * lz], R = [k * 2 * wx, (fr + rr - fl - rl) / 2, -s * 2 * wx];
  const cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]], norm = a => { const l = Math.hypot(...a) || 1; return a.map(q => q / l); };
  let up = norm(cross(F, R)); const MAX = Math.sin(24 * Math.PI / 180), h = Math.hypot(up[0], up[2]); if (h > MAX) { const q = MAX / h; up = [up[0] * q, Math.sqrt(1 - MAX * MAX), up[2] * q]; }
  F = norm(F); const d = F[0] * up[0] + F[1] * up[1] + F[2] * up[2]; F = norm([F[0] - up[0] * d, F[1] - up[1] * d, F[2] - up[2] * d]); R = cross(up, F);
  const mid = (fl + fr + rl + rr) / 4, plane = (u, v) => mid + R[1] * u + F[1] * v; // body plane height above a point in the car's own frame
  let lift = 0; for (const [u, v] of [[-wx, bz], [wx, bz], [-wx, -bz], [wx, -bz], [0, bz], [0, -bz], [-wx, 0], [wx, 0]]) lift = Math.max(lift, at(u, v) - plane(u, v) - .1);
  const y = mid + lift, matrix = [R[0], R[1], R[2], 0, up[0], up[1], up[2], 0, F[0], F[1], F[2], 0, x, y, z, 1];
  return { matrix, basis: [...R, ...up, ...F], ground: H(x, z), y, tilt: Math.acos(Math.min(1, up[1])) };
}

const PAINT = [[.62, .63, .64], [.10, .11, .12], [.30, .06, .05], [.10, .15, .24], [.42, .41, .37], [.16, .20, .16], [.55, .52, .44], [.24, .25, .26]];
export class Scenery {
  constructor(R) {
    const w = R.world, O = R.outdoor, off = (x, z) => R.ground.offset(x, z); this.R = R;
    // under a car almost no sky is visible, which neither the sun shadow nor screen space occlusion can show on an overcast day
    const quad = new THREE.PlaneGeometry(1, 1); quad.rotateX(-Math.PI / 2); O.define('car_shade', [{ geometry: quad, dist: 0, material: patch(new THREE.MeshBasicMaterial({ transparent: true, depthWrite: false, polygonOffset: true, polygonOffsetFactor: -2, polygonOffsetUnits: -2 }), { key: 'shade', vertexPars: 'varying vec2 vQ;', vertexSetup: 'vQ = uv;', fragPars: 'varying vec2 vQ;', fragColor: 'vec2 e = smoothstep(vec2(0.0), vec2(0.34, 0.2), min(vQ, 1.0 - vQ)); diffuseColor = vec4(vec3(0.012), 0.86 * e.x * e.y);' }) }]);
    for (const c of w.cars) {
      const m = O._model(c.model); if (!m) continue; const P = carPose((x, z) => w.heightAt(x, z) + off(x, z), c.x, c.z, c.rot, m.size || [1.8, 1.5, 4.6]);
      if (!O.add(c.model, 0, 0, 0, 0, 1, 1, PAINT[c.tint % 8].map(v => .1 + v * 1.25), P.matrix)) continue;
      // the shade lies in the same tilted plane as the wheels, a touch above the ground
      const [sx, , sz] = m.size || [1.8, 1.5, 4.6], X = sx * 1.22, Z = sz * 1.08, [ax, ay, az, ux, uy, uz, fx, fy, fz] = P.basis, gy = P.ground + .012; O.add('car_shade', 0, 0, 0, 0, 1, 1, null, [ax * X, ay * X, az * X, 0, ux, uy, uz, 0, fx * Z, fy * Z, fz * Z, 0, c.x, gy, c.z, 1]);
    }
    for (const p of w.props) if (p.model !== '_') O.add(p.model, p.x, p.y + off(p.x, p.z), p.z, p.rot, p.s, 1);
    this._fences(R);
  }
  _fences(R) {
    const w = R.world, O = R.outdoor, H = (x, z) => w.heightAt(x, z), def = (n, f, f2) => { const g = new Geo(2048); f(g); const lods = [{ geometry: g.build(), material: R.surfI, dist: 0 }]; if (f2) { const q = new Geo(512); f2(q); lods.push({ geometry: q.build(), material: R.surfI, dist: 45 }); } O.define(n, lods); };
    for (let v = 0; v < 4; v++) { const r = new RNG(v * 71 + 3), lean = r.range(-.03, .03), log = seg => g => { g.mat(L.bark_pine, [0xe0d2c0, 0xc9bba8, 0xe8dccb, 0xb9ac9b][v], 110); g.tube(0, -.7, 0, lean, 2.35, 0, .155, .14, seg, false, .05); g.mat(L.planks, 0xe0c8a4, 60); g.tube(lean, 2.35, 0, lean * 1.1, 2.85, 0, .14, .015, seg, false); }; def('fence_log' + v, log(10), log(5)); }
    def('fence_rail', g => { g.mat(L.bark_pine, 0xc4b6a4, 110); g.tube(-1.02, .7, 0, 1.02, .72, 0, .07, .065, 7); g.tube(-1.02, 1.85, 0, 1.02, 1.83, 0, .07, .065, 7); });
    for (let v = 0; v < 4; v++) def('fence_scrap' + v, g => { const r = new RNG(v * 911 + 7); g.mat(L.rust, 0x9a8c82, 120); for (const x of [-.95, .95]) g.bbox(x - .05, -.7, -.06, x + .05, 2.5 + r.range(0, .3), .04, .01); for (const y of [.5, 1.9]) g.bbox(-1, y, -.09, 1, y + .07, -.03, .008); let x = -1; while (x < .95) { const ww = r.range(.45, .95), e = Math.min(1.03, x + ww), h = r.range(2.2, 2.85), z = r.range(.04, .075); g.mat(r.pick([L.corrugated, L.corrugated, L.rust, L.planks, L.metal]), r.pick([0xb0aaa2, 0x8f9a94, 0xa5836c, 0x9aa0a4, 0x7f8a78]), 190); const t = r.range(-.03, .03); g.frame([1, t, 0, -t, 1, 0, 0, 0, 1, 0, 0, 0]); g.bbox(x, -.3 + r.range(0, .15), z, e, h, z + .02, .004); g.frame(null); x = e - r.range(.02, .1); } g.mat(L.rust, 0x8f827a, 60); for (let i = 0; i < 9; i++) { const a = -1 + i * .25; g.tube(a, 2.75 + Math.sin(i * 2.3) * .07, .02, a + .25, 2.75 + Math.sin((i + 1) * 2.3) * .07, .05, .009, .009, 5, false); } });
    def('fence_concrete', g => { g.mat(L.concrete, 0xaeaca4, 190); const p = [[-.36, -.5], [-.36, .16], [-.13, .42], [-.085, 2.55], [.085, 2.55], [.13, .42], [.36, .16], [.36, -.5]]; for (let i = 0; i < p.length - 1; i++) { const [z0, y0] = p[i], [z1, y1] = p[i + 1]; g.quad(.985, y0, z0, -.985, y0, z0, -.985, y1, z1, .985, y1, z1); } for (const s of [-1, 1]) for (let i = 0; i < 3; i++) { const a = p[i], b = p[i + 1], c = p[6 - i], d = p[7 - i], x = s * .985; s > 0 ? g.quad(x, a[1], d[0], x, a[1], a[0], x, b[1], b[0], x, b[1], c[0]) : g.quad(x, a[1], a[0], x, a[1], d[0], x, b[1], c[0], x, b[1], b[0]); } g.mat(L.rust, 0x7a716b, 60); g.tube(-.5, 2.5, 0, -.5, 2.95, .1, .02, .02, 6); g.tube(.5, 2.5, 0, .5, 2.95, .1, .02, .02, 6); for (let k = 0; k < 28; k++) { const a = k / 28 * 2 - 1, b = (k + 1) / 28 * 2 - 1, f = t => [t, 2.86 + Math.cos(t * 22) * .17, .08 + Math.sin(t * 22) * .17]; g.tube(...f(a), ...f(b), .008, .008, 4, false); } });
    def('gate_post', g => { g.mat(L.bark_pine, 0xc9bba8, 110); g.tube(0, -.8, 0, 0, 3.7, 0, .2, .18, 12, true, .04); });
    for (const f of w.fences) {
      const run = (x0, z0, x1, z1, yaw) => { const len = Math.hypot(x1 - x0, z1 - z0); if (len < .5) return; const ux = (x1 - x0) / len, uz = (z1 - z0) / len;
        if (f.kind === 'log') { const n = Math.round(len / .275); for (let i = 0; i <= n; i++) { const t = i / n * len, X = x0 + ux * t, Z = z0 + uz * t, h = hash32(X * 16 | 0, Z * 16 | 0); O.add('fence_log' + h % 4, X, H(X, Z) + ((h >>> 4 & 31) / 31 - .5) * .22, Z, (h & 63) / 10, .94 + (h >>> 9 & 15) / 120, 1); } }
        const k = Math.max(1, Math.round(len / 2)), sc = len / k / 2; for (let i = 0; i < k; i++) { const t = (i + .5) * len / k, X = x0 + ux * t, Z = z0 + uz * t, h = hash32(X * 8 | 0, Z * 8 | 0, 5), c = Math.cos(yaw), s = Math.sin(yaw), y = H(X, Z), sl = (H(X + ux, Z + uz) - H(X - ux, Z - uz)) / 2; const m = (yy, o) => [c * sc, (c * ux - s * uz) * sl * sc, -s * sc, 0, 0, 1, 0, 0, s, 0, c, 0, X + s * o, yy, Z + c * o, 1];
          if (f.kind === 'log') O.add('fence_rail', 0, 0, 0, 0, 1, 1, null, m(y, -.18)); else O.add(f.kind === 'scrap' ? 'fence_scrap' + h % 4 : 'fence_concrete', 0, 0, 0, 0, 1, 1, null, m(y, 0)); } };
      const X0 = f.x0 - HALF, X1 = f.x1 - HALF, Z0 = f.z0 - HALF, Z1 = f.z1 - HALF; // split each side at its gates
      for (const [dir, a, b, yaw] of [[0, X0, X1, Math.PI], [2, X0, X1, 0], [3, Z0, Z1, -Math.PI / 2], [1, Z0, Z1, Math.PI / 2]]) { let p = a; const gs = f.gates.filter(g => g.dir === dir).map(g => [g.at - HALF, g.at - HALF + g.w]).sort((q, r) => q[0] - r[0]); const at = t => dir === 0 ? [t, Z0] : dir === 2 ? [t, Z1] : dir === 3 ? [X0, t] : [X1, t];
        for (const [s, e] of [...gs, [b, b]]) { run(...at(p), ...at(s), yaw); if (e > s) for (const t of [s, e]) { const [x, z] = at(t); O.add('gate_post', x, H(x, z), z, 0, 1, 1); } p = e; } }
    }
  }
}
