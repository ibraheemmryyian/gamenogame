// THE noise table: every audible action, by radius (m) at which an outdoor zombie in the open just hears it.
export const NOISE = {
  sneak: 0, walk: 0, wade: 7, run: 16, land: 12, loot: 5, door: 9, door_bash: 32, glass: 38,
  melee: 14, chop: 42, tree_fall: 75, hammer: 45, place: 12,
  pistol: 150, pistol_suppressed: 38, rifle: 260, rifle_suppressed: 70, shotgun: 220, bow: 9,
  explosion: 420, car_alarm: 230, generator: 85, sawmill: 130, radio: 95, noisemaker: 110, tin_alarm: 60,
  scream: 45, moan: 17, body_fall: 14,
  // world events (server/game/events.js): a helicopter overhead, the flare it leaves, prying a crate, a herd on the move, a wired lockbox
  helicopter: 170, flare: 130, crate_pry: 26, herd: 60, siren: 200,
};
// sneaking and jogging (the default gait, 'walk') are silent on dry ground; only water gives them away ('wade'). How they travel: acoustics.js
