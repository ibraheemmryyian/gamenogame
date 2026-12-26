// Community bases on the server: a crew shares its wood, a stranger's axe still only wears it down, the weight of a load, stakes, and timber against the map's own buildings.
import { test } from 'node:test'; import assert from 'node:assert/strict';
import { makeSim, run, spawn, teleport, flat, give } from '../server/game/testkit.mjs'; import { EDGE, N, DX, DZ, NF, SPEED } from '../shared/constants.js'; import { R, D, HP } from '../shared/timber.js'; import { baseKind } from '../shared/timber-world.js';
const F = flat(makeSim(), 100, 535, 9), G = (s, x, z) => s.world.heightAt(x, z), ok = e => assert.equal(e, null);
const L = (x, y, z, x2, y2, z2, q = 4) => ({ k: 'log', q, a: [x, y, z], b: [x2, y2, z2] });
const axe = p => { give(p, ['axe', 1]); p.slot = p.inv.findIndex(s => s?.[0] === 'axe'); return p; };
/** shoulder the piece and place it, as the client would */
const lay = (sim, p, P, sp) => { p.carry = [{ k: P.k, q: P.q, ...(sp ? { sp: 1 } : {}) }]; p.nextLay = 0; const e = sim.timber.handle(p, { t: 'tplace', p: P }); run(sim, .35); return e; };
const chat = (sim, p, text) => sim.players.chat(p, text);
const logAt = (sim, k) => { const g = G(sim, F.wx, F.wz) + R - .03 + k * D; return L(F.wx - 1.6, g, F.wz + .8, F.wx + 1.6, g, F.wz + .8); };
const newest = sim => [...sim.timber.T.pieces.values()].at(-1);
const take = (sim, p, q) => { p.nextLift = 0; return sim.timber.handle(p, { t: 'ttake', id: q.id }); };

test('a crew: only the invited join, members take and mend crew wood, those who leave lose it, and it survives a restart', () => {
  const sim = makeSim(), a = spawn(sim, 'Ann'), b = spawn(sim, 'Ben'), e = spawn(sim, 'Eve'); for (const p of [a, b, e]) teleport(sim, p, F.wx, F.wz - .6); run(sim, .3);
  assert.match(chat(sim, a, '/crew new Oak Hill'), /founded Oak Hill/); assert.match(chat(sim, e, '/crew join Oak Hill'), /Nobody asked/); assert.match(chat(sim, b, '/crew new oak hill'), /taken/);
  ok(lay(sim, a, logAt(sim, 0))); const first = newest(sim); assert.equal(first.cr, a.crew, 'built for the crew'); assert.match(take(sim, b, first), /not yours/, 'not before Ben is in');
  assert.match(chat(sim, a, '/crew invite Ben'), /Asked Ben/); assert.match(chat(sim, b, '/crew join Oak Hill'), /joined Oak Hill/); assert.ok(sim.players.allied(a.id, b.id)); assert.ok(sim.sent.some(m => m.t === 'crew' && m.to === b.id && m.crew?.members.length === 2));
  ok(lay(sim, a, logAt(sim, 1))); const second = newest(sim); ok(take(sim, b, second)); assert.equal(b.carry.length, 1, 'Ben shoulders the crew log'); b.carry = []; assert.match(take(sim, e, first), /not yours/, 'Eve is nobody to them');
  ok(lay(sim, b, logAt(sim, 1))); const bens = newest(sim); assert.equal(bens.cr, a.crew);
  const data = JSON.parse(JSON.stringify(sim.serialize())), back = makeSim({ data }), A = back.players.all.get(a.id), B = back.players.all.get(b.id); assert.equal(back.players.crewOf(A).name, 'Oak Hill'); assert.equal(back.timber.T.pieces.get(bens.id).cr, A.crew); assert.ok(back.players.allied(A.id, B.id));
  assert.match(chat(sim, b, '/crew leave'), /left Oak Hill/); assert.match(take(sim, b, bens), /not yours/, 'what Ben built for the crew stays the crew\'s'); ok(take(sim, a, bens)); a.carry = [];
  assert.match(chat(sim, b, '/crew kick Ann'), /Only whoever founded/); chat(sim, a, '/crew invite Ben'); chat(sim, b, '/crew join Oak Hill'); assert.match(chat(sim, a, '/crew kick Ben'), /Ben is out/); assert.ok(!sim.players.allied(a.id, b.id));
  assert.match(chat(sim, a, '/crew leave'), /left/); assert.equal(sim.players.crews.size, 0, 'the last one out ends the crew'); ok(take(sim, a, first)); a.carry = [];
});

test('a stranger\'s axe on crew wood only wears it down, as on anyone\'s', () => {
  const sim = makeSim(), a = spawn(sim, 'Ann'), e = axe(spawn(sim, 'Eve')); teleport(sim, a, F.wx, F.wz - .6); teleport(sim, e, F.wx, F.wz - .6); run(sim, .3); chat(sim, a, '/crew new Pines'); ok(lay(sim, a, logAt(sim, 0)));
  const q = newest(sim), loose = sim.timber.loose.size; for (let i = 0; i < 3; i++) { e.stamina = 100; e.nextSwing = 0; ok(sim.timber.handle(e, { t: 'tcut', id: q.id, m: 'cross', at: 2 })); run(sim, 1.1); }
  assert.equal(sim.timber.loose.size, loose, 'nothing to carry off'); assert.ok(q.hp < HP.log); assert.ok(sim.timber.T.pieces.has(q.id), 'still one log');
});

