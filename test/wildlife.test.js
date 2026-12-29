// Animals and birds end to end: where they live, what frightens them, how they give people away, hunting, saving.
import { test } from 'node:test'; import assert from 'node:assert/strict';
import { makeSim, run, spawn, teleport, flat, give, count } from '../server/game/testkit.mjs'; import { Horde } from '../server/sim/horde.js';
import { habitat, PREY0 } from '../server/game/wildlife.js'; import { BEAST, BIRD, BIRDS, CRY, SPECIES, TRACE, SHY, flightAt } from '../shared/wildlife.js'; import { NF, ZS } from '../shared/constants.js';

const sent = (sim, t, f = () => true) => sim.sent.filter(m => m.t === t && f(m));
/** a world with nothing wild in it but one group (or flock) on flat ground, and one player some way off */
function stage(kind, d = 60, n = 3) {
  const sim = makeSim(), W = sim.wild, F = flat(sim, 100, 535, 9), A = spawn(sim, 'Ann'); A.connected = true; W.shy = 0; W.groups.length = 0; W.flocks.length = 0; teleport(sim, A, F.wx + d, F.wz); let g = null, f = null;
  if (BIRDS[kind]) { f = { id: 900, kind, n, hx: F.wx, hz: F.wz, x: F.wx, z: F.wz, y: sim.world.heightAt(F.wx, F.wz), s: BIRD.FEED, r: 3, awake: true, until: 1e9, nervous: 0, ver: 1 }; W.flocks.push(f); }
  else { g = { id: 901, kind, hx: F.wx, hz: F.wz, x: F.wx, z: F.wz, cap: n, n, grow: 0, awake: false }; W.groups.push(g); W._rouse(g, sim.time); }
  return { sim, W, F, A, g, f, kin: () => W._kin(g), dist: a => Math.hypot(a.x - A.x, a.z - A.z) };
}
/** walk a player towards a point: speed decides how loud they are */
const walk = (sim, p, x, z, v, secs, crouch = false) => run(sim, secs, () => { const d = Math.hypot(x - p.x, z - p.z); p.crouch = crouch; p.speed = v; if (d > .5) { sim.world.move(p, (x - p.x) / d * v * .05, (z - p.z) / d * v * .05); p.y = sim.world.heightAt(p.x, p.z); } p.trail = { x: p.x, z: p.z, t: sim.time + 9 }; });

test('what lives where follows from the land, on a map of any size', () => {
  const kinds = q => habitat({ trees: 0, paved: 0, water: 0, houses: 0, ...q }).map(e => e[0]);
  assert.ok(kinds({ trees: 200 }).includes('deer')); assert.ok(!kinds({ trees: 200 }).includes('pigeon')); assert.ok(kinds({ paved: .6 }).includes('rat')); assert.ok(!kinds({ paved: .6 }).includes('deer')); assert.ok(kinds({ water: .5 }).includes('duck'));
  const { wild: W, world: w } = makeSim(), a = makeSim().wild; assert.deepEqual(W.groups.map(g => [g.kind, g.hx, g.n]), a.groups.map(g => [g.kind, g.hx, g.n]), 'the same on every start');
  for (const k of Object.keys(SPECIES)) assert.ok(W.groups.some(g => g.kind === k), `somewhere there is a ${k}`); for (const k of Object.keys(BIRDS)) assert.ok(W.flocks.some(f => f.kind === k), `somewhere there is a flock: ${k}`);
  for (const g of W.groups) { const n = w.groundCell(g.hx, g.hz); assert.ok(w.bOf[n] < 0 && !(w.flags[n] & (NF.BLOCKED | NF.WATER))); assert.ok(!W._lived(g.hx, g.hz, 30), 'nothing wild lives in a settlement'); }
  for (const f of W.flocks) if (f.kind === 'duck') assert.ok(w.flags[w.groundCell(f.hx, f.hz)] & NF.WATER, 'ducks live on the water');
});

