// The outer places lived in, and the things a player comes across without being told.
import { test } from 'node:test'; import assert from 'node:assert/strict';
import { makeSim, run, spawn, teleport, give } from '../server/game/testkit.mjs'; import { count } from '../server/game/inv.js'; import { Horde } from '../server/sim/horde.js';
import { PLACE_LIFE, bearing } from '../shared/placelife.js'; import { SCENES, SPECIES, BIRDS, SEARCH_S } from '../shared/wildlife.js'; import { ITEMS } from '../shared/items.js'; import { PLACES } from '../shared/places.js';
import { DAY_SECONDS, START_HOUR, ZS } from '../shared/constants.js'; import { EMPTY_DAYS } from '../server/game/placelife.js';
const hyp = (a, b, c, d) => Math.hypot(a - c, b - d), sent = (sim, t, f = () => true) => sim.sent.filter(m => m.t === t && f(m)), at = (sim, h) => { sim.time = ((h - START_HOUR + 24) % 24) / 24 * DAY_SECONDS + DAY_SECONDS; };

test('every outer place has its life, and every name in it is real', () => {
  assert.deepEqual(Object.keys(PLACE_LIFE).sort(), PLACES.map(p => p.id).sort()); const names = new Set();
  for (const P of Object.values(PLACE_LIFE)) { assert.ok(SCENES[P.scene.as] && P.scene.notes[0]); for (const [k] of P.wild) assert.ok(SPECIES[k] || BIRDS[k], k); for (const f of P.folk) { assert.ok(!names.has(f[0])); names.add(f[0]); assert.ok(f[4] && f[5]); for (const [i] of f[3]) assert.ok(ITEMS[i], i); } }
  assert.equal(bearing(0, 5), 'south'); assert.equal(bearing(5, 0), 'east'); assert.equal(bearing(0, -5), 'north'); assert.equal(bearing(-5, 5), 'south-west');
});
test('animals and a scene of its own are at each place, the same on every start', () => {
  const a = makeSim(), b = makeSim(); for (const s of a.places.sites.values()) {
    const S = a.happen.scenes.find(q => q.at === s.id), W = [...a.wild.groups, ...a.wild.flocks].filter(q => q.place === s.id); assert.ok(S, s.id); assert.ok(hyp(S.x, S.z, s.x, s.z) < s.r * 1.2); assert.ok(W.length >= 2, s.id); for (const q of W) assert.ok(hyp(q.hx, q.hz, s.x, s.z) < s.r + 90, s.id);
    const T = b.happen.scenes.find(q => q.at === s.id); assert.deepEqual([S.x, S.z], [T.x, T.z]);
  }
  const A = spawn(a, 'Ann'), S = a.happen.scenes.find(q => q.at === 'airfield'); A.connected = true; a.wild.groups.length = a.wild.flocks.length = 0; teleport(a, A, S.x, S.z); a.wild.interact(A, S.id); run(a, SEARCH_S + .3); const m = sent(a, 'scene')[0]; assert.equal(m.title, PLACE_LIFE.airfield.scene.name); assert.equal(m.text, PLACE_LIFE.airfield.scene.notes[0]);
});
test('the day of someone who lives there: work, a fire at dusk, bed at night, and all of it kept in a save', () => {
  const sim = makeSim({ npcs: true }), P = sim.places, s = P.sites.get('orchard'), F = P.folk('orchard'); assert.equal(F.length, 2); assert.ok(F.every(a => hyp(a.x, a.z, s.x, s.z) < s.r));
  at(sim, 9); run(sim, 60); assert.ok(F.some(a => a.spot || a.waitUntil > sim.time)); assert.ok(F.every(a => hyp(a.x, a.z, s.x, s.z) < s.r + 10)); assert.ok(F.some(a => sim.world.bOf[a.node] < 0), 'out and about');
  at(sim, 19.5); run(sim, 110); const f = sim.structs.all.get(P.fires.orchard); assert.ok(f && f.on, 'a fire is lit'); const c = sim.structs.pos(f); assert.ok(F.every(a => hyp(a.x, a.z, c.x, c.z) < 4), 'both sit at it');
  const b = makeSim({ data: JSON.parse(JSON.stringify(sim.serialize())), npcs: true }); assert.equal(b.places.folk('orchard').length, 2); assert.equal(b.places.fires.orchard, P.fires.orchard);
  at(sim, 23.2); run(sim, 110); assert.ok(F[0].home !== F[1].home && F.every(a => a.task === 'sleep' && sim.world.bOf[a.node] === sim.world.bOf[a.home]), 'asleep indoors'); assert.equal(f.on, false, 'and the fire is out');
});
test('they talk like themselves, and what they have seen is true', () => {
  const sim = makeSim({ npcs: true }), A = spawn(sim, 'Ann'); A.connected = true; at(sim, 10); const a = sim.places.folk('airfield')[0]; teleport(sim, A, a.x + 1.5, a.z); A.node = a.node; A.y = a.y; assert.equal(sim.people.talk(A, a.id), null); assert.equal(sent(sim, 'dialog').at(-1).text, PLACE_LIFE.airfield.folk[0][5]);
  assert.equal(sim.people.talk(A, a.id, 'news'), null); const t = sent(sim, 'dialog').at(-1).text, near = sim.happen.scenes.filter(q => q.left).sort((q, r) => hyp(q.x, q.z, a.x, a.z) - hyp(r.x, r.z, a.x, a.z))[0]; assert.match(t, new RegExp(`There is something ${bearing(near.x - a.x, near.z - a.z)} of here`));
});
test('a place whose people are gone stays empty for days, then someone else moves in', () => {
  const sim = makeSim({ npcs: true }), P = sim.places; for (const a of P.folk('airfield')) { sim.people.npcs.delete(a.id); sim.actors.delete(a.id); } const check = () => { P.acc = 9; P.tick(0); };
  check(); assert.equal(P.folk('airfield').length, 0); sim.time += DAY_SECONDS * (EMPTY_DAYS - 1); check(); assert.equal(P.folk('airfield').length, 0); sim.time += DAY_SECONDS * 1.1; check(); const [n] = P.folk('airfield'); assert.ok(n); assert.notEqual(n.name, 'Dorothea Finch'); assert.ok(P.hello(n));
});

