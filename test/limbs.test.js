// Where a zombie is hit matters: legs drop it, arms come off, brutes shrug it off.
import { test } from 'node:test'; import assert from 'node:assert/strict';
import { makeSim, run, flat } from '../server/game/testkit.mjs'; import { Horde } from '../server/sim/horde.js'; import { ZT, ZS, ZMAIM, HALF } from '../shared/constants.js';
const F = flat(makeSim(), 100, 535, 9);
const one = type => new Horde(makeSim().world, { place: [{ x: F.wx, z: F.wz, type }] });
/** fire along +z at height y over its feet, x metres to its side */
const shot = (h, y, x = 0) => h.hitscan(h.x[0] + x, h.y[0] + y, h.z[0] - 6, 0, 0, 1, 20);

test('a shot is told apart by where it lands', () => {
  const h = one(ZT.WALKER); h.yaw[0] = Math.PI; // facing the gun
  assert.equal(shot(h, 0.45).part, 'legs'); assert.equal(shot(h, 1.0).part, 'body'); assert.equal(shot(h, 1.6).head, true);
  assert.equal(shot(h, 1.1, 0.21).part.slice(0, 3), 'arm'); assert.notEqual(shot(h, 1.1, 0.21).part, shot(h, 1.1, -0.21).part);
});
test('enough to the legs and it crawls on', () => {
  const h = one(ZT.WALKER); h.damage(0, 30, { part: 'legs' }); assert.equal(h.type[0], ZT.WALKER); assert.equal(h.state[0], ZS.GETUP, 'knocked off its feet');
  h.damage(0, 30, { part: 'legs' }); assert.equal(h.type[0], ZT.CRAWLER); assert.ok(h.hp[0] > 0 && h.hp[0] <= 60);
});
test('arms come off and stay off through a save', () => {
  const h = one(ZT.WALKER); h.damage(0, 24, { part: 'armL' }); assert.equal(h.maim[0], 0); h.damage(0, 24, { part: 'armL' }); assert.equal(h.maim[0], ZMAIM.ARM_L); assert.ok(h.flags[0] & ZMAIM.ARM_L);
  const back = Horde.restore(h.world, h.serialize()); assert.equal(back.maim[0], ZMAIM.ARM_L); assert.equal(back.type[0], ZT.WALKER);
});
test('a brute keeps its legs and its feet', () => {
  const h = one(ZT.BRUTE); assert.equal(h.hp[0], 260); h.damage(0, 50, { part: 'legs' }); h.damage(0, 50, { part: 'armR' }); assert.equal(h.type[0], ZT.BRUTE); assert.equal(h.maim[0], 0); assert.notEqual(h.state[0], ZS.GETUP);
});
