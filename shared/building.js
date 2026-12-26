// THE single source of truth for buildings. Render geometry, collision, nav and
// loot all derive from the edges/flags/ramps this returns. Never author separately.
import { EDGE, NF, STAIR_LEN, DX, DZ } from './constants.js';
import { RNG } from './rng.js';

export const BTYPES = {
  hospital:  { plan: 'corridor', cw: 3, rooms: ['ward', 'ward', 'ward', 'icu', 'pharmacy', 'office', 'storage'], roomW: [5, 8], win: 0.72, density: 0.13, loot: 'medical' },
  apartment: { plan: 'corridor', cw: 2, rooms: ['bedroom', 'living', 'kitchen', 'bedroom'], roomW: [4, 6], win: 0.5, density: 0.045, loot: 'home' },
  office:    { plan: 'corridor', cw: 2, rooms: ['office', 'office', 'meeting', 'storage'], roomW: [4, 8], win: 0.75, density: 0.05, loot: 'office' },
  // downtown towers: glass on every bay, a lobby at the foot, and upper storeys left half emptied (thin = share of rooms above the lobby floors with nothing in them)
  tower:     { plan: 'corridor', cw: 2, rooms: ['office', 'office', 'meeting', 'storage', 'office'], roomW: [5, 9], win: 1, front: 0.85, density: 0.05, loot: 'office', thin: 0.7 },
  highrise:  { plan: 'corridor', cw: 2, rooms: ['bedroom', 'living', 'kitchen', 'bedroom', 'bath'], roomW: [4, 7], win: 1, front: 0.7, density: 0.045, loot: 'home', thin: 0.65 },
  house:     { plan: 'corridor', cw: 2, rooms: ['living', 'kitchen', 'bedroom', 'bath'], roomW: [3, 6], win: 0.35, density: 0.02, loot: 'home' },
  store:     { plan: 'open', rooms: ['retail'], win: 0.3, front: 0.9, density: 0.04, loot: 'food' },
  hardware:  { plan: 'open', rooms: ['retail'], win: 0.2, front: 0.8, density: 0.04, loot: 'tools' },
  gas:       { plan: 'open', rooms: ['retail'], win: 0.3, front: 0.8, density: 0.03, loot: 'fuel' },
  police:    { plan: 'corridor', cw: 2, rooms: ['office', 'armory', 'office', 'storage'], roomW: [4, 6], win: 0.4, density: 0.06, loot: 'police' },
  barracks:  { plan: 'open', rooms: ['armory'], win: 0.3, front: 0.3, density: 0.05, loot: 'military' },
  warehouse: { plan: 'open', rooms: ['storage'], win: 0.12, front: 0.1, wideDoor: 3, density: 0.03, loot: 'tools' },
  cabin:     { plan: 'open', rooms: ['living'], win: 0.3, front: 0.3, density: 0.01, loot: 'cabin' },
  barn:      { plan: 'open', rooms: ['storage'], win: 0.08, front: 0.0, wideDoor: 3, density: 0.01, loot: 'farm' },
};
// room kind -> [furniture model, blocks cell]. Model names resolve in the asset manifest.
const FURN = {
  ward: [['bed_hospital', 1], ['bed_hospital', 1], ['wheelchair', 1], ['cabinet_metal', 1], ['chair', 0]],
  icu: [['bed_hospital', 1], ['cart', 1], ['cabinet_metal', 1]],
  pharmacy: [['shelf_metal', 1], ['shelf_metal', 1], ['medical_box', 0]],
  office: [['desk_office', 1], ['chair', 0], ['cabinet_drawer', 1], ['shelf_wood', 1]],
  meeting: [['table_round', 1], ['chair', 0], ['chair', 0]],
  storage: [['shelf_metal', 1], ['crate_wood', 1], ['box_cardboard', 0], ['barrel', 1]],
  bedroom: [['bed_frame', 1], ['nightstand', 1], ['cabinet_wood', 1]],
  living: [['sofa', 1], ['table_coffee', 1], ['armchair', 1], ['television', 1], ['shelf_wood', 1]],
  kitchen: [['stove', 1], ['table_wood', 1], ['chair', 0], ['cabinet_wood', 1]],
  bath: [['cabinet_metal', 1]],
  retail: [['shelf_metal', 1], ['shelf_metal', 1], ['shelf_metal', 1], ['register', 1], ['crate_plastic', 0]],
  armory: [['shelf_metal', 1], ['crate_military', 1], ['crate_military', 1], ['desk_office', 1]],
  lobby: [['chair', 0], ['plant_pot', 1], ['desk_office', 1]],
};

