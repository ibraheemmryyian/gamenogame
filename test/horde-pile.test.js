// World War Z: enough bodies against a wall become a ramp. A few never do.
import { test } from 'node:test'; import assert from 'node:assert/strict';
import { World } from '../shared/world.js'; import { N, EDGE, NF, ZS } from '../shared/constants.js'; import { NOISE } from '../shared/noise.js'; import { Horde } from '../server/sim/horde.js';
const siege = (count, kind, provider, secs = 75) => {
  const w = new World(1337), s = w.sites.find(q => q.id === 'farm'), cx = s.x, cz = s.z + 2, r = 6; // a yard closed on all sides in open ground
  for (let z = cz - 40; z < cz + 40; z++) for (let x = cx - 40; x < cx + 40; x++) { const n = z * N + x; if (w.bOf[n] < 0) w.flags[n] &= ~NF.BLOCKED; }
  for (let i = -r; i < r; i++) { w.setEdge((cz - r) * N + cx + i, 0, kind); w.setEdge((cz + r - 1) * N + cx + i, 2, kind); w.setEdge((cz + i) * N + cx - r, 3, kind); w.setEdge((cz + i) * N + cx + r - 1, 1, kind); }
  const inside = n => n < N * N && Math.abs(n % N + 0.5 - cx) < r && Math.abs((n / N | 0) + 0.5 - cz) < r, place = []; for (let q = 0; place.length < count; q++) { const m = (cz - 5 + q % 11) * N + cx - 13 - (q / 11 | 0); if (w.bOf[m] < 0) place.push({ x: w.worldX(m), z: w.worldZ(m), type: q % 5 === 0 ? 1 : 0 }); }
  const ev = [], h = new Horde(w, { seed: 6, place, on: (k, d) => ev.push([k, d]) }); if (provider) h.setStructProvider(provider);
  const node = cz * N + cx, me = { id: 1, x: w.worldX(node), z: w.worldZ(node), node, hp: 100, speed: 0, alive: true, visible: true, crouch: false, light: 0 }; me.y = w.nodeY(node, me.x, me.z); let climbed = 0, over = 0, viaFall = 0, hi = 0; const inS = new Set(), climbers = new Set(); let t0 = 0;
  for (let i = 0; i < secs * 20; i++) { if (i % 100 === 0) h.noise(me.x, me.y, me.z, NOISE.pistol, { kind: 'pistol', node, srcActor: 1 }); h.tick(0.05, 0, [me]);
    for (let k = 0; k < h.count; k++) { if (h.state[k] === ZS.CLIMB) { climbers.add(k); hi = Math.max(hi, h.y[k] - w.nodeY(h.node[k], h.x[k], h.z[k])); } if (inside(h.node[k]) && !inS.has(k)) { inS.add(k); t0 ||= h.now; if (climbers.has(k) && h.state[k] === ZS.FALL) viaFall++; } } }
  over = inS.size; climbed = climbers.size; const piles = ev.filter(e => e[0] === 'pile'); console.log(`${count} vs kind ${kind}: over ${over} (first at ${t0.toFixed(1)} s, via climb ${viaFall}), climbed ${climbed}, highest ${hi.toFixed(2)}, pile events ${piles.length}, bites ${ev.filter(e => e[0] === 'attack').length}`);
  return { over, viaFall, piles, climbed };
};
test('two hundred pour over a sealed fence', () => { const a = siege(200, EDGE.FENCE); assert.ok(a.over >= 20, 'over ' + a.over); assert.equal(a.viaFall, a.over); assert.ok(a.piles.length > 0); assert.ok(Math.max(...a.piles.map(p => p[1].h)) > 1.5); });
test('six cannot', () => { const a = siege(6, EDGE.FENCE); assert.equal(a.over, 0); });
test('player walls are both climbed by a horde and hit by those at the bottom', () => { let hits = 0; const a = siege(200, EDGE.STRUCT, { hitEdge: (n, d, dmg, id) => { assert.ok(dmg > 0 && id >= 0); hits++; }, hitCell() {}, hazardAt: () => 0 }); assert.ok(hits > 50, 'hits ' + hits); assert.ok(a.over > 5, 'over ' + a.over); assert.equal(a.viaFall, a.over); const b = siege(6, EDGE.STRUCT, { hitEdge() {}, hitCell() {}, hazardAt: () => 0 }, 40); assert.equal(b.over, 0); });
test('a wall that kills whoever strikes it leaves them dead', () => {
  const w = new World(1337), s = w.sites.find(q => q.id === 'farm'), cx = s.x, cz = s.z + 2, r = 3; for (let z = cz - 20; z < cz + 20; z++) for (let x = cx - 20; x < cx + 20; x++) { const n = z * N + x; if (w.bOf[n] < 0) w.flags[n] &= ~NF.BLOCKED; }
  for (let i = -r; i < r; i++) { w.setEdge((cz - r) * N + cx + i, 0, EDGE.STRUCT); w.setEdge((cz + r - 1) * N + cx + i, 2, EDGE.STRUCT); w.setEdge((cz + i) * N + cx - r, 3, EDGE.STRUCT); w.setEdge((cz + i) * N + cx + r - 1, 1, EDGE.STRUCT); }
  const h = new Horde(w, { seed: 2, place: Array.from({ length: 10 }, (_, i) => ({ x: w.worldX((cz - 4 + i) * N + cx - 9), z: w.worldZ((cz - 4 + i) * N + cx) })) }); let killed = 0; h.setStructProvider({ hitEdge: (n, d, dmg, id) => { if (h.damage(id, 500, { knock: 1 }).killed) killed++; }, hitCell() {}, hazardAt: () => 0 });
  const c = cz * N + cx; for (let i = 0; i < 500; i++) { if (i % 100 === 0) h.noise(w.worldX(c), w.heightAt(w.worldX(c), w.worldZ(c)) + 1, w.worldZ(c), NOISE.pistol, { kind: 'pistol', node: c }); h.tick(0.05, 0, []); }
  let dead = 0, listed = 0; for (let k = 0; k < h.count; k++) if (h.state[k] === ZS.DEAD) { dead++; if (h.sp.at[k] >= 0 || h.actPos[k] >= 0) listed++; } assert.ok(killed > 3, 'killed ' + killed); assert.equal(dead, killed); assert.equal(listed, 0); assert.equal(h.alive + dead, h.count);
});
