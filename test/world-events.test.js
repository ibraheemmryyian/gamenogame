// World events end to end: the helicopter drop and its crate, the crash, the ceasefire, the herd, the tower lockbox,
// the director that schedules them, and saving in the middle of one.
import { test } from 'node:test'; import assert from 'node:assert/strict';
import { makeSim, run, spawn, teleport, flat, count } from '../server/game/testkit.mjs'; import { Horde } from '../server/sim/horde.js';
import { ZS } from '../shared/constants.js'; import { NOISE } from '../shared/noise.js'; import { PRY_S, legPos } from '../shared/events.js'; import { parse } from '../server/game/validate.js';
import { PLAN, dirName } from '../server/game/events.js';

const reload = sim => makeSim({ data: JSON.parse(JSON.stringify(sim.serialize())) });
const sent = (sim, t, f = () => true) => sim.sent.filter(m => m.t === t && f(m));
/** a drop on flat ground, with nobody near it */
function dropAt(sim, opts = {}) { const F = flat(sim, 100, 535, 9), E = sim.events.start('drop', { x: F.wx, z: F.wz, crash: false, ...opts }); assert.ok(E, 'the drop found its spot'); return { E, F }; }
const landed = (sim, E) => run(sim, 40 + E.land + .2);

test('a supply drop: radio warning, a loud helicopter on its way in, a flare that keeps calling, a crate the first one pries open', () => {
  const sim = makeSim(), A = spawn(sim, 'Ann'), B = spawn(sim, 'Bob'), { E } = dropAt(sim); teleport(sim, A, E.gx + 1, E.gz); teleport(sim, B, E.gx - 1, E.gz);
  assert.equal(E.phase, 'radio'); assert.match(E.text, /helicopter/); assert.ok(Math.hypot(E.x - E.gx, E.z - E.gz) <= E.r, 'the radio gives an area, not the spot'); assert.ok(sent(sim, 'event', m => m.id === E.id && m.all).length, 'everyone hears the radio');
  assert.equal(sim.events.interact(A, E.id), 'It has not landed yet');
  run(sim, 40.5); assert.equal(E.phase, 'inbound'); const heli = sim.horde.heard.filter(h => h.kind === 'helicopter'); assert.ok(heli.length >= 1);
  run(sim, E.land - .5); const path = sim.horde.heard.filter(h => h.kind === 'helicopter'); assert.ok(path.length >= 3, `${path.length} rotor noises`); assert.equal(path[0].r, NOISE.helicopter);
  assert.ok(Math.hypot(path.at(-1).x - E.gx, path.at(-1).z - E.gz) < Math.hypot(path[0].x - E.gx, path[0].z - E.gz) - 40, 'the noise comes closer along the path');
  run(sim, 1); assert.equal(E.phase, 'down'); assert.equal(E.x, E.gx); assert.equal(E.r, 0, 'the exact spot once it is down');
  run(sim, 13); const flares = sim.horde.heard.filter(h => h.kind === 'flare'); assert.ok(flares.length >= 3 && flares.length <= 5, `${flares.length} flare calls`); assert.equal(flares[0].r, NOISE.flare);
  const before = sim.loot.drops.size; assert.equal(sim.events.interact(A, E.id), null); assert.ok(A.busy); assert.ok(sent(sim, 'pry', m => m.to === A.id).length);
  run(sim, PRY_S.drop - 1); assert.ok(!E.open, 'prying takes time'); assert.ok(sim.horde.heard.filter(h => h.kind === 'crate_pry').length >= 3, 'prying is heard');
  run(sim, 1.2); assert.ok(E.open); assert.equal(E.phase, 'open'); assert.equal(E.by, A.id); assert.ok(sim.loot.drops.size >= before + 4, 'the crate spills its load'); assert.match(E.text, /Ann/);
  assert.equal(sim.events.interact(B, E.id), 'Already open');
  run(sim, 95); assert.ok(!sim.events.list.has(E.id)); assert.ok(sent(sim, 'eventGone', m => m.id === E.id).length);
});

