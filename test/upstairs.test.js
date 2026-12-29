// A way out from upstairs: going over an edge crouched is hanging by your hands first, so it hurts less and is quieter.
import { test } from 'node:test'; import assert from 'node:assert/strict';
import { makeSim, run, spawn, teleport, flat } from '../server/game/testkit.mjs';
const F = flat(makeSim(), 100, 535, 9);
const drop = (height, crouch) => {
  const sim = makeSim(), p = spawn(sim, 'Up'); teleport(sim, p, F.wx, F.wz); const g = p.y; p.crouch = crouch; p.gy = g; sim.players._ground(p, g + height);
  assert.ok(p.fall); const hp = p.hp; run(sim, 3); assert.ok(!p.fall); assert.ok(Math.abs(p.y - g) < .1); return hp - p.hp;
};
test('from the third storey, hanging first hurts far less than jumping', () => {
  const jumped = drop(6.4, false), hung = drop(6.4, true);
  assert.ok(jumped > 35, `jumped ${jumped}`); assert.ok(hung > 0 && hung < 25, `hung ${hung}`);
});
test('from the second storey neither hurts', () => { assert.equal(drop(3.2, false), 0); assert.equal(drop(3.2, true), 0); });
