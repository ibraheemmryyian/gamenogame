// a gap too wide for one door takes two leaves that open and close together
import test from 'node:test';
import assert from 'node:assert/strict';
import { makeSim, spawn, teleport, flat } from '../server/game/testkit.mjs';
import { R } from '../shared/timber.js';

const F = flat(makeSim(), 100, 535, 9);
function gateway(sim, gap) {
  let g = -1e9; for (let i = -4; i <= 4; i++) for (let j = -2; j <= 2; j++) g = Math.max(g, sim.world.heightAt(F.wx + i, F.wz + j));
  const post = dx => sim.timber._add({ k: 'log', q: 4, a: [F.wx + dx, g - .4, F.wz], b: [F.wx + dx, g + 2.8, F.wz] });
  post(-gap / 2 - R); post(gap / 2 + R);
  return { g, leaves: sim.timber.T.openings([F.wx, g + 1, F.wz]) };
}

test('posts far apart offer two leaves, hinged on the posts and meeting in the middle', () => {
  const sim = makeSim(), { leaves } = gateway(sim, 3.4);
  assert.equal(leaves.length, 2);
  for (const l of leaves) assert.ok(Math.abs(Math.hypot(l.b[0] - l.a[0], l.b[2] - l.a[2]) - 1.7) < .05);
  assert.ok(Math.abs(leaves[0].b[0] - leaves[1].b[0]) < .01);
  assert.ok(Math.abs(leaves[0].a[0] - leaves[1].a[0]) > 3.3);
});

test('posts a door apart still offer one door, and too far apart offer none', () => {
  assert.equal(gateway(makeSim(), 1.6).leaves.length, 1);
  assert.equal(gateway(makeSim(), 5.5).leaves.length, 0);
});

test('opening one leaf opens both, and someone standing in either stops both shutting', () => {
  const sim = makeSim(), { leaves, g } = gateway(sim, 3.4), p = spawn(sim, 'Ann');
  const [a, b] = leaves.map(l => sim.timber._add({ ...l, open: false, own: p.id }));
  teleport(sim, p, F.wx, F.wz - 1.5);
  assert.equal(sim.timber.door(p, a.id), null);
  assert.deepEqual([a.open, b.open], [true, true]);
  teleport(sim, p, b.a[0] - .8, F.wz);
  assert.match(sim.timber.door(p, a.id), /in the doorway/);
  assert.deepEqual([a.open, b.open], [true, true]);
  teleport(sim, p, F.wx, F.wz - 1.5);
  assert.equal(sim.timber.door(p, b.id), null);
  assert.deepEqual([a.open, b.open], [false, false]);
});
