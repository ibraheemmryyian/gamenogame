// Who stands where when the world is created. Runs once per world; nothing is ever added later.
import { N, HALF, GROWN, NF, ZT } from '../../shared/constants.js';
import { BTYPES } from '../../shared/building.js';
import { N2 } from './nav.js';
import { hash32 } from '../../shared/rng.js';

export const POP = { total: 6500, street: 700, highway: 260, military: 150, strays: 230 };
export const PLAYER_START = { x: 60 + GROWN, z: 735 + GROWN }; // cells: the west road
const SAFE_SITES = ['haven', 'raiders'], SAFE_R = 60, START_R = 90;

/** true if no zombie may start (or wander) at cell x,z */
export function forbidden(world, x, z) {
  if (Math.hypot(x - PLAYER_START.x, z - PLAYER_START.z) < START_R) return true;
  for (const s of world.sites) if (SAFE_SITES.includes(s.id)) { const dx = Math.max(0, Math.abs(x - s.x) - s.r), dz = Math.max(0, Math.abs(z - s.z) - s.r); if (dx * dx + dz * dz < SAFE_R * SAFE_R) return true; }
  return false;
}

/** cells connected to the city streets on foot (doors and glass count as ways through) */
function reachable(world, nav) {
  const seen = new Uint8Array(world.nodeCount), st = [], C = world.city; let s = -1;
  for (let x = C.x0; s < 0; x++) { const n = (C.z0 + 100) * N + x; if (world.surface[n] === 1 && !(world.flags[n] & 1)) s = n; }
  st.push(s); seen[s] = 1;
  while (st.length) { const n = st.pop(); for (let d = 0; d < 4; d++) { const k = world.edges[n * 4 + d]; if (k === 1 || k === 7 || k === 9) continue; const m = nav.nbr(n, d); if (m < 0 || seen[m] || (world.flags[m] & 1)) continue; seen[m] = 1; st.push(m); } }
  return seen;
}

