// assets-src/ph + procedural models -> client/public/assets/{props,tex,hdri} + props.json
// usage: node tools/build-props.mjs
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { Kit } from './lib/propkit.mjs';
import { PH_TEXTURES, PH_HDRIS } from './sources.mjs';
import { MODELS } from './models.mjs';
const HERE = path.dirname(fileURLToPath(import.meta.url)), SRC = path.join(HERE, '..', 'assets-src'), OUT = path.join(HERE, '..', 'client', 'public', 'assets');
const t0 = Date.now(), K = new Kit(SRC, OUT); let bad = 0;
// ---- tiling textures
const tex = {}; for (const [name, id] of Object.entries(PH_TEXTURES)) { const d = path.join(SRC, 'ph', 'textures', id), f = n => path.join(d, n + '.jpg'); if (!fs.existsSync(f('diff'))) { console.log('  missing texture set ' + id); bad++; continue; } tex[name] = { map: K.texture(f('diff'), 'map', 1024), normal: K.texture(f('nor'), 'normal', 1024), arm: K.texture(f('arm'), 'arm', 512), metres: 2 }; }
const texAlias = Object.fromEntries(Object.entries(PH_TEXTURES).map(([a, b]) => [b, a]));
// ---- skies
const hdri = {}; fs.mkdirSync(path.join(OUT, 'hdri'), { recursive: true }); for (const n of Object.keys(PH_HDRIS)) { const s = path.join(SRC, 'ph', 'hdri', n + '.hdr'); if (!fs.existsSync(s)) { console.log('  missing sky ' + n); bad++; continue; } fs.copyFileSync(s, path.join(OUT, 'hdri', n + '.hdr')); hdri[n] = `hdri/${n}.hdr`; }
// ---- models. Every module adds props to the kit; one failing never stops the rest
const jobs = [], one = process.env.ONLY ? new Set(process.env.ONLY.split(',')) : null; for (const [n, o] of Object.entries(MODELS)) jobs.push([n, () => K.gltf(n, o)]);
for (const f of ['trees', 'cars', 'handmade']) { const p = path.join(HERE, 'models', f + '.mjs'); if (fs.existsSync(p)) for (const [n, fn] of Object.entries((await import(`./models/${f}.mjs`)).default)) jobs.push([n, () => fn(K, n)]); }
for (const [n, fn] of jobs) { if (one && !one.has(n)) continue; try { await fn(); } catch (e) { bad++; console.log(`  FAIL ${n}: ${e.stack.split('\n').slice(0, 3).join(' | ')}`); } }
bad += await K.flush(6);
if (one) { fs.writeFileSync(path.join(OUT, 'props-partial.json'), JSON.stringify({ materials: K.materials, props: K.props, tex, texAlias, hdri })); console.log('partial: ' + Object.keys(K.props).join(' ')); process.exit(bad ? 1 : 0); }
fs.writeFileSync(path.join(OUT, 'props.json'), JSON.stringify({ materials: K.materials, props: K.props, tex, texAlias, hdri }));
const used = new Set([...K.texKey.values()].map(f => path.basename(f)).concat(K.keep || [])); for (const f of fs.readdirSync(path.join(OUT, 'tex'))) if (!used.has(f)) fs.rmSync(path.join(OUT, 'tex', f));
const size = d => fs.readdirSync(d, { withFileTypes: true }).reduce((s, e) => s + (e.isDirectory() ? size(path.join(d, e.name)) : fs.statSync(path.join(d, e.name)).size), 0);
console.log(`props: ${Object.keys(K.props).length} models, ${K.materials.length} materials, ${K.texKey.size} textures, payload ${(size(OUT) / 1e6).toFixed(0)} MB, ${bad} problems, ${((Date.now() - t0) / 1000).toFixed(1)}s`); if (bad) process.exitCode = 1;
