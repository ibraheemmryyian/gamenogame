// Builds one dressed human: shape -> clothes -> weights -> shared bind pose -> painted atlas -> LODs.
import path from 'node:path';
import { Quaternion, Vector3 } from 'three';
import * as MH from './mh.mjs';
import { BONES, NAMES, IDX, PARENT, mapMhBone } from './skeleton.mjs';
import { loadImage, Img, packScaled, rasterTri, dilate, webp } from './atlas.mjs';
import { noise3, fbm3, smooth, mix, rng } from './noise3.mjs';
import { smoothNormals, vertexAO, simplify, reduce, compact, Bin } from './geo.mjs';
import { writeHashed } from './publish.mjs';
import { hideCovered } from './cover.mjs';
import { subdivide, dropDense } from './subdiv.mjs';
import fs from 'node:fs';

const NB = BONES.length, V = (a, i) => new Vector3(a[i * 3], a[i * 3 + 1], a[i * 3 + 2]);
export function loadBase(src) {
  const data = path.join(src, 'mh', 'data'), base = MH.readObj(path.join(data, '3dobjs', 'base.obj'));
  const skel = JSON.parse(fs.readFileSync(path.join(data, 'rigs', 'default.mhskel'), 'utf8')), wj = JSON.parse(fs.readFileSync(path.join(data, 'rigs', 'default_weights.mhw'), 'utf8')).weights;
  const nv = base.pos.length / 3, weights = new Float32Array(nv * NB);
  for (const b in wj) { const k = mapMhBone(b); for (const [i, w] of wj[b]) weights[i * NB + k] += w; }
  for (let i = 0; i < nv; i++) { let s = 0; for (let b = 0; b < NB; b++) s += weights[i * NB + b]; if (s > 0) for (let b = 0; b < NB; b++) weights[i * NB + b] /= s; else weights[i * NB] = 1; }
  return { base, skel, weights, data, packs: path.join(src, 'mh', 'packs') };
}
const jointOf = (B, pos, name) => { const v = B.skel.joints[name], s = new Vector3(); v.forEach(i => s.add(V(pos, i))); return s.divideScalar(v.length); };
export function jointsOf(B, pos) { return BONES.map(b => jointOf(B, pos, B.skel.bones[b[2]].head)); }
// main child used for a bone's direction and length
const CHILD = { hips: 'spine', spine: 'spine1', spine1: 'chest', chest: 'neck', neck: 'head' };
for (const S of 'LR') Object.assign(CHILD, { ['clavicle' + S]: 'arm' + S, ['arm' + S]: 'forearm' + S, ['armTwist' + S]: 'forearm' + S, ['forearm' + S]: 'hand' + S, ['foreTwist' + S]: 'hand' + S, ['hand' + S]: 'fingers' + S, ['fingers' + S]: 'fingertips' + S, ['thigh' + S]: 'shin' + S, ['shin' + S]: 'foot' + S, ['foot' + S]: 'toes' + S });
export const childOf = n => CHILD[n];
export const BODY_DEFAULT = { old: .25, muscle: .55, weight: .5, race: { african: 1 / 3, asian: 1 / 3, caucasian: 1 / 3 } };
// shared skeleton = mean of an average man and an average woman, 1.75 m tall, soles on y=0
export function sharedSkeleton(B) {
  const bodies = ['male', 'female'].map(sex => { const p = MH.shapeBody(B.base, B.data, { ...BODY_DEFAULT, sex }); return norm(B, p); });
  const js = bodies.map(p => jointsOf(B, p)); return js[0].map((v, i) => { const o = v.clone().lerp(js[1][i], .4); return o; });
}
const NBODY = 13380;
function norm(B, pos) { let lo = 1e9, hi = -1e9; for (let i = 0; i < NBODY; i++) { lo = Math.min(lo, pos[i * 3 + 1]); hi = Math.max(hi, pos[i * 3 + 1]); } const s = 1.75 / (hi - lo), o = new Float64Array(pos.length); for (let i = 0; i < pos.length; i++) o[i] = (pos[i] - (i % 3 === 1 ? lo : 0)) * s; return o; }
// blend of per-bone align+stretch that carries this body's joints exactly onto the shared ones
function warpFn(from, to) {
  const M = NAMES.map((n, b) => {
    const c = CHILD[n]; if (!c) return { q: null, s: 1, d: null }; const k = IDX[c], a = from[k].clone().sub(from[b]), t = to[k].clone().sub(to[b]);
    return { q: new Quaternion().setFromUnitVectors(a.clone().normalize(), t.clone().normalize()), s: t.length() / a.length(), d: a.normalize() };
  });
  for (const n of ['fingertips', 'thumb', 'toes']) for (const S of 'LR') { const b = IDX[n + S], p = PARENT[b]; M[b] = { q: M[p].q, s: 1, d: null }; }
  const v = new Vector3(), r = new Vector3();
  return (p, w, o) => {
    r.set(0, 0, 0);
    for (let b = 0; b < NB; b++) { if (!w[b]) continue; const m = M[b]; v.copy(p).sub(from[b]); if (m.d) v.addScaledVector(m.d, v.dot(m.d) * (m.s - 1)); if (m.q) v.applyQuaternion(m.q); r.addScaledVector(v.add(to[b]), w[b]); }
    return o.copy(r);
  };
}
const top4 = w => { const e = []; for (let b = 0; b < NB; b++) if (w[b] > 0) e.push([w[b], b]); e.sort((a, b) => b[0] - a[0]); e.length = Math.min(4, e.length); if (!e.length) e.push([1, 0]); const s = e.reduce((q, x) => q + x[0], 0); const o = e.map(x => Math.round(x[0] / s * 255)); o[0] += 255 - o.reduce((q, x) => q + x, 0); const si = [0, 0, 0, 0], sw = [0, 0, 0, 0]; e.forEach((x, i) => { si[i] = x[1]; sw[i] = o[i]; }); return [si, sw]; };

