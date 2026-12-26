// Timber anywhere in the map: along a skyscraper, on any storey, barring a house's door, boarding its windows, stakes, and the weight on your shoulder. No server here.
import { test } from 'node:test'; import assert from 'node:assert/strict';
import { World } from '../shared/world.js'; import { N, HALF, EDGE, NF, DX, DZ, SILL_H, FLOOR_H } from '../shared/constants.js'; import { Timber, R, D, QL, load } from '../shared/timber.js'; import { baseKind, solid, floorBelow, openingsOn, faceAt, roofY } from '../shared/timber-world.js';
const w = new World(1337), T = new Timber(w); let id = 0;
const put = p => { const q = { hp: 300, ...p, id: ++id }; T.add(q); return q; }, reset = () => T.clear();
/** what someone standing with their eyes at `eye` is offered when they look at `to` */
const look = (eye, to, held, mode = 'lay', turn = 0) => { const d = to.map((v, i) => v - eye[i]), l = Math.hypot(...d); return T.propose({ held, mode, o: eye, d: d.map(v => v / l), yaw: Math.atan2(d[0], d[2]), turn }); };
const place = (...a) => { const r = look(...a); assert.ok(r, 'something is offered'); assert.equal(r.why, null, `${r.label}: ${r.why}`); return Object.assign(put(r.piece), { label: r.label }); };
const log = q => ({ k: 'log', q, n: 1 }), plank = q => ({ k: 'plank', q, n: 1 });
/** an outside edge of a ground floor, of this kind, with clear ground in front: {b, n, d, ex, ez (where the gap is), out (2 m outside)} */
function edge(type, kinds, f = 0) {
  for (const b of w.buildings) { if (b.type !== type || b.floors <= f) continue; for (let x = 1; x < b.w - 1; x++) for (let z = 0; z < b.d; z++) for (let d = 0; d < 4; d++) {
    const nx = x + DX[d], nz = z + DZ[d]; if (nx >= 0 && nz >= 0 && nx < b.w && nz < b.d) continue; const n = w.bnode(b, f, x, z), m = (b.z + nz) * N + b.x + nx; if (!kinds.includes(w.edges[n * 4 + d]) || w.bOf[m] >= 0) continue;
    let clear = true; for (let k = 1; k <= 3; k++) { const c = (b.z + z + DZ[d] * k) * N + b.x + x + DX[d] * k; if (w.flags[c] & (NF.BLOCKED | NF.WATER) || w.bOf[c] >= 0) clear = false; } if (!clear) continue;
    const ex = w.worldX(n) + DX[d] * .5, ez = w.worldZ(n) + DZ[d] * .5, ox = ex + DX[d] * 2.2, oz = ez + DZ[d] * 2.2; return { b, n, d, ex, ez, eye: [ox, w.heightAt(ox, oz) + 1.62, oz] };
  } } throw new Error(`no ${type} edge`);
}
const settleAll = () => T.settle([...T.pieces.keys()]).length;

test('a log wall goes up along a skyscraper, flush with its glass, and never through it', () => {
  reset(); const E = edge('tower', [EDGE.WINDOW, EDGE.WALL]), y = w.heightAt(E.ex, E.ez);
  for (let k = 0; k < 7; k++) place(E.eye, [E.ex + .3, y + k * D, E.ez], log(4)); assert.equal(T.pieces.size, 7); assert.equal(settleAll(), 0, 'nothing falls');
  for (const p of T.pieces.values()) { assert.ok(Math.abs(p.dir[0] * DX[E.d] + p.dir[2] * DZ[E.d]) < .01, 'runs along the wall'); assert.ok(!solid(w, ...p.a.map((v, i) => (v + p.b[i]) / 2), R * .9), 'not in the wall'); }
  const yb = E.b.baseY + .45, through = { k: 'log', q: 2, a: [E.ex + DX[E.d] * .8, yb, E.ez + DZ[E.d] * .8], b: [E.ex - DX[E.d] * .8, yb, E.ez - DZ[E.d] * .8] }; // below the sill assert.equal(T.check(through), 'A wall is in the way');
});

test('logs bar a house door: the dead meet logs, the door stays drawn behind them, and returns when the logs go', () => {
  reset(); const E = edge('house', [EDGE.DOOR, EDGE.DOOR_OPEN]), was = w.edges[E.n * 4 + E.d], laid = [];
  for (let k = 0; k < 8 && w.edges[E.n * 4 + E.d] !== EDGE.STRUCT; k++) laid.push(place(E.eye, [E.ex, E.b.baseY + .25 + k * D, E.ez], log(2)));
  assert.match(laid[0].label, /Bar the doorway|ground/); assert.equal(w.edges[E.n * 4 + E.d], EDGE.STRUCT, 'the dead have to break the logs'); assert.equal(baseKind(w, E.n, E.d), was, 'the door is still there behind them');
  assert.equal(settleAll(), 0); assert.ok(laid.length >= 4 && laid.length <= 7, `${laid.length} logs`); assert.ok(!w.canPass(E.n, E.d));
  for (const p of [...T.pieces.values()]) T.remove(p); assert.equal(w.edges[E.n * 4 + E.d], was, 'the door is back as it was');
});

