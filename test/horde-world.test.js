// The three promises that need the whole world: logical population, noise that depends on where you are, saves that keep the dead dead.
import { soundAt } from '../shared/acoustics.js'; import { test } from 'node:test'; import assert from 'node:assert/strict';
import { World } from '../shared/world.js'; import { N, HALF, GROWN, NF, ZS, ZT } from '../shared/constants.js'; import { NOISE } from '../shared/noise.js'; import { Horde } from '../server/sim/horde.js';
const hosp = w => w.buildings.find(b => b.type === 'hospital');
const free = (w, b, f, x0, z0) => { for (let r = 0; r < 12; r++) for (let z = z0 - r; z <= z0 + r; z++) for (let x = x0 - r; x <= x0 + r; x++) if (x >= 0 && z >= 0 && x < b.w && z < b.d) { const n = w.bnode(b, f, x, z); if (!(w.flags[n] & NF.BLOCKED)) return n; } };
const run = (h, s, each) => { for (let i = 0; i < s * 20; i++) { h.tick(0.05, i / 20, []); if (each) each(i); } };
const shoot = (h, w, n) => h.noise(w.worldX(n), w.nodeY(n, w.worldX(n), w.worldZ(n)) + 1.4, w.worldZ(n), NOISE.pistol, { kind: 'pistol', node: n });
const everAwake = () => { const s = new Set(); return { s, look: h => { for (let k = 0; k < h.actN; k++) if (h.mode[h.act[k]]) s.add(h.act[k]); } }; };

