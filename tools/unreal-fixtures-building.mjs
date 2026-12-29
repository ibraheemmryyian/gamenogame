// What the timber rules (unreal/Source/Z1/Building/Rules) are tested against, straight from the server's own
// JavaScript: a long recorded run of looks, placements, falls, rays and cuts (timber.trace).
//   node tools/unreal-fixtures-building.mjs <outDir> [seed]     (unreal/Tests/building_test.cpp runs this)
import { writeFileSync, mkdirSync } from 'node:fs';
import { World } from '../shared/world.js';
import { N, HALF, EDGE, DX, DZ, FLOOR_H, SILL_H, WORLD_SEED } from '../shared/constants.js';
import { Timber, cutAt, cutPiece, openingAt, cutOut } from '../shared/timber.js';
import { RNG } from '../shared/rng.js';

const out = process.argv[2]; if (!out) throw new Error('usage: node tools/unreal-fixtures-building.mjs <outDir> [seed]');
mkdirSync(out, { recursive: true });
const w = new World(WORLD_SEED);

const haven = w.sites.find(s => s.id === 'haven');
writeFileSync(`${out}/haven.txt`, `${haven.x} ${haven.z} ${haven.r}`);

// ---- the run
const T = new Timber(w), lines = [], rng = new RNG(Number(process.argv[3] || 7));
const esc = s => s === null || s === undefined ? '-' : String(s).replace(/ /g, '~');
const nums = a => a.join(' ');
const piece = p => [p.k, p.q, ...p.a, ...p.b, p.u ? 1 : 0, ...(p.u || [0, 0, 0]), p.sp ? 1 : 0, p.h || 0, p.open ? 1 : 0].join(' ');
const emit = (...t) => lines.push(t.join(' '));
let nextId = 1;

/** places worth building at */
function anchors() {
  const list = [], byType = {};
  for (const b of w.buildings) (byType[b.type] ||= []).push(b);
  const wall = (b, kinds, f = 0) => { const found = []; for (let x = 0; x < b.w; x++) for (let z = 0; z < b.d; z++) for (let d = 0; d < 4; d++) { const nx = x + DX[d], nz = z + DZ[d]; if (nx >= 0 && nz >= 0 && nx < b.w && nz < b.d) continue; const n = w.bnode(b, f, x, z); if (kinds.includes(w.edges[n * 4 + d])) found.push({ n, d }); } return found; };
  for (const type of Object.keys(byType)) for (let k = 0; k < 3; k++) {
    const b = rng.pick(byType[type]);
    for (const [kinds, what] of [[[EDGE.DOOR, EDGE.DOOR_OPEN, EDGE.DOORWAY], 'door'], [[EDGE.WINDOW, EDGE.WINDOW_BROKEN], 'window'], [[EDGE.WALL], 'wall']]) {
      const f = b.floors > 1 && rng.chance(.3) ? rng.int(1, b.floors - 1) : 0, E = wall(b, kinds, f); if (!E.length) continue;
      const { n, d } = rng.pick(E), ex = w.cellX(n) + .5 - HALF + DX[d] * .5, ez = w.cellZ(n) + .5 - HALF + DZ[d] * .5, inside = f > 0 || rng.chance(.3), s = inside ? -1 : 1, y0 = b.baseY + f * FLOOR_H;
      const ox = ex + DX[d] * s * (inside ? 1.8 : 2.2), oz = ez + DZ[d] * s * (inside ? 1.8 : 2.2), oy = inside ? y0 : w.heightAt(ox, oz);
      list.push({ name: `${type}-${what}`, eye: [ox, oy + 1.62, oz], aim: [ex, y0 + (what === 'window' ? SILL_H + .4 : .6), ez] });
    }
    const x = b.x + b.w / 2 - HALF, z = b.z + b.d / 2 - HALF;
    list.push({ name: `${type}-roof`, eye: [x, b.topY + 1.62, z], aim: [x + 1.6, b.topY, z + .5] });
    if (b.floors > 2) { const f = rng.int(1, b.floors - 1), y = b.baseY + f * FLOOR_H; list.push({ name: `${type}-floor`, eye: [x, y + 1.62, z - 1.4], aim: [x, y, z + .6] }); }
  }
  for (let k = 0; k < 40; k++) { const x = rng.range(-700, 700), z = rng.range(-700, 700), y = w.heightAt(x, z); list.push({ name: 'open', eye: [x, y + 1.62, z - 2], aim: [x, y, z + .4] }); }
  for (let k = 0; k < 10; k++) { const t = rng.pick(w.trees), y = w.heightAt(t.x, t.z - 2); list.push({ name: 'tree', eye: [t.x, y + 1.62, t.z - 2.6], aim: [t.x + .4, y, t.z - .3] }); }
  return list;
}

