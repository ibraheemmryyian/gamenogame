// Writes the data the Unreal client (unreal/) loads: the generated world and the shared tables (items, buildables, loot, noise...).
// usage: node tools/unreal-export.mjs [seed]   -> unreal/Content/Data/. Run it again after any change to shared/.
import fs from 'node:fs';
import path from 'node:path';
import zlib from 'node:zlib';
import { fileURLToPath } from 'node:url';
import { exportWorld } from './export-world.mjs';
import { WORLD_SEED } from '../shared/constants.js';

const here = path.dirname(fileURLToPath(import.meta.url));

export function writeUnrealData(outDir, seed = WORLD_SEED) {
  const w = exportWorld(seed), dir = path.join(outDir, 'world');
  fs.mkdirSync(dir, { recursive: true });
  const bytes = a => Buffer.from(a.buffer, a.byteOffset, a.byteLength);
  w.meta.files = { height: 'height.bin', surface: 'surface.bin.gz', trees: 'trees.bin', nav: 'nav.bin.gz' };
  fs.writeFileSync(path.join(dir, 'height.bin'), bytes(w.height));
  fs.writeFileSync(path.join(dir, 'trees.bin'), bytes(w.trees));
  fs.writeFileSync(path.join(dir, 'surface.bin.gz'), zlib.gzipSync(bytes(w.surface), { level: 9 }));
  fs.writeFileSync(path.join(dir, 'nav.bin.gz'), zlib.gzipSync(w.nav, { level: 9 }));
  fs.writeFileSync(path.join(dir, 'world.json'), JSON.stringify(w.meta));
  return w;
}

/** every plain table the shared modules export, by module name; functions are left out (port those by hand) */
export async function sharedTables() {
  const out = {};
  for (const name of ['constants', 'items', 'buildables', 'noise', 'events', 'loot', 'progress']) {
    const m = await import(`../shared/${name}.js`);
    out[name] = Object.fromEntries(Object.entries(m).filter(([, v]) => typeof v !== 'function'));
  }
  // actor frames name the held item by 1 + its place in this list
  out.itemOrder = Object.keys(out.items.ITEMS);
  return out;
}

if (process.argv[1] && path.resolve(process.argv[1]) === fileURLToPath(import.meta.url)) {
  const seed = process.argv[2] ? Number(process.argv[2]) : WORLD_SEED, out = path.join(here, '..', 'unreal', 'Content', 'Data');
  const w = writeUnrealData(out, seed);
  fs.writeFileSync(path.join(out, 'shared.json'), JSON.stringify(await sharedTables()));
  console.log(`world ${seed}: ${w.meta.treeCount} trees, ${w.meta.buildings.length} buildings -> ${out}`);
}
