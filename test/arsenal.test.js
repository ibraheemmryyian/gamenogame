// The arsenal: every weapon is complete, rounds and attachments change a gun the same way on server and client,
// noise is the price, rounds go through bodies, shell-by-shell reloads, and the server refuses what does not fit.
import { test } from 'node:test'; import assert from 'node:assert/strict';
import { makeSim, run, spawn, teleport, give, flat, count } from '../server/game/testkit.mjs'; import { eyeY } from '../server/game/combat.js';
import { ITEMS, LOOT } from '../shared/items.js'; import { NOISE } from '../shared/noise.js'; import { TIER } from '../shared/loot.js';
import { stats, canFit, falloff, reloadTime, loadedAfter, nextRound, WEAPON_HEAD, WEAPON_TAIL, ATTACH, AMMO } from '../shared/weapons.js';
import { ARMS } from '../shared/arms.js'; import { RECIPES as SOUNDS } from '../client/src/audio/synth.js'; import { Hands } from '../client/src/player.js';

const NEW = WEAPON_TAIL.map(d => d.id);
test('every weapon has its numbers, its noise, its sound, its rarity and its place in the world', () => {
  const ids = Object.keys(ITEMS); assert.deepEqual(ids.slice(0, WEAPON_HEAD.length), WEAPON_HEAD.map(d => d.id), 'older items keep their places');
  assert.deepEqual(ids.slice(-NEW.length), NEW, 'the arsenal comes after everything older'); assert.ok(ids.indexOf('schematic') < ids.indexOf(NEW[0]));
  const found = new Set(Object.values(LOOT).flat().map(e => e[0]));
  for (const d of Object.values(ITEMS)) {
    if (d.kind === 'weapon') { for (const k of ['cal', 'ammo', 'mag', 'dmg', 'rpm', 'range', 'spread', 'reload', 'noise', 'wear', 'handling', 'mounts']) assert.ok(d[k] !== undefined, `${d.id}.${k}`); assert.equal(AMMO[d.ammo]?.cal, d.cal, `${d.id} takes its own round`); if (d.load === 'single') assert.ok(d.per > 0, d.id); }
    if (d.kind === 'weapon' || d.kind === 'melee') { assert.ok(d.wear > 0, `${d.id} wears`); const n = d.noise || 'melee'; assert.ok(NOISE[n] > 0, `${d.id} noise ${n}`); assert.ok(SOUNDS[n] || d.kind === 'melee', `${d.id} sound ${n}`); if (d.suppressible) { assert.ok(NOISE[n + '_suppressed'] < NOISE[n]); assert.ok(SOUNDS[n + '_suppressed']); } if (d.cycle) assert.ok(SOUNDS[d.cycle], d.cycle); }
  }
  for (const id of NEW) { assert.ok(TIER[id] !== undefined || ITEMS[id].kind === 'melee' && ['pipe', 'cleaver', 'spear', 'wrench', 'spade'].includes(id) || id === 'ammo_22', `${id} has a rarity`); assert.ok(found.has(id), `${id} can be found`); if (ITEMS[id].kind !== 'ammo' || id === 'bolt') assert.ok(ARMS[id], `${id} has a shape for the art pass`); }
  for (const n of ['blade', 'melee_heavy', 'clang']) assert.ok(SOUNDS[n], n);
});

test('rounds and attachments change a gun, and only fit where they belong', () => {
  const P = ITEMS.pistol, sup = stats(P, { sup: 1 }), sub = stats(P, { sup: 1, am: 'ammo_9mm_sub' });
  assert.equal(sup.noise, 'pistol_suppressed'); assert.ok(sub.quiet < .6 && sub.dmg < sup.dmg, 'subsonic is quieter and weaker'); assert.equal(stats(P, { am: 'ammo_9mm_sub' }).noise, 'pistol');
  const slug = stats(ITEMS.shotgun, { am: 'ammo_12g_slug' }); assert.equal(slug.pellets, 0); assert.ok(slug.range > ITEMS.shotgun.range * 2 && slug.spread < ITEMS.shotgun.spread / 4);
  assert.equal(stats(ITEMS.carbine, { ext: 1 }).mag, 48); assert.equal(stats(ITEMS.carbine, { am: 'ammo_556_ap' }).pen, 3);
  assert.ok(stats(ITEMS.marksman, { opt: 'optic_scope' }).aimMul < stats(ITEMS.marksman, {}).aimMul); assert.ok(stats(ITEMS.carbine, { grip: 'foregrip' }).recoil < ITEMS.carbine.recoil);
  assert.ok(canFit(ITEMS.shotgun, 'choke') && !canFit(ITEMS.pistol, 'choke') && !canFit(ITEMS.revolver, 'suppressor') && !canFit(ITEMS.plinker, 'optic_scope') && canFit(ITEMS.plinker, 'optic_dot') && !canFit(ITEMS.bow, 'optic_dot'));
  assert.ok(stats(ITEMS.pistol, { am: 'ammo_12g' }).am === 'ammo_9mm', 'a round of another calibre is never loaded');
  assert.ok(falloff(ITEMS.plinker, 70) < .45 && falloff(ITEMS.plinker, 10) === 1); const R = stats(ITEMS.revolver); assert.ok(reloadTime(R, 0, 50) > reloadTime(R, 4, 50)); assert.equal(loadedAfter(R, R.reload + R.per * 2.5), 2);
  assert.equal(nextRound(ITEMS.pistol, { mag: 3 }, id => id === 'ammo_9mm_sub' ? 10 : 0), 'ammo_9mm_sub'); assert.equal(nextRound(ITEMS.pistol, { mag: 3 }, () => 0), null);
  for (const [id, A] of Object.entries(ATTACH)) assert.equal(ITEMS[id].slot, A.slot, id);
});