const jit = s => rng.range(-s, s);
function look(A) {
  const all = [...T.pieces.values()];
  let to = [A.aim[0] + jit(1.6), A.aim[1] + rng.range(-.4, 1.8), A.aim[2] + jit(1.6)];
  if (all.length && rng.chance(.6)) { const p = rng.chance(.5) ? all.at(-1) : rng.pick(all), s = rng.next(); to = [p.a[0] + (p.b[0] - p.a[0]) * s + jit(.25), p.a[1] + (p.b[1] - p.a[1]) * s + rng.range(-.1, .6), p.a[2] + (p.b[2] - p.a[2]) * s + jit(.25)]; }
  let eye = [A.eye[0] + jit(.5), A.eye[1] + (rng.chance(.25) ? rng.range(0, 2) : 0), A.eye[2] + jit(.5)];
  const d0 = to.map((v, i) => v - eye[i]), l = Math.hypot(...d0) || 1, d = d0.map(v => v / l), yaw = Math.atan2(d[0], d[2]);
  const k = rng.chance(.68) ? 'log' : 'plank', q = rng.weighted([[1, 1], [2, 4], [3, 1], [4, 5]]), held = { k, q, n: rng.int(1, 8), sp: k === 'log' && q <= 2 && rng.chance(.35) ? 1 : 0 };
  const mode = k === 'log' && rng.chance(.4) ? 'stand' : 'lay', turn = rng.chance(.25) ? rng.int(-5, 5) * Math.PI / 12 : 0, feet = rng.chance(.3) ? { x: eye[0], y: eye[1] - 1.62, z: eye[2] } : null;
  const r = T.propose({ held, mode, o: eye, d, yaw, turn, feet });
  emit('look', held.k, held.q, held.n, held.sp, mode, nums(eye), nums(d), yaw, turn, feet ? 1 : 0, feet ? nums([feet.x, feet.y, feet.z]) : '0 0 0');
  if (!r) { emit('nothing'); return; }
  emit('gives', esc(r.label), esc(r.why), r.cost ?? 0, piece(r.piece));
  if (!r.why && rng.chance(.92)) {
    const P = { k: r.piece.k, q: r.piece.q, a: [...r.piece.a], b: [...r.piece.b], id: nextId++, hp: rng.int(20, 460) };
    if (r.piece.u) P.u = [...r.piece.u]; if (r.piece.sp) P.sp = 1; if (r.piece.k === 'door') { P.h = r.piece.h; P.open = rng.chance(.3); }
    const changed = T.add(P);
    emit('add', P.id, P.hp, piece(P), changed.length, ...changed);
    state(P);
  }
}
function edges(P) {
  const n = w.groundCell((P.a[0] + P.b[0]) / 2, (P.a[2] + P.b[2]) / 2);
  for (const [dx, dz] of [[0, 0], [1, 0], [0, 1], [-1, 0], [0, -1]]) for (let d = 0; d < 4; d++) {
    const c = n + dz * N + dx, e = T.owned.get(c * 4 + d);
    if (!e) { emit('edge', c, d, w.edges[c * 4 + d], 0); continue; }
    const t = T.target(c, d);
    emit('edge', c, d, w.edges[c * 4 + d], 1, e.kind, e.orig, e.g, e.h, e.wall.length, ...e.wall.flatMap(q => [q.y0, q.y1, q.ids.length, ...q.ids]), e.segs.length, ...e.segs.flat(), t ? t.id : 0, T.edgeHp(c, d), Math.min(99, T.reach(c, d, w.worldX(c) + .2, w.worldZ(c) - .1)));
    const o = { x: w.worldX(c) + .31, z: w.worldZ(c) - .27 }; T.hold(c, o, .3); emit('hold', c, w.worldX(c) + .31, w.worldZ(c) - .27, .3, o.x, o.z);
  }
}
function state(P) {
  emit('piece', P.id, P.earth === true ? 1 : P.earth ? 2 : 0, P.peg ? 1 : 0, P.on.size, ...[...P.on.keys()], P.under.size, ...P.under);
  edges(P);
}
function probe(A) {
  const all = [...T.pieces.values()]; if (!all.length) return;
  for (let k = 0; k < 6; k++) {
    const p = rng.pick(all), s = rng.next(), c = [0, 1, 2].map(i => p.a[i] + (p.b[i] - p.a[i]) * s);
    const o = [c[0] + jit(3), c[1] + jit(1.5), c[2] + jit(3)], e = c.map((v, i) => v + (v - o[i]) * .6 + jit(.1));
    const h = T.hit(...o, ...e); emit('hit', nums(o), nums(e), h ? h.id : 0, h ? h.f : 0, h ? h.s : 0);
    const x = c[0] + jit(.4), z = c[2] + jit(.4), max = c[1] + rng.range(-.5, 1);
    const y = T.surface(x, z, max); emit('surface', x, z, max, y === -Infinity ? -1e18 : y, T.stood ? T.stood.id : 0);
    const b = { x, z, crouch: rng.chance(.3) }, fy = c[1] - rng.range(0, 1.5), len = rng.chance(.3), moved = T.push(b, .32, fy, len);
    emit('push', x, z, b.crouch ? 1 : 0, .32, fy, len ? 1 : 0, moved ? 1 : 0, b.x, b.z);
    const u = [c[0] + jit(2), c[1] - 1, c[2] + jit(2)], v = [2 * c[0] - u[0], u[1], 2 * c[2] - u[2]], bt = T.between(...u, ...v);
    emit('between', nums(u), nums(v), bt ? bt.id : 0);
    const node = w.groundCell(u[0], u[2]); emit('nodefor', nums(u), node, T.nodeFor({ x: u[0], y: u[1], z: u[2], node }));
    const cut = cutAt(p, s * p.q * .8);
    if (p.k !== 'door') {
      emit('cutat', p.id, s * p.q * .8, cut ? cut.m : '-', cut ? cut.at : 0, cut ? cut.blows : 0);
      if (cut) { const parts = cutPiece(p, cut.m, cut.at); emit('cutpiece', p.id, cut.m, cut.at, parts.length, ...parts.map(piece)); }
      for (const kind of ['door', 'window']) {
        const O = openingAt(T, p, p.q * .4, kind);
        if (!O) { emit('opening', p.id, kind, 0); continue; }
        emit('opening', p.id, kind, 1, O.list.length, ...O.list.flatMap(q => [q.p.id, q.from, q.to]), O.tall, ...O.c, O.h, O.y0, O.y1);
        const cc = O.list[0], o2 = cutOut(cc.p, cc.from, cc.to); emit('cutout', cc.p.id, cc.from, cc.to, o2.keep.length + 1, ...[...o2.keep, o2.out].map(piece));
      }
    }
    emit('braced', p.id, T.braced(p) ? 1 : 0, T.feet(p).length, ...T.feet(p).map(q => q.id));
  }
}
function collapse() {
  const all = [...T.pieces.values()]; if (all.length < 3) return;
  for (let k = 0; k < 3 && T.pieces.size; k++) {
    const p = rng.pick([...T.pieces.values()]), under = [...p.under], changed = T.remove(p);
    emit('remove', p.id, changed.length, ...changed);
    const deps = [...T.dependents(under)], fell = T.settle(under.filter(i => T.pieces.has(i))).map(q => q.id);
    emit('settle', under.length, ...under, deps.length, ...deps, fell.length, ...fell);
    edges(p);
    for (const id of fell) { const q = T.pieces.get(id); if (!q) continue; const c = T.remove(q); emit('remove', id, c.length, ...c); }
  }
}

