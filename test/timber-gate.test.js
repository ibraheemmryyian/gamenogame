// a gap too wide for one door takes two leaves that open and close together
import test from 'node:test';
import assert from 'node:assert/strict';
import { makeSim, run, spawn, teleport, flat, give } from '../server/game/testkit.mjs';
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

test('a door takes iron like any other piece: twice the beating, once', () => {
  const sim = makeSim(), { leaves } = gateway(sim, 1.6), p = spawn(sim, 'Ann'), door = sim.timber._add({ ...leaves[0], open: false, own: p.id });
  door.hp = 460; give(p, ['hammer', 1], ['scrap', 2], ['nails', 8]); p.slot = p.inv.findIndex(s => s?.[0] === 'hammer'); teleport(sim, p, F.wx, F.wz - 1.2);
  assert.equal(sim.timber.brace(p, door.id), null); assert.equal(door.hp, 920);
  run(sim, 1); assert.match(sim.timber.brace(p, door.id), /already/);
});

test('a hung door keys the cut ends beside it: losing the bottom one does not bring the doorway down', () => {
  const sim = makeSim(); let g = -1e9; for (let a = -2; a <= 2; a++) for (let b = -2; b <= 2; b++) g = Math.max(g, sim.world.heightAt(F.wx + a, F.wz + b));
  const add = (a, b, y, q) => sim.timber._add({ k: 'log', q, a: [F.wx + a[0], y, F.wz + a[1]], b: [F.wx + b[0], y, F.wz + b[1]] });
  // a cabin with a doorway already cut in the front wall: two short ends a course, each held only by its corner
  const stubs = [];
  for (let k = 0; k < 6; k++) {
    const y = g + R - .03 + k * .35;
    for (const x of [-1.6, .8]) stubs.push(add([x, -1.4], [x + .8, -1.4], y, 1));
    add([-1.6, 1.4], [1.6, 1.4], y, 4); add([-1.4, -1.6], [-1.4, 1.6], y + R, 4); add([1.4, -1.6], [1.4, 1.6], y + R, 4);
  }
  const whole = JSON.parse(JSON.stringify(sim.serialize()));
  const without = hung => {
    const s = makeSim({ data: whole }); if (hung) s.timber._add({ k: 'door', q: 4, a: [F.wx - .8, g + .03, F.wz - 1.4], b: [F.wx + .8, g + .03, F.wz - 1.4], h: 2.1, open: false });
    s.timber._shake(s.timber._take(s.timber.T.pieces.get(stubs[0].id)), 'break'); run(s, 8); return s.timber.stats.fell;
  };
  assert.ok(without(false) > 0, 'with nothing in the doorway the corner comes down');
  assert.equal(without(true), 0);
});
