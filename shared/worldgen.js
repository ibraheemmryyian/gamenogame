// Deterministic world: terrain, roads, sites, buildings, trees, street props.
// All positions named cx/cz or x/z on buildings are CELL indices [0,N); everything
// with y is WORLD coordinates (world = cell - HALF).
import { N, HALF, GROWN, TGRID, TN, WATER_Y } from './constants.js';
import { RNG, fbm, noise2, hash32 } from './rng.js';
import { erosion } from './erosion.js';
import { PLACES, ROADS, BLACKWATER, PIT, buildPlaces, dressPlaces, growPlaces, landmarksOf } from './places.js';

const smooth = t => { t = t < 0 ? 0 : t > 1 ? 1 : t; return t * t * (3 - 2 * t); };
// numbers below are cells of the first, 1536 m map, moved out to where they are now (+ GROWN)
const O = GROWN, cellsAt = ([x, z]) => [x + HALF, z + HALF];
export const CITY = { x0: 606 + O, z0: 526 + O, block: 64, street: 12, n: 5 };
CITY.size = CITY.n * CITY.block + (CITY.n + 1) * CITY.street;
const LAKE = { x: 470 + O, z: 1240 + O, r: 135 };
const LAKES = [LAKE, { x: cellsAt(BLACKWATER.at)[0], z: cellsAt(BLACKWATER.at)[1], r: BLACKWATER.r }];

// site circles are flattened; r = flat radius
export const SITES = [
  { id: 'haven',    name: 'Haven',            kind: 'settlement', x: 250,  z: 960,  r: 52, faction: 'haven' },
  { id: 'raiders',  name: 'The Quarry Dogs',  kind: 'raiders',    x: 1270, z: 330,  r: 44, faction: 'dogs' },
  { id: 'military', name: 'Checkpoint Echo',  kind: 'military',   x: 1240, z: 1130, r: 56 },
  { id: 'lumber',   name: 'Pinefall Lumber',  kind: 'lumber',     x: 300,  z: 290,  r: 34 },
  { id: 'farm',     name: 'Aldous Farm',      kind: 'farm',       x: 870,  z: 1300, r: 46 },
  { id: 'camp',     name: 'Lakeside Camp',    kind: 'camp',       x: 330,  z: 1330, r: 28 },
  { id: 'gas1',     name: 'Route 9 Fuel',     kind: 'gas',        x: 420,  z: 752,  r: 24 },
  { id: 'gas2',     name: 'North Fuel',       kind: 'gas',        x: 860,  z: 330,  r: 24 },
].map(s => ({ ...s, x: s.x + O, z: s.z + O })).concat(PLACES.map(({ at, ...p }) => ({ ...p, x: cellsAt(at)[0], z: cellsAt(at)[1] })));

