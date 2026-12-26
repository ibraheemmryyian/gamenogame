// Procedural modelling: curved, bevelled primitives with world-scale UVs, plus SVG-painted material sets.
import path from 'node:path';
import sharp from 'sharp';
import * as THREE from 'three';
import { RoundedBoxGeometry } from 'three/addons/geometries/RoundedBoxGeometry.js';
import { xform, merge } from './propkit.mjs';
import { webp } from './atlas.mjs';
import { noise3 } from './noise3.mjs';
import { smoothNormals } from './geo.mjs';
export const M4 = (p = [0, 0, 0], r = [0, 0, 0], s = 1) => new THREE.Matrix4().compose(new THREE.Vector3(...p), new THREE.Quaternion().setFromEuler(new THREE.Euler(...r.map(d => d * Math.PI / 180), 'XYZ')), Array.isArray(s) ? new THREE.Vector3(...s) : new THREE.Vector3(s, s, s));
export function prim(geo, mat, m) { const g = geo, P = g.attributes.position.array, n = P.length / 3, o = { pos: Float32Array.from(P), nrm: Float32Array.from(g.attributes.normal.array), uv: g.attributes.uv ? Float32Array.from(g.attributes.uv.array) : new Float32Array(n * 2), index: g.index ? Uint32Array.from(g.index.array) : Uint32Array.from({ length: n }, (_, i) => i), mat }; return m ? xform(o, m) : o; }
// box-projected uv in metres / tile; triangles get their own vertices only where the projection axis changes
export function boxUV(p, tile = 1) {
  const pos = [], nrm = [], uv = [], index = [], key = new Map();
  for (let t = 0; t < p.index.length; t += 3) {
    const n = [0, 0, 0]; for (let k = 0; k < 3; k++) for (let c = 0; c < 3; c++) n[c] += p.nrm[p.index[t + k] * 3 + c]; const a = n.map(Math.abs), ax = a[0] >= a[1] && a[0] >= a[2] ? 0 : a[1] >= a[2] ? 1 : 2, sg = n[ax] < 0 ? -1 : 1;
    for (let k = 0; k < 3; k++) { const i = p.index[t + k], id = i * 6 + ax * 2 + (sg > 0 ? 1 : 0); let j = key.get(id); if (j === undefined) { key.set(id, j = pos.length / 3); const x = p.pos[i * 3], y = p.pos[i * 3 + 1], z = p.pos[i * 3 + 2]; pos.push(x, y, z); nrm.push(p.nrm[i * 3], p.nrm[i * 3 + 1], p.nrm[i * 3 + 2]); uv.push(...(ax === 0 ? [-z * sg / tile, -y / tile] : ax === 1 ? [x / tile, z * sg / tile] : [x * sg / tile, -y / tile])); } index.push(j); }
  }
  return { ...p, pos: Float32Array.from(pos), nrm: Float32Array.from(nrm), uv: Float32Array.from(uv), index: Uint32Array.from(index) };
}
export const rbox = (w, h, d, r, mat, m, seg = 2, tile = .5) => boxUV(prim(new RoundedBoxGeometry(w, h, d, seg, Math.min(r, w / 2.01, h / 2.01, d / 2.01)), mat, m), tile);
export const lathe = (pts, seg, mat, m, tile = 0) => { const g = new THREE.LatheGeometry(pts.map(p => new THREE.Vector2(...p)), seg), p = prim(g, mat, m); return tile ? boxUV(p, tile) : p; }; // [radius, y]
export const cyl = (r0, r1, h, seg, mat, m, bev = Math.min(r0, r1, h) * .12, tile = .3) => lathe([[0, 0], [r0 - bev, 0], [r0, bev], [r1, h - bev], [r1 - bev, h], [0, h]], seg, mat, m, tile);
export const tubeP = (pts, r, seg, sides, mat, m, tile = .3, closed = false) => boxUV(prim(new THREE.TubeGeometry(new THREE.CatmullRomCurve3(pts.map(p => new THREE.Vector3(...p)), closed), seg, r, sides, closed), mat, m), tile);
// outline in the z(right)/y(up) plane extruded along x and bevelled: gun receivers, stocks, blades
export function profile(pts, width, bevel, mat, { curve = false, holes = [], tile = .3, seg = 2, m } = {}) {
  const S = new THREE.Shape(); if (curve) { S.setFromPoints(new THREE.CatmullRomCurve3(pts.map(p => new THREE.Vector3(p[0], p[1], 0)), true, 'catmullrom', .35).getPoints(pts.length * 5).map(p => new THREE.Vector2(p.x, p.y))); } else pts.forEach((p, i) => i ? S.lineTo(...p) : S.moveTo(...p));
  for (const h of holes) { const H = new THREE.Path(); if (h.r) H.absarc(h.c[0], h.c[1], h.r, 0, Math.PI * 2); else h.forEach((p, i) => i ? H.lineTo(...p) : H.moveTo(...p)); S.holes.push(H); }
  const g = new THREE.ExtrudeGeometry(S, { depth: Math.max(1e-4, width - bevel * 2), bevelEnabled: true, bevelThickness: bevel, bevelSize: bevel, bevelOffset: -bevel, bevelSegments: seg, curveSegments: 10 }); g.translate(0, 0, -width / 2 + bevel);
  // shape x -> world +z, shape y -> +y, extrusion -> x
  let p = prim(g, mat); p = xform(p, new THREE.Matrix4().makeBasis(new THREE.Vector3(0, 0, 1), new THREE.Vector3(0, 1, 0), new THREE.Vector3(-1, 0, 0))); if (m) p = xform(p, m); return boxUV(p, tile);
}
export const at = (p, m) => xform(p, m);
// tiling Poly Haven set as a material
export function tileMat(K, id, o = {}) { const d = path.join(K.src, 'ph', 'textures', id), f = n => path.join(d, n + '.jpg'); return { ready: true, name: id, map: K.texture(f('diff'), 'map', 1024, o.tune), normal: K.texture(f('nor'), 'normal', 1024), arm: K.texture(f('arm'), 'arm', 512), repeat: true, ...o, tune: undefined }; }
export const plain = (color, rough, metal = 0, o = {}) => ({ ready: true, name: 'plain', color, rough, metal, ...o });
// colour + height + roughness/metal painted from SVG strings; height becomes a normal map
export async function painted(K, name, w, h, { color, height, arm, depth = 2, alphaTest, post, warp = 0, clean = false }, o = {}) {
  const r = async (svg, blur = 0) => { let s = sharp(Buffer.from(`<svg xmlns="http://www.w3.org/2000/svg" width="${w}" height="${h}" viewBox="0 0 ${w} ${h}">${svg}</svg>`)); if (blur) s = s.blur(blur); return s.ensureAlpha().raw().toBuffer(); };
  const [c, z, a] = await Promise.all([r(color), height ? r(`<rect width="${w}" height="${h}" fill="#808080"/>` + height, .8) : null, arm ? r(`<rect width="${w}" height="${h}" fill="rgb(255,200,0)"/>` + arm, .6) : null]), n = Buffer.alloc(w * h * 3), am = Buffer.alloc(w * h * 3), H = new Float32Array(w * h);
  for (let i = 0; i < w * h; i++) { H[i] = z ? z[i * 4] / 255 : .5; am[i * 3] = a ? a[i * 4] : 255; am[i * 3 + 1] = a ? a[i * 4 + 1] : 200; am[i * 3 + 2] = a ? a[i * 4 + 2] : 0; }
  if (warp) { // ragged edges for stains, paint chips and drips: `color` is drawn over `clean` through a noise-warped lookup
    const src = Buffer.from(c), under = clean ? await r(clean) : null, S = 512 / w; for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) { const X = x * S, Y = y * S, a = noise3(X * .02, Y * .02, 1, 3) - .5, b = noise3(X * .02, Y * .02, 8, 3) - .5, d = noise3(X * .09, Y * .09, 2, 3) - .5, e = noise3(X * .09, Y * .09, 6, 3) - .5, u = Math.max(0, Math.min(w - 1, Math.round(x + (a * 1.4 + d * .6) * warp))), v = Math.max(0, Math.min(h - 1, Math.round(y + (b * 1.4 + e * .6) * warp))), i = (y * w + x) * 4, j = (v * w + u) * 4, t = src[j + 3] / 255 * (.55 + .9 * noise3(X * .05, Y * .05, 4, 3)); for (let k = 0; k < 3; k++) { const base = under ? under[i + k] : src[j + k]; c[i + k] = under ? base + (src[j + k] - base) * Math.min(1, t) : base; } c[i + 3] = 255; } }
  if (post) post(c, H, am, w, h);
  for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) { const i = y * w + x, dx = (H[y * w + Math.min(w - 1, x + 1)] - H[y * w + Math.max(0, x - 1)]) * depth, dy = (H[Math.min(h - 1, y + 1) * w + x] - H[Math.max(0, y - 1) * w + x]) * depth, l = Math.hypot(dx, dy, 1); n[i * 3] = (-dx / l * .5 + .5) * 255; n[i * 3 + 1] = (-dy / l * .5 + .5) * 255; n[i * 3 + 2] = (1 / l * .5 + .5) * 255; }
  const f = s => `${name}_${s}.webp`, out = s => path.join(K.out, 'tex', f(s)); K.keep = [...(K.keep || []), f('m'), f('n'), f('a')]; await Promise.all([webp(c, w, h, 4, out('m'), { q: 86 }), webp(n, w, h, 3, out('n'), { q: 86, size: w / 2 }), webp(am, w, h, 3, out('a'), { q: 80, size: w / 2 })]);
  return { ready: true, name, map: 'tex/' + f('m'), normal: 'tex/' + f('n'), arm: 'tex/' + f('a'), ...(alphaTest ? { alphaTest } : {}), ...o };
}
export { smoothNormals, merge, xform, THREE };

