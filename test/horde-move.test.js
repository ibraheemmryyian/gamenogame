// How bodies get about: windows, stairs, doors, walls.
import { test } from 'node:test'; import assert from 'node:assert/strict';
import { World, passable } from '../shared/world.js'; import { N, EDGE, NF, ZS, ZT, FLOOR_H } from '../shared/constants.js'; import { NOISE } from '../shared/noise.js'; import { Horde } from '../server/sim/horde.js';
const hosp = w => w.buildings.find(b => b.type === 'hospital');
const rooms = (w, b, f, k, skip = 7) => { const out = []; for (let i = 0; out.length < k && i < b.w * b.d * 3; i++) { const q = (i * skip) % (b.w * b.d), n = w.bnode(b, f, q % b.w, q / b.w | 0); if (!(w.flags[n] & (NF.BLOCKED | NF.HOLE | NF.RAMP))) out.push({ x: w.worldX(n), z: w.worldZ(n), y: b.baseY + f * FLOOR_H }); } return out; };
const at = (w, n, id = 1) => { const x = w.worldX(n), z = w.worldZ(n); return { id, x, z, y: w.nodeY(n, x, z), node: n, hp: 100, crouch: false, speed: 0, alive: true, visible: true, light: 0 }; };
const street = (w, b) => { for (let r = 0; r < 20; r++) { const n = (b.z + b.d + 9) * N + b.x + 27 + r; if (!(w.flags[n] & NF.BLOCKED)) return n; } };