export function generateWorld(seed) {
  const rng = new RNG(seed);
  const C = CITY, cityMid = [C.x0 + C.size / 2, C.z0 + C.size / 2];
  const raw = (x, z) => {
    const u = x - O, v = z - O;   // noise is read where the first map read it, so the old country keeps its shape
    let h = 9 + fbm(u / 210, v / 210, seed, 5) * 34 + (fbm(u / 38, v / 38, seed + 90, 3) - 0.5) * 5;
    const edge = Math.max(Math.abs(x - HALF), Math.abs(z - HALF)) / HALF;
    h += smooth((edge - 0.86) / 0.14) * 70 * (0.6 + 0.8 * noise2(u / 60, v / 60, seed + 5));
    for (const L of LAKES) {
      const dl = Math.hypot(x - L.x, z - L.z) + (noise2(u / 45, v / 45, seed + 7) - 0.5) * 50;
      h += (-6 - h) * smooth(1 - (dl - L.r * 0.55) / (L.r * 0.75));
    }
    return h;
  };
  // rain on the raw land first: everything below (sites, cabins, roads, the grid itself) stands on the eroded hills
  const land = new Float32Array(TN * TN);
  for (let j = 0; j < TN; j++) for (let i = 0; i < TN; i++) land[j * TN + i] = raw(i * TGRID, j * TGRID);
  const worn = erosion(land, TN, hash32(seed, 1907, 3), (i, j) => {
    const at = (x, z) => land[Math.min(TN - 1, Math.max(0, z)) * TN + Math.min(TN - 1, Math.max(0, x))];
    const gx = at(i + 3, j) - at(i - 3, j), gz = at(i, j + 3) - at(i, j - 3), slope = Math.sqrt(gx * gx + gz * gz) / (6 * TGRID);
    // leave the shores be, and nearly all of the flats: on level ground the drops only leave pockmarks
    return smooth((at(i, j) - WATER_Y - 1) / 3) * (0.35 + 0.65 * smooth((slope - 0.03) / 0.1));
  });
  const natural = (x, z) => {
    const gx = Math.min(TN - 1.001, Math.max(0, x / TGRID)), gz = Math.min(TN - 1.001, Math.max(0, z / TGRID));
    const i = gx | 0, j = gz | 0, u = gx - i, v = gz - j, q = j * TN + i;
    return raw(x, z) + (worn[q] * (1 - u) + worn[q + 1] * u) * (1 - v) + (worn[q + TN] * (1 - u) + worn[q + TN + 1] * u) * v;
  };
  const flats = [];
  const flat = (x0, z0, x1, z1, fall, y) => flats.push({ x0, z0, x1, z1, fall, y });
  const cityY = 21;
  flat(C.x0 - 6, C.z0 - 6, C.x0 + C.size + 6, C.z0 + C.size + 6, 60, cityY);
  // west + south suburbs
  const suburbs = [
    { x0: C.x0 - 150, z0: 708 + O, x1: C.x0, z1: 768 + O, axis: 'x', y: 19 },
    { x0: 768 + O, z0: C.z0 + C.size, x1: 840 + O, z1: C.z0 + C.size + 230, axis: 'z', y: 20 },
  ];
  for (const s of SITES) {
    s.y = Math.max(4, natural(s.x, s.z));
    flat(s.x - s.r, s.z - s.r, s.x + s.r, s.z + s.r, 34, s.y);
  }
  const S = id => SITES.find(s => s.id === id);
  { // the airfield is long: its runway and aprons are one level with the hangars
    const [x0, z0] = cellsAt([150, -790]), [x1, z1] = cellsAt([660, -672]); flat(x0, z0, x1, z1, 50, S('airfield').y); }
  { // the quarry's pit, sunk into its own flat
    const [x, z] = cellsAt(PIT.at); flat(x - PIT.half, z - PIT.half, x + PIT.half, z + PIT.half, PIT.fall, S('quarry').y - PIT.depth); }

  // ---- buildings
  const buildings = [];
  const add = (type, x, z, w, d, floors, face, site) => {
    const b = { id: buildings.length, type, x: Math.round(x), z: Math.round(z), w, d, floors, face, site: site || null, seed: hash32(seed, buildings.length, 77) };
    buildings.push(b); return b;
  };
  const streetProps = [], cars = [], fences = [], parks = [], lots = [];
  // downtown: the blocks around the hospital grow into towers. They draw on their own random numbers,
  // so every other building, car, lamp and tree lands exactly where it did before.
  const trng = new RNG(hash32(seed, 4242, 91));
  const tower = (type, ring, bx, bz, qx, qz) => {
    if (ring <= 1 && (type === 'office' || type === 'apartment')) { // the core: glass office towers and residential high-rises, 10 to 36 storeys
      const office = type === 'office', w = trng.int(22, 28), d = trng.int(20, 28);
      let floors = office ? (trng.chance(0.5) ? trng.int(20, 30) : trng.int(11, 18)) : trng.int(10, 20);
      if (bx === 2 && bz === 1 && qx && !qz) floors = 36; // one landmark you can find the city by from anywhere on the map
      return { type: office ? 'tower' : 'highrise', w, d, floors };
    }
    if (ring === 2 && type === 'office' && trng.chance(0.6)) return { type: 'tower', w: trng.int(20, 26), d: trng.int(18, 24), floors: trng.int(6, 10) }; // mid-rise edge so the skyline steps down
    return null;
  };
  for (let bx = 0; bx < C.n; bx++) for (let bz = 0; bz < C.n; bz++) {
    const x = C.x0 + C.street + bx * (C.block + C.street), z = C.z0 + C.street + bz * (C.block + C.street);
    const ring = Math.max(Math.abs(bx - 2), Math.abs(bz - 2));
    if (bx === 2 && bz === 2) { add('hospital', x + 5, z + 14, 54, 27, 6, 2, 'hospital'); lots.push({ x0: x, z0: z, x1: x + 64, z1: z + 64, kind: 'hospital' }); continue; }
    if ((bx === 1 && bz === 3) || (bx === 4 && bz === 0)) { parks.push({ x0: x, z0: z, x1: x + 64, z1: z + 64 }); continue; }
    lots.push({ x0: x, z0: z, x1: x + 64, z1: z + 64, kind: 'city' });
    for (let qx = 0; qx < 2; qx++) for (let qz = 0; qz < 2; qz++) {
      let type = rng.weighted(ring <= 1 ? [['office', 4], ['apartment', 4], ['store', 2]] : [['apartment', 4], ['office', 1], ['store', 3], ['hardware', 1], ['warehouse', 1]]);
      if (bx === 1 && bz === 1 && !qx && !qz) type = 'police';
      if (bx === 3 && bz === 2 && !qx && qz) type = 'hardware';
      const tall = type === 'office' || type === 'apartment';
      let w = tall ? rng.int(20, 27) : rng.int(15, 24), d = tall ? rng.int(14, 24) : rng.int(12, 20);
      let floors = tall ? (ring <= 1 ? rng.int(3, 6) : rng.int(2, 4)) : type === 'police' ? 2 : 1;
      const face = rng.chance(0.5) ? (qx ? 1 : 3) : (qz ? 2 : 0);
      const t = tower(type, ring, bx, bz, qx, qz);
      if (t) { type = t.type; w = t.w; d = t.d; floors = t.floors; }
      add(type, qx ? x + 64 - w - 3 : x + 3, qz ? z + 64 - d - 3 : z + 3, w, d, floors, face, 'city');
    }
  }
  for (const s of suburbs) {
    flat(s.x0, s.z0, s.x1, s.z1, 40, s.y);
    const len = s.axis === 'x' ? s.x1 - s.x0 : s.z1 - s.z0;
    for (let k = 0; k * 24 + 28 < len; k++) for (const side of [0, 1]) {
      if (rng.chance(0.1)) continue;
      const floors = rng.chance(0.55) ? 2 : 1, L = rng.int(13, 16), D = rng.int(9, 11);
      const off = rng.int(0, 3);
      if (s.axis === 'x') add('house', s.x0 + 9 + k * 24, side ? s.z1 - D - off : s.z0 + off, L, D, floors, side ? 0 : 2, 'suburb');
      else add('house', side ? s.x1 - D - off : s.x0 + off, s.z0 + 9 + k * 24, D, L, floors, side ? 3 : 1, 'suburb');
    }
  }
  const ring = (s, r, kind, gates) => fences.push({ x0: s.x - r, z0: s.z - r, x1: s.x + r, z1: s.z + r, kind, gates, site: s.id });
  { const s = S('haven'); // walled community
    ring(s, 44, 'log', [{ dir: 1, at: s.z - 2, w: 4 }]);
    add('house', s.x - 36, s.z - 36, 15, 11, 2, 2, 'haven'); add('house', s.x - 10, s.z - 38, 14, 10, 1, 2, 'haven');
    add('barn', s.x + 14, s.z - 36, 18, 12, 1, 2, 'haven'); add('cabin', s.x - 38, s.z + 4, 8, 7, 1, 1, 'haven');
    add('cabin', s.x - 38, s.z + 18, 8, 7, 1, 1, 'haven'); add('store', s.x - 14, s.z + 24, 16, 11, 1, 0, 'haven');
    add('cabin', s.x + 14, s.z + 26, 9, 7, 1, 0, 'haven');
  }
  { const s = S('raiders'); ring(s, 36, 'scrap', [{ dir: 3, at: s.z - 2, w: 4 }]);
    add('warehouse', s.x - 8, s.z - 28, 24, 16, 1, 2, 'raiders'); add('cabin', s.x - 28, s.z + 12, 8, 7, 1, 1, 'raiders'); add('cabin', s.x + 4, s.z + 16, 9, 7, 1, 0, 'raiders'); }
  { const s = S('military'); ring(s, 48, 'concrete', [{ dir: 3, at: s.z - 4, w: 8 }]);
    add('barracks', s.x - 34, s.z - 36, 22, 10, 1, 2, 'military'); add('barracks', s.x - 6, s.z - 36, 22, 10, 1, 2, 'military'); add('barracks', s.x - 34, s.z + 24, 22, 10, 1, 0, 'military'); add('warehouse', s.x + 12, s.z + 12, 22, 18, 1, 3, 'military'); }
  { const s = S('lumber'); add('barn', s.x - 20, s.z - 20, 20, 13, 1, 2, 'lumber'); add('cabin', s.x + 10, s.z + 8, 9, 7, 1, 3, 'lumber'); }
  { const s = S('farm'); add('house', s.x - 30, s.z - 30, 16, 11, 2, 2, 'farm'); add('barn', s.x + 6, s.z - 28, 22, 14, 1, 2, 'farm'); add('barn', s.x + 10, s.z + 12, 18, 12, 1, 3, 'farm'); }
  { const s = S('camp'); add('cabin', s.x - 18, s.z - 14, 8, 7, 1, 2, 'camp'); add('cabin', s.x + 2, s.z - 16, 8, 7, 1, 2, 'camp'); add('cabin', s.x + 6, s.z + 8, 9, 7, 1, 0, 'camp'); }
  for (const id of ['gas1', 'gas2']) { const s = S(id); add('gas', s.x - 8, id === 'gas1' ? s.z + 4 : s.z - 6, 14, 9, 1, id === 'gas1' ? 0 : 2, id); }
  // lone cabins in the woods
  for (const [x, z] of [[160, 560], [520, 160], [1120, 180], [1360, 720], [1080, 1010], [640, 1130], [1060, 1380], [180, 1180], [1390, 1330]].map(([a, b]) => [a + O, b + O])) {
    const y = Math.max(4, natural(x, z)); flat(x - 9, z - 9, x + 9, z + 9, 16, y); add('cabin', x - 4, z - 4, 8, 7, 1, rng.int(0, 3), 'cabin');
  }

  // ---- roads: polylines in cell coords; half = half width
  const roads = [];
  const mid = i => C.x0 + C.street / 2 + i * (C.block + C.street), midZ = i => C.z0 + C.street / 2 + i * (C.block + C.street);
  for (let i = 0; i <= C.n; i++) {
    roads.push({ kind: 'street', half: 6, pts: [[mid(i), C.z0], [mid(i), C.z0 + C.size]] });
    roads.push({ kind: 'street', half: 6, pts: [[C.x0, midZ(i)], [C.x0 + C.size, midZ(i)]] });
  }
  const cw = mid(0), ce = mid(5), cn = midZ(0), cs = midZ(5);
  roads.push({ kind: 'highway', half: 5, pts: [[cw, 738 + O], [420 + O, 738 + O], [330 + O, 770 + O], [200 + O, 760 + O], [O, 730 + O]] });
  roads.push({ kind: 'highway', half: 5, pts: [[ce, midZ(2)], [1130 + O, 670 + O], [1290 + O, 740 + O], [1536 + O, 730 + O]] });
  roads.push({ kind: 'highway', half: 5, pts: [[mid(3), cn], [842 + O, 400 + O], [842 + O, 300 + O], [800 + O, 180 + O], [810 + O, O]] });
  roads.push({ kind: 'highway', half: 5, pts: [[804 + O, cs], [804 + O, 1220 + O], [780 + O, 1380 + O], [790 + O, 1536 + O]] });
  roads.push({ kind: 'dirt', half: 2.5, pts: [[330 + O, 770 + O], [340 + O, 880 + O], [310 + O, 958 + O], [294 + O, 960 + O]] });
  roads.push({ kind: 'dirt', half: 2.5, pts: [[200 + O, 760 + O], [170 + O, 600 + O], [230 + O, 420 + O], [300 + O, 330 + O]] });
  roads.push({ kind: 'dirt', half: 2.5, pts: [[804 + O, 1235 + O], [824 + O, 1294 + O], [866 + O, 1300 + O]] });
  roads.push({ kind: 'dirt', half: 2.5, pts: [[780 + O, 1380 + O], [640 + O, 1440 + O], [450 + O, 1410 + O], [354 + O, 1352 + O]] });
  roads.push({ kind: 'dirt', half: 3, pts: [[1130 + O, 670 + O], [1150 + O, 500 + O], [1180 + O, 340 + O], [1234 + O, 330 + O]] });
  roads.push({ kind: 'dirt', half: 3.5, pts: [[1130 + O, 670 + O], [1140 + O, 900 + O], [1150 + O, 1090 + O], [1194 + O, 1130 + O]] });
  const firstRoads = roads.length;
  for (const [kind, half, pts] of ROADS) roads.push({ kind, half, pts: pts.map(cellsAt) });
  // the outer places go in after everything that was there before, so no old building changes its number
  buildPlaces({ site: S, add, fences });

  // ---- terrain heights at TGRID vertices
  const H = new Float32Array(TN * TN);
  const flatten = (x, z, h) => {
    for (const f of flats) {
      const dx = Math.max(f.x0 - x, 0, x - f.x1), dz = Math.max(f.z0 - z, 0, z - f.z1), dd = Math.hypot(dx, dz);
      if (dd < f.fall) h += (f.y - h) * smooth(1 - dd / f.fall);
    }
    return h;
  };
  for (let j = 0; j < TN; j++) for (let i = 0; i < TN; i++) H[j * TN + i] = flatten(i * TGRID, j * TGRID, natural(i * TGRID, j * TGRID));
  // carve non-city roads
  const best = new Float32Array(TN * TN).fill(1e9), roadY = new Float32Array(TN * TN);
  for (const r of roads) {
    if (r.kind === 'street') continue;
    const samples = [];
    for (let s = 0; s < r.pts.length - 1; s++) {
      const [ax, az] = r.pts[s], [bx, bz] = r.pts[s + 1], n = Math.ceil(Math.hypot(bx - ax, bz - az) / 3);
      for (let k = 0; k <= n; k++) { const x = ax + (bx - ax) * k / n, z = az + (bz - az) * k / n; samples.push([x, z, flatten(x, z, natural(x, z))]); }
    }
    const ys = samples.map(s => s[2]);
    for (let p = 0; p < 6; p++) for (let k = 1; k < ys.length - 1; k++) { const a = Math.max(0, k - 6), b = Math.min(ys.length - 1, k + 6); ys[k] = (ys[a] + ys[k] * 2 + ys[b]) / 4; }
    const reach = r.half + 14;
    samples.forEach(([x, z], k) => {
      const y = Math.max(ys[k], WATER_Y + 1.5);
      for (let j = Math.max(0, Math.ceil((z - reach) / TGRID)); j <= Math.min(TN - 1, (z + reach) / TGRID); j++)
        for (let i = Math.max(0, Math.ceil((x - reach) / TGRID)); i <= Math.min(TN - 1, (x + reach) / TGRID); i++) {
          const dd = Math.hypot(i * TGRID - x, j * TGRID - z), q = j * TN + i;
          if (dd < reach && dd / reach < best[q]) { best[q] = dd / reach; roadY[q] = y; }
        }
    });
  }
  const inFlat = (x, z, m) => flats.some(f => x > f.x0 - m && x < f.x1 + m && z > f.z0 - m && z < f.z1 + m);
  for (let j = 0; j < TN; j++) for (let i = 0; i < TN; i++) {
    const q = j * TN + i;
    if (best[q] < 1 && !inFlat(i * TGRID, j * TGRID, 2)) H[q] += (roadY[q] - H[q]) * smooth((1 - best[q]) / 0.55);
  }
  const cellHeight = (x, z) => { // cell-space bilinear
    const gx = Math.min(TN - 1.001, Math.max(0, x / TGRID)), gz = Math.min(TN - 1.001, Math.max(0, z / TGRID));
    const i = gx | 0, j = gz | 0, u = gx - i, v = gz - j, q = j * TN + i;
    return (H[q] * (1 - u) + H[q + 1] * u) * (1 - v) + (H[q + TN] * (1 - u) + H[q + TN + 1] * u) * v;
  };
  for (const b of buildings) b.baseY = cellHeight(b.x + b.w / 2, b.z + b.d / 2) + 0.12;

  // ---- road mask per cell: 0 none 1 street 2 highway 3 dirt 4 pavement/lot
  const surface = new Uint8Array(N * N);
  for (const l of lots) for (let z = l.z0; z < l.z1; z++) surface.fill(4, z * N + l.x0, z * N + l.x1);
  for (const r of roads) {
    const code = r.kind === 'street' ? 1 : r.kind === 'highway' ? 2 : 3;
    for (let s = 0; s < r.pts.length - 1; s++) {
      const [ax, az] = r.pts[s], [bx, bz] = r.pts[s + 1], lx = bx - ax, lz = bz - az, l2 = lx * lx + lz * lz;
      for (let z = Math.max(0, Math.floor(Math.min(az, bz) - r.half)); z <= Math.min(N - 1, Math.max(az, bz) + r.half); z++)
        for (let x = Math.max(0, Math.floor(Math.min(ax, bx) - r.half)); x <= Math.min(N - 1, Math.max(ax, bx) + r.half); x++) {
          const t = Math.max(0, Math.min(1, ((x + .5 - ax) * lx + (z + .5 - az) * lz) / l2));
          if (Math.hypot(x + .5 - ax - lx * t, z + .5 - az - lz * t) <= r.half) surface[z * N + x] = code;
        }
    }
  }
  // ---- cars + street furniture. world coords
  const W = (x, z) => ({ x: x - HALF, y: cellHeight(x, z), z: z - HALF });
  const car = (x, z, rot) => cars.push({ id: cars.length, model: rng.weighted([['car_sedan', 5], ['car_pickup', 2], ['car_van', 2], ['car_hatch', 3]]), ...W(x, z), rot, tint: rng.int(0, 7), alarm: rng.chance(0.35) });
  for (let i = 0; i <= C.n; i++) for (let k = 0; k < 9; k++) {
    const a = C.z0 + rng.range(10, C.size - 10), b = C.x0 + rng.range(10, C.size - 10);
    car(mid(i) + rng.pick([-4, -1.8, 1.8, 4]), a, (rng.chance(.5) ? 0 : Math.PI) + rng.range(-.25, .25));
    car(b, midZ(i) + rng.pick([-4, -1.8, 1.8, 4]), (rng.chance(.5) ? 1 : -1) * Math.PI / 2 + rng.range(-.25, .25));
  }
  for (const r of roads.slice(0, firstRoads)) if (r.kind === 'highway') for (let s = 0; s < r.pts.length - 1; s++) {
    const [ax, az] = r.pts[s], [bx, bz] = r.pts[s + 1], len = Math.hypot(bx - ax, bz - az), yaw = Math.atan2(bx - ax, bz - az);
    for (let q = 20; q < len; q += rng.range(28, 90)) { const t = q / len, o = rng.pick([-2.4, 2.4]); car(ax + (bx - ax) * t + Math.cos(yaw) * o, az + (bz - az) * t - Math.sin(yaw) * o, yaw + rng.range(-.3, .3)); }
  }
  const prop = (model, x, z, rot = 0, s = 1, blocks = 1) => streetProps.push({ model, ...W(x, z), rot, s, blocks });
  for (let i = 0; i <= C.n; i++) for (let j = 0; j < C.n * 3; j++) {
    const t = (j + .5) * C.size / (C.n * 3);
    prop('street_lamp', mid(i) + 6.6, C.z0 + t, -Math.PI / 2); if (j % 2) prop('street_lamp', C.x0 + t, midZ(i) + 6.6, 0);
    if (rng.chance(.25)) prop('hydrant', mid(i) - 6.7, C.z0 + t + 3);
    if (rng.chance(.4)) prop('trash_can', mid(i) + 6.8, C.z0 + t + rng.range(2, 6));
    if (rng.chance(.3)) prop('trashbag', C.x0 + t + 5, midZ(i) - 6.9, rng.range(0, 6), 1, 0);
  }
  for (const [x, z, rot] of [[cw - 14, 738 + O, 0], [ce + 12, midZ(2), 0], [mid(3), cn - 14, 1], [804 + O, cs + 14, 1]])
    for (let k = -2; k <= 2; k++) prop('road_barrier', rot ? x + k * 2.6 : x, rot ? z : z + k * 2.6, rot ? 0 : Math.PI / 2);
  { const h = buildings.find(b => b.type === 'hospital'); for (let k = 0; k < 6; k++) prop('road_barrier', h.x + 8 + k * 7, h.z + h.d + 9, rng.range(-.3, .3)); prop('searchlight', h.x + 4, h.z + h.d + 5); prop('searchlight', h.x + 50, h.z + h.d + 5); }

  dressPlaces({ site: S, car, prop, rng: new RNG(hash32(seed, 9090, 5)) });

  // ---- trees + rocks
  const occupied = new Uint8Array(N * N);
  for (const b of buildings) for (let z = b.z - 2; z < b.z + b.d + 2; z++) occupied.fill(1, z * N + b.x - 2, z * N + b.x + b.w + 2);
  const trees = [], rocks = [];
  const openSite = (x, z) => SITES.some(s => Math.abs(x - s.x) < s.r && Math.abs(z - s.z) < s.r) || suburbs.some(s => x > s.x0 && x < s.x1 && z > s.z0 && z < s.z1);
  const inCity = (x, z) => x > C.x0 - 8 && x < C.x0 + C.size + 8 && z > C.z0 - 8 && z < C.z0 + C.size + 8;
  for (let gz = 1; gz < N / 7 - 1; gz++) for (let gx = 1; gx < N / 7 - 1; gx++) {
    const h = hash32(gx, gz, seed + 31), x = gx * 7 + (h & 255) / 255 * 6, z = gz * 7 + (h >>> 8 & 255) / 255 * 6, r = (h >>> 16 & 1023) / 1023;
    const q = (z | 0) * N + (x | 0);
    if (surface[q] || surface[q + 2] || surface[q - 2] || surface[q + 2 * N] || surface[q - 2 * N] || occupied[q]) continue;
    const y = cellHeight(x, z); if (y < WATER_Y + 0.6) continue;
    const slope = Math.hypot(cellHeight(x + 2, z) - cellHeight(x - 2, z), cellHeight(x, z + 2) - cellHeight(x, z - 2)) / 4;
    const park = parks.some(p => x > p.x0 + 2 && x < p.x1 - 2 && z > p.z0 + 2 && z < p.z1 - 2);
    let dens = smooth((fbm(x / 90, z / 90, seed + 41, 3) - 0.36) / 0.22) * 0.82;
    if (inCity(x, z)) dens = park ? 0.3 : 0; else if (openSite(x, z)) dens = 0.03;
    if (r < dens && slope < 0.9) {
      const dec = noise2(x / 70, z / 70, seed + 43) > 0.62 || park;
      const kind = (h >>> 27) === 0 ? 'dead' : dec ? 'broadleaf' : (h & 4096) ? 'pine' : 'fir';
      trees.push({ id: trees.length, kind, x: x - HALF, y, z: z - HALF, s: 0.8 + (h >>> 20 & 63) / 63 * 0.5, rot: (h >>> 4 & 63) / 10 });
    } else if (r > 0.985 && !inCity(x, z) && !openSite(x, z)) rocks.push({ x: x - HALF, y, z: z - HALF, s: 0.7 + (h >>> 20 & 63) / 63 * 1.4, rot: (h & 63) / 10 });
  }
  growPlaces({ site: S, rng: new RNG(hash32(seed, 9090, 6)),
    free: (x, z) => !surface[z * N + x] && !occupied[z * N + x],
    tree: (kind, x, z, s, rot) => trees.push({ id: trees.length, kind, x: x - HALF, y: cellHeight(x, z), z: z - HALF, s, rot }),
    rock: (x, z, s, rot) => rocks.push({ x: x - HALF, y: cellHeight(x, z), z: z - HALF, s, rot }) });
  // a car never parks across a bank: one whose wheels would stand more than a metre apart in height slides along its own axis
  // (along the road) to the nearest spot that is flat enough. Uses no random numbers, so nothing else in the world moves.
  { const span = (x, z, rot) => { // how badly the ground under the car fails to be one plane: height spread over the wheels, twist, or a hump/dip under the body
      const s = Math.sin(rot), k = Math.cos(rot), at = (u, v) => cellHeight(x + k * u + s * v, z - s * u + k * v), h = [at(-.75, 1.45), at(.75, 1.45), at(-.75, -1.45), at(.75, -1.45)], mid = (h[0] + h[1] + h[2] + h[3]) / 4, sv = (h[0] + h[1] - h[2] - h[3]) / 5.8;
      const res = Math.max(...[[0, 0], [0, 2.2], [0, -2.2]].map(([u, v]) => Math.abs(at(u, v) - mid - sv * v)));
      return Math.max(Math.max(...h) - Math.min(...h), 2.5 * Math.abs(h[0] - h[1] - h[2] + h[3]), res * 3.3); };
    const free = (x, z) => x > 3 && z > 3 && x < N - 3 && z < N - 3 && cellHeight(x, z) > WATER_Y + .3 && !buildings.some(b => x > b.x - 2.5 && x < b.x + b.w + 2.5 && z > b.z - 2.5 && z < b.z + b.d + 2.5);
    for (const c of cars) { const x0 = c.x + HALF, z0 = c.z + HALF; if (span(x0, z0, c.rot) <= 1) continue; const fx = Math.sin(c.rot), fz = Math.cos(c.rot);
      o: for (let d = 2; d <= 70; d += 2) for (const sg of [1, -1]) { const x = x0 + fx * d * sg, z = z0 + fz * d * sg; if (free(x, z) && span(x, z, c.rot) <= 1) { Object.assign(c, W(x, z)); break o; } } } }
  return { seed, H, cellHeight, buildings, roads, surface, sites: SITES, suburbs, parks, lots, cars, props: streetProps, fences, trees, rocks, landmarks: landmarksOf(S), lake: LAKE, city: C, cityMid };
}
