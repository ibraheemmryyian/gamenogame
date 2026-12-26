// Loot by place, crafting that needs knowing how, weapons that wear, and what a survivor keeps between lives.
import { test } from 'node:test'; import assert from 'node:assert/strict';
import { makeSim, run, spawn, teleport, give, flat, count } from '../server/game/testkit.mjs';
import { ITEMS, RECIPES, LEARNABLE, magOf } from '../shared/items.js'; import { BUILDABLES } from '../shared/buildables.js';
import { zoneOf, tierOf, entries, condOf, ZONES } from '../shared/loot.js'; import { levelOf, LEVELS, STAGES, rankOf, kitFor } from '../shared/progress.js';
import { VALUE } from '../server/game/society.js';
const reload = sim => makeSim({ data: JSON.parse(JSON.stringify(sim.serialize())) });
const slotOf = (p, id) => p.inv.findIndex(s => s?.[0] === id);
const toasts = (sim, id) => sim.sent.filter(m => m.t === 'toast' && m.to === id).map(m => m.text);

test('every new item has a value, a rarity in range and a known kind; learnable recipes make real things', () => {
  for (const id of Object.keys(ITEMS)) { assert.ok(VALUE[id] > 0, id); assert.ok(tierOf(id) >= 0 && tierOf(id) <= 3, id); }
  assert.deepEqual(LEARNABLE.sort(), ['ammo_556', 'ammo_762', 'ext_mag', 'sheet_metal']); for (const r of RECIPES) { assert.ok(ITEMS[r.out[0]], r.id); for (const k of Object.keys(r.in)) assert.ok(ITEMS[k], `${r.id} needs ${k}`); }
  assert.equal(magOf('pistol', {}), 15); assert.equal(magOf('pistol', { ext: 1 }), 24); assert.equal(magOf('carbine', { ext: 1 }), 48); assert.equal(condOf(undefined), 100); assert.equal(condOf({ cond: 0 }), 0);
});

test('where a find lies decides how good it is: the checkpoint and high floors beat the suburbs, herbs grow wild', () => {
  const sim = makeSim(), by = {}, zones = new Set(sim.world.buildings.map(zoneOf)); for (const z of ['downtown', 'city', 'suburb', 'wild', 'military', 'raiders', 'haven']) assert.ok(zones.has(z), z);
  assert.equal(zoneOf(sim.world.buildings.find(b => b.type === 'tower')), 'downtown'); assert.equal(zoneOf(sim.world.buildings.find(b => b.site === 'suburb')), 'suburb'); assert.equal(zoneOf(sim.world.buildings.find(b => b.site === 'lumber')), 'wild');
  for (let i = 0; i < sim.loot.spots.length; i++) { const s = sim.loot.spots[i], k = s.zone === 'downtown' ? (s.f >= 6 ? 'high' : 'low') : s.zone, o = by[k] ||= { n: 0, good: 0, items: {} }; for (let e = 0; e < 3; e++) { const L = sim.loot._rollNew(i, e); if (!L) continue; o.n++; if (tierOf(L.item) >= 2) o.good++; o.items[L.item] = (o.items[L.item] || 0) + 1; } }
  const share = k => by[k].good / by[k].n; assert.ok(share('military') > share('high') && share('high') > share('low') && share('low') > share('suburb'), JSON.stringify(Object.fromEntries(Object.entries(by).map(([k, o]) => [k, +share(k).toFixed(3)]))));
  assert.ok(by.wild.items.herbs > 10, 'herbs in the wild'); assert.ok(!by.low.items.herbs, 'no herbs downtown'); assert.ok(by.high.items.schematic > 0 && by.military.items.schematic > 0, 'schematics where it is dangerous');
  const sch = sim.loot.spots.findIndex((s, i) => sim.loot.get(i)?.item === 'schematic'); assert.ok(LEARNABLE.includes(sim.loot.get(sch).meta.r)); const gun = sim.loot.spots.findIndex((s, i) => ITEMS[sim.loot.get(i)?.item]?.kind === 'weapon'), g = sim.loot.get(gun); assert.ok(g.meta.cond >= ZONES[sim.loot.spots[gun].zone].cond[0], 'found guns are worn');
  assert.ok(entries('office', 'downtown', 20).some(([e]) => e[0] === 'medkit') && !entries('office', 'downtown', 1).some(([e]) => e[0] === 'medkit'), 'what high floors add');
});