test('one log at the foot of a shut door does not open it, and a door half barred is still a door', () => {
  reset(); const E = edge('house', [EDGE.DOOR]); place(E.eye, [E.ex, E.b.baseY + .25, E.ez], log(2)); assert.equal(w.edges[E.n * 4 + E.d], EDGE.DOOR, 'timber never makes the map more open');
});

test('boards nailed side by side close a window of any width, from outside or from an upper storey inside', () => {
  for (const [type, f] of [['house', 0], ['apartment', 1]]) {
    reset(); const E = edge(type, [EDGE.WINDOW], f), y0 = E.b.baseY + f * FLOOR_H, inside = f > 0, eye = inside ? [E.ex - DX[E.d] * 1.8, y0 + 1.62, E.ez - DZ[E.d] * 1.8] : E.eye;
    const F = faceAt(w, [E.ex, y0 + 1.5, E.ez], eye), O = openingsOn(w, F).find(o => o.kind === 'window'); assert.ok(O, 'the window is found');
    let n = 0; for (let k = 0; k < 40 && n < O.len / .3; k++) { const r = look(eye, [E.ex, y0 + SILL_H + .5, E.ez], plank(2)); if (!r || r.why) break; assert.equal(r.label, 'Board up the window'); const q = put(r.piece); assert.ok(q.peg && q.up, 'stood upright, nailed top and bottom'); n++; }
    assert.ok(n >= 3, `${type}: ${n} boards`); assert.equal(settleAll(), 0, 'nailed boards hold');
    if (!inside) assert.equal(w.edges[E.n * 4 + E.d], EDGE.STRUCT, 'that window is shut to the dead'); assert.equal(baseKind(w, E.n, E.d), EDGE.WINDOW, 'the glass is still drawn');
  }
});

test('inside a tower: logs lie on any storey floor, a post stands on it, and slabs stop what would pass through', () => {
  reset(); const b = w.buildings.find(q => q.type === 'tower' && q.floors >= 6), f = 4, y0 = b.baseY + f * FLOOR_H; let at = null;
  for (let z = 2; z < b.d - 2 && !at; z++) for (let x = 3; x < b.w - 3 && !at; x++) { let ok = true; for (let j = -1; j <= 1; j++) for (let i = -2; i <= 2; i++) { const n = w.bnode(b, f, x + i, z + j); if (w.flags[n] & (NF.BLOCKED | NF.HOLE) || w.ramp[n]) ok = false; for (let d = 0; d < 4; d++) if (w.edges[n * 4 + d] !== EDGE.OPEN) ok = false; } if (ok) at = [x, z]; }
  assert.ok(at, 'an open floor'); const X = b.x + at[0] + .5 - HALF, Z = b.z + at[1] + .5 - HALF, eye = [X, y0 + 1.62, Z - 1];
  assert.equal(floorBelow(w, X, y0 + 1, Z).y, y0); const post = look(eye, [X + .6, y0, Z + .2], log(2), 'stand'); assert.equal(post.why, null); assert.equal(post.label, 'Stand it on the floor'); assert.ok(Math.abs(post.piece.a[1] - y0) < .01);
  const a = place(eye, [X, y0, Z], log(2), 'lay', Math.PI / 2); assert.ok(Math.abs(a.a[1] - y0 - R) < .05, 'lies on the floor');
  for (let k = 1; k < 4; k++) place(eye, [X, y0 + k * D, Z], log(2)); assert.equal(settleAll(), 0);
  assert.equal(T.check({ k: 'log', q: 2, a: [X + 1, y0 + 2.1, Z + 1], b: [X + 1, y0 + 3.7, Z + 1] }), 'A wall is in the way', 'a post through the ceiling slab');
  assert.equal(T.check({ k: 'log', q: 2, a: [X + 1, y0 - .4, Z + 1], b: [X + 1, y0 + 1.2, Z + 1] }), 'A wall is in the way', 'or the floor');
  assert.ok(roofY(b, X, Z) === b.topY, 'towers have flat roofs');
});

test('a sharpened short log drives into the soil as a stake and stands; a blunt one would be buried', () => {
  reset(); const E = edge('house', [EDGE.WALL, EDGE.WINDOW]), eye = E.eye, g = w.heightAt(eye[0] + DX[E.d] * 1.5, eye[2] + DZ[E.d] * 1.5), to = [eye[0] + DX[E.d] * 1.6, g, eye[2] + DZ[E.d] * 1.6];
  const r = look(eye, to, { k: 'log', q: 2, n: 1, sp: 1 }); assert.equal(r.label, 'Drive it in as a stake'); assert.equal(r.why, null); const s = put(r.piece); assert.equal(s.earth, true, 'its foot is in the soil'); assert.ok(!s.up && !s.flat, 'it leans');
  assert.equal(T.check({ ...r.piece, sp: undefined }), 'It would be buried');
});

test('what a load costs: one log slows and loudens a step, two more so, eight planks weigh what two logs do', () => {
  const none = load([]), one = load([{ k: 'log', q: 4 }]), two = load([{ k: 'log', q: 4 }, { k: 'log', q: 4 }]), half = load([{ k: 'log', q: 2 }]), planks = load(Array.from({ length: 8 }, () => ({ k: 'plank', q: 4 })));
  assert.equal(none.slow, 0); assert.ok(half.slow < one.slow && one.slow < two.slow); assert.ok(one.step > 1 && two.step > one.step); assert.ok(two.max < one.max && one.max < 3.6); assert.deepEqual(planks, two);
});