function assetDir(B, kind, name) {
  for (const p of fs.readdirSync(B.packs)) { const d = path.join(B.packs, p, kind, name); if (fs.existsSync(d)) return d; }
  throw new Error('asset not found: ' + kind + '/' + name);
}
async function loadProxy(B, kind, name, body, bodyW) {
  const dir = assetDir(B, kind, name), files = fs.readdirSync(dir), clo = files.find(f => f.endsWith('.mhclo')), c = MH.readMhclo(path.join(dir, clo));
  const find = n => { if (!n) return null; const f = files.find(x => x.toLowerCase() === path.basename(n).toLowerCase()); return f ? path.join(dir, f) : null; };
  const obj = MH.readObj(find(c.obj) || path.join(dir, files.find(f => f.endsWith('.obj')))), mat = MH.readMhmat(find(c.mat) || path.join(dir, files.find(f => f.endsWith('.mhmat')) || 'x')), pos = MH.fitMhclo(c, body), nv = pos.length / 3, W = new Float32Array(nv * NB);
  c.refs.forEach((r, k) => { let s = 0; const cl = r.w.map(x => Math.max(0, x)); r.i.forEach((i, q) => { for (let b = 0; b < NB; b++) W[k * NB + b] += cl[q] * bodyW[i * NB + b]; s += cl[q]; }); if (s) for (let b = 0; b < NB; b++) W[k * NB + b] /= s; });
  const img = async (n, m) => { const f = find(n); return f ? loadImage(f, m) : null; };
  return { name, pos, W, uv: obj.uv, faces: obj.faces.filter(f => f.v.every(i => i < nv)), del: c.del, map: await img(mat.diffuseTexture, 2048), nmap: await img(mat.normalmapTexture, 2048), aomap: await img(mat.aomapTexture, 1024) };
}
const TRI = f => { const o = []; for (let k = 1; k + 1 < f.v.length; k++) o.push([[f.v[0], f.t[0]], [f.v[k], f.t[k]], [f.v[k + 1], f.t[k + 1]]]); return o; };