// fine scratched metal: neutral grey so `color` sets the finish
export function fineMetal(K, o = {}) {
  K.fine ??= painted(K, 'metal_fine', 512, 512, { color: '<rect width="512" height="512" fill="#e8e8e8"/>', post(c, H, a, w, h) {
    const P = (x, y, f, s) => { const X = x / w * f, Y = y / h * f, n = (i, j) => noise3((i + f) % f + .5, (j + f) % f + .5, s, 9); const i = Math.floor(X), j = Math.floor(Y), u = X - i, v = Y - j; return (n(i, j) * (1 - u) + n(i + 1, j) * u) * (1 - v) + (n(i, j + 1) * (1 - u) + n(i + 1, j + 1) * u) * v; };
    for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) { const i = y * w + x, g = P(x, y, 8, 1.5) * .5 + P(x, y, 32, 2.5) * .3 + P(x, y, 128, 3.5) * .2, k = 150 + g * 150; c[i * 4] = c[i * 4 + 1] = c[i * 4 + 2] = Math.min(255, k); H[i] = .5 + (P(x, y, 256, 4.5) - .5) * .10 + (g - .5) * .05; a[i * 3] = 255; a[i * 3 + 1] = Math.min(255, 90 + g * 130); a[i * 3 + 2] = 245; }
    let s = 7; const R = () => (s = (s * 16807) % 2147483647) / 2147483647; for (let n = 0; n < 260; n++) { let x = R() * w, y = R() * h; const t = R() * 6.28, L = 10 + R() * 70, b = R(); for (let k = 0; k < L; k++) { const i = ((y | 0) + h) % h * w + ((x | 0) + w) % w; for (let q = 0; q < 3; q++) c[i * 4 + q] = Math.min(255, c[i * 4 + q] * (1 + .35 * b)); a[i * 3 + 1] = 85; H[i] -= .12 * b; x += Math.cos(t); y += Math.sin(t); } }
  } }); return K.fine.then(m => ({ ...m, repeat: true, name: 'metal_fine', ...o }));
}
