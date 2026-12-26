// What the loot, inventory, crafting, progression, pack-screen and parked-car rules
// (unreal/Source/Z1/Loot/Rules and Vehicles/Rules) are tested against: random runs through the server's own code.
// Each line is: op <tab> arguments... <tab> what the JavaScript answered.
//   node tools/unreal-fixtures-loot.mjs <outDir> [seed]     (unreal/Tests/loot_test.cpp runs this)
import fs from 'node:fs';
import path from 'node:path';
import * as Inv from '../server/game/inv.js';
import { makeSim } from '../server/game/testkit.mjs';
import { ITEMS, RECIPES, LOOT, LEARNABLE } from '../shared/items.js';
import { ZONES, zoneOf, zoneAt, roll, entries, fillOf, condWord } from '../shared/loot.js';
import { levelOf, toNext, rankOf, STAGES } from '../shared/progress.js';
import { RNG, hash32 } from '../shared/rng.js';
import { HALF, WORLD_SEED } from '../shared/constants.js';
import { itemActions, recipeState, sortedRecipes, heldLabel, itemFacts, roadView } from '../client/src/ui/logic.js';

const out = process.argv[2];
if (!out) throw new Error('usage: node tools/unreal-fixtures-loot.mjs <outDir> [seed]');
fs.mkdirSync(out, { recursive: true });
const r = new RNG(Number(process.argv[3] || 11)), lines = [];
const emit = (...t) => lines.push(t.join('\t'));

const num = v => v === undefined || v === null ? '' : Number.isInteger(+v) ? String(+v) : (+v).toFixed(6);
const meta = m => m ? `{${num(m.mag)},${num(m.cond)},${m.sup ? 1 : 0},${m.ext ? 1 : 0},${m.r || ''}}` : '';
const stack = s => s ? `${s[0]}:${s[1]}${meta(s[2])}` : '-';
const inv = v => v.map(stack).join(' ');
const found = f => `${f.item},${f.n}${meta(f.meta)}`;

const IDS = Object.keys(ITEMS);
// a short list so that stacks meet and merge, then anything at all
const COMMON = ['pistol', 'rifle', 'knife', 'bat', 'ammo_9mm', 'ammo_762', 'bandage', 'water', 'beans', 'cloth', 'nails', 'scrap', 'log', 'plank', 'suppressor', 'ext_mag', 'repair_kit', 'schematic', 'medkit', 'antibiotics', 'herbs', 'duct_tape', 'tin', 'hammer'].filter(i => ITEMS[i]);
const anyId = () => r.chance(.75) ? r.pick(COMMON) : r.pick(IDS);
const randomMeta = id => {
  const d = ITEMS[id];
  if (d.kind === 'weapon') return { mag: r.int(0, d.mag), cond: r.int(0, 100), ...(r.chance(.2) ? { sup: 1 } : {}), ...(r.chance(.2) ? { ext: 1 } : {}) };
  if (d.kind === 'melee') return { cond: r.int(0, 100) };
  if (id === 'schematic') return { r: r.chance(.85) ? r.pick(LEARNABLE) : 'nothing' };
  return undefined;
};
const metaArg = m => m ? [m.mag ?? '-', m.cond ?? '-', m.sup ? 1 : 0, m.ext ? 1 : 0, m.r || '-'].join(',') : '-';
const count = () => r.chance(.04) ? 0 : r.chance(.3) ? r.int(1, 90) : r.int(1, 6);

