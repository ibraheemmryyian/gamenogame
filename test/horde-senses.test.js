// What they notice, what they forget, and what a bullet hits.
import { test } from 'node:test'; import assert from 'node:assert/strict';
import { World } from '../shared/world.js'; import { N, HALF, GROWN, NF, ZS, ZT } from '../shared/constants.js'; import { NOISE } from '../shared/noise.js'; import { Horde } from '../server/sim/horde.js';
const w = new World(1337), S = w.sites.find(q => q.id === 'farm'), ox = S.x - HALF + 0.5, oz = S.z - HALF + 0.5; // open yard
for (let z = S.z - 40; z < S.z + 40; z++) for (let x = S.x - 40; x < S.x + 40; x++) { const n = z * N + x; if (w.bOf[n] < 0) w.flags[n] &= ~NF.BLOCKED; }
const act = (x, z, o = {}) => { const n = w.groundCell(x, z); return { id: 7, x, z, node: n, y: w.nodeY(n, x, z), hp: 100, crouch: false, speed: 0, alive: true, visible: true, light: 0, ...o }; };
const seen = (dz, o = {}, night = 0, yaw = Math.PI, secs = 6) => { let c = 0; for (let s = 1; s <= 12; s++) { const h = new Horde(w, { seed: s, place: [{ x: ox, z: oz }] }); h.setNight(night); for (let i = 0; i < secs * 20 && h.mode[0] === 0; i++) { h.x[0] = ox; h.z[0] = oz; h.hasGoal[0] = 0; h.goalT[0] = 1e6; h.yaw[0] = yaw; h.tick(0.05, 0, [act(ox, oz + dz, o)]); } if (h.mode[0]) c++; } return c; };