/** returns { node:Int32Array, type:Uint8Array, herd:Int16Array(-1 none), herds:[{x,z,hx,hz}] } */
export function populate(world, nav, rng, target = POP.total) {
  const node = [], type = [], herd = [], herds = [], ok = reachable(world, nav), used = new Uint8Array(world.nodeCount);
  const kind = (runners, crawlers = 0.06) => { const r = rng.next(); return r < runners ? ZT.RUNNER : r < runners + crawlers ? ZT.CRAWLER : ZT.WALKER; };
  const add = (n, t, h = -1) => {
    if (n < 0 || !ok[n] || used[n] >= 2 || (world.flags[n] & (NF.BLOCKED | NF.HOLE | NF.RAMP | NF.WATER))) return false;
    if (n < N2 && forbidden(world, n % N, (n / N) | 0)) return false;
    used[n]++; node.push(n); type.push(t); herd.push(h); return true;
  };
  const near = (x, z, r, t, h) => { for (let k = 0; k < 30; k++) { const a = rng.range(0, 6.283), q = r * Math.sqrt(rng.next()), cx = Math.floor(x + Math.cos(a) * q), cz = Math.floor(z + Math.sin(a) * q); if (cx < 2 || cz < 2 || cx > N - 3 || cz > N - 3) continue; const n = cz * N + cx; if (world.bOf[n] < 0 && add(n, t, h)) return true; } return false; };
  const group = (x, z, size, r, runners) => { const h = herds.length; herds.push({ x, z, hx: x, hz: z, t: rng.range(0, 40) }); let c = 0; for (let k = 0; k < size; k++) if (near(x, z, r, kind(runners), h)) c++; return c; };

  // --- residents
  const plan = []; let fixed = 0, cityWant = 0;
  for (const b of world.buildings) {
    if (SAFE_SITES.includes(b.site) || forbidden(world, b.x + b.w / 2, b.z + b.d / 2)) continue;
    // a tower counts as 8 storeys: its dead spread over every floor, and the low blocks and streets keep theirs
    const area = b.w * b.d * Math.min(b.floors, 8), raw = area * BTYPES[b.type].density; let want = raw, city = false;
    if (b.type === 'house') want = Math.min(4, rng.int(0, Math.ceil(raw)));
    else if (b.site === 'city') city = true;
    else if (b.type === 'cabin' || b.type === 'barn') want = rng.chance(0.35) ? 1 : 0; // the rest of a camp's dead are outdoors, below
    else want = Math.round(raw);
    if (city) cityWant += want; else fixed += want; plan.push({ b, want, city });
  }
  // outdoors at lone sites
  for (const b of world.buildings) if (b.site === 'cabin') group(b.x + 4, b.z + 4, rng.int(1, 4), 16, 0.1);
  for (const s of world.sites) if (['lumber', 'camp'].includes(s.id)) group(s.x, s.z, rng.int(3, 6), s.r - 4, 0.1); else if (s.id === 'farm') group(s.x, s.z, 9, s.r - 4, 0.12); else if (s.kind === 'gas') group(s.x, s.z, 7, s.r, 0.15);
  // the outer places: a few knots of the dead about each
  const about = { village: 34, airfield: 40, works: 30, orchard: 14, motel: 22, landing: 12, quarry: 14, station: 16 };
  for (const s of world.sites) { let left = about[s.kind] || 0; while (left > 0) { const k = Math.min(left, rng.int(3, 8)); group(s.x + rng.range(-s.r, s.r) * 0.6, s.z + rng.range(-s.r, s.r) * 0.6, k, 12, 0.16); left -= k; } }
  // checkpoint
  { const s = world.sites.find(q => q.id === 'military'); let left = POP.military; while (left > 0) { const k = Math.min(left, rng.int(6, 16)); group(s.x + rng.range(-34, 34), s.z + rng.range(-34, 34), k, 11, 0.24); left -= k; } }
  // city streets: denser towards the hospital
  { const C = world.city, mx = C.x0 + C.size / 2, mz = C.z0 + C.size / 2; let left = POP.street, guard = 0;
    while (left > 0 && guard++ < 4000) {
      const x = C.x0 + rng.range(4, C.size - 4), z = C.z0 + rng.range(4, C.size - 4), n = (z | 0) * N + (x | 0); if (world.surface[n] !== 1 && !(world.bOf[n] < 0 && rng.chance(0.2))) continue;
      const dc = Math.hypot(x - mx, z - mz) / (C.size * 0.7); if (rng.next() < dc * 0.8) continue;
      left -= group(x, z, Math.min(left, rng.int(3, 14)), 9, dc < 0.45 ? 0.32 : 0.22) || 1;
    } }
  // highways, near the cars that never got out
  { const C = world.city, out = world.cars.filter(c => { const x = c.x + HALF, z = c.z + HALF; return x < C.x0 - 6 || x > C.x0 + C.size + 6 || z < C.z0 - 6 || z > C.z0 + C.size + 6; }).filter(c => !forbidden(world, c.x + HALF, c.z + HALF));
    let left = POP.highway, guard = 0; while (left > 0 && out.length && guard++ < 2000) { const c = rng.pick(out); left -= group(c.x + HALF, c.z + HALF, Math.min(left, rng.int(2, 8)), 9, 0.2) || 1; } }
  // forest strays, alone or in pairs
  { let left = POP.strays, guard = 0; const C = world.city; while (left > 0 && guard++ < 6000) {
      const x = rng.range(30, N - 30), z = rng.range(30, N - 30); if (x > C.x0 - 30 && x < C.x0 + C.size + 30 && z > C.z0 - 30 && z < C.z0 + C.size + 30) continue;
      if (forbidden(world, x, z)) continue; left -= group(x, z, rng.chance(0.25) ? 2 : 1, 5, 0.12) || 0; } }
  // fill the city's rooms with everyone who is left, in proportion to floor area x density
  const scale = Math.max(0, (target - node.length - fixed) / cityWant) || 0; let carry = 0;
  const fill = (b, want, runners) => {
    let c = 0, tries = 0; while (c < want && tries++ < want * 40) {
      const f = rng.int(0, b.floors - 1), n = world.bnode(b, f, rng.int(0, b.w - 1), rng.int(0, b.d - 1));
      if (used[n] && tries < want * 20) continue; if (add(n, kind(runners))) c++;
    }
  };
  for (const p of plan) { const v = p.city ? p.want * scale + carry : p.want, k = Math.max(0, Math.round(v)); if (p.city) carry = v - k; fill(p.b, k, p.b.type === 'hospital' ? 0.32 : p.city ? 0.21 : 0.12); }
  // a few walkers are brutes or screamers. Picked by place in the list, not by rng, so everyone else is where they always were
  for (let i = 0; i < type.length; i++) if (type[i] === ZT.WALKER) { const h = hash32(i, 41) % 100; if (h < 4) type[i] = ZT.BRUTE; else if (h < 7) type[i] = ZT.SCREAMER; }
  return { node: Int32Array.from(node), type: Uint8Array.from(type), herd: Int16Array.from(herd), herds };
}