test('a hit stops the prying, and so does walking off', () => {
  const sim = makeSim(), A = spawn(sim, 'Ann'), { E } = dropAt(sim); landed(sim, E); teleport(sim, A, E.x + 1, E.z);
  assert.equal(sim.events.interact(A, E.id), null); run(sim, 2); sim.combat.hurt(A, 4, { kind: 'bite' }); assert.equal(A.busy, null); run(sim, PRY_S.drop); assert.ok(!E.open);
  teleport(sim, A, E.x + 8, E.z); assert.equal(sim.events.interact(A, E.id), 'Too far away');
});

test('one helicopter in five goes down: an explosion, a fire, and the crate still in the wreck', () => {
  const sim = makeSim(), { E } = dropAt(sim, { crash: true }); assert.equal(E.legs.length, 1, 'it never leaves'); landed(sim, E);
  assert.equal(E.phase, 'down'); assert.ok(sim.horde.heard.some(h => h.kind === 'explosion')); assert.ok(sim.combat.fires.length >= 1); assert.ok(sent(sim, 'boom').length); assert.match(E.text, /went down/);
});

test('the ceasefire: nobody can hurt anyone inside, the one who tries is named and loses it, rations once each', () => {
  const sim = makeSim(), A = spawn(sim, 'Ann'), B = spawn(sim, 'Bob'); for (const p of [A, B]) p.connected = true; const E = sim.events.start('truce', { site: 'farm' });
  assert.ok(E); assert.match(E.name, /Aldous Farm/); teleport(sim, A, E.x + 3, E.z); teleport(sim, B, E.x - 3, E.z); const water = count(B.inv, 'water'); run(sim, 1);
  assert.equal(count(B.inv, 'water'), water + 1, 'a relief ration'); assert.ok(sent(sim, 'toast', m => m.to === B.id && /Nobody can hurt you/.test(m.text)).length);
  sim.combat.hurt(B, 30, { by: A.id, kind: 'bullet' }); assert.equal(B.hp, 100, 'the ceasefire holds'); assert.deepEqual(E.broken, [A.id]); assert.ok(sent(sim, 'toast', m => /Ann broke the ceasefire/.test(m.text)).length);
  sim.combat.hurt(B, 30, { by: A.id, kind: 'bullet' }); assert.equal(B.hp, 100, 'still not on the innocent'); sim.combat.hurt(A, 30, { by: B.id, kind: 'bullet' }); assert.equal(A.hp, 70, 'fair game');
  sim.combat.hurt(B, 10, { kind: 'bite' }); assert.equal(B.hp, 90, 'the dead have not agreed to anything'); B.bleed = 0;
  teleport(sim, B, E.x + E.r + 40, E.z); run(sim, 1); assert.ok(sent(sim, 'toast', m => m.to === B.id && /left the ceasefire/.test(m.text)).length); teleport(sim, B, E.x, E.z + 2); run(sim, 1); assert.equal(count(B.inv, 'water'), water + 1, 'one ration each');
  run(sim, 300); assert.ok(!sim.events.list.has(E.id)); const hp = B.hp; sim.combat.hurt(B, 10, { by: A.id, kind: 'melee' }); assert.equal(B.hp, hp - 10, 'over');
});

test('a herd walks across the map past the player, and the idle dead in its way go with it', () => {
  const sim = makeSim({ Horde }), h = sim.horde, A = spawn(sim, 'Ann');
  // pick a start with plenty of outdoor wanderers about, and a target 400 m off
  let S = null; for (let k = 0; k < h.count && !S; k += 97) if (h.state[k] === ZS.WANDER && sim.world.bOf[h.node[k]] < 0) { const x = h.x[k], z = h.z[k], tx = x > 0 ? x - 400 : x + 400; let n = 0; h.queryRadius(x, z, 200, i => { if (h.state[i] === ZS.WANDER && sim.world.bOf[h.node[i]] < 0) n++; }); if (n >= 25 && Math.abs(tx) < 690) S = { x, z, tx, tz: z }; }
  assert.ok(S, 'somewhere with wanderers'); teleport(sim, A, S.tx, S.tz + 60);
  const E = sim.events.start('herd', S); assert.ok(E); assert.match(E.text, /herd/); run(sim, 1); assert.ok(E.pulled >= 20, `pulled ${E.pulled}`);
  const near = () => { let n = 0; h.queryRadius(S.x + (S.tx - S.x) * .3, S.z, 90, i => { if (h.state[i] !== ZS.DEAD) n++; }); return n; }, before = near();
  run(sim, 150); assert.ok(Math.hypot(E.x - S.x, E.z - S.z) > 140, 'the front moves'); assert.ok(near() > before, `more dead along the way (${before} -> ${near()})`);
  assert.ok(sent(sim, 'sound', m => m.k === 'herd').length >= 10, 'you hear it coming');
});

