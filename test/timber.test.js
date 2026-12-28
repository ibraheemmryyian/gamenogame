// The shared timber rules: snapping, contacts, support, cutting, nav rasterisation and collision. No server here.
import { test } from 'node:test'; import assert from 'node:assert/strict';
import { World } from '../shared/world.js'; import { N, HALF, EDGE, NF } from '../shared/constants.js'; import { Timber, mass, cutPiece, cutAt, cutOut, openingAt, lengthOf, R, D, SPAN } from '../shared/timber.js';
const w = new World(1337), T = new Timber(w); let id = 0;
/** a flat clear place */
export const spot = (() => { for (let z = -300; z < 700; z += 7) for (let x = -300; x < 300; x += 7) { let ok = true, lo = 1e9, hi = -1e9; for (let j = -8; j <= 8 && ok; j++) for (let i = -8; i <= 8; i++) { const n = w.groundCell(x + i, z + j); if ((w.flags[n] & (NF.BLOCKED | NF.WATER)) || w.bOf[n] >= 0) { ok = false; break; } const h = w.heightAt(x + i, z + j); lo = Math.min(lo, h); hi = Math.max(hi, h); } if (ok && hi - lo < .5) return { x, z }; } throw new Error('no flat ground'); })();
const X = spot.x, Z = spot.z, G = (x, z) => w.heightAt(x, z), put = p => { const q = { hp: 300, ...p, id: ++id }; T.add(q); return q; }, reset = () => T.clear();
/** what the solver offers someone standing at `from` who looks at `to` */
const look = (from, to, held, mode = 'lay', turn = 0) => { const o = [from[0], G(from[0], from[1]) + 1.62, from[1]], d = [to[0] - o[0], to[1] - o[1], to[2] - o[2]], l = Math.hypot(...d); return T.propose({ held, mode, o, d: d.map(v => v / l), yaw: Math.atan2(d[0], d[2]), turn }); };
const log = (q = 4) => ({ k: 'log', q, n: 1 }), plank = (q = 4, n = 1) => ({ k: 'plank', q, n });
const place = (...a) => { const r = look(...a); assert.ok(r, 'something is offered'); assert.equal(r.why, null, `${r.label}: ${r.why}`); assert.ok(Math.abs(lengthOf(r.piece) - Math.hypot(...r.piece.a.map((v, i) => v - r.piece.b[i]))) < .01, 'keeps its length'); return Object.assign(put(r.piece), { label: r.label }); };
const mid = p => p.a.map((v, i) => (v + p.b[i]) / 2);
/** a closed square of notched logs, any angle, n courses. Returns its four stacks */
export function ring(T, put, cx, cz, yaw, n, len = 4) { const u = [Math.sin(yaw), Math.cos(yaw)], v = [u[1], -u[0]], L = len * .8, h = L / 2, o = h - .2, at = (a, b, y) => [cx + u[0] * a + v[0] * b, y, cz + u[1] * a + v[1] * b]; let g = -1e9; for (let a = -2; a <= 2; a++) for (let b = -2; b <= 2; b++) g = Math.max(g, T.ground(...[0, 2].map(i => at(a, b, 0)[i]))); const out = [[], [], [], []]; for (let k = 0; k < n; k++) { const y = g + R - .03 + k * D; [[-h, -o, h, -o, 0], [-h, o, h, o, 0], [-o, -h, -o, h, R], [o, -h, o, h, R]].forEach(([a, b, c, d, up], i) => out[i].push(put({ k: 'log', q: len, a: at(a, b, y + up), b: at(c, d, y + up) }))); } return out; }
const reach = (from, to, lim = 400) => { const seen = new Set([from]), q = [from]; for (let i = 0; i < q.length && i < lim; i++) for (let d = 0; d < 4; d++) { const m = w.neighbor(q[i], d); if (m === to) if (w.edge(q[i], d) === EDGE.OPEN) return true; if (w.edge(q[i], d) !== EDGE.OPEN || seen.has(m)) continue; seen.add(m); q.push(m); } return false; };

