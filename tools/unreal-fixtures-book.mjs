// What the web client says about the pack, crafting, facts, the road, and E on doors and people, for the Unreal
// client's plain C++ (unreal/Source/Z1/Book/Rules) to reproduce.
// usage: node tools/unreal-fixtures-book.mjs <outDir>   (unreal/Tests/book_test.cpp does this)
import fs from 'node:fs';
import path from 'node:path';
import { ITEMS, RECIPES, MAX_WEIGHT } from '../shared/items.js';
import { TIER, RARITY } from '../shared/loot.js';
import { STAGES, COUNTS, SKILLS, LEVELS, MAX_LEVEL, levelOf, toNext, rankOf } from '../shared/progress.js';
import { World } from '../shared/world.js';
import { RNG } from '../shared/rng.js';
import { WORLD_SEED, EDGE, DX, DZ } from '../shared/constants.js';
import { moveItem, itemActions, sortedRecipes, recipeState, itemFacts, standingWord, clock, weightOf, roadView } from '../client/src/ui/logic.js';
import { findTarget } from '../client/src/player.js';

const out = process.argv[2];
if (!out) throw new Error('usage: node tools/unreal-fixtures-book.mjs <outDir>');
fs.mkdirSync(out, { recursive: true });
const tables = [], cases = [], r = new RNG(31337), t = (...a) => tables.push(a.join('\t')), row = (...a) => cases.push(a.join('\t'));

for (const d of Object.values(ITEMS)) t('item', d.id, d.name, d.kind, d.ammo || '', d.weight, d.dmg || 0, d.range || 0, d.rate || 0, d.stamina || 0, d.food || 0, d.water || 0, d.heal || 0, d.repair || 0, d.magX || 1, d.fuel || 0, d.wear || 0, d.stack || 1, d.mag || 0, d.pellets || 0, ...['stopsBleed', 'cures', 'stealthKill', 'chop', 'build', 'suppressible'].map(k => d[k] ? 1 : 0), ...(d.fits || []));
for (const q of RECIPES) t('recipe', q.id, q.out[0], q.noise || '', q.out[1], q.time, q.bench ? 1 : 0, q.learn ? 1 : 0, ...Object.entries(q.in).flat());
for (const [id, n] of Object.entries(TIER)) t('tier', id, n);
for (const n of RARITY) t('rarity', n);
for (const s of STAGES) { t('stage', s.rank, s.about, ...s.kit.flat()); for (const m of s.milestones) t('milestone', m.id, m.text, m.goal); }
for (const [a, b] of Object.entries(COUNTS)) t('count', a, b);
for (const [id, s] of Object.entries(SKILLS)) t('skill', id, s.name, s.does);
t('levels', ...LEVELS); t('max', MAX_LEVEL, MAX_WEIGHT);

const ids = Object.keys(ITEMS);
const slot = () => {
  if (r.chance(.35)) return null;
  // the few that have rules of their own come up often
  const id = r.chance(.4) ? r.pick(['pistol', 'carbine', 'suppressor', 'ext_mag', 'repair_kit', 'schematic', 'axe', 'cloth', 'scrap', 'nails', 'plank']) : r.pick(ids), d = ITEMS[id], meta = {};
  if (d.wear && r.chance(.6)) meta.cond = r.int(0, 100);
  if (d.mag && r.chance(.6)) meta.mag = r.int(0, d.mag);
  if (d.suppressible && r.chance(.3)) meta.sup = true;
  if (d.kind === 'weapon' && r.chance(.3)) meta.ext = true;
  if (id === 'schematic' && r.chance(.8)) meta.r = r.pick([...RECIPES.map(q => q.id), 'nothing']);
  return [id, r.int(1, d.stack), meta];
};
const enc = s => s ? [s[0], s[1], s[2]?.cond ?? 100, s[2]?.mag ?? -1, s[2]?.sup ? 1 : 0, s[2]?.ext ? 1 : 0, s[2]?.r || ''].join(',') : '-';
const inv = list => list.map(enc).join(';');

