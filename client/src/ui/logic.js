// Pure UI logic: bearings, loudness scale, inventory moves, wording. Unit tested in node, no DOM.
import { ITEMS, MAX_WEIGHT, RECIPES } from '../../../shared/items.js';

/** compass bearing in degrees: 0 = north (-z), 90 = east (+x) */
export const bearing = yaw => ((180 - yaw * 180 / Math.PI) % 360 + 360) % 360;
export const bearingTo = (x0, z0, x1, z1) => bearing(Math.atan2(x1 - x0, z1 - z0));
/** signed difference b - a in (-180, 180] */
export const turn = (a, b) => { const d = ((b - a) % 360 + 540) % 360 - 180; return d === -180 ? 180 : d; };
export const compassName = deg => ['north', 'north-east', 'east', 'south-east', 'south', 'south-west', 'west', 'north-west'][Math.round(((deg % 360) + 360) % 360 / 45) % 8];

// Loudness strip: distance runs outward from the middle on a square-root scale so 7 m and 260 m both read.
export const STRIP_MAX = 450;
export const stripPos = m => Math.sqrt(Math.min(STRIP_MAX, Math.max(0, m)) / STRIP_MAX);
/** what is out there: 0 quiet, 1 stirring, 2 swarming */
export function threatLevel({ awakeNear = 0, awakeFar = 0, agit = 0 }) {
  const v = Math.min(1, awakeNear / 14) + Math.min(.5, awakeFar / 120) + agit * .7;
  return { v: Math.min(1, v), word: v >= .75 ? 'Swarming' : v >= .16 ? 'Stirring' : 'Quiet', i: v >= .75 ? 2 : v >= .16 ? 1 : 0 };
}
/** rough distance wording for sounds, nobody measures an echo to the metre */
export const roughly = m => m < 12 ? 'close' : m < 40 ? `${Math.round(m / 5) * 5} m` : m < 150 ? `${Math.round(m / 10) * 10} m` : `${Math.round(m / 50) * 50} m`;
const pad = n => String(n).padStart(2, '0');
export const clock = hour => { const m = Math.floor(((hour % 24) + 24) % 24 * 60 + 1e-6); return `${pad(m / 60 | 0)}:${pad(m % 60)}`; };
export const plural = (n, one, many = one + 's') => `${n} ${n === 1 ? one : many}`;

