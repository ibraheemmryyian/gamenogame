// What to download, from where. Everything here is CC0 or CC-BY; CREDITS.md lists the CC-BY authors.
export const UA = 'game-asset-builder/1.0';
export const PH_MODELS = {
  // id: resolution of the source textures
  service_pistol: '2k', bolt_action_rifle_7_62: '2k', baseball_bat: '1k', crowbar_01: '1k', machete: '1k', wooden_axe_02: '1k',
  sledgehammer_01: '1k', cross_pein_hammer: '1k', stick_grenade: '1k', ammo_box: '1k', medical_box: '1k', medical_tape: '1k',
  metal_jerrycan: '1k', alarm_clock_01: '1k', vintage_flashlight: '1k', russian_food_cans_01: '1k', can_rusted: '1k',
  food_apple_01: '1k', sweet_potato: '1k', circuit_board: '1k', old_military_crate: '1k', ornate_medieval_dagger: '1k', long_life_food: '1k',
  old_bed_frame: '1k', metal_office_desk: '1k', SchoolChair_01: '1k', steel_frame_shelves_01: '1k', steel_frame_shelves_03: '1k',
  worn_metal_rack: '1k', wooden_bookshelf_worn: '1k', Sofa_01: '1k', sofa_02: '1k', ArmChair_01: '1k', Television_01: '1k', electric_stove: '1k',
  drawer_cabinet: '1k', painted_wooden_cabinet: '1k', painted_wooden_nightstand: '1k', ClassicNightstand_01: '1k', WoodenTable_01: '1k', CoffeeTable_01: '1k',
  round_wooden_table_01: '1k', wheelchair_01: '1k', tool_cart: '1k', industrial_storage_cart: '1k', wooden_crate_01: '1k', cardboard_box_01: '1k', Barrel_01: '1k',
  wooden_military_crate: '1k', plastic_crate_01: '1k', CashRegister_01: '1k', potted_plant_01: '1k', potted_plant_04: '1k', planter_box_01: '1k',
  portable_generator: '1k', flood_lights: '1k', portable_searchlight: '1k', vintage_radio_transceiver: '1k', stone_fire_pit: '1k',
  concrete_road_barrier: '1k', street_lamp_01: '1k', street_lamp_02: '1k', fire_hydrant: '1k', metal_trash_can: '1k', trashbag: '1k',
  modular_chainlink_fence: '1k', boulder_01: '1k', rock_moss_set_01: '1k', namaqualand_boulder_02: '1k', fern_02: '1k', shrub_01: '1k', shrub_02: '1k',
  shrub_03: '1k', shrub_04: '1k', exterior_aircon_unit: '1k', tree_stump_01: '1k', dead_tree_trunk: '1k', dead_quiver_trunk: '1k', weed_plant_02: '1k', nettle_plant: '1k',
  sofa_03: '1k', modern_arm_chair_01: '1k', modern_coffee_table_01: '1k', dining_table: '1k', WoodenTable_02: '1k', WoodenTable_03: '1k', painted_wooden_table: '1k', rusted_wheel_rim_01: '1k', plastic_monobloc_chair_01: '1k', old_gas_mask: '1k', propane_tank: '1k', television_02: '1k', jacaranda_tree: '1k', fir_sapling: '1k', pine_sapling_small: '1k', grass_bermuda_01: '1k', grass_medium_02: '1k', wooden_stool_01: '1k', old_tyre: '1k', bark_debris_01: '1k',
};
// Output name -> Poly Haven texture id (first that exists wins). Raw ids work as names too.
export const PH_TEXTURES = {
  asphalt: 'asphalt_02', asphalt_cracked: 'asphalt_04', pavement: 'concrete_pavement', forest: 'forest_leaves_03', forest_floor: 'forest_ground_04',
  grass: 'leafy_grass', grass_dry: 'sparse_grass', mud: 'brown_mud_leaves_01', gravel: 'gravel_road', rock: 'rock_face_03',
  brick: 'red_brick_03', brick_old: 'brick_wall_001', brick_painted: 'brick_wall_006', concrete: 'concrete_wall_006', concrete_dirty: 'concrete_wall_008', plaster: 'plastered_wall_02', plaster_old: 'plastered_wall_04',
  plaster_grey: 'grey_plaster', siding: 'weathered_plank_siding', wood_floor: 'wood_floor_worn', tiles: 'dirty_tiles', concrete_floor: 'concrete_floor_worn_001',
  roof_tiles: 'grey_roof_tiles', corrugated: 'corrugated_iron_02', rust: 'rusty_metal_02', metal: 'metal_plate', bark: 'bark_brown_02', bark_pine: 'pine_bark',
  planks: 'wood_planks_grey', carpet: 'dirty_carpet', fabric: 'rough_linen', leather: 'fabric_leather_02', bark_dead: 'bark_willow',
};
export const PH_HDRIS = { day: 'kloofendal_overcast_puresky', dusk: 'qwantani_dusk_1_puresky', night: 'qwantani_night_puresky' };
const MHR = 'https://raw.githubusercontent.com/makehumancommunity/makehuman/master/makehuman/data/';
export const MH_BASE = MHR;
export const MH_PACKS = {
  makehuman_system_assets: 'cc0', shirts01: 'cc0', pants01: 'cc0', hats02: 'cc0', skins03: 'cc0', masks01: 'cc0',
  shirts02: 'ccby', pants02: 'ccby', equipment03: 'cc-by', suits03: 'cc-by', hats03: 'cc-by',
};
export const MH_HOSTS = ['https://files2.makehumancommunity.org/asset_packs/', 'https://files.makehumancommunity.org/asset_packs/', 'https://files1.makehumancommunity.org/asset_packs/'];
export const CMU_BASE = 'https://raw.githubusercontent.com/una-dinosauria/cmu-mocap/master/data/';
export const CMU = ['104_41', '104_42', '120_22', '105_16', '105_24', '105_26', '91_09', '111_03', '90_16', '90_18', '140_01', '139_16', '02_05', '02_03',
  '09_01', '09_02', '16_35', '16_36', '02_01', '07_01', '136_09', '13_33', '79_01', '139_29', '124_07', '140_08', '140_09', '137_28', '141_16', '13_01', '35_01',
  '142_01', '139_17', '139_18', '113_08', '77_02', '14_24', '13_29', '113_25', '40_10', '14_06', '15_05', '80_01', '111_17', '114_01', '88_05', '127_03', '104_01', '91_01', '105_01', '56_03', '20_08', '21_08', '62_07', '82_08', '77_02', '114_05', '111_06', '111_07', '111_28', '14_33', '104_02', '104_03', '91_16', '76_01', '81_05', '113_21', '77_19', '77_33', '120_08', '75_19'];
