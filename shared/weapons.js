// The arsenal: every weapon, round and attachment, and the one function that says how a gun behaves once it is loaded and
// fitted out. Server, web client and the Godot client read the same numbers. Noise is the price of everything here: a loud gun
// kills quickly and calls the whole street, a quiet one keeps you hidden and makes you work for it (radii in shared/noise.js).
//
// Firearms (kind 'weapon'):
//   cal     which rounds fit: AMMO[id].cal                  ammo   the round it takes by default (old saves, NPCs, the HUD)
//   mag     rounds held           rpm   rounds a minute    auto   1 = keeps firing while the trigger is held
//   dmg     per round, or per pellet when `pellets`        range  m        fall [from, floor]: damage holds to fall[0] x range,
//           then falls in a straight line to fall[1] of itself at full range
//   spread  radians of the cone from the hip (aimed is x .6, or what an optic gives)
//   recoil  how far each shot kicks the view and how much it opens the cone; handling = how fast (per second) the cone closes again
//   pen     how many bodies a round goes on through after the first (at .65 of its damage each time)
//   reload  s for a magazine; with load 'single' it is the time to start, then `per` s for each round, and a shot stops it
//   draw    s from taking it in hand to the first shot    aimT  s to the sights     zoom  degrees the view narrows when aimed
//   noise   key in NOISE; a suppressor makes it noise + '_suppressed'.  cycle: the sound of working the action between shots
//   wear    condition lost per shot (condition runs 100..0, meta.cond, shared/loot.js). At 0 a gun jams until mended
//   mounts  which attachment slots it takes: muz (muzzle) opt (optic) mag grip
//   rarity: every item here has a tier in shared/loot.js TIER, which decides where and how often it turns up
// Melee (kind 'melee'): dmg reach rate stamina arc as before; knock (staggers), pry (doors), chop (trees), stealthKill,
//   bleed (cuts people open), pierce (a thrust goes through this many in a line), noise (what a swing sounds like), wear (per blow; a blade at 0 hits at half strength),
//   pose: how the first-person hands hold it ('stab' thrusts, 'heavy' takes both hands)
// value: what a trader pays (server/game/society.js). craft: a suggestion for the crafting system, not yet a recipe.

const I = (id, name, kind, weight, stack, model, extra = {}) => ({ id, name, kind, weight, stack, model, ...extra });
const ALL = ['muz', 'opt', 'mag', 'grip'], EXT_X = 1.6; // EXT_X = ITEMS.ext_mag.magX

