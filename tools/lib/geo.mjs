// Indexed triangle soup helpers: normals, ambient occlusion, LODs, binary writer.
import { MeshoptSimplifier as M } from 'meshoptimizer';
await M.ready;
export function smoothNormals(pos, tris) {
  const n = new Float64Array(pos.length);
  for (let t = 0; t < tris.length; t += 3) {
    const a = tris[t] * 3, b = tris[t + 1] * 3, c = tris[t + 2] * 3;
    const ux = pos[b] - pos[a], uy = pos[b + 1] - pos[a + 1], uz = pos[b + 2] - pos[a + 2], vx = pos[c] - pos[a], vy = pos[c + 1] - pos[a + 1], vz = pos[c + 2] - pos[a + 2];
    const x = uy * vz - uz * vy, y = uz * vx - ux * vz, z = ux * vy - uy * vx;
    for (const i of [a, b, c]) { n[i] += x; n[i + 1] += y; n[i + 2] += z; }
  }
  for (let i = 0; i < n.length; i += 3) { const l = Math.hypot(n[i], n[i + 1], n[i + 2]) || 1; n[i] /= l; n[i + 1] /= l; n[i + 2] /= l; }
  return n;
}
// Vertex AO by orthographic depth maps from many directions. pos/nrm flat arrays, tris indices.
export function vertexAO(pos, nrm, tris, { dirs = 72, res = 256, floor = null } = {}) {
  const nv = pos.length / 3, ao = new Float32Array(nv), wsum = new Float32Array(nv), z = new Float32Array(res * res);
  let min = [1e9, 1e9, 1e9], max = [-1e9, -1e9, -1e9]; for (let i = 0; i < pos.length; i++) { const a = i % 3; min[a] = Math.min(min[a], pos[i]); max[a] = Math.max(max[a], pos[i]); }
  const c = min.map((m, a) => (m + max[a]) / 2), R = Math.hypot(...max.map((m, a) => m - min[a])) / 2 * 1.02, S = new Float32Array(nv * 3), bias = R * 2 / res * 1.6;
  for (let k = 0; k < dirs; k++) {
    const y = 1 - 2 * (k + .5) / dirs, r = Math.sqrt(1 - y * y), p = k * 2.399963; const d = [Math.cos(p) * r, y, Math.sin(p) * r];
    if (floor && d[1] < 0) continue;
    const up = Math.abs(d[1]) > .9 ? [1, 0, 0] : [0, 1, 0]; let rx = up[1] * d[2] - up[2] * d[1], ry = up[2] * d[0] - up[0] * d[2], rz = up[0] * d[1] - up[1] * d[0]; const l = Math.hypot(rx, ry, rz); rx /= l; ry /= l; rz /= l;
    const ux = d[1] * rz - d[2] * ry, uy = d[2] * rx - d[0] * rz, uz = d[0] * ry - d[1] * rx, q = res / (2 * R);
    for (let i = 0; i < nv; i++) { const X = pos[i * 3] - c[0], Y = pos[i * 3 + 1] - c[1], Z = pos[i * 3 + 2] - c[2]; S[i * 3] = (X * rx + Y * ry + Z * rz + R) * q; S[i * 3 + 1] = (X * ux + Y * uy + Z * uz + R) * q; S[i * 3 + 2] = X * d[0] + Y * d[1] + Z * d[2]; }
    z.fill(-1e9);
    for (let t = 0; t < tris.length; t += 3) {
      const a = tris[t] * 3, b = tris[t + 1] * 3, e = tris[t + 2] * 3, ax = S[a], ay = S[a + 1], bx = S[b], by = S[b + 1], cx = S[e], cy = S[e + 1], A = (bx - ax) * (cy - ay) - (by - ay) * (cx - ax); if (Math.abs(A) < 1e-9) continue;
      const x1 = Math.min(res - 1, Math.floor(Math.max(ax, bx, cx))), y1 = Math.min(res - 1, Math.floor(Math.max(ay, by, cy)));
      for (let y = Math.max(0, Math.floor(Math.min(ay, by, cy))); y <= y1; y++) for (let x = Math.max(0, Math.floor(Math.min(ax, bx, cx))); x <= x1; x++) {
        const px = x + .5, py = y + .5, w0 = ((bx - px) * (cy - py) - (by - py) * (cx - px)) / A, w1 = ((cx - px) * (ay - py) - (cy - py) * (ax - px)) / A, w2 = 1 - w0 - w1; if (w0 < 0 || w1 < 0 || w2 < 0) continue;
        const v = w0 * S[a + 2] + w1 * S[b + 2] + w2 * S[e + 2], o = y * res + x; if (v > z[o]) z[o] = v;
      }
    }
    for (let i = 0; i < nv; i++) {
      const w = nrm[i * 3] * d[0] + nrm[i * 3 + 1] * d[1] + nrm[i * 3 + 2] * d[2]; if (w <= .05) continue; wsum[i] += w;
      const x = Math.min(res - 1, Math.max(0, S[i * 3] | 0)), y = Math.min(res - 1, Math.max(0, S[i * 3 + 1] | 0)); if (z[y * res + x] <= S[i * 3 + 2] + bias / Math.max(.25, w)) ao[i] += w;
    }
  }
  for (let i = 0; i < nv; i++) ao[i] = wsum[i] ? ao[i] / wsum[i] : 1;
  return ao;
}
// geometry: {pos,nrm,uv,(si,sw),index}. Returns a new index with ~target tris.
export function simplify(g, target, { err = .05, flags = [], nw = .4, uw = .4, lock = null } = {}) {
  if (g.index.length / 3 <= target) return g.index;
  const nv = g.pos.length / 3, at = new Float32Array(nv * 5);
  for (let i = 0; i < nv; i++) { at[i * 5] = g.nrm[i * 3]; at[i * 5 + 1] = g.nrm[i * 3 + 1]; at[i * 5 + 2] = g.nrm[i * 3 + 2]; at[i * 5 + 3] = g.uv[i * 2]; at[i * 5 + 4] = g.uv[i * 2 + 1]; }
  const [idx] = M.simplifyWithAttributes(Uint32Array.from(g.index), Float32Array.from(g.pos), 3, at, 5, [nw, nw, nw, uw, uw], lock, target * 3, err, flags);
  return idx;
}
// far LODs: collapse first, across uv seams if needed. Loose parts are dropped only when that is not enough, smallest first:
// pruning with a large error limit may throw away a whole mattress or cabinet
export function reduce(g, target, { nw = .12, uw = .15, err = 1 } = {}) {
  const ok = r => r.length / 3 <= target * 1.25; let r = simplify(g, target, { err, nw, uw }); if (ok(r)) return r;
  r = simplify(g, target, { err, nw, uw, flags: ['Permissive'] }); if (ok(r)) return r;
  for (const e of [.004, .008, .015, .03, .05]) { r = simplify({ ...g, index: r }, target, { err: e, nw: nw / 4, uw: uw / 4, flags: ['Permissive', 'Prune'] }); if (ok(r)) break; } return r;
}
// outline and surface of a compacted mesh, to judge whether a LOD still is the same object
export function shapeOf(g) {
  const lo = [9e9, 9e9, 9e9], hi = [-9e9, -9e9, -9e9], q = g.pos; let area = 0; for (let i = 0; i < q.length; i++) { lo[i % 3] = Math.min(lo[i % 3], q[i]); hi[i % 3] = Math.max(hi[i % 3], q[i]); }
  for (let i = 0; i < g.index.length; i += 3) { const [a, c, d] = [g.index[i] * 3, g.index[i + 1] * 3, g.index[i + 2] * 3], u = [0, 1, 2].map(x => q[c + x] - q[a + x]), v = [0, 1, 2].map(x => q[d + x] - q[a + x]); area += Math.hypot(u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]) / 2; }
  return { size: hi.map((x, i) => x - lo[i]), area };
}
// null when fine, else what is wrong. a = LOD0, k = LOD number
export function shapeLoss(a, b, k) {
  const lost = Math.max(...a.size.map((x, i) => x - b.size[i])) / Math.max(...a.size); if (!(b.area > 0)) return 'empty'; if (lost > .12) return `outline lost ${(lost * 100) | 0} %`; if (b.area < a.area * (k > 1 ? .4 : .6)) return `only ${(b.area / a.area * 100) | 0} % of the surface left`; return null;
}
export function compact(g, index) { // keep only referenced vertices
  const map = new Map(), idx = new Uint32Array(index.length); for (let i = 0; i < index.length; i++) { let k = map.get(index[i]); if (k === undefined) map.set(index[i], k = map.size); idx[i] = k; }
  const old = [...map.keys()], out = { index: idx, ...(g.groups ? { groups: g.groups } : {}) };
  for (const [k, n] of [['pos', 3], ['nrm', 3], ['uv', 2], ['si', 4], ['sw', 4], ['col', 3]]) if (g[k]) { const a = new g[k].constructor(old.length * n); old.forEach((o, i) => { for (let c = 0; c < n; c++) a[i * n + c] = g[k][o * n + c]; }); out[k] = a; }
  return out;
}
// One .bin per asset; the manifest keeps {off,n} views. Normals go to int16, positions and uvs stay float.
export class Bin {
  constructor() { this.parts = []; this.len = 0; }
  add(typed) { const pad = (4 - this.len % 4) % 4; if (pad) { this.parts.push(Buffer.alloc(pad)); this.len += pad; } const off = this.len, b = Buffer.from(typed.buffer, typed.byteOffset, typed.byteLength); this.parts.push(b); this.len += b.length; return off; }
  geo(g) {
    const nv = g.pos.length / 3; for (const [k, n] of [['pos', 3], ['nrm', 3], ['uv', 2], ['si', 4], ['sw', 4], ['col', 3]]) if (g[k]) { if (g[k].length !== nv * n) throw new Error(`geometry: ${k} has ${g[k].length} values for ${nv} vertices`); const i = g[k].findIndex(x => !Number.isFinite(x)); if (i >= 0) throw new Error(`geometry: ${k} of vertex ${(i / n) | 0} is not a number`); }
    if (!nv || !g.index.length || g.index.length % 3) throw new Error('geometry: no triangles'); for (const i of g.index) if (!(i < nv)) throw new Error(`geometry: index ${i} of ${nv} vertices`);
    const n16 = new Int16Array(nv * 3); for (let i = 0; i < n16.length; i++) n16[i] = Math.round(Math.max(-1, Math.min(1, g.nrm[i])) * 32767);
    const r = { nv, ni: g.index.length, pos: this.add(Float32Array.from(g.pos)), nrm: this.add(n16), uv: this.add(Float32Array.from(g.uv)) };
    if (g.si) { r.si = this.add(Uint8Array.from(g.si)); r.sw = this.add(Uint8Array.from(g.sw)); }
    if (g.col) r.col = this.add(Uint8Array.from(g.col, v => Math.round(v * 255)));
    r.i32 = nv > 65535 ? 1 : 0; r.idx = this.add(r.i32 ? Uint32Array.from(g.index) : Uint16Array.from(g.index));
    if (g.groups) r.groups = g.groups; return r;
  }
  bytes() { return Buffer.concat(this.parts); }
}
