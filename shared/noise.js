// THE noise table: every audible action, by radius (m) at which an outdoor zombie in the open just hears it.
export const NOISE = {
  sneak: 2, walk: 7, run: 16, land: 12, loot: 5, door: 9, door_bash: 32, glass: 38,
  melee: 14, chop: 42, tree_fall: 75, hammer: 45, place: 12,
  pistol: 150, pistol_suppressed: 38, rifle: 260, rifle_suppressed: 70, shotgun: 220, bow: 9,
  explosion: 420, car_alarm: 230, generator: 85, sawmill: 130, radio: 95, noisemaker: 110, tin_alarm: 60,
  scream: 45, moan: 17, body_fall: 14,
  // world events (server/game/events.js): a helicopter overhead, the flare it leaves, prying a crate, a herd on the move, a wired lockbox
  helicopter: 170, flare: 130, crate_pry: 26, herd: 60, siren: 200,
};
export const DAMP = { insideToOutside: 0.62, outsideToInside: 0.7, perFloor: 0.86, betweenBuildings: 0.5 };
/** Radius at which a listener hears a sound, given where both are. bs/bl = building id or -1, fs/fl = storeys */
export function effectiveRadius(radius, bs, fs, bl, fl) {
  if (bs < 0 && bl < 0) return radius;
  if (bs === bl) return radius * Math.pow(DAMP.perFloor, Math.abs(fs - fl));
  if (bs >= 0 && bl >= 0) return radius * DAMP.betweenBuildings;
  return radius * (bs >= 0 ? DAMP.insideToOutside : DAMP.outsideToInside);
}
