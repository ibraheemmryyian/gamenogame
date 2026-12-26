// Golden cases for the Godot port of the timber rules (godot/building/timber_rules.gd).
// Runs shared/timber.js on a small test world and records inputs and answers; the Godot tests replay the inputs and compare.
// usage: node tools/godot/timber-fixtures.mjs  -> godot/building/tests/fixtures/timber.json
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { N, HALF, NF } from '../../shared/constants.js';
import { Timber, cutAt, cutPiece, openingAt, looseEnds, hitLoose, QL } from '../../shared/timber.js';

/** a test world both sides can build the same way: gentle analytic hills, one building, a pond, some trees */
export function testWorld() {
  const height = (x, z) => 20 + 0.035 * x + 0.5 * Math.sin(z * 0.27) + 0.3 * Math.cos(x * 0.19 + z * 0.05);
  const cell = (x, z) => Math.min(N - 1, Math.max(0, Math.floor(z + HALF))) * N + Math.min(N - 1, Math.max(0, Math.floor(x + HALF)));
  const trees = [{ id: 0, x: 6.4, z: -3.2, s: 1 }, { id: 1, x: -7.5, z: 5.5, s: 1.2 }, { id: 2, x: 12.3, z: 9.8, s: .9 }];
  const treeAt = new Map(trees.map(t => [cell(t.x, t.z), t.id]));
  const flags = c => { const x = c % N - HALF, z = Math.floor(c / N) - HALF; let f = 0; if (treeAt.has(c)) f |= NF.BLOCKED; if (x >= 14 && x < 18 && z >= -16 && z < -12) f |= NF.WATER; if (x === -3 && z === -14) f |= NF.BLOCKED; return f; };
  const bOf = c => { const x = c % N - HALF, z = Math.floor(c / N) - HALF; return x >= -20 && x < -12 && z >= -20 && z < -13 ? 0 : -1; };
  const raycast = (x0, y0, z0, x1, y1, z1) => { for (let i = 1; i <= 256; i++) { const t = i / 256, x = x0 + (x1 - x0) * t, y = y0 + (y1 - y0) * t, z = z0 + (z1 - z0) * t; if (y < height(x, z) - 0.05) return t; } return 1; };
  // the shape shared/timber.js expects
  const w = {
    heightAt: height, groundCell: cell, trees, treeAt, sites: [{ id: 'haven', x: HALF + 60, z: HALF + 60, r: 10 }], _raycast: raycast,
    bOf: new Proxy({}, { get: (_, k) => bOf(+k) }), flags: new Proxy({}, { get: (_, k) => flags(+k) }),
    worldX: n => n % N + .5 - HALF, worldZ: n => Math.floor(n / N) + .5 - HALF, setEdge() {}, edges: new Proxy({}, { get: () => 0 }),
  };
  return w;
}

function rng(seed) { let a = seed >>> 0; return () => { a = (a + 0x6D2B79F5) >>> 0; let t = a; t = Math.imul(t ^ (t >>> 15), t | 1); t ^= t + Math.imul(t ^ (t >>> 7), t | 61); return ((t ^ (t >>> 14)) >>> 0) / 4294967296; }; }
const out3 = a => a.map(v => +v.toFixed(6));
const pieceOut = p => { const o = { k: p.k, q: p.q, a: out3(p.a), b: out3(p.b) }; if (p.u) o.u = out3(p.u); if (p.h !== undefined) o.h = p.h; if (p.sp) o.sp = 1; return o; };

