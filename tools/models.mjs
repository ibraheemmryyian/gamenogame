// Poly Haven models used as-is: which nodes, orientation (front +z, blade/barrel +z), triangle budgets.
const S = [512, 512, 256], M = [1024, 1024, 512], held = { origin: 'keep', dist: [0, 5, 14], ts: M };
export const MODELS = {
  // held items: grip at the origin
  pistol: { id: 'service_pistol', nodes: /_(pistol|slide|hammer|trigger)_a$/, rot: [0, -90, 0], ...held, tris: [5500, 900], origin: [0, 0, 0] },
  rifle_bolt: { id: 'bolt_action_rifle_7_62', skip: /bullet/, rot: [0, -90, 0], ...held, tris: [9000, 1800, 350], origin: [0, 0, 0] },
  baseball_bat: { id: 'baseball_bat', rot: [90, 0, 0], ...held, tris: [2000, 300] }, crowbar: { id: 'crowbar_01', rot: [90, 0, 0], ...held, tris: [2300, 400] },
  machete: { id: 'machete', rot: [90, 0, 0], ...held, tris: [2500, 400] }, axe: { id: 'wooden_axe_02', rot: [90, 0, 0], ...held, tris: [2218, 400] },
  sledgehammer: { id: 'sledgehammer_01', rot: [90, 0, 0], ...held, tris: [2596, 400], origin: [0, 0, .52] }, hammer: { id: 'cross_pein_hammer', rot: [90, 0, 0], ...held, tris: [2124, 400], origin: [0, 0, .02] },
  grenade: { id: 'stick_grenade', rot: [90, 0, 0], ...held, ts: S, tris: [2500, 400] },
  
  // loot
  ammo_box: { id: 'ammo_box', ts: S, tris: [2500, 400] }, medical_box: { id: 'medical_box', ts: S, tris: [2500, 400] }, medical_tape: { id: 'medical_tape', ts: S, tris: [1408, 200] }, jerrycan: { id: 'metal_jerrycan', ts: S, tris: [4000, 600] },
  alarm_clock: { id: 'alarm_clock_01', ts: S, tris: [4000, 500] }, can_food: { id: 'long_life_food', nodes: /beans/, ts: S, tris: [1512, 250] }, can_rusted: { id: 'can_rusted', ts: S, tris: [1200, 200] }, apple: { id: 'food_apple_01', ts: [256, 256, 128], tris: [1000, 150] }, potato: { id: 'sweet_potato', ts: [256, 256, 128], tris: [900, 150] }, electronics: { id: 'circuit_board', ts: S, scale: .55, tris: [3500, 500] },
  // furniture
  wheelchair: { id: 'wheelchair_01', tris: [8000, 1500, 300] }, cabinet_metal: { id: 'worn_metal_rack', tris: [4500, 900, 200] }, chair: { id: 'SchoolChair_01', tris: [3500, 700, 150] }, cart: { id: 'tool_cart', tris: [6500, 1200, 250] },
  shelf_metal: { id: 'steel_frame_shelves_01', scale: .1, tris: [4348, 900, 200] }, shelf_metal2: { id: 'steel_frame_shelves_03', tris: [5000, 1000, 200] }, desk_office: { id: 'metal_office_desk', tris: [5000, 900, 200] }, cabinet_drawer: { id: 'drawer_cabinet', tris: [6000, 1000, 200] }, shelf_wood: { id: 'wooden_bookshelf_worn', tris: [5000, 900, 200] },
  table_round: { id: 'round_wooden_table_01', tris: [4500, 800, 150] }, crate_wood: { id: 'wooden_crate_01', tris: [4000, 700, 150] }, box_cardboard: { id: 'cardboard_box_01', tris: [3500, 500, 100] }, barrel: { id: 'Barrel_01', tris: [2682, 500, 120] }, nightstand: { id: 'painted_wooden_nightstand', tris: [470, 200] }, cabinet_wood: { id: 'painted_wooden_cabinet', tris: [2227, 500, 100] },
  sofa: { id: 'sofa_03', tris: [5000, 900, 180] }, sofa2: { id: 'sofa_02', tris: [2728, 500, 120] }, table_coffee: { id: 'modern_coffee_table_01', tris: [4500, 800, 150] }, armchair: { id: 'modern_arm_chair_01', tris: [4500, 800, 150] }, television: { id: 'Television_01', tris: [1918, 400, 80] }, stove: { id: 'electric_stove', tris: [6000, 1000, 200] }, table_wood: { id: 'painted_wooden_table', tris: [600, 200] }, dresser: { id: 'WoodenTable_03', tris: [2298, 500, 100] }, table_dining: { id: 'dining_table', tris: [1048, 300, 60] }, bench: { id: 'WoodenTable_01', tris: [952, 300, 60] }, register: { id: 'CashRegister_01', tris: [5000, 800, 150] },
  crate_plastic: { id: 'plastic_crate_01', tris: [5000, 2200, 700] }, crate_military: { id: 'wooden_military_crate', tris: [6000, 1000, 200] }, crate_military2: { id: 'old_military_crate', nodes: /_a$/, tris: [5000, 900, 200] }, plant_pot: { id: 'potted_plant_01', skip: /pebbles/, tris: [7000, 1600, 400], foliage: true, alphaTest: .35 },
  // structures and sites
  generator: { id: 'portable_generator', tris: [7000, 1200, 250] }, radio: { id: 'vintage_radio_transceiver', tris: [6000, 900, 200] }, fire_pit: { id: 'stone_fire_pit', origin: 'keep', tris: [3887, 700, 150] }, planter: { id: 'planter_box_01', tris: [4000, 700, 150] }, tyre: { id: 'old_tyre', ts: S, tris: [2000, 400, 80] }, stool: { id: 'wooden_stool_01', ts: S, tris: [2500, 400, 80] }, aircon: { id: 'exterior_aircon_unit', nodes: /rusted/, tris: [4500, 700, 120] },
  // street
  hydrant: { id: 'fire_hydrant', nodes: /aged/, tris: [5000, 800, 150] }, trash_can: { id: 'metal_trash_can', nodes: /^metal_trash_can_rust(_handle.*)?$/, tris: [4500, 700, 150] }, trashbag: { id: 'trashbag', tris: [3000, 500, 100] }, road_barrier: { id: 'concrete_road_barrier', tris: [2500, 400, 80] },
  fence_chainlink: { id: 'modular_chainlink_fence', nodes: /^modular_chainlink_fence_double$/, ts: [1024, 1024, 512], alphaTest: .5, tris: [3054, 700] },
  // nature
  rock: { id: 'boulder_01', origin: 'keep', tris: [4500, 900, 200], dist: [0, 25, 80] }, rock2: { id: 'namaqualand_boulder_02', tris: [4500, 900, 200], dist: [0, 25, 80] }, chair_plastic: { id: 'plastic_monobloc_chair_01', ts: S, tris: [2500, 500, 100] }, gas_tank: { id: 'propane_tank', ts: S, tris: [2500, 500, 100] },
  searchlight: { id: 'flood_lights', nodes: /standing_double_a_(?!cable)/, tris: [6500, 1200, 250] }, floodlight: { id: 'flood_lights', nodes: /standing_single_(?!cable)/, tris: [4500, 900, 200] },
  rock3: { id: 'rock_moss_set_01', nodes: /rock04/, tris: [4500, 900, 200], dist: [0, 30, 90] }, stump: { id: 'tree_stump_01', origin: 'keep', tris: [4500, 900, 150] },
  fern: { id: 'fern_02', nodes: /_b$/, foliage: true, tris: [2384, 600], dist: [0, 12] },  
  grass_clump: { id: 'grass_medium_02', nodes: /_d$/, foliage: true, tris: [1300, 350], dist: [0, 10], ts: S }, grass_tall: { id: 'grass_medium_02', nodes: /_e$/, foliage: true, tris: [1100, 300], dist: [0, 10], ts: S }, weed: { id: 'weed_plant_02', nodes: /_a_/, foliage: true, scale: 1.6, tris: [900, 250], dist: [0, 10], ts: S },
};
