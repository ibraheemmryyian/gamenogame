// The log sled: lashed from two logs, loaded from the shoulder, dragged on a rope, and never a splinter lost.
import { test } from 'node:test'; import assert from 'node:assert/strict';
import { makeSim, run, spawn, teleport, flat } from '../server/game/testkit.mjs'; import { parse } from '../server/game/validate.js'; import { sledDrag } from '../server/game/timber.js';
const F = flat(makeSim(), 100, 535, 9);
const ok = e => assert.equal(e, null), step = (sim, s = .6) => run(sim, s), logs = n => Array.from({ length: n }, () => ({ k: 'log', q: 4 }));
const send = (sim, p, m) => { step(sim, .6); return sim.timber.handle(p, { t: 'tsled', ...m }); };
const setup = () => { const sim = makeSim(), p = spawn(sim, 'Ann'); teleport(sim, p, F.wx, F.wz); p.connected = true; p.yaw = 0; p.carry = logs(2); return { sim, p }; };
const made = () => { const r = setup(); ok(send(r.sim, r.p, { do: 'make' })); return { ...r, s: [...r.sim.timber.sleds.values()][0] }; };

test('two whole logs on the shoulder lash into a sled, and nothing less does', () => {
  const { sim, p } = setup(); p.carry = logs(1); assert.match(send(sim, p, { do: 'make' }), /two full logs/); p.carry = [{ k: 'log', q: 2 }, { k: 'log', q: 2 }]; assert.match(send(sim, p, { do: 'make' }), /two full logs/); p.carry = logs(2); const all = sim.timber.wood(); ok(send(sim, p, { do: 'make' })); assert.equal(p.carry.length, 0); assert.equal(sim.timber.sleds.size, 1); assert.equal(sim.timber.wood(), all);
  assert.ok(sim.timber.snapshot().sleds.length === 1); assert.ok(parse(JSON.stringify({ t: 'tsled', do: 'make' })).msg); assert.ok(parse(JSON.stringify({ t: 'tsled', do: 'grab', id: 3 })).msg); assert.ok(parse(JSON.stringify({ t: 'tsled' })).err);
});
test('loading and unloading move exact wood, and only friends may', () => {
  const { sim, p, s } = made(), q = spawn(sim, 'Eve'); teleport(sim, q, p.x, p.z); p.carry = logs(2); ok(send(sim, p, { do: 'load', id: s.id })); assert.equal(s.load.length, 2); assert.equal(p.carry.length, 0);
  const all = sim.timber.wood(); assert.match(send(sim, q, { do: 'take', id: s.id }), /not your sled/); assert.match(send(sim, p, { do: 'break', id: s.id }), /Unload/); ok(send(sim, p, { do: 'take', id: s.id })); ok(send(sim, p, { do: 'take', id: s.id })); assert.match(send(sim, p, { do: 'take', id: s.id }), /empty/); assert.equal(p.carry.length, 2); assert.equal(sim.timber.wood(), all);
  for (let i = 0; i < 4; i++) { p.carry = logs(2); ok(send(sim, p, { do: 'load', id: s.id })); } p.carry = logs(2); assert.match(send(sim, p, { do: 'load', id: s.id }), /full/); assert.equal(s.load.length, 8); assert.equal(p.carry.length, 2);
  s.load = []; const before = sim.timber.wood(); ok(send(sim, p, { do: 'break', id: s.id })); assert.equal(sim.timber.sleds.size, 0); assert.equal(sim.timber.loose.size, 2); assert.equal(sim.timber.wood(), before);
});
test('a pulled sled trails behind, slows the one pulling, and fills their hands', () => {
  const { sim, p, s } = made(); ok(send(sim, p, { do: 'grab', id: s.id })); assert.equal(s.by, p.id); assert.ok(sim.players.maxSpeed(p) < 3.01, 'no running with a sled'); assert.equal(sim.timber.handle(p, { t: 'melee', yaw: 0 }), null);
  for (let i = 0; i < 40; i++) { p.z += .2; p.node = sim.world.groundCell(p.x, p.z); step(sim, .1); } assert.ok(Math.abs(Math.hypot(s.x - p.x, s.z - p.z) - 2.3) < .05, `trails at ${Math.hypot(s.x - p.x, s.z - p.z)}`); assert.ok(s.z < p.z); assert.ok(sim.sent.some(m => m.t === 'timber' && m.sleds && !m.why), 'everyone sees it move');
  const empty = sledDrag(s).max; s.load = logs(8); assert.ok(sledDrag(s).max < empty, 'a full sled is heavier'); ok(send(sim, p, { do: 'let', id: s.id })); assert.equal(s.by, 0); assert.equal(p.sled, 0); assert.equal(sim.players.maxSpeed(p) > 3, true);
});
test('the rope is let go on death, when the puller is far away, and across a restart', () => {
  const { sim, p, s } = made(); ok(send(sim, p, { do: 'grab', id: s.id })); teleport(sim, p, F.wx + 30, F.wz); step(sim, .3); assert.equal(s.by, 0); assert.equal(p.sled, 0); teleport(sim, p, s.x + 1, s.z); ok(send(sim, p, { do: 'grab', id: s.id })); sim.players.died(p, null, 'bite'); assert.equal(s.by, 0);
  s.load = logs(3); const data = JSON.parse(JSON.stringify(sim.serialize())), back = makeSim({ data }), t = [...back.timber.sleds.values()][0]; assert.equal(t.load.length, 3); assert.equal(t.by, 0); assert.equal(back.timber.wood(), sim.timber.wood()); delete data.timber.sleds; assert.equal(makeSim({ data }).timber.sleds.size, 0, 'older saves still load');
});