test('animals exist only near somebody, and never appear beside them', () => {
  const sim = makeSim(), A = spawn(sim, 'Ann'), W = sim.wild; A.connected = true; const g = W.groups.find(q => q.kind === 'deer'); teleport(sim, A, g.hx + 20, g.hz); run(sim, 2); assert.ok(!g.awake, 'too close to appear unseen');
  teleport(sim, A, g.hx + (g.hx > 0 ? -170 : 170), g.hz); run(sim, 2); assert.ok(g.awake); assert.equal(W._kin(g).length, g.n);
  teleport(sim, A, g.hx > 0 ? -700 : 700, g.hz > 0 ? -700 : 700); run(sim, 2); assert.ok(!g.awake); assert.equal(W._kin(g).length, 0);
});

test('deer: a runner scares them from far away, somebody creeping gets close', () => {
  const far = stage('deer', 60); walk(far.sim, far.A, far.F.wx, far.F.wz, 5.5, 5); assert.ok(far.kin().some(a => a.st === BEAST.RUN), 'they are off'); assert.ok(Math.min(...far.kin().map(far.dist)) > 30, 'and stay away'); assert.ok(sent(far.sim, 'sound', m => m.k === 'deer_alarm').length, 'one of them barks');
  const near = stage('deer', 24); walk(near.sim, near.A, near.F.wx, near.F.wz, 1.4, 8, true); assert.ok(near.kin().every(a => a.st !== BEAST.RUN)); assert.ok(Math.min(...near.kin().map(near.dist)) < 20, 'close enough for a bow');
});

test('a gunshot empties the wood: deer run and birds go up, even far off', () => {
  const { sim, A, kin } = stage('deer', 90); run(sim, 1); assert.ok(kin().every(a => a.st !== BEAST.RUN)); sim.noise(A.x, A.y + 1, A.z, 'rifle', { by: A.id }); run(sim, 1); assert.ok(kin().every(a => a.st === BEAST.RUN));
  const B = stage('starling', 90, 20); B.sim.noise(B.A.x, B.A.y + 1, B.A.z, 'rifle', { by: B.A.id }); assert.equal(B.f.s, BIRD.FLY); assert.ok(!B.sim.horde.heard.some(h => h.kind === 'birds_up'), 'the dead heard the shot; the birds tell them nothing new');
});

test('birds put up by running feet tell the dead where to look; creeping past does not', () => {
  const { sim, A, F, f } = stage('starling', 40, 20); walk(sim, A, F.wx, F.wz, 5.5, 4); assert.equal(f.s, BIRD.FLY); assert.equal(f.up, 1); const h = sim.horde.heard.find(q => q.kind === 'birds_up'); assert.ok(h); assert.equal(h.r, CRY.birds_up); assert.ok(Math.hypot(h.x - F.wx, h.z - F.wz) < 5, 'the noise is where the birds were'); assert.ok(sent(sim, 'flock', m => m.id === f.id && m.s === BIRD.FLY && m.up).length); assert.ok(sent(sim, 'sound', m => m.k === 'birds_up').length);
  run(sim, f.dur + 1); assert.notEqual(f.s, BIRD.FLY, 'they come down again'); assert.ok(Math.hypot(f.x - F.wx, f.z - F.wz) > 25, 'somewhere else');
  const q = stage('starling', 14, 20); walk(q.sim, q.A, q.F.wx + 8, q.F.wz, 1.2, 5, true); assert.equal(q.f.s, BIRD.FEED); assert.ok(!q.sim.horde.heard.some(e => e.kind === 'birds_up'));
});

test('the dead put birds up too, but are not called by it', () => { const { sim, F, f } = stage('crow', 120, 5); sim.horde.put(F.wx + 3, F.wz, ZS.WANDER); run(sim, 1); assert.equal(f.s, BIRD.FLY); assert.ok(!sim.horde.heard.some(h => h.kind === 'birds_up')); assert.ok(sent(sim, 'sound', m => m.k === 'birds_up').length, 'players hear it'); });

test('a flight goes from where the flock was to where it lands, and never through the ground', () => {
  const f = { kind: 'crow', x0: 0, y0: 5, z0: 0, x: 100, y: 20, z: 40 }; assert.deepEqual(flightAt(f, 0), { x: 0, y: 5, z: 0 }); const e = flightAt(f, 1); assert.ok(Math.abs(e.x - 100) + Math.abs(e.y - 20) + Math.abs(e.z - 40) < 1e-9); assert.ok(flightAt(f, .5).y > 20);
});

