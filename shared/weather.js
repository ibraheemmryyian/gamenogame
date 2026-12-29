// The weather, worked out from the world's seed and the clock, so nobody has to send it. The same numbers as the Unreal
// client's sky (unreal/Source/Z1/Graphics/Rules/Z1Sky.cpp: Preset, Pick, At): unreal/Tests/wildlife_test.cpp holds the two
// against each other. Below them, what weather does to everything that lives. Played by server/game/weather.js.
export const WEATHERS = ['clear', 'cloudy', 'overcast', 'fog', 'rain', 'storm'];
/** cloud, fog, rain, wind, wet: each 0..1 */
export const PRESET = { clear: [.18, .04, 0, .25, 0], cloudy: [.45, .10, 0, .40, 0], overcast: [.80, .30, 0, .35, .1], fog: [.35, 1, 0, .10, .35], rain: [.90, .45, .65, .55, .85], storm: [1, .55, 1, 1, 1] };
const BLOCK_H = 3, CHANGE_H = .75, KEYS = ['cloud', 'fog', 'rain', 'wind', 'wet'];
function hash(a, b) { let h = (Math.imul(a, 0x9E3779B1) ^ (b + 0x7F4A7C15)) >>> 0; h ^= h >>> 16; h = Math.imul(h, 0x85EBCA6B) >>> 0; h ^= h >>> 13; h = Math.imul(h, 0xC2B2AE35) >>> 0; return (h ^ (h >>> 16)) >>> 0; }
/** the kind of weather in one block of three hours, counted from day 0, hour 0 */
export function pick(seed, block) {
  const roll = hash(seed >>> 0, block >>> 0) % 100, h = (((block * BLOCK_H) % 24) + 24) % 24;
  if (h >= 3 && h < 9 && roll < 40) return 'fog'; // misty mornings
  return roll < 40 ? 'clear' : roll < 62 ? 'cloudy' : roll < 74 ? 'overcast' : roll < 80 ? 'fog' : roll < 93 ? 'rain' : 'storm';
}
export const preset = kind => Object.fromEntries(KEYS.map((k, i) => [k, PRESET[kind][i]]));
/** what it is like at a moment: {cloud, fog, rain, wind, wet} */
export function weatherAt(seed, day, hour) {
  const total = day * 24 + hour, block = Math.floor(total / BLOCK_H), into = total - block * BLOCK_H, was = PRESET[pick(seed, block - 1)]; let now = PRESET[pick(seed, block)];
  if (into < CHANGE_H) { const q = into / CHANGE_H, t = q * q * (3 - 2 * q); now = now.map((v, i) => was[i] + (v - was[i]) * t); }
  const w = Object.fromEntries(KEYS.map((k, i) => [k, now[i]])); if (was[2] > .1) w.wet = Math.max(w.wet, .65 * (1 - into / BLOCK_H)); return w; // the ground takes its time to dry after rain
}

// --- what it does ------------------------------------------------------------------------------------------
/** how far a sound carries, against a still dry day: a storm hides a shot at half the distance */
export const carry = w => 1 - .38 * w.rain - .12 * Math.max(0, w.wind - .4);
/** how far anyone sees outdoors, the dead and the animals included */
export const sight = w => 1 - .6 * Math.max(0, w.fog - .1) ** 2 - .18 * w.rain;
/** rain from which an open fire goes out and cannot be lit without a roof */
export const DOUSE = .55;
/** how much faster blood and tracks go */
export const wash = w => 1 + 9 * w.rain;
/** soft ground takes a print: always in wet weather, a little of the time in dry */
export const soft = w => w.wet > .3;
