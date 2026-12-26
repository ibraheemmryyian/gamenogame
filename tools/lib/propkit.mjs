// Turns a list of primitives (from glTF or procedural code) into LODs + deduplicated webp materials.
import fs from 'node:fs';
import path from 'node:path';
import sharp from 'sharp';
import { Matrix4, Matrix3, Vector3, Euler } from 'three';
import { readGltf, bounds } from './gltf.mjs';
import { loadImage, keyBlack } from './atlas.mjs';
import { simplify, reduce, compact, shapeOf, shapeLoss, Bin } from './geo.mjs';
import { writeAtomic, writeHashed } from './publish.mjs';
export class Kit {
  // base: a manifest to add to (partial builds); its material indices stay valid
  constructor(src, out, base) { this.src = src; this.out = out; this.materials = [...(base?.materials || [])]; this.matKey = new Map(this.materials.map((m, i) => [JSON.stringify(m), i])); this.jobs = []; this.texKey = new Map(); this.props = { ...(base?.props || {}) }; fs.mkdirSync(path.join(out, 'props'), { recursive: true }); fs.mkdirSync(path.join(out, 'tex'), { recursive: true }); }
  texture(file, kind, size, tune) { // kind: map | normal | arm. Skips work when the output is newer than the source
    if (!file) return undefined; if (!fs.existsSync(file)) { console.log('  missing texture ' + path.basename(file)); return undefined; }
    const rel = path.relative(this.src, file).replace(/\\/g, '/'), key = rel + kind + size + JSON.stringify(tune || 0); if (this.texKey.has(key)) return this.texKey.get(key);
    const parts = rel.split('/'), base = parts.includes('models') || parts.includes('textures') ? parts[2] + '_' + path.basename(file) : parts.join('_'), name = `tex/${base.replace(/\.\w+$/, '')}_${kind[0]}${size}${tune ? '_' + (this.texKey.size.toString(36)) : ''}.webp`.replace(/_(\dk|1k)/g, '');
    this.texKey.set(key, name);
    this.jobs.push(async () => {
      const f = path.join(this.out, name); if (!process.env.FORCE && !tune && fs.existsSync(f) && fs.statSync(f).mtimeMs > fs.statSync(file).mtimeMs) return;
      let src = file; if (tune?.key) { const im = keyBlack(await loadImage(file)); src = await sharp(im.data, { raw: { width: im.w, height: im.h, channels: 4 } }).png().toBuffer(); }
      let s = sharp(src).resize(size, size, { fit: 'fill', kernel: 'lanczos3' }).toColourspace('srgb');
      if (kind === 'normal') { const { data, info } = await s.removeAlpha().raw().toBuffer({ resolveWithObject: true }); for (let i = 1; i < data.length; i += info.channels) data[i] = 255 - data[i]; s = sharp(data, { raw: info }); }
      else if (kind === 'map' && tune) { if (tune.mod) s = s.modulate(tune.mod); if (tune.mul) s = s.linear([...tune.mul, ...((await sharp(src).metadata()).hasAlpha ? [1] : [])], [0, 0, 0, ...((await sharp(src).metadata()).hasAlpha ? [0] : [])]); }
      writeAtomic(f, await s.webp({ quality: kind === 'normal' ? 86 : kind === 'arm' ? 78 : 83, alphaQuality: 92, smartSubsample: true, effort: 3 }).toBuffer());
    }); return name;
  }
  material(m, o = {}) {
    const [a, b, c] = o.ts || [1024, 512, 512], glass = o.glass ? o.glass.test(m.name) : m.alpha === 'BLEND' && /glass/i.test(m.name), cut = !glass && m.alpha !== 'OPAQUE';
    const r = m.ready ? { ...m, ready: undefined } : { name: m.name, map: this.texture(m.map, 'map', a, cut && /\.jpg$/.test(m.map || '') ? { ...o.tune, key: 1 } : o.tune), normal: this.texture(m.normal, 'normal', b), arm: this.texture(m.arm, 'arm', c), color: m.map ? undefined : m.color.slice(0, 3), rough: m.arm ? undefined : m.rough, metal: m.arm ? undefined : m.metal, double: m.double || cut || undefined, alphaTest: cut ? (o.alphaTest ?? .4) : undefined, foliage: (o.foliage && cut) || undefined };
    if (glass) Object.assign(r, { opacity: .28, glass: true, map: undefined, arm: undefined, color: [.5, .55, .55], rough: .08, metal: 0 });
    const k = JSON.stringify(r); if (!this.matKey.has(k)) { this.matKey.set(k, this.materials.length); this.materials.push(r); } return this.matKey.get(k);
  }
  // o: {id, nodes, skip, rot:[x,y,z] degrees, scale, origin:'floor'|'keep'|[x,y,z], tris:[lod0,lod1,...], dist:[..], min:{material name:[lod0,...]} triangles a small part always keeps}
  gltf(name, o) { const f = path.join(this.src, 'ph', 'models', o.id, o.id + '.gltf'); let p = readGltf(f); if (o.nodes) p = p.filter(q => o.nodes.test(q.node)); if (o.skip) p = p.filter(q => !o.skip.test(q.node) && !o.skip.test(q.mat.name)); if (!p.length) throw new Error('no nodes left for ' + name); return this.add(name, p, o); }
  add(name, prims, o = {}) {
    const M = new Matrix4().makeRotationFromEuler(new Euler(...(o.rot || [0, 0, 0]).map(d => d * Math.PI / 180), 'XYZ')).scale(new Vector3().setScalar(o.scale || 1)); prims = prims.map(p => xform(p, M));
    let b = bounds(prims); const org = o.origin || 'floor', t = org === 'floor' ? [-(b.min[0] + b.max[0]) / 2, -b.min[1], -(b.min[2] + b.max[2]) / 2] : Array.isArray(org) ? org : null; if (t) prims = prims.map(p => xform(p, new Matrix4().makeTranslation(...t))); b = bounds(prims);
    const by = new Map(); for (const p of prims) { const k = this.material(p.mat, o); (by.get(k) || by.set(k, []).get(k)).push(p); }
    const mats = [...by.keys()], groups = mats.map(k => merge(by.get(k))), total = groups.reduce((s, g) => s + g.index.length / 3, 0), sz = Math.max(...b.size), tris = o.tris || [Math.min(total, 6000), 1200], dist = o.dist || [0, Math.max(6, sz * 9), Math.max(18, sz * 28), sz * 70], bin = new Bin(), lods = [];
    const leafy = mats.some(k => this.materials[k].foliage); let prev = null, full = null; for (const [i, n0] of tris.entries()) {
      const build = n => join(groups.map((g, gi) => { const share = Math.max(8, o.min?.[this.materials[mats[gi]].name]?.[i] ?? 0, Math.round(n * g.index.length / 3 / total)); return compact(g, i ? reduce(g, share) : simplify(g, share, { err: 1, nw: .35, uw: .5 })); }));
      let m = build(n0); if (!i) full = shapeOf(m); else if (!leafy) for (let q = 1.5; q < 8 && shapeLoss(full, shapeOf(m), i); q *= 1.5) m = build(n0 * q); // more triangles until it still is the same object
      if (prev && m.index.length > prev * .85) continue; prev = m.index.length; lods.push({ geo: bin.geo(m), mats, dist: +dist[i].toFixed(1) });
    }
    return this.write(name, bin, lods, b.size, o.extra);
  }
  write(name, bin, lods, size, extra) { const f = writeHashed(this.out, `props/${name}.bin`, bin.bytes()); this.props[name] = { bin: f, lods, size: size.map(x => +x.toFixed(3)), ...(extra ? { extra } : {}) }; return this.props[name]; }
  async flush(n = 6) { const q = this.jobs.splice(0); let bad = 0; await Promise.all(Array.from({ length: n }, async () => { while (q.length) { try { await q.shift()(); } catch (e) { bad++; console.log('  texture failed: ' + e.message); } } })); return bad; }
}
export function xform(p, M) { const N = new Matrix3().getNormalMatrix(M), e = M.elements, n = N.elements, pos = new Float32Array(p.pos.length), nrm = new Float32Array(p.pos.length); for (let i = 0; i < pos.length; i += 3) { const x = p.pos[i], y = p.pos[i + 1], z = p.pos[i + 2]; pos[i] = e[0] * x + e[4] * y + e[8] * z + e[12]; pos[i + 1] = e[1] * x + e[5] * y + e[9] * z + e[13]; pos[i + 2] = e[2] * x + e[6] * y + e[10] * z + e[14]; const a = p.nrm[i], b = p.nrm[i + 1], c = p.nrm[i + 2]; const u = n[0] * a + n[3] * b + n[6] * c, v = n[1] * a + n[4] * b + n[7] * c, w = n[2] * a + n[5] * b + n[8] * c, l = Math.hypot(u, v, w) || 1; nrm[i] = u / l; nrm[i + 1] = v / l; nrm[i + 2] = w / l; } let index = p.index; if (M.determinant() < 0) { index = Uint32Array.from(index); for (let i = 0; i < index.length; i += 3) { const t = index[i]; index[i] = index[i + 1]; index[i + 1] = t; } } return { ...p, pos, nrm, index }; }
export function merge(ps) { const nv = ps.reduce((s, p) => s + p.pos.length / 3, 0), ni = ps.reduce((s, p) => s + p.index.length, 0), o = { pos: new Float32Array(nv * 3), nrm: new Float32Array(nv * 3), uv: new Float32Array(nv * 2), index: new Uint32Array(ni) }; if (ps.some(p => p.col)) o.col = new Float32Array(nv * 3).fill(1); let v = 0, k = 0; for (const p of ps) { o.pos.set(p.pos, v * 3); o.nrm.set(p.nrm, v * 3); o.uv.set(p.uv, v * 2); if (p.col) o.col.set(p.col, v * 3); for (const i of p.index) o.index[k++] = i + v; v += p.pos.length / 3; } return o; }
export function join(gs) { const m = merge(gs); let k = 0; m.groups = gs.map((g, i) => { const r = [k, g.index.length, i]; k += g.index.length; return r; }); if (gs.length === 1) delete m.groups; return m; }