test('they leave through upper windows, fall, get up and reach the target in the street', () => {
  const w = new World(1337), H = hosp(w), place = [3, 4, 5].flatMap(f => rooms(w, H, f, 40)), start = place.map(p => Math.round((p.y - H.baseY) / FLOOR_H)), pour = new Map(), glass = [], hits = new Set(), fell = new Set(); let first = 0, rumble = 0, h;
  h = new Horde(w, { seed: 2, place, on: (k, d) => { if (k === 'pour') { pour.set(d.id, d.y); first ||= h.now; } if (k === 'glass') glass.push(d); if (k === 'attack') hits.add(d.zombie); if (k === 'agitation' && !rumble) rumble = h.now; } });
  const me = at(w, street(w, H)); for (let i = 0; i < 1000; i++) { if (i % 100 === 0) h.noise(me.x, me.y, me.z, NOISE.pistol, { kind: 'pistol', node: me.node, srcActor: 1 }); h.tick(0.05, i / 20, [me]); for (let k = 0; k < h.count; k++) if (h.state[k] === ZS.FALL) fell.add(k); }
  const full = [...pour].filter(([id, y]) => start[id] >= 3 && y > H.baseY + FLOOR_H * 0.9 && fell.has(id) && hits.has(id)); let dead = 0, crawl = 0, close = 0;
  for (let k = 0; k < h.count; k++) { if (h.state[k] === ZS.DEAD) dead++; else { if (Math.hypot(h.x[k] - me.x, h.z[k] - me.z) < 6) close++; if (h.type[k] === ZT.CRAWLER) crawl++; } }
  const sides = new Set(glass.map(g => g.node * 4 + g.dir)); console.log(`poured ${pour.size}/${h.count}, windows ${sides.size}, bit the target ${full.length}, near ${close}, crawlers ${crawl}, died ${dead}`);
  assert.ok(pour.size > 60, 'poured ' + pour.size); assert.ok(sides.size >= 12); assert.ok(full.length >= 5, 'bit after falling: ' + full.length); assert.ok(close > 30, 'near ' + close); assert.ok(dead < h.count * 0.5); assert.ok(rumble > 0 && rumble < first, `rumble ${rumble} pour ${first}`);
});
test('they climb the stairs to someone on storey 3', () => {
  const w = new World(1337), H = hosp(w), place = rooms(w, H, 0, 30), hits = new Set(), h = new Horde(w, { seed: 2, place, on: (k, d) => { if (k === 'attack') hits.add(d.zombie); } });
  const t = rooms(w, H, 3, 60, 11).find(p => Math.abs(p.x - w.worldX(H.z * N + H.x + 27)) < 6), me = at(w, w.nodeAt(t.x, t.z, t.y)); let top = 0;
  for (let i = 0; i < 1300; i++) { if (i % 160 === 0) h.noise(me.x, me.y, me.z, NOISE.pistol, { kind: 'pistol', node: me.node, srcActor: 1 }); h.tick(0.05, i / 20, [me]); }
  for (let k = 0; k < h.count; k++) if (w.floorOf(h.node[k]) === 3) top++; console.log(`storey 3 reached by ${top}/${h.count}, ${hits.size} attacked`); assert.ok(top >= 15, 'top ' + top); assert.ok(hits.size >= 10, "only " + hits.size + " got to bite: the ranks behind must flank");
});
test('nobody walks through walls, glass or furniture, or floats, over a long busy run', () => {
  const w = new World(1337), h = new Horde(w, { seed: 4 }), H = hosp(w), me = at(w, street(w, H)), prev = Int32Array.from(h.node), dist = (a, b) => Math.hypot(a, b); let bad = [], jumps = 0;
  const px = Float32Array.from(h.x), pz = Float32Array.from(h.z);
  for (let i = 0; i < 1400; i++) {
    if (i % 200 === 0) h.noise(me.x, me.y, me.z, NOISE.rifle, { kind: 'rifle', node: me.node, srcActor: 1 }); h.tick(0.05, i / 20, [me]);
    for (let k = 0; k < h.count; k++) {
      if (h.state[k] === ZS.DEAD) continue; const n = h.node[k], o = prev[k]; if (dist(h.x[k] - px[k], h.z[k] - pz[k]) > 3.2) jumps++; px[k] = h.x[k]; pz[k] = h.z[k];
      if (n === o) continue; prev[k] = n; if (w.flags[n] & NF.BLOCKED) bad.push(`blocked ${k}`); if (Math.abs(h.x[k] - w.worldX(n)) > 0.51 || Math.abs(h.z[k] - w.worldZ(n)) > 0.51) bad.push('outside cell');
      // some legal walk of at most 4 cells must join the two (reduced-rate bodies cover several cells per update)
      let fr = [o], ok = false; const seen = new Set(fr); for (let s = 0; s < 4 && !ok; s++) { const nx = []; for (const c of fr) for (let d = 0; d < 4; d++) { if (!passable(w.edge(c, d))) continue; const m = w.neighbor(c, d); if (m < 0 || seen.has(m)) continue; if (m === n) ok = true; seen.add(m); nx.push(m); } fr = nx; } if (!ok) bad.push(`wall ${k} ${o}->${n} state ${h.state[k]}`);
    }
    if (i % 100 === 99) for (let k = 0; k < h.count; k++) if (h.state[k] !== ZS.DEAD && h.ph[k] !== 1) { const e = h.y[k] - w.nodeY(h.node[k], h.x[k], h.z[k]); if (e < -0.7 || e > 1.2) bad.push(`height ${k} ${e.toFixed(2)} state ${h.state[k]}`); }
  }
  console.log('awake', h.stats().awake, 'dead', h.stats().dead); assert.deepEqual(bad.slice(0, 5), []); assert.equal(jumps, 0);
});
test('a closed door holds for a while, then gives', () => {
  const w = new World(1337), b = w.buildings.find(q => q.type === 'warehouse' && q.site === 'city'), doors = []; for (let i = 0; i < b.w * b.d; i++) { const n = w.bnode(b, 0, i % b.w, i / b.w | 0); for (let d = 0; d < 4; d++) { if (w.edge(n, d) === EDGE.WINDOW) w.setEdge(n, d, EDGE.WALL); if (w.edge(n, d) === EDGE.DOOR) doors.push([n, d]); } }
  const [n, d] = doors[0], out = w.neighbor(n, d), me = at(w, w.bnode(b, 0, b.w >> 1, b.d >> 1)), ev = [], place = []; for (let r = 0; place.length < 12 && r < 9; r++) for (let q = -4; q <= 4 && place.length < 12; q++) { const m = out + (d & 1 ? (d === 1 ? r : -r) + q * N : (d === 2 ? r : -r) * N + q); if (w.bOf[m] < 0 && !(w.flags[m] & 1)) place.push({ x: w.worldX(m), z: w.worldZ(m) }); }
  const h = new Horde(w, { seed: 2, place, on: (k, e) => { if (k === 'door') ev.push([h.now, e.hp]); } }); for (let i = 0; i < 900; i++) { if (i % 100 === 0) h.noise(me.x, me.y, me.z, NOISE.pistol, { kind: 'pistol', node: me.node, srcActor: 1 }); h.tick(0.05, 0, [me]); }
  assert.ok(ev.length > 5); const broke = ev.find(e => e[1] === 0); assert.ok(broke && broke[0] - ev[0][0] > 1.5, JSON.stringify(ev.slice(0, 12))); let inside = 0; for (let k = 0; k < h.count; k++) if (w.bOf[h.node[k]] === b.id) inside++; assert.ok(inside >= 6, 'inside ' + inside);
});
test('a full ground floor empties through its doors: nobody deadlocks', () => {
  const w = new World(1337), H = hosp(w), place = rooms(w, H, 0, 450); for (let i = 0; i < H.w * H.d; i++) { const n = w.bnode(H, 0, i % H.w, i / H.w | 0); for (let d = 0; d < 4; d++) if (w.edge(n, d) === EDGE.WINDOW) w.setEdge(n, d, EDGE.WALL); }
  const h = new Horde(w, { seed: 3, place }); let n = (H.z + H.d + 18) * N + H.x + 80; while (w.flags[n] & NF.BLOCKED) n++; const x = w.worldX(n), z = w.worldZ(n);
  for (let i = 0; i < 70 * 20; i++) { if (i % 160 === 0) h.noise(x, w.nodeY(n, x, z), z, NOISE.rifle, { kind: 'rifle', node: n, srcActor: 1 }); h.tick(0.05, 0, []); } let left = 0; for (let k = 0; k < h.count; k++) if (w.bOf[h.node[k]] === H.id) left++; assert.ok(left <= 9, 'still inside ' + left);
});
