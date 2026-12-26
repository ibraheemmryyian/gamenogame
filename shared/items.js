// kind: weapon|melee|ammo|food|drink|med|tool|material|attach|throw|repair|note|misc. model = asset manifest prop name.
// wear = condition lost per shot or landed blow (condition runs 100..0, see shared/loot.js). New items go at the END: actor frames name the held item by its index.
import { WEAPON_HEAD, WEAPON_TAIL, WEAPON_LOOT } from './weapons.js';
const I = (id, name, kind, weight, stack, model, extra = {}) => ({ id, name, kind, weight, stack, model, ...extra });
export const ITEMS = Object.fromEntries([
  ...WEAPON_HEAD, // weapons, rounds and attachments live in shared/weapons.js
  I('beans', 'Canned Beans', 'food', .4, 6, 'can_food', { food: 35 }), I('jerky', 'Jerky', 'food', .1, 10, 'food_pack', { food: 18 }), I('apple', 'Apple', 'food', .15, 8, 'apple', { food: 10, water: 6 }), I('potato', 'Sweet Potato', 'food', .2, 10, 'potato', { food: 14 }),
  I('water', 'Water Bottle', 'drink', .5, 4, 'bottle', { water: 40 }), I('soda', 'Soda', 'drink', .35, 6, 'can_food', { water: 22, food: 5 }),
  I('bandage', 'Bandage', 'med', .05, 10, 'medical_tape', { heal: 12, stopsBleed: 1, use: 2.5 }), I('medkit', 'First Aid Kit', 'med', .8, 2, 'medical_box', { heal: 65, stopsBleed: 1, use: 5 }), I('antibiotics', 'Antibiotics', 'med', .05, 4, 'pill_bottle', { cures: 1, use: 2 }), I('painkillers', 'Painkillers', 'med', .05, 6, 'pill_bottle', { heal: 8, use: 1.5 }),
  I('hammer', 'Hammer', 'tool', .8, 1, 'hammer', { build: 1 }), I('flashlight', 'Flashlight', 'tool', .4, 1, 'flashlight', { light: 1 }), I('noisemaker', 'Rigged Alarm Clock', 'throw', .3, 4, 'alarm_clock', { noise: 'noisemaker', fuse: 5, lasts: 12 }), I('grenade', 'Grenade', 'throw', .6, 3, 'grenade', { noise: 'explosion', fuse: 3.2, dmg: 240, radius: 8 }), I('molotov', 'Molotov', 'throw', .6, 3, 'bottle_molotov', { noise: 'glass', fuse: 0, burn: 12, radius: 4 }),
  I('log', 'Log', 'material', 6, 8, 'log'), I('plank', 'Plank', 'material', 1.2, 20, 'plank'), I('scrap', 'Scrap Metal', 'material', .8, 20, 'scrap'), I('nails', 'Nails', 'material', .01, 100, 'nails'), I('cloth', 'Cloth', 'material', .08, 20, 'cloth'), I('electronics', 'Electronics', 'material', .2, 10, 'electronics'), I('fuel', 'Fuel Can', 'material', 4, 3, 'jerrycan', { fuel: 300 }), I('tin', 'Empty Tin', 'material', .05, 20, 'can_rusted'),
  // loot, crafting and progression (docs/plans/2026-12-26-loot-crafting-progression.md). Placeholder models until they get their own.
  I('duct_tape', 'Duct Tape', 'material', .15, 5, 'medical_tape'), I('herbs', 'Wild Herbs', 'material', .05, 20, 'food_pack'),
  I('poultice', 'Herb Poultice', 'med', .1, 6, 'medical_tape', { heal: 10, stopsBleed: 1, use: 3 }),
  I('repair_kit', 'Repair Kit', 'repair', .9, 3, 'nails', { repair: 55, use: 4 }),
  I('ext_mag', 'Extended Magazine', 'attach', .3, 1, 'ammo_box', { fits: ['pistol', 'carbine', 'machine_pistol', 'marksman', 'battle_rifle'], magX: 1.6, slot: 'mag' }),
  I('bat_nailed', 'Nailed Bat', 'melee', 1.2, 1, 'baseball_bat', { dmg: 46, reach: 2.1, rate: .72, stamina: 10, arc: 1.2, knock: 1, bleed: 1, noise: 'melee', wear: .8 }),
  I('sheet_metal', 'Sheet Metal', 'material', 2.5, 10, 'scrap'), I('schematic', 'Schematic', 'note', .05, 1, 'cloth', { use: 3 }),
  ...WEAPON_TAIL, // the arsenal, after everything older: ACTORS send a held item as its place in this list
].map(i => [i.id, i]));
// loot table: [item, weight, min, max]
export const LOOT = {
  home: [['beans', 5, 1, 2], ['water', 5, 1, 2], ['cloth', 5, 1, 4], ['knife', 2, 1, 1], ['bat', 2, 1, 1], ['painkillers', 2, 1, 2], ['tin', 3, 1, 4], ['ammo_9mm', 1, 4, 10], ['flashlight', 1, 1, 1], ['pistol', .35, 1, 1]],
  food: [['beans', 8, 1, 3], ['soda', 6, 1, 4], ['jerky', 5, 1, 3], ['water', 6, 1, 3], ['potato', 2, 1, 3], ['tin', 3, 1, 4]],
  office: [['electronics', 5, 1, 2], ['duct_tape', 2, 1, 1], ['soda', 4, 1, 2], ['cloth', 2, 1, 2], ['painkillers', 2, 1, 1], ['scrap', 4, 1, 3], ['noisemaker', 1.5, 1, 1]],
  tools: [['hammer', 4, 1, 1], ['nails', 8, 10, 40], ['axe', 3, 1, 1], ['crowbar', 3, 1, 1], ['scrap', 7, 2, 6], ['plank', 5, 2, 6], ['sledge', 1.2, 1, 1], ['fuel', 2, 1, 1], ['electronics', 2, 1, 2], ['machete', 1.2, 1, 1], ['duct_tape', 3, 1, 2], ['repair_kit', .6, 1, 1]],
  medical: [['bandage', 8, 1, 4], ['painkillers', 5, 1, 3], ['cloth', 4, 1, 4], ['water', 2, 1, 1], ['antibiotics', 1.2, 1, 1], ['medkit', 1, 1, 1]],
  pharmacy: [['antibiotics', 6, 1, 3], ['medkit', 6, 1, 1], ['bandage', 5, 2, 5], ['painkillers', 5, 1, 4]],
  fuel: [['fuel', 7, 1, 1], ['soda', 5, 1, 3], ['jerky', 4, 1, 3], ['scrap', 2, 1, 3]],
  police: [['ammo_9mm', 6, 8, 24], ['pistol', 2, 1, 1], ['flashlight', 2, 1, 1], ['bandage', 3, 1, 2]],
  police_armory: [['ammo_9mm', 6, 15, 40], ['pistol', 4, 1, 1], ['ammo_12g', 5, 6, 16], ['shotgun', 3, 1, 1], ['suppressor', 1.5, 1, 1], ['ext_mag', 1, 1, 1], ['schematic', 1, 1, 1]],
  military: [['ammo_556', 5, 20, 60], ['ammo_762', 4, 8, 20], ['medkit', 2, 1, 1], ['beans', 3, 1, 3]],
  military_armory: [['carbine', 3, 1, 1], ['rifle', 2, 1, 1], ['ammo_556', 6, 30, 90], ['ammo_762', 5, 10, 25], ['suppressor', 2.5, 1, 1], ['grenade', 2.5, 1, 2], ['ext_mag', 1.5, 1, 1], ['schematic', 1.5, 1, 1], ['sheet_metal', 2, 1, 3]],
  cabin: [['bow', 2, 1, 1], ['arrow', 5, 3, 8], ['jerky', 5, 1, 3], ['axe', 3, 1, 1], ['rifle', .5, 1, 1], ['ammo_762', 1.5, 3, 8], ['cloth', 3, 1, 3], ['water', 4, 1, 1], ['herbs', 3, 1, 3]],
  farm: [['potato', 7, 2, 5], ['apple', 5, 1, 4], ['axe', 2, 1, 1], ['fuel', 2, 1, 1], ['plank', 4, 2, 6], ['shotgun', .8, 1, 1], ['ammo_12g', 2, 4, 10], ['nails', 4, 10, 30], ['herbs', 3, 1, 4]],
};
for (const [place, rows] of Object.entries(WEAPON_LOOT)) LOOT[place].push(...rows);
export const RECIPES = [
  { id: 'bandage', out: ['bandage', 2], in: { cloth: 2 }, time: 2 }, { id: 'plank', out: ['plank', 4], in: { log: 1 }, time: 3, noise: 'chop' },
  { id: 'arrow', out: ['arrow', 4], in: { plank: 1, scrap: 1 }, time: 3 }, { id: 'noisemaker', out: ['noisemaker', 1], in: { electronics: 1, tin: 1 }, time: 3 },
  { id: 'molotov', out: ['molotov', 2], in: { fuel: 1, cloth: 2, tin: 2 }, time: 3 }, { id: 'suppressor', out: ['suppressor', 1], in: { scrap: 4, cloth: 2 }, time: 8, bench: 1 },
  { id: 'ammo_9mm', out: ['ammo_9mm', 12], in: { scrap: 3, nails: 10 }, time: 6, bench: 1 }, { id: 'ammo_12g', out: ['ammo_12g', 6], in: { scrap: 3, nails: 20 }, time: 6, bench: 1 },
  { id: 'nails', out: ['nails', 20], in: { scrap: 1 }, time: 2, noise: 'hammer' }, { id: 'bow', out: ['bow', 1], in: { plank: 3, cloth: 2 }, time: 6 }, { id: 'medkit', out: ['medkit', 1], in: { bandage: 3, painkillers: 1, antibiotics: 1 }, time: 5, bench: 1 },
  { id: 'poultice', out: ['poultice', 1], in: { herbs: 3, cloth: 1 }, time: 3 }, { id: 'bat_nailed', out: ['bat_nailed', 1], in: { bat: 1, nails: 12 }, time: 4, noise: 'hammer' },
  { id: 'repair_kit', out: ['repair_kit', 1], in: { scrap: 3, duct_tape: 1, nails: 10 }, time: 5, bench: 1 },
  // learn: 1 = known only once its schematic has been read. Knowledge stays with you through death.
  { id: 'sheet_metal', out: ['sheet_metal', 1], in: { scrap: 3, nails: 6 }, time: 5, bench: 1, noise: 'hammer', learn: 1 },
  { id: 'ext_mag', out: ['ext_mag', 1], in: { scrap: 4, duct_tape: 2, electronics: 1 }, time: 8, bench: 1, learn: 1 },
  { id: 'ammo_556', out: ['ammo_556', 15], in: { scrap: 4, nails: 15, electronics: 1 }, time: 8, bench: 1, learn: 1 },
  { id: 'ammo_762', out: ['ammo_762', 6], in: { scrap: 4, nails: 15, electronics: 1 }, time: 8, bench: 1, learn: 1 },
];
export const LEARNABLE = RECIPES.filter(r => r.learn).map(r => r.id);
/** rounds a gun holds, with its fittings */
export const magOf = (id, meta) => { const W = ITEMS[id]; return W?.mag ? Math.round(W.mag * (meta?.ext ? ITEMS.ext_mag.magX : 1)) : 0; };
export const MAX_WEIGHT = 42;
