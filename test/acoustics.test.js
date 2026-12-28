// How sound gets through buildings (shared/acoustics.js) and what that does to hearing.
import { test } from 'node:test'; import assert from 'node:assert/strict';
import { World } from '../shared/world.js'; import { EDGE, HALF, DX, DZ } from '../shared/constants.js';
import { soundAt, BOOMING } from '../shared/acoustics.js'; import { NOISE } from '../shared/noise.js';
import { makeSim, spawn } from '../server/game/testkit.mjs'; import { Horde } from '../server/sim/horde.js';

const w = new World(1337), at = n => [w.worldX(n), w.nodeY(n, w.worldX(n), w.worldZ(n)) + 1, w.worldZ(n)];
const house = w.buildings.find(b => b.type === 'house'), tower = w.buildings.find(b => b.type === 'tower');
/** two neighbouring ground-floor cells of a house with a wall or door between them: [a, b, dir] */
const across = kind => { for (const b of w.buildings) for (let z = 0; z < b.d; z++) for (let x = 0; x < b.w; x++) { const n = w.bnode(b, 0, x, z); for (let d = 0; d < 4; d++) { const nx = x + DX[d], nz = z + DZ[d]; if (nx >= 0 && nz >= 0 && nx < b.w && nz < b.d && w.edges[n * 4 + d] === kind) return [n, w.bnode(b, 0, nx, nz), d]; } } };
const reach = (from, to, r) => { const got = soundAt(w, ...at(from), from, r)(...at(to), to); return got ? 1 - got.len / (r * got.T) : 0; };

test('in the open a sound is a plain radius', () => {
  const a = w.groundCell(-700, -33), b = w.groundCell(-690, -33), got = soundAt(w, ...at(a), a, 17)(...at(b), b);
  assert.equal(got.T, 1); assert.ok(Math.abs(got.len - Math.hypot(...at(a).map((v, i) => v - at(b)[i]))) < 1e-9);
});
test('a wall costs more than an open way, and opening the door lets the sound through', () => {
  const [a, b, d] = across(EDGE.WALL), shut = reach(a, b, 17); w.setEdge(a, d, EDGE.DOOR); const door = reach(a, b, 17); w.setEdge(a, d, EDGE.DOOR_OPEN); const open = reach(a, b, 17); w.setEdge(a, d, EDGE.WALL);
  assert.ok(open > door && door >= shut, `${open} ${door} ${shut}`); assert.ok(open > 0.85, String(open));
});
test('floors muffle: a small noise stays on its storey, a shot goes through the building', () => {
  const n = w.bnode(tower, 1, 3, 3), up = w.bnode(tower, 4, 3, 3);
  assert.equal(reach(n, up, 17), 0); assert.ok(reach(n, up, NOISE.pistol) > 0.8); assert.ok(NOISE.pistol >= BOOMING);
});
test('it gets out of a building by the ways out, and into one the same way, both ways alike', () => {
  const n = w.bnode(house, 0, 1, 1), out = w.groundCell(w.worldX(n), house.z - HALF - 3), a = reach(n, out, 30), b = reach(out, n, 30);
  assert.ok(a > 0 && b > 0, `${a} ${b}`); assert.ok(Math.abs(a - b) < 0.25, `${a} against ${b}`);
});
test('a generator roaring beside them drowns out small noises for a moment, not shots', () => {
  const h = new Horde(w, { seed: 1, place: [{ x: -700, z: -33 }] }); assert.equal(h._masked(-700, -33, 14), 1);
  h.noise(-702, w.heightAt(-702, -33) + 1, -33, NOISE.generator, { kind: 'generator' });
  assert.ok(h._masked(-700, -33, 14) < 1); assert.equal(h._masked(-700, -33, NOISE.pistol), 1); assert.equal(h._masked(-600, -33, 14), 1, 'out of its din');
  for (let i = 0; i < 100; i++) h.tick(0.05, 0, []); assert.equal(h._masked(-700, -33, 14), 1, 'gone quiet');
});
test('a door eased from a crouch makes no noise; opened standing it does', () => {
  const sim = makeSim(), p = spawn(sim, 'Ann'), W = sim.world; let n = -1, d = 0;
  for (const b of W.buildings) { for (let i = 0; i < b.w * b.d && n < 0; i++) { const c = W.bnode(b, 0, i % b.w, i / b.w | 0); for (let q = 0; q < 4; q++) if (W.edges[c * 4 + q] === EDGE.DOOR) { n = c; d = q; break; } } if (n >= 0) break; }
  const heard = crouch => { p.crouch = crouch; sim.horde.heard.length = 0; assert.ok(sim.loot.setDoor(n, d, W.edge(n, d) === EDGE.DOOR, p.id)); return sim.horde.heard.at(-1).r; };
  assert.equal(heard(true), 0); assert.equal(heard(true), 0); assert.equal(heard(false), NOISE.door);
});
test('jogging and sneaking are silent; wading and sprinting are not', () => {
  assert.equal(NOISE.walk, 0); assert.equal(NOISE.sneak, 0); assert.ok(NOISE.wade > 0 && NOISE.run > 0);
});
test('low notes come through a wall better than high ones, and arrive dull', () => {
  const [a, b] = across(EDGE.WALL), at2 = k => soundAt(w, ...at(a), a, 17, 17, k)(...at(b), b), thud = at2('body_fall'), tT = thud.T, tc = thud.clear, glass = at2('glass'); assert.ok(tT > glass.T * 1.3, `${tT} ${glass.T}`); assert.ok(tc < 1 && glass.clear < 1);
});
test('a building in the street casts a sound shadow: longer way round, much weaker, the high notes most', () => {
  const b = w.buildings.find(q => q.type === 'tower'), z = b.z - HALF + b.d / 2, west = w.groundCell(b.x - HALF - 5, z), east = w.groundCell(b.x - HALF + b.w + 5, z), y = w.heightAt(b.x - HALF - 5, z) + 1;
  const got = soundAt(w, w.worldX(west), y, w.worldZ(west), west, 45, 45, 'scream')(w.worldX(east), y, w.worldZ(east), east);
  assert.ok(got.len > b.w + 10 + 5, 'round the corner: ' + got.len); assert.ok(got.T < 0.3, 'weaker: ' + got.T); assert.ok(got.clear < 0.8, 'duller: ' + got.clear);
  const south = w.groundCell(b.x - HALF - 5, z + 8), open = soundAt(w, w.worldX(west), y, w.worldZ(west), west, 45, 45, 'scream')(w.worldX(south), y, w.worldZ(south), south); assert.equal(open.T > 0.999, true);
});
