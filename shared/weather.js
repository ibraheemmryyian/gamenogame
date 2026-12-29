// What the weather is doing, from the world seed and the game clock. The same numbers as the Unreal sky
// (unreal/Source/Z1/Graphics/Rules/Z1Sky.cpp), so the dead are deafened by the rain you see falling.
const BLOCK_HOURS = 3, CHANGE_HOURS = 0.75; // one kind of weather lasts this long, and takes this long to arrive
// [rain, wind] of clear, cloudy, overcast, fog, rain, storm
const PRESET = [[0, 0.25], [0, 0.4], [0, 0.35], [0, 0.1], [0.65, 0.55], [1, 1]];
const CLEAR = 0, CLOUDY = 1, OVERCAST = 2, FOG = 3, RAIN = 4, STORM = 5;

function hash(a, b) {
  let h = (Math.imul(a, 0x9E3779B1) ^ ((b + 0x7F4A7C15) >>> 0)) >>> 0;
  h = (h ^ (h >>> 16)) >>> 0; h = Math.imul(h, 0x85EBCA6B) >>> 0; h = (h ^ (h >>> 13)) >>> 0; h = Math.imul(h, 0xC2B2AE35) >>> 0;
  return (h ^ (h >>> 16)) >>> 0;
}
function pick(seed, block) {
  const roll = hash(seed >>> 0, block >>> 0) % 100, start = ((block * BLOCK_HOURS) % 24 + 24) % 24;
  if (start >= 3 && start < 9 && roll < 40) return FOG; // misty mornings
  return roll < 40 ? CLEAR : roll < 62 ? CLOUDY : roll < 74 ? OVERCAST : roll < 80 ? FOG : roll < 93 ? RAIN : STORM;
}

/** { rain, wind }, each 0..1, at this day and hour */
export function weatherAt(seed, day, hour) {
  const total = day * 24 + hour, block = Math.floor(total / BLOCK_HOURS), into = total - block * BLOCK_HOURS;
  const now = PRESET[pick(seed, block)];
  if (into >= CHANGE_HOURS) return { rain: now[0], wind: now[1] };
  const before = PRESET[pick(seed, block - 1)], k = Math.min(1, Math.max(0, into / CHANGE_HOURS)), t = k * k * (3 - 2 * k);
  return { rain: before[0] + (now[0] - before[0]) * t, wind: before[1] + (now[1] - before[1]) * t };
}

/**
 * The share of a noise's reach a listener keeps in this weather. Rain drums and wind roars, out of doors most of all.
 * A wind under 0.3 is not heard at all, and a noise that carries 80 m or more loses half as much.
 */
export function weatherHearing(rain, wind, indoors, radius) {
  let lost = indoors ? 0.15 * rain : 0.35 * rain + 0.15 * Math.max(0, (wind - 0.3) / 0.7);
  if (radius >= 80) lost *= 0.5;
  return 1 - lost;
}
