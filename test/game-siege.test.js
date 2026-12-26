// Nowhere is out of reach: whatever a player stands on or hides behind, the dead get to them or take it down.
import { test } from 'node:test'; import assert from 'node:assert/strict';
import { makeSim, run, spawn, teleport, flat, give } from '../server/game/testkit.mjs'; import { Horde } from '../server/sim/horde.js'; import { World } from '../shared/world.js'; import { N, HALF, NF, EDGE, ZS } from '../shared/constants.js'; import { BUILDABLES } from '../shared/buildables.js';
const F = flat(makeSim(), 100, 535, 9);
/** n of the dead in rings round x,z */
const ring = (x, z, n, r0 = 16) => { const w = new World(1337), out = []; for (let q = 0; out.length < n && q < 5000; q++) { const r = r0 + (q / 24 | 0) * 1.2, a = q % 24 / 24 * 6.283, X = x + Math.cos(a) * r, Z = z + Math.sin(a) * r, m = w.groundCell(X, Z); if (!(w.flags[m] & 1) && w.bOf[m] < 0) out.push({ x: X, z: Z, type: q % 5 === 0 ? 1 : 0 }); } assert.equal(out.length, n); return out; };
const world = place => makeSim({ Horde: class extends Horde { constructor(w, o) { super(w, { ...o, place }); } } });
const towerFor = (sim, p) => { const { s, err } = sim.structs.create('tower', F.x - 1, F.z - 1, undefined, 0, p.id, { done: 1 }); assert.ok(s, err); teleport(sim, p, F.wx, F.wz + 3); sim.structs.climb(p, s); assert.equal(p.perch, s.id); return s; };
/** seconds from the first blow to the fall */
const siege = (n, secs) => {
  const sim = world(ring(F.wx, F.wz, n)), p = spawn(sim, 'Ann'), s = towerFor(sim, p), full = s.hp; let first = 0, down = 0;
  for (let i = 0; i < secs * 20 && !down; i++) { if (i % 200 === 0) sim.noise(p.x, p.y + 1, p.z, 'pistol', { by: p.id }); sim.tick(.05); if (!first && s.hp < full) first = sim.time; if (!sim.structs.all.has(s.id)) down = sim.time; }
  return { sim, p, s, took: down ? down - first : Infinity, first, high: p.y - s.y };
};
test('a horde brings a watchtower down and its owner falls with it; a handful needs far longer', () => {
  const many = siege(60, 60), few = siege(6, 240); console.log(`tower: 60 took ${many.took.toFixed(1)} s, 6 took ${few.took.toFixed(1)} s`);
  assert.ok(many.took < 25, `horde ${many.took}`); assert.ok(few.took < 240, 'even a few get there in the end'); assert.ok(few.took > many.took * 4, `${few.took} against ${many.took}`);
  const { sim, p, s, high } = many; assert.equal(p.perch, 0); assert.ok(high > 3, 'starts the fall from the deck'); assert.ok(sim.sent.some(m => m.t === 'pos' && m.to === p.id && m.y > s.y + 3), 'the client is told'); p.connected = true; sim.sent.length = 0;
  run(sim, 1.5); assert.ok(p.y < s.y + 1.3, `landed at ${p.y - s.y}`); assert.ok(sim.sent.some(m => m.t === 'hurt' && !m.by && m.dmg >= 6 && !m.dx && !m.dz), 'the fall hurts'); run(sim, 12); assert.ok(p.hp < 80 || !p.alive, 'and then they are on you');
});
test('one straggler barely scratches a tower', () => { const one = siege(1, 60); assert.ok(one.took === Infinity); assert.ok(one.s.hp > BUILDABLES.tower.hp * .75, `hp ${one.s.hp}`); });
test('a tower lost while its owner is offline leaves them on the ground', () => { const sim = makeSim(), p = spawn(sim, 'Off'), s = towerFor(sim, p); sim.players.leave(p); sim.structs.remove(s); const q = sim.players.join('Off', p.token).p; assert.equal(q.perch, 0); assert.ok(Math.abs(q.y - sim.world.nodeY(q.node, q.x, q.z)) < .1); });
test('towers need open sky: no deck through a ceiling', () => { const sim = makeSim(), w = sim.world, b = w.buildings.find(q => q.type === 'warehouse'); let err; for (let x = 1; x < b.w - 3; x++) for (let z = 1; z < b.d - 3; z++) { const r = sim.structs.create('tower', b.x + x, b.z + z, undefined, 0, 1); assert.ok(r.err); if (/sky/.test(r.err)) err = r.err; } assert.ok(err); });
test('hanging in the air does not lift a player out of reach, an honest jump is left alone', () => {
  const sim = makeSim(), p = spawn(sim, 'Hop'); teleport(sim, p, F.wx, F.wz); const g = p.y, st = y => sim.players.state(p, { x: p.x, y, z: p.z, yaw: 0, pitch: 0, mv: 0 }); let top = 0; run(sim, .6, i => { st(g + Math.max(0, 4 * i * .05 - 8 * (i * .05) ** 2)); top = Math.max(top, p.y - g); }); assert.ok(top > .3); st(g); let low = 0; run(sim, 3.6, () => { st(g + 1.25); if (p.y - g < .05) low++; }); assert.ok(low > 25, `on the ground for ${low} ticks`);
});
test('wading out into water, hugging a tree in a thicket, a car, a wall corner or a stair landing is no shelter', () => {
  const w = new World(1337), closed = n => [0, 1, 2, 3].filter(d => { const m = w.neighbor(n, d); return m < 0 || w.edge(n, d) !== EDGE.OPEN || (w.flags[m] & NF.BLOCKED); }).length, spots = [];
  let best = null, bc = 0; for (const [n] of w.treeAt) { const x = w.worldX(n), z = w.worldZ(n); if (w.nodeY(n, x, z) < 1 || Math.abs(x) > 600 || Math.abs(z) > 600) continue; const c = closed(n) + [N + 1, N - 1, 1 - N, -N - 1].filter(q => w.flags[n + q] & NF.BLOCKED).length * .3; if (c > bc) { bc = c; best = n; } } assert.ok(best);
  const e = { x: w.worldX(best) + .3, z: w.worldZ(best) + .3, node: best }; w.move(e, 0, 0); assert.equal(e.node, best); spots.push(['thicket', e]);
  const car = w.cars.map(c => [c, [2, 1.6, -1.6].map(o => w.groundCell(c.x + Math.cos(c.rot) * o, c.z - Math.sin(c.rot) * o)).find(n => w.bOf[n] < 0 && !(w.flags[n] & NF.BLOCKED))]).find(q => q[1] !== undefined && closed(q[1]) >= 1); spots.push(['car', { x: w.worldX(car[1]), z: w.worldZ(car[1]), node: car[1] }]);
  const h = w.buildings.find(b => b.type === 'house' && b.floors > 1) || w.buildings.find(b => b.floors > 1); const [k] = [...w.links].find(([key, m]) => w.bOf[m] === h.id && m >= N * N); const land = w.links.get(k); spots.push(['landing', { x: w.worldX(land), z: w.worldZ(land), node: land }]);
  const corner = Array.from({ length: h.w * h.d }, (_, i) => w.bnode(h, 0, i % h.w, i / h.w | 0)).find(n => !(w.flags[n] & (NF.BLOCKED | NF.RAMP)) && closed(n) === 3); if (corner !== undefined) spots.push(['corner behind furniture', { x: w.worldX(corner), z: w.worldZ(corner), node: corner }]);
  let wet = null; for (let n = 0; n < N * N && !wet; n += 7) if ((w.flags[n] & (NF.WATER | NF.BLOCKED)) === NF.WATER && closed(n) >= 1 && [0, 1, 2, 3].some(d => w.flags[w.neighbor(n, d)] & NF.WATER) && w.heightAt(w.worldX(n), w.worldZ(n)) < -.4) wet = n; assert.ok(wet, 'deep wading water'); spots.push(['water', { x: w.worldX(wet), z: w.worldZ(wet), node: wet }]);
  for (const [name, at] of spots) { const sim = world(ring(at.x, at.z, 24, name === 'thicket' || name === 'car' || name === 'water' ? 9 : 22)), p = spawn(sim, 'Hid'); Object.assign(p, { x: at.x, z: at.z, node: at.node, fall: null }); p.y = p.gy = sim.world.nodeY(at.node, at.x, at.z); let bit = 0; for (let i = 0; i < 60 * 20 && !bit; i++) { if (i % 100 === 0) sim.noise(p.x, p.y + 1, p.z, 'pistol', { by: p.id, node: p.node }); sim.tick(.05); if (p.hp < 100) bit = sim.time; } console.log(`${name}: bitten after ${bit.toFixed(1)} s`); assert.ok(bit > 0, `${name} at ${w.cellX(at.node)},${w.cellZ(at.node)} is safe`); }
});
