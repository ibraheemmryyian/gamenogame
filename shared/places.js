// The outer country: places added when the map grew from 1536 m to 2048 m. Everything here is in world metres
// (centred on the city-side origin, +x east, +z south), so it reads the same at any map size. They draw on their
// own dice and are appended after the old map's buildings, roads and cars, so nothing that was there moves.

/** added to worldgen's SITES. r = half the side of the flattened square */
export const PLACES = [
  { id: 'millbrook', name: 'Millbrook',           kind: 'village',  at: [-680, -640], r: 80 },
  { id: 'airfield',  name: 'Cutler Airfield',     kind: 'airfield', at: [380, -725],  r: 60 },
  { id: 'ironworks', name: 'Harlow Ironworks',    kind: 'works',    at: [750, -240],  r: 66 },
  { id: 'orchard',   name: 'Sunfield Orchards',   kind: 'orchard',  at: [715, 690],   r: 72 },
  { id: 'motel',     name: 'Greyfield Motel',     kind: 'motel',    at: [-70, 800],   r: 46 },
  { id: 'blackwater', name: 'Blackwater Landing', kind: 'landing',  at: [-600, 620],  r: 40 },
  { id: 'quarry',    name: 'Stonecut Quarry',     kind: 'quarry',   at: [-750, 150],  r: 68 },
  { id: 'station',   name: 'Kestrel Station',     kind: 'station',  at: [380, 800],   r: 36 },
];
/** a second lake, west of the old one */
export const BLACKWATER = { at: [-730, 700], r: 95 };

/** centre lines: [kind, half width, points]. The first four carry the old highways on to the new edges */
export const ROADS = [
  ['highway', 5, [[-768, -38], [-900, -30], [-1024, -18]]],
  ['highway', 5, [[768, -38], [890, -62], [1024, -50]]],
  ['highway', 5, [[42, -768], [62, -890], [52, -1024]]],
  ['highway', 5, [[22, 768], [0, 892], [12, 1024]]],
  ['dirt', 3.5, [[-468, -438], [-520, -540], [-592, -640]]],            // Pinefall -> Millbrook
  ['highway', 4, [[-592, -640], [-680, -640], [-768, -640], [-850, -665]]], // Millbrook's main street
  ['dirt', 3.5, [[45, -724], [120, -690], [200, -686], [350, -686]]],   // north highway -> the airfield
  ['highway', 4, [[350, -686], [600, -686]]],                           // the apron road along the hangars
  ['highway', 15, [[170, -764], [640, -764]]],                          // the runway
  ['dirt', 3.5, [[768, -38], [756, -100], [750, -174]]],                // east highway -> the ironworks
  ['dirt', 3, [[426, 362], [412, 384], [412, 436], [480, 500], [590, 590], [643, 686]]], // Checkpoint Echo -> the orchards
  ['dirt', 3, [[18, 792], [-24, 800], [-70, 800]]],                     // south highway -> the motel
  ['dirt', 3, [[22, 768], [180, 806], [344, 800]]],                     // south highway -> Kestrel
  ['dirt', 3, [[-414, 584], [-500, 596], [-562, 614]]],                 // Lakeside Camp -> Blackwater
  ['dirt', 3.5, [[-768, -38], [-778, 30], [-754, 84]]],                 // west highway -> the quarry
];

/** the quarry's pit: a flattened square this far below its rim */
export const PIT = { at: [-750, 172], half: 30, depth: 9, fall: 16 };

// parked and abandoned: [x, z, heading] from the place's centre
const CARS = {
  millbrook: [[-52, -5, 1.6], [-12, 6, 1.5], [34, -5, 1.6], [58, 6, 0.1], [62, -4, 1.4]],
  airfield: [[-110, 14, 0.2], [20, 16, 1.7], [120, 18, 3.0]],
  ironworks: [[-8, -10, 0.4], [8, 6, 1.9], [-30, 4, 1.5]],
  motel: [[-26, -14, 0], [-14, -14, 0.05], [2, 14, 3.1], [-32, 12, 3.2], [28, -8, 1.2]],
  blackwater: [[2, 4, 1.1]], quarry: [[-10, -34, 1.5]], station: [[0, -4, 1.6], [14, -2, 0.3]], orchard: [[14, -30, 2.4]],
};