const sim = makeSim(), F = flat(sim, 100, 535, 10), P = spawn(sim, 'Ari');
const at = (dx = 0, dz = 0) => teleport(sim, P, F.wx + dx, F.wz + dz), hold = (...items) => { P.inv.fill(null); give(P, ...items); P.slot = 0; P.nextFire = 0; P.reload = null; P.busy = null; P.aim = true; P.speed = 0; P.stamina = 100; P.bloom = 0; P.nextSwing = 0; };
const shoot = (d = [0, 0, 1]) => { P.nextFire = 0; return sim.combat.fire(P, { o: [P.x, eyeY(P), P.z], d, seed: 5 }); }, heard = () => sim.horde.heard.at(-1), dead = () => { for (let i = 0; i < sim.horde.count; i++) sim.horde.state[i] = 9; };

test('noise is the price: a .22 is a pop, a suppressed subsonic pistol a cough, a field rifle the whole valley', () => {
  at(); hold(['plinker', 1, { mag: 10 }]); run(sim, .2); shoot(); assert.equal(heard().kind, 'rimfire'); assert.equal(heard().r, NOISE.rimfire);
  hold(['pistol', 1, { mag: 5, sup: 1, am: 'ammo_9mm_sub' }]); run(sim, .2); shoot(); assert.equal(heard().kind, 'pistol_suppressed'); assert.ok(heard().r < NOISE.pistol_suppressed * .6, `${heard().r}`);
  hold(['battle_rifle', 1, { mag: 5 }]); run(sim, .2); shoot(); assert.equal(heard().r, NOISE.rifle_heavy); assert.ok(NOISE.rifle_heavy > NOISE.pistol * 1.8);
  hold(['crossbow', 1, { mag: 1 }]); run(sim, .2); shoot(); assert.ok(heard().r < 10, 'a crossbow is quieter than walking');
  hold(['knife', 1]); sim.horde.put(P.x + 6, P.z + 6); run(sim, .2); sim.combat.melee(P, Math.PI); assert.equal(heard().kind, 'blade'); hold(['wrench', 1]); sim.combat.melee(P, Math.PI); assert.equal(heard().kind, 'clang'); assert.ok(NOISE.clang > NOISE.blade * 2); dead();
});

test('a rifle round goes through the first body into the next; a pistol round stops in the first', () => {
  at(); dead(); hold(['rifle', 1, { mag: 5 }]); run(sim, .3); const a = sim.horde.put(P.x, P.z + 5), b = sim.horde.put(P.x, P.z + 7); sim.horde.hp[a] = sim.horde.hp[b] = 1000; shoot();
  assert.ok(sim.horde.hp[a] < 1000 && sim.horde.hp[b] < 1000, 'both hit'); assert.ok(1000 - sim.horde.hp[b] < 1000 - sim.horde.hp[a], 'the second takes less'); dead();
  hold(['pistol', 1, { mag: 5 }]); run(sim, .3); const c = sim.horde.put(P.x, P.z + 5), e = sim.horde.put(P.x, P.z + 7); sim.horde.hp[c] = sim.horde.hp[e] = 1000; shoot(); assert.ok(sim.horde.hp[c] < 1000); assert.equal(sim.horde.hp[e], 1000); dead();
  hold(['spear', 1]); run(sim, .3); const s1 = sim.horde.put(P.x, P.z + 1.2), s2 = sim.horde.put(P.x, P.z + 2.2); sim.horde.hp[s1] = sim.horde.hp[s2] = 1000; sim.horde.state[s1] = sim.horde.state[s2] = 3; sim.combat.melee(P, 0); assert.ok(sim.horde.hp[s1] < 1000 && sim.horde.hp[s2] < 1000, 'a spear thrust goes through two'); dead();
});

