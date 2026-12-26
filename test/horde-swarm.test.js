// The far horde moves like water, the near one as people; and the things the dead do to scare you.
import { test } from 'node:test'; import assert from 'node:assert/strict';
import { World } from '../shared/world.js'; import { N, HALF, NF, ZS, ZT } from '../shared/constants.js'; import { NOISE } from '../shared/noise.js'; import { encodeSwarm, decodeSwarm, SWARM_CELL } from '../shared/protocol.js';
import { Horde } from '../server/sim/horde.js';

const yard = () => { const w = new World(1337), S = w.sites.find(q => q.id === 'farm'); for (let z = S.z - 40; z < S.z + 40; z++) for (let x = S.x - 40; x < S.x + 40; x++) { const n = z * N + x; if (w.bOf[n] < 0) w.flags[n] &= ~NF.BLOCKED; } return { w, ox: S.x - HALF + 0.5, oz: S.z - HALF + 0.5 }; };
const act = (w, x, z, o = {}) => { const n = w.groundCell(x, z); return { id: 7, x, z, node: n, y: w.nodeY(n, x, z), hp: 100, crouch: false, speed: 0, alive: true, visible: true, light: 0, ...o }; };

/** the whole world: a player in the street below the hospital, firing a rifle every 2 s */
function city(fluid, secs, each) {
  const w = new World(1337), ev = { attack: 0, moan: 0 }, h = new Horde(w, { seed: 1, fluid, on: k => { if (k in ev) ev[k]++; } });
  const b = w.buildings.find(q => q.type === 'hospital'), ax = w.worldX(b.x + 26), az = w.worldZ((b.z + b.d + 6) * N), n = w.groundCell(ax, az), me = act(w, ax, az);
  let peakFluid = 0; for (let i = 0; i < secs * 20; i++) { if (i % 40 === 0) h.noise(me.x, me.y + 1.4, me.z, NOISE.rifle, { kind: 'rifle', node: n, srcActor: 7 }); h.tick(0.05, i / 20, [me]); peakFluid = Math.max(peakFluid, h.fluidN); if (each) each(h, me, i); }
  const near = r => { let c = 0; for (let k = 0; k < h.count; k++) if (h.state[k] !== ZS.DEAD && Math.hypot(h.x[k] - me.x, h.z[k] - me.z) < r && Math.abs(h.y[k] - me.y) < 2) c++; return c; };
  return { h, ev, me, peakFluid, awake: h.stats().awake, near };
}

test('noise pulls the same horde whether the far crowd flows or not; up close they are people, and they ring you instead of heaping', () => {
  const bad = [];
  const on = city(true, 45, (h, me, i) => {
    if (i % 10 !== 9) return; // a tick that built the grid
    for (let k = 0; k < h.count; k++) if (h.fl[k] && h.state[k] !== ZS.DEAD) {
      const d = Math.hypot(h.x[k] - me.x, h.z[k] - me.z); if (d < 5 - 0.6) bad.push(`fluid body ${k} only ${d.toFixed(1)} m from the player`);
      if (h.node[k] >= N * N || h.world.bOf[h.node[k]] >= 0) bad.push(`fluid body ${k} indoors`);
      if (d < 30) { const r = h._sample(h.x[k], h.z[k]).rho; if (r < 0.8) bad.push(`lone fluid body ${k} ${d.toFixed(1)} m from the player, ${r.toFixed(2)}/m2`); } // near you only the packed ones flow
    }
  });
  const off = city(false, 45);
  console.log(`flow on: awake ${on.awake}, peak fluid ${on.peakFluid}, within 2 m ${on.near(2)}, within 10 m ${on.near(10)}, bites ${on.ev.attack}, moans ${on.ev.moan} | flow off: awake ${off.awake}, within 2 m ${off.near(2)}, within 10 m ${off.near(10)}, within 30 m ${off.near(30)} | on within 30 m ${on.near(30)}`);
  assert.deepEqual(bad.slice(0, 5), []);
  assert.ok(on.peakFluid > 500, 'the travelling crowd flows: ' + on.peakFluid);
  assert.ok(Math.abs(on.awake - off.awake) < off.awake * 0.08, `same wake-up: ${on.awake} vs ${off.awake}`);
  assert.ok(on.near(30) > off.near(30) * 0.9, `the same horde arrives: ${on.near(30)} vs ${off.near(30)}`); assert.ok(on.near(2) > off.near(2) * 0.7, `as many at arm's length: ${on.near(2)} vs ${off.near(2)}`);
  assert.ok(on.near(2) <= Math.PI * 4 * 6.5, 'no heap of bodies on one spot: ' + on.near(2)); assert.ok(on.near(2) >= 25, 'but you are surrounded: ' + on.near(2));
  assert.ok(on.ev.attack > 100, 'and bitten: ' + on.ev.attack); assert.ok(on.ev.moan > 50, 'and they call each other: ' + on.ev.moan);
});

