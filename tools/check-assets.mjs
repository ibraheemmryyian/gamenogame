// Fails when the game names a model, clip or texture that the build did not produce, or when a data file is damaged.
// usage: node tools/check-assets.mjs
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { shapeOf, shapeLoss } from './lib/geo.mjs';
import { PROPS } from '../shared/places.js';
// the outer places' own things exist only in the Unreal game; '_' only blocks
const OUTER = new Set(['_', ...Object.values(PROPS).flat().map(p => p[0])]);
const ROOT = path.join(path.dirname(fileURLToPath(import.meta.url)), '..'), OUT = path.join(ROOT, 'client', 'public', 'assets'), read = f => fs.readFileSync(path.join(ROOT, f), 'utf8'), bad = [];
const P = JSON.parse(fs.readFileSync(path.join(OUT, 'props.json'), 'utf8')), H = JSON.parse(fs.readFileSync(path.join(OUT, 'humans.json'), 'utf8')), want = new Map(); let layers = 0; const need = (n, by) => want.set(n, by);
const { ITEMS } = await import('../shared/items.js'), { BUILDABLES } = await import('../shared/buildables.js'), { generateWorld } = await import('../shared/worldgen.js');
for (const [k, v] of Object.entries(ITEMS)) if (v.model) need(v.model, 'item ' + k);
for (const [k, v] of Object.entries(BUILDABLES)) if (v.model) need(v.model, 'buildable ' + k);
for (const m of read('shared/building.js').match(/const FURN = \{[\s\S]*?\n\};/)[0].matchAll(/\['(\w+)',/g)) need(m[1], 'furniture');
const W = generateWorld(1); for (const p of W.props) if (!OUTER.has(p.model)) need(p.model, 'street'); for (const t of W.trees) need('tree_' + t.kind, 'tree'); for (const c of W.cars) need(c.model || 'car_' + c.kind, 'car'); need('rock', 'rocks');
// literal names in the renderer
for (const f of fs.readdirSync(path.join(ROOT, 'client', 'src', 'render'))) if (f.endsWith('.js')) for (const m of read('client/src/render/' + f).matchAll(/(?:\.prop|hasProp)\(\s*'(\w+)'/g)) need(m[1], f);
for (const [n, by] of want) if (!P.props[n]) bad.push(`missing model ${n} (${by})`);
// tiling textures: at least one of the names each renderer layer tries
const has = n => P.tex[n] || P.tex[P.texAlias[n]]; for (const m of read('client/src/render/materials.js').matchAll(/\['(\w+)', \[([^\]]+)\],/g)) { const t = [...m[2].matchAll(/'(\w+)'/g)].map(x => x[1]); if (!t.some(has)) bad.push(`missing texture for layer ${m[1]} (${t.join(', ')})`); layers++; }
const doc = read('docs/plans/2026-12-25-contracts.md').match(/\/\/ clip names:[\s\S]*?\n\/\/ client/)[0]; for (const c of doc.match(/\b[zs]_[a-z0-9_]+/g)) if (!H.clips[c]) bad.push('missing clip ' + c);
const file = f => { const p = path.join(OUT, f); if (!fs.existsSync(p)) { bad.push('missing file ' + f); return null; } return fs.readFileSync(p); };
const geo = (n, bin, ls) => { const b = file(bin); if (!b) return; const ab = b.buffer.slice(b.byteOffset, b.byteOffset + b.length); ls.forEach((g, k) => { try { const p = new Float32Array(ab, g.pos, g.nv * 3), ix = new (g.i32 ? Uint32Array : Uint16Array)(ab, g.idx, g.ni); if (p.some(x => !Number.isFinite(x) || Math.abs(x) > 60)) bad.push(`${n} lod${k}: bad positions`); if (new Float32Array(ab, g.uv, g.nv * 2).some(x => !Number.isFinite(x))) bad.push(`${n} lod${k}: bad uvs`); if (g.si !== undefined) new Uint8Array(ab, g.sw, g.nv * 4); if (ix.some(i => i >= g.nv)) bad.push(`${n} lod${k}: bad indices`); } catch (e) { bad.push(`${n} lod${k}: ${e.message}`); } }); };
// a LOD must keep the outline and most of the surface of LOD0 (foliage thins out on purpose)
const shape = (n, p) => { const b = file(p.bin); if (!b) return; const ab = b.buffer.slice(b.byteOffset, b.byteOffset + b.length); let A; p.lods.forEach((l, k) => { const g = l.geo, m = shapeOf({ pos: new Float32Array(ab, g.pos, g.nv * 3), index: new (g.i32 ? Uint32Array : Uint16Array)(ab, g.idx, g.ni) }); if (!k) { A = m; return; } const e = shapeLoss(A, m, k); if (e) bad.push(`${n} lod${k}: ${e}`); }); };
for (const [n, p] of Object.entries(P.props)) if (!p.lods.some(l => l.mats.some(i => P.materials[i].foliage || P.materials[i].impostor))) shape(n, p);
for (const [n, p] of Object.entries(P.props)) { geo(n, p.bin, p.lods.map(l => l.geo)); for (const l of p.lods) for (const i of l.mats) if (!P.materials[i]) bad.push(`${n}: no material ${i}`); }
for (const m of [...P.materials, ...Object.values(P.tex), ...H.variants]) for (const k of ['map', 'normal', 'arm']) if (m[k]) file(m[k]);
for (const f of Object.values(P.hdri)) file(f); for (const v of H.variants) geo(v.id, v.bin, v.lods); { const b = file(H.boneTex.file); if (b) { if (b.length !== H.boneTex.w * H.boneTex.h * 16) bad.push('animation texture size'); else if (new Float32Array(b.buffer.slice(b.byteOffset, b.byteOffset + b.length)).some(x => !Number.isFinite(x))) bad.push('animation has values that are not numbers'); } }
for (const b of new Set(bad)) console.log('  ' + b); console.log(`assets: ${want.size} models and ${layers} texture layers wanted, ${Object.keys(P.props).length} built, ${Object.keys(H.clips).length} clips, ${H.variants.length} humans, ${bad.length} problems`); if (bad.length) process.exitCode = 1;