test('sight depends on distance, facing, crouch, night and light', () => {
  assert.ok(seen(-8) >= 11, 'plain view'); assert.equal(seen(-60), 0); assert.equal(seen(-8, {}, 0, 0), 0, 'behind its back'); assert.ok(seen(-1.5, {}, 0, 0) >= 11, 'close enough to touch');
  assert.ok(seen(-15) > seen(-15, { crouch: true }), 'crouching helps'); assert.equal(seen(-18, {}, 1), 0, 'dark'); assert.ok(seen(-18, { light: 1 }, 1) >= 10, 'a torch gives you away'); assert.equal(seen(-8, { visible: false }), 0);
});
test('sound arrives as a wave and faint sounds stir fewer, later', () => {
  const place = []; for (let i = 0; i < 60; i++) place.push({ x: ox - 20 + i % 10, z: oz + (i / 10 | 0) }, { x: ox + 26 + i % 5, z: oz - 12 + (i / 5 | 0) }); const h = new Horde(w, { seed: 3, place }), t = new Float32Array(h.count);
  h.noise(ox - 25, w.heightAt(ox - 25, oz) + 1, oz, 70, { kind: 'test' }); for (let i = 1; i < 60; i++) { h.tick(0.05, 0, []); for (let k = 0; k < h.count; k++) if (!t[k] && h.mode[k]) t[k] = i * 0.05; }
  let near = 0, far = 0, tn = 0, tf = 0; for (let k = 0; k < h.count; k++) if (t[k]) if (k % 2) { far++; tf += t[k]; } else { near++; tn += t[k]; } assert.ok(near > far * 1.5, `${near} ${far}`); assert.ok(tf / far > tn / near + 0.08, 'the wave reaches the far group later');
});
test('interest fades: they search, calm down and stay where they ended up', () => {
  const place = Array.from({ length: 40 }, (_, i) => ({ x: ox - 25 + i % 8, z: oz + (i / 8 | 0), type: i % 4 === 0 ? 1 : 0 })), h = new Horde(w, { seed: 3, place }), x0 = h.x.slice(); h.noise(ox + 20, w.heightAt(ox + 20, oz) + 1, oz, NOISE.pistol, { kind: 'pistol' });
  let peak = 0; for (let i = 0; i < 240 * 20; i++) { h.tick(0.05, 0, []); if (i % 20 === 0) peak = Math.max(peak, h.stats().awake); } assert.ok(peak > 25, 'peak ' + peak); assert.equal(h.stats().awake, 0); let moved = 0; for (let k = 0; k < h.count; k++) { assert.ok([ZS.WANDER, ZS.DORMANT].includes(h.state[k])); if (h.x[k] - x0[k] > 12) moved++; } assert.ok(moved > 20, 'migrated ' + moved);
});
test('they chase to where you were last seen, not to where you are', () => {
  const h = new Horde(w, { seed: 5, place: Array.from({ length: 10 }, (_, i) => ({ x: ox - 14, z: oz - 5 + i })) }), a = act(ox, oz); for (let k = 0; k < 10; k++) h.yaw[k] = Math.PI / 2; for (let i = 0; i < 30; i++) h.tick(0.05, 0, [a]); assert.ok(h.stats().awake > 0); const b = act(ox - 300, oz - 300); let at = 0;
  for (let i = 0; i < 300; i++) { h.tick(0.05, 0, [b]); let c = 0; for (let k = 0; k < 10; k++) if (Math.hypot(h.x[k] - ox, h.z[k] - oz) < 7) c++; at = Math.max(at, c); } assert.ok(at >= 3, 'reached the last known spot ' + at); for (let k = 0; k < 10; k++) assert.ok(Math.hypot(h.x[k] - ox, h.z[k] - oz) < 45);
});
test('hitscan: heads, bodies, crawlers, misses and the nearest of two', () => {
  const h = new Horde(w, { seed: 1, place: [{ x: ox, z: oz }, { x: ox, z: oz + 5 }, { x: ox + 10, z: oz, type: ZT.CRAWLER }] }), y = h.y[0]; h.yaw.fill(0); const zd = [0, 0, 1];
  let r = h.hitscan(ox, y + 1.62, oz - 10, ...zd, 50); assert.equal(r.id, 0); assert.ok(r.head); assert.ok(Math.abs(r.dist - 10) < 0.4); r = h.hitscan(ox, y + 1, oz - 10, ...zd, 50); assert.equal(r.id, 0); assert.ok(!r.head); assert.equal(h.hitscan(ox + 0.5, y + 1, oz - 10, ...zd, 50), null); assert.equal(h.hitscan(ox, y + 1, oz - 10, ...zd, 5), null);
  assert.equal(h.hitscan(ox + 10, y + 1.2, oz - 10, ...zd, 50), null, 'over the crawler'); r = h.hitscan(ox + 10, h.y[2] + 0.3, oz - 10, ...zd, 50); assert.equal(r.id, 2); r = h.hitscan(ox + 10, h.y[2] + 1.5, oz + 0.72, 0, -1, 0, 5); assert.ok(r.head, 'crawler head from above');
  assert.deepEqual(h.damage(0, 38, { from: 1 }), { killed: false }); h.tick(0.05, 0, []); assert.equal(h.state[0], ZS.STAGGER); assert.ok(h.damage(0, 90, { head: true }).killed); assert.equal(h.hitscan(ox, y + 1, oz - 10, ...zd, 50).id, 1); assert.deepEqual(h.damage(0, 90), { killed: false }); assert.equal(h.alive, 2);
});
test('echoes of their own noises are not heard twice', () => {
  const h = new Horde(w, { seed: 1, place: [{ x: ox, z: oz }, { x: ox + 4, z: oz }], on: (k, d) => { if (k === 'moan') h.noise(d.x, d.y, d.z, d.scream ? NOISE.scream : NOISE.moan, { kind: d.scream ? 'scream' : 'moan' }); } }); h.noise(ox + 3, h.y[0] + 1, oz + 3, NOISE.pistol, { kind: 'pistol' }); for (let i = 0; i < 200 * 20; i++) h.tick(0.05, 0, []); assert.equal(h.stats().awake, 0);
});
test('lure sends idle wanderers on a slow walk to a lasting noise', () => {
  const h = new Horde(w, { seed: 9 }), gx = 420 + GROWN - HALF, gz = 735 + GROWN - HALF, n = h.lure(gx, gz, { maxDist: 400, max: 40 }), who = []; for (let k = 0; k < h.count; k++) if (h.mode[k]) who.push(k); assert.ok(n > 10 && n <= 40, String(n)); assert.equal(who.length, n);
  const d = k => Math.hypot(h.x[k] - gx, h.z[k] - gz), best = who.map(d), far = best.filter(q => q > 60).length; assert.ok(far >= 5); for (let i = 0; i < 300 * 20; i++) { h.tick(0.05, 0, []); if (i % 20 === 0) who.forEach((k, q) => { best[q] = Math.min(best[q], d(k)); }); } assert.ok(best.filter(q => q < 20).length >= n * 0.85, best.map(q => q | 0).join()); assert.equal(h.alive, h.count);
});
