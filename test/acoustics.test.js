// How sound gets through buildings (shared/acoustics.js) and what that does to hearing.
import { parse } from '../server/game/validate.js';
import { test } from 'node:test'; import assert from 'node:assert/strict';
import { World } from '../shared/world.js'; import { EDGE, HALF, DX, DZ, NF } from '../shared/constants.js';
import { weatherAt, weatherHearing } from '../shared/weather.js'; import { soundAt, BOOMING } from '../shared/acoustics.js'; import { NOISE } from '../shared/noise.js';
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

test('a sound that lost its high notes on the way is harder to place', () => {
  const w = new World(1337), h = new Horde(w, { seed: 1, place: [{ x: 0, z: 0 }] }); h.rng.next = () => 0.5;
  const o = { x: 40, y: h.y[0], z: 0, node: h.node[0], relay: false, slot: -1, gen: 0, kind: 'melee', src: -1, r: 60, heat: 1, hop: 0 };
  h._heard(0, o, 0.8, 1); const sharp = h.spread[0]; h.mode[0] = 0; h._heard(0, o, 0.8, 0.2); assert.ok(h.spread[0] > sharp + 3, `${sharp} -> ${h.spread[0]}`);
});
test('a machine that keeps running stops being news', () => {
  const w = new World(1337), place = Array.from({ length: 120 }, (_, i) => ({ x: 30 * Math.cos(i / 120 * 6.283), z: 30 * Math.sin(i / 120 * 6.283), type: 0 }));
  const woke = forget => { const h = new Horde(w, { seed: 2, place }), s = new Set(); for (let t = 0; t < 12; t++) { if (forget) h.droneT.fill(-99); h.noise(0, h.y[0] + 1, 0, 34, { kind: 'generator', node: w.groundCell(0, 0) }); for (let k = 0; k < 70; k++) { h.tick(0.05, t * 3.5 + k / 20, []); for (let j = 0; j < h.actN; j++) if (h.mode[h.act[j]]) s.add(h.act[j]); } } return s.size; };
  const fresh = woke(true), used = woke(false); console.log(`generator: ${fresh} woke if every time were the first, ${used} with habituation`); assert.ok(used > 0 && used < fresh * 0.95, `${used} of ${fresh}`);
});

test('walls you build muffle a noise in the open; a shot goes over them', () => {
  const w = new World(1337), c = w.groundCell(-700, -33), x = w.worldX(c), z = w.worldZ(c), y = w.heightAt(x, z);
  const hear = (r, kind) => soundAt(w, x, y + 1, z, c, r, r, kind)(x + 12, w.heightAt(x + 12, z), z, w.groundCell(x + 12, z));
  const open = hear(45, 'chop').T;
  w.setEdge(w.groundCell(x + 3, z), 1, EDGE.STRUCT); const one = hear(45, 'chop').T;
  w.setEdge(w.groundCell(x + 6, z), 1, EDGE.STRUCT); const two = hear(45, 'chop').T;
  w.setEdge(w.groundCell(x + 8, z), 1, EDGE.STRUCT); const three = hear(45, 'chop').T;
  assert.ok(open > 0.999 && one < 0.6 && two < one && three === two, `${open} ${one} ${two} ${three}`);
  assert.ok(hear(150, 'pistol').T > 0.999);
});