// ---- the pack
let A = Inv.empty(), B = Inv.empty(8);
for (let k = 0; k < 9000; k++) {
  if (k % 300 === 0) { A = Inv.empty(); B = Inv.empty(8); emit('new'); }
  const w = r.chance(.7) ? 'a' : 'b', X = w === 'a' ? A : B, Y = w === 'a' ? B : A;
  const slot = () => { const full = X.map((s, i) => s ? i : -1).filter(i => i >= 0); return full.length && r.chance(.8) ? r.pick(full) : r.int(-1, X.length); };
  const op = r.weighted([['add', 6], ['take', 1], ['takeAt', 1], ['move', 4], ['transfer', 3], ['craft', 1], ['exchange', 1], ['actions', 2], ['recipes', .5], ['facts', 2]]);
  if (op === 'add') {
    const id = anyId(), n = count(), m = r.chance(.3) ? randomMeta(id) : undefined, maxW = r.chance(.1) ? -1 : r.chance(.3) ? r.int(1, 20) : 42;
    const left = Inv.add(X, id, n, m, maxW < 0 ? Infinity : maxW); emit('add', w, id, n, metaArg(m), maxW, `${left}|${inv(X)}|${num(Inv.weight(X))}`);
  } else if (op === 'take') {
    const s = r.pick(X.filter(Boolean)) || ['bandage'], id = r.chance(.8) ? s[0] : anyId(), n = count();
    const ok = Inv.take(X, id, n); emit('take', w, id, n, `${ok ? 1 : 0}|${inv(X)}`);
  } else if (op === 'takeAt') {
    const i = slot(), n = count(); const s = Inv.takeAt(X, i, n); emit('takeAt', w, i, n, `${stack(s)}|${inv(X)}`);
  } else if (op === 'move') {
    const from = slot(), to = slot(), n = r.chance(.5) ? -1 : r.int(1, 8); const ok = Inv.move(X, from, to, n < 0 ? undefined : n); emit('move', w, from, to, n, `${ok ? 1 : 0}|${inv(X)}`);
  } else if (op === 'transfer') {
    const i = slot(), n = count(), maxW = r.chance(.3) ? -1 : r.int(3, 42);
    const done = Inv.transfer(X, i, n, Y, maxW < 0 ? Infinity : maxW); emit('transfer', w, i, n, maxW, `${done}|${inv(X)}|${inv(Y)}`);
  } else if (op === 'craft') {
    const q = r.pick(RECIPES);
    if (r.chance(.7)) for (const [id, n] of Object.entries(q.in)) { const left = Inv.add(X, id, n); emit('add', w, id, n, '-', 42, `${left}|${inv(X)}|${num(Inv.weight(X))}`); }
    const maxW = r.chance(.2) ? r.int(1, 15) : 42; const ok = Inv.craft(X, q, maxW); emit('craft', w, q.id, maxW, `${ok ? 1 : 0}|${inv(X)}`);
  } else if (op === 'exchange') {
    const pickSome = v => { const full = v.map((s, i) => s ? i : -1).filter(i => i >= 0), list = []; for (let j = r.int(0, 3); j > 0 && full.length; j--) { const i = r.pick(full); list.push([i, r.chance(.85) ? r.int(1, v[i][1]) : v[i][1] + 1]); } return list; };
    const give = pickSome(A), get = pickSome(B), maxA = r.chance(.3) ? r.int(3, 30) : 42, maxB = r.chance(.6) ? -1 : r.int(3, 30);
    const ok = Inv.exchange(A, give, B, get, maxA, maxB < 0 ? Infinity : maxB), list = l => l.map(e => e.join(':')).join(',') || '-';
    emit('exchange', list(give), list(get), maxA, maxB, `${ok ? 1 : 0}|${inv(A)}|${inv(B)}`);
  } else if (op === 'actions') {
    const i = slot(), held = r.int(-1, 5); emit('actions', w, i, held, i >= 0 && i < X.length ? itemActions(X, i, held).join(',') : '');
  } else if (op === 'recipes') {
    const bench = r.chance(.5), known = LEARNABLE.filter(() => r.chance(.3));
    emit('recipes', w, bench ? 1 : 0, known.join(',') || '-', sortedRecipes(X, bench, known).map(e => `${e.r.id}:${e.s.ok ? 1 : 0}${e.s.locked ? 1 : 0}${e.s.bench ? 1 : 0}:${e.s.need.map(q => `${q.id}=${q.have}/${q.n}`).join(',')}`).join(' '));
  } else {
    const s = r.chance(.6) ? r.pick(X.filter(Boolean)) : null, id = s ? s[0] : r.chance(.05) ? 'nothing' : anyId(), m = s ? s[2] : ITEMS[id] && r.chance(.6) ? randomMeta(id) : undefined, known = LEARNABLE.filter(() => r.chance(.3));
    emit('facts', id, metaArg(m), known.join(',') || '-', `${heldLabel(id, m)}|${itemFacts(id, m, known).map(([a, b]) => `${a}=${b}`).join(';')}`);
  }
}