for (let k = 0; k < 400; k++) {
  const list = Array.from({ length: 12 }, slot), held = r.int(-1, 5), bench = r.chance(.5), known = RECIPES.filter(q => q.learn && r.chance(.4)).map(q => q.id);
  row('I', inv(list), weightOf(list));
  for (let j = 0; j < 6; j++) {
    const from = r.int(0, 11), to = j % 2 ? r.int(0, 11) : Math.max(0, list.findIndex((s, i) => i !== from && s?.[0] === list[from]?.[0])), n = r.chance(.5) && list[from] ? r.int(1, list[from][1]) : 100000;
    const next = moveItem(list, from, to, n);
    row('V', from, to, n, next ? inv(next) : 'no');
    row('A', from, held, itemActions(list, from, held).join(',') || '.');
    if (list[from]) row('F', from, known.join(',') || '.', itemFacts(list[from][0], list[from][2], known).map(([a, b]) => `${a}=${b}`).join('|'));
  }
  row('R', bench ? 1 : 0, known.join(',') || '.', sortedRecipes(list, bench, known).map(q => `${q.r.id}:${q.s.ok ? 1 : 0}${q.s.bench ? 1 : 0}${q.s.locked ? 1 : 0}`).join(','));
}
for (let k = 0; k < 100; k++) { const h = +r.range(-24, 48).toFixed(3), v = r.int(-100, 100); row('W', h, clock(h), v, standingWord(v)); }
for (let k = 0; k < 200; k++) {
  const done = STAGES.flatMap((s, i) => s.milestones.filter(() => r.chance(1 - i * .12)).map(m => m.id)), record = { done, searched: r.int(0, 15), made: r.int(0, 20), bestDays: r.int(0, 9), learned: r.int(0, 5), mended: r.int(0, 2), rare: r.int(0, 8), downtown: r.int(0, 15), floor: r.int(0, 30), military: r.int(0, 2) };
  const view = roadView({ record }), xp = r.int(0, 900);
  row('P', done.join(',') || '.', Object.entries(record).filter(([n]) => n !== 'done').map(([n, v]) => `${n}=${v}`).join(','), view.rank, view.stages.map(s => s.milestones.map(m => `${m.have}/${m.goal}/${m.done ? 1 : 0}`).join(' ')).join(';'), rankOf(done), xp, levelOf(xp), toNext(xp));
}

// E on doors and people, on the real map
const world = new World(WORLD_SEED); world.treeAt = new Map(); world.cars = [];
const sync = { over: new Set(), structs: new Map(), _key: () => -1 }, hands = {};
let hits = 0;
for (let k = 0; k < 4000 && hits < 600; k++) {
  const b = r.pick(world.buildings), n = world.bnode(b, 0, r.int(0, b.w - 1), r.int(0, b.d - 1)), doors = [0, 1, 2, 3].filter(q => world.edge(n, q) === EDGE.DOOR);
  if (!doors.length && !r.chance(.1)) continue;
  if (doors.length && r.chance(.3)) world.setEdge(n, doors[0], EDGE.DOOR_OPEN);
  const x = +(world.worldX(n) + r.range(-.4, .4)).toFixed(3), z = +(world.worldZ(n) + r.range(-.4, .4)).toFixed(3), y = +world.nodeY(n, x, z).toFixed(3), q = doors.length ? doors[0] : r.int(0, 3);
  const yaw = Math.atan2(DX[q], DZ[q]) + r.range(-.8, .8), pitch = r.range(-.4, .2), d = [+(Math.sin(yaw) * Math.cos(pitch)).toFixed(5), +Math.sin(pitch).toFixed(5), +(Math.cos(yaw) * Math.cos(pitch)).toFixed(5)];
  const eye = [x, +(y + 1.6).toFixed(3), z], cam = { x: +(x - d[0] * .5).toFixed(3), y: +(eye[1] - d[1] * .5).toFixed(3), z: +(z - d[2] * .5).toFixed(3), eye, dir: d };
  const actors = new Map();
  for (let i = r.int(0, 2); i > 0; i--) actors.set(i, { id: i, x: +(x + r.range(-3, 3)).toFixed(3), y, z: +(z + r.range(-3, 3)).toFixed(3), anim: r.chance(.15) ? 9 : 0, flags: r.chance(.8) ? (r.chance(.2) ? 3 : 1) : 0, name: `P${i}` });
  const found = findTarget({ world, sync, player: { x, y, z, node: n, windowAhead: () => null }, cam, loot: new Map(), corpses: new Map(), actors, hands, inv: [] });
  const what = found?.kind === 'door' ? `door:${found.id[0]}:${found.id[1]}:${found.verb === 'Close' ? 1 : 0}` : found?.kind === 'npc' && found.verb ? `npc:${found.id}` : null;
  if (found && !what) continue; // hints and hostiles have no E here
  if (what) hits++;
  row('D', x, y, z, n, cam.x, cam.y, cam.z, ...d, what || '-', [...actors.values()].map(a => [a.id, a.x, a.y, a.z, a.anim, a.flags, a.name].join(',')).join(';') || '.', doors.length && world.edge(n, doors[0]) === EDGE.DOOR_OPEN ? `${n}:${doors[0]}` : '-');
  world.reset?.();
  if (doors.length) world.setEdge(n, doors[0], EDGE.DOOR);
}
fs.writeFileSync(path.join(out, 'book_tables.tsv'), tables.join('\n') + '\n');
fs.writeFileSync(path.join(out, 'book_cases.tsv'), cases.join('\n') + '\n');
console.log(`book fixtures: ${cases.length} cases, ${hits} things to press E on -> ${out}`);