// --- what was in the game before. Kept first and in this order: ACTORS send a held item as its place in Object.keys(ITEMS)
export const WEAPON_HEAD = [
  I('pistol', 'Service Pistol', 'weapon', 1, 1, 'pistol', { cal: '9mm', ammo: 'ammo_9mm', mag: 15, dmg: 38, rpm: 320, range: 90, fall: [.4, .5], spread: .014, noise: 'pistol', reload: 1.9, hands: 1, recoil: .022, handling: 7, suppressible: 1, draw: .35, aimT: .16, wear: .25, mounts: ['muz', 'opt', 'mag'], value: 60 }),
  I('rifle', 'Bolt Rifle 7.62', 'weapon', 4, 1, 'rifle_bolt', { cal: '762', ammo: 'ammo_762', mag: 5, dmg: 130, rpm: 48, range: 320, fall: [.7, .75], spread: .002, noise: 'rifle', reload: .55, load: 'single', per: .53, cycle: 'bolt', hands: 2, recoil: .06, handling: 3, suppressible: 1, pen: 2, draw: .7, aimT: .3, zoom: 34, wear: .5, mounts: ['muz', 'opt'], value: 140 }),
  I('carbine', 'Patrol Carbine', 'weapon', 3.4, 1, 'carbine', { cal: '556', ammo: 'ammo_556', mag: 30, dmg: 46, rpm: 680, range: 220, fall: [.6, .6], spread: .009, noise: 'rifle', reload: 2.5, hands: 2, auto: 1, recoil: .016, handling: 6, suppressible: 1, pen: 1, draw: .55, aimT: .24, zoom: 22, wear: .12, mounts: ALL, value: 170 }),
  I('shotgun', 'Pump Shotgun', 'weapon', 3.6, 1, 'shotgun', { cal: '12g', ammo: 'ammo_12g', mag: 6, dmg: 19, pellets: 9, rpm: 70, range: 38, fall: [.25, .2], spread: .055, noise: 'shotgun', reload: .4, load: 'single', per: .5, cycle: 'pump', hands: 2, recoil: .07, handling: 3.5, draw: .55, aimT: .22, wear: .45, mounts: ['muz'], value: 120 }),
  I('bow', 'Hunting Bow', 'weapon', 1.5, 1, 'bow', { cal: 'arrow', ammo: 'arrow', mag: 1, dmg: 75, rpm: 40, range: 70, fall: [.6, .7], spread: .006, noise: 'bow', reload: .9, hands: 2, recoil: 0, handling: 8, draw: .3, aimT: .3, recover: .6, wear: .15, mounts: [], value: 45 }),
  I('knife', 'Survival Knife', 'melee', .4, 1, 'knife', { dmg: 26, reach: 1.7, rate: .5, stamina: 5, arc: .7, stealthKill: 1, bleed: 1, noise: 'blade', wear: .5, value: 10 }),
  I('machete', 'Machete', 'melee', .8, 1, 'machete', { dmg: 48, reach: 2, rate: .65, stamina: 9, arc: 1.1, bleed: 1, noise: 'blade', wear: .6, value: 24 }),
  I('bat', 'Baseball Bat', 'melee', 1, 1, 'baseball_bat', { dmg: 36, reach: 2.1, rate: .7, stamina: 9, arc: 1.2, knock: 1, noise: 'melee', wear: .7, value: 12 }),
  I('crowbar', 'Crowbar', 'melee', 1.8, 1, 'crowbar', { dmg: 38, reach: 1.9, rate: .75, stamina: 11, arc: 1, pry: 1, noise: 'clang', wear: .3, value: 16 }),
  I('axe', 'Felling Axe', 'melee', 2, 1, 'axe', { dmg: 62, reach: 2, rate: 1, stamina: 14, arc: 1, chop: 1, noise: 'melee', wear: .5, value: 20 }),
  I('sledge', 'Sledgehammer', 'melee', 4, 1, 'sledgehammer', { dmg: 95, reach: 2.1, rate: 1.35, stamina: 22, arc: 1.3, knock: 1, noise: 'melee_heavy', pose: 'heavy', wear: .5, value: 24 }),
  I('ammo_9mm', '9mm Rounds', 'ammo', .012, 60, 'ammo_box', { value: 1 }), I('ammo_762', '7.62 Rounds', 'ammo', .025, 40, 'ammo_box', { value: 3 }),
  I('ammo_556', '5.56 Rounds', 'ammo', .012, 90, 'ammo_box', { value: 1.5 }), I('ammo_12g', '12ga Shells', 'ammo', .04, 30, 'ammo_box', { value: 2.5 }), I('arrow', 'Arrow', 'ammo', .05, 20, 'arrow', { value: 1.5 }),
  I('suppressor', 'Suppressor', 'attach', .5, 1, 'suppressor', { slot: 'muz', value: 80 }),
];