// ---- where things lie and how good they are
const ZONE_IDS = [...Object.keys(ZONES), 'nowhere'], TABLES = Object.keys(LOOT);
for (const table of TABLES) for (const zone of ZONE_IDS) for (const f of [0, 3, 4, 9, 14, 30]) {
  emit('entries', table, zone, f, entries(table, zone, f).map(([e, w]) => `${e[0]}:${w.toFixed(6)}`).join(' '));
  const seed = r.int(1, 1e9), g = new RNG(seed); emit('roll', seed, table, zone, f, Array.from({ length: 6 }, () => found(roll(g, table, zone, f))).join(' '));
}
for (let k = 0; k < 3000; k++) {
  const spot = r.int(0, 20000), epoch = r.int(0, 4), table = r.pick(TABLES), zone = r.pick(Object.keys(ZONES)), f = r.int(0, 20), g = new RNG(hash32(WORLD_SEED, spot + 7919, epoch));
  emit('spot', WORLD_SEED, spot, epoch, table, zone, f, g.chance(fillOf(zone, f)) ? found(roll(g, table, zone, f)) : 'none');
}
const sim = makeSim(), world = sim.world;
for (const b of world.buildings) emit('zone', b.type, b.site || '-', b.x, b.z, zoneOf(b));
for (let k = 0; k < 500; k++) { const x = r.range(0, 2 * HALF), z = r.range(0, 2 * HALF); emit('zoneAt', x, z, zoneAt(x, z)); }
for (let c = -5; c <= 105; c += .5) emit('cond', c, condWord(c));

// ---- ranks and skills
for (let xp = -10; xp <= 900; xp += 5) emit('level', xp, `${levelOf(xp)}|${num(toNext(xp))}`);
for (let k = 0; k < 600; k++) {
  const rec = { searched: r.int(0, 15), made: r.int(0, 20), bestDays: r.int(0, 80) / 10, mended: r.int(0, 2), learned: r.int(0, 5), rare: r.int(0, 7), downtown: r.int(0, 14), military: r.int(0, 2), floor: r.int(0, 30), built: ['spawn', 'bench', 'wall'].filter(() => r.chance(.6)), done: [] };
  const share = r.pick([.3, .8, 1]); rec.done = STAGES.flatMap(s => s.milestones.map(m => m.id)).filter(() => r.chance(share));
  const view = roadView({ record: rec });
  emit('road', rec.searched, rec.made, rec.bestDays, rec.mended, rec.learned, rec.rare, rec.downtown, rec.military, rec.floor, rec.built.join(',') || '-', rec.done.join(',') || '-',
    `${rankOf(rec.done)}|${view.stages.map(s => `${s.reached ? 1 : 0}${s.next ? 1 : 0}:${s.milestones.map(m => `${m.id}=${m.done ? 1 : 0}/${m.have}`).join(',')}`).join(' ')}`);
}

