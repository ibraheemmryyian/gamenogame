import { test } from 'node:test'; import assert from 'node:assert/strict';
import { World } from '../shared/world.js';
import { FLOOR_H } from '../shared/constants.js';

const w = new World(1337), towers = w.buildings.filter(b => b.type === 'tower' || b.type === 'highrise');

test('downtown: the blocks around the hospital are towers, with one landmark', () => {
  assert.ok(towers.filter(b => b.floors >= 10).length >= 20, 'at least 20 buildings of 10 storeys or more');
  assert.equal(Math.max(...towers.map(b => b.floors)), 36);
  assert.ok(towers.every(b => b.site === 'city'));
  const tallest = Math.max(...w.buildings.map(b => b.topY - b.baseY)); assert.ok(tallest > 36 * FLOOR_H - 1);
});

test('downtown: towers never touch each other or anything else', () => {
  for (const a of towers) for (const b of w.buildings) { if (a === b) continue;
    const gap = Math.max(b.x - (a.x + a.w), a.x - (b.x + b.w), b.z - (a.z + a.d), a.z - (b.z + b.d)); assert.ok(gap >= 2, `${a.type} ${a.id} and ${b.type} ${b.id} are ${gap} m apart`); }
});

test('downtown: every storey of a tower has a stair up and a stair down', () => {
  for (const b of towers) for (let f = 0; f < b.floors - 1; f++) {
    assert.ok(b.layout.links.some(l => l.f === f && l.f2 === f + 1), `${b.id} storey ${f} has no way up`);
    assert.ok(b.layout.links.some(l => l.f === f + 1 && l.f2 === f), `${b.id} storey ${f + 1} has no way down`);
  }
});

test('downtown: loot spots stay below the id range of dropped items (10000, server/game/loot.js)', () => {
  const spots = w.buildings.reduce((n, b) => n + b.layout.loot.length, 0); assert.ok(spots < 9000, `${spots} spots`);
});