// --- added with the arsenal. They come after every older item, so older clients keep their numbering.
// Until the art pass, each borrows the model of its nearest older cousin; shared/arms.js holds the shapes meant for it
export const WEAPON_TAIL = [
  // quiet and weak, loud and deadly, and everything between
  I('plinker', 'Plinker .22', 'weapon', .7, 1, 'pistol', { cal: '22', ammo: 'ammo_22', mag: 10, dmg: 21, rpm: 300, range: 70, fall: [.35, .4], spread: .011, noise: 'rimfire', reload: 1.6, hands: 1, recoil: .008, handling: 9, suppressible: 1, draw: .25, aimT: .13, wear: .1, mounts: ['muz', 'opt'], value: 28 }),
  I('revolver', 'Six-Shot Revolver', 'weapon', 1.3, 1, 'pistol', { cal: '357', ammo: 'ammo_357', mag: 6, dmg: 62, rpm: 150, range: 100, fall: [.45, .55], spread: .011, noise: 'revolver', reload: .5, load: 'single', per: .42, hands: 1, recoil: .05, handling: 4.5, pen: 1, draw: .35, aimT: .17, wear: .2, mounts: ['opt'], value: 75 }),
  I('machine_pistol', 'Stamped Machine Pistol', 'weapon', 2.2, 1, 'pistol', { cal: '9mm', ammo: 'ammo_9mm', mag: 30, dmg: 26, rpm: 900, range: 70, fall: [.3, .45], spread: .02, noise: 'smg', reload: 2.2, hands: 1, auto: 1, recoil: .013, handling: 6, suppressible: 1, draw: .4, aimT: .18, wear: .1, mounts: ['muz', 'opt', 'mag'], value: 130 }),
  I('coach_gun', 'Coach Gun', 'weapon', 3.1, 1, 'shotgun', { cal: '12g', ammo: 'ammo_12g', mag: 2, dmg: 22, pellets: 9, rpm: 380, range: 34, fall: [.25, .2], spread: .06, noise: 'coach', reload: 2.3, reloadStyle: 'break', hands: 2, recoil: .09, handling: 3, draw: .5, aimT: .2, wear: .4, mounts: ['muz'], value: 70, craft: { in: { shotgun: 1, scrap: 1 }, note: 'saw it down' } }),
  I('lever_rifle', 'Lever Rifle .357', 'weapon', 3, 1, 'rifle_bolt', { cal: '357', ammo: 'ammo_357', mag: 9, dmg: 74, rpm: 100, range: 170, fall: [.55, .65], spread: .004, noise: 'lever', reload: .5, load: 'single', per: .4, reloadStyle: 'tube', cycle: 'lever_action', hands: 2, recoil: .04, handling: 4.5, pen: 1, draw: .55, aimT: .26, zoom: 26, wear: .3, mounts: ['opt'], value: 110 }),
  I('marksman', 'Marksman Rifle 7.62', 'weapon', 4.4, 1, 'rifle_bolt', { cal: '762', ammo: 'ammo_762', mag: 10, dmg: 98, rpm: 170, range: 300, fall: [.7, .75], spread: .003, noise: 'rifle', reload: 2.9, hands: 2, recoil: .05, handling: 3.5, suppressible: 1, pen: 2, draw: .75, aimT: .32, zoom: 30, wear: .3, mounts: ALL, value: 210 }),
  I('battle_rifle', 'Field Rifle 7.62', 'weapon', 4.8, 1, 'carbine', { cal: '762', ammo: 'ammo_762', mag: 20, dmg: 70, rpm: 560, range: 240, fall: [.6, .65], spread: .008, noise: 'rifle_heavy', reload: 2.8, hands: 2, auto: 1, recoil: .032, handling: 4.5, suppressible: 1, pen: 2, draw: .7, aimT: .28, zoom: 22, wear: .12, mounts: ALL, value: 240 }),
  I('crossbow', 'Hunting Crossbow', 'weapon', 3.2, 1, 'bow', { cal: 'bolt', ammo: 'bolt', mag: 1, dmg: 125, rpm: 30, range: 85, fall: [.5, .6], spread: .004, noise: 'crossbow', reload: 2.6, reloadStyle: 'crank', hands: 2, recoil: .012, handling: 6, pen: 1, draw: .5, aimT: .28, zoom: 24, recover: .7, wear: .2, mounts: ['opt'], value: 95 }),
  I('nail_gun', 'Rigged Nail Gun', 'weapon', 2.4, 1, 'pistol', { cal: 'nail', ammo: 'nails', mag: 40, dmg: 15, rpm: 420, range: 20, fall: [.3, .3], spread: .03, noise: 'nailgun', reload: 2, hands: 1, recoil: .012, handling: 8, draw: .35, aimT: .15, wear: .2, mounts: [], value: 35, craft: { in: { electronics: 2, scrap: 3, nails: 20 }, bench: 1 } }),
  // clubs, blades and things that were never meant to be weapons
  I('pipe', 'Lead Pipe', 'melee', 1.4, 1, 'crowbar', { dmg: 32, reach: 1.9, rate: .7, stamina: 10, arc: 1, knock: 1, noise: 'clang', wear: .35, value: 6 }),
  I('cleaver', "Butcher's Cleaver", 'melee', .6, 1, 'knife', { dmg: 34, reach: 1.55, rate: .5, stamina: 6, arc: .8, bleed: 1, noise: 'blade', wear: .6, value: 9 }),
  I('spear', 'Kitchen Spear', 'melee', 1.2, 1, 'machete', { dmg: 40, reach: 2.7, rate: .75, stamina: 9, arc: .3, pierce: 2, bleed: 1, noise: 'blade', pose: 'stab', wear: 1.2, value: 8, craft: { in: { knife: 1, plank: 1, cloth: 1 } } }),
  I('hatchet', 'Hatchet', 'melee', .9, 1, 'axe', { dmg: 40, reach: 1.7, rate: .55, stamina: 8, arc: .8, chop: 1, bleed: 1, noise: 'blade', wear: .5, value: 14 }),
  I('fire_axe', 'Fire Axe', 'melee', 2.6, 1, 'axe', { dmg: 78, reach: 2.15, rate: 1.1, stamina: 16, arc: 1.1, chop: 1, pry: 1, noise: 'melee_heavy', pose: 'heavy', wear: .4, value: 30 }),
  I('sabre', 'Cavalry Sabre', 'melee', 1.1, 1, 'machete', { dmg: 58, reach: 2.1, rate: .6, stamina: 10, arc: 1.3, bleed: 1, noise: 'blade', wear: .45, value: 55 }),
  I('wrench', 'Pipe Wrench', 'melee', 2, 1, 'crowbar', { dmg: 40, reach: 1.8, rate: .8, stamina: 12, arc: 1, knock: 1, pry: 1, noise: 'clang', wear: .2, value: 12 }),
  I('spade', 'Trench Spade', 'melee', 1.8, 1, 'sledgehammer', { dmg: 44, reach: 2.2, rate: .85, stamina: 12, arc: 1.1, knock: 1, noise: 'melee', pose: 'heavy', wear: .45, value: 10 }),
  // rounds
  I('ammo_22', '.22 Rimfire', 'ammo', .004, 100, 'ammo_box', { value: .5 }), I('ammo_357', '.357 Rounds', 'ammo', .016, 50, 'ammo_box', { value: 2 }),
  I('ammo_9mm_sub', '9mm Subsonic', 'ammo', .012, 60, 'ammo_box', { value: 1.8 }), I('ammo_556_ap', '5.56 Steel Core', 'ammo', .013, 90, 'ammo_box', { value: 2.5 }),
  I('ammo_12g_slug', '12ga Slugs', 'ammo', .045, 30, 'ammo_box', { value: 3.5 }), I('bolt', 'Crossbow Bolt', 'ammo', .07, 12, 'arrow', { value: 3, craft: { in: { plank: 1, scrap: 1 }, out: 3 } }),
  // attachments
  I('optic_dot', 'Reflex Sight', 'attach', .2, 1, 'ammo_box', { slot: 'opt', value: 55 }), I('optic_scope', '4x Scope', 'attach', .5, 1, 'suppressor', { slot: 'opt', value: 90 }),
  I('foregrip', 'Foregrip', 'attach', .15, 1, 'ammo_box', { slot: 'grip', value: 30 }),
  I('choke', 'Shotgun Choke', 'attach', .15, 1, 'suppressor', { slot: 'muz', value: 25 }),
];
const BY = Object.fromEntries([...WEAPON_HEAD, ...WEAPON_TAIL].map(d => [d.id, d]));