for (const A of anchors()) {
  emit('scene', A.name);
  const n = rng.int(12, 60);
  for (let i = 0; i < n; i++) look(A);
  probe(A); collapse();
  for (let i = 0; i < 6; i++) look(A);
  T.clear(); emit('clear');
}
// stairs: two logs leaned side by side against a low wall on open ground, then boards and short logs set across them
function stairs(cx, cz, yaw) {
  emit('scene', 'stairs');
  const u = [Math.cos(yaw), -Math.sin(yaw)], f = [Math.sin(yaw), Math.cos(yaw)], at = (a, b, y) => [cx + u[0] * a + f[0] * b, y, cz + u[1] * a + f[1] * b];
  let y0 = -1e9; for (let a = -2; a <= 2; a++) for (let b = -3; b <= 1; b++) { const q = at(a, b, 0); y0 = Math.max(y0, T.ground(q[0], q[2])); }
  const add = (k, q, a, b) => { const P = { k, q, a: a.map(v => Math.round(v * 1000) / 1000), b: b.map(v => Math.round(v * 1000) / 1000), id: nextId++, hp: 300 }; const changed = T.add(P); emit('add', P.id, P.hp, piece(P), changed.length, ...changed); state(P); };
  const courses = rng.int(3, 4); for (let k = 0; k < courses; k++) add('log', 4, at(-1.6, 0, y0 + .145 + k * .35), at(1.6, 0, y0 + .145 + k * .35));
  const top = y0 + .145 + (courses - 1) * .35 + .35;
  for (const x of [-.6, .6 + rng.range(-.15, .15)]) { const q = at(x, -2.6, 0), foot = T.ground(q[0], q[2]) + .07, rise = top - foot, run = Math.sqrt(10.24 - rise * rise); add('log', 4, at(x, -.12 - run, foot), at(x, -.12, top)); }
  for (let i = 0; i < 90; i++) {
    const k = rng.chance(.7) ? 'plank' : 'log', held = { k, q: rng.chance(.85) ? 2 : rng.int(1, 4), n: rng.int(1, 8), sp: 0 }, to = at(rng.range(-.8, .8), rng.range(-2.6, -.3), y0 + rng.range(0, 1.6)), eye = at(rng.range(-.8, .8), rng.range(-4.4, -2.8), y0 + rng.range(1.5, 2.8));
    const d0 = to.map((v, j) => v - eye[j]), l = Math.hypot(...d0), d = d0.map(v => v / l), turn = rng.chance(.2) ? rng.int(-6, 6) * Math.PI / 12 : 0, r = T.propose({ held, mode: 'lay', o: eye, d, yaw: yaw, turn, feet: null });
    emit('look', held.k, held.q, held.n, held.sp, 'lay', nums(eye), nums(d), yaw, turn, 0, '0 0 0');
    if (!r) { emit('nothing'); continue; }
    emit('gives', esc(r.label), esc(r.why), r.cost ?? 0, piece(r.piece));
    if (!r.why && rng.chance(.3)) { const P = { k: r.piece.k, q: r.piece.q, a: [...r.piece.a], b: [...r.piece.b], id: nextId++, hp: 300 }; if (r.piece.u) P.u = [...r.piece.u]; if (r.piece.k === 'door') continue; const changed = T.add(P); emit('add', P.id, P.hp, piece(P), changed.length, ...changed); state(P); }
  }
  probe(); collapse(); T.clear(); emit('clear');
}
{ let made = 0; for (let k = 0; k < 400 && made < 12; k++) { const x = rng.range(-700, 700), z = rng.range(-700, 700), n = w.groundCell(x, z); let flat = w.bOf[n] < 0; for (let j = -5; j <= 5 && flat; j++) for (let i = -5; i <= 5; i++) { const m = w.groundCell(x + i, z + j); if (w.flags[m] & 3 || w.bOf[m] >= 0 || Math.abs(w.heightAt(x + i, z + j) - w.heightAt(x, z)) > .4) { flat = false; break; } } if (flat) { made++; stairs(x, z, rng.range(0, 6.28)); } } }
// plans: wood marked out on open ground, snapped onto itself, then filled in by whoever has it
function planned(cx, cz) {
  emit('scene', 'plans');
  const plans = [], y = T.ground(cx, cz);
  const wood = () => { const k = rng.chance(.75) ? 'log' : 'plank'; return { k, q: rng.weighted([[2, 2], [4, 6]]), n: rng.int(1, 8), sp: 0 }; };
  let held = wood();
  for (let i = 0; i < 90; i++) {
    if (rng.chance(.2)) held = wood();
    let to = [cx + jit(2), y + rng.range(-.2, 1.8), cz + jit(2)];
    if (plans.length && rng.chance(.6)) { const p = rng.pick(plans), s = rng.next(); to = [p.a[0] + (p.b[0] - p.a[0]) * s + jit(.2), p.a[1] + (p.b[1] - p.a[1]) * s + rng.range(-.1, .5), p.a[2] + (p.b[2] - p.a[2]) * s + jit(.2)]; }
    const eye = [cx + jit(1), y + 1.62 + (rng.chance(.2) ? rng.range(0, 1.5) : 0), cz - 3.4 + jit(.8)], d0 = to.map((v, j) => v - eye[j]), l = Math.hypot(...d0), d = d0.map(v => v / l), yaw = Math.atan2(d[0], d[2]), mode = held.k === 'log' && rng.chance(.3) ? 'stand' : 'lay', turn = rng.chance(.2) ? rng.int(-5, 5) * Math.PI / 12 : 0;
    const r = T.propose({ held, mode, o: eye, d, yaw, turn, feet: null, plans });
    emit('planned', held.k, held.q, held.n, held.sp, mode, nums(eye), nums(d), yaw, turn, 0, '0 0 0');
    if (!r) { emit('nothing'); continue; }
    emit('gives', esc(r.label), esc(r.why), r.cost ?? 0, piece(r.piece)); emit('marked', r.plan || 0, r.mark ? 1 : 0);
    const P = { k: r.piece.k, q: r.piece.q, a: [...r.piece.a], b: [...r.piece.b], id: nextId++, hp: 300 }; if (r.piece.u) P.u = [...r.piece.u];
    if (r.plan && !r.why && rng.chance(.6)) { plans.splice(plans.findIndex(p => p.id === r.plan), 1); emit('unmark', r.plan); const changed = T.add(P); emit('add', P.id, P.hp, piece(P), changed.length, ...changed); state(P); }
    else if (r.mark && rng.chance(.7)) { plans.push(P); emit('mark', P.id, piece(P)); }
  }
  probe(); T.clear(); emit('clear');
}
{ let made = 0; for (let k = 0; k < 400 && made < 10; k++) { const x = rng.range(-700, 700), z = rng.range(-700, 700), n = w.groundCell(x, z); if (w.bOf[n] < 0 && !(w.flags[n] & 3) && !(made && rng.chance(.3))) { made++; planned(x, z); } } }
// gates: posts too far apart for one door, and a wall with a wide gap, looked at with a door's worth of boards in hand
function gates(cx, cz) {
  emit('scene', 'gates');
  let y = -1e9; for (let a = -5; a <= 5; a++) for (let b = -2; b <= 2; b++) y = Math.max(y, T.ground(cx + a, cz + b));
  const add = (k, q, a, b) => { const P = { k, q, a: a.map(v => Math.round(v * 1000) / 1000), b: b.map(v => Math.round(v * 1000) / 1000), id: nextId++, hp: 300 }; const changed = T.add(P); emit('add', P.id, P.hp, piece(P), changed.length, ...changed); state(P); };
  const gap = rng.range(2.4, 4.3);
  for (const x of [-gap / 2 - .17, gap / 2 + .17]) add('log', 4, [cx + x, y - .4, cz], [cx + x, y + 2.8, cz]);
  for (let k = 0; k < 3; k++) for (const s of [-1, 1]) add('log', 4, [cx + s * gap / 2, y + .145 + k * .35, cz + 3], [cx + s * (gap / 2 + 3.2), y + .145 + k * .35, cz + 3]);
  for (let i = 0; i < 30; i++) {
    const held = { k: 'plank', q: 4, n: 4, sp: 0 }, far = rng.chance(.5) ? 3 : 0, to = [cx + jit(gap / 2), y + rng.range(.4, 1.8), cz + far + jit(.2)], eye = [cx + jit(1.5), y + 1.62, cz + far - 3 + jit(.4)];
    const d0 = to.map((v, j) => v - eye[j]), l = Math.hypot(...d0), d = d0.map(v => v / l), yaw = Math.atan2(d[0], d[2]), r = T.propose({ held, mode: 'lay', o: eye, d, yaw, turn: 0, feet: null });
    emit('look', held.k, held.q, held.n, held.sp, 'lay', nums(eye), nums(d), yaw, 0, 0, '0 0 0');
    if (!r) { emit('nothing'); continue; }
    emit('gives', esc(r.label), esc(r.why), r.cost ?? 0, piece(r.piece));
    if (r.piece.k === 'door' && !r.why && rng.chance(.3)) { const P = { k: 'door', q: 4, a: [...r.piece.a], b: [...r.piece.b], h: r.piece.h, open: false, id: nextId++, hp: 300 }; const changed = T.add(P); emit('add', P.id, P.hp, piece(P), changed.length, ...changed); state(P); }
  }
  probe(); T.clear(); emit('clear');
}
{ let made = 0; for (let k = 0; k < 400 && made < 8; k++) { const x = rng.range(-700, 700), z = rng.range(-700, 700), n = w.groundCell(x, z); if (w.bOf[n] < 0 && !(w.flags[n] & 3)) { made++; gates(x, z); } } }
writeFileSync(`${out}/timber.trace`, lines.join('\n') + '\n');
const count = t => lines.filter(l => l.startsWith(t)).length;
if (process.env.TRACE_STATS) console.log(`${count('look ')} looks, ${count('add ')} pieces placed, ${count('gives ')} answers, ${count('edge ')} edge checks, ${lines.length} lines`);
const labels = new Map(); for (const l of lines) if (l.startsWith('gives ')) { const [, label, why] = l.split(' '); labels.set(label + (why === '-' ? '' : ' !'), (labels.get(label + (why === '-' ? '' : ' !')) || 0) + 1); }
if (process.env.TRACE_STATS) console.log([...labels].sort((a, b) => b[1] - a[1]).map(([k, v]) => `${k.replace(/~/g, ' ')}=${v}`).join(', '));