test('population is fixed, plausible and keeps clear of the living', () => {
  const w = new World(1337), h = new Horde(w, { seed: 1 }), H = hosp(w); assert.ok(h.count > 6000 && h.count < 7000, String(h.count)); assert.equal(h.alive, h.count);
  let inH = 0, mil = 0; const perF = [0, 0, 0, 0, 0, 0], T = [0, 0, 0], houses = new Map();
  for (let i = 0; i < h.count; i++) {
    const n = h.node[i], x = h.x[i] + HALF, z = h.z[i] + HALF, b = w.bOf[n]; T[h.type[i]]++; assert.ok(!(w.flags[n] & (NF.BLOCKED | NF.WATER)));
    if (b === H.id) { inH++; perF[w.floorOf(n)]++; } if (b >= 0 && w.buildings[b].type === 'house') houses.set(b, (houses.get(b) || 0) + 1);
    if (Math.abs(x - 1240 - GROWN) < 56 && Math.abs(z - 1130 - GROWN) < 56) mil++;
    for (const s of w.sites) if (s.id === 'haven' || s.id === 'raiders') assert.ok(Math.hypot(Math.max(0, Math.abs(x - s.x) - s.r), Math.max(0, Math.abs(z - s.z) - s.r)) > 59);
    assert.ok(Math.hypot(x - 60 - GROWN, z - 735 - GROWN) > 89);
  }
  assert.ok(inH >= 900, 'hospital ' + inH); assert.ok(Math.min(...perF) > 100, perF.join()); for (const c of houses.values()) assert.ok(c <= 4); assert.ok(mil >= 130 && mil <= 230, 'military ' + mil);
  assert.ok(T[ZT.RUNNER] / h.count > 0.18 && T[ZT.RUNNER] / h.count < 0.28); assert.ok(T[ZT.CRAWLER] / h.count > 0.04 && T[ZT.CRAWLER] / h.count < 0.08);
});
test('a pistol at the lumber camp stirs a handful; in the hospital lobby, hundreds', () => {
  const w = new World(1337), a = new Horde(w, { seed: 1 }), s = w.sites.find(q => q.id === 'lumber'), A = everAwake(); shoot(a, w, w.groundCell(s.x - HALF, s.z - HALF)); run(a, 60, () => A.look(a));
  assert.ok(A.s.size >= 1 && A.s.size <= 25, 'lumber ' + A.s.size);
  const ev = [], h = new Horde(w, { seed: 1, on: (k, d) => ev.push([k, d, h && h.now]) }), H = hosp(w), n = free(w, H, 0, 26, 20), B = everAwake(); shoot(h, w, n); run(h, 60, () => B.look(h)); const st = h.stats();
  console.log(`lumber ${A.s.size} | lobby ever ${B.s.size}, awake at 60 s ${st.awake}, avg tick ${st.tickMs.toFixed(2)} ms`); assert.ok(st.awake >= 300, 'awake ' + st.awake);
  const ag = ev.find(e => e[0] === 'agitation' && e[1].b === H.id && e[1].level > 0.2), pour = ev.find(e => e[0] === 'pour' && e[1].b === H.id); assert.ok(ag, 'the hospital shakes'); if (pour) assert.ok(ag[2] < pour[2], 'rumble first');
});
test('excitement percolates in dense rooms and dies out in the open', () => {
  // the same small sound, everything else emergent
  const w = new World(1337), a = new Horde(w, { seed: 3 }), H = hosp(w), A = everAwake(), n = free(w, H, 2, 26, 13), hear = (h, m) => { let c = 0; h.queryRadius(w.worldX(m), w.worldZ(m), 18, i => { if (Math.abs(h.y[i] - w.nodeY(m, w.worldX(m), w.worldZ(m))) < 2) c++; }); return c; };
  // loud enough to make them call out: some wake who could never have heard it through the walls and floors, and it stops there
  const px = w.worldX(n), pz = w.worldZ(n), py = w.nodeY(n, px, pz) + 1, through = soundAt(w, px, py, pz, n, 40); const could = new Set(); for (let i = 0; i < a.count; i++) { const g = through(a.x[i], a.y[i], a.z[i], a.node[i]); if (g && g.len < 40 * [1, 1.15, 0.85][a.type[i]] * (0.9 + 0.2 * a.rand[i]) * g.T) could.add(i); } // each by its own ear, as senses.js has it
  a.noise(px, py, pz, 40, { kind: 'melee', node: n }); run(a, 45, () => A.look(a));
  const passedOn = [...A.s].filter(i => !could.has(i)).length; console.log(`dense: ${could.size} could hear it, ${A.s.size} woke, ${passedOn} by hearsay`); assert.ok(passedOn >= 5 && A.s.size < could.size * 2, `dense: ${could.size} could hear it, ${A.s.size} woke, ${passedOn} by hearsay`);
  const b = new Horde(w, { seed: 3 }); let tot = 0, near = 0; for (let i = 0, k = 0; i < b.count && k < 12; i += 1) { const m = b.node[i]; if (m >= N * N || w.bOf[m] >= 0 || Math.hypot(b.x[i], b.z[i]) < 350 || (w.flags[m] & NF.ROAD) || Math.hypot(b.x[i] + HALF - 1240 - GROWN, b.z[i] + HALF - 1130 - GROWN) < 110) continue; k++; i += 7; const h = new Horde(w, { seed: 3, place: Array.from({ length: b.count }, (_, q) => ({ x: b.x[q], z: b.z[q], y: b.y[q], type: b.type[q] })).filter(p => Math.hypot(p.x - b.x[i - 7], p.z - b.z[i - 7]) < 160) }), B = everAwake(); near += hear(h, m); h.noise(b.x[i - 7], b.y[i - 7], b.z[i - 7], 18, { kind: 'melee', node: m }); run(h, 20, () => B.look(h)); tot += B.s.size; }
  console.log(`woods ${near} -> ${tot}`); assert.ok(tot <= near * 1.6 + 6, `woods: ${near} in earshot, ${tot} woke`);
});
test('conservation, and the dead stay dead through a save', () => {
  const w = new World(1337); let deaths = 0; const h = new Horde(w, { seed: 1, on: k => { if (k === 'death') deaths++; } }), H = hosp(w), n = free(w, H, 0, 26, 20); shoot(h, w, n);
  run(h, 15, i => { if (i % 40 === 0) h.explode(w.worldX(n), H.baseY + 0.5, w.worldZ(n), 8, 240); if (i === 100) h.igniteArea(w.worldX(n), H.baseY, w.worldZ(n), 5, 6); let dead = 0; for (let k = 0; k < h.count; k++) if (h.state[k] === ZS.DEAD) dead++; assert.equal(h.alive + dead, h.count); assert.equal(dead, deaths); });
  assert.ok(deaths > 5, 'deaths ' + deaths); const js = JSON.stringify(h.serialize()); assert.ok(js.length < 200000, 'save ' + js.length); const r = Horde.restore(w, JSON.parse(js), { seed: 5 }); assert.equal(r.count, h.count); assert.equal(r.alive, h.alive);
  for (let k = 0; k < h.count; k++) { assert.equal(r.state[k] === ZS.DEAD, h.state[k] === ZS.DEAD); assert.equal(r.type[k], h.type[k]); if (h.ph[k] === 0) assert.ok(Math.hypot(r.x[k] - h.x[k], r.z[k] - h.z[k], r.y[k] - h.y[k]) < 1.6, `${k}`); } run(r, 5); assert.equal(r.alive, h.alive);
});
test('after a load, player structures still count as breakable', () => {
  const w = new World(1337), a = new Horde(w, { seed: 1, place: [{ x: 0, z: 0 }] }), save = a.serialize(), n = w.groundCell(-4, 5); w.flags[n] |= NF.BLOCKED; const h = Horde.restore(w, save, { seed: 1 }); assert.ok(!h.nav.solid(n)); const t = w.trees[0], c = w.groundCell(t.x, t.z); assert.ok(h.nav.solid(c)); w.fellTree(0); w.flags[c] |= NF.BLOCKED; assert.ok(!h.nav.solid(c), 'a wall where a tree stood can be smashed'); assert.ok(!Horde.restore(w, save, { seed: 1 }).nav.solid(c));
});