test('a schematic teaches its recipe for good: kept through death and a restart, the paper itself can be looted', () => {
  let sim = makeSim(); const F = flat(sim, 100, 535, 9); let P = spawn(sim, 'Ann'); teleport(sim, P, F.wx, F.wz); P.inv.fill(null); give(P, ['scrap', 6], ['nails', 12], ['schematic', 1, { r: 'sheet_metal' }]);
  sim.structs.create('workbench', F.x + 2, F.z, undefined, 0, P.id, { done: 1 }); assert.match(sim.players.craft(P, 'sheet_metal'), /schematic/);
  assert.equal(sim.players.use(P, slotOf(P, 'schematic')), null); run(sim, 3.5); assert.deepEqual(P.known, ['sheet_metal']); assert.equal(count(P.inv, 'schematic'), 0); assert.ok(sim.sent.some(m => m.t === 'prog' && m.to === P.id && m.known.includes('sheet_metal')));
  assert.equal(sim.players.craft(P, 'sheet_metal'), null); run(sim, 6); assert.equal(count(P.inv, 'sheet_metal'), 1); give(P, ['schematic', 1, { r: 'sheet_metal' }]); assert.match(sim.players.use(P, slotOf(P, 'schematic')), /already know/); assert.equal(count(P.inv, 'schematic'), 1, 'kept to give away');
  give(P, ['schematic', 1]); assert.match(sim.players.use(P, P.inv.findIndex(s => s?.[0] === 'schematic' && !s[2])), /damaged/);
  sim.combat.kill(P, { kind: 'fall' }); const body = [...sim.loot.corpses.values()].at(-1); assert.ok(count(body.inv, 'schematic') === 2, 'the papers stay on the body'); assert.deepEqual(P.known, ['sheet_metal']); run(sim, 3); assert.equal(sim.players.respawn(P, 'coast'), null); assert.deepEqual(P.known, ['sheet_metal']);
  sim = reload(sim); P = sim.players.join('Ann', P.token).p; assert.deepEqual(P.known, ['sheet_metal']); assert.equal(P.record.deaths, 1);
});

test('skills grow by doing, never from a dropped stack, and half of them is lost on death', () => {
  const sim = makeSim(), F = flat(sim, 100, 535, 9), P = spawn(sim, 'Ann'); let spot = -1;
  for (let i = 0; i < sim.loot.spots.length && spot < 0; i++) { const s = sim.loot.spots[i], L = sim.loot.get(i); if (L && ITEMS[L.item].weight < 1 && !s.own) spot = i; }
  const s = sim.loot.spots[spot]; P.inv.fill(null); P.node = s.n; P.x = s.x; P.z = s.z; P.y = s.y; assert.equal(sim.loot.pickup(P, spot), null); assert.equal(P.skills.scav, 2);
  const i = P.inv.findIndex(Boolean); sim.players.drop(P, i); const d = [...sim.loot.drops.keys()].at(-1); const L = sim.loot.drops.get(d); P.x = L.x; P.z = L.z; assert.equal(sim.loot.pickup(P, d), null); assert.equal(P.skills.scav, 2, 'no practice from your own drop');
  teleport(sim, P, F.wx, F.wz); P.inv.fill(null); give(P, ['cloth', 4], ['bandage', 2]); assert.equal(sim.players.craft(P, 'bandage'), null); run(sim, 2.5); assert.equal(P.skills.craft, 2);
  assert.equal(sim.players.use(P, slotOf(P, 'bandage')), null); run(sim, 3); assert.equal(P.skills.med, 0, 'nothing to treat'); P.hp = 60; P.bleed = 1; P.lastHurt = sim.time; assert.equal(sim.players.use(P, slotOf(P, 'bandage')), null); run(sim, 3); assert.ok(P.skills.med >= 5, `med ${P.skills.med}`);
  P.skills.scav = LEVELS[3] + 1; assert.equal(levelOf(P.skills.scav), 3); sim.time += 1800; sim.combat.kill(P, { kind: 'bite' }); assert.equal(P.skills.scav, Math.floor((LEVELS[3] + 1) / 2)); assert.equal(levelOf(P.skills.scav), 2); assert.equal(P.record.deaths, 1); assert.ok(P.record.bestDays >= 1);
  const dead = sim.sent.filter(m => m.t === 'dead' && m.to === P.id).at(-1); assert.equal(dead.prog.skills.scav, P.skills.scav, 'the death screen can say what carried over');
});

