// What goes on without the player: scenes to search, survivors on the road, the dead at a body.
import { test } from 'node:test'; import assert from 'node:assert/strict';
import { makeSim, run, spawn, teleport } from '../server/game/testkit.mjs'; import { Horde } from '../server/sim/horde.js'; import { SCENES, SCENE_KINDS, SEARCH_S } from '../shared/wildlife.js'; import { PACE } from '../server/game/happenings.js'; import { ZS } from '../shared/constants.js';

const sent = (sim, t, f = () => true) => sim.sent.filter(m => m.t === t && f(m));

test('scenes: the same on every start, spread out, on open ground, all kinds of them', () => {
  const a = makeSim(), b = makeSim(), key = s => [s.k, s.x, s.z, s.note]; assert.deepEqual(a.happen.scenes.map(key), b.happen.scenes.map(key)); assert.ok(a.happen.scenes.length >= 30); for (const k of SCENE_KINDS) assert.ok(a.happen.scenes.some(s => s.k === k), k);
  for (const s of a.happen.scenes) { assert.ok(a.wild._open(a.world.groundCell(s.x, s.z))); assert.ok(s.at || s.trail || a.happen.scenes.every(q => q === s || q.at || q.trail || Math.hypot(q.x - s.x, q.z - s.z) > 60)); assert.ok(SCENES[s.k].notes[s.note]); }
});

test('searching a scene reads it out, gives what is there once, and remembers it', () => {
  const sim = makeSim(), A = spawn(sim, 'Ann'), S = sim.happen.scenes.find(s => s.k === 'camp'); A.connected = true; sim.wild.groups.length = sim.wild.flocks.length = 0; assert.equal(sim.wild.interact(A, S.id), 'Too far away'); teleport(sim, A, S.x, S.z); assert.equal(sim.wild.interact(A, S.id), null); run(sim, SEARCH_S + .2);
  const m = sent(sim, 'scene')[0]; assert.equal(m.to, A.id); assert.equal(m.text, SCENES.camp.notes[S.note]); assert.ok(sent(sim, 'toast', q => /^Found/.test(q.text)).length >= 1); assert.equal(S.left, 0); const n = sent(sim, 'toast', q => /^Found/.test(q.text)).length;
  assert.equal(sim.wild.interact(A, S.id), null); run(sim, SEARCH_S + .2); assert.equal(sent(sim, 'scene').length, 2, 'you can read it again'); assert.equal(sent(sim, 'toast', q => /^Found/.test(q.text)).length, n, 'but there is nothing more to find');
  const b = makeSim({ data: JSON.parse(JSON.stringify(sim.serialize())) }); assert.equal(b.happen.scenes[S.no].left, 0);
});

test('a party walks the roads together, passes, and is gone when nobody can see it', () => {
  const sim = makeSim({ npcs: true }), A = spawn(sim, 'Ann'); A.connected = true; const before = sim.people.npcs.size; assert.ok(sim.happen.start('party')); const P = [...sim.happen.parties.values()][0], ppl = P.ids.map(id => sim.actors.get(id)); assert.ok(P.ids.length >= 2); assert.ok(ppl.every(a => Math.hypot(a.x - A.x, a.z - A.z) > 120), 'nobody pops up in view');
  assert.ok(!sim.happen.start('party'), 'one at a time'); const x0 = ppl[0].x, z0 = ppl[0].z; run(sim, 45); const l = ppl[0]; assert.ok(Math.hypot(l.x - x0, l.z - z0) > 25, 'they are walking'); for (const a of ppl) if (a.alive) assert.ok(Math.hypot(a.x - l.x, a.z - l.z) < 20, 'together');
  const c = makeSim({ data: JSON.parse(JSON.stringify(sim.serialize())), npcs: true }); assert.equal(c.happen.parties.size, 1); assert.ok([...c.people.npcs.values()].filter(a => a.party).length >= 2, 'still a party after a restart');
  teleport(sim, A, -A.x, l.z > 0 ? -700 : 700); if (Math.hypot(A.x - l.x, A.z - l.z) < 300) teleport(sim, A, l.x > 0 ? -700 : 700, A.z); P.seen = -100; run(sim, 2); assert.equal(sim.happen.parties.size, 0); assert.equal(sim.people.npcs.size, before - sim.people.dead.length + ppl.filter(a => sim.people.dead.some(d => d.id === a.id)).length);
});

test('the dead gather at a body, and none of them is new', () => {
  const sim = makeSim({ Horde, npcs: true }), A = spawn(sim, 'Ann', -300, -300); A.connected = true; sim.happen.tick = () => {}; const alive = sim.horde.alive; let ok = false; for (let k = 0; k < 20 && !ok; k++) ok = sim.happen.start('feast'); assert.ok(ok); const F = sim.happen.feasts[0]; assert.ok(Math.hypot(F.x - A.x, F.z - A.z) >= 70);
  run(sim, 70, i => { A.hp = 100; if (i % 20 === 0) sim.happen._feasts(sim.time); }); let n = 0; sim.horde.queryRadius(F.x, F.z, 12, i => { if (sim.horde.state[i] !== ZS.DEAD) n++; }); assert.ok(n >= 2, `${n} at the body`); assert.ok(sim.horde.alive <= alive);
});

test('the director waits for people, and paces itself', () => {
  const sim = makeSim({ npcs: true }); run(sim, 5); assert.deepEqual(sim.happen.next, {}, 'nobody online, nothing planned'); const A = spawn(sim, 'Ann'); A.connected = true; run(sim, 2); assert.equal(Object.keys(sim.happen.next).length, Object.keys(PACE).length); assert.ok(Object.values(sim.happen.next).every(t => t > sim.time + 50));
  const empty = makeSim(), B = spawn(empty, 'Bob'); B.connected = true; run(empty, 2); assert.deepEqual(empty.happen.next, {}, 'a world without people sends none out');
});