test('rain and wind drown the edge of a noise, less indoors and less for a din', () => {
  assert.equal(weatherHearing(0, 0.25, false, 17), 1);
  assert.ok(weatherHearing(1, 1, false, 17) < 0.55 && weatherHearing(1, 1, true, 17) > 0.8 && weatherHearing(1, 1, false, 150) > 0.7);
  const seen = new Set(); for (let h = 0; h < 24 * 40; h += 1.5) { const w = weatherAt(1337, h / 24 | 0, h % 24); assert.ok(w.rain >= 0 && w.rain <= 1 && w.wind >= 0 && w.wind <= 1); seen.add(w.rain.toFixed(2)); }
  assert.ok(seen.has('0.00') && seen.has('0.65') && seen.has('1.00'));
  const woke = (rain, wind) => { const w = new World(1337), place = Array.from({ length: 120 }, (_, i) => ({ x: -700 + 30 * Math.cos(i / 19.1), z: -33 + 30 * Math.sin(i / 19.1), type: 0 })), h = new Horde(w, { seed: 2, place }), s = new Set(); h.setWeather(rain, wind); h.noise(-700, w.heightAt(-700, -33) + 1, -33, 34, { kind: 'chop', node: w.groundCell(-700, -33) }); for (let k = 0; k < 40; k++) { h.tick(0.05, k / 20, []); for (let j = 0; j < h.actN; j++) if (h.mode[h.act[j]]) s.add(h.act[j]); } return s.size; };
  const dry = woke(0, 0.25), storm = woke(1, 1); assert.ok(storm < dry * 0.7, `${storm} of ${dry}`);
});

test('the hearing view notes what each zombie near you heard and what came of it, and nothing when nobody watches', () => {
  const w = new World(1337), place = [6, 14, 24, 33].map(d => ({ x: -700 + d, z: -33, type: 0 })), h = new Horde(w, { seed: 2, place }), node = w.groundCell(-700, -33), y = w.heightAt(-700, -33) + 1;
  h.noise(-700, y, -33, 27, { kind: 'chop', node }); assert.equal(h.takeNotes().length, 0);
  h.setWatch([{ x: -700, z: -33 }]); h.noise(-700, y, -33, 27, { kind: 'chop', node }); for (let k = 0; k < 8; k++) h.tick(0.05, k / 20, []);
  const notes = h.takeNotes(); assert.ok(notes.length >= 2, JSON.stringify(notes));
  const near = notes.find(n => n.z[0] < -690), far = notes.find(n => n.z[0] > -680); assert.ok(near && ['woke', 'turned', 'ignored', 'heard', 'turned to it'].includes(near.out), JSON.stringify(near)); assert.ok(near.len < near.er && near.T > 0.9 && near.k === 'chop');
  if (far) assert.ok(['faint', 'ignored', 'turned', 'woke'].includes(far.out), far.out);
  h.setWatch(null); h.noise(-700, y, -33, 27, { kind: 'chop', node }); assert.equal(h.takeNotes().length, 0);
});
test('only the server\'s own computer may ask for the hearing view', () => {
  assert.equal(parse(JSON.stringify({ t: 'hearing', on: 1 })).msg.on, 1); assert.ok(parse(JSON.stringify({ t: 'hearing' })).err);
});

test('noise climbs a stairwell better than it goes through a floor', () => {
  const w = new World(1337); let found = null;
  for (const B of w.buildings) {
    for (let z = 1; z < B.d - 1 && !found; z++) for (let x = 1; x < B.w - 1 && !found; x++) {
      const up = w.bnode(B, 1, x, z); if (B.floors < 2 || !(w.flags[up] & NF.HOLE)) continue;
      const under = w.bnode(B, 0, x, z); for (let fx = 1; fx < B.w - 1 && !found; fx++) { const solid = w.bnode(B, 0, fx, z); if (Math.abs(fx - x) >= 4 && !(w.flags[w.bnode(B, 1, fx, z)] & NF.HOLE)) found = { B, under, up, solid, above: w.bnode(B, 1, fx, z) }; }
    }
    if (found) break;
  }
  assert.ok(found, 'a building with stairs');
  const hear = (from, to) => soundAt(w, w.worldX(from), found.B.baseY + 1.2, w.worldZ(from), from, 27, 60, 'chop')(w.worldX(to), found.B.baseY + 3.2 + 1.2, w.worldZ(to), to);
  const stairs = hear(found.under, found.up), slab = hear(found.solid, found.above);
  assert.ok(stairs && stairs.T > 0.85, `${stairs?.T}`); assert.ok(!slab || slab.T < stairs.T, `${slab?.T} against ${stairs.T}`);
});