export async function buildHuman(B, shared, spec, outDir, { size = 2048 } = {}) {
  const R = rng(spec.seed || 1), z = spec.kind === 'zombie';
  const body = norm(B, MH.shapeBody(B.base, B.data, { ...BODY_DEFAULT, ...spec.shape, sex: spec.sex === 'f' ? 'female' : 'male' }));
  const from = jointsOf(B, body), warp = warpFn(from, shared);
  // ---- components
  const comps = [], del = new Set();
  for (const [li, c] of (spec.clothes || []).entries()) {
    let p = await loadProxy(B, 'clothes', c.a, body, B.weights); if (c.solid !== false) p.map?.fill();
    if (c.sparse) p = dropDense(p, c.sparse, .1); while (p.faces.length < 2500) p = subdivide(p, NB);
    p.del.forEach(i => del.add(i)); comps.push({ ...p, kind: 'cloth', o: c, layer: c.layer ?? 0, order: c.order ?? (/^shoes/.test(c.a) ? -1 : c.layer ?? 0), li }); // order: trouser hems go over shoes and socks
  }
  const add = async (kind, dir, name, o = {}) => comps.push({ ...await loadProxy(B, dir, name, body, B.weights), kind, o, layer: 0 });
  await add('eye', 'eyes', 'low-poly'); await add('teeth', 'teeth', 'teeth_base');
  if (spec.hair) await add('hair', 'hair', spec.hair.a, spec.hair);
  if (spec.brows) await add('brow', 'eyebrows', spec.brows);
  const eye = comps.find(c => c.kind === 'eye'); eye.map = await loadImage(path.join(assetDir(B, 'eyes', 'materials'), (spec.eye || 'brown') + '_eye.png'), 1024);
  const skinDir = assetDir(B, 'skins', spec.skin);
  comps.unshift({ name: 'body', kind: 'skin', o: {}, layer: 0, pos: body, W: B.weights, uv: B.base.uv, faces: B.base.faces.filter(f => f.g === 'body' && !f.v.every(i => del.has(i))), map: await loadImage(path.join(skinDir, fs.readdirSync(skinDir).find(f => /diffuse\.png$|\.png$/.test(f))), 4096), nmap: null });
  // ---- landmarks in shared space, then warp + layer offset + normals
  const tmp = new Vector3(), out = new Vector3();
  for (const c of comps) {
    const nv = c.pos.length / 3, tris = []; for (const f of c.faces) for (const t of TRI(f)) tris.push(t[0][0], t[1][0], t[2][0]);
    c.tv = tris; let N = smoothNormals(c.pos, tris); const off = (c.o.push ?? 0) + c.layer * .0035; const used = new Uint8Array(nv); tris.forEach(i => { used[i] = 1; });
    const P = new Float64Array(nv * 3);
    for (let i = 0; i < nv; i++) { if (!used[i]) continue; tmp.set(c.pos[i * 3] + N[i * 3] * off, c.pos[i * 3 + 1] + N[i * 3 + 1] * off, c.pos[i * 3 + 2] + N[i * 3 + 2] * off); warp(tmp, c.W.subarray(i * NB, i * NB + NB), out); P[i * 3] = out.x; P[i * 3 + 1] = out.y; P[i * 3 + 2] = out.z; }
    c.P = P; c.N = smoothNormals(P, tris);
  }
  { const h = shared[IDX.head], keep = hideCovered(comps, { nb: NB, head: [IDX.head, IDX.jaw], centre: [h.x, h.y + .09, h.z + .01] }); comps.length = 0; comps.push(...keep); }
  const ec = comps.find(c => c.kind === 'eye'), eL = new Vector3(), eR = new Vector3(); let nl = 0, nr = 0;
  for (const i of new Set(ec.tv)) { const v = V(ec.P, i); if (v.x > 0) { eL.add(v); nl++; } else { eR.add(v); nr++; } } eL.divideScalar(nl); eR.divideScalar(nr);
  const tc = comps.find(c => c.kind === 'teeth'), mouth = new Vector3(); { const s = new Set(tc.tv); let mz = -9, my = 0; for (const i of s) { my += tc.P[i * 3 + 1]; mz = Math.max(mz, tc.P[i * 3 + 2]); } mouth.set(0, my / s.size, mz + .012); }
  // ---- ambient occlusion over the whole dressed body
  { let base = 0; const pos = [], nrm = [], tris = []; for (const c of comps) { c.vb = base; if (c.kind === 'brow') { base += 0; continue; } for (const x of c.P) pos.push(x); for (const x of c.N) nrm.push(x); for (const t of c.tv) tris.push(t + base); base += c.P.length / 3; }
    // unused helper vertices sit at 0,0,0 and only cost a little
    const ao = vertexAO(pos, nrm, tris, { dirs: 64, res: 320 }); for (const c of comps) c.ao = c.kind === 'brow' ? null : ao.subarray(c.vb, c.vb + c.P.length / 3); }
  // ---- charts
  const charts = [], HEAD = IDX.head, JAW = IDX.jaw;
  for (const c of comps) {
    const whole = c.kind !== 'skin' && c.kind !== 'cloth', par = new Int32Array(c.uv.length / 2).map((_, i) => i), fd = i => { while (par[i] !== i) i = par[i] = par[par[i]]; return i; };
    for (const f of c.faces) for (let k = 1; k < f.t.length; k++) par[fd(f.t[k])] = fd(f.t[0]);
    const m = new Map(); c.chartOf = [];
    for (const f of c.faces) {
      const id = whole ? 0 : fd(f.t[0]); let ch = m.get(id); if (!ch) { m.set(id, ch = { c, u0: 9, v0: 9, u1: -9, v1: -9, area: 0, ua: 0, head: 0, hand: 0, n: 0 }); charts.push(ch); }
      for (const t of f.t) { ch.u0 = Math.min(ch.u0, c.uv[t * 2]); ch.u1 = Math.max(ch.u1, c.uv[t * 2]); ch.v0 = Math.min(ch.v0, c.uv[t * 2 + 1]); ch.v1 = Math.max(ch.v1, c.uv[t * 2 + 1]); }
      for (const [a, b, d] of TRI(f)) { const A = V(c.P, a[0]), Bv = V(c.P, b[0]), D = V(c.P, d[0]); ch.area += Bv.sub(A).cross(D.sub(A)).length() / 2; const u = i => c.uv[i * 2], v = i => c.uv[i * 2 + 1]; ch.ua += Math.abs((u(b[1]) - u(a[1])) * (v(d[1]) - v(a[1])) - (v(b[1]) - v(a[1])) * (u(d[1]) - u(a[1]))) / 2; }
      for (const i of f.v) { ch.n++; ch.head += c.W[i * NB + HEAD] + c.W[i * NB + JAW]; for (const S of 'LR') ch.hand += c.W[i * NB + IDX['hand' + S]] + c.W[i * NB + IDX['fingers' + S]] + c.W[i * NB + IDX['fingertips' + S]] + c.W[i * NB + IDX['thumb' + S]]; }
      f.ch = ch;
    }
  }
  for (const ch of charts) {
    const c = ch.c, iw = c.map?.w || 1024, ih = c.map?.h || 1024, du = ch.u1 - ch.u0 || .01, dv = ch.v1 - ch.v0 || .01;
    const k = Math.sqrt(ch.area / Math.max(1e-9, ch.ua * iw * ih)); // metres per source texel
    let q = c.kind === 'skin' ? (ch.head / ch.n > .5 ? (ch.area < .02 ? .5 : 2.3) : ch.hand / ch.n > .3 ? 1.5 : 1) : c.kind === 'eye' ? 3.5 : c.kind === 'teeth' ? 1.2 : c.kind === 'hair' ? 1 : c.kind === 'brow' ? 2 : 1;
    q *= c.o.q ?? 1; ch.w = du * iw * k * q; ch.h = dv * ih * k * q; ch.maxW = du * iw; ch.maxH = dv * ih;
    if (ch.w > ch.maxW * 40) ch.w = ch.maxW;
  }
  const texPerM = packScaled(charts, size, 5);
  // ---- rasterise
  const S2 = size * size, col = new Float32Array(S2 * 3), alpha = new Float32Array(S2), hgt = new Float32Array(S2), rgh = new Float32Array(S2), met = new Float32Array(S2), aoB = new Float32Array(S2), nm = new Float32Array(S2 * 2), mask = new Uint8Array(S2), scl = new Float32Array(S2);
  const tears = []; for (const c of comps) if (c.kind === 'cloth' && c.o.tears) { const n = c.o.tears; for (let i = 0; i < n; i++) { const v = c.tv[Math.floor(R() * c.tv.length)]; tears.push({ c, p: V(c.P, v), r: .02 + R() * .05, s: R() * 1e3 | 0 }); } }
  const wounds = []; if (z) { const sk = comps[0]; for (let i = 0; i < 9; i++) { const v = sk.tv[Math.floor(R() * sk.tv.length)], p = V(sk.P, v); if (p.distanceTo(mouth) < .035 || p.distanceTo(eL) < .035 || p.distanceTo(eR) < .035) continue; wounds.push({ p, r: .008 + R() * .022, s: i * 31 }); } for (const w of spec.wounds || []) wounds.push({ p: new Vector3(...w.at), r: w.r, s: 7 }); }
  let skinL = 0, skinN = 0; { const im = comps[0].map.mip(4), d = im.data; for (let i = 0; i < d.length; i += 4) { skinL += d[i] * .3 + d[i + 1] * .59 + d[i + 2] * .11; skinN++; } skinL /= skinN * 255; }
  const hairC = [.1, .09, .08]; { const c = comps.find(c => c.kind === 'hair'), im = c?.map?.mip(3); if (im) { const s = [0, 0, 0], d = im.data; let n = 0; for (let i = 0; i < d.length; i += 4) if (d[i + 3] > 160) { n++; for (let k = 0; k < 3; k++) s[k] += d[i + k] / 255; } if (n) { const m = s.map(x => x / n), t = spec.hair?.tint, l = Math.pow(m[0] * .3 + m[1] * .59 + m[2] * .11, .8) * 1.5; for (let k = 0; k < 3; k++) hairC[k] = t ? l * t[k] : m[k]; } } }
  const ctx = { z, spec, eL, eR, mouth, hands: [shared[IDX.fingersL], shared[IDX.fingersR]], tears, wounds, skinL, hairC, seed: (spec.seed || 1) * 13 };
  const s4 = [0, 0, 0, 0], n4 = [0, 0, 0, 0], a4 = [0, 0, 0, 0], o = {};
  for (const c of comps) for (const f of c.faces) {
    const ch = f.ch, r = ch.rect, sx = r.w / (ch.u1 - ch.u0 || .01), sy = r.h / (ch.v1 - ch.v0 || .01), lod = c.map ? Math.max(0, Math.floor(Math.log2(ch.maxW / r.w) + .4)) : 0, map = c.map?.mip(lod), nmap = c.nmap?.mip(lod), aom = c.aomap;
    ch.px = r.w / ch.w * texPerM * 1; const mpt = 1 / (Math.sqrt((r.w * r.h) / Math.max(1e-9, (ch.u1 - ch.u0) * (ch.v1 - ch.v0)) * ch.ua / Math.max(1e-9, ch.area)));
    for (const [A, Bc, D] of TRI(f)) {
      const q = [A, Bc, D].map(([v, t]) => ({ v, x: r.x + (c.uv[t * 2] - ch.u0) * sx, y: r.y + (ch.v1 - c.uv[t * 2 + 1]) * sy, u: c.uv[t * 2], w: 1 - c.uv[t * 2 + 1] }));
      rasterTri(size, q[0].x, q[0].y, q[1].x, q[1].y, q[2].x, q[2].y, (i, a, b, d) => {
        const inside = a >= -1e-4 && b >= -1e-4 && d >= -1e-4; if (mask[i] === 1 || (mask[i] && !inside)) return; mask[i] = inside ? 1 : 3;
        const u = q[0].u * a + q[1].u * b + q[2].u * d, w = q[0].w * a + q[1].w * b + q[2].w * d, P = c.P, N = c.N, [i0, i1, i2] = [q[0].v * 3, q[1].v * 3, q[2].v * 3];
        if (map) map.sample(u, w, s4); else { s4[0] = s4[1] = s4[2] = 180; s4[3] = 255; }
        o.r = s4[0] / 255; o.g = s4[1] / 255; o.b = s4[2] / 255; o.a = s4[3] / 255; o.h = 0; o.rough = .8; o.metal = 0; o.nk = 1;
        o.x = P[i0] * a + P[i1] * b + P[i2] * d; o.y = P[i0 + 1] * a + P[i1 + 1] * b + P[i2 + 1] * d; o.z = P[i0 + 2] * a + P[i1 + 2] * b + P[i2 + 2] * d;
        o.nx = N[i0] * a + N[i1] * b + N[i2] * d; o.ny = N[i0 + 1] * a + N[i1 + 1] * b + N[i2 + 1] * d; o.nz = N[i0 + 2] * a + N[i1 + 2] * b + N[i2 + 2] * d;
        o.ao = c.ao ? c.ao[q[0].v] * a + c.ao[q[1].v] * b + c.ao[q[2].v] * d : 1; o.scalp = c.scalp ? c.scalp[q[0].v] * a + c.scalp[q[1].v] * b + c.scalp[q[2].v] * d : 0; if (aom) { aom.sample(u, w, a4); o.ao *= a4[0] / 255; }
        shade(c, o, ctx);
        col[i * 3] = o.r; col[i * 3 + 1] = o.g; col[i * 3 + 2] = o.b; alpha[i] = o.a; hgt[i] = o.h; rgh[i] = o.rough; met[i] = o.metal; aoB[i] = o.ao; scl[i] = mpt;
        if (nmap) { nmap.sample(u, w, n4); nm[i * 2] = (n4[0] / 127.5 - 1) * o.nk; nm[i * 2 + 1] = (n4[1] / 127.5 - 1) * o.nk; } else nm[i * 2] = nm[i * 2 + 1] = 0;
      });
    }
  }
  dilate(size, mask, [[col, 3], [alpha, 1], [hgt, 1], [rgh, 1], [met, 1], [aoB, 1], [nm, 2], [scl, 1]], 12);
  const B8 = v => Math.max(0, Math.min(255, Math.round(v * 255))), map8 = Buffer.alloc(S2 * 4), n8 = Buffer.alloc(S2 * 3), arm8 = Buffer.alloc(S2 * 3);
  for (let i = 0; i < S2; i++) {
    const m = mask[i]; map8[i * 4] = m ? B8(col[i * 3]) : 70; map8[i * 4 + 1] = m ? B8(col[i * 3 + 1]) : 62; map8[i * 4 + 2] = m ? B8(col[i * 3 + 2]) : 55; map8[i * 4 + 3] = m ? B8(alpha[i]) : 0;
    let x = 0, y = 0; if (m) { const l = i % size ? hgt[i - 1] : hgt[i], r = hgt[i + 1] ?? hgt[i], u = hgt[i - size] ?? hgt[i], d = hgt[i + size] ?? hgt[i], k = .5 / (scl[i] || 1); x = nm[i * 2] - (r - l) * k; y = -nm[i * 2 + 1] - (d - u) * k; const e = Math.hypot(x, y); if (e > .85) { x *= .85 / e; y *= .85 / e; } }
    const zz = Math.sqrt(1 - x * x - y * y); n8[i * 3] = B8(x * .5 + .5); n8[i * 3 + 1] = B8(y * .5 + .5); n8[i * 3 + 2] = B8(zz * .5 + .5);
    arm8[i * 3] = m ? B8(aoB[i]) : 255; arm8[i * 3 + 1] = m ? B8(rgh[i]) : 200; arm8[i * 3 + 2] = m ? B8(met[i]) : 0;
  }
  // ---- vertices: unique (component, position, uv)
  const pos = [], nrm = [], uv = [], si = [], sw = [], parts = [];
  for (const c of comps) {
    const key = new Map(), idx = [], far = [], big = c.o.farSparse ? new Set(dropDense({ pos: c.P, faces: c.faces }, c.o.farSparse, .1).faces) : null;
    for (const f of c.faces) for (const t of TRI(f)) for (const [v, ti] of t) {
      const k = v * 1048576 + ti + (f.ch === undefined ? 0 : 0); let j = key.get(k);
      if (j === undefined) { key.set(k, j = pos.length / 3); const ch = f.ch, r = ch.rect; pos.push(c.P[v * 3], c.P[v * 3 + 1], c.P[v * 3 + 2]); nrm.push(c.N[v * 3], c.N[v * 3 + 1], c.N[v * 3 + 2]); uv.push((r.x + (c.uv[ti * 2] - ch.u0) * r.w / (ch.u1 - ch.u0 || .01)) / size, (r.y + (ch.v1 - c.uv[ti * 2 + 1]) * r.h / (ch.v1 - ch.v0 || .01)) / size); const [a, b] = top4(c.W.subarray(v * NB, v * NB + NB)); si.push(...a); sw.push(...b); }
      idx.push(j); if (!big || big.has(f)) far.push(j);
    }
    parts.push({ c, index: idx, far });
  }
  const G = { pos: Float32Array.from(pos), nrm: Float32Array.from(nrm), uv: Float32Array.from(uv), si: Uint8Array.from(si), sw: Uint8Array.from(sw) };
  // triangles go where there is surface and detail, not to whichever source mesh happens to be dense
  const area = p => { let s = 0; for (let i = 0; i < p.index.length; i += 3) { const [a, b, d] = [0, 1, 2].map(k => V(G.pos, p.index[i + k])); s += b.sub(a).cross(d.sub(a)).length() / 2; } return s; };
  const split = (ps, b) => { const w = ps.map(p => (p.c.hat ? 2.6 : p.c.o.detail ?? 1) * Math.pow(p.area ??= area(p), .65) * Math.pow(nTri(p), .35)), out = ps.map(() => 0); let left = b, open = ps.map((_, i) => i); while (open.length && left > 1) { const s = open.reduce((q, i) => q + w[i], 0), full = open.filter(i => out[i] + left * w[i] / s >= nTri(ps[i])); if (!full.length) { for (const i of open) out[i] += left * w[i] / s; break; } for (const i of full) { left -= nTri(ps[i]) - out[i]; out[i] = nTri(ps[i]); } open = open.filter(i => !full.includes(i)); } return out.map(Math.round); };
  const nTri = p => p.index.length / 3, share = k => parts.filter(p => p.c.kind === k), lodOf = (budget, far) => {
    const idx = []; for (const [k, b] of Object.entries(budget)) { const ps = far ? share(k).map(p => ({ c: p.c, index: p.far })) : share(k), ts = split(ps, b); for (const [pi, p] of ps.entries()) { const t = Math.max(k === 'eye' ? 40 : 60, ts[pi]); let r = b ? simplify({ ...G, index: p.index }, t, { err: 1, uw: k === 'skin' ? 1 : .6, nw: .5 }) : []; if (r.length / 3 > t * 1.3) r = reduce({ ...G, index: r }, t, { uw: .1, nw: .1 }); for (const i of r) idx.push(i); } } return idx;
  };
  const l0 = lodOf({ skin: 4400, cloth: 7200, hair: 2600, eye: 172, teeth: 350, brow: 160 }), l1 = lodOf({ skin: 760, cloth: (spec.clothes || []).some(c => c.detail) ? 2100 : 1500, hair: 460, eye: 60 }, true), merged = { ...G, index: l1 };
  const lo = t => { const r = simplify(merged, t, { err: 1, nw: .05, uw: .02, flags: ['Permissive'] }); return r.length / 3 > t * 1.35 ? simplify({ ...G, index: r }, t, { err: 1, nw: .02, uw: .01, flags: ['Permissive', 'Prune'] }) : r; };
  const bin = new Bin(), lods = [l0, l1, lo(720), lo(190)].map(ix => bin.geo(compact(G, ix)));
  fs.mkdirSync(path.join(outDir, 'humans'), { recursive: true }); const id = spec.id, put = n => b => writeHashed(outDir, `humans/${id}${n}`, b);
  const [map, normal, arm] = await Promise.all([webp(map8, size, size, 4, put('_map.webp'), { q: 84 }), webp(n8, size, size, 3, put('_nrm.webp'), { q: 84, size: size / 2 }), webp(arm8, size, size, 3, put('_arm.webp'), { q: 78, size: size / 2 })]);
  return { id, sex: spec.sex, kind: spec.kind, tags: spec.tags || [], height: spec.height || (spec.sex === 'f' ? 1.66 : 1.78), bin: put('.bin')(bin.bytes()), lods, map, normal, arm, tris: lods.map(l => l.ni / 3), texPerM: Math.round(texPerM) };
}

