// Wild animals, birds, bodies and the traces people leave: names and numbers shared by the server and the clients.
// The server decides (server/game/wildlife.js, server/game/happenings.js); clients draw. See docs/plans/2026-12-28-living-world.md.
// Wire (all JSON, positions in world metres):
//   fauna    {a:[id,kind,x*10,z*10,yaw*100,state,speed*10, ...]}  five times a second: every ground animal near you. Absent = gone.
//   flock    {id,kind,n,s,x,y,z,r,up?,x0?,y0?,z0?,dur?,at?}       when a flock near you does something else. `flockGone {id}`
//   trace    {id,kind,x,y,z,yaw,...}                              carcasses, blood, prints and scenes near you. `traceGone {id}`
//   sound    {k,x,y,z,r,by:0}                                     the ordinary sound message, with the kinds in CRY
//   interact {kind:'wild', id}                                    butcher a carcass or search a scene

/** order = the number on the wire: only ever add at the end */
export const ANIMALS = ['deer', 'boar', 'rabbit', 'fox', 'dog', 'rat'];
export const FLOCKS = ['starling', 'crow', 'pigeon', 'duck'];
export const BEAST = { GRAZE: 0, WALK: 1, ALERT: 2, RUN: 3, THREAT: 4, REST: 5, BITE: 6 };
export const BIRD = { PERCH: 0, FEED: 1, FLY: 2, CIRCLE: 3, SWIM: 4 };

/** fear: metres at which a person walking upright makes it bolt; dead: the same for a zombie; far: how far it gets away before it settles;
 *  see: metres within which players are told about it; night: up at night, asleep by day (1), the other way round (0) or neither (.5) */
export const SPECIES = {
  deer:   { n: [3, 6], hp: 70,  r: .45, h: 1.35, walk: 1.2, run: 10.5, fear: 30, dead: 13, far: 95, see: 230, night: 0,  meat: ['raw_meat', 6], hide: 2 },
  boar:   { n: [1, 3], hp: 130, r: .45, h: .85,  walk: 1.1, run: 7.6,  fear: 0,  dead: 9,  far: 55, see: 170, night: .5, meat: ['raw_meat', 7], hide: 1 },
  rabbit: { n: [1, 3], hp: 12,  r: .22, h: .3,   walk: .8,  run: 8.2,  fear: 11, dead: 5,  far: 32, see: 80,  night: .5, meat: ['raw_meat', 1], hide: 0 },
  fox:    { n: [1, 1], hp: 35,  r: .28, h: .5,   walk: 1.4, run: 8.8,  fear: 24, dead: 9,  far: 70, see: 130, night: 1,  meat: ['raw_meat', 2], hide: 1 },
  dog:    { n: [3, 5], hp: 60,  r: .32, h: .7,   walk: 1.6, run: 7.4,  fear: 0,  dead: 10, far: 80, see: 190, night: .5, meat: ['raw_meat', 3], hide: 0 },
  rat:    { n: [2, 5], hp: 4,   r: .14, h: .14,  walk: .9,  run: 4.6,  fear: 7,  dead: 3,  far: 14, see: 38,  night: 1,  meat: null, hide: 0 },
};
/** fear: metres from which someone running puts a flock up; walking is about half that, crouching a fifth */
export const BIRDS = {
  starling: { n: [14, 28], fear: 24, speed: 13, up: 14 },
  crow:     { n: [4, 9],   fear: 26, speed: 11, up: 16 },
  pigeon:   { n: [8, 18],  fear: 15, speed: 14, up: 13 },
  duck:     { n: [4, 8],   fear: 30, speed: 15, up: 12 },
};
/** how far each cry carries, in metres. `birds_up` is a whole flock taking off at once: the dead turn towards where it was. */
export const CRY = { birds_up: 52, crow_call: 70, deer_alarm: 40, boar_grunt: 20, boar_charge: 34, dog_bark: 68, dog_growl: 14, dog_howl: 150, dog_yelp: 38, fox_call: 95, animal_die: 26, feeding: 15, fire_hiss: 22, sizzle: 18 };
/** these are heard by players only: the dead already know, or do not care */
export const CRY_QUIET = ['feeding', 'dog_growl', 'boar_grunt', 'crow_call', 'fox_call', 'dog_howl', 'fire_hiss', 'sizzle'];

/** Metres. The Unreal client's animals are plain shapes that look right from about here outwards, so for now none comes nearer
 *  to a person: boar warn and leave, dogs circle and bark but do not bite. 0 lets them charge and bite; set it when better animals are in. */
