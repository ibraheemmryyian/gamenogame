// The log holder: whole logs stacked out of doors, drawn on by hammers, and never a splinter lost.
import { test } from 'node:test'; import assert from 'node:assert/strict';
import { makeSim, run, spawn, teleport, flat } from '../server/game/testkit.mjs';
const F = flat(makeSim(), 100, 535, 9);
const ok = e => assert.equal(e, null), logs = n => Array.from({ length: n }, () => ({ k: 'log', q: 4 }));
const use = (sim, p, s) => { run(sim, .6); return sim.structs.interact(p, s.id); };
const setup = () => { const sim = makeSim(), p = spawn(sim, 'Ann'); teleport(sim, p, F.wx, F.wz - 2); const node = sim.world.groundCell(F.wx, F.wz), r = sim.structs.create('lograck', F.x, F.z, node, 0, p.id, { done: 1 }); assert.ok(r.s, r.err); return { sim, p, s: r.s }; };

test('logs go on the holder from the shoulder and come off it again, exactly', () => {
  const { sim, p, s } = setup(); assert.equal(s.logs, 0); assert.match(use(sim, p, s), /empty/); p.carry = logs(2); const all = sim.timber.wood(); ok(use(sim, p, s)); assert.equal(s.logs, 2); assert.equal(p.carry.length, 0); assert.equal(sim.timber.wood(), all); ok(use(sim, p, s)); assert.equal(s.logs, 0); assert.equal(p.carry.length, 2); assert.equal(sim.timber.wood(), all);
  p.carry = [{ k: 'log', q: 2 }]; assert.match(use(sim, p, s), /whole logs/); p.carry = [{ k: 'plank', q: 4 }]; assert.match(use(sim, p, s), /Only logs/); s.logs = 12; p.carry = logs(1); assert.match(use(sim, p, s), /full/);
});
test('a stranger takes nothing; what is pulled down rolls out as logs; a restart keeps the stack', () => {
  const { sim, p, s } = setup(), q = spawn(sim, 'Eve'); teleport(sim, q, p.x, p.z); s.logs = 5; assert.match(use(sim, q, s), /belongs/); const all = sim.timber.wood();
  const back = makeSim({ data: JSON.parse(JSON.stringify(sim.serialize())) }); assert.equal(back.structs.all.get(s.id).logs, 5); assert.equal(back.timber.wood(), all);
  sim.structs.damage(s, 1e6); assert.equal(sim.structs.all.size, 0); assert.equal(sim.timber.loose.size, 5); assert.equal(sim.timber.wood(), all);
});
test('a hammer draws from the holder when the pack and shoulder are bare', () => {
  const { sim, p, s } = setup(); s.logs = 3; assert.equal(sim.timber.takeLogs(p, 2), true); assert.equal(s.logs, 1); assert.equal(sim.timber.takeLogs(p, 2), false); assert.equal(s.logs, 1, 'all or nothing');
});

test('iron straps take scrap and nails, and double what a log can bear', async () => {
  const { give, count } = await import('../server/game/testkit.mjs'); const { HP, R } = await import('../shared/timber.js'); const { sim, p } = setup();
  const g = sim.world.heightAt(F.wx, F.wz), q = sim.timber._add({ k: 'log', q: 4, a: [F.wx - 1.6, g + R, F.wz - 1], b: [F.wx + 1.6, g + R, F.wz - 1] , own: p.id }); give(p, ['hammer', 1]); p.slot = p.inv.findIndex(s => s?.[0] === 'hammer'); const brace = () => { run(sim, .7); return sim.timber.handle(p, { t: 'tbrace', id: q.id }); };
  assert.match(brace(), /scrap/); give(p, ['scrap', 2], ['nails', 8]); ok(brace()); assert.equal(q.hp, HP.log * 2); assert.equal(count(p.inv, 'scrap'), 1); assert.equal(count(p.inv, 'nails'), 4); assert.match(brace(), /already/);
  q.hp = HP.log; run(sim, .6); ok(sim.timber.handle(p, { t: 'tfix', id: q.id })); assert.equal(q.hp, HP.log * 1.4); const back = makeSim({ data: JSON.parse(JSON.stringify(sim.serialize())) }); assert.equal(back.timber.T.pieces.get(q.id).rf, 1);
});
