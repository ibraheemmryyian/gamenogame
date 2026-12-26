// Where a find lies decides how good it is. Pure and shared: the server rolls with it, clients colour and word with it.
// A building's loot table says what kind of things are inside (a pharmacy holds pills). Its zone says how picked-over the place is:
// the wilderness is poor but quiet, the suburbs are picked clean, downtown and the checkpoint hold the good things and the most dead.
// The higher you climb a tower, the better the finds and the longer the way out.
import { ITEMS, LOOT, LEARNABLE } from './items.js';
import { CITY } from './worldgen.js';

export const RARITY = ['Common', 'Uncommon', 'Rare', 'Prized'];
const T = (tier, ids) => ids.map(id => [id, tier]);
/** rarity tier of every item, 0..3 */
export const TIER = Object.fromEntries([
  ...T(1, ['ammo_12g', 'ammo_556', 'ammo_762', 'hammer', 'crowbar', 'machete', 'axe', 'electronics', 'fuel', 'noisemaker', 'antibiotics', 'molotov', 'duct_tape', 'poultice', 'repair_kit', 'bat_nailed', 'sheet_metal']),
  ...T(2, ['pistol', 'shotgun', 'bow', 'sledge', 'medkit', 'suppressor', 'ext_mag', 'grenade', 'schematic']),
  ...T(3, ['rifle', 'carbine']),
  // the arsenal (shared/weapons.js): improvised clubs and blades are common, quiet or long guns are rare, military rifles prized
  ...T(1, ['plinker', 'nail_gun', 'hatchet', 'fire_axe', 'coach_gun', 'ammo_357', 'ammo_12g_slug', 'ammo_9mm_sub', 'bolt', 'choke']),
  ...T(2, ['revolver', 'lever_rifle', 'crossbow', 'machine_pistol', 'sabre', 'optic_dot', 'foregrip', 'ammo_556_ap']),
  ...T(3, ['marksman', 'battle_rifle', 'optic_scope']),
]);
export const tierOf = id => TIER[id] || 0;

// fill = share of spots holding anything; luck multiplies an entry's weight by (1 + luck) ^ tier; cond = [min, max] condition of weapons found there;
// extra = finds this kind of place adds to whatever the building holds.
export const ZONES = {
  wild: { name: 'Wilderness', fill: .55, luck: 0, cond: [10, 80], extra: [['herbs', 6, 1, 4], ['cloth', 2, 1, 3], ['arrow', 1.5, 2, 6]] },
  suburb: { name: 'Suburbs', fill: .6, luck: .1, cond: [15, 85], extra: [['duct_tape', 1, 1, 1], ['herbs', 1, 1, 2]] },
  city: { name: 'City', fill: .58, luck: .3, cond: [20, 90], extra: [['duct_tape', 1, 1, 2], ['electronics', 1.5, 1, 2]] },
  downtown: { name: 'Downtown', fill: .52, luck: .6, cond: [30, 95], extra: [['duct_tape', 1.5, 1, 2], ['electronics', 2, 1, 3], ['schematic', .12, 1, 1], ['repair_kit', .5, 1, 1]] },
  military: { name: 'Checkpoint', fill: .7, luck: .8, cond: [50, 100], extra: [['repair_kit', 1, 1, 1], ['schematic', 1, 1, 1], ['ext_mag', .8, 1, 1]] },
  raiders: { name: 'Quarry Dogs', fill: .7, luck: .5, cond: [30, 90], extra: [['repair_kit', 1.5, 1, 1], ['duct_tape', 2, 1, 2], ['sheet_metal', 1.5, 1, 2]] },
  haven: { name: 'Haven', fill: .62, luck: 0, cond: [40, 90], extra: [] },
};
/** what climbing gives: nothing below the fourth storey, then a little more each floor */
export const heightLuck = f => f >= 4 ? Math.min(.9, (f - 3) * .035) : 0;
/** what the people who sheltered up high left behind; weighted in from the fourth storey and in full by the fourteenth */
export const HIGH = [['medkit', 1, 1, 1], ['antibiotics', 1, 1, 2], ['ammo_9mm', 2, 8, 20], ['pistol', .6, 1, 1], ['suppressor', .4, 1, 1], ['schematic', .25, 1, 1], ['water', 2, 1, 3], ['beans', 2, 1, 3]];
const WILD = new Set(['cabin', 'lumber', 'farm', 'camp', 'gas1', 'gas2']);
/** the zone of a building, from where it was placed. Downtown is the inner ring of city blocks around the hospital, and every tower. */
export function zoneOf(b) {
  if (b.type === 'tower' || b.type === 'highrise' || b.site === 'hospital') return 'downtown';
  if (b.site === 'city') { const S = CITY.block + CITY.street, k = v => Math.max(0, Math.min(CITY.n - 1, Math.floor(v / S))), ring = Math.max(Math.abs(k(b.x - CITY.x0) - 2), Math.abs(k(b.z - CITY.z0) - 2)); return ring <= 1 ? 'downtown' : 'city'; }
  if (b.site === 'suburb') return 'suburb'; if (ZONES[b.site]) return b.site; if (WILD.has(b.site)) return 'wild'; return 'city';
}
/** zone of a spot in the open (cars): cell coordinates */
export const zoneAt = (cx, cz) => cx >= CITY.x0 && cz >= CITY.z0 && cx < CITY.x0 + CITY.size && cz < CITY.z0 + CITY.size ? 'city' : 'wild';
/** the chance a spot holds anything */
export const fillOf = (zone, f = 0) => Math.min(.85, (ZONES[zone] || ZONES.city).fill + Math.min(.15, heightLuck(f) * .3));
/** weighted list for one table in one zone and storey: [[entry, weight], ...] */
export function entries(table, zone, f = 0) {
  const L = LOOT[table]; if (!L) throw new Error(`no loot table ${table}`); const Z = ZONES[zone] || ZONES.city, luck = Z.luck + heightLuck(f);
  const up = f >= 4 ? Math.min(1, (f - 3) / 10) : 0, high = up ? HIGH.map(e => [e[0], e[1] * up, e[2], e[3]]) : [];
  return [...L, ...Z.extra, ...high].map(e => [e, e[1] * (1 + luck) ** tierOf(e[0])]);
}
/** the meta a found item starts with: weapons part loaded and worn, schematics for one learnable recipe */
export function foundMeta(rng, item, zone) {
  const d = ITEMS[item], [a, b] = (ZONES[zone] || ZONES.city).cond;
  if (d.kind === 'weapon') return { mag: rng.int(0, d.mag), cond: rng.int(a, b) };
  if (d.kind === 'melee') return { cond: rng.int(a, b) };
  if (item === 'schematic') return { r: rng.pick(LEARNABLE) };
  return undefined;
}
/** one find: {item, n, meta} */
export function roll(rng, table, zone, f = 0) {
  const [item, , a, b] = rng.weighted(entries(table, zone, f)), def = ITEMS[item];
  return { item, n: Math.min(def.stack, rng.int(a, b)), meta: foundMeta(rng, item, zone) };
}
/** condition of a weapon in hand: 100 unless worn. Old saves and NPC loadouts have none, which is new. */
export const condOf = meta => meta?.cond ?? 100;
export const condWord = c => c <= 0 ? 'Broken' : c < 25 ? 'Falling apart' : c < 50 ? 'Worn' : c < 80 ? 'Used' : 'Good';