/** what a round does on top of the gun. noise: radius x this; when suppressed, x `quiet` instead */
export const AMMO = {
  ammo_9mm: { cal: '9mm' }, ammo_9mm_sub: { cal: '9mm', dmg: .85, noise: .9, quiet: .5, about: 'Slower and weaker, but with a suppressor it is barely a cough' },
  ammo_762: { cal: '762' }, ammo_556: { cal: '556' }, ammo_556_ap: { cal: '556', dmg: .92, pen: 2, about: 'Goes through two more bodies' },
  ammo_12g: { cal: '12g' }, ammo_12g_slug: { cal: '12g', pellets: 1, slug: 118, spread: .14, range: 95, fall: [.45, .45], pen: 1, about: 'One heavy ball: reach and a head-shot, not a spray' },
  ammo_22: { cal: '22' }, ammo_357: { cal: '357' }, arrow: { cal: 'arrow' }, bolt: { cal: 'bolt' }, nails: { cal: 'nail' },
};
/** fitted to a slot. A gun takes one per slot, and only in the slots it has (`mounts`) */
export const ATTACH = {
  suppressor: { slot: 'muz', fits: d => !!d.suppressible, about: 'Shots carry a quarter as far. A little less punch' },
  choke: { slot: 'muz', short: 'choke', fits: d => !!d.pellets && !d.suppressible, about: 'Tighter shot: reaches further' },
  optic_dot: { slot: 'opt', short: 'reflex sight', fits: () => true, about: 'Faster, steadier aim' },
  optic_scope: { slot: 'opt', short: 'scope', fits: d => d.hands === 2, about: 'Four times closer. Slow to raise' },
  ext_mag: { slot: 'mag', short: 'long magazine', fits: d => d.mounts?.includes('mag'), about: 'Six rounds in ten more. A little slower to reload' },
  foregrip: { slot: 'grip', short: 'foregrip', fits: d => d.hands === 2, about: 'A third less kick' },
};
export const SLOT_NAME = { muz: 'Muzzle', opt: 'Optic', mag: 'Magazine', grip: 'Grip' };
/** rounds of a calibre, the plain one first */
export const roundsFor = cal => Object.keys(AMMO).filter(k => AMMO[k].cal === cal).sort((a, b) => (AMMO[a].dmg || AMMO[a].pellets || AMMO[a].pen ? 1 : 0) - (AMMO[b].dmg || AMMO[b].pellets || AMMO[b].pen ? 1 : 0));