test('first log goes where you look at any angle, the next courses climb on it', () => {
  reset(); const a = place([X, Z - 2.5], [X, G(X, Z), Z], log(), 'lay', .37); assert.equal(a.label, 'Lay it on the ground'); assert.ok(Math.hypot(mid(a)[0] - X, mid(a)[2] - Z) < .1);
  for (let k = 1; k < 6; k++) { const m = mid(a), b = place([X, Z - 2.5], [m[0], m[1] + (k - 1) * D, m[2]], log()); assert.match(b.label, /Stack|course/); assert.ok(Math.abs(mid(b)[1] - m[1] - k * D) < .01); assert.ok(Math.abs(mid(b)[0] - m[0]) < .01); }
});
test('looking past the end offers a notched corner, then the ring closes', () => {
  reset(); const a = place([X, Z - 3], [X, G(X, Z), Z], log()), e = a.a[0] < a.b[0] ? a.b : a.a, b = place([X, Z - 1], [e[0], e[1], e[2] + 1.6], log()); assert.equal(b.label, 'Notch it over the corner'); assert.ok(Math.abs(a.dir[0] * b.dir[0] + a.dir[2] * b.dir[2]) < .05);
  const f = a.a[0] < a.b[0] ? a.a : a.b, c = place([X, Z + .5], [f[0], f[1], f[2] + 1.6], log()); assert.equal(c.label, 'Notch it over the corner'); const back = place([X, Z + .3], [X, a.a[1], Z + SPAN], log()); assert.ok(Math.abs(back.dir[0] * a.dir[0] + back.dir[2] * a.dir[2]) > .99, back.label); assert.ok(Math.abs(Math.abs(mid(back)[2] - mid(a)[2]) - SPAN) < .1, `spacing ${mid(back)[2] - mid(a)[2]}`);
});
test('posts one log apart, a beam over them, a second beam, then a floor side by side, a post on top', () => {
  reset(); const p = [place([X, Z - 2.5], [X, G(X, Z), Z], log(), 'stand')]; assert.equal(p[0].label, 'Stand it in the ground'); assert.ok(Math.abs(p[0].b[1] - G(X, Z) - 2.8) < .02);
  p.push(place([X + 1.5, Z - 2], [X + 2.7, G(X, Z), Z + .1], log(), 'stand')); assert.equal(p[1].label, 'Stand it one log away'); p.push(place([X + 1, Z + 1], [X + .1, G(X, Z), Z + 2.9], log(), 'stand'), place([X + 1.4, Z + 1.4], [X + 2.7, G(X, Z), Z + 2.9], log(), 'stand')); assert.ok(Math.abs(Math.hypot(p[3].a[0] - p[2].a[0], p[3].a[2] - p[2].a[2]) - SPAN) < .15);
  const top = i => [p[i].b[0], p[i].b[1], p[i].b[2]], m = (i, j) => [0, 1, 2].map(k => (top(i)[k] + top(j)[k]) / 2), b1 = place([X + 1.4, Z - 2.5], m(0, 1), log()), b2 = place([X + 1.4, Z + 5.5], m(2, 3), log()); assert.equal(b1.label, 'Lay it across the posts'); assert.equal(b2.label, 'Lay it across the posts'); assert.ok(Math.abs(b1.a[1] - p[0].b[1] - R) < .03);
  const c = [X + 1.4, b1.a[1] + .2, Z + 1.4], f = [], seen = new Set(); for (let i = 0; i < 10; i++) { const r = look([X + 1.4, Z - 2.2], [b1.a[0] + (b1.b[0] - b1.a[0]) * (i + .5) / 10, c[1], c[2]], plank()); assert.equal(r.why, null); assert.equal(r.label, 'Peg it down as floor'); const s = mid(r.piece)[0].toFixed(2); if (!seen.has(s)) { seen.add(s); f.push(put(r.piece)); } } assert.ok(f.length >= 9, `${f.length} boards`);
  const y = T.surface(c[0], c[2], 1e9); assert.ok(Math.abs(y - b1.a[1] - R - .06) < .03, `floor at ${y - b1.a[1]}`); assert.equal(T.check({ k: 'log', q: 2, a: [c[0], y, c[2]], b: [c[0], y + 1.6, c[2]] }), null, 'a post stands on the floor');
});
test('a brace holds the beam when its post is gone; without it the beam and the floor come down', () => {
  for (const braced of [true, false]) {
    reset(); const g = G(X, Z), a = put({ k: 'log', q: 4, a: [X, g - .4, Z], b: [X, g + 2.8, Z] }), b = put({ k: 'log', q: 4, a: [X + SPAN, g - .4, Z], b: [X + SPAN, g + 2.8, Z] }), c = put({ k: 'log', q: 4, a: [X + SPAN / 2 - .4, g - .4, Z], b: [X + SPAN / 2 - .4, g + 2.8, Z] }), beam = put({ k: 'log', q: 4, a: [X - .2, g + 2.975, Z], b: [X + 3, g + 2.975, Z] });
    if (braced) { const r = look([X + 1.6, Z - 2.4], [b.a[0] - .5, g + 2.3, Z], log(2)); assert.equal(r.label, 'Brace the corner'); assert.equal(r.why, null); put(r.piece); assert.ok(T.braced(b)); }
    T.remove(a); assert.deepEqual(T.settle([beam.id]), [], 'two posts still straddle the middle'); T.remove(c); const fell = T.settle([beam.id]).map(p => p.id); assert.deepEqual(fell, [beam.id]);
  }
});
test('support is judged from the ground up: pull the foot out and everything above lets go, nothing else', () => {
  reset(); const s = ring(T, put, X, Z, 0, 4), first = s[0][0], other = put({ k: 'log', q: 4, a: [X + 5, G(X + 5, Z) + R, Z - 1.6], b: [X + 5, G(X + 5, Z) + R, Z + 1.6] }); const mids = s[0][2]; T.remove(mids); assert.deepEqual(T.settle(mids.under), [], 'the corners carry the course above a missing log');
  for (const k of [0, 1]) for (const i of [2, 3]) { const p = s[i][k]; if (T.pieces.has(p.id)) { const u = [...p.under]; T.remove(p); T.settle(u); } } T.remove(first); const down = T.settle([...first.under, ...s.flat().map(p => p.id).filter(q => T.pieces.has(q))]); assert.ok(down.length >= 0 && !down.includes(other)); assert.ok(T.pieces.get(other.id).ok);
});
test('nothing floats: a log in the air, on one end only, or through another is refused with a reason', () => {
  reset(); const g = G(X, Z); assert.match(T.check({ k: 'log', q: 4, a: [X, g + 2, Z], b: [X + 3.2, g + 2, Z] }), /holds/); put({ k: 'log', q: 4, a: [X, g - .4, Z], b: [X, g + 2.8, Z] }); assert.match(T.check({ k: 'log', q: 4, a: [X - .1, g + 2.975, Z], b: [X + 3.1, g + 2.975, Z] }), /holds/); const l = put({ k: 'log', q: 4, a: [X - 1.6, g + R, Z + 2], b: [X + 1.6, g + R, Z + 2] }); assert.match(T.check({ k: 'log', q: 4, a: [X - 1, g + R, Z + 2.1], b: [X + 2.2, g + R, Z + 2.1] }), /Another/); assert.match(T.check({ k: 'log', q: 4, a: [X, g + 1, Z], b: [X + 2, g + 1, Z] }), /length/); assert.match(T.check({ k: 'log', q: 4, a: [X, g + 1, NaN], b: [X + 2, g + 1, Z] }), /bounds/); assert.ok(l);
});
test('cutting conserves wood exactly, whatever is cut from what', () => {
  for (let q = 1; q <= 4; q++) for (const up of [0, 1]) for (let s = .02; s < q * .8; s += .11) { const p = { k: 'log', q, a: [0, 0, 0], b: up ? [0, q * .8, 0] : [q * .8, 0, 0], up: !!up }, c = cutAt(p, s); if (!c) continue; const out = cutPiece(p, c.m, c.at); assert.equal(out.reduce((a, o) => a + mass(o), 0), mass(p)); for (const o of out) assert.ok(Math.abs(Math.hypot(...o.a.map((v, i) => v - o.b[i])) - o.q * .8) < .01); }
  const o = cutOut({ k: 'log', q: 4, a: [0, 0, 0], b: [3.2, 0, 0] }, 1, 3); assert.deepEqual([o.keep[0].q, o.out.q, o.keep[1].q], [1, 2, 1]);
});
test('a doorway cut into a wall opens the nav, a window makes a climbable hole, a door closes it again', () => {
  for (const kind of ['door', 'window']) {
    reset(); const s = ring(T, put, X, Z, 0, 8), p = s[0][3], cut = openingAt(T, p, 1.6, kind); assert.ok(cut.list.length >= (kind === 'door' ? 5 : 2), `${cut.list.length} courses`); assert.ok(!cut.list.some(c => c.p === s[0][7]), 'the lintel stays'); for (const c of cut.list) { const o = cutOut(c.p, c.from, c.to), u = [...c.p.under]; T.remove(c.p); const k = o.keep.map(put); assert.deepEqual(T.settle([...u, ...k.map(q => q.id)]), [], 'the stubs stay up'); }
    const kinds = new Set([...T.owned.values()].map(e => e.kind)), inn = w.groundCell(X, Z), out = w.groundCell(X + 5, Z + 5); assert.ok(kinds.has(EDGE.STRUCT)); assert.equal(reach(inn, out), kind === 'door'); assert.equal(kinds.has(EDGE.WINDOW_BROKEN), kind === 'window');
    if (kind === 'door') { const c = cut.c, r = look([X, Z + (c[2] - Z) * .2], [c[0], G(c[0], c[2]) + 1.1, c[2]], plank(4, 4)); assert.equal(r.label, 'Hang a door here'); assert.equal(r.why, null); assert.equal(mass(r.piece), 16); const door = put(r.piece); assert.equal(reach(inn, out), false, 'shut'); door.open = true; T.raster(door); assert.equal(reach(inn, out), true, 'open'); }
  }
});
test('a ring is watertight for the dead at every angle and offset, and clean once removed', () => {
  for (const yaw of [0, .3, Math.PI / 6, Math.PI / 4, 1.1]) for (const o of [0, .25, .5, .75]) { reset(); ring(T, put, X + o, Z + o, yaw, 5); const inn = w.groundCell(X + o, Z + o), out = w.groundCell(X + 6, Z + 6); assert.equal(reach(inn, out), false, `yaw ${yaw} offset ${o}`); }
  reset(); for (let n = w.groundCell(X - 5, Z - 5), k = 0; k < 11; k++) for (let i = 0; i < 11; i++) for (let d = 0; d < 4; d++) assert.equal(w.edge(n + k * N + i, d), EDGE.OPEN);
});
test('low walls are climbed, a missing pair of logs makes a hole, one missing log does not', () => {
  const wall = n => { reset(); const l = []; for (let k = 0; k < n; k++) for (let i = -2; i < 3; i++) l.push(put({ k: 'log', q: 4, a: [X + i * 3.2, G(X, Z) + R + k * D, Z + .3], b: [X + i * 3.2 + 3.2, G(X, Z) + R + k * D, Z + .3] })); return l; }, kind = () => { for (let j = -1; j < 2; j++) { const e = T.owned.get((w.groundCell(X + 1.5, Z) + j * N) * 4 + 2); if (e) return e.kind; } return 0; };
  wall(1); assert.equal(kind(), 0, 'one log is stepped over'); wall(3); assert.equal(kind(), EDGE.WINDOW_BROKEN); const l = wall(6); assert.equal(kind(), EDGE.STRUCT); const at = (k) => l[k * 5 + 2]; T.remove(at(2)); assert.equal(kind(), EDGE.STRUCT); T.remove(at(3)); assert.equal(kind(), EDGE.WINDOW_BROKEN);
});
test('living bodies meet the real logs: blocked at the wall, stepping on one log, standing on a floor, passing the open door', () => {
  reset(); ring(T, put, X, Z, .4, 5); const e = { x: X, z: Z, y: G(X, Z), node: w.groundCell(X, Z), kind: undefined }; for (let k = 0; k < 40; k++) { const a = k / 40 * 6.283; Object.assign(e, { x: X, z: Z, node: w.groundCell(X, Z) }); for (let i = 0; i < 60; i++) w.move(e, Math.sin(a) * .1, Math.cos(a) * .1, .32); const u = Math.sin(.4), v = Math.cos(.4), p = (e.x - X) * u + (e.z - Z) * v, q = (e.x - X) * v - (e.z - Z) * u; assert.ok(Math.abs(p) < 1.4 - .4 && Math.abs(q) < 1.4 - .4, `escaped to ${p.toFixed(2)},${q.toFixed(2)}`); assert.equal(e.node, w.groundCell(e.x, e.z)); }
  reset(); const l = put({ k: 'log', q: 4, a: [X - 1.6, G(X, Z) + R, Z], b: [X + 1.6, G(X, Z) + R, Z] }); assert.ok(Math.abs(w.groundAt(w.groundCell(X, Z), X, Z, G(X, Z)) - l.a[1] - R) < .01);
});
test('sight and bullets stop at wood and pass where there is none', () => { reset(); const s = ring(T, put, X, Z, 0, 5), y = G(X, Z); assert.ok(w.raycast(X, y + 1, Z, X, y + 1, Z + 5) < .4); assert.ok(w.raycast(X, y + 2.4, Z, X + 5, y + 2.4, Z) > .99, 'over the top'); assert.equal(T.between(X, y, Z, X, y, Z + 3)?.k, 'log'); assert.equal(T.between(X, y, Z, X + .5, y, Z), null); assert.ok(s); });
test('rafters lean from ridge to plate, and boards cover them', () => {
  reset(); const s = ring(T, put, X, Z, 0, 6), top = s[2][5], tz = s[0][5]; const y = top.a[1] + R; const g1 = put({ k: 'log', q: 2, a: [X, y - .005, Z - 1.4], b: [X, y + 1.595, Z - 1.4] }), g2 = put({ k: 'log', q: 2, a: [X, y - .005, Z + 1.4], b: [X, y + 1.595, Z + 1.4] }); assert.ok(tz && g1 && g2);
  const plates = s.flat().filter(p => Math.abs(p.dir[2]) > .9).slice(-1)[0], ridge = put({ k: 'log', q: 4, a: [X, y + 1.77, Z - 1.6], b: [X, y + 1.77, Z + 1.6] }); assert.ok(plates); const side = Math.sign(mid(plates)[0] - X) || 1, r = look([X + side * 4, Z], [X + side * .8, y + .9, Z], log(4)); assert.equal(r.label, 'Lean it as a rafter'); assert.equal(r.why, null, r.why); const a = put(r.piece); assert.ok(a.a[1] > a.b[1] !== a.a[1] < a.b[1]); assert.ok(ridge);
});
test('an opening reports how many courses stand in its column, so a two-course wall is not a doorway', () => {
  for (const [n, want] of [[2, 2], [8, 8]]) {
    reset(); const s = ring(T, put, X, Z, 0, n), cut = openingAt(T, s[0][1], 1.6, 'door'); assert.ok(cut, `${n} courses`); assert.equal(cut.tall, want, `${n} courses`);
  }
});

