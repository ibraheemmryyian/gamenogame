// What the Unreal client's wildlife rules (unreal/Source/Z1/Wildlife/Rules) must agree on with shared/wildlife.js, and
// the sounds it asks for. usage: node tools/unreal-fixtures-wildlife.mjs <outDir>
import fs from 'node:fs';
import path from 'node:path';
import { ANIMALS, FLOCKS, SCENE_KINDS, SPECIES, BEAST, BIRD, CRY, flightAt } from '../shared/wildlife.js';
import { weatherAt } from '../shared/weather.js';
import { WILD } from './lib/wild-sounds.mjs';

const out = process.argv[2]; if (!out) throw new Error('usage: node tools/unreal-fixtures-wildlife.mjs <outDir>');
const L = [];
L.push(['animals', ...ANIMALS], ['flocks', ...FLOCKS], ['scenes', ...SCENE_KINDS], ['beast', ...Object.values(BEAST)], ['bird', ...Object.values(BIRD)], ['cries', ...Object.keys(CRY)], ['sounds', ...Object.keys(WILD)]);
for (const k of ANIMALS) L.push(['tall', k, SPECIES[k].h]);
FLOCKS.forEach((kind, i) => { const f = { kind, x0: 10 + i, y0: 4, z0: -20, x: 10 + i * 50, y: 9, z: 40 - i * 7 }; for (const k of [0, .13, .5, .81, 1]) { const p = flightAt(f, k); L.push(['flight', i, f.x0, f.y0, f.z0, f.x, f.y, f.z, k, p.x.toFixed(6), p.y.toFixed(6), p.z.toFixed(6)]); } });
for (const seed of [1337, 7, 4294967295]) for (let d = 1; d < 9; d++) for (let h = .1; h < 24; h += 1.37) { const w = weatherAt(seed, d, h); L.push(['weather', seed, d, h, w.cloud, w.fog, w.rain, w.wind, w.wet]); }
fs.writeFileSync(path.join(out, 'wildlife.txt'), L.map(r => r.join(' ')).join('\n') + '\n');