const night = (sim, name) => { const A = spawn(sim, name); A.connected = true; sim.happen.tick = dt => { sim.happen.acc += dt; if (sim.happen.acc > 1) { sim.happen.acc = 0; sim.happen._parties(sim.time); sim.happen._hurts(sim.time); } }; return A; };
const begin = (sim, k) => { for (let i = 0; i < 40; i++) if (sim.happen.start(k)) return true; return false; };
test('a night camp: only in the dark, out of reach when it starts, sits at its fire, leaves at first light and takes the fire down', () => {
  const sim = makeSim({ npcs: true }), A = night(sim, 'Ann'); at(sim, 12); assert.ok(!sim.happen.start('camp')); at(sim, 22); assert.ok(begin(sim, 'camp')); const P = [...sim.happen.parties.values()][0], f = sim.structs.all.get(P.camp), c = sim.structs.pos(f); assert.ok(f.on); assert.ok(hyp(c.x, c.z, A.x, A.z) >= 84); assert.ok(!sim.happen.start('camp'), 'one at a time');
  run(sim, 20); const l = sim.actors.get(P.ids[0]); assert.ok(hyp(l.x, l.z, c.x, c.z) < 4); const b = makeSim({ data: JSON.parse(JSON.stringify(sim.serialize())), npcs: true }); assert.ok([...b.happen.parties.values()][0].camp);
  at(sim, 5.6); P.until = sim.time + 900; P.seen = sim.time; run(sim, 25); assert.ok(!sim.structs.all.has(f.id)); assert.equal(P.camp, 0); assert.ok(hyp(l.x, l.z, c.x, c.z) > 5, 'on their way');
});
const hurt = (sim, bluff) => { for (let i = 0; i < 60; i++) { if (!begin(sim, 'hurt')) return null; const a = sim.actors.get(sim.happen.hurts[0]); if (a.lame.bluff === bluff) return a; sim.people.npcs.delete(a.id); sim.actors.delete(a.id); sim.happen.hurts.length = 0; for (const T of [...sim.wild.traces.values()]) if (T.kind === 'blood') sim.wild.traces.delete(T.id); } return null; };
const blood = (sim, a) => [...sim.wild.traces.values()].filter(T => T.kind === 'blood' && hyp(T.x, T.z, a.x, a.z) < 20).length;
test('a hurt stranger: there is blood, they call, and a bandage gets them on their feet and talking', () => {
  const sim = makeSim({ npcs: true }), A = night(sim, 'Ann'), a = hurt(sim, false); assert.ok(a); assert.ok(blood(sim, a) >= 2); sim.wild.groups.length = sim.wild.flocks.length = 0; teleport(sim, A, a.x + 1.5, a.z); run(sim, 2); assert.ok(sent(sim, 'toast', m => m.npc === a.id).length, 'they call'); const x = a.x, z = a.z;
  sim.people.talk(A, a.id); assert.ok(sent(sim, 'dialog').at(-1).choices.find(c => c.id === 'bind').locked || count(A.inv, 'bandage')); give(A, ['bandage', 1]); const n = count(A.inv, 'bandage'); assert.equal(sim.people.talk(A, a.id, 'bind'), null); assert.equal(count(A.inv, 'bandage'), n - 1); assert.ok(!a.lame && a.hp > 60 && a.op[A.id] > 40); a.talkUntil = 0; teleport(sim, A, A.x + 60, A.z); run(sim, 60); assert.ok(hyp(a.x, a.z, x, z) > 5, 'and they walk on');
});
test('left alone, they die there with what they carried; one who is only pretending leaves no blood and turns on you', () => {
  const sim = makeSim({ npcs: true }), A = night(sim, 'Ann'), a = hurt(sim, false); a.lame.until = 0; run(sim, 2); assert.ok(!a.alive); const c = [...sim.loot.corpses.values()].at(-1); assert.ok(hyp(c.x, c.z, a.x, a.z) < 1); assert.ok(c.inv.some(Boolean)); assert.ok(sim.happen.feasts.some(F => F.corpse === c.id));
  const b = hurt(sim, true); assert.ok(b); assert.equal(blood(sim, b), 0); teleport(sim, A, b.x + 1.5, b.z); give(A, ['bandage', 1]); assert.equal(sim.people.talk(A, b.id, 'bind'), null); assert.ok(!b.lame); assert.ok(sim.people.hostile(b, A));
});
test('deer run past, not over you, with the dead behind them; a car alarm needs one of the dead to set it off', () => {
  const sim = makeSim({ Horde, npcs: true }), A = night(sim, 'Ann'), g = sim.wild.groups.find(q => q.kind === 'deer' && q.n >= 3 && [0, 1, 2, 3].some(k => sim.wild._open(sim.world.groundCell(q.x + 100, q.z)))), al = sim.horde.alive; teleport(sim, A, g.x + 100, g.z); A.hp = 1e6; run(sim, 2); assert.ok(g.awake);
  sim.horde.lure = () => 1; assert.ok(!sim.happen.start('rush'), 'nothing to run from'); let to = null; sim.horde.lure = (x, z, o) => { to = { x, z, ...o }; return 4; }; assert.ok(sim.happen.start('rush')); assert.ok(to.max <= 6); let best = 1e9; const kin = sim.wild._kin(g), d0 = Math.min(...kin.map(a => hyp(a.x, a.z, A.x, A.z))); run(sim, 9, () => { for (const a of sim.wild._kin(g)) best = Math.min(best, hyp(a.x, a.z, A.x, A.z)); }); assert.ok(best < d0 - 25, `${d0 | 0} to ${best | 0}: they come your way`); assert.ok(best > 4);
  const c = sim.world.cars.find(q => q.alarm && !sim.wild._lived(q.x, q.z, 60) && !sim.world.sites.some(s => hyp(s.x - 1024, s.z - 1024, q.x, q.z) < 80)); teleport(sim, A, c.x + 60, c.z); const real = sim.horde.queryRadius; sim.horde.queryRadius = () => {}; assert.ok(!sim.happen.start('alarm')); sim.horde.queryRadius = real; const i = [...sim.horde.state].findIndex(s => s === ZS.WANDER); sim.horde.queryRadius = (x, z, r, f) => f(i); assert.ok(sim.happen.start('alarm')); assert.equal(sim.loot.alarms.size, 1); assert.ok(sim.horde.alive <= al);
});
test('somebody waiting to be found is not eaten before anyone could get there', () => {
  const sim = makeSim({ Horde, npcs: true, seed: 77 }), T = [...sim.people.npcs.values()].find(a => a.missing), seen = () => { let l = null; const f = sim.horde.tick.bind(sim.horde); sim.horde.tick = (d, t, q) => { l = q; f(d, t, q); }; run(sim, .05); sim.horde.tick = f; return l.some(q => q.id === T.id); };
  assert.ok(!seen()); run(sim, 25); assert.ok(T.alive); const A = spawn(sim, 'Ann', T.x + 30, T.z); A.connected = true; assert.ok(seen(), 'once you are there it is up to you');
});