export function build() {
  const w = testWorld(), T = new Timber(w), r = rng(7), steps = [];
  let id = 100; const ground = (x, z) => w.heightAt(x, z);
  // a builder walking around a site, aiming at the ground and at what is already there
  for (let i = 0; i < 260; i++) {
    const ps = [...T.pieces.values()], aimAt = ps.length && r() < .7 ? ps[Math.floor(r() * ps.length)] : null;
    let tx, ty, tz; if (aimAt) { const s = r(); tx = aimAt.a[0] + (aimAt.b[0] - aimAt.a[0]) * s; ty = aimAt.a[1] + (aimAt.b[1] - aimAt.a[1]) * s + (r() - .3) * .6; tz = aimAt.a[2] + (aimAt.b[2] - aimAt.a[2]) * s; } else { tx = (r() - .5) * 10; tz = (r() - .5) * 10; ty = ground(tx, tz); }
    const ang = r() * Math.PI * 2, dist = 2 + r() * 2.5, ex = tx - Math.sin(ang) * dist, ez = tz - Math.cos(ang) * dist, ey = ground(ex, ez) + 1.55 + (r() < .2 ? 1.5 : 0);
    const dv = [tx - ex, ty - ey, tz - ez], dl = Math.hypot(...dv), d = dv.map(v => v / dl), yaw = Math.atan2(d[0], d[2]);
    const roll = r(), held = roll < .62 ? { k: 'log', q: 4, n: 1 } : roll < .72 ? { k: 'log', q: 1 + Math.floor(r() * 3), n: 1 } : { k: 'plank', q: r() < .8 ? 4 : 2, n: r() < .5 ? 4 : 1 };
    const mode = held.k === 'log' && r() < .35 ? 'stand' : 'lay', turn = r() < .3 ? (Math.floor(r() * 5) - 2) * Math.PI / 12 : 0;
    const feet = r() < .5 ? { x: ex, y: ground(ex, ez), z: ez } : null;
    const input = { held, mode, o: out3([ex, ey, ez]), d: out3(d), yaw: +yaw.toFixed(6), turn: +turn.toFixed(6), feet: feet && { x: +feet.x.toFixed(6), y: +feet.y.toFixed(6), z: +feet.z.toFixed(6) } };
    const g = T.propose({ ...input, o: input.o, d: input.d, feet: input.feet });
    const res = g ? { piece: pieceOut(g.piece), label: g.label, why: g.why, cost: +g.cost.toFixed(6) } : null; let added = null;
    if (g && !g.why) { const p = { ...pieceOut(g.piece), id: id++, hp: g.piece.k === 'log' ? 480 : g.piece.k === 'plank' ? 90 : 460 }; T.add(p); added = p.id; }
    steps.push({ input, res, added, count: T.pieces.size });
  }
  // the finished site, asked questions
  const P = [...T.pieces.values()], checks = [];
  const probe = (x, z) => ({ surface: (() => { const y = T.surface(x, z, ground(x, z) + 4); return Number.isFinite(y) ? +y.toFixed(6) : null; })(), stood: T.stood ? T.stood.id : null });
  for (let i = 0; i < 60; i++) { const x = (r() - .5) * 12, z = (r() - .5) * 12; checks.push({ x: +x.toFixed(4), z: +z.toFixed(4), ...probe(+x.toFixed(4), +z.toFixed(4)) }); }
  const rays = []; for (let i = 0; i < 80; i++) { const o = [(r() - .5) * 14, 0, (r() - .5) * 14]; o[1] = ground(o[0], o[2]) + .3 + r() * 3; const e = [(r() - .5) * 14, 0, (r() - .5) * 14]; e[1] = ground(e[0], e[2]) + r() * 3; const o6 = out3(o), e6 = out3(e), h = T.hit(...o6, ...e6); rays.push({ o: o6, e: e6, hit: h ? { id: h.id, f: +h.f.toFixed(6), s: +h.s.toFixed(6) } : null }); }
  const settle = P.slice(0, 12).map(p => ({ id: p.id, deps: [...T.dependents([p.id])].sort((a, b) => a - b) }));
  const cuts = P.map(p => { const s = r() * p.q * QL, c = cutAt(p, s); return { id: p.id, s: +s.toFixed(6), cut: c, pieces: c ? cutPiece(p, c.m, c.at).map(pieceOut) : null, open: (['door', 'window'].map(k => { const o = openingAt(T, p, s, k); return o ? { list: o.list.map(q => [q.p.id, q.from, q.to]), tall: o.tall, y0: +o.y0.toFixed(6), y1: +o.y1.toFixed(6) } : null; })) }; });
  const pushes = []; for (let i = 0; i < 40; i++) { const x = (r() - .5) * 10, z = (r() - .5) * 10, e = { x: +x.toFixed(4), z: +z.toFixed(4) }, before = { ...e }, moved = T.push(e, .32, ground(before.x, before.z)); pushes.push({ x: before.x, z: before.z, moved, ox: +e.x.toFixed(6), oz: +e.z.toFixed(6) }); }
  const loose = [{ id: 1, k: 'log', q: 4, x: 1, y: 21, z: 2, yaw: .7, pit: .1 }, { id: 2, k: 'plank', q: 2, x: -1, y: 20.5, z: 0, yaw: 2.1, pit: 0 }];
  const looseRes = loose.map(l => looseEnds(l).map(out3)); const lh = hitLoose(loose, [0, 21.5, 0], [0.6, -0.1, 0.79], 5);
  const wellFormed = [{ k: 'log', q: 4, a: [0, 0, 0], b: [3.2, 0, 0] }, { k: 'log', q: 3, a: [0, 0, 0], b: [3.2, 0, 0] }, { k: 'plank', q: 4, a: [0, 20, 0], b: [3.2, 20, 0] }, { k: 'door', q: 4, a: [0, 20, 0], b: [1, 20, 0], h: 2 }, { k: 'stone', q: 1, a: [0, 0, 0], b: [1, 0, 0] }, { k: 'log', q: 4, a: [800, 0, 0], b: [803.2, 0, 0] }];
  const formChecks = wellFormed.map(p => new Timber(w).check({ ...p, a: [...p.a], b: [...p.b] }));
  const owned = [...T.owned].map(([k, e]) => [k, e.kind, e.main ? 1 : 0, +e.h.toFixed(6)]).sort((a, b) => a[0] - b[0]), low = [...T.low].map(([n, y]) => [n, +y.toFixed(6)]).sort((a, b) => a[0] - b[0]);
  return { note: 'generated by tools/godot/timber-fixtures.mjs from shared/timber.js', owned, low, steps, checks, rays, settle, cuts, pushes, looseRes, looseHit: lh ? { id: lh.l.id, f: +lh.f.toFixed(6), s: +lh.s.toFixed(6) } : null, wellFormed, formChecks };
}

if (process.argv[1] && path.resolve(process.argv[1]) === fileURLToPath(import.meta.url)) {
  const dir = path.join(path.dirname(fileURLToPath(import.meta.url)), '..', '..', 'godot', 'building', 'tests', 'fixtures'); fs.mkdirSync(dir, { recursive: true });
  const f = build(); fs.writeFileSync(path.join(dir, 'timber.json'), JSON.stringify(f));
  const ok = f.steps.filter(s => s.added).length, labels = {}; for (const s of f.steps) if (s.res) labels[s.res.why ? 'why: ' + s.res.why : s.res.label] = (labels[s.res.why ? 'why: ' + s.res.why : s.res.label] || 0) + 1;
  console.log(`${f.steps.length} proposals, ${ok} pieces placed`); console.log(labels);
}