// ---- one survivor's life, through the server's own Players
const P = sim.players, { p } = P.join('Tester', null);
let flags = { fire: false, bench: false }, noise = '';
sim.structs.near = (x, z, range, test) => { const D = { cook: true, bench: true }; return (range === 4 ? flags.fire : flags.bench) && test(D, { on: true }) ? {} : null; };
sim.noise = (x, y, z, kind) => { noise = kind; };
sim.out.to = () => {}; sim.out.all = () => {}; sim.out.near = () => {};
const R = () => p.record;
const state = () => [
  [p.hp, p.stamina, p.food, p.water, p.infection, p.bleed, p.slot].map(num).join(','), inv(p.inv), p.known.join(','),
  [p.skills.scav, p.skills.craft, p.skills.med].map(num).join(','),
  [R().deaths, R().searched, R().made, R().mended, R().learned, R().rare, R().downtown, R().military, R().floor, R().bestDays, R().totalDays].map(num).join(','),
  R().built.join(','), R().done.join(','),
].join('|');
const restart = () => { Object.assign(p, { known: [], skills: { scav: 0, craft: 0, med: 0 }, record: { deaths: 0, bestDays: 0, totalDays: 0, searched: 0, made: 0, mended: 0, learned: 0, rare: 0, downtown: 0, military: 0, floor: 0, built: [], done: [] } }); P._reset(p); emit('s.new', state()); };
const LIFE = ['pistol', 'rifle', 'shotgun', 'knife', 'bat', 'bandage', 'water', 'beans', 'medkit', 'painkillers', 'antibiotics', 'herbs', 'poultice', 'repair_kit', 'schematic', 'suppressor', 'ext_mag', 'cloth', 'nails', 'scrap', 'duct_tape', 'ammo_9mm', 'ammo_556', 'hammer'].filter(i => ITEMS[i]);
for (let k = 0; k < 12000; k++) {
  if (k % 400 === 0) restart();
  const full = p.inv.map((s, i) => s ? i : -1).filter(i => i >= 0), slot = () => full.length && r.chance(.9) ? r.pick(full) : r.int(-1, 24);
  const op = r.weighted([['give', 5], ['set', 3], ['use', 6], ['attach', 2], ['equip', 2], ['craft', 3], ['repair', 1], ['die', .15], ['reset', .1], ['learn', .2], ['record', .6]]);
  if (op === 'give') {
    const id = r.chance(.85) ? r.pick(LIFE) : r.pick(IDS), n = ITEMS[id].stack > 1 ? r.int(1, 6) : 1, m = randomMeta(id); Inv.add(p.inv, id, n, m); emit('s.give', id, n, metaArg(m), state());
  } else if (op === 'set') {
    const f = r.pick(['hp', 'stamina', 'food', 'water', 'infection', 'bleed', 'scav', 'craft', 'med']), v = f === 'bleed' ? r.int(0, 3) : ['scav', 'craft', 'med'].includes(f) ? r.int(0, 900) : r.int(1, 100);
    if (f in p.skills) p.skills[f] = v; else p[f] = v; emit('s.set', f, v, state());
  } else if (op === 'use') {
    const i = slot(), fire = r.chance(.3); flags.fire = fire; noise = ''; p.busy = null;
    const why = P.use(p, i);
    if (p.busy) {
      const b = p.busy, secs = b.until - sim.time, startNoise = noise; p.busy = null; const e = b.done();
      emit('s.use', i, fire ? 1 : 0, `busy|${secs.toFixed(4)}|${startNoise}|${e || ''}|${state()}`);
    } else emit('s.use', i, fire ? 1 : 0, `now|${why || ''}|${state()}`);
  } else if (op === 'repair') {
    // put a kit and a worn weapon where they can be used, so that mending really happens
    const g = r.pick(['pistol', 'bat', 'knife'].filter(i => ITEMS[i])), at = r.int(0, 5); p.inv[at] = [g, 1, { ...(ITEMS[g].kind === 'weapon' ? { mag: 1 } : {}), cond: r.int(0, 100) }]; emit('s.put', at, g, 1, metaArg(p.inv[at][2]), state());
    const kit = r.int(6, 23); p.inv[kit] = ['repair_kit', 1]; emit('s.put', kit, 'repair_kit', 1, '-', state()); p.slot = at; emit('s.set', 'slot', at, state());
    p.busy = null; const why = P.use(p, kit);
    if (p.busy) { const b = p.busy, secs = b.until - sim.time; p.busy = null; const e = b.done(); emit('s.use', kit, 0, `busy|${secs.toFixed(4)}|loot|${e || ''}|${state()}`); }
    else emit('s.use', kit, 0, `now|${why || ''}|${state()}`);
  } else if (op === 'attach') {
    const i = r.chance(.4) ? r.pick([-1, -2]) : slot(); const why = P.attach(p, i); emit('s.attach', i, `${why || ''}|${state()}`);
  } else if (op === 'equip') {
    const i = r.int(0, 5); P.equip(p, i); emit('s.set', 'slot', i, state());
  } else if (op === 'craft') {
    const q = r.pick(RECIPES), bench = r.chance(.6); flags.bench = bench; noise = ''; p.busy = null;
    if (r.chance(.7)) for (const [id, n] of Object.entries(q.in)) { Inv.add(p.inv, id, n); emit('s.give', id, n, '-', state()); }
    const why = P.craft(p, q.id);
    if (p.busy) { const b = p.busy, secs = b.until - sim.time, n = noise; p.busy = null; const e = b.done(); emit('s.craft', q.id, bench ? 1 : 0, `busy|${secs.toFixed(4)}|${n}|${e || ''}|${state()}`); }
    else emit('s.craft', q.id, bench ? 1 : 0, `now|${why || ''}|${state()}`);
  } else if (op === 'die') {
    const days = r.int(0, 200) / 16; p.born = sim.time - days * 1800; const body = p.inv; P.died(p, null, 'bite'); emit('s.die', days, `${inv(body)}|${state()}`); P._reset(p); emit('s.reset', state());
  } else if (op === 'reset') { P._reset(p); emit('s.reset', state()); }
  else if (op === 'learn') { const id = r.pick(LEARNABLE); if (!p.known.includes(id)) p.known.push(id); emit('s.learn', id, state()); }
  else { const f = r.pick(['searched', 'made', 'rare', 'downtown', 'military', 'floor', 'built']), v = f === 'built' ? r.pick(['spawn', 'bench', 'wall']) : r.int(1, 8); P.note(p, q => { if (f === 'built') { if (!q.built.includes(v)) q.built.push(v); } else q[f] += v; }); emit('s.record', f, v, state()); }
}

