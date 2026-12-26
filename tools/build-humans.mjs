// assets-src/{mh,cmu} -> client/public/assets/humans/* + humans.json
// usage: node tools/build-humans.mjs [anim] [variantId ...]   (no args = everything)
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { Worker, isMainThread, parentPort, workerData } from 'node:worker_threads';
import { loadBase, sharedSkeleton, buildHuman } from './lib/human.mjs';
import { NAMES, IDX, PARENT } from './lib/skeleton.mjs';
import { VARIANTS } from './variants.mjs';
import { writeAtomic, writeHashed, sweep } from './lib/publish.mjs';
const HERE = path.dirname(fileURLToPath(import.meta.url)), SRC = path.join(HERE, '..', 'assets-src'), OUT = path.join(HERE, '..', 'client', 'public', 'assets');

if (!isMainThread) {
  const B = loadBase(SRC), S = sharedSkeleton(B);
  parentPort.on('message', async id => { try { parentPort.postMessage({ id, v: await buildHuman(B, S, VARIANTS.find(v => v.id === id), OUT) }); } catch (e) { parentPort.postMessage({ id, err: e.stack }); } });
} else {
  const t0 = Date.now(), args = process.argv.slice(2), only = args.filter(a => a !== 'anim'), file = path.join(OUT, 'humans.json');
  fs.mkdirSync(path.join(OUT, 'humans'), { recursive: true });
  const old = fs.existsSync(file) ? JSON.parse(fs.readFileSync(file, 'utf8')) : { variants: [] }, B = loadBase(SRC), J = sharedSkeleton(B), done = new Map(old.variants.map(v => [v.id, v]));
  const animJob = only.length && !args.includes('anim') ? null : import('./lib/clipset.mjs').then(m => m.buildClipset(B, J, SRC, b => writeHashed(OUT, 'humans/anim.bin', b)));
  const todo = args.length === 1 && args[0] === 'anim' ? [] : VARIANTS.map(v => v.id).filter(id => !only.length || only.includes(id)); let bad = 0;
  const run = Array.from({ length: Math.min(3, todo.length) }, () => new Promise(ok => {
    const w = new Worker(fileURLToPath(import.meta.url), { resourceLimits: { maxOldGenerationSizeMb: 3000 } }), next = () => { const id = todo.shift(); if (id) w.postMessage(id); else { w.terminate(); ok(); } };
    w.on('message', m => { if (m.err) { bad++; console.log('FAIL ' + m.id + ' ' + m.err); } else { done.set(m.id, m.v); console.log(`  ${m.id}: tris ${m.v.tris.join('/')} at ${m.v.texPerM} px/m`); } next(); }); w.on('error', e => { bad++; console.log('worker: ' + e.message); ok(); }); next();
  }));
  const anim = await animJob; await Promise.all(run);
  const h = v => v.toArray().map(x => +x.toFixed(5)), skeleton = { height: 1.75, bones: NAMES.map((name, i) => ({ name, parent: PARENT[i], rest: h(PARENT[i] < 0 ? J[i] : J[i].clone().sub(J[PARENT[i]])), pos: h(J[i]) })) };
  const { grips } = await import('./lib/clipset.mjs');
  const m = { skeleton, ...(anim ? { clips: anim.table, boneTex: { file: anim.file, w: anim.w, h: anim.h } } : { clips: old.clips, boneTex: old.boneTex }), ...grips(J), head: { bone: IDX.head, eye: h(J[IDX.head].clone().add({ x: 0, y: .09, z: .1 })) }, variants: VARIANTS.map(v => done.get(v.id)).filter(Boolean) };
  if (bad) { console.log(`humans: ${bad} failed, manifest left as it was`); process.exit(1); }
  writeAtomic(file, JSON.stringify(m)); sweep(OUT, 'humans', m, old); console.log(`humans: ${m.variants.length} variants, ${Object.keys(m.clips || {}).length} clips in ${((Date.now() - t0) / 1000).toFixed(1)}s`);
}