test('a boar warns, then charges; walk away in time and it lets you', () => {
  const { sim, A, F } = stage('boar', 5, 1); run(sim, 1); assert.ok(sent(sim, 'sound', m => m.k === 'boar_grunt').length, 'it grunts first'); assert.equal(A.hp, 100); run(sim, 5); assert.ok(A.hp < 90 && A.hp > 60, `one hit, not a mauling: ${A.hp}`); assert.ok(sent(sim, 'hurt').length); const hp = A.hp;
  run(sim, 4); assert.ok(A.hp >= hp - 3, 'then it runs off'); const b = stage('boar', 25, 1); run(b.sim, 8); assert.equal(b.A.hp, 100, 'keep your distance and nothing happens'); assert.ok(F);
});

test('while the animals are plain shapes, none comes near enough to see it, and none bites', () => {
  const near = (kind, d, n, hp = 100) => { const q = stage(kind, d, n); q.W.shy = SHY; q.A.hp = hp; let low = 1e9; run(q.sim, 2); run(q.sim, 25, () => { for (const a of q.kin()) if (a.st !== BEAST.RUN) low = Math.min(low, q.dist(a)); }); return { ...q, low }; };
  for (const [kind, d, n, hp] of [['dog', 30, 4, 100], ['dog', 30, 4, 35], ['boar', 14, 2, 100], ['fox', 14, 1, 100]]) { const q = near(kind, d, n, hp); assert.ok(q.low > SHY - 1.6, `${kind} stood ${q.low.toFixed(1)} m away`); assert.ok(q.A.hp >= hp - 1, `${kind} did not bite`); if (kind === 'dog') assert.ok(q.sim.horde.heard.some(h => h.kind === 'dog_bark'), 'it still gives you away'); }
});

test('dogs bark at you from a distance, which the dead hear, and come in when you are hurt', () => {
  const { sim, A, dist, kin } = stage('dog', 30, 4); run(sim, 14); assert.ok(sim.horde.heard.filter(h => h.kind === 'dog_bark').length >= 2, 'barking'); assert.equal(A.hp, 100, 'nobody bites a healthy person who stands still'); assert.ok(Math.min(...kin().map(dist)) > 4); A.hp = 40; run(sim, 12); assert.ok(A.hp < 34, `bitten: ${A.hp}`);
  const hp = A.hp; sim.noise(A.x, A.y + 1, A.z, 'pistol', { by: A.id }); A.bleed = 0; run(sim, 5); assert.ok(A.hp >= hp - 9, 'a shot drives them off'); assert.ok(Math.min(...kin().map(dist)) > 15);
});

test('hunting: a bullet, a blood trail, a body, a knife; crows find what is left', () => {
  const { sim, W, A, kin, F, g } = stage('deer', 45); give(A, ['pistol', 1, { mag: 15 }]); const D = kin()[0], ey = A.y + 1.62; for (const o of kin()) if (o !== D) { W.beasts.delete(o.id); g.n--; } g.cap = 1;
  D.want = D.speed = 0; const dx = D.x - A.x, dy = D.y + .8 - ey, dz = D.z - A.z, l = Math.hypot(dx, dy, dz), shoot = () => sim.combat.shoot(A, 'pistol', false, [A.x, ey, A.z], [(D.x - A.x) / l, dy / l, (D.z - A.z) / l], { spread: 0 });
  assert.equal(shoot().what, 'actor'); assert.ok(D.hp < 70 && D.alive); assert.ok(sent(sim, 'hitmark', m => m.to === A.id).length); run(sim, 5); assert.equal(D.st, BEAST.RUN); const trail = [...W.traces.values()].filter(T => T.kind === TRACE.BLOOD); assert.ok(trail.length >= 3, 'it can be followed'); assert.ok(sent(sim, 'trace', m => m.kind === 'blood').length);
  W.hurt(D, 500, A.id); const T = [...W.traces.values()].find(q => q.kind === TRACE.CARCASS && q.k === 'deer'); assert.ok(T); assert.equal(g.n, 0); assert.equal(W.interact(A, T.id), 'Too far away'); teleport(sim, A, T.x, T.z); A.inv = A.inv.map(s => s && s[0] === 'knife' ? null : s); assert.match(W.interact(A, T.id), /knife/); give(A, ['knife', 1]);
  const meat = count(A.inv, 'raw_meat'); assert.equal(W.interact(A, T.id), null); run(sim, 4.3); assert.equal(count(A.inv, 'raw_meat'), meat + SPECIES.deer.meat[1]); assert.equal(W.interact(A, T.id), 'Nothing left on it');
  teleport(sim, A, T.x + 80, T.z); W.flocks.push({ id: 950, kind: 'crow', n: 5, hx: F.wx, hz: F.wz, x: T.x + 60, z: T.z + 60, y: 30, s: BIRD.PERCH, r: 3, awake: true, until: 1e9, nervous: 0, ver: 1 }); run(sim, 16); const crow = W.flocks[0]; assert.equal(crow.s, BIRD.CIRCLE); assert.ok(Math.hypot(crow.x - T.x, crow.z - T.z) < 2, 'over the body');
});