// optional detail morphs (paths under data/targets without extension)
export const MH_DETAILS = [
  ...['l', 'r'].flatMap(s => [`cheek/${s}-cheek-volume-decr`, `cheek/${s}-cheek-inner-decr`, `cheek/${s}-cheek-bones-incr`, `cheek/${s}-cheek-volume-incr`, `eyes/${s}-eye-bag-incr`, `eyes/${s}-eye-bag-in`,
    `eyes/${s}-eye-push1-in`, `eyes/${s}-eye-push2-in`, `eyes/${s}-eye-scale-decr`, `eyes/${s}-eye-height2-decr`, `eyes/${s}-eye-eyefold-down`]),
  'head/head-age-incr', 'head/head-fat-decr', 'head/head-fat-incr', 'head/head-square', 'head/head-oval', 'head/head-triangular', 'head/head-rectangular', 'forehead/forehead-temple-decr',
  'nose/nose-hump-incr', 'nose/nose-width1-incr', 'nose/nose-width2-decr', 'nose/nose-volume-decr', 'nose/nose-volume-incr', 'nose/nose-scale-vert-incr', 'nose/nose-point-down', 'nose/nose-point-up',
  'mouth/mouth-scale-horiz-incr', 'mouth/mouth-scale-horiz-decr', 'mouth/mouth-lowerlip-volume-decr', 'mouth/mouth-upperlip-volume-decr', 'mouth/mouth-angles-down', 'neck/neck-scale-horiz-decr', 'neck/neck-scale-depth-decr',
  'stomach/stomach-tone-decr', 'torso/torso-vshape-incr', 'expression/units/caucasian/mouth-open', 'expression/units/caucasian/mouth-retraction', 'expression/units/caucasian/eyebrows-left-down', 'expression/units/caucasian/eyebrows-right-down',
];
