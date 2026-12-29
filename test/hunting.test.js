// Tracks, meat and a fire: finding an animal, and what to do with it.
import { test } from 'node:test'; import assert from 'node:assert/strict';
import { makeSim, run, spawn, teleport, give } from '../server/game/testkit.mjs'; import { count } from '../server/game/inv.js'; import { HALF } from '../shared/constants.js'; import { TRACKS, TRACE } from '../shared/wildlife.js';
const hyp = (a, b, c, d) => Math.hypot(a - c, b - d), prints = (sim, k) => [...sim.wild.traces.values()].filter(T => T.kind === TRACE.TRACK && (!k || T.k === k)), sent = (sim, t, f = () => true) => sim.sent.filter(m => m.t === t && f(m));

test('a trail leads to the herd, and lasts longer after rain', () => {
  const sim = makeSim({ weather: 'overcast' }), W = sim.wild, g = W.groups.find(q => q.kind === 'deer' && q.n > 2); W._rouse(g, sim.time); const l = prints(sim, 'deer'); assert.ok(l.length >= 4, `${l.length} prints`); assert.ok(l.every(T => hyp(T.x, T.z, g.x, g.z) < 80));
  const byAge = [...l].sort((a, b) => a.until - b.until), old = byAge[0], fresh = byAge.at(-1); assert.ok(hyp(fresh.x, fresh.z, g.x, g.z) < hyp(old.x, old.z, g.x, g.z), 'the freshest is nearest to them'); const F = byAge.at(-1); assert.ok(Math.sin(F.yaw) * (g.x - F.x) + Math.cos(F.yaw) * (g.z - F.z) > 0, 'and points at them');
  const last = kind => { const s = makeSim({ weather: kind }); return s.wild._print('deer', g.x, g.z, 0).until - s.time; }; assert.equal(last('clear'), TRACKS.dry); assert.equal(last('rain'), TRACKS.wet);
});
test('animals and people leave prints as they go, in wet ground, and there is an end to how many', () => {
  const sim = makeSim({ weather: 'fog' }), A = spawn(sim, 'Ann'), W = sim.wild; A.connected = true; W.groups.length = W.flocks.length = 0; for (const T of [...W.traces.values()]) W.traces.delete(T.id); let g = null; for (let x = -600; x < 600 && !g; x += 23) for (let z = -600; z < 600 && !g; z += 29) { let ok = true; for (let i = 0; i < 60 && ok; i += 3) for (let j = 0; j < 40 && ok; j += 10) { const c = sim.world.groundCell(x + i, z + j); ok = W._open(c) && !sim.world.surface[c]; } if (ok) g = { x, z }; } teleport(sim, A, g.x, g.z); let n = 0; for (let k = 0; k < 40; k++) { A.speed = 3; A.x = g.x + k * .9; W.step(A, 'boot'); } n = prints(sim, 'boot').length; assert.ok(n > 5 && n <= 9, `${n}`);
  for (let k = 0; k < 900; k++) W._print('deer', g.x + (k % 30) * 2, g.z + (k / 30 | 0) * 2, 0); assert.ok(prints(sim).length <= 180); run(sim, 1); const m = sent(sim, 'trace', q => q.kind === 'track')[0]; assert.ok(m); assert.equal(m.left, undefined); assert.equal(W.interact(A, m.id), 'Nothing there');
});
test('raw meat by a fire is cooked and smelt; away from one it is eaten raw', () => {
  const sim = makeSim(), A = spawn(sim, 'Ann'); A.connected = true; sim.wild.groups.length = sim.wild.flocks.length = 0; give(A, ['raw_meat', 3]); const i = A.inv.findIndex(s => s && s[0] === 'raw_meat'); A.food = 40; A.water = 50; assert.equal(sim.players.use(A, i), null); run(sim, 3.3); assert.ok(A.food > 49 && A.food < 51, `${A.food}`); assert.ok(A.water < 39); assert.equal(count(A.inv, 'raw_meat'), 2);
  sim.structs.create('campfire', Math.floor(A.x + 2 + HALF), Math.floor(A.z + HALF), undefined, 0, A.id, { done: 1 }); const food = A.food; sim.players.use(A, i); run(sim, 3.3); assert.equal(count(A.inv, 'cooked_meat'), 1); assert.equal(count(A.inv, 'raw_meat'), 1); assert.ok(A.food <= food); assert.ok(sent(sim, 'sound', m => m.k === 'sizzle').length);
  const S = sim.wild.smells[0]; assert.ok(S); assert.equal(sim.wild._meal({ kind: 'fox', x: S.x + 40, z: S.z }, 55), S); assert.equal(sim.wild._meal({ kind: 'rat', x: S.x + 40, z: S.z }, 55), null); teleport(sim, A, A.x, A.z);
});
