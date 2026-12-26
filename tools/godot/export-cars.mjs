// Parked cars for the Godot client (godot/vehicles/data/cars.json): every car the server knows, with the id the
// server's `interact {kind:'car', id}` expects, its model, paint, alarm and the car shapes from tools/models/cars.mjs.
// usage: node tools/godot/export-cars.mjs [seed]   (run it again after a worldgen change, e.g. once PR #3 moves cars off banks)
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { generateWorld } from '../../shared/worldgen.js';
import { WORLD_SEED } from '../../shared/constants.js';

const r3 = v => Math.round(v * 1000) / 1000;
/** body shapes, copied from tools/models/cars.mjs SPECS (only the numbers the Godot stand-in body needs) */
export const SPECS = {
  car_sedan: { L: 4.65, W: .90, axle: [1.42, -1.33], R: .325, belt: .92, sill: .24, deck: [[-2.32, .62], [-2.27, .84], [-2.1, .955], [-1.55, .985], [-1.2, .97], [0, .93], [.85, .945], [1.15, .93], [1.7, .85], [2.12, .755], [2.27, .66], [2.32, .52]], cab: { b: [1.02, -1.62], r: [.22, -.98], top: 1.45, inset: .175 } },
  car_hatch: { L: 4.05, W: .87, axle: [1.28, -1.22], R: .31, belt: .94, sill: .24, deck: [[-2.02, .60], [-1.98, .86], [-1.85, .97], [-1.2, .98], [0, .95], [.8, .96], [1.05, .94], [1.5, .87], [1.85, .77], [1.97, .66], [2.02, .52]], cab: { b: [.98, -1.93], r: [.20, -1.50], top: 1.49, inset: .165 } },
  car_van: { L: 5.1, W: .97, axle: [1.72, -1.45], R: .345, belt: 1.12, sill: .27, deck: [[-2.55, .70], [-2.52, 1.02], [-2.45, 1.12], [-1.2, 1.13], [1.2, 1.13], [1.55, 1.12], [1.95, 1.03], [2.28, .92], [2.47, .78], [2.55, .56]], cab: { b: [1.78, -2.50], r: [.98, -2.44], top: 2.02, inset: .11 } },
  car_pickup: { L: 5.45, W: .98, axle: [1.72, -1.62], R: .385, belt: 1.12, sill: .36, deck: [[-2.72, .78], [-2.68, 1.06], [-2.6, 1.13], [-1.0, 1.13], [0, 1.12], [.9, 1.14], [1.25, 1.13], [1.9, 1.07], [2.4, 1.0], [2.62, .88], [2.72, .66]], cab: { b: [1.18, -.98], r: [.50, -.86], top: 1.80, inset: .15 }, bed: [-2.42, -1.10] },
};
/** the web renderer's paints (client/src/render/scenery.js PAINT), already lifted the way it draws them */
export const PAINT = [[.62, .63, .64], [.10, .11, .12], [.30, .06, .05], [.10, .15, .24], [.42, .41, .37], [.16, .20, .16], [.55, .52, .44], [.24, .25, .26]].map(c => c.map(v => r3(.1 + v * 1.25)));

export function exportCars(seed = WORLD_SEED) {
  const g = generateWorld(seed);
  return { format: 1, seed, note: 'from shared/worldgen.js by tools/godot/export-cars.mjs; id = index the server uses', specs: SPECS, paint: PAINT,
    cars: g.cars.map(c => ({ id: c.id, model: c.model, x: r3(c.x), y: r3(c.y), z: r3(c.z), rot: r3(c.rot), tint: c.tint, alarm: c.alarm ? 1 : 0 })) };
}

if (process.argv[1] && path.resolve(process.argv[1]) === fileURLToPath(import.meta.url)) {
  const seed = process.argv[2] ? Number(process.argv[2]) : WORLD_SEED, out = path.join(path.dirname(fileURLToPath(import.meta.url)), '..', '..', 'godot', 'vehicles', 'data', 'cars.json');
  const d = exportCars(seed); fs.writeFileSync(out, JSON.stringify(d)); console.log(`${d.cars.length} cars -> ${out}`);
}