test('shell by shell: a revolver loads one round at a time, and a shot keeps the ones already in', () => {
  at(); dead(); hold(['revolver', 1, { mag: 0 }], ['ammo_357', 20]); run(sim, .2); assert.equal(sim.combat.reload(P), null); const R = stats(ITEMS.revolver); assert.ok(Math.abs(P.reload.until - P.reload.start - (R.reload + R.per * 6)) < 1e-6);
  run(sim, R.reload + R.per * 2.5); shoot(); assert.equal(P.reload, null); assert.equal(P.inv[0][2].mag, 1, 'two went in, one went out'); assert.equal(count(P.inv, 'ammo_357'), 18);
  run(sim, 1); sim.combat.reload(P); run(sim, R.reload + R.per * 6 + .1); assert.equal(P.inv[0][2].mag, 6);
});

test('changing rounds puts the loaded ones back in the pack and loads the others', () => {
  at(); hold(['shotgun', 1, { mag: 4 }], ['ammo_12g', 2], ['ammo_12g_slug', 10]); run(sim, .2); assert.equal(sim.combat.ammo(P), null); assert.equal(count(P.inv, 'ammo_12g'), 6); assert.equal(P.inv[0][2].am, 'ammo_12g_slug'); assert.ok(P.reload);
  run(sim, 5); assert.equal(P.inv[0][2].mag, 6); assert.equal(count(P.inv, 'ammo_12g_slug'), 4); sim.sent.length = 0; shoot(); assert.equal(sim.sent.filter(m => m.t === 'shot')[0].hits, undefined, 'a slug is one ball');
  P.inv.fill(null); give(P, ['pistol', 1, { mag: 3 }]); assert.equal(sim.combat.ammo(P), 'You have no other rounds for it');
});

test('fitting: one attachment a slot, the old one comes back, the long magazine gives back what no longer fits', () => {
  at(); hold(['carbine', 1, { mag: 40, ext: 1 }], ['optic_dot', 1], ['optic_scope', 1], ['pistol', 1], ['choke', 1]); const g = P.inv[0], i = id => P.inv.findIndex(s => s?.[0] === id);
  assert.equal(sim.players.attach(P, i('optic_dot')), null); assert.equal(g[2].opt, 'optic_dot'); assert.equal(sim.players.attach(P, i('optic_scope')), null); assert.equal(g[2].opt, 'optic_scope'); assert.equal(count(P.inv, 'optic_dot'), 1);
  assert.match(sim.players.attach(P, i('choke')), /does not fit/); assert.equal(sim.players.attach(P, -1, 'opt'), null); assert.equal(count(P.inv, 'optic_scope'), 1); assert.equal(g[2].opt, undefined);
  assert.equal(sim.players.attach(P, -2), null); assert.equal(g[2].ext, undefined); assert.equal(g[2].mag, 30); assert.equal(count(P.inv, 'ammo_556'), 10); assert.equal(count(P.inv, 'ext_mag'), 1);
  assert.equal(sim.players.attach(P, i('ext_mag')), null); assert.equal(g[2].ext, 1); assert.equal(g[2].mag, 30, 'fitting it never touches the round count');
});

test('the hands: a shell-by-shell reload is cut short by a shot, a heavy gun takes longer to raise', () => {
  const h = new Hands(), inv = [['lever_rifle', 1, { mag: 0 }], ['plinker', 1, { mag: 5 }]]; h.equip(0, inv); assert.ok(h.cool >= ITEMS.lever_rifle.draw - 1e-9); h.cool = 0;
  assert.ok(h.reload(0, 20)); assert.ok(Math.abs(h.reloadT - reloadTime(h.st, 0, 20)) < 1e-9); const o = { fire: false, pressed: false, ammo: 0, reserve: 20, stamina: 100 };
  for (let k = 0; k < 60; k++) h.update(1 / 60, o); const out = h.update(1 / 60, { ...o, pressed: true }); assert.equal(out[0].k, 'interrupt'); assert.ok(out[0].n >= 1 && out[0].n <= 2, `${out[0].n}`); assert.equal(h.reloadT, 0);
  h.equip(1, inv); assert.ok(h.cool < ITEMS.lever_rifle.draw);
});