test('crafting skill shortens the work; field medicine heals more', () => {
  const sim = makeSim(), P = spawn(sim, 'Ann'); P.inv.fill(null); give(P, ['cloth', 4]); P.skills.craft = LEVELS[5]; assert.equal(sim.players.craft(P, 'bandage'), null); run(sim, 1.5); assert.equal(count(P.inv, 'bandage'), 2, 'made in 70% of the time');
  const heal = lvl => { const q = spawn(sim, `M${lvl}`); q.inv.fill(null); give(q, ['painkillers', 1]); q.skills.med = LEVELS[lvl]; q.hp = 50; q.lastHurt = sim.time; sim.players.use(q, 0); run(sim, 2); return q.hp - 50; };
  assert.ok(heal(5) > heal(0) * 1.3, 'skilled hands heal more');
});

test('a gun wears, jams at zero and is mended with a repair kit; a broken blade hits at half strength', () => {
  const sim = makeSim(), F = flat(sim, 100, 535, 9), P = spawn(sim, 'Ann'), B = spawn(sim, 'Bob'); teleport(sim, P, F.wx, F.wz); P.inv.fill(null); give(P, ['pistol', 1, { mag: 15, cond: .3 }], ['repair_kit', 1], ['knife', 1]); P.slot = 0;
  const shoot = () => { P.nextFire = 0; P.reload = null; return sim.combat.fire(P, { o: [P.x, P.y + 1.6, P.z], d: [1, 0, 0] }); };
  assert.equal(shoot(), null); assert.equal(shoot(), null); assert.equal(P.inv[0][2].cond, 0); assert.ok(toasts(sim, P.id).some(t => /jams/.test(t))); const mag = P.inv[0][2].mag; assert.match(shoot(), /jammed/); assert.equal(P.inv[0][2].mag, mag, 'no round spent');
  assert.equal(sim.players.use(P, 1), null); run(sim, 4.5); assert.equal(P.inv[0][2].cond, 55); assert.equal(count(P.inv, 'repair_kit'), 0); assert.equal(shoot(), null);
  const blow = cond => { teleport(sim, B, F.wx, F.wz + 1.1); B.hp = 100; B.bleed = 0; P.slot = 2; P.inv[2][2] = { cond }; P.nextSwing = 0; P.stamina = 100; sim.combat.melee(P, 0, 0); return 100 - B.hp; };
  const sharp = blow(100), dull = blow(0); assert.ok(sharp > 0, 'the blow lands'); assert.ok(Math.abs(dull - sharp / 2) < .01, `${sharp} then ${dull}`); assert.ok(P.inv[2][2].cond === 0); assert.ok(blow(50) && P.inv[2][2].cond === 49.5, 'a landed blow wears the blade');
  const npc = { ...P, kind: 'npc' }; const it = ['knife', 1, { cond: 10 }]; sim.combat.wear(npc, it); assert.equal(it[2].cond, 10, 'people of the camps do not wear out their kit');
});

test('an extended magazine fits a pistol or a carbine, holds more, and hands back the extra rounds when it comes off', () => {
  const sim = makeSim(), P = spawn(sim, 'Ann'); P.inv.fill(null); give(P, ['pistol', 1, { mag: 0 }], ['ext_mag', 1], ['ammo_9mm', 30], ['rifle', 1, { mag: 0 }]); P.slot = 0;
  assert.equal(sim.players.attach(P, 1), null); assert.equal(P.inv[0][2].ext, 1); assert.equal(count(P.inv, 'ext_mag'), 0); assert.equal(sim.combat.reload(P), null); run(sim, 2.2); assert.equal(P.inv[0][2].mag, 24); assert.equal(count(P.inv, 'ammo_9mm'), 6);
  assert.equal(sim.players.you(P).ammo, 24); assert.equal(sim.players.attach(P, -2), null); assert.equal(P.inv[0][2].mag, 15); assert.equal(count(P.inv, 'ammo_9mm'), 15); assert.equal(count(P.inv, 'ext_mag'), 1); assert.match(sim.players.attach(P, -2), /Nothing/);
  P.slot = P.inv.findIndex(s => s?.[0] === 'rifle'); assert.match(sim.players.attach(P, slotOf(P, 'ext_mag')), /does not fit/);
});