test('the real horde hunts a wounded animal and leaves a healthy one alone', () => {
  const go = hurt => { const sim = makeSim({ Horde }), A = spawn(sim, 'Ann'), F = flat(sim, 100, 535, 9); A.connected = true; teleport(sim, A, F.wx + 95, F.wz); const W = sim.wild, w = sim.world; W.shy = 0; W.groups.length = 0; W.flocks.length = 0; const g = { id: 9, kind: 'boar', hx: F.wx, hz: F.wz, x: F.wx, z: F.wz, cap: 1, n: 1, awake: false }; W.groups.push(g); W._rouse(g, 0); const a = W._kin(g)[0]; W._think = W._bolt = () => {}; a.want = 0; if (hurt) a.bleed = 1;
    const h = sim.horde; let k = 0; for (let i = 0; i < h.count && k < 6; i++) if (w.bOf[h.node[i]] < 0 && h.state[i] === ZS.WANDER) { const n = w.groundCell(F.wx + 14 + k, F.wz + k - 3); h.node[i] = n; h.x[i] = w.worldX(n); h.z[i] = w.worldZ(n); h.y[i] = w.heightAt(h.x[i], h.z[i]); h.yaw[i] = -Math.PI / 2; h.herd[i] = -1; h.sp.put(i, n, h.x[i], h.z[i]); k++; }
    run(sim, 45); return { sim, a }; };
  const { sim, a } = go(true); assert.ok(!a.alive, 'they brought it down'); assert.ok([...sim.wild.traces.values()].some(T => T.kind === TRACE.CARCASS)); assert.ok(sim.horde.actors.size <= 2 && !sim.horde.actors.has(PREY0 + a.id)); assert.ok(go(false).a.alive);
});

test('saving keeps who is left and what lies on the ground; animals come back slowly', () => {
  const sim = makeSim(), W = sim.wild, g = W.groups.find(q => q.kind === 'deer'); g.n = 1; g.grow = 500; W.carcass('boar', 10, sim.world.heightAt(10, 10), 10, 1); const b = makeSim({ data: JSON.parse(JSON.stringify(sim.serialize())) }), h = b.wild.groups.find(q => q.id === g.id); assert.equal(h.n, 1); assert.ok([...b.wild.traces.values()].some(T => T.k === 'boar' && T.left));
  const A = spawn(b, 'Ann'); A.connected = true; b.time = 501; b.wild._wake([A], 501); assert.equal(h.n, 2); const old = JSON.parse(JSON.stringify(sim.serialize())); delete old.wild; delete old.happen; assert.ok(makeSim({ data: old }), 'a save from before animals still loads');
});

test('what one client is told: a full list of animals near it, each flock and trace once, and again after rejoining', () => {
  const { sim, A, W, kin } = stage('deer', 60); W.traces.clear(); W.bleedOn(A.x + 5, A.y, A.z, 1); sim.sent.length = 0; run(sim, 2); const f = sent(sim, 'fauna'); assert.ok(f.length >= 9 && f.length <= 11, `${f.length} in two seconds`); const m = f.at(-1); assert.equal(m.a.length, kin().length * 7); assert.ok(m.a.every(Number.isInteger)); assert.ok(Math.abs(m.a[2] / 10 - kin()[0].x) < 3);
  assert.equal(sent(sim, 'trace').length, 1); sim.wild.forget(A.id); run(sim, 1); assert.equal(sent(sim, 'trace').length, 2); W.groups.length = 0; W.beasts.clear(); sim.sent.length = 0; run(sim, 1); assert.equal(sent(sim, 'fauna').length, 1, 'one empty list, then silence');
});
