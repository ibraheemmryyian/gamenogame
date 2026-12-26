// Hit confirmation, aimed blows and fair melee for players whose screen shows the world a moment late; the first-person camera.
import { test } from 'node:test'; import assert from 'node:assert/strict';
import { makeSim, run, spawn, teleport, give, flat } from '../server/game/testkit.mjs'; import { REWIND, eyeY } from '../server/game/combat.js';
import { World } from '../shared/world.js'; import { EDGE, NF, N, DX, DZ } from '../shared/constants.js';
import { Player } from '../client/src/player.js'; import { WorldSync } from '../client/src/build.js';

const sim = makeSim(), F = flat(sim, 100, 535, 8), P = spawn(sim, 'Cal');
const at = (dx, dz) => teleport(sim, P, F.wx + dx, F.wz + dz), marks = () => sim.sent.filter(m => m.t === 'hitmark' && m.to === P.id);
const knife = () => { P.inv.fill(null); give(P, ['machete', 1]); P.slot = P.inv.findIndex(s => s?.[0] === 'machete'); P.nextSwing = 0; P.stamina = 100; };
const awake = (x, z) => { const s = sim.horde.put(x, z, 0); sim.horde.state[s] = 3; return s; };

test('a shot that lands tells the shooter, and only the shooter', () => {
  at(0, 0); P.inv.fill(null); give(P, ['pistol', 1, { mag: 15 }]); P.slot = 0; P.nextFire = 0; P.aim = true; P.speed = 0; const z = awake(P.x, P.z + 6); run(sim, .3); sim.sent.length = 0;
  sim.combat.fire(P, { o: [P.x, eyeY(P), P.z], d: [0, 0, 1], seed: 3 }); const m = marks(); assert.equal(m.length, 1); assert.equal(m[0].melee, false); assert.ok(sim.horde.hp[z] < 100);
  sim.sent.length = 0; P.nextFire = 0; run(sim, .3); sim.combat.fire(P, { o: [P.x, eyeY(P), P.z], d: [1, 0, 0], seed: 3 }); assert.equal(marks().length, 0, 'a miss draws nothing'); sim.horde.state[z] = 9;
});
test('a blow aimed at the head finds it; one aimed at the belly does not', () => {
  at(0, 0); knife(); const z = awake(P.x, P.z + 1.4); run(sim, .1); const head = Math.atan2(sim.horde.y[z] + 1.55 - eyeY(P), 1.4); sim.sent.length = 0;
  sim.combat.melee(P, 0, head); let m = marks(); assert.equal(m.length, 1); assert.equal(m[0].melee, true); assert.equal(m[0].head || m[0].kill, true);
  if (sim.horde.state[z] !== 9) sim.horde.state[z] = 9; const y = awake(P.x, P.z + 1.4); run(sim, 1); P.nextSwing = 0; P.stamina = 100; sim.sent.length = 0; sim.combat.melee(P, 0, -.6); m = marks(); assert.equal(m.length, 1); assert.equal(m[0].head, false); sim.horde.state[y] = 9;
});
test('a player\'s swing lands on a zombie that their screen still shows in reach', () => {
  at(0, 0); knife(); const reach = 2 + .35, z = awake(P.x, P.z + reach + .45); (sim.horde.mz ||= [])[z] = 7; (sim.horde.mx ||= [])[z] = 0; sim.sent.length = 0; // it is backing off at 7 m/s: REWIND ago it stood inside the reach
  assert.ok(reach + .45 - 7 * REWIND < reach); sim.combat.melee(P, 0, 0); assert.equal(marks().length, 1, 'the swing connected'); sim.horde.state[z] = 9;
});

const world = new World(1337), sync = new WorldSync(world);
const exterior = kind => { for (const b of world.buildings) for (let z = 0; z < b.d; z++) for (let x = 0; x < b.w; x++) { const n = world.bnode(b, 0, x, z); if (world.flags[n] & (NF.BLOCKED | NF.RAMP)) continue; for (let d = 0; d < 4; d++) { const m = world.neighbor(n, d); if (world.edge(n, d) === kind && m >= 0 && m < N * N && world.bOf[m] < 0) return { n, d }; } } };
test('first person: the camera sits in the head, bobs with the steps and stays out of walls', () => {
  sync.reset(); const p = new Player(sync), { n, d } = exterior(EDGE.WALL), x = world.worldX(n) + DX[d] * .2, z = world.worldZ(n) + DZ[d] * .2; p.place(x, world.nodeY(n, x, z), z); p.view = 'first'; p.yaw = Math.atan2(DX[d], DZ[d]);
  for (let i = 0; i < 30; i++) { const c = p.camera(1 / 60); assert.equal(c.firstPerson, true); assert.ok(Math.hypot(c.x - p.x, c.z - p.z) < .2, 'within the head'); assert.equal(world.bOf[world.groundCell(c.x, c.z)], world.bOf[n], `camera through the wall at frame ${i}`); }
  const ys = []; for (let i = 0; i < 90; i++) { p.step(1 / 60, { mx: 1, mz: 0, sprint: false, stamina: 100 }); p.yaw = Math.atan2(DX[(d + 1) % 4], DZ[(d + 1) % 4]); ys.push(p.camera(1 / 60).y - p.y - p.eye); }
  p.view = 'third'; const t = p.camera(1 / 60); assert.equal(t.view, 'third');
  assert.ok(Math.max(...ys) - Math.min(...ys) > .005 || p.speed < .5, 'the head moves with the stride');
});
