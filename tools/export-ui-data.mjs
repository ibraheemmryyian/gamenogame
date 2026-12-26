// Writes the tables the Godot HUD and menus read: items, the noise table, sound labels and the default controls.
// usage: node tools/export-ui-data.mjs [outFile]
// They come straight from the shared game code and the browser client, so both builds name things the same way.
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { ITEMS, MAX_WEIGHT } from '../shared/items.js';
import { NOISE } from '../shared/noise.js';
import * as L from '../client/src/ui/logic.js';
const { SOUND_LABEL } = L;
import { KEYS, MOUSE_HELP } from '../client/src/input.js';

export function exportUiData() {
  const items = {};
  for (const [id, d] of Object.entries(ITEMS)) items[id] = Object.fromEntries(Object.entries(d).filter(([, v]) => typeof v !== 'function'));
  const keys = Object.entries(KEYS).map(([action, [code, label]]) => ({ action, code, label }));
  return { items, maxWeight: MAX_WEIGHT, noise: NOISE, soundLabel: SOUND_LABEL, keys, mouseHelp: MOUSE_HELP };
}

/** inputs and the web logic's answers, so the Godot port can be checked against the original (godot/tests) */
export function logicCases() {
  const yaws = [0, .5, -1.2, Math.PI, 2.9, -3.1, 7], pairs = [[0, 10], [350, 10], [10, 350], [180, 0], [0, 180], [90, 271], [-45, 400]];
  const threats = [{}, { awakeNear: 3 }, { awakeNear: 14, agit: .2 }, { awakeFar: 30 }, { awakeNear: 1, awakeFar: 200, agit: .5 }];
  const vit = [{}, { hp: 20, bleed: 1 }, { hp: 50, food: 5, water: 30, infection: 70 }, { hp: 94, weight: 60, food: 20 }, { water: 10, food: 30, infection: 10, hp: 80 }];
  const inv = [['ammo_9mm', 20], ['ammo_9mm', 40], ['pistol', 1, { mag: 3 }], null, ['knife', 1], null];
  const moves = [[0, 1], [1, 0], [0, 3], [0, 3, 5], [2, 4], [2, 3], [3, 0], [0, 0], [4, 5, 1]];
  const prompts = [['Take', 'Body of a walker'], ['Open', 'Door'], ['Search', 'Abandoned car'], ['', 'Locked'], ['Climb through', 'Broken window'], ['Talk to', 'Marta']];
  return {
    bearing: yaws.map(y => [y, L.bearing(y)]), turn: pairs.map(([a, b]) => [a, b, L.turn(a, b)]), bearingTo: [[0, 0, 10, 0], [0, 0, 0, -10], [5, 5, -5, 15]].map(a => [...a, L.bearingTo(...a)]),
    stripPos: [0, 7, 50, 260, 450, 900].map(m => [m, L.stripPos(m)]), roughly: [3, 13, 37, 41, 149, 151, 433].map(m => [m, L.roughly(m)]),
    threat: threats.map(t => [t, L.threatLevel(t)]), vitals: vit.map(v => [v, L.vitals(v).map(q => q.id)]), clock: [0, 6.5, 23.99, 25.25].map(h => [h, L.clock(h)]),
    compassName: [0, 44, 46, 180, 300, 359].map(d => [d, L.compassName(d)]),
    inv, moves: moves.map(([a, b, n]) => [a, b, n ?? null, L.moveItem(inv, a, b, n)]),
    weight: L.weightOf(inv), prompts: prompts.map(([v, n]) => [v, n, v ? `${v} ${/^(Take|Talk to|Steal|Search|Feed|Climb through)/.test(v) ? n.replace(/^(Broken window|Abandoned car|Body)/, s => 'the ' + s.toLowerCase()) : 'the ' + n.toLowerCase()}` : n]),
  };
}

if (process.argv[1] && path.resolve(process.argv[1]) === fileURLToPath(import.meta.url)) {
  const out = path.resolve(process.argv[2] || path.join(path.dirname(fileURLToPath(import.meta.url)), '..', 'godot', 'ui', 'data', 'game_data.json'));
  fs.mkdirSync(path.dirname(out), { recursive: true });
  const d = exportUiData(); fs.writeFileSync(out, JSON.stringify(d, null, 1) + '\n');
  const cases = path.join(path.dirname(out), '..', '..', 'tests', 'logic_cases.json'); fs.mkdirSync(path.dirname(cases), { recursive: true });
  fs.writeFileSync(cases, JSON.stringify(logicCases()) + '\n');
  console.log(`wrote ${Object.keys(d.items).length} items and ${d.keys.length} controls to ${out}`);
}
