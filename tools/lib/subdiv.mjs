// One Catmull-Clark step on a garment {pos, W, uv, faces:[{v,t}]}: many MakeHuman clothes are only a few hundred quads
// and show it in silhouette. Positions are smoothed, weights and uvs interpolated; open hems keep their line.
export function subdivide(c, nb) {
  const nv = c.pos.length / 3, F = c.faces, pos = [...c.pos], uv = [...c.uv], W = [Float32Array.from(c.W)], edges = new Map(), extra = [], ek = (a, b) => a < b ? a * 1e6 + b : b * 1e6 + a;
  const vert = (p, w) => { pos.push(...p); extra.push(w); return nv + extra.length - 1; }, P = i => [pos[i * 3], pos[i * 3 + 1], pos[i * 3 + 2]], avg = L => [0, 1, 2].map(k => L.reduce((s, p) => s + p[k], 0) / L.length);
  const wAvg = ids => { const o = new Float32Array(nb); for (const i of ids) for (let b = 0; b < nb; b++) o[b] += c.W[i * nb + b] / ids.length; return o; };
  const fp = F.map(f => avg(f.v.map(P)));
  F.forEach((f, q) => f.v.forEach((a, k) => { const b = f.v[(k + 1) % f.v.length], key = ek(a, b); let e = edges.get(key); if (!e) edges.set(key, e = { a, b, f: [] }); e.f.push(q); }));
  // corner positions, from the old neighbourhood
  const R = new Float64Array(nv * 3), Q = new Float64Array(nv * 3), n = new Uint16Array(nv), nf = new Uint16Array(nv), Bd = new Float64Array(nv * 3), nb2 = new Uint16Array(nv);
  for (const e of edges.values()) { const A = P(e.a), B = P(e.b); for (const [i, o] of [[e.a, B], [e.b, A]]) { n[i]++; for (let k = 0; k < 3; k++) R[i * 3 + k] += (A[k] + B[k]) / 2; if (e.f.length !== 2) { nb2[i]++; for (let k = 0; k < 3; k++) Bd[i * 3 + k] += o[k]; } } }
  F.forEach((f, q) => { for (const i of f.v) { nf[i]++; for (let k = 0; k < 3; k++) Q[i * 3 + k] += fp[q][k]; } });
  for (const e of edges.values()) { const A = P(e.a), B = P(e.b); e.p = e.f.length === 2 ? avg([A, B, fp[e.f[0]], fp[e.f[1]]]) : avg([A, B]); }
  const moved = Float64Array.from(c.pos); for (let i = 0; i < nv; i++) { if (!n[i]) continue; for (let k = 0; k < 3; k++) { const p = c.pos[i * 3 + k]; moved[i * 3 + k] = nb2[i] === 2 ? (Bd[i * 3 + k] + 6 * p) / 8 : nb2[i] ? p : (Q[i * 3 + k] / nf[i] + 2 * R[i * 3 + k] / n[i] + (n[i] - 3) * p) / n[i]; } }
  for (const e of edges.values()) e.i = vert(e.p, wAvg([e.a, e.b]));
  const tm = new Map(), tmid = (a, b) => { const k = ek(a, b); let i = tm.get(k); if (i === undefined) { tm.set(k, i = uv.length / 2); uv.push((uv[a * 2] + uv[b * 2]) / 2, (uv[a * 2 + 1] + uv[b * 2 + 1]) / 2); } return i; };
  const faces = []; F.forEach((f, q) => { const m = f.v.length, ci = vert(fp[q], wAvg(f.v)), ct = uv.length / 2; uv.push(f.t.reduce((s, t) => s + uv[t * 2], 0) / m, f.t.reduce((s, t) => s + uv[t * 2 + 1], 0) / m);
    const ei = f.v.map((a, k) => edges.get(ek(a, f.v[(k + 1) % m])).i), et = f.t.map((a, k) => tmid(a, f.t[(k + 1) % m])); for (let k = 0; k < m; k++) { const p = (k + m - 1) % m; faces.push({ v: [f.v[k], ei[k], ci, ei[p]], t: [f.t[k], et[k], ct, et[p]], g: f.g }); } });
  const w = new Float32Array(pos.length / 3 * nb); w.set(W[0]); extra.forEach((x, i) => w.set(x, (nv + i) * nb)); const out = Float64Array.from(pos); out.set(moved);
  return { ...c, pos: out, W: w, uv: Float64Array.from(uv), faces };
}
// drops connected parts denser than `max` faces per square decimetre (e.g. a net modelled as thousands of thin tubes)
export function dropDense(c, max, unit) {
  const n = c.pos.length / 3, p = new Int32Array(n).map((_, i) => i), f = i => { while (p[i] !== i) i = p[i] = p[p[i]]; return i; }, part = new Map(), P = i => [c.pos[i * 3], c.pos[i * 3 + 1], c.pos[i * 3 + 2]];
  for (const q of c.faces) for (const v of q.v) p[f(v)] = f(q.v[0]);
  for (const q of c.faces) { const k = f(q.v[0]); let e = part.get(k); if (!e) part.set(k, e = { n: 0, a: 0 }); e.n++; const A = P(q.v[0]); for (let k = 1; k + 1 < q.v.length; k++) { const u = P(q.v[k]).map((x, i) => x - A[i]), v = P(q.v[k + 1]).map((x, i) => x - A[i]); e.a += Math.hypot(u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]) / 2 / (unit * unit); } }
  return { ...c, faces: c.faces.filter(q => { const e = part.get(f(q.v[0])); return e.n / e.a <= max; }) };
}