test('one that sees you moans, and that wakes one behind it that never saw you', () => {
  const { w, ox, oz } = yard(); let woke = 0, moans = 0;
  for (let s = 1; s <= 6; s++) {
    const h = new Horde(w, { seed: s, place: [{ x: ox, z: oz }, { x: ox, z: oz - 8 }], on: k => { if (k === 'moan') moans++; } }), me = act(w, ox, oz + 14);
    h.yaw[0] = 0; h.yaw[1] = Math.PI; // 0 faces the player 14 m away; 1 stands 8 m behind it with its back to you, and you make no sound
    for (let i = 0; i < 12 * 20; i++) { h.x[0] = ox; h.z[0] = oz; h.vx[0] = h.vz[0] = 0; h.hasGoal[0] = 0; h.goalT[0] = 1e6; if (h.mode[1] === 0) { h.hasGoal[1] = 0; h.goalT[1] = 1e6; h.yaw[1] = Math.PI; } h.tick(0.05, 0, [me]); }
    if (h.mode[1] !== 0) woke++;
  }
  assert.ok(moans >= 5, 'moans ' + moans); assert.ok(woke >= 4, `woken by the moan ${woke}/6`);
});

test('in the last metres it lunges at you', () => {
  const { w, ox, oz } = yard(); let lunges = 0, top = 0;
  for (let s = 1; s <= 6; s++) {
    const h = new Horde(w, { seed: s, place: [{ x: ox, z: oz, type: ZT.WALKER }] }), me = act(w, ox, oz + 6); h.yaw[0] = 0; let seen = false;
    for (let i = 0; i < 6 * 20; i++) { h.tick(0.05, 0, [me]); if (h.flags[0] & 8) { seen = true; top = Math.max(top, Math.hypot(h.vx[0], h.vz[0])); } }
    if (seen) lunges++;
  }
  assert.ok(lunges >= 5, `lunged ${lunges}/6`); assert.ok(top > 3, 'faster than a walking person: ' + top.toFixed(2));
});

test('a footstep too faint to wake them still draws the curious a few steps closer', () => {
  const { w, ox, oz } = yard(), place = []; for (let i = 0; i < 120; i++) { const a = i / 120 * 6.283, r = 5 + (i * 7 % 10) / 5.5; place.push({ x: ox + Math.cos(a) * r, z: oz + Math.sin(a) * r }); }
  const h = new Horde(w, { seed: 5, place }), d0 = Float32Array.from(place, p => Math.hypot(p.x - ox, p.z - oz)); for (let k = 0; k < h.count; k++) { h.goalT[k] = 1e6; h.hasGoal[k] = 0; } // nobody strolls off on their own
  h.noise(ox, w.nodeY(w.groundCell(ox, oz), ox, oz) + 0.1, oz, NOISE.walk, { kind: 'walk', srcActor: 7 }); for (let i = 0; i < 10 * 20; i++) h.tick(0.05, 0, []);
  let closer = 0, awake = 0; for (let k = 0; k < h.count; k++) { if (h.mode[k] !== 0) { awake++; continue; } if (Math.hypot(h.x[k] - ox, h.z[k] - oz) < d0[k] - 1.2) closer++; }
  console.log(`closer ${closer}, awake ${awake} of ${h.count}`); assert.ok(closer >= 5, 'drifted closer ' + closer); assert.ok(awake < h.count * 0.6, 'most stay asleep on their feet ' + awake);
});

test('the far horde reaches clients as a crowd: cells add up to everyone outdoors and survive the wire', () => {
  const w = new World(1337), h = new Horde(w, { seed: 1 }), cells = h.swarmCells(SWARM_CELL); let outdoors = 0, sum = 0;
  for (let k = 0; k < h.count; k++) if (h.node[k] < N * N && w.bOf[h.node[k]] < 0) outdoors++; for (let q = 1; q < cells.length; q += 5) sum += cells[q];
  assert.equal(sum, outdoors); const buf = encodeSwarm(12.5, cells), back = []; const r = decodeSwarm(buf, (x, z, n, a, vx, vz) => back.push([x, z, n, a, vx, vz]), HALF);
  assert.equal(r.count, cells.length / 5); assert.equal(r.size, SWARM_CELL); assert.equal(r.time, 12.5); assert.equal(buf.byteLength, 12 + r.count * 6);
  const k = cells.indexOf(Math.max(...cells.filter((_, i) => i % 5 === 1))) - 1, g = cells[k]; const hit = back.find(b => b[0] === ((g & 255) + 0.5) * SWARM_CELL - HALF && b[1] === ((g >> 8) + 0.5) * SWARM_CELL - HALF); assert.ok(hit && hit[2] === Math.min(255, cells[k + 1]));
});