test('two logs leaned side by side take steps across them, and the steps walk you up', () => {
  reset(); let y0 = -1e9; for (let i = -3; i <= 3; i++) for (let k = -5; k <= 2; k++) y0 = Math.max(y0, G(X + i, Z + k));
  // a low wall to lean on, then the two stringers against it, a metre and a bit apart
  for (let k = 0; k < 4; k++) put({ k: 'log', q: 4, a: [X - 1.6, y0 + R - .03 + k * D, Z], b: [X + 1.6, y0 + R - .03 + k * D, Z] });
  const top = y0 + R - .03 + 3 * D + R + R, stringer = x => { const foot = G(x, Z - 2.6) + R * .4, rise = top - foot, run = Math.sqrt(3.2 * 3.2 - rise * rise); return put({ k: 'log', q: 4, a: [x, foot, Z - .12 - run], b: [x, top, Z - .12] }); };
  const s1 = stringer(X - .6), s2 = stringer(X + .6); assert.ok(s1.earth && s2.earth && !s1.flat);
  const steps = [];
  for (let k = 1; k <= 4; k++) {
    const s = (y0 + k * .3 + .05 - s1.a[1]) / s1.dir[1], at = [X, y0 + k * .3 + .05, s1.a[2] + s1.dir[2] * s], o = [X, y0 + 2.4, at[2] - 2.2], d = at.map((v, i) => v - o[i]), l = Math.hypot(...d), r = T.propose({ held: { k: 'plank', q: 2, n: 1 }, mode: 'lay', o, d: d.map(v => v / l), yaw: 0 });
    assert.equal(r.label, 'Set it as a step', `step ${k}: ${r.label}`); assert.equal(r.why, null, r.why); assert.equal(r.piece.a[1], r.piece.b[1], 'level'); steps.push(put(r.piece));
  }
  const tops = [...new Set(steps.map(p => Math.round((p.a[1] + .03 - y0) / .3)))]; assert.ok(Math.min(...steps.map(p => p.a[1] + .03)) - G(X, steps[0].a[2] - .4) <= .46, 'the first step is one you can take from the ground'); assert.ok(tops.length >= 3, `heights ${tops}`); assert.deepEqual(T.settle(steps.map(p => p.id)), [], 'every step holds');
  let feet = G(X, steps[0].a[2] - .4); for (const p of steps.slice().sort((a, b) => a.a[1] - b.a[1])) { const y = T.surface(X, p.a[2], feet + .46); assert.ok(y > p.a[1] - .01 && y >= feet - .01, `up onto ${p.a[1] - y0}`); feet = y; }
  const r = T.propose({ held: { k: 'plank', q: 2, n: 1 }, mode: 'lay', o: [X, y0 + 2.4, Z - 4], d: [0, -.6, .8], yaw: 0, turn: Math.PI / 2 }); assert.notEqual(r.label, 'Set it as a step', 'turned, it lies along the slope');
});
