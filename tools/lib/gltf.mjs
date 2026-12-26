// Reads a separate-file .gltf into flat world-space primitives.
import fs from 'node:fs';
import path from 'node:path';
import { Matrix4, Matrix3, Vector3, Quaternion } from 'three';
const T = { 5120: Int8Array, 5121: Uint8Array, 5122: Int16Array, 5123: Uint16Array, 5125: Uint32Array, 5126: Float32Array }, N = { SCALAR: 1, VEC2: 2, VEC3: 3, VEC4: 4 };
export function readGltf(file) {
  const j = JSON.parse(fs.readFileSync(file, 'utf8')), dir = path.dirname(file), bufs = j.buffers.map(b => fs.readFileSync(path.join(dir, decodeURIComponent(b.uri))));
  const acc = i => {
    const a = j.accessors[i], v = j.bufferViews[a.bufferView], C = T[a.componentType], n = N[a.type], sz = C.BYTES_PER_ELEMENT, st = v.byteStride || n * sz, b = bufs[v.buffer], o = (v.byteOffset || 0) + (a.byteOffset || 0);
    if (st === n * sz && (b.byteOffset + o) % sz === 0) return new C(b.buffer, b.byteOffset + o, a.count * n);
    const out = new C(a.count * n), dv = new DataView(b.buffer, b.byteOffset), rd = { 5120: 'getInt8', 5121: 'getUint8', 5122: 'getInt16', 5123: 'getUint16', 5125: 'getUint32', 5126: 'getFloat32' }[a.componentType];
    for (let k = 0; k < a.count; k++) for (let c = 0; c < n; c++) out[k * n + c] = dv[rd](o + k * st + c * sz, true); return out;
  };
  const tex = t => { if (!t) return null; const img = j.images[j.textures[t.index].source]; return img?.uri ? path.join(dir, decodeURIComponent(img.uri)) : null; };
  const mats = (j.materials || []).map(m => { const p = m.pbrMetallicRoughness || {}; return { name: m.name, map: tex(p.baseColorTexture), arm: tex(p.metallicRoughnessTexture) || tex(m.occlusionTexture), normal: tex(m.normalTexture), alpha: m.alphaMode || 'OPAQUE', cutoff: m.alphaCutoff ?? .5, double: !!m.doubleSided, color: p.baseColorFactor || [1, 1, 1, 1], rough: p.roughnessFactor ?? 1, metal: p.metallicFactor ?? 1 }; });
  const prims = [], walk = (i, M) => {
    const n = j.nodes[i], L = new Matrix4(); if (n.matrix) L.fromArray(n.matrix); else L.compose(new Vector3(...(n.translation || [0, 0, 0])), new Quaternion(...(n.rotation || [0, 0, 0, 1])), new Vector3(...(n.scale || [1, 1, 1])));
    const W = M.clone().multiply(L);
    if (n.mesh !== undefined) for (const p of j.meshes[n.mesh].primitives) {
      const P = acc(p.attributes.POSITION), NM = p.attributes.NORMAL !== undefined ? acc(p.attributes.NORMAL) : null, UV = p.attributes.TEXCOORD_0 !== undefined ? acc(p.attributes.TEXCOORD_0) : new Float32Array(P.length / 3 * 2), nm = new Matrix3().getNormalMatrix(W), v = new Vector3(), pos = new Float32Array(P.length), nrm = new Float32Array(P.length), e = W.elements;
      for (let k = 0; k < P.length; k += 3) { const x = P[k], y = P[k + 1], z = P[k + 2]; pos[k] = e[0] * x + e[4] * y + e[8] * z + e[12]; pos[k + 1] = e[1] * x + e[5] * y + e[9] * z + e[13]; pos[k + 2] = e[2] * x + e[6] * y + e[10] * z + e[14]; if (NM) { v.set(NM[k], NM[k + 1], NM[k + 2]).applyMatrix3(nm).normalize(); nrm[k] = v.x; nrm[k + 1] = v.y; nrm[k + 2] = v.z; } }
      const index = p.indices !== undefined ? Uint32Array.from(acc(p.indices)) : Uint32Array.from({ length: P.length / 3 }, (_, q) => q); if (W.determinant() < 0) for (let q = 0; q < index.length; q += 3) { const t = index[q]; index[q] = index[q + 1]; index[q + 1] = t; }
      prims.push({ node: n.name || '', pos, nrm, uv: Float32Array.from(UV), index, mat: mats[p.material] || { name: 'none', color: [.7, .7, .7, 1], alpha: 'OPAQUE', rough: .8, metal: 0 } });
    }
    for (const c of n.children || []) walk(c, W);
  };
  for (const r of j.scenes[j.scene || 0].nodes) walk(r, new Matrix4()); return prims;
}
export const bounds = prims => { const a = [1e9, 1e9, 1e9], b = [-1e9, -1e9, -1e9]; for (const p of prims) for (let i = 0; i < p.pos.length; i++) { const c = i % 3; if (p.pos[i] < a[c]) a[c] = p.pos[i]; if (p.pos[i] > b[c]) b[c] = p.pos[i]; } return { min: a, max: b, size: b.map((x, i) => x - a[i]) }; };