test('the sheet metal wall takes crafted plates and fewer blows than a reinforced wall', () => {
  const sim = makeSim(), F = flat(sim, 100, 535, 9), P = spawn(sim, 'Ann'); teleport(sim, P, F.wx, F.wz); P.inv.fill(null); give(P, ['hammer', 1], ['sheet_metal', 3], ['log', 1], ['nails', 10]);
  assert.equal(sim.structs.place(P, { id: 'wall_metal', x: F.x + 1, z: F.z + 1, rot: 0 }), null); const s = [...sim.structs.all.values()].at(-1); let k = 0; while (s.done < s.need && k++ < 40) { P.nextHammer = 0; sim.time += 1; sim.structs.hammer(P, s.id); }
  assert.equal(s.done, s.need); assert.equal(s.hp, BUILDABLES.wall_metal.hp); const blows = d => Object.values(BUILDABLES[d].cost).reduce((a, b) => a + b, 0); assert.ok(blows('wall_metal') < blows('wall_scrap') && BUILDABLES.wall_metal.hp > BUILDABLES.wall_scrap.hp);
});

test('progress survives a restart, and a save from before progression loads with everyone fresh', () => {
  const sim = makeSim(), P = spawn(sim, 'Ann'); P.known.push('ext_mag'); P.skills.craft = 99; P.record.deaths = 2; const b = reload(sim), Q = b.players.all.get(P.id); assert.deepEqual([Q.known, Q.skills, Q.record.deaths, Q.record.done], [['ext_mag'], { scav: 0, craft: 99, med: 0 }, 2, []]);
  const data = JSON.parse(JSON.stringify(sim.serialize())); for (const p of data.players) { delete p.known; delete p.skills; delete p.record; } const old = makeSim({ data }), R = old.players.all.get(P.id); assert.deepEqual([R.known, R.skills, R.record.deaths], [[], { scav: 0, craft: 0, med: 0 }, 0]);
  assert.deepEqual(sim.players.you(P, true).prog.known, ['ext_mag'], 'the client is told on joining');
});

test('the road: milestones finish stages, a new rank is announced and adds plain kit to a fresh start, and death takes none of it', () => {
  const sim = makeSim(), F = flat(sim, 100, 535, 9), P = spawn(sim, 'Ann'); teleport(sim, P, F.wx, F.wz); const r = P.record; assert.equal(rankOf(r.done), 0);
  for (let i = 0; i < 10; i++) sim.players.searched(P, 'downtown', 2); assert.ok(r.done.includes('search10') && r.downtown === 10); P.inv.fill(null); give(P, ['cloth', 2]); sim.players.craft(P, 'bandage'); run(sim, 2.5); assert.ok(r.done.includes('make1'));
  assert.equal(rankOf(r.done), 0, 'a day still to live'); P.born = sim.time - 1800; run(sim, 1.2); assert.equal(rankOf(r.done), 1); assert.ok(sim.sent.some(m => m.t === 'rank' && m.to === P.id && m.name === 'Scavenger'));
  assert.ok(sim.sent.some(m => m.t === 'chat' && /Ann is now a Scavenger/.test(m.text))); assert.equal(sim.people.card(P).rank, 1, 'others see the rank');
  const tower = sim.world.buildings.find(b => b.type === 'tower' && b.floors >= 12); P.node = sim.world.bnode(tower, 9, 3, 3); run(sim, 1.2); assert.equal(r.floor, 10); assert.ok(r.done.includes('floor10'));
  sim.structs.create('workbench', F.x + 2, F.z, undefined, 0, P.id, { done: 1 }); give(P, ['hammer', 1], ['cloth', 5]); assert.equal(sim.structs.place(P, { id: 'bed', x: F.x - 3, z: F.z, rot: 0 }), null); const bed = [...sim.structs.all.values()].at(-1); for (let k = 0; k < 6; k++) { sim.time += 1; sim.structs.hammer(P, bed.id); } assert.ok(r.built.includes('spawn'), 'a bed of your own counts');
  sim.combat.kill(P, { kind: 'fall' }); run(sim, 3); assert.equal(sim.players.respawn(P, 'coast'), null); assert.equal(rankOf(P.record.done), 1); assert.equal(count(P.inv, 'beans'), 1, 'the Scavenger kit'); for (const [id] of kitFor(STAGES.length - 1)) assert.ok(!['weapon', 'melee'].includes(ITEMS[id].kind), `no weapon in any kit: ${id}`);
  for (const st of STAGES.slice(1)) assert.ok(st.milestones.length >= 3, st.rank);
});