/** what an attachment in a slot is. In meta: muz, opt and grip hold the attachment's id; a suppressor also sets `sup: 1` (older
 *  saves have only that), and the long magazine is `ext: 1` (meta.mag is the round count, so the magazine slot is never meta.mag) */
export const fitted = (meta, slot) => slot === 'mag' ? (meta?.ext ? 'ext_mag' : null) : meta?.[slot] || (slot === 'muz' && meta?.sup ? 'suppressor' : null);
/** empty a slot */
export const unfit = (meta, slot) => { if (slot === 'mag') { delete meta.ext; return; } delete meta[slot]; if (slot === 'muz') delete meta.sup; };
/** put an attachment in its slot */
export const fit = (meta, id) => { const slot = ATTACH[id].slot; unfit(meta, slot); if (slot === 'mag') meta.ext = 1; else meta[slot] = id; if (id === 'suppressor') meta.sup = 1; };
export const canFit = (def, att) => { const A = ATTACH[att]; return !!(def?.kind === 'weapon' && A && def.mounts?.includes(A.slot) && A.fits(def)); };
/** the round in the magazine (or the next one to load) */
export const loaded = (def, meta) => meta?.am && AMMO[meta.am]?.cal === def.cal ? meta.am : def.ammo;

/** A gun as it is right now: its rounds and attachments applied. Pure: the same on every machine. Anything not a gun is returned as is. */
export function stats(def, meta) {
  if (!def || def.kind !== 'weapon') return def;
  const am = loaded(def, meta), A = AMMO[am] || {}, s = { ...def, am, aimMul: .6, zoom: def.zoom ?? (def.hands === 2 ? 18 : 14), pen: def.pen || 0, quiet: A.noise ?? 1, sup: false, att: {} };
  if (A.pellets === 1 && s.pellets) { s.pellets = 0; s.dmg = A.slug; s.spread = def.spread * A.spread; s.range = A.range; s.fall = A.fall; }
  if (A.dmg) s.dmg = def.dmg * A.dmg; if (A.pen) s.pen += A.pen;
  for (const slot of def.mounts || []) { const id = fitted(meta, slot); if (id && canFit(def, id)) s.att[slot] = id; }
  const { muz, opt, mag, grip } = s.att;
  if (muz === 'suppressor') { s.sup = true; s.noise = def.noise + '_suppressed'; s.quiet = A.quiet ?? A.noise ?? 1; s.dmg *= .94; }
  if (muz === 'choke') { s.spread *= .6; s.range = Math.round(s.range * 1.25); }
  if (opt === 'optic_dot') { s.aimMul = .42; s.aimT *= .85; s.zoom += 4; }
  if (opt === 'optic_scope') { s.aimMul = .22; s.aimT *= 1.7; s.zoom = Math.max(s.zoom, 46); s.scope = 1; }
  if (mag === 'ext_mag') { s.mag = Math.round(def.mag * EXT_X); s.reload *= 1.12; } // the same count as magOf in shared/items.js
  if (grip === 'foregrip') { s.recoil *= .66; s.handling *= 1.2; }
  return s;
}
/** damage of one round at distance d */
export function falloff(s, d) { const [f0, fm] = s.fall || [.5, .5], k = Math.min(1, Math.max(0, (d / s.range - f0) / Math.max(.01, 1 - f0))); return 1 - (1 - fm) * k; }
/** how long a reload takes from `mag` rounds with `reserve` left */
export function reloadTime(s, mag, reserve) { if (s.load !== 'single') return s.reload; return s.reload + s.per * Math.max(1, Math.min(s.mag - mag, reserve)); }
/** rounds a single-loading reload has put in after `t` seconds */
export const loadedAfter = (s, t) => s.load === 'single' ? Math.max(0, Math.floor((t - s.reload) / s.per + 1e-6)) : 0;
/** the next round of the same calibre the pack holds, after the one loaded. count(id) -> how many */
export function nextRound(def, meta, count) { const list = roundsFor(def.cal).filter(k => count(k) > 0 || k === loaded(def, meta)); if (list.length < 2) return null; return list[(list.indexOf(loaded(def, meta)) + 1) % list.length]; }
/** Loot rows [item, weight, min, max] added to each place in shared/items.js LOOT. Zone luck lifts them by their TIER (shared/loot.js) */
export const WEAPON_LOOT = {
  home: [['plinker', .5, 1, 1], ['ammo_22', 1.2, 10, 40], ['pipe', 1.2, 1, 1], ['cleaver', 1, 1, 1], ['coach_gun', .12, 1, 1], ['sabre', .04, 1, 1]],
  food: [['cleaver', 2, 1, 1]],
  tools: [['nail_gun', 1, 1, 1], ['wrench', 2, 1, 1], ['pipe', 2, 1, 1], ['hatchet', 1.5, 1, 1], ['spade', 1.5, 1, 1], ['fire_axe', .6, 1, 1]],
  fuel: [['wrench', 1, 1, 1], ['pipe', 1, 1, 1]],
  police: [['revolver', .8, 1, 1], ['ammo_357', 2, 6, 18], ['ammo_9mm_sub', .8, 6, 20], ['optic_dot', .4, 1, 1]],
  police_armory: [['machine_pistol', 1.2, 1, 1], ['ammo_12g_slug', 3, 4, 12], ['ammo_9mm_sub', 2, 15, 40], ['optic_dot', 1.5, 1, 1], ['choke', 1, 1, 1]],
  military: [['ammo_556_ap', 2, 15, 45], ['foregrip', .8, 1, 1], ['optic_dot', 1, 1, 1]],
  military_armory: [['marksman', 1.5, 1, 1], ['battle_rifle', 1.5, 1, 1], ['optic_scope', 1.5, 1, 1], ['foregrip', 1.5, 1, 1], ['ammo_556_ap', 3, 30, 90]],
  cabin: [['lever_rifle', 1.5, 1, 1], ['ammo_357', 3, 6, 16], ['crossbow', 1, 1, 1], ['bolt', 3, 3, 8], ['optic_scope', .5, 1, 1], ['hatchet', 2, 1, 1], ['sabre', .2, 1, 1]],
  farm: [['coach_gun', 1, 1, 1], ['spade', 2.5, 1, 1], ['hatchet', 1.5, 1, 1], ['ammo_12g_slug', 1, 3, 8], ['pipe', 1, 1, 1], ['spear', .6, 1, 1]],
};
export const weaponDef = id => BY[id];
