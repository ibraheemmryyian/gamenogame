// The rules only the Unreal client asks for (server/game/unrealfeel.js), and that the web game is left alone.
import { test } from 'node:test'; import assert from 'node:assert/strict';
import { makeSim, run, spawn, teleport, give, flat } from '../server/game/testkit.mjs'; import { eyeY, SHELLS } from '../server/game/combat.js';
import { parse } from '../server/game/validate.js';
import { EDGE, NF, DX, DZ, N } from '../shared/constants.js';

const sim = makeSim(), F = flat(sim, 100, 535, 8), P = spawn(sim, 'Cal'), w = sim.world;
const here = () => teleport(sim, P, F.wx, F.wz);
const hold = (id, meta) => { P.inv.fill(null); give(P, [id, 1, meta]); P.slot = P.inv.findIndex(s => s?.[0] === id); P.nextFire = 0; P.nextSwing = 0; P.reload = null; P.busy = null; P.hp = 100; P.stamina = 100; P.aim = true; P.speed = 0; return P.inv[P.slot]; };
const zombie = (x, z) => { const i = sim.horde.put(x, z, 3); sim.horde.hp[i] = 1000; return i; };
const clear = () => { sim.horde.state.fill(9); sim.sent.length = 0; };
const marks = () => sim.sent.filter(m => m.t === 'hitmark' && m.to === P.id);
const shoot = (d, v) => { P.nextFire = 0; const o = [P.x, eyeY(P) - .3, P.z]; sim.combat.fire(P, { o, d, seed: 1, v }); };

test('the new fields pass the message check and are dropped when absent', () => {
  assert.equal(parse(JSON.stringify({ t: 'fire', o: [0, 0, 0], d: [0, 0, 1], v: 2 })).msg.v, 2);
  assert.equal(parse(JSON.stringify({ t: 'reload' })).msg.v, undefined);
  assert.equal(parse(JSON.stringify({ t: 'melee', yaw: 0, shove: true })).msg.shove, true);
  assert.equal(parse(JSON.stringify({ t: 'state', x: 0, y: 0, z: 0, yaw: 0, pitch: 0, mv: 0, block: true })).msg.block, true);
});

test('a rifle fed by hand takes one round at a time, and a shot stops it', () => {
  here(); clear(); const it = hold('rifle', { mag: 0 }); give(P, ['ammo_762', 10]);
  sim.combat.reload(P, true); run(sim, SHELLS.rifle.start + SHELLS.rifle.each + .08); assert.equal(it[2].mag, 1);
  run(sim, SHELLS.rifle.each); assert.equal(it[2].mag, 2); assert.ok(P.reload, 'still loading');
  shoot([0, 0, 1], 2); assert.equal(P.reload, null); assert.equal(it[2].mag, 1);
  sim.combat.reload(P, true); run(sim, 6); assert.equal(it[2].mag, 5); assert.equal(P.reload, null);
});
test('the web client still loads the whole magazine at once', () => {
  here(); clear(); const it = hold('rifle', { mag: 0 }); give(P, ['ammo_762', 10]);
  sim.combat.reload(P); run(sim, 1.5); assert.equal(it[2].mag, 0); run(sim, 2); assert.equal(it[2].mag, 5);
});

test('a rifle round goes through one body into the next, and only for the Unreal client', () => {
  for (const [v, both] of [[undefined, false], [2, true]]) {
    here(); clear(); hold('rifle', { mag: 5 }); const a = zombie(P.x, P.z + 4), b = zombie(P.x, P.z + 6); run(sim, .1);
    shoot([0, 0, 1], v); assert.ok(sim.horde.hp[a] < 1000, 'the near one is hit'); assert.equal(sim.horde.hp[b] < 1000, both);
    if (both) assert.ok(1000 - sim.horde.hp[b] < 1000 - sim.horde.hp[a], 'the far one takes less');
  }
});
test('the hit marker says where the round landed, for the Unreal client', () => {
  for (const v of [undefined, 2]) {
    here(); clear(); hold('pistol', { mag: 15 }); zombie(P.x, P.z + 5); run(sim, .1); shoot([0, 0, 1], v);
    const m = marks(); assert.equal(m.length, 1); assert.equal(m[0].zone, v ? 'body' : undefined); if (v) assert.equal(m[0].p.length, 3);
  }
});