// [type, x, z (of the north-west corner, from the place's centre), w, d, floors, door side 0=N 1=E 2=S 3=W]
const BUILDINGS = {
  millbrook: [
    ['store', -66, -20, 16, 11, 1, 2], ['house', -44, -20, 14, 10, 2, 2], ['police', -24, -22, 16, 12, 2, 2], ['house', -2, -19, 13, 9, 1, 2],
    ['hardware', 18, -21, 18, 12, 1, 2], ['house', 44, -20, 14, 10, 2, 2],
    ['house', -66, 9, 15, 10, 1, 0], ['house', -44, 9, 13, 9, 2, 0], ['apartment', -24, 10, 22, 14, 2, 0], ['house', 6, 9, 14, 10, 1, 0],
    ['store', 26, 9, 15, 11, 1, 0], ['gas', 52, 10, 14, 9, 1, 0],
    ['house', -44, -48, 14, 10, 1, 2], ['house', 8, -48, 15, 11, 2, 2], ['barn', -56, 38, 20, 13, 1, 0], ['house', 4, 38, 13, 10, 1, 0],
  ],
  airfield: [
    ['warehouse', -128, -16, 30, 20, 1, 0], ['warehouse', -84, -16, 30, 20, 1, 0], ['warehouse', -40, -16, 30, 20, 1, 0], ['warehouse', 4, -16, 30, 20, 1, 0],
    ['police', 62, -12, 12, 12, 4, 0], ['barracks', 96, -10, 22, 10, 1, 0], ['barracks', 128, -10, 22, 10, 1, 0],
    ['barracks', 160, -10, 22, 10, 1, 0], ['gas', -150, 6, 14, 9, 1, 0],
  ],
  ironworks: [
    ['warehouse', -46, -46, 30, 20, 1, 2], ['warehouse', -4, -46, 26, 18, 1, 2], ['warehouse', 30, -40, 22, 18, 1, 3],
    ['warehouse', -46, 20, 28, 20, 1, 0], ['hardware', 2, 24, 18, 12, 1, 0], ['apartment', 28, 16, 20, 14, 3, 3], ['warehouse', -52, -10, 18, 14, 1, 1],
  ],
  orchard: [
    ['barn', -10, -56, 22, 14, 1, 2], ['house', 22, -52, 16, 11, 2, 2], ['barn', 40, -16, 14, 20, 1, 3], ['house', 36, 24, 14, 10, 1, 3], ['cabin', 4, 46, 8, 7, 1, 0],
  ],
  motel: [
    ['apartment', -34, -30, 40, 10, 2, 2], ['apartment', -34, 18, 40, 10, 2, 0], ['store', 14, -30, 16, 11, 1, 2], ['gas', 16, 18, 14, 9, 1, 0],
  ],
  blackwater: [
    ['cabin', -30, -24, 8, 7, 1, 2], ['cabin', -12, -28, 9, 7, 1, 2], ['cabin', 8, -24, 8, 7, 1, 2], ['store', 18, -4, 12, 9, 1, 3],
    ['cabin', -32, 6, 9, 7, 1, 1], ['barn', -10, 16, 18, 12, 1, 0], ['cabin', 20, 22, 8, 7, 1, 0],
  ],
  quarry: [
    ['warehouse', -52, -56, 24, 16, 1, 2], ['cabin', -16, -54, 9, 7, 1, 2], ['cabin', 2, -54, 8, 7, 1, 2], ['hardware', 24, -56, 18, 12, 1, 2], ['warehouse', 46, 10, 16, 22, 1, 3],
  ],
  station: [
    ['barracks', -24, -28, 22, 10, 1, 2], ['police', 6, -28, 16, 12, 3, 2], ['warehouse', -26, 10, 20, 16, 1, 0], ['cabin', 12, 14, 8, 7, 1, 0],
  ],
};

// fenced yards: [id, half side, kind, gates [{dir, offset from the centre, width}]]
const FENCES = [['ironworks', 60, 'concrete', [{ dir: 0, at: -2, w: 8 }, { dir: 3, at: -4, w: 6 }]], ['station', 34, 'concrete', [{ dir: 3, at: -3, w: 8 }]]];

/** puts the places' buildings, fences, rocks and orchard rows into the world being generated. site(id) gives cells */
export function buildPlaces({ site, add, fences }) {
  for (const [id, list] of Object.entries(BUILDINGS)) {
    const s = site(id);
    for (const [type, dx, dz, w, d, floors, face] of list) add(type, s.x + dx, s.z + dz, w, d, floors, face, id);
  }
  for (const [id, r, kind, gates] of FENCES) {
    const s = site(id);
    fences.push({ x0: s.x - r, z0: s.z - r, x1: s.x + r, z1: s.z + r, kind, gates: gates.map(g => ({ dir: g.dir, at: (g.dir % 2 ? s.z : s.x) + g.at, w: g.w })), site: id });
  }
}