// ---- inventory. inv = [[id, n, meta] | null, ...]
export const slotWeight = s => s ? (ITEMS[s[0]]?.weight || 0) * s[1] : 0;
export const weightOf = inv => inv.reduce((a, s) => a + slotWeight(s), 0);
export const overloaded = inv => weightOf(inv) > MAX_WEIGHT;
/** the same rules the server applies to `move`: merge equal stacks, else swap whole stacks. Returns a new inventory, or null if illegal. */
export function moveItem(inv, from, to, n) {
  const a = inv[from], b = inv[to]; if (!a || from === to || to < 0 || to >= inv.length) return null;
  n = Math.max(1, Math.min(n ?? a[1], a[1])); const out = inv.map(s => s && [...s]), max = ITEMS[a[0]]?.stack || 1;
  if (!b) { out[to] = [a[0], n, ...(a.length > 2 ? [a[2]] : [])]; if (n === a[1]) out[from] = null; else out[from][1] -= n; return out; }
  if (b[0] === a[0] && max > 1) { const k = Math.min(n, max - b[1]); if (k <= 0) return null; out[to][1] += k; if (k === a[1]) out[from] = null; else out[from][1] -= k; return out; }
  if (n !== a[1]) return null;
  [out[from], out[to]] = [out[to], out[from]]; return out;
}
export const split = n => Math.max(1, Math.floor(n / 2));
/** what the pack offers for an item, in order; first is the double-click action */
export function itemActions(inv, i, slotHeld) {
  const s = inv[i]; if (!s) return []; const d = ITEMS[s[0]], out = [];
  if (!d) return ['drop'];
  if (['food', 'drink', 'med'].includes(d.kind)) out.push('use');
  if (d.kind === 'attach' && ITEMS[inv[slotHeld]?.[0]]?.suppressible && !inv[slotHeld][2]?.sup) out.push('attach');
  if (['weapon', 'melee', 'tool', 'throw'].includes(d.kind) && i < 6) out.push('hold');
  if (i >= 6 && !['ammo', 'material'].includes(d.kind)) out.push('belt');
  if (s[1] > 1 && inv.includes(null)) out.push('split');
  out.push('drop'); return out;
}
export function recipeState(r, inv, nearBench) {
  const need = Object.entries(r.in).map(([id, n]) => { const have = inv.reduce((a, s) => a + (s && s[0] === id ? s[1] : 0), 0); return { id, n, have, ok: have >= n }; });
  return { need, bench: !!r.bench && !nearBench, ok: need.every(q => q.ok) && (!r.bench || nearBench) };
}
export const sortedRecipes = (inv, bench) => RECIPES.map(r => ({ r, s: recipeState(r, inv, bench) })).sort((a, b) => b.s.ok - a.s.ok);
export function itemFacts(id, meta) {
  const d = ITEMS[id]; if (!d) return [];
  const f = [];
  if (d.kind === 'weapon') { f.push(['Damage', d.pellets ? `${d.dmg} x ${d.pellets}` : d.dmg], ['Range', `${d.range} m`], ['Magazine', meta?.mag !== undefined ? `${meta.mag} of ${d.mag}` : d.mag], ['Takes', ITEMS[d.ammo]?.name || d.ammo]); }
  if (d.kind === 'melee') f.push(['Damage', d.dmg], ['Swing', `${d.rate} s`], ['Effort', d.stamina]);
  if (d.food) f.push(['Food', `+${d.food}`]); if (d.water) f.push(['Water', `+${d.water}`]); if (d.heal) f.push(['Health', `+${d.heal}`]);
  if (d.stopsBleed) f.push(['Bleeding', 'Stops it']); if (d.cures) f.push(['Infection', 'Clears it']);
  if (d.stealthKill) f.push(['From behind', 'Silent kill']); if (d.chop) f.push(['Use', 'Fells trees']); if (d.build) f.push(['Use', 'Builds and repairs']); if (d.fuel) f.push(['Runs a generator', `${d.fuel} s`]);
  f.push(['Weighs', `${+(d.weight).toFixed(2)} kg`]); return f;
}
export const standingWord = v => v <= -60 ? 'Shoot on sight' : v <= -20 ? 'Distrusted' : v < 20 ? 'Stranger' : v < 60 ? 'Welcome' : 'One of us';
/** what matters right now: only problems, worst first. Values 0..100 */
export function vitals({ hp = 100, food = 100, water = 100, infection = 0, bleed = 0, weight = 0 }) {
  const out = [];
  if (bleed > 0) out.push({ id: 'bleed', text: 'Bleeding', help: 'Bandage it', sev: 3 });
  if (hp < 95) out.push({ id: 'hp', text: hp < 25 ? 'Badly hurt' : hp < 60 ? 'Wounded' : 'Bruised', v: hp / 100, sev: hp < 25 ? 3 : hp < 60 ? 2 : 1 });
  if (infection > 0) out.push({ id: 'infection', text: infection > 60 ? 'Fever' : 'Infected', help: 'Antibiotics', v: 1 - infection / 100, sev: infection > 60 ? 3 : 2 });
  if (water < 40) out.push({ id: 'water', text: water < 12 ? 'Parched' : 'Thirsty', v: water / 100, sev: water < 12 ? 3 : 1 });
  if (food < 35) out.push({ id: 'food', text: food < 10 ? 'Starving' : 'Hungry', v: food / 100, sev: food < 10 ? 3 : 1 });
  if (weight > MAX_WEIGHT) out.push({ id: 'weight', text: 'Overloaded', help: 'You are slower', sev: 2 });
  return out.sort((a, b) => b.sev - a.sev);
}
export const SOUND_LABEL = { helicopter: 'Helicopter', flare: 'Flare', siren: 'Siren', crate_pry: 'Prying metal', pistol: 'Gunshot', rifle: 'Gunshot', shotgun: 'Gunshot', pistol_suppressed: 'Muffled shot', rifle_suppressed: 'Muffled shot', explosion: 'Explosion', car_alarm: 'Car alarm', scream: 'Scream', glass: 'Glass', door_bash: 'Door being beaten', generator: 'Generator', sawmill: 'Sawmill', radio: 'Radio', noisemaker: 'Alarm clock', tin_alarm: 'Tin cans', chop: 'Chopping', tree_fall: 'Falling tree', hammer: 'Hammering', moan: 'Moaning' };
