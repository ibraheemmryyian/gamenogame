// What lies under what on a dressed body. Hidden surface is removed, and what is left near an edge is tucked under the
// garment, so nothing pokes through when limbs bend or when a LOD moves the surfaces.
import { smoothNormals } from './geo.mjs';
// nearest hit of each ray p + n*t, t in [-back, reach], with the triangles of one component. -> {t, tri, a, b} per vertex or null
function cast(P, dirs, used, c, back, reach) {
  const nt = c.tv.length / 3, T = c.P, box = new Float32Array(nt * 4), hits = new Array(used.length).fill(null);
  for (let t = 0; t < nt; t++) { const [a, b, d] = [c.tv[t * 3] * 3, c.tv[t * 3 + 1] * 3, c.tv[t * 3 + 2] * 3]; let r = 0; const m = [0, 1, 2].map(k => (T[a + k] + T[b + k] + T[d + k]) / 3); for (const i of [a, b, d]) r = Math.max(r, Math.hypot(T[i] - m[0], T[i + 1] - m[1], T[i + 2] - m[2])); box.set([...m, r], t * 4); }
  const order = Uint32Array.from({ length: nt }, (_, i) => i).sort((a, b) => box[a * 4 + 1] - box[b * 4 + 1]), ys = Float32Array.from(order, t => box[t * 4 + 1]), rMax = box.reduce((m, x, i) => i % 4 === 3 ? Math.max(m, x) : m, 0), far = Math.max(back, reach) + rMax;
  for (let i = 0; i < used.length; i++) {
    if (!used[i]) continue; const x = P[i * 3], y = P[i * 3 + 1], z = P[i * 3 + 2], nx = dirs[i * 3], ny = dirs[i * 3 + 1], nz = dirs[i * 3 + 2];
    let lo = 0, hi = nt; while (lo < hi) { const m = (lo + hi) >> 1; if (ys[m] < y - far) lo = m + 1; else hi = m; }
    for (let k = lo; k < nt && ys[k] <= y + far; k++) {
      const t = order[k], q = t * 4, R = box[q + 3] + Math.max(back, reach), dx = box[q] - x, dy = box[q + 1] - y, dz = box[q + 2] - z; if (dx * dx + dy * dy + dz * dz > R * R) continue;
      const a = c.tv[t * 3] * 3, b = c.tv[t * 3 + 1] * 3, d = c.tv[t * 3 + 2] * 3, e1x = T[b] - T[a], e1y = T[b + 1] - T[a + 1], e1z = T[b + 2] - T[a + 2], e2x = T[d] - T[a], e2y = T[d + 1] - T[a + 1], e2z = T[d + 2] - T[a + 2];
      const px = ny * e2z - nz * e2y, py = nz * e2x - nx * e2z, pz = nx * e2y - ny * e2x, det = e1x * px + e1y * py + e1z * pz; if (Math.abs(det) < 1e-12) continue;
      const sx = x - T[a], sy = y - T[a + 1], sz = z - T[a + 2], u = (sx * px + sy * py + sz * pz) / det; if (u < -.001 || u > 1.001) continue;
      const qx = sy * e1z - sz * e1y, qy = sz * e1x - sx * e1z, qz = sx * e1y - sy * e1x, v = (nx * qx + ny * qy + nz * qz) / det; if (v < -.001 || u + v > 1.001) continue;
      const h = (e2x * qx + e2y * qy + e2z * qz) / det; if (h < -back || h > reach) continue;
      if (!hits[i] || Math.abs(h) < Math.abs(hits[i].t)) hits[i] = { t: h, tri: t, u, v };
    }
  }
  return hits;
}
const usedOf = c => { const u = new Uint8Array(c.P.length / 3); for (const i of c.tv) u[i] = 1; return u; };
const triangles = c => { const o = []; for (const f of c.faces) for (let k = 1; k + 1 < f.v.length; k++) o.push(f.v[0], f.v[k], f.v[k + 1]); return o; };
function trinkets(c, cov) {
  const p = Int32Array.from(cov, (_, i) => i), f = i => { while (p[i] !== i) i = p[i] = p[p[i]]; return i; }, part = new Map(), out = new Set();
  for (const q of c.faces) for (const v of q.v) p[f(v)] = f(q.v[0]);
  for (const q of c.faces) { const k = f(q.v[0]); let e = part.get(k); if (!e) part.set(k, e = { F: [], hit: 0, lo: [9, 9, 9], hi: [-9, -9, -9] }); e.F.push(q); for (const v of q.v) { e.hit |= cov[v]; for (let a = 0; a < 3; a++) { e.lo[a] = Math.min(e.lo[a], c.P[v * 3 + a]); e.hi[a] = Math.max(e.hi[a], c.P[v * 3 + a]); } } }
  for (const e of part.values()) if (e.hit && Math.max(...e.hi.map((x, a) => x - e.lo[a])) < .07) for (const q of e.F) out.add(q);
  return out;
}
// comps: {kind, layer, P, N, tv, faces, W}. nb = bones per vertex, head = bone indices of the skull, centre = middle of the skull
export function hideCovered(comps, { nb, head, centre }) {
  const GAP = .006, headK = c => { let s = 0, n = 0; for (const i of new Set(c.tv)) { n++; for (const h of head) s += c.W[i * nb + h]; } return s / n; };
  for (const c of comps) c.hat = c.kind === 'cloth' && headK(c) > .5;
  const isHead = (c, i) => { let s = 0; for (const h of head) s += c.W[i * nb + h]; return s > .5; };
  // inner walls of double-layered garments: they face the body and their own outer wall is right behind them
  const skin = comps.find(c => c.kind === 'skin'); for (const c of comps) {
    if (c.kind !== 'cloth' || c.hat) continue; const used = usedOf(c), neg = c.N.map(x => -x), body = cast(c.P, c.N, used, skin, .012, .05), own = cast(c.P, neg, used, c, -.0008, .02), inner = Uint8Array.from(used, (u, i) => body[i] && own[i] ? 1 : 0), deep = Uint8Array.from(inner);
    for (const f of c.faces) if (!f.v.every(i => inner[i])) for (const i of f.v) deep[i] = 0; c.faces = c.faces.filter(f => !f.v.every(i => deep[i])); c.tv = triangles(c);
  }
  for (const c of comps) {
    if (!['skin', 'cloth', 'hair'].includes(c.kind)) continue;
    const used = usedOf(c), nv = used.length, cov = new Uint8Array(nv), radial = new Float64Array(nv * 3), push = new Float32Array(nv);
    for (let i = 0; i < nv; i++) { const d = [0, 1, 2].map(k => c.P[i * 3 + k] - centre[k]), l = Math.hypot(...d) || 1; d.forEach((x, k) => { radial[i * 3 + k] = x / l; }); }
    for (const o of comps) {
      if (o === c || o.kind !== 'cloth' || c.kind === 'cloth' && o.order <= c.order || c.kind === 'hair' && !o.hat) continue;
      const hits = cast(c.P, o.hat ? radial : c.N, used, o, c.kind === 'hair' ? .09 : .035, o.hat ? .05 : .035);
      // the face and jaw are only ever covered by headgear: a ray from the chin would find the collar
      hits.forEach((h, i) => { if (!h || !o.hat && isHead(c, i)) return; cov[i] = 1; push[i] = Math.max(push[i], GAP - h.t); });
    }
    if (c.kind === 'skin') { // how much hair lies over each point of the scalp, read from the hair's own opacity
      const hair = comps.find(o => o.kind === 'hair'); if (hair) { const hits = cast(c.P, radial, used, hair, .012, .035), k = new Float32Array(nv), im = hair.map?.mip(3), s = [0, 0, 0, 0], tuv = []; for (const f of hair.faces) for (let q = 1; q + 1 < f.t.length; q++) tuv.push(f.t[0], f.t[q], f.t[q + 1]);
        hits.forEach((h, i) => { if (!h || !isHead(c, i)) return; const [a, b, d] = [0, 1, 2].map(q => tuv[h.tri * 3 + q] * 2), w = 1 - h.u - h.v, U = hair.uv; if (im) im.sample(U[a] * w + U[b] * h.u + U[d] * h.v, 1 - (U[a + 1] * w + U[b + 1] * h.u + U[d + 1] * h.v), s); else s[3] = 255; k[i] = s[3] / 255; });
        for (let it = 0; it < 2; it++) { const a = Float32Array.from(k), n = new Float32Array(nv).fill(1); for (let t = 0; t < c.tv.length; t += 3) for (let q = 0; q < 3; q++) { const i = c.tv[t + q], j = c.tv[t + (q + 1) % 3]; a[i] += k[j]; a[j] += k[i]; n[i]++; n[j]++; } for (let i = 0; i < nv; i++) k[i] = a[i] / n[i]; } c.scalp = k; } }
    if (!cov.some(Boolean)) continue;
    const deep = Uint8Array.from(cov); if (c.kind !== 'hair') for (const f of c.faces) if (!f.v.every(i => cov[i])) for (const i of f.v) deep[i] = 0; // keep a rim one face wide
    const small = c.kind === 'cloth' ? trinkets(c, cov) : null; // buttons and buckles under another garment go as a whole
    c.faces = c.faces.filter(f => !f.v.every(i => deep[i]) && !small?.has(f)); c.tv = triangles(c);
    for (let i = 0; i < nv; i++) if (cov[i] && push[i] > 0) { const d = c.kind === 'hair' ? radial : c.N; for (let k = 0; k < 3; k++) c.P[i * 3 + k] -= d[i * 3 + k] * Math.min(push[i], .045); }
    if (c.tv.length) { const N = smoothNormals(c.P, c.tv); for (const i of new Set(c.tv)) if (!cov[i]) for (let k = 0; k < 3; k++) N[i * 3 + k] = c.N[i * 3 + k]; c.N = N; } // visible normals stay as they were
  }
  return comps.filter(c => c.faces.length);
}