// ---------------------------------------------------------------- painting
const lum = o => o.r * .3 + o.g * .59 + o.b * .11;
const to = (o, r, g, b, t) => { o.r = mix(o.r, r, t); o.g = mix(o.g, g, t); o.b = mix(o.b, b, t); };
const mul = (o, r, g, b) => { o.r *= r; o.g *= g; o.b *= b; };
function shade(c, o, X) {
  const { z, spec, seed } = X, { x, y, z: Z } = o, k = c.kind, L = lum(o);
  const dE = Math.min(Math.hypot(x - X.eL.x, y - X.eL.y, Z - X.eL.z), Math.hypot(x - X.eR.x, y - X.eR.y, Z - X.eR.z));
  if (k === 'eye') {
    if (z) { const iris = smooth(.35, .12, L) + smooth(.12, .3, o.r - o.b) * .8; to(o, L, L, L, .7); mul(o, 1.0, .95, .80); if (iris > 0) to(o, .70, .73, .66, Math.min(1, iris) * .62); const v = Math.abs(noise3(x * 420, y * 420, Z * 420, 3) - .5); to(o, .45, .10, .07, smooth(.05, .0, v) * .55); mul(o, .92, .90, .85); }
    o.rough = z ? .22 : .08; o.ao = Math.min(1, o.ao * 1.2 + .15); return;
  }
  if (k === 'teeth') { if (z) { mul(o, .62, .50, .34); to(o, .16, .03, .02, smooth(.5, .7, fbm3(x * 90, y * 90, Z * 90, seed)) * .85); } else mul(o, .85, .8, .72); o.rough = .35; o.a = 1; return; }
  if (k === 'hair' || k === 'brow') {
    const t = spec.hair?.tint; if (t) { const l = Math.pow(L, .8) * 1.5; o.r = l * t[0]; o.g = l * t[1]; o.b = l * t[2]; }
    if (z) { const l = lum(o); to(o, l, l * .97, l * .9, .5); const d = fbm3(x * 14, y * 14, Z * 14, seed); mul(o, .9, .86, .78); to(o, .13, .03, .02, smooth(.58, .75, d) * .6); if (spec.bald && k === 'hair') o.a *= smooth(spec.bald, spec.bald - .06, fbm3(x * 16, y * 16, Z * 16, seed + 5)); }
    if (k === 'brow') o.a = Math.min(1, o.a * 2.2); else o.a = Math.min(1, o.a * 1.25); o.rough = z ? .85 : .55; return;
  }
  const n1 = fbm3(x * 6, y * 6, Z * 6, seed, 3), n2 = fbm3(x * 26, y * 26, Z * 26, seed + 9, 3), n3 = fbm3(x * 110, y * 110, Z * 110, seed + 3, 2);
  // blood that ran down: noise stretched along y
  const run = fbm3(x * 55, y * 9, Z * 55, seed + 21, 3);
  const up = y - X.mouth.y, front = smooth(-.02, .06, Z - (X.mouth.z - .11));
  let blood = 0;
  if (z) {
    const rx = x / .052, bib = Math.exp(-rx * rx) * front * (up > 0 ? smooth(.022, .0, up) : smooth(-(spec.bib ?? .32), -.01, up)); blood = smooth(.38, .62, bib * .75 + run * .42 + (spec.gore ?? .5) * .12 - .1) * smooth(.06, .25, bib);
    for (const h of X.hands) { const d = Math.hypot(x - h.x, y - h.y, Z - h.z); blood = Math.max(blood, smooth(.5, .68, n2 * .7 + smooth(.24, .03, d) * .42) * smooth(.26, .16, d)); }
  }
  if (k === 'skin') {
    o.h = (L / X.skinL - 1) * .0011 + (n3 - .5) * .00035; o.a = 1;
    if (z) {
      const l = Math.min(1.25, L / X.skinL), red = Math.max(0, o.r - o.g - .16), d = spec.dead || [.56, .60, .50];
      const e = l * l * .55 + l * .45, cr = d[0], cg = d[1], cb = d[2];
      o.r = mix(o.r * .55, cr * e, .72); o.g = mix(o.g * .62, cg * e, .72); o.b = mix(o.b * .62, cb * e, .72);
      to(o, .40, .30, .32, smooth(.50, .72, n1 * .55 + n2 * .45) * .62);          // livid patches
      to(o, .44, .46, .24, smooth(.56, .74, fbm3(x * 9, y * 9, Z * 9, seed + 40)) * .35); // jaundice / rot
      const v = Math.abs(noise3(x * 30 + n1 * 5, y * 22 + n2 * 2, Z * 30, seed + 60) - .5) * 2, v2 = Math.abs(noise3(x * 62 + n1 * 6, y * 48, Z * 62 + n2 * 3, seed + 61) - .5) * 2;
      to(o, .24, .24, .31, Math.max(smooth(.075, .0, v) * .5, smooth(.07, 0, v2) * .28) * smooth(.35, .55, n1 + .1));
      const sock = Math.exp(-Math.pow(dE / .021, 2)); to(o, .15, .085, .085, Math.min(.74, sock * .9)); to(o, .26, .06, .05, smooth(.0155, .0125, dE) * .6);
      to(o, .2, .10, .10, Math.min(.7, red * 4));
      mul(o, .90 + n2 * .40, .90 + n2 * .38, .90 + n2 * .36); o.h += (n2 - .5) * .0022; o.rough = .62 + n2 * .25;
      for (const w of X.wounds) {
        const dd = Math.hypot(x - w.p.x, y - w.p.y, Z - w.p.z); if (dd > w.r * 2.6) continue; const q = dd / w.r + (fbm3(x * 130, y * 130, Z * 130, w.s, 2) - .5) * 1.3;
        to(o, .22, .05, .04, smooth(1.75, .95, q) * .8); to(o, .30, .035, .025, smooth(1.0, .7, q)); to(o, .07, .012, .012, smooth(.55, .15, q)); o.h -= smooth(1, .5, q) * .003; if (q < 1) o.rough = .3; else if (q < 1.7) blood = Math.max(blood, smooth(1.7, 1, q) * .5);
      }
      to(o, .16, .12, .085, smooth(.52, .74, fbm3(x * 12, y * 12, Z * 12, seed + 80) * .7 + n3 * .3) * .55);
    } else {
      const g = spec.grime ?? .35; to(o, .30, .24, .19, smooth(.5, .75, n1 * .5 + n2 * .5) * .4 * g); mul(o, .92, .9, .9); o.rough = .52 + n2 * .12;
    }
    // stubble and shadow under the hair, so gaps between strands and far LODs never show bare scalp
    if (o.scalp > 0) { let t = smooth(.25, .7, o.scalp + (n3 - .5) * .35); if (z && spec.bald) t *= smooth(spec.bald, spec.bald - .06, fbm3(x * 16, y * 16, Z * 16, seed + 5)); const f = .7 + n3 * .4; to(o, X.hairC[0] * f, X.hairC[1] * f, X.hairC[2] * f, t * .9); o.rough = mix(o.rough, .85, t); }
  } else { // cloth
    const c0 = c.o, t = c0.tint;
    if (c0.flat) { o.r = c0.flat[0]; o.g = c0.flat[1]; o.b = c0.flat[2]; const f = .9 + n3 * .2; mul(o, f, f, f); }
    if (c0.mono) { const l = Math.min(1.25, Math.pow(L, c0.gamma ?? 1) * (c0.gain ?? 1)); o.r = l * c0.mono[0]; o.g = l * c0.mono[1]; o.b = l * c0.mono[2]; } else if (t) mul(o, t[0], t[1], t[2]);
    if (c0.net) { // scrim net over a steel helmet
      const a = Math.atan2(x, Z - .02) * 9, b = y * 95, w = Math.min(Math.abs(((a + b * .5) % 1 + 1) % 1 - .5), Math.abs(((a - b * .5) % 1 + 1) % 1 - .5)), k = smooth(.13, .05, w); mul(o, .72 + k * .5, .72 + k * .5, .72 + k * .46); o.h += k * .0016; }
    if (c0.shirtFlat && o.y > c0.shirtFlat.above) { const s = c0.shirtFlat.rgb, f = .82 + n3 * .22 + n2 * .12; o.r = s[0] * f; o.g = s[1] * f; o.b = s[2] * f; }
    if (c0.logo && o.y > .9) { const hot = smooth(.05, .2, o.r - o.b) + smooth(.62, .8, Math.min(o.r, o.g, o.b)); to(o, ...c0.logo, Math.min(1, hot)); }
    o.metal = c0.metal ? c0.metal : 0; o.rough = c0.rough ?? .88; o.a = c0.solid === false ? o.a : 1; o.nk = c0.nk ?? 1.1;
    const g = z ? (c0.dirt ?? .85) : (spec.grime ?? .35), l = lum(o); to(o, l, l, l, .3 * g);
    const low = smooth(.55, .05, y), knee = Math.exp(-Math.pow((y - .5) / .07, 2)) * smooth(0, .06, Z);
    const d = smooth(.40, .72, n1 * .5 + n2 * .35 + n3 * .15 + low * .22 + knee * .12); to(o, .27, .215, .155, d * .72 * g); mul(o, 1.10 - n2 * .3 * g, 1.09 - n2 * .31 * g, 1.07 - n2 * .33 * g);
    o.h = (c0.net ? o.h : 0) + (n3 - .5) * .0006 + (n2 - .5) * .002; o.rough = Math.min(.97, o.rough + d * .08);
    if (z) {
      const pt = fbm3(x * 4.6, y * 3.4, Z * 4.6, seed + 91, 2) * .66 + run * .22 + n2 * .12, gt = .74 - (spec.gore ?? .5) * .12; blood = Math.max(blood, smooth(gt, gt + .05, pt) * .92);
      for (const w of X.tears) {
        if (w.c !== c) continue; const dx = x - w.p.x, dy = (y - w.p.y) * .55, dz = Z - w.p.z, dd = Math.hypot(dx, dy, dz); if (dd > w.r * 2) continue; const q = dd / w.r + (fbm3(x * 75, y * 28, Z * 75, w.s, 3) - .5) * 1.5;
        to(o, .10, .075, .06, smooth(1.18, .98, q) * .75); o.h -= smooth(1.02, .92, q) * .0035;
        if (q < .97) { const s = spec.dead || [.56, .60, .50], b = smooth(.35, .6, n2); o.r = mix(s[0] * .62, .22, b); o.g = mix(s[1] * .58, .035, b); o.b = mix(s[2] * .6, .03, b); const rim = smooth(.72, .97, q); mul(o, 1 - rim * .7, 1 - rim * .7, 1 - rim * .7); o.rough = .5; o.nk = .15; }
      }
    }
  }
  if (blood > 0) { const fresh = spec.fresh ?? .45, w = smooth(.35, .6, n2); to(o, mix(.13, .27, fresh * w), mix(.025, .022, fresh), mix(.02, .018, fresh), Math.min(.94, blood * 1.05)); o.rough = mix(o.rough, mix(.7, .32, fresh * w), blood); o.h += blood * .0004; }
}
