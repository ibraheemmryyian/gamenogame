// Weight: an ordinary cabin carries itself; an overloaded piece groans, then gives, and only what it held comes down.
import { test } from 'node:test'; import assert from 'node:assert/strict';
import { makeSim, run, flat } from '../server/game/testkit.mjs'; import { R, D, mass } from '../shared/timber.js'; import { weigh, CAP } from '../server/game/strain.js';
const F = flat(makeSim(), 100, 535, 9);
const L = (x, y, z, x2, y2, z2) => ({ k: 'log', q: 4, a: [x, y, z], b: [x2, y2, z2] });
const ground = sim => { let g = -1e9; for (let i = -2; i <= 2; i++) for (let j = -2; j <= 2; j++) g = Math.max(g, sim.world.heightAt(F.wx + i, F.wz + j)); return g; };
/** walls of notched logs, n courses high */
const ring = (sim, cx, cz, n) => { const h = 1.6, o = 1.4, g = ground(sim), out = []; for (let k = 0; k < n; k++) for (const [a, b, c, d, up] of [[-h, -o, h, -o, 0], [-h, o, h, o, 0], [-o, -h, -o, h, R], [o, -h, o, h, R]]) { const y = g + R - .03 + k * D + up; out.push(sim.timber._add(L(cx + a, y, cz + b, cx + c, y, cz + d))); } return out; };
/** two posts with a board across their heads */
const gallows = sim => { const g = ground(sim), post = x => sim.timber._add(L(x, g - .4, F.wz, x, g + 2.8, F.wz)); const a = post(F.wx - 1.4), b = post(F.wx + 1.4), board = sim.timber._add({ k: 'plank', q: 4, a: [F.wx - 1.6, g + 2.83, F.wz], b: [F.wx + 1.6, g + 2.83, F.wz], u: [0, 1, 0] }); return { a, b, board, top: g + 2.86 }; };
const stack = (sim, top, n) => { const out = []; for (let k = 0; k < n; k++) out.push(sim.timber._add({ k: 'log', q: 2, a: [F.wx - .8, top + R + k * D, F.wz], b: [F.wx + .8, top + R + k * D, F.wz] })); return out; };

test('a walled cabin, corners notched into each other, strains nothing', () => {
  const sim = makeSim(), r = ring(sim, F.wx, F.wz, 8); run(sim, 3); assert.equal(sim.timber.strain.size, 0); const carried = weigh(sim.timber.T.pieces, r.map(q => q.id)); assert.ok(carried.size >= r.length - 2, 'all of it is weighed');
  assert.ok(Math.max(...carried.values()) <= CAP.bedded * .5);
});
test('weight reaches the posts in full', () => {
  const sim = makeSim(), { a, b, board, top } = gallows(sim), s = stack(sim, top, 3); const carried = weigh(sim.timber.T.pieces, [a.id]);
  assert.equal(Math.round(carried.get(board)), s.reduce((n, q) => n + mass(q), 0)); assert.equal(Math.round(carried.get(a) + carried.get(b)), mass(board) + Math.round(carried.get(board)));
});
test('a board under too many logs groans, then breaks, and the posts stay standing', () => {
  const sim = makeSim(), { a, b, board, top } = gallows(sim), s = stack(sim, top, 20), all = sim.timber.wood(); run(sim, 1.5); assert.ok(sim.timber.strain.get(board.id) > 1, 'over its load'); assert.ok(sim.sent.some(m => m.t === 'timber' && m.stress?.some(e => e[0] === board.id)), 'everyone is told');
  assert.ok(sim.timber.T.pieces.has(board.id), 'a warning first'); run(sim, 30); assert.ok(!sim.timber.T.pieces.has(board.id), 'it gave way'); run(sim, 4); assert.ok(sim.timber.T.pieces.has(a.id) && sim.timber.T.pieces.has(b.id), 'the posts did not'); assert.ok(s.every(q => !sim.timber.T.pieces.has(q.id)), 'what it held came down'); assert.equal(sim.timber.wood(), all - mass(board), 'only the board is splinters'); assert.equal(sim.timber.strain.size, 0);
});
test('taking the weight off stops the damage, and iron straps let it hold twice as much', () => {
  const sim = makeSim(), { board, top } = gallows(sim), s = stack(sim, top, 17); run(sim, 3); const hurt = board.hp; assert.ok(sim.timber.strain.has(board.id)); for (const q of [...s].reverse().slice(0, 14)) sim.timber._take(q); run(sim, 3); assert.equal(sim.timber.strain.has(board.id), false); const after = board.hp; run(sim, 5); assert.equal(board.hp, after); assert.ok(after < hurt + 1);
  const two = makeSim(), g = gallows(two); g.board.rf = 1; g.board.hp *= 2; stack(two, g.top, 20); run(two, 3); assert.equal((two.timber.strain.get(g.board.id) || 0) < 1, true);
});
test('a big base weighs quickly', () => {
  const sim = makeSim(); for (let i = -4; i <= 4; i++) for (let j = -4; j <= 4; j++) ring(sim, F.wx + i * 3.6, F.wz + j * 3.6, 6); const ids = [...sim.timber.T.pieces.keys()]; assert.ok(ids.length > 1800, `${ids.length}`);
  const t = performance.now(); for (let i = 0; i < 10; i++) weigh(sim.timber.T.pieces, ids); const each = (performance.now() - t) / 10; assert.ok(each < 60, `${each.toFixed(1)} ms for ${ids.length} pieces`);
});