// a wall inside a house: two rooms with brick between them
const inner = () => { for (const b of w.buildings) for (let z = 0; z < b.d; z++) for (let x = 0; x < b.w; x++) { const n = w.bnode(b, 0, x, z); if (w.flags[n] & (NF.BLOCKED | NF.RAMP)) continue; for (let d = 0; d < 4; d++) { const m = w.neighbor(n, d); if (m >= 0 && w.edge(n, d) === EDGE.WALL && w.bOf[m] === w.bOf[n] && !(w.flags[m] & (NF.BLOCKED | NF.RAMP))) return { n, m, d, b }; } } };
test('a rifle shoots through a wall inside a house; a pistol and the web client do not', () => {
  const s = inner(); assert.ok(s, 'the map has inner walls');
  const x = w.worldX(s.n), z = w.worldZ(s.n), y = w.nodeY(s.n, x, z);
  for (const [gun, v, through] of [['rifle', 2, true], ['rifle', undefined, false], ['pistol', 2, false]]) {
    clear(); hold(gun, { mag: 5 }); P.node = s.n; P.x = x; P.z = z; P.y = y; P.hist = [];
    const i = sim.horde.put(w.worldX(s.m), w.worldZ(s.m), 3); sim.horde.y[i] = y; sim.horde.hp[i] = 1000;
    shoot([DX[s.d], 0, DZ[s.d]], v); assert.equal(sim.horde.hp[i] < 1000, through, `${gun} v=${v}`);
  }
});

test('a guard takes most of a blow from in front and none from behind', () => {
  here(); clear(); hold('knife'); P.block = true; P.yaw = 0; P.bleed = 0;
  sim.combat.hurt(P, 20, { kind: 'melee', dx: 0, dz: -1 }); assert.ok(P.hp > 90, `from in front: ${P.hp}`); assert.ok(P.stamina < 100); assert.ok(sim.sent.some(m => m.t === 'blocked'));
  P.hp = 100; sim.combat.hurt(P, 20, { kind: 'melee', dx: 0, dz: 1 }); assert.equal(P.hp, 80, 'from behind');
  P.hp = 100; sim.combat.hurt(P, 20, { kind: 'bullet', dx: 0, dz: -1 }); assert.equal(P.hp, 80, 'nobody parries a bullet');
  P.hp = 100; P.stamina = 1; sim.combat.hurt(P, 20, { kind: 'melee', dx: 0, dz: -1 }); assert.equal(P.hp, 80, 'spent arms');
  P.block = false;
});
test('only bare hands and hand weapons can guard', () => {
  here(); hold('pistol', { mag: 15 }); sim.players.state(P, { x: P.x, y: P.y, z: P.z, yaw: 0, pitch: 0, mv: 0, block: true }); assert.equal(P.block, false);
  hold('bat'); sim.players.state(P, { x: P.x, y: P.y, z: P.z, yaw: 0, pitch: 0, mv: 0, block: true }); assert.equal(P.block, true);
  sim.players.state(P, { x: P.x, y: P.y, z: P.z, yaw: 0, pitch: 0, mv: 0 }); assert.equal(P.block, false);
});

test('a shove buys room and barely hurts', () => {
  here(); clear(); hold('bat'); const near = zombie(P.x, P.z + 1.2), behind = zombie(P.x, P.z - 1.2); run(sim, .1);
  sim.combat.shove(P, 0); assert.ok(sim.horde.hp[near] >= 990 && sim.horde.hp[near] < 1000); assert.equal(sim.horde.hp[behind], 1000);
  assert.ok(P.stamina < 100); assert.equal(marks().length, 1);
});

test('tired arms swing weakly and slowly for the Unreal client; the web client is refused as before', () => {
  here(); clear(); hold('machete'); const z = zombie(P.x, P.z + 1.3); run(sim, .1);
  P.stamina = 0; assert.equal(sim.combat.melee(P, 0, 0), 'Too tired'); assert.equal(sim.horde.hp[z], 1000);
  const now = sim.clock(); assert.equal(sim.combat.melee(P, 0, 0, 1, true), null); const lost = 1000 - sim.horde.hp[z];
  assert.ok(lost > 0 && lost < 48 * 1.8 * .7, `weak: ${lost}`); assert.ok(P.nextSwing - now > .65, 'slower');
});