// what stands at each place: [model, x, z from the centre, turn, cells it blocks along its front, and across]
export const PROPS = {
  millbrook: [['water_tower', 30, -44, 0, 1, 1], ['bus_stop', 0, -8, 0, 1, 3]],
  airfield: [['wreck_plane', 70, 16, 0.35, 8, 1], ['windsock', -24, 14, 0, 1, 1], ['fuel_drums', -62, 15, 0.3, 2, 2], ['fuel_drums', 40, 10, 1.9, 2, 2]],
  quarry: [['excavator', -15, 27, 0.7, 3, 3], ['stone_blocks', 14, 16, 0.2, 3, 2], ['stone_blocks', 18, 34, 1.7, 3, 2], ['stone_blocks', -12, -39, 0.1, 3, 2], ['fuel_drums', 30, -36, 0, 2, 2]],
  motel: [['motel_sign', 38, 8, 1.57, 1, 3], ['vending_machine', -37, -22, -1.57, 1, 1], ['vending_machine', 9, 22, -1.57, 1, 1]],
  ironworks: [['chimney', -14, -20, 0, 3, 3], ['pipe_stack', 18, -12, 0, 5, 2], ['scrap_heap', -22, 8, 0, 3, 3], ['scrap_heap', 40, -6, 2.1, 3, 3], ['fuel_drums', 24, 4, 0.8, 2, 2]],
  orchard: [['tractor', 8, -22, 0.6, 3, 2], ['apple_crates', -10, -34, 0, 1, 1], ['apple_crates', -12, 8, 1.6, 1, 1], ['apple_crates', 20, -38, 0.4, 1, 1], ['hay_bales', 32, -4, 0.1, 1, 3], ['hay_bales', 2, -34, 1.6, 1, 3]],
  blackwater: [['rowboat', -38, 31, -1.0, 4, 1], ['net_rack', -24, -6, 0.4, 1, 3], ['rowboat', -38, 39, 0.3, 4, 1]],
  station: [['radio_mast', 24, 0, 0, 2, 2], ['satellite_dish', -26, -4, 2.2, 2, 2]],
};
// extra blocked spots a footprint cannot describe: the water tower is walked under, between its four legs
const LEGS = { water_tower: [[1.7, 1.7], [1.7, -1.7], [-1.7, 1.7], [-1.7, -1.7]] };

/** wrecks and parked cars around the places, then street lamps down Millbrook and boulders in the quarry's floor */
export function dressPlaces({ site, car, prop, rng }) {
  for (const [id, list] of Object.entries(CARS)) { const s = site(id); for (const [x, z, rot] of list) car(s.x + x, s.z + z, rot + rng.range(-0.12, 0.12)); }
  { const s = site('millbrook'); for (let x = -64; x <= 64; x += 26) prop('street_lamp', s.x + x, s.z - 6, 0); }
  // what stands there. A big thing blocks more than its own cell with unseen props named '_'
  for (const [id, list] of Object.entries(PROPS)) {
    const s = site(id);
    for (const [model, x, z, rot, long, wide] of list) {
      const X = s.x + x, Z = s.z + z, fx = Math.sin(rot), fz = Math.cos(rot);
      prop(model, X, Z, rot);
      for (const [dx, dz] of LEGS[model] || []) prop('_', X + dx, Z + dz);
      for (let i = -(long - 1) / 2; i <= (long - 1) / 2; i++) for (let j = -(wide - 1) / 2; j <= (wide - 1) / 2; j++)
        if (i || j) prop('_', X + fx * i + fz * j, Z + fz * i - fx * j);
    }
  }
}
/** what grows and lies there: orchard rows, and fallen stone in the quarry */
export function growPlaces({ site, tree, rock, free, rng }) {
  { const s = site('orchard'); for (let x = s.x - 62; x <= s.x - 18; x += 9) for (let z = s.z - 58; z <= s.z + 58; z += 9) if (free(x, z)) tree('broadleaf', x + 0.5, z + 0.5, 0.65 + rng.range(0, 0.15), rng.range(0, 6.3)); }
  { const s = site('quarry'); for (let k = 0; k < 40; k++) { const x = s.x + rng.int(-30, 30), z = s.z + rng.int(-6, 50); if (free(x, z)) rock(x + 0.5, z + 0.5, 0.6 + rng.range(0, 1.6), rng.range(0, 6.3)); } }
}