// ---- the parked cars
for (const c of world.cars) emit('car', c.id, c.model, c.x, c.y, c.z, c.rot, c.alarm ? 1 : 0);
const toasts = [];
sim.out.to = (id, m) => { if (m.t === 'toast') toasts.push(m.text); };
restart();
for (let k = 0; k < 2500; k++) {
  const c = world.cars[r.int(0, world.cars.length - 1)];
  if (r.chance(.15)) { sim.time += r.range(0, 500); emit('alarm', c.id, sim.time, sim.loot.alarm(c.id) ? 1 : 0); continue; }
  if (r.chance(.05)) { sim.time += r.range(3000, 9000); }
  else sim.time += r.range(0, 40);
  const far = r.chance(.08); Object.assign(p, { x: c.x + r.range(-2, 2) + (far ? 9 : 0), y: c.y + r.range(-1, 1), z: c.z + r.range(-2, 2), inv: Inv.empty(), skills: { scav: 0, craft: 0, med: 0 } });
  toasts.length = 0; const going = sim.loot.alarms.get(c.id);
  const why = sim.loot.car(p, c.id), after = sim.loot.alarms.get(c.id);
  emit('search', c.id, p.x, p.y, p.z, sim.time, `${why || ''}|${toasts.filter(t => t.startsWith('Found ')).join(';')}|${after !== going ? 1 : 0}|${inv(p.inv)}`);
}

// ---- how a car sits on the ground (carPose is read out of the web renderer, which needs a browser to import)
const src = fs.readFileSync(new URL('../client/src/render/scenery.js', import.meta.url), 'utf8');
const carPose = new Function(`return ${src.match(/export (function carPose[\s\S]*?\n})/)[1]}`)();
for (const c of world.cars) {
  const size = [1.8 + r.range(-.2, .4), 1.5, 4.6 + r.range(-.5, .8)], P2 = carPose((x, z) => world.heightAt(x, z), c.x, c.z, c.rot, size);
  emit('pose', c.x, c.z, c.rot, size.join(','), [...P2.basis, P2.y, P2.ground, P2.tilt].map(v => v.toFixed(6)).join(','));
}

fs.writeFileSync(path.join(out, 'loot.trace'), lines.join('\n') + '\n');
if (process.env.TRACE_STATS) {
  const by = new Map();
  for (const l of lines) { const t = l.split('\t'), last = t[t.length - 1], why = t[0] === 's.use' || t[0] === 's.craft' || t[0] === 'search' || t[0] === 's.attach' ? `${t[0]} ${last.split('|')[t[0] === 'search' || t[0] === 's.attach' ? 0 : last.startsWith('busy') ? 3 : 1]}` : t[0]; by.set(why, (by.get(why) || 0) + 1); }
  console.log([...by].map(([k, v]) => `${k}=${v}`).join('; '));
}
