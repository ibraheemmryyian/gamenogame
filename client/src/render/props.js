// Instanced props with per-instance LOD and culling. One field handles furniture, cars, street props, trees.
import * as THREE from 'three';
import { patch, CASTER } from './core.js';

const _s = new THREE.Sphere(), _m = new THREE.Matrix4();
const matCache = new WeakMap(), CELL = 32;
// three recompiles a shared depth material every time it alternates between plain and instanced meshes, so instances get their own
export const instancedDepth = new THREE.MeshDepthMaterial(); instancedDepth.side = THREE.DoubleSide; const blank = new THREE.MeshBasicMaterial(); blank.shadowSide = THREE.DoubleSide;
/** clone + patch an asset material once per variant */
export function useMaterial(mat, key, opts) {
  if (Array.isArray(mat)) return mat.map(m => useMaterial(m, key, opts));
  let c = matCache.get(mat); if (!c) matCache.set(mat, c = {}); if (c[key]) return c[key];
  if (typeof opts === 'function') opts = opts(mat); const m = mat.clone(); if (m.transparent) m.forceSinglePass = true; if (m.transparent && !m.alphaTest && opts.cutout) { m.transparent = false; m.alphaTest = .4; m.depthWrite = true; }
  if (m.alphaTest > 0) m.alphaToCoverage = opts.a2c !== false;
  return c[key] = patch(m, { ...opts, key: key + (opts.key || '') + (m.type || '') });
}

