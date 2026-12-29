// The map as the city code reads it, unpacked for unreal/Tests/city_test.cpp and tools/unreal-preview.
// usage: node tools/unreal-fixtures-city.mjs <outDir>
import fs from 'node:fs';
import path from 'node:path';
import { World } from '../shared/world.js';
import { WORLD_SEED } from '../shared/constants.js';
import { PROPS } from '../shared/places.js';

// what stands at the outer places is not the city's to draw, nor the unseen blockers of a big thing's footprint
const OUTER = new Set(['_', ...Object.values(PROPS).flat().map(p => p[0])]);

const out = process.argv[2];
if (!out) throw new Error('usage: node tools/unreal-fixtures-city.mjs <outDir>');
fs.mkdirSync(out, { recursive: true });
const w = new World(WORLD_SEED), bytes = a => Buffer.from(a.buffer, a.byteOffset, a.byteLength);
const write = (name, data) => fs.writeFileSync(path.join(out, name), data);
write('height.bin', bytes(w.H));
write('nav.bin', Buffer.concat([bytes(w.edges), bytes(w.flags), bytes(w.ramp), bytes(w.rampStep), bytes(w.bOf)]));
write('surface.bin', bytes(w.surface));
write('city-buildings.txt', w.buildings.map(b => [b.id, b.type, b.x, b.z, b.w, b.d, b.floors, b.face, b.seed, b.baseY, b.nodeBase, b.site].join(' ')).join('\n'));
write('city-props.txt', w.props.filter(p => !OUTER.has(p.model)).map(p => [p.model, p.x, p.y, p.z, p.rot].join(' ')).join('\n'));
write('city-cars.txt', w.cars.map(c => [c.model, c.x, c.y, c.z, c.rot].join(' ')).join('\n'));
write('city-rooms.txt', w.buildings.map(b => [b.id, b.layout.rooms.length, b.layout.props.length,
  ...b.layout.rooms.flatMap(r => [r.kind, r.f, r.x, r.z, r.w, r.d]),
  ...b.layout.props.flatMap(p => [p.model, p.f, p.x, p.z, p.rot])].join(' ')).join('\n'));
console.log(`city fixtures: ${w.buildings.length} buildings, ${w.props.length} props -> ${out}`);