test('a lockbox high in a downtown tower: a long pry, and half of them answer with a siren', () => {
  const sim = makeSim(), A = spawn(sim, 'Ann'), E = sim.events.start('stash'); assert.ok(E); const b = sim.world.buildings[E.b];
  assert.ok(b.type === 'tower' || b.type === 'highrise'); assert.ok(E.floor >= 2); assert.ok(E.y > sim.world.heightAt(E.x, E.z) + 6, 'up the stairs'); assert.match(E.text, new RegExp(`floor ${E.floor + 1}`));
  sim.players._place(A, E.node); E.wired = true; assert.equal(sim.events.interact(A, E.id), null); run(sim, PRY_S.stash - 1); assert.ok(!E.open); run(sim, 1.5); assert.ok(E.open);
  run(sim, 10); const s = sim.horde.heard.filter(q => q.kind === 'siren'); assert.ok(s.length >= 4, `${s.length} siren calls`); assert.equal(s[0].r, NOISE.siren); assert.ok(sent(sim, 'toast', m => m.to === A.id && /siren/.test(m.text)).length);
});

test('the director starts events only while someone is playing, one of each kind at a time', () => {
  const quiet = makeSim(); spawn(quiet, 'Ann').connected = false; run(quiet, PLAN.drop[0][1] + 30); assert.equal(quiet.events.started, 0, 'nobody online, nothing happens');
  const sim = makeSim(), A = spawn(sim, 'Ann'); A.hp = 1e9; run(sim, PLAN.drop[0][1] + 5); assert.ok(sim.events.started >= 1); const kinds = [...sim.events.list.values()].map(E => E.kind); assert.equal(new Set(kinds).size, kinds.length);
  run(sim, 120); for (const E of sim.events.list.values()) assert.ok(E.kind !== 'drop' || E.phase !== 'radio' || E.t0 > sim.time - 40);
});

test('saving in the middle of a drop: the crate is still there after a restart and still opens; old saves load', () => {
  let sim = makeSim(); const { E } = dropAt(sim); landed(sim, E); sim = reload(sim); const R = sim.events.list.get(E.id); assert.ok(R); assert.equal(R.phase, 'down');
  const A = spawn(sim, 'Ann'); teleport(sim, A, R.x + 1, R.z); assert.equal(sim.events.interact(A, R.id), null); run(sim, PRY_S.drop + .5); assert.ok(R.open);
  const d = JSON.parse(JSON.stringify(sim.serialize())); delete d.events; assert.equal(makeSim({ data: d }).events.list.size, 0);
});

test('wire: the client may ask to pry, views carry what a client needs to fly the helicopter itself', () => {
  assert.ok(parse(JSON.stringify({ t: 'interact', kind: 'event', id: 7 })).msg); const sim = makeSim(), { E } = dropAt(sim); run(sim, 41);
  const v = sim.events.views().find(q => q.id === E.id); assert.equal(v.kind, 'drop'); assert.ok(v.legs.length === 2 && v.at > 0 && v.alt > 0); const q = legPos(v.legs, v.at); assert.ok(Number.isFinite(q.x) && Number.isFinite(q.yaw));
  assert.equal(legPos(v.legs, 1e6).done, true); assert.equal(dirName(0, 0, 0, -10), 'north'); assert.equal(dirName(0, 0, 10, 0), 'east');
});