export class PropField {
  constructor(assets, { max = 1e9, shadowDist = 40, lodScale = 1, key = 'prop', patchOpts = {}, minPx = 0, wet = true } = {}) {
    this.assets = assets; this.group = new THREE.Group(); this.group.name = key; this.models = new Map(); this.max = max; this.shadowDist = shadowDist; this.lodScale = lodScale; this.key = key; this.po = typeof patchOpts === 'function' ? m => ({ sky: 'attr', wet, ...patchOpts(m) }) : { sky: 'attr', wet, ...patchOpts }; this.missing = new Set(); this.minPx = minPx; this.shown = 0;
  }
  _model(name) {
    let m = this.models.get(name); if (m !== undefined) return m;
    let p = null; try { p = this.assets?.prop?.(name) || null; } catch (e) { p = null; }
    if (p?.missing) p = null; if (!p?.lods?.length) { if (!this.missing.has(name)) { this.missing.add(name); console.warn('[render] prop missing: ' + name); } this.models.set(name, null); return null; }
    const lods = p.lods.filter(l => (l.geometry.index?.count ?? l.geometry.attributes.position.count) > 0).map((l, i) => { const [geo, mat] = i >= 2 ? fewerParts(l.geometry, l.material) : [l.geometry, l.material]; return { geo, mat, raw: l }; }).map(({ geo, mat, raw: l }, i) => ({ geo, mat: useMaterial(mat, this.key + '', this.po), dist: l.dist ?? [0, 18, 45, 90][i] ?? 1e9, mesh: null, n: 0 }));
    // `dist` may mean "use from" or "use until"; normalise to use-from
    if (lods.length > 1 && lods[0].dist > 0) { const d = lods.map(l => l.dist); lods.forEach((l, i) => l.dist = i ? d[i - 1] : 0); }
    const bs = p.lods[0].geometry; if (!bs.boundingSphere) bs.computeBoundingSphere();
    m = { name, lods, cells: new Map(), c: bs.boundingSphere.center.clone(), r: bs.boundingSphere.radius, size: p.size }; this.models.set(name, m); return m;
  }
  has(name) { return !!this._model(name); }
  add(name, x, y, z, rot = 0, s = 1, sky = 1, tint = null, matrix = null) {
    const m = this._model(name); if (!m) return null;
    const mt = new Float32Array(16); if (matrix) mt.set(matrix); else { const a = Math.sin(rot) * s, c = Math.cos(rot) * s; mt.set([c, 0, -a, 0, 0, s, 0, 0, a, 0, c, 0, x, y, z, 1]); }
    const it = { m, mt, x: mt[12], y: mt[13], z: mt[14], s, sky, tint, on: true }; const e = mt;
    it.bx = e[0] * m.c.x + e[4] * m.c.y + e[8] * m.c.z + e[12]; it.by = e[1] * m.c.x + e[5] * m.c.y + e[9] * m.c.z + e[13]; it.bz = e[2] * m.c.x + e[6] * m.c.y + e[10] * m.c.z + e[14]; it.r = m.r * s;
    this._cell(m, it); return it;
  }
  _cell(m, it) { // items live in square cells so far away or off-screen ones are skipped wholesale
    const k = Math.floor(it.bx / CELL) * 4096 + Math.floor(it.bz / CELL); let c = m.cells.get(k); if (!c) m.cells.set(k, c = { k, a: [], x0: 1e9, y0: 1e9, z0: 1e9, x1: -1e9, y1: -1e9, z1: -1e9, mr: 0, x: 0, y: 0, z: 0, r: 0 });
    c.a.push(it); it.cell = c; m.mr = Math.max(m.mr || 0, it.r); c.x0 = Math.min(c.x0, it.bx); c.x1 = Math.max(c.x1, it.bx); c.y0 = Math.min(c.y0, it.by); c.y1 = Math.max(c.y1, it.by); c.z0 = Math.min(c.z0, it.bz); c.z1 = Math.max(c.z1, it.bz); c.mr = Math.max(c.mr, it.r); c.x = (c.x0 + c.x1) / 2; c.y = (c.y0 + c.y1) / 2; c.z = (c.z0 + c.z1) / 2; c.r = Math.hypot(c.x1 - c.x0, c.y1 - c.y0, c.z1 - c.z0) / 2 + c.mr * 1.6 + 1;
  }
  remove(it) { if (!it?.cell) return; const c = it.cell, a = c.a, i = a.indexOf(it); if (i >= 0) { a[i] = a[a.length - 1]; a.pop(); } if (!a.length) it.m.cells.delete(c.k); it.cell = null; }
  _mesh(m, l, need) {
    if (l.mesh && l.cap >= need) return l.mesh;
    if (l.mesh) { this.group.remove(l.mesh); l.mesh.geometry.dispose(); l.mesh.dispose(); }
    l.cap = Math.max(16, Math.ceil(need * 1.5)); const g = new THREE.BufferGeometry(); for (const k in l.geo.attributes) g.setAttribute(k, l.geo.attributes[k]); g.setIndex(l.geo.index); g.groups = l.shadowOnly ? [] : l.geo.groups; g.boundingSphere = l.geo.boundingSphere; g.boundingBox = l.geo.boundingBox;
    const im = l.mesh = new THREE.InstancedMesh(g, l.mat, l.cap); im.instanceMatrix.setUsage(THREE.DynamicDrawUsage); im.frustumCulled = false; im.matrixAutoUpdate = false; if (l.solid) im.customDepthMaterial = instancedDepth;
    if (l.shadowOnly) { im.castShadow = true; im.layers.set(CASTER); } else { g.setAttribute('aSky', new THREE.InstancedBufferAttribute(new Float32Array(l.cap), 1).setUsage(THREE.DynamicDrawUsage)); im.instanceColor = new THREE.InstancedBufferAttribute(new Float32Array(l.cap * 3).fill(1), 3).setUsage(THREE.DynamicDrawUsage); im.castShadow = !m.sh && l.dist < this.shadowDist; im.receiveShadow = true; }
    this.group.add(im); return im;
  }
  /** opaque models cast through one merged, simpler mesh instead of one draw per material and level */
  _shadow(m) { if (m.sh !== undefined) return; const solid = m.lods.every(l => [].concat(l.mat).every(q => !(q.alphaTest > 0))); m.sh = null; if (!solid || m.lods[0].mat.transparent) return; for (const l of m.lods) l.solid = true; if (this.shadowDist > 0) { const l = m.lods[Math.min(1, m.lods.length - 1)]; m.sh = { geo: l.geo, mat: blank, solid: true, shadowOnly: true, dist: 0, mesh: null, pick: [] }; } }
  /** the cells within reach: by key when that is fewer than all of them */
  _near(m, x, z, reach) { const i0 = Math.floor((x - reach) / CELL), i1 = Math.floor((x + reach) / CELL), j0 = Math.floor((z - reach) / CELL), j1 = Math.floor((z + reach) / CELL); if (!((i1 - i0 + 1) * (j1 - j0 + 1) < m.cells.size)) return m.cells.values(); const out = this._cl ||= []; out.length = 0; for (let i = i0; i <= i1; i++) for (let j = j0; j <= j1; j++) { const c = m.cells.get(i * 4096 + j); if (c) out.push(c); } return out; }
  _fill(m, l) {
    const n = l.pick.length; if (!n) { if (l.mesh) l.mesh.visible = false; l.prev = null; return; } const cap = l.cap, im = this._mesh(m, l, n);
    // with the whole map in view a field can draw ten thousand instances: when the camera holds still the picks repeat, so only
    // what changed goes to the card (matrices are 64 bytes each; the fade share of the trees in their change-over band does change)
    const P = l.prev, same = !this.dirty && P && P.length === n && cap === l.cap && P.every((q, i) => q === l.pick[i]); if (!same) l.prev = l.pick.slice();
    const M = im.instanceMatrix.array, up = []; if (!same) { for (let i = 0; i < n; i++) M.set(l.pick[i].mt, i * 16); up.push(im.instanceMatrix); }
    if (!l.shadowOnly) { const C = im.instanceColor.array, S = im.geometry.attributes.aSky.array; if (!same || m.fade) { for (let i = 0; i < n; i++) S[i] = m.fade ? l.pick[i].near : l.pick[i].sky; up.push(im.geometry.attributes.aSky); }
      if (!same) { for (let i = 0; i < n; i++) { const t = l.pick[i].tint; if (t) { C[i * 3] = t[0]; C[i * 3 + 1] = t[1]; C[i * 3 + 2] = t[2]; } else C[i * 3] = C[i * 3 + 1] = C[i * 3 + 2] = 1; } up.push(im.instanceColor); } this.shown += n; }
    for (const a of up) { a.clearUpdateRanges(); a.addUpdateRange(0, n * a.itemSize); a.needsUpdate = true; } im.count = n; im.visible = true;
  }
  cull(cam, frustum, tanHalf) {
    this.shown = 0; const cx = cam.x, cy = cam.y, cz = cam.z, max = this.max, sd = this.shadowDist, px = this.minPx * tanHalf;
    for (const m of this.models.values()) {
      if (!m) continue; this._shadow(m); const L = m.lods, sh = m.sh; for (const l of L) (l.pick ||= []).length = 0; if (sh) sh.pick.length = 0;
      for (const c of this._near(m, cx, cz, max + (m.mr || 0) * 1.6 + 1)) {
        const ex = c.x - cx, ey = c.y - cy, ez = c.z - cz, dc = Math.sqrt(ex * ex + ey * ey + ez * ez), dn = dc - c.r; if (dn > max || (px && dn > 0 && c.mr / dn < px)) continue; _s.center.set(c.x, c.y, c.z); _s.radius = c.r; const vis = frustum.intersectsSphere(_s); if (!vis && dn > sd) continue; const items = c.a; let whole = vis; if (vis) for (let i = 0; i < 6; i++) if (frustum.planes[i].distanceToPoint(_s.center) < c.r) { whole = false; break; }
        for (let i = 0; i < items.length; i++) {
          const it = items[i]; if (!it.on) continue; const dx = it.bx - cx, dy = it.by - cy, dz = it.bz - cz, d2 = dx * dx + dy * dy + dz * dz, lim = max + it.r; if (d2 > lim * lim) continue;
          const d = Math.sqrt(d2); if (px && d > it.r && it.r / d < px) continue; if (sh && d < sd) sh.pick.push(it);
          if (!whole) { _s.center.set(it.bx, it.by, it.bz); _s.radius = it.r; } if (!whole && (sh || !(d < sd)) && !(vis && frustum.intersectsSphere(_s))) continue;
          const e = d * this.lodScale / it.s; let k = L.length - 1; while (k > 0 && e < L[k].dist) k--; if (m.fade) { const f = L.length - 1, u = (L[f].dist + m.fade - e) / (2 * m.fade); it.near = u < 0 ? 0 : u > 1 ? 1 : u; if (u > 0 && u < 1) { L[f].pick.push(it); if (k === f) k--; } } L[k].pick.push(it);
        }
      }
      for (const l of L) this._fill(m, l); if (sh) this._fill(m, sh);
    }
  }
}
/** far away, the small parts of a many-material model (seats, rims, trim) share one dark material */
function fewerParts(geo, mat) {
  if (!Array.isArray(mat) || mat.length < 4 || !geo.groups.length) return [geo, mat]; const rest = mat.findIndex(m => /dark/.test(m.name)); if (rest < 0) return [geo, mat]; const src = geo.index.array, idx = new src.constructor(src.length), groups = []; let at = 0;
  const big = geo.groups.filter(g => mat[g.materialIndex].userData.paint || mat[g.materialIndex].userData.glass), small = geo.groups.filter(g => !big.includes(g)), put = l => { const s = at; for (const g of l) { idx.set(src.subarray(g.start, g.start + g.count), at); at += g.count; } return at - s; };
  const mats = []; for (const g of big) { const s = at; put([g]); groups.push({ start: s, count: g.count, materialIndex: mats.push(mat[g.materialIndex]) - 1 }); } const s = at, n = put(small); if (n) groups.push({ start: s, count: n, materialIndex: mats.push(mat[rest]) - 1 });
  const o = new THREE.BufferGeometry(); for (const k in geo.attributes) o.setAttribute(k, geo.attributes[k]); o.setIndex(new THREE.BufferAttribute(idx, 1)); o.groups = groups; o.boundingSphere = geo.boundingSphere; o.boundingBox = geo.boundingBox; return [o, mats];
}
/** register a model built in code: lods = [{geometry, material(already patched), dist}] */
PropField.prototype.define = function (name, lods) {
  const g = lods[0].geometry; if (!g.boundingSphere) g.computeBoundingSphere();
  this.models.set(name, { name, lods: lods.map(l => ({ geo: l.geometry, mat: l.material, dist: l.dist || 0, mesh: null, n: 0 })), cells: new Map(), c: g.boundingSphere.center.clone(), r: g.boundingSphere.radius, size: null });
};
