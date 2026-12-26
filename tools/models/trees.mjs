// Trees: real trunks/branches, foliage as cards baked from the full-resolution scans, and a cross-billboard for distance.
import path from 'node:path';
import fs from 'node:fs';
import { Matrix4, Vector3, Quaternion, CatmullRomCurve3 } from 'three';
import { readGltf, bounds } from '../lib/gltf.mjs';
import { loadImage, keyBlack, orthoRender, webp } from '../lib/atlas.mjs';
import { merge, xform } from '../lib/propkit.mjs';
import { simplify, compact, Bin } from '../lib/geo.mjs';
import { rng, noise3 } from '../lib/noise3.mjs';
const v = (x, y, z) => new Vector3(x, y, z);
const src = (K, id) => readGltf(path.join(K.src, 'ph', 'models', id, id + '.gltf'));
async function withImages(prims) { const c = new Map(); for (const p of prims) { if (!p.mat.map) continue; if (!c.has(p.mat.map)) { let im = await loadImage(p.mat.map); if (p.mat.alpha !== 'OPAQUE') im = keyBlack(im); c.set(p.mat.map, im); } p.img = c.get(p.mat.map); p.cut = p.mat.alpha !== 'OPAQUE'; } return prims; }
async function save(K, name, r, desat = 0) { if (desat) for (let i = 0, d = r.rgba; i < d.length; i += 4) { const l = d[i] * .3 + d[i + 1] * .59 + d[i + 2] * .11; for (let k = 0; k < 3; k++) d[i + k] += (l - d[i + k]) * desat; } const f = n => path.join(K.out, 'tex', n), a = `${name}_m.webp`, b = `${name}_n.webp`; K.keep = [...(K.keep || []), a, b]; await webp(r.rgba, r.w, r.h, 4, f(a), { q: 84 }); await webp(r.normal, r.w, r.h, 3, f(b), { q: 84 }); return { map: 'tex/' + a, normal: 'tex/' + b }; }
class Mesh { constructor() { this.ao = 1; this.col = []; this.pos = []; this.nrm = []; this.uv = []; this.index = []; } vert(p, n, u, w) { this.pos.push(p.x, p.y, p.z); this.nrm.push(n.x, n.y, n.z); this.uv.push(u, w); this.col.push(this.ao, this.ao, this.ao); return this.pos.length / 3 - 1; } quad(a, b, c, d) { this.index.push(a, b, c, a, c, d); } get prim() { return { pos: Float32Array.from(this.pos), nrm: Float32Array.from(this.nrm), uv: Float32Array.from(this.uv), col: Float32Array.from(this.col), index: Uint32Array.from(this.index) }; } }
// tapered bark tube along points, uv in metres so bark tiles
export function tube(m, pts, r0, r1, sides, rough = 0, seed = 0, tile = .8) {
  const c = new CatmullRomCurve3(pts), n = Math.max(2, pts.length * 2 - 1), rings = []; let up = v(.123, .5, .86), len = 0, last = pts[0];
  for (let i = 0; i <= n; i++) { const t = i / n, p = c.getPoint(t), d = c.getTangent(t), x = up.clone().cross(d).normalize(), y = d.clone().cross(x); up = y; len += p.distanceTo(last); last = p; const r = r0 + (r1 - r0) * Math.pow(t, .8), ring = []; for (let k = 0; k <= sides; k++) { const a = (k % sides) / sides * Math.PI * 2, nn = x.clone().multiplyScalar(Math.cos(a)).addScaledVector(y, Math.sin(a)), q = 1 + rough * (noise3(Math.cos(a) * 1.7 + 9, p.y * 1.3, Math.sin(a) * 1.7, seed) - .5); ring.push(m.vert(p.clone().addScaledVector(nn, r * q), nn, k / sides * Math.max(1, Math.round(r0 * 6.3 / tile)), len / tile)); } rings.push(ring); }
  for (let i = 0; i < n; i++) for (let k = 0; k < sides; k++) m.quad(rings[i][k], rings[i][k + 1], rings[i + 1][k + 1], rings[i + 1][k]);
}
// a drooping card: base at p, growing along d for len, width w; normals lean outwards from the crown axis for soft light
function card(m, p, d, side, len, w, droop, segs, uvr, centre, lift = .35, ao = null) {
  let a, b, q = p.clone(), dir = d.clone(); const step = len / segs, [u0, v0, u1, v1] = uvr;
  for (let i = 0; i <= segs; i++) { const t = i / segs, out = q.clone().sub(centre).normalize(), face = side.clone().cross(dir).normalize(); if (face.y < 0) face.negate(); const n = face.lerp(out, .62); n.y += lift; n.normalize(); m.ao = ao ? ao(q, t) : 1; const l = m.vert(q.clone().addScaledVector(side, -w / 2), n, u0, v1 + (v0 - v1) * t), r = m.vert(q.clone().addScaledVector(side, w / 2), n, u1, v1 + (v0 - v1) * t); if (i) { m.quad(a, b, r, l); m.quad(b, a, l, r); } a = l; b = r; dir = dir.clone().add(v(0, -droop / segs, 0)).normalize(); q = q.addScaledVector(dir, step); }
  m.ao = 1;
}
const barkMat = (t, tint) => { const f = (a, k) => `tex/${a}_${k}`; return { ready: true, name: 'bark', ...t, repeat: true, color: tint }; };
function barkTex(K, id) { const d = path.join(K.src, 'ph', 'textures', id), g = n => path.join(d, n + '.jpg'); return { map: K.texture(g('diff'), 'map', 1024), normal: K.texture(g('nor'), 'normal', 1024), arm: K.texture(g('arm'), 'arm', 512) }; }
// billboard baked from the finished near LOD
async function impostor(K, name, prims, size) {
  const b = bounds(prims), hw = Math.max(-b.min[0], b.max[0], -b.min[2], b.max[2]) * 1.02, H = b.max[1], y0 = Math.min(0, b.min[1]), w = 512, hh = (H - y0) / 2, px = 1024, m = new Mesh();
  const view = (right, dir) => orthoRender(prims, { right, up: [0, 1, 0], dir, cx: 0, cy: y0 + hh, halfW: hw, halfH: hh, w: px / 2, h: px, ss: 2, shade: d => .62 + .38 * Math.min(1, Math.max(0, (d + hw * .6) / (hw * 1.4))) });
  const A = view([1, 0, 0], [0, 0, 1]), B = view([0, 0, -1], [1, 0, 0]), rgba = Buffer.alloc(px * px * 4), nm = Buffer.alloc(px * px * 3); for (let y = 0; y < px; y++) for (const [q, o] of [[A, 0], [B, px / 2]]) { q.rgba.copy(rgba, (y * px + o) * 4, y * px / 2 * 4, (y + 1) * px / 2 * 4); q.normal.copy(nm, (y * px + o) * 3, y * px / 2 * 3, (y + 1) * px / 2 * 3); }
  for (const [r, u0, u1, n, fl] of [[v(1, 0, 0), 0, .5, v(0, .85, .53), 0], [v(1, 0, 0), 0, .5, v(0, .85, -.53), 1], [v(0, 0, -1), .5, 1, v(.53, .85, 0), 0], [v(0, 0, -1), .5, 1, v(-.53, .85, 0), 1]]) { const a = m.vert(r.clone().multiplyScalar(-hw).setY(y0), n, u0, 1), b2 = m.vert(r.clone().multiplyScalar(hw).setY(y0), n, u1, 1), c = m.vert(r.clone().multiplyScalar(hw).setY(H), n, u1, 0), d = m.vert(r.clone().multiplyScalar(-hw).setY(H), n, u0, 0); if (fl) m.quad(b2, a, d, c); else m.quad(a, b2, c, d); }
  const t = await save(K, name + '_far', { rgba, normal: nm, w: px, h: px }); return { prim: m.prim, mat: { ready: true, name: name + '_far', map: t.map, alphaTest: .35, foliage: true, impostor: true, rough: .95, metal: 0, env: .55 } };
}
function finish(K, name, lodPrims, dist, far, size) { // lodPrims: [[{prim,mat}...]...]
  const bin = new Bin(), lods = lodPrims.map((ps, i) => { const mats = ps.map(p => K.material(p.mat)); const g = merge(ps.map(p => p.prim)); let k = 0; if (ps.length > 1) g.groups = ps.map((p, j) => { const r = [k, p.prim.index.length, j]; k += p.prim.index.length; return r; }); return { geo: bin.geo(g), mats, dist: dist[i] }; });
  lods.push({ geo: bin.geo(far.prim), mats: [K.material(far.mat)], dist: dist[lodPrims.length] }); return K.write(name, bin, lods, size, { tree: true });
}
async function conifer(K, name, o) {
  const one = await withImages(src(K, o.id).filter(p => o.nodes.test(p.node))), all = [], put = (x, y, a, k) => { for (const p of one) all.push(xform(p, new Matrix4().makeTranslation(x, y, 0).multiply(new Matrix4().makeRotationZ(a)).multiply(new Matrix4().makeRotationY(a * 3 + y * 5)).scale(v(k, k, k)))); }; put(0, .78, .06, .42); // one long shoot with side shoots
  for (let i = 0; i < 9; i++) { const y = .10 + i * .082, sd = i % 2 ? 1 : -1; put(sd * .008, y, -sd * (1.12 - i * .055), .50 - Math.abs(i - 3) * .028); }
  { const T = new Mesh(); tube(T, [v(0, -.02, 0), v(.01, .4, 0), v(0, .85, 0)], .011, .004, 6); all.push({ ...T.prim, mat: one[0].mat, img: one[0].img, cut: false }); }
  const b = bounds(all), cx = (b.min[0] + b.max[0]) / 2, hw = Math.max(b.max[0] - cx, cx - b.min[0]) * 1.03, hh = b.size[1] / 2 * 1.02, pr = all.map(p => ({ ...p, tint: o.tint }));
  const r = orthoRender(pr, { right: [1, 0, 0], up: [0, 1, 0], dir: [0, 0, 1], cx, cy: b.min[1] + b.size[1] / 2, halfW: hw, halfH: hh, w: 1024, h: 1024, ss: 3, shade: d => .55 + .45 * Math.min(1, Math.max(0, (d - b.min[2]) / b.size[2] * 1.5)) }), card_t = await save(K, name + '_branch', r, .38), aspect = hw / hh;
  const bark = barkMat(barkTex(K, o.bark), o.barkTint), leaf = { ready: true, name: name + '_foliage', ...card_t, alphaTest: .38, foliage: true, rough: .95, metal: 0, env: .55 };
  const build = (dens, segs, sides, twigs, wide) => {
    const R = rng(o.seed), T = new Mesh(), F = new Mesh(), H = o.h, pts = Array.from({ length: 7 }, (_, i) => v((R() - .5) * .22 * (i ? 1 : 0), H * i / 6 - (i ? 0 : .3), (R() - .5) * .22 * (i ? 1 : 0))), axis = new CatmullRomCurve3(pts); tube(T, pts, o.r, .02, sides, .25, o.seed);
    { const flare = [v(0, -.25, 0), v(0, .12, 0), v(0, .55, 0)]; tube(T, flare, o.r * 1.55, o.r * 1.0, sides, .5, o.seed + 1); }
    let y = o.first * H, ang = 0; const RB = rng(o.seed + 7);
    while (y < H * .985) {
      const t = (y / H - o.first) / (1 - o.first), shade = (q, k) => (.24 + .76 * Math.pow(k, .8)) * (.72 + .28 * t), prof = o.profile(t), n = Math.max(3, Math.round((o.whorl * (1 - t * .45)) * dens));
      for (let k = 0; k < n; k++) {
        ang += 2.39996 + (RB() - .5) * .5; const len = Math.max(.35, prof * o.spread * (.72 + RB() * .5)), up = o.pitch(t) + (RB() - .5) * .28, d = v(Math.cos(ang) * Math.cos(up), Math.sin(up), Math.sin(ang) * Math.cos(up)), p = axis.getPoint(Math.min(1, (y + (RB() - .5) * .3) / H)), centre = v(0, y - .8, 0), bare = Math.min(len * o.bare, 1.4), side = d.clone().cross(v(0, 1, 0)).normalize();
        if (RB() < o.gap) continue; const roll = (RB() - .5) * .9; side.applyAxisAngle(d, roll);
        if (bare > .15 && twigs) tube(T, [p, p.clone().addScaledVector(d, bare * .6), p.clone().addScaledVector(d, bare + len * .35).add(v(0, -.05 * len, 0))], .012 + len * .010, .006, 3, 0, 0);
        const base = p.clone().addScaledVector(d, bare), w = len * aspect * o.fat * wide; card(F, base, d, side, len, w, o.droop, segs, [0, 0, 1, 1], centre, .35, shade); if (twigs) card(F, base, d, side.clone().applyAxisAngle(d, 1.25), len * .9, w * .8, o.droop, segs, [1, 0, 0, 1], centre, .35, shade);
      } y += o.step * (1 - t * .5) / Math.sqrt(dens) * (.8 + RB() * .4);
    }
    card(F, v(axis.getPoint(.93).x, H * .93, axis.getPoint(.93).z), v(0, 1, 0), v(1, 0, 0), H * .1, H * .1 * aspect, 0, 1, [0, 0, 1, 1], v(0, H * .8, 0)); card(F, v(axis.getPoint(.93).x, H * .93, axis.getPoint(.93).z), v(0, 1, 0), v(0, 0, 1), H * .1, H * .1 * aspect, 0, 1, [0, 0, 1, 1], v(0, H * .8, 0));
    for (let i = 0; i < T.pos.length / 3; i++) { const k = T.pos[i * 3 + 1] > o.first * H ? .5 : .95; T.col[i * 3] = T.col[i * 3 + 1] = T.col[i * 3 + 2] = k; }
    return [{ prim: T.prim, mat: bark }, { prim: F.prim, mat: leaf }];
  };
  const l0 = build(1, 3, 12, true, 1), l1 = build(.62, 2, 7, false, 1.35), l2 = build(.3, 1, 5, false, 1.9), img = await loadImage(path.join(K.out, card_t.map)), bi = await loadImage(path.join(K.src, 'ph', 'textures', o.bark, 'diff.jpg'), 512), bs = l0.map((q, i) => ({ ...q.prim, img: i ? img : bi, cut: !!i })), bb = bounds(bs), far = await impostor(K, name, bs);
  return finish(K, name, [l0, l1, l2], [0, 26, 60, 120], far, bb.size);
}
function pieces(p) { // connected-component id per vertex
  const key = new Map(), id = new Int32Array(p.pos.length / 3); for (let i = 0; i < id.length; i++) { const k = `${Math.round(p.pos[i * 3] * 2e3)},${Math.round(p.pos[i * 3 + 1] * 2e3)},${Math.round(p.pos[i * 3 + 2] * 2e3)}`; let q = key.get(k); if (q === undefined) key.set(k, q = key.size); id[i] = q; }
  const par = Int32Array.from({ length: key.size }, (_, i) => i), f = i => { while (par[i] !== i) i = par[i] = par[par[i]]; return i; }; for (let i = 0; i < p.index.length; i += 3) { const a = f(id[p.index[i]]); par[f(id[p.index[i + 1]])] = a; par[f(id[p.index[i + 2]])] = a; }
  return id.map(f);
}
async function broadleaf(K, name) { // the scanned jacaranda, re-foliaged with clusters baked from its own leaves
  const s = .56, all = src(K, 'jacaranda_tree').map(p => xform(p, new Matrix4().makeScale(s, s, s))); await withImages(all); const wood = all.filter(p => !/leaves/.test(p.mat.name)), leaf = all.filter(p => /leaves/.test(p.mat.name)), L = merge(leaf), tint = [1.0, .86, .62];
  // cluster leaves on a grid, remember centre and spread
  const cell = .95, C = new Map(); for (let i = 0; i < L.index.length; i += 9) { const a = L.index[i] * 3, k = [0, 1, 2].map(c => Math.floor(L.pos[a + c] / cell)).join(','), q = C.get(k) || C.set(k, { n: 0, p: v(0, 0, 0), tri: [] }).get(k); q.n++; q.p.add(v(L.pos[a], L.pos[a + 1], L.pos[a + 2])); }
  const cl = [...C.values()].map(q => ({ n: q.n, p: q.p.divideScalar(q.n) })).filter(q => q.n > 12).sort((a, b) => b.n - a.n), big = cl.filter(q => q.p.y > 4).slice(0, 4), tiles = 2, px = 1024, rgba = Buffer.alloc(px * px * 4), nm = Buffer.alloc(px * px * 3), r = cell * .82;
  const leafId = pieces(L), keep = id => noise3(id * 7.31, id * 1.7, .5, 77) > .55;
  for (let t = 0; t < 4; t++) { const c = big[t].p, idx = []; for (let i = 0; i < L.index.length; i += 3) { const a = L.index[i] * 3; if (keep(leafId[L.index[i]]) && Math.hypot(L.pos[a] - c.x, L.pos[a + 1] - c.y, L.pos[a + 2] - c.z) < r * (.62 + .34 * noise3(L.index[i] * .003, t, 0, 5)) && Math.abs((L.pos[a + 1] - c.y) * .866 + (L.pos[a + 2] - c.z) * .5) < .30) idx.push(L.index[i], L.index[i + 1], L.index[i + 2]); } const g = compact({ ...L, index: idx }, idx), q = orthoRender([{ ...g, img: leaf[0].img, cut: true, tint }], { right: [1, 0, 0], up: [0, .5, -.866], dir: [0, .866, .5], cx: c.x, cy: c.y * .5 - c.z * .866, halfW: r, halfH: r, w: px / 2, h: px / 2, ss: 3, shade: d => .5 + .5 * Math.min(1, Math.max(0, (d - (c.y * .866 + c.z * .5) + r) / (r * 1.5))) }); for (let y = 0; y < px / 2; y++) { const Y = y + (t >> 1) * px / 2, X = (t & 1) * px / 2; q.rgba.copy(rgba, (Y * px + X) * 4, y * px / 2 * 4, (y + 1) * px / 2 * 4); q.normal.copy(nm, (Y * px + X) * 3, y * px / 2 * 3, (y + 1) * px / 2 * 3); } }
  const ct = await save(K, name + '_cluster', { rgba, normal: nm, w: px, h: px }, .32), leafMat = { ready: true, name: name + '_foliage', ...ct, alphaTest: .38, foliage: true, rough: .9, metal: 0, env: .55 }, mid = cl.reduce((q, c) => q.add(c.p), v(0, 0, 0)).divideScalar(cl.length), W = wood.map(p => ({ prim: { pos: p.pos, nrm: p.nrm, uv: p.uv, index: p.index }, mat: { ...p.mat } }));
  const woodLod = (a, b) => W.map(w => ({ mat: w.mat, prim: compact(w.prim, simplify(w.prim, /trunk/.test(w.mat.name) ? a : b, { err: 1, nw: .1, uw: .05, flags: ['Prune', 'Permissive'] })) }));
  const foliage = (keep, size, planes) => { const R = rng(11), F = new Mesh(), sh = q => { const e = Math.hypot((q.x - mid.x) / 6.4, (q.y - mid.y) / 3.1, (q.z - mid.z) / 5.4); return .26 + .74 * Math.min(1, Math.pow(e, 1.5)) * (.8 + .2 * Math.min(1, Math.max(0, (q.y - mid.y) / 3 + .5))); }; for (const c of cl) { if (R() > keep) continue; for (let k = 0; k < planes; k++) { const d = v(R() - .5, R() * .5 - .1, R() - .5).normalize(), sd = d.clone().cross(v(R() - .5, 1, R() - .5)).normalize(), t = Math.floor(R() * 4), z = size * (.8 + R() * .5), u = (t & 1) / 2, w = (t >> 1) / 2; card(F, c.p.clone().addScaledVector(d, -z / 2), d, sd, z, z, .2, 1, [u, w, u + .5, w + .5], mid, .3, sh); } } return { prim: F.prim, mat: leafMat }; };
  console.log(`  ${name}: ${cl.length} leaf clusters`); const l0 = [...woodLod(1800, 3600), foliage(1, 1.5, 3)], l1 = [...woodLod(500, 900), foliage(.8, 1.9, 2)], l2 = [...woodLod(120, 160), foliage(.5, 2.7, 1)], im = await loadImage(path.join(K.out, ct.map)), bs = [...wood, { ...l0.at(-1).prim, img: im, cut: true }], bb = bounds(bs), far = await impostor(K, name, bs);
  return finish(K, name, [l0, l1, l2], [0, 26, 60, 120], far, bb.size);
}
function deadMesh(level, seed) { // recursive limbs; level 0 = near
  const R = rng(seed), T = new Mesh(), sides = [[12, 7, 4, 3], [7, 4, 3], [5, 3]][level], max = sides.length;
  const limb = (p, d, len, r, lv) => {
    const n = lv === 0 ? 6 : lv < 2 ? 4 : 2, pts = [p.clone()]; let q = p.clone(), e = d.clone(); const wob = .16 + lv * .07;
    for (let i = 0; i < n; i++) { e.add(v((R() - .5) * wob * 2, (R() - .42) * wob * 1.3 + (lv ? .03 : .06), (R() - .5) * wob * 2)).normalize(); q = q.clone().addScaledVector(e, len / n); pts.push(q); }
    const broken = lv && R() < .22, r1 = broken ? r * .55 : r * (lv ? .16 : .34); tube(T, pts, r, r1, sides[lv], lv ? .3 : .45, seed + lv, .7); if (lv + 1 >= max) return;
    const c = new CatmullRomCurve3(pts), kids = lv === 0 ? 8 : lv === 1 ? 7 : 5; let a = R() * 6;
    for (let k = 0; k < kids; k++) { const t = lv === 0 ? .30 + .70 * k / (kids - 1) : .22 + .76 * (k + R() * .5) / kids, at = c.getPoint(Math.min(1, t)), ax = c.getTangent(Math.min(1, t)); a += 2.4 + (R() - .5) * .7; const sd = ax.clone().cross(v(Math.cos(a), .2, Math.sin(a))).normalize(), th = .55 + R() * .5, nd = ax.clone().multiplyScalar(Math.cos(th)).addScaledVector(sd, Math.sin(th)).normalize(), rr = (r + (r1 - r) * Math.pow(t, .8)) * (.5 + R() * .22); limb(at.addScaledVector(nd, -rr * .5), nd, len * (lv === 0 ? .62 : .52) * (1.15 - t * .5) * (.75 + R() * .5), rr, lv + 1); }
  };
  limb(v(0, -.3, 0), v(.05, 1, .03).normalize(), 7.6, .25, 0); tube(T, [v(0, -.3, 0), v(0, .1, 0), v(.02, .7, .01)], .42, .24, sides[0], .9, seed + 5, .7); return T.prim;
}
async function dead(K, name) { const id = 'bark_willow', mat = barkMat(barkTex(K, id), [.72, .69, .66]), im = await loadImage(path.join(K.src, 'ph', 'textures', id, 'diff.jpg'), 512), L = [0, 1, 2].map(l => deadMesh(l, 21)), bs = [{ ...L[0], img: im, tint: [.72, .69, .66] }], far = await impostor(K, name, bs); return finish(K, name, L.map(prim => [{ prim, mat }]), [0, 26, 60, 120], far, bounds(bs).size); }
export default {
  tree_pine: (K, n) => conifer(K, n, { id: 'pine_sapling_small', nodes: /_a$/, bark: 'pine_bark', barkTint: [.8, .76, .74], h: 15, r: .21, seed: 3, first: .30, whorl: 4.6, step: .40, spread: 2.9, fat: 1.25, bare: .35, droop: .18, gap: .16, profile: t => Math.pow(Math.sin(Math.PI * Math.min(1, .22 + t * .80)), .75), pitch: t => .02 + t * .75, tint: [1.12, 1.12, .95] }),
  tree_fir: (K, n) => conifer(K, n, { id: 'fir_sapling', nodes: /_a$/, bark: 'bark_brown_02', barkTint: [.7, .68, .66], h: 16.5, r: .22, seed: 9, first: .07, whorl: 5.6, step: .36, spread: 3.0, fat: 1.15, bare: .06, droop: .5, gap: .12, profile: t => .10 + .92 * Math.pow(1 - t, .85), pitch: t => -.16 + t * .75, tint: [.88, .90, .86] }),
  tree_broadleaf: broadleaf, tree_dead: dead,
};
