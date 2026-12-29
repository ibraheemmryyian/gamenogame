// Player construction. A blueprint is placed first, then each hammer blow installs one unit of material (NOISE.hammer).
// place: 'edge'  occupies `len` consecutive 1 m cell edges along the wall (nav edges become EDGE.STRUCT)
//        'cell'  occupies w x d cells (blocks: sets NF.BLOCKED)
//        'open'  attaches to an existing DOOR/WINDOW edge of any building, on any storey
const B = (id, name, place, cost, hp, extra = {}) => ({ id, name, place, cost, hp, ...extra });
export const BUILDABLES = Object.fromEntries([
  B('wall_log', 'Log Wall', 'edge', { log: 3 }, 900, { len: 2, h: 2.8, tier: 1 }),
  B('wall_plank', 'Plank Wall', 'edge', { plank: 6, nails: 12 }, 450, { len: 2, h: 2.5, tier: 1 }),
  B('wall_scrap', 'Reinforced Wall', 'edge', { log: 2, scrap: 8, nails: 16 }, 1900, { len: 2, h: 3, tier: 2 }),
  B('wall_metal', 'Sheet Metal Wall', 'edge', { sheet_metal: 3, log: 1, nails: 10 }, 2600, { len: 2, h: 3, tier: 2 }), // crafted plates: the strongest wall, and the fewest hammer blows to put up
  B('gate', 'Log Gate', 'edge', { log: 4, scrap: 2, nails: 10 }, 800, { len: 2, h: 2.8, gate: 1, tier: 1 }),
  B('barricade', 'Board Up', 'open', { plank: 3, nails: 8 }, 380, { len: 1, tier: 1 }),
  B('spikes', 'Stake Line', 'cell', { log: 2 }, 260, { w: 2, d: 1, blocks: 0, hazard: 18, tier: 1 }),
  B('deadfall', 'Deadfall Trap', 'cell', { log: 3 }, 200, { w: 2, d: 2, blocks: 0, trap: 260, tier: 1 }), // a log on a trigger stick: drops on whatever walks under, then has to be set again
  B('campfire', 'Campfire', 'cell', { log: 1 }, 80, { w: 1, d: 1, blocks: 1, light: 9, cook: 1, tier: 1 }),
  B('dryrack', 'Drying Rack', 'cell', { log: 2, plank: 2 }, 100, { w: 2, d: 1, blocks: 1, dries: ['raw_meat', 'jerky', 2], tier: 1 }), // raw meat hung in the air keeps as jerky: slower than a fire, but it can be left
  B('lantern', 'Lantern Post', 'cell', { log: 1, cloth: 1, fuel: 1 }, 90, { w: 1, d: 1, blocks: 1, light: 16, tier: 1 }), // light to build by, with no generator
  B('shelter', 'Log Shelter', 'cell', { log: 8 }, 700, { w: 3, d: 3, blocks: 0, spawn: 1, tier: 1 }),
  B('bed', 'Bedroll', 'cell', { cloth: 5 }, 60, { w: 1, d: 2, blocks: 0, spawn: 1, tier: 1 }),
  B('chest', 'Storage Crate', 'cell', { plank: 6, nails: 8 }, 220, { w: 1, d: 1, blocks: 1, store: 24, tier: 1 }),
  B('lograck', 'Log Holder', 'cell', { log: 4 }, 320, { w: 3, d: 2, blocks: 1, logs: 12, tier: 1 }), // whole logs stacked between stakes: hammers and the mill draw from it
  B('workbench', 'Workbench', 'cell', { plank: 8, scrap: 4, nails: 16 }, 260, { w: 2, d: 1, blocks: 1, bench: 1, tier: 1 }),
  B('tower', 'Watchtower', 'cell', { log: 10, plank: 8, nails: 24 }, 900, { w: 3, d: 3, blocks: 1, deckY: 4, climb: 1, tier: 2 }),
  B('garden', 'Garden Plot', 'cell', { plank: 4, potato: 2 }, 120, { w: 2, d: 2, blocks: 0, grows: 'potato', tier: 1 }),
  B('rain', 'Rain Collector', 'cell', { plank: 4, cloth: 4, tin: 4 }, 140, { w: 1, d: 1, blocks: 1, gives: 'water', tier: 1 }),
  B('tin_alarm', 'Tin Can Line', 'cell', { tin: 4, cloth: 1 }, 20, { w: 2, d: 1, blocks: 0, tin: 1, tier: 1 }),
  B('generator', 'Generator', 'cell', { scrap: 12, electronics: 4, fuel: 1 }, 400, { w: 2, d: 1, blocks: 1, noise: 'generator', power: 6, fuelUse: 1, tier: 3 }),
  B('floodlight', 'Floodlight', 'cell', { scrap: 4, electronics: 2 }, 160, { w: 1, d: 1, blocks: 1, needs: 1, light: 30, tier: 3 }),
  B('sawmill', 'Sawmill', 'cell', { log: 6, scrap: 14, electronics: 3 }, 500, { w: 3, d: 2, blocks: 1, needs: 2, noise: 'sawmill', converts: ['log', 'plank', 6], tier: 3 }),
  B('fence_electric', 'Electric Fence', 'edge', { scrap: 6, electronics: 2, plank: 2 }, 700, { len: 2, h: 2.4, needs: 1, shock: 30, tier: 3 }),
  B('radio', 'Radio Mast', 'cell', { scrap: 10, electronics: 6 }, 260, { w: 1, d: 1, blocks: 1, needs: 1, noise: 'radio', recruits: 1, tier: 3 }),
].map(b => [b.id, b]));
/** cells covered by a 'cell' buildable; x,z = min corner cell; rot 0/2 keeps w x d, 1/3 swaps */
export function footprint(def, x, z, rot) { const w = rot & 1 ? def.d : def.w, d = rot & 1 ? def.w : def.d, out = []; for (let j = 0; j < d; j++) for (let i = 0; i < w; i++) out.push([x + i, z + j]); return out; }
/** edges covered by an 'edge' buildable: [cellX, cellZ, dir]. rot = dir of the edge; run extends +x (rot 0/2) or +z (rot 1/3) */
export function edgeRun(def, x, z, rot) { const out = []; for (let i = 0; i < def.len; i++) out.push(rot & 1 ? [x, z + i, rot] : [x + i, z, rot]); return out; }