export const SHY = 9;
export const BUTCHER_S = 4, SEARCH_S = 2.5, WILD_REACH = 2.6;
export const BLADES = ['knife', 'machete', 'axe'];
/** kinds of trace on the wire */
export const TRACE = { CARCASS: 'carcass', BLOOD: 'blood', SCENE: 'scene', TRACK: 'track' };
/** prints in soft ground, `k` the animal or 'boot'. metres between two, seconds they last on wet and on dry ground */
export const TRACKS = { every: { deer: 4, boar: 4, dog: 4, fox: 4, boot: 4.5 }, wet: 900, dry: 260 };

/** What people left behind. `loot` is a table in shared/items.js, `finds` how many rolls of it. One of the notes is read out when you search it. */
export const SCENES = {
  camp: { name: 'Abandoned camp', where: 'wild', loot: 'cabin', finds: [1, 3], notes: [
    'The kettle is still full. "Back before dark. Do not light the fire without me."',
    'Two bowls, three bedrolls. Someone rolled the third one up very neatly.',
    '"Heard them on the ridge again. If we sit still they walk past. We have been sitting still for two days."',
    'A child has drawn everyone in the ash with a stick. There is one more person in the drawing than there are bedrolls.',
    '"The birds stopped this morning. Packing."',
    'A list, all crossed out but the last line: water, matches, batteries, Dad.' ] },
  stand: { name: 'Last stand', where: 'road', loot: 'police', finds: [2, 3], notes: [
    'Brass everywhere, all of it on one side of the barricade. They held until something came from behind.',
    '"Count your shots. It is the noise that kills you, not the teeth."',
    'The radio is smashed from the inside, as if somebody did not want it to answer.',
    'Eleven tallies cut into the wood. The twelfth is only started.',
    '"Tell Haven the road is not safe. Tell them we said so and they sent us anyway."' ] },
  graves: { name: 'Graves', where: 'wild', loot: null, finds: [0, 0], notes: [
    'Four crosses, one name: Collins. The newest is the smallest.',
    '"She liked it here because you can see the lake road. Please leave the flowers."',
    'The last grave is open and empty, with a shovel standing beside it.',
    'A dog collar hangs on the end cross. Fresh paw prints go round it.',
    'Somebody has scratched "sorry" into every one of them.' ] },
  roadblock: { name: 'Spilled luggage', where: 'car', loot: 'home', finds: [1, 3], notes: [
    'Suitcases, all opened, everything folded back in. Whoever searched them was polite about it.',
    'The keys are in the ignition. The child seat is unbuckled, not torn. They got out.',
    '"Out of fuel. Walking to the checkpoint. It is only four miles."',
    'A wedding album lies open at a page with no pictures left in it.',
    'Bare footprints lead away from the driver\'s door. They get further and further apart.' ] },
  hunter: { name: 'Hunter\'s stand', where: 'wild', loot: 'cabin', finds: [1, 2], notes: [
    '"Deer run before the dead come. Watch the deer."',
    '"Crows circle what has stopped moving. They have circled me twice today."',
    '"Do not run under roosting birds. Learned that from Tom. Tom did not."',
    'The arrows are sorted by how straight they are. The best one is missing.',
    '"The dogs will follow you for a mile and never touch you, as long as you do not limp."' ] },
  triage: { name: 'Aid point', where: 'street', loot: 'medical', finds: [1, 3], notes: [
    'White tape marks three queues: walking, carried, and a third nobody has labelled.',
    '"Dr Lind took the last ambulance to Haven. We stay with the ones who cannot be moved."',
    'Every body bag is closed but one. It is open from the inside.',
    '"Fever on day two, quiet on day three. If they go quiet, leave the tent."',
    'A tally of blankets handed out: 212. A tally of blankets returned: 0.' ] },
};
export const SCENE_KINDS = Object.keys(SCENES);

/** where a flock on its way is: a straight run with a climb and a glide. k = 0..1 */
export function flightAt(f, k) {
  k = k < 0 ? 0 : k > 1 ? 1 : k; const e = k * k * (3 - 2 * k), up = BIRDS[f.kind].up * Math.min(1, Math.hypot(f.x - f.x0, f.z - f.z0) / 60);
  return { x: f.x0 + (f.x - f.x0) * e, z: f.z0 + (f.z - f.z0) * e, y: f.y0 + (f.y - f.y0) * e + up * 4 * k * (1 - k) };
}
