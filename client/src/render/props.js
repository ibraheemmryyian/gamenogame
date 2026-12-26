// Instanced props with per-instance LOD and culling. One field handles furniture, cars, street props, trees.
import * as THREE from 'three';
import { patch } from './core.js';

const _s = new THREE.Sphere(), _m = new THREE.Matrix4();
const matCache = new WeakMap();
/** clone + patch an asset material once per variant */
export function useMaterial(mat, key, opts) {
  if (Array.isArray(mat)) return mat.map(m => useMaterial(m, key, opts));
  let c = matCache.get(mat); if (!c) matCache.set(mat, c = {}); if (c[key]) return c[key];
  if (typeof opts === 'function') opts = opts(mat); const m = mat.clone(); if (m.transparent && !m.alphaTest && opts.cutout) { m.transparent = false; m.alphaTest = .4; m.depthWrite = true; }
  if (m.alphaTest > 0) m.alphaToCoverage = opts.a2c !== false;
  return c[key] = patch(m, { ...opts, key: key + (m.type || '') });
}

export class PropField {
  constructor(assets, { max = 1e9, shadowDist = 40, lodScale = 1, key = 'prop', patchOpts = {}, minPx = 0, wet = true } = {}) {
    this.assets = assets; this.group = new THREE.Group(); this.group.name = key; this.models = new Map(); this.max = max; this.shadowDist = shadowDist; this.lodScale = lodScale; this.key = key; this.po = typeof patchOpts === 'function' ? m => ({ sky: 'attr', wet, ...patchOpts(m) }) : { sky: 'attr', wet, ...patchOpts }; this.missing = new Set(); this.minPx = minPx; this.shown = 0;
  }
  _model(name) {
    let m = this.models.get(name); if (m !== undefined) return m;
    let p = null; try { p = this.assets?.prop?.(name) || null; } catch (e) { p = null; }
    if (p?.missing) p = null; if (!p?.lods?.length) { if (!this.missing.has(name)) { this.missing.add(name); console.warn('[render] prop missing: ' + name); } this.models.set(name, null); return null; }
    const lods = p.lods.filter(l => (l.geometry.index?.count ?? l.geometry.attributes.position.count) > 0).map((l, i) => ({ geo: l.geometry, mat: useMaterial(l.material, this.key + '', this.po), dist: l.dist ?? [0, 18, 45, 90][i] ?? 1e9, mesh: null, n: 0 }));
    // `dist` may mean "use from" or "use until"; normalise to use-from
    if (lods.length > 1 && lods[0].dist > 0) { const d = lods.map(l => l.dist); lods.forEach((l, i) => l.dist = i ? d[i - 1] : 0); }
    const bs = p.lods[0].geometry; if (!bs.boundingSphere) bs.computeBoundingSphere();
    m = { name, lods, items: [], c: bs.boundingSphere.center.clone(), r: bs.boundingSphere.radius, size: p.size }; this.models.set(name, m); return m;
  }
  has(name) { return !!this._model(name); }
  add(name, x, y, z, rot = 0, s = 1, sky = 1, tint = null, matrix = null) {
    const m = this._model(name); if (!m) return null;
    const mt = new Float32Array(16); if (matrix) mt.set(matrix); else { const a = Math.sin(rot) * s, c = Math.cos(rot) * s; mt.set([c, 0, -a, 0, 0, s, 0, 0, a, 0, c, 0, x, y, z, 1]); }
    const it = { m, mt, x: mt[12], y: mt[13], z: mt[14], s, sky, tint, on: true }; const e = mt;
    it.bx = e[0] * m.c.x + e[4] * m.c.y + e[8] * m.c.z + e[12]; it.by = e[1] * m.c.x + e[5] * m.c.y + e[9] * m.c.z + e[13]; it.bz = e[2] * m.c.x + e[6] * m.c.y + e[10] * m.c.z + e[14]; it.r = m.r * s;
    m.items.push(it); return it;
  }
  remove(it) { if (!it) return; const a = it.m.items, i = a.indexOf(it); if (i >= 0) { a[i] = a[a.length - 1]; a.pop(); } }
  _mesh(m, l, need) {
    if (l.mesh && l.cap >= need) return l.mesh;
    if (l.mesh) { this.group.remove(l.mesh); l.mesh.geometry.dispose(); l.mesh.dispose(); }
    l.cap = Math.max(16, Math.ceil(need * 1.5)); const g = new THREE.BufferGeometry(); for (const k in l.geo.attributes) g.setAttribute(k, l.geo.attributes[k]); g.setIndex(l.geo.index); g.groups = l.geo.groups; g.boundingSphere = l.geo.boundingSphere; g.boundingBox = l.geo.boundingBox;
    g.setAttribute('aSky', new THREE.InstancedBufferAttribute(new Float32Array(l.cap), 1).setUsage(THREE.DynamicDrawUsage));
    const im = l.mesh = new THREE.InstancedMesh(g, l.mat, l.cap); im.instanceMatrix.setUsage(THREE.DynamicDrawUsage); im.instanceColor = new THREE.InstancedBufferAttribute(new Float32Array(l.cap * 3).fill(1), 3).setUsage(THREE.DynamicDrawUsage); im.frustumCulled = false; im.matrixAutoUpdate = false; im.castShadow = this.shadowDist > 0; im.receiveShadow = true; this.group.add(im); return im;
  }
  cull(cam, frustum, tanHalf) {
    this.shown = 0; const cx = cam.x, cy = cam.y, cz = cam.z, max = this.max;
    for (const m of this.models.values()) {
      if (!m) continue; const L = m.lods; for (const l of L) l.pick = l.pick || [], l.pick.length = 0;
      const items = m.items;
      for (let i = 0; i < items.length; i++) {
        const it = items[i]; if (!it.on) continue; const dx = it.bx - cx, dy = it.by - cy, dz = it.bz - cz, d2 = dx * dx + dy * dy + dz * dz, lim = max + it.r; if (d2 > lim * lim) continue;
        const d = Math.sqrt(d2); if (this.minPx && d > it.r && it.r / (d * tanHalf) < this.minPx) continue;
        _s.center.set(it.bx, it.by, it.bz); _s.radius = it.r; if (!(d < this.shadowDist) && !frustum.intersectsSphere(_s)) continue;
        const e = d * this.lodScale / it.s; let k = L.length - 1; while (k > 0 && e < L[k].dist) k--; L[k].pick.push(it);
      }
      for (const l of L) {
        const n = l.pick.length; if (!n) { if (l.mesh) l.mesh.visible = false; continue; }
        const im = this._mesh(m, l, n), M = im.instanceMatrix.array, C = im.instanceColor.array, S = im.geometry.attributes.aSky.array;
        for (let i = 0; i < n; i++) { const it = l.pick[i]; M.set(it.mt, i * 16); S[i] = it.sky; const t = it.tint; if (t) { C[i * 3] = t[0]; C[i * 3 + 1] = t[1]; C[i * 3 + 2] = t[2]; } else C[i * 3] = C[i * 3 + 1] = C[i * 3 + 2] = 1; }
        for (const a of [im.instanceMatrix, im.instanceColor, im.geometry.attributes.aSky]) { a.clearUpdateRanges(); a.addUpdateRange(0, n * a.itemSize); a.needsUpdate = true; }
        im.count = n; im.visible = true; this.shown += n;
      }
    }
  }
}
/** register a model built in code: lods = [{geometry, material(already patched), dist}] */
PropField.prototype.define = function (name, lods) {
  const g = lods[0].geometry; if (!g.boundingSphere) g.computeBoundingSphere();
  this.models.set(name, { name, lods: lods.map(l => ({ geo: l.geometry, mat: l.material, dist: l.dist || 0, mesh: null, n: 0 })), items: [], c: g.boundingSphere.center.clone(), r: g.boundingSphere.radius, size: null });
};