test('the load decides the pace: two logs hold you slower than one', () => {
  const sim = makeSim(), p = spawn(sim, 'Ann'); teleport(sim, p, F.wx, F.wz); const free = sim.players.maxSpeed(p); p.carry = [{ k: 'log', q: 4 }]; const one = sim.players.maxSpeed(p); p.carry.push({ k: 'log', q: 4 }); const two = sim.players.maxSpeed(p);
  assert.ok(two < one && one < free && one < SPEED.run, `${free} ${one} ${two}`);
});

test('sharpen a loose log with the axe, shoulder it, drive it in as a stake: it stands and bites what hits it', () => {
  const sim = makeSim(), p = axe(spawn(sim, 'Ann')); teleport(sim, p, F.wx, F.wz - 1); run(sim, .3); const g = G(sim, F.wx, F.wz + .4), [l] = [sim.timber._lay({ k: 'log', q: 2 }, F.wx, g + .5, F.wz + .4, 1.57)];
  for (let i = 0; i < 3; i++) { p.stamina = 100; p.nextSwing = 0; ok(sim.timber.handle(p, { t: 'tcut', id: l.id, m: 'spike' })); run(sim, 1.1); } assert.equal(sim.timber.loose.get(l.id).sp, 1, 'sharp');
  assert.match(sim.timber.handle(p, { t: 'tcut', id: l.id, m: 'spike' }), /sharp already/);
  const a = [F.wx, G(sim, F.wx, F.wz + .8) - .38, F.wz + .8], v = [0, Math.cos(.68), Math.sin(.68)], P = { k: 'log', q: 2, a, b: a.map((x, i) => +(x + v[i] * 1.6).toFixed(3)) };
  assert.ok(lay(sim, p, P) !== null, 'a blunt log will not go in'); ok(lay(sim, p, P, true)); const s = newest(sim); assert.equal(s.sp, 1); assert.equal(s.earth, true); assert.equal(sim.timber.T.settle([s.id]).length, 0);
});

test('logs barring a house door on the server: the door behind them will not open, and the dead break logs to get in', () => {
  const sim = makeSim(), w = sim.world; let E = null;
  for (const b of w.buildings) { if (b.type !== 'house' || E) continue; for (let x = 1; x < b.w - 1 && !E; x++) for (let z = 0; z < b.d && !E; z++) for (let d = 0; d < 4 && !E; d++) { const nx = x + DX[d], nz = z + DZ[d]; if (nx >= 0 && nz >= 0 && nx < b.w && nz < b.d) continue; const n = w.bnode(b, 0, x, z), m = (b.z + nz) * N + b.x + nx; let clear = w.edges[n * 4 + d] === EDGE.DOOR && w.bOf[m] < 0; for (let k = 1; k <= 3 && clear; k++) { const c = (b.z + z + DZ[d] * k) * N + b.x + x + DX[d] * k; if (w.flags[c] & (NF.BLOCKED | NF.WATER) || w.bOf[c] >= 0) clear = false; } if (clear) E = { b, n, d, m }; } }
  const p = spawn(sim, 'Ann'), ex = w.worldX(E.n) + DX[E.d] * .5, ez = w.worldZ(E.n) + DZ[E.d] * .5; teleport(sim, p, ex + DX[E.d] * 2, ez + DZ[E.d] * 2); run(sim, .3);
  const eye = [p.x, p.y + 1.62, p.z]; for (let k = 0; k < 8 && w.edges[E.n * 4 + E.d] !== EDGE.STRUCT; k++) { const to = [ex, E.b.baseY + .25 + k * D, ez], d = to.map((v, i) => v - eye[i]), l = Math.hypot(...d), r = sim.timber.T.propose({ held: { k: 'log', q: 2, n: 1 }, mode: 'lay', o: eye, d: d.map(v => v / l), yaw: Math.atan2(d[0], d[2]) }); assert.equal(r?.why, null, r?.label); ok(lay(sim, p, r.piece)); }
  assert.equal(w.edges[E.n * 4 + E.d], EDGE.STRUCT); assert.equal(baseKind(w, E.n, E.d), EDGE.DOOR);
  assert.ok(sim.loot.setDoor(E.n, E.d, true, p.id) === false, 'the door behind the logs does not swing'); const prov = sim.horde.provider; assert.ok(prov.edgeHp(E.n, E.d) > 0, 'the dead meet the logs'); const before = sim.timber.T.pieces.size; for (let i = 0; i < 40; i++) prov.hitEdge(E.n, E.d, 60, 0); run(sim, 2);
  assert.ok(sim.timber.T.pieces.size < before, 'and break them');
});