/**
 * spec: {id,type,x,z,w,d,floors,face,seed} x,z = min corner in CELL indices; face = DX/DZ dir of the front.
 * returns { floors:[{edges:Uint8Array(w*d*4), flags:Uint8Array(w*d), ramp:Uint8Array(w*d)}],
 *   links:[{f,i,dir,f2,i2}], rooms:[{f,x,z,w,d,kind}], props:[{model,f,x,z,rot}], loot:[{f,x,z,table}] }
 * edges index = cell*4+dir. ramp = 0 none, else rising direction+1; ramp cells rise FLOOR_H over STAIR_LEN.
 * rampStep (Uint8) = 0..STAIR_LEN-1 position along the rise.
 */
export function layoutBuilding(spec) {
  const T = BTYPES[spec.type], { w, d, floors: nf } = spec, rng = new RNG(spec.seed);
  const cells = w * d, alongX = w >= d, L = alongX ? w : d, D = alongX ? d : w;
  const cell = (u, v) => alongX ? v * w + u : u * w + v;
  const uv2xz = (u, v) => alongX ? [u, v] : [v, u];
  const PU = alongX ? 1 : 2, MU = (PU + 2) % 4, PV = alongX ? 2 : 1, MV = (PV + 2) % 4;
  const floors = [], links = [], rooms = [], props = [], loot = [];
  // stairs only exist in corridor plans; put corridor so side A can hold the stairwell
  const sd = nf > 2 ? 4 : 2, cw = T.cw || 0;
  let c0 = 0;
  if (T.plan === 'corridor') c0 = Math.max(nf > 1 ? sd : 3, Math.floor((D - cw) / 2));
  const stairs = nf > 1 ? (L >= 36 ? [0, L - 7] : [0]) : [];
  const longFace = T.plan === 'corridor' && (spec.face === PV || spec.face === MV);

  for (let f = 0; f < nf; f++) {
    const edges = new Uint8Array(cells * 4), flags = new Uint8Array(cells).fill(NF.INDOOR);
    const ramp = new Uint8Array(cells), rampStep = new Uint8Array(cells);
    const F = { edges, flags, ramp, rampStep }; floors.push(F);
    const set = (u, v, dir, k) => {
      edges[cell(u, v) * 4 + dir] = k;
      const nu = u + (dir === PU ? 1 : dir === MU ? -1 : 0), nv = v + (dir === PV ? 1 : dir === MV ? -1 : 0);
      if (nu >= 0 && nv >= 0 && nu < L && nv < D) edges[cell(nu, nv) * 4 + ((dir + 2) % 4)] = k;
    };
    const lineU = (u0, u1, v, dir, k) => { for (let u = u0; u < u1; u++) set(u, v, dir, k); };
    const lineV = (v0, v1, u, dir, k) => { for (let v = v0; v < v1; v++) set(u, v, dir, k); };
    // --- exterior shell with windows
    const win = (u, dirIsFront) => {
      const p = dirIsFront && T.front !== undefined && f === 0 ? T.front : T.win;
      return rng.next() < p ? EDGE.WINDOW : EDGE.WALL;
    };
    for (let u = 0; u < L; u++) {
      const corner = u === 0 || u === L - 1;
      set(u, 0, MV, corner ? EDGE.WALL : win(u, spec.face === MV));
      set(u, D - 1, PV, corner ? EDGE.WALL : win(u, spec.face === PV));
    }
    for (let v = 0; v < D; v++) {
      const corner = v === 0 || v === D - 1;
      set(0, v, MU, corner ? EDGE.WALL : win(v, spec.face === MU));
      set(L - 1, v, PU, corner ? EDGE.WALL : win(v, spec.face === PU));
    }
    const addRoom = (u, v, lu, lv, kind) => {
      const [x, z] = uv2xz(u, v);
      rooms.push({ f, x, z, w: alongX ? lu : lv, d: alongX ? lv : lu, kind });
    };
    if (T.plan === 'corridor') {
      const c1 = c0 + cw;
      lineU(0, L, c0, MV, EDGE.WALL); lineU(0, L, c1 - 1, PV, EDGE.WALL);
      addRoom(0, c0, L, cw, 'corridor');
      const split = (v0, v1, ranges, doorV, doorDir) => {
        for (const [a, b] of ranges) {
          let u = a;
          while (u < b) {
            let rw = rng.int(T.roomW[0], T.roomW[1]);
            if (b - u - rw < T.roomW[0]) rw = b - u;
            const lobby = f === 0 && longFace && doorDir === ((spec.face + 2) % 4) && u <= L / 2 && u + rw > L / 2;
            if (u + rw < L) lineV(v0, v1, u + rw - 1, PU, EDGE.WALL);
            if (lobby) {
              lineU(u, u + rw, doorV, doorDir, EDGE.OPEN);
              const m = u + (rw >> 1), ev = spec.face === MV ? 0 : D - 1;
              set(m, ev, spec.face, EDGE.DOOR); if (rw > 3) set(m - 1, ev, spec.face, EDGE.DOOR);
            } else {
              const du = u + 1 + Math.floor(rng.next() * Math.max(1, rw - 2));
              set(Math.min(du, u + rw - 1), doorV, doorDir, EDGE.DOORWAY);
            }
            addRoom(u, v0, rw, v1 - v0, lobby ? 'lobby' : rng.pick(T.rooms));
            u += rw;
          }
        }
      };
      let a = 0; const free = [];
      for (const s of stairs) { if (s > a) free.push([a, s]); a = s + 7; }
      if (a < L) free.push([a, L]);
      // walls bounding stair shafts
      for (const s of stairs) {
        if (s > 0) lineV(0, c0, s, MU, EDGE.WALL);
        if (s + 7 < L) lineV(0, c0, s + 6, PU, EDGE.WALL);
      }
      split(0, c0, free, c0 - 1, PV);
      if (D - c1 > 0) split(c1, D, [[0, L]], c1, MV);
      for (const s of stairs) {
        const r0 = c0 - sd;
        if (r0 > 0) { // room behind the shaft, reached from the neighbouring room
          lineU(s, s + 7, r0, MV, EDGE.WALL);
          if (s === 0) set(6, rng.int(0, r0 - 1), PU, EDGE.DOORWAY); else set(s, rng.int(0, r0 - 1), MU, EDGE.DOORWAY);
          addRoom(s, 0, 7, r0, 'storage');
        }
        set(s, c0 - 1, PV, EDGE.DOORWAY); set(s + 6, c0 - 1, PV, EDGE.DOORWAY);
        addRoom(s, r0, 7, sd, 'stairs');
        // flight A: rows r0..r0+1 rising +u on even storeys. flight B: next two rows rising -u on odd.
        const flight = odd => ({ v: r0 + (odd ? 2 : 0), up: odd ? MU : PU });
        const doFlight = (odd, isHole) => {
          const { v, up } = flight(odd);
          for (let k = 0; k < STAIR_LEN; k++) {
            const u = s + 1 + k, step = odd ? STAIR_LEN - 1 - k : k;
            for (let q = 0; q < 2; q++) {
              const i = cell(u, v + q);
              if (isHole) flags[i] = NF.INDOOR | NF.HOLE | NF.BLOCKED;
              else { flags[i] |= NF.RAMP; ramp[i] = up + 1; rampStep[i] = step; }
            }
            if (v > 0 && edges[cell(u, v) * 4 + MV] === EDGE.OPEN) set(u, v, MV, EDGE.RAIL);
            if (edges[cell(u, v + 1) * 4 + PV] === EDGE.OPEN) set(u, v + 1, PV, EDGE.RAIL);
          }
          const lowU = odd ? s + 5 : s + 1, highU = odd ? s + 1 : s + 5;
          for (let q = 0; q < 2; q++) {
            // below: wall under the high end. above: rail at the low end, open at the high end (link).
            if (isHole) set(lowU, v + q, odd ? PU : MU, EDGE.RAIL);
            else {
              set(highU, v + q, up, EDGE.WALL);
              const top = cell(highU, v + q), land = cell(odd ? s : s + 6, v + q);
              edges[top * 4 + up] = EDGE.OPEN; // walk off the top of the ramp onto the next storey
              links.push({ f, i: top, dir: up, f2: f + 1, i2: land });
              links.push({ f: f + 1, i: land, dir: (up + 2) % 4, f2: f, i2: top });
            }
          }
        };
        if (f < nf - 1) doFlight(f % 2 === 1, false);
        if (f > 0) doFlight((f - 1) % 2 === 1, true);
      }
      if (f === 0) {
        const m = c0 + (cw >> 1);
        if (spec.face === MU || !longFace) set(0, m, MU, EDGE.DOOR);
        set(L - 1, m, PU, EDGE.DOOR);
      }
    } else {
      let backAt = 0;
      if (L >= 12 && spec.type !== 'barn' && spec.type !== 'warehouse') {
        backAt = L - rng.int(3, 4);
        lineV(0, D, backAt - 1, PU, EDGE.WALL);
        set(backAt - 1, rng.int(1, D - 2), PU, EDGE.DOORWAY);
        addRoom(backAt, 0, L - backAt, D, 'storage');
      }
      const mainL = backAt || L;
      addRoom(0, 0, mainL, D, T.rooms[0]);
      const wd = T.wideDoor || 1;
      for (let q = 0; q < wd; q++) {
        if (spec.face === MV || spec.face === PV) set(((mainL - wd) >> 1) + q, spec.face === MV ? 0 : D - 1, spec.face, EDGE.DOOR);
        else set(spec.face === MU ? 0 : L - 1, ((D - wd) >> 1) + q, spec.face, EDGE.DOOR);
      }
      if (backAt && spec.face !== PU) set(L - 1, D >> 1, PU, EDGE.DOOR);
    }
  }
  // --- furniture + loot, only where it cannot cut the floor in two
  const total = floors.map((F, f) => reach(F, w, d));
  for (const r of rooms) {
    if (r.kind === 'corridor' || r.kind === 'stairs') continue;
    const bare = T.thin && r.f > 1 && rng.next() < T.thin; // a cleared-out room high in a tower: no furniture, no loot
    if (bare) continue;
    const F = floors[r.f], area = r.w * r.d, want = Math.min(26, Math.ceil(area * (r.kind === 'retail' || r.kind === 'storage' ? 0.16 : 0.13)));
    const list = FURN[r.kind] || FURN.storage;
    for (let k = 0, tries = 0; k < want && tries < want * 5; tries++) {
      const x = r.x + rng.int(0, r.w - 1), z = r.z + rng.int(0, r.d - 1), i = z * w + x;
      if (F.flags[i] & NF.BLOCKED) continue;
      const e = [0, 1, 2, 3].map(q => F.edges[i * 4 + q]);
      if (e.some(q => q === EDGE.DOOR || q === EDGE.DOORWAY)) continue;
      const back = e.findIndex(q => q === EDGE.WALL || q === EDGE.WINDOW);
      if (back < 0 && r.kind !== 'retail' && r.kind !== 'storage') continue;
      const [model, blocks] = list[k % list.length];
      if (blocks) {
        F.flags[i] |= NF.BLOCKED;
        if (reach(F, w, d) !== total[r.f] - 1) { F.flags[i] &= ~NF.BLOCKED; continue; }
        total[r.f]--;
      }
      // rot = facing direction index (front of the furniture points this way)
      props.push({ model, f: r.f, x, z, rot: back < 0 ? (alongX ? 2 : 1) : (back + 2) % 4 });
      k++;
    }
    const table = r.kind === 'pharmacy' || r.kind === 'icu' ? 'pharmacy' : r.kind === 'armory' ? T.loot + '_armory' : r.kind === 'kitchen' ? 'food' : T.loot;
    for (let k = 0, n = T.thin && r.f > 1 ? 1 : Math.max(1, Math.round(area / 16)); k < n; k++) { // a tower's upper rooms hold one find each
      for (let t = 0; t < 8; t++) {
        const x = r.x + rng.int(0, r.w - 1), z = r.z + rng.int(0, r.d - 1);
        if (F.flags[z * w + x] & NF.BLOCKED) continue;
        loot.push({ f: r.f, x, z, table }); break;
      }
    }
  }
  return { floors, links, rooms, props, loot };
}
// number of non-blocked cells reachable from the first free cell, on one storey (ramps count as floor)
function reach(F, w, d) {
  const seen = new Uint8Array(w * d), st = [];
  // seed at a doorway/exit-adjacent cell so sealed pockets never become "the" region
  let s = -1;
  for (let i = 0; i < w * d && s < 0; i++) if (!(F.flags[i] & NF.BLOCKED)) for (let q = 0; q < 4; q++) { const k = F.edges[i * 4 + q]; if (k === EDGE.DOOR || k === EDGE.DOORWAY) { s = i; break; } }
  if (s < 0) for (let i = 0; i < w * d; i++) if (!(F.flags[i] & NF.BLOCKED)) { s = i; break; }
  if (s < 0) return 0;
  st.push(s); seen[s] = 1; let n = 0;
  while (st.length) {
    const i = st.pop(); n++;
    const x = i % w, z = (i / w) | 0;
    for (let q = 0; q < 4; q++) {
      const k = F.edges[i * 4 + q], nx = x + DX[q], nz = z + DZ[q];
      if ((k !== EDGE.OPEN && k !== EDGE.DOORWAY && k !== EDGE.DOOR) || nx < 0 || nz < 0 || nx >= w || nz >= d) continue;
      const j = nz * w + nx;
      if (seen[j] || (F.flags[j] & NF.BLOCKED)) continue;
      seen[j] = 1; st.push(j);
    }
  }
  return n;
}
