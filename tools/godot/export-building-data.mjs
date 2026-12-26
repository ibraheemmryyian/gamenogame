// What the Godot building module needs from the shared game data, written next to it:
//   godot/building/data/buildables.json  blueprints, menu groups, noise ranges, item names and kinds
//   (shared/buildables.js, shared/noise.js, shared/items.js, client/src/build.js). The map itself comes from the lead's World autoload.
// usage: node tools/godot/export-building-data.mjs
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { EDGE, NF } from '../../shared/constants.js';
import { BUILDABLES } from '../../shared/buildables.js';
import { NOISE } from '../../shared/noise.js';
import { ITEMS } from '../../shared/items.js';
import { CATEGORIES, TIER_TEXT } from '../../client/src/build.js';

export function buildablesData() {
  const items = {}; for (const [id, it] of Object.entries(ITEMS)) items[id] = { name: it.name, kind: it.kind, ...(it.chop ? { chop: 1 } : {}), ...(it.build ? { build: 1 } : {}) };
  return { note: 'from shared/buildables.js, shared/noise.js, shared/items.js, client/src/build.js by tools/godot/export-building-data.mjs', buildables: BUILDABLES, categories: CATEGORIES, tierText: TIER_TEXT, noise: NOISE, items, edge: EDGE, nf: NF };
}

if (process.argv[1] && path.resolve(process.argv[1]) === fileURLToPath(import.meta.url)) {
  const dir = path.join(path.dirname(fileURLToPath(import.meta.url)), '..', '..', 'godot', 'building', 'data'); fs.mkdirSync(dir, { recursive: true });
  fs.writeFileSync(path.join(dir, 'buildables.json'), JSON.stringify(buildablesData(), null, 1));
  console.log(`buildables ${Object.keys(BUILDABLES).length} -> ${dir}`);
}
