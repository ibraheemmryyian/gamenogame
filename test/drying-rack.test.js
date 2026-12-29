// raw meat hung on a rack comes down as jerky
import test from 'node:test';
import assert from 'node:assert/strict';
import { makeSim, run, spawn, teleport, flat, give, count } from '../server/game/testkit.mjs';

const F = flat(makeSim(), 100, 535, 9);
const rack = () => { const sim = makeSim(), p = spawn(sim, 'Ann'); teleport(sim, p, F.wx - 2, F.wz); const r = sim.structs.create('dryrack', F.x, F.z, sim.world.groundCell(F.wx, F.wz), 0, p.id, { done: 1 }); assert.ok(r.s, r.err); return { sim, p, s: r.s }; };

test('hung meat dries one strip at a time and is taken down as jerky', () => {
  const { sim, p, s } = rack();
  assert.match(sim.structs.interact(p, s.id), /raw meat/);
  give(p, ['raw_meat', 8]);
  assert.equal(sim.structs.interact(p, s.id), null); assert.equal(s.queue, 6); assert.equal(count(p.inv, 'raw_meat'), 2);
  assert.match(sim.structs.interact(p, s.id), /full/);
  run(sim, 250); teleport(sim, p, F.wx - 2, F.wz); assert.deepEqual([s.queue, s.stock], [5, 2]);
  assert.equal(sim.structs.interact(p, s.id), null); assert.equal(count(p.inv, 'jerky'), 2); assert.deepEqual([s.queue, s.stock], [6, 0]);
});

test('a broken rack gives back what hung on it, and a restart keeps it', () => {
  const { sim, p, s } = rack(); give(p, ['raw_meat', 3]); sim.structs.interact(p, s.id);
  const back = makeSim({ data: JSON.parse(JSON.stringify(sim.serialize())) }); assert.equal(back.structs.all.get(s.id).queue, 3);
  sim.structs._spill(s, .5);
  assert.ok([...sim.loot.drops.values()].some(g => g.item === 'raw_meat' && g.n === 3));
});
