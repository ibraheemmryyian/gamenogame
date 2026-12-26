// Answers from the browser build's interface logic (client/src/ui/logic.js) that the Unreal HUD's plain C++
// must reproduce. unreal/Tests/zombies_ui_audio_test.cpp runs this itself.
// usage: node tools/unreal-fixtures-zombies.mjs <outDir>
import fs from 'node:fs';
import path from 'node:path';
import * as L from '../client/src/ui/logic.js';

const out = process.argv[2];
if (!out) throw new Error('usage: node tools/unreal-fixtures-zombies.mjs <outDir>');
const rows = [];
const add = (...cols) => rows.push(cols.join('\t'));
const inv = a => a.map(s => s ? `${s[0]}x${s[1]}` : '-').join(',');

for (const y of [0, .5, -1.2, Math.PI, 2.9, -3.1, 7]) add('bearing', y, L.bearing(y));
for (const [a, b] of [[0, 10], [350, 10], [10, 350], [180, 0], [0, 180], [90, 271], [-45, 400]]) add('turn', a, b, L.turn(a, b));
for (const a of [[0, 0, 10, 0], [0, 0, 0, -10], [5, 5, -5, 15]]) add('bearingTo', ...a, L.bearingTo(...a));
for (const m of [0, 7, 50, 260, 450, 900]) add('stripPos', m, L.stripPos(m));
for (const m of [3, 13, 37, 41, 149, 151, 433]) add('roughly', m, L.roughly(m));
for (const h of [0, 6.5, 23.99, 25.25]) add('clock', h, L.clock(h));
for (const d of [0, 44, 46, 180, 300, 359]) add('compassName', d, L.compassName(d));
for (const t of [{}, { awakeNear: 3 }, { awakeNear: 14, agit: .2 }, { awakeFar: 30 }, { awakeNear: 1, awakeFar: 200, agit: .5 }]) {
  const r = L.threatLevel(t);
  add('threat', t.awakeNear || 0, t.awakeFar || 0, t.agit || 0, r.v, r.i, r.word);
}
for (const v of [{}, { hp: 20, bleed: 1 }, { hp: 50, food: 5, water: 30, infection: 70 }, { hp: 94, weight: 60, food: 20 }, { water: 10, food: 30, infection: 10, hp: 80 }]) {
  add('vitals', v.hp ?? 100, v.food ?? 100, v.water ?? 100, v.infection ?? 0, v.bleed ?? 0, v.weight ?? 0, L.vitals(v).map(q => q.id).join(','));
}
const pack = [['ammo_9mm', 20], ['ammo_9mm', 40], ['pistol', 1, { mag: 3 }], null, ['knife', 1], null];
for (const [a, b, n] of [[0, 1], [1, 0], [0, 3], [0, 3, 5], [2, 4], [2, 3], [3, 0], [0, 0], [4, 5, 1]]) {
  const r = L.moveItem(pack, a, b, n);
  add('move', a, b, n ?? -1, inv(pack), r ? inv(r) : 'illegal');
}
add('weight', inv(pack), L.weightOf(pack));
fs.writeFileSync(path.join(out, 'ui_cases.tsv'), rows.join('\n') + '\n');
