// World deltas (doors, structures, trees) on top of the generated world, plus blueprint snapping and build mode.
// No DOM and no three.js here: this file is unit tested in node.
import { N, HALF, EDGE, NF, DX, DZ } from '../../shared/constants.js';
import { BUILDABLES, footprint, edgeRun } from '../../shared/buildables.js';
import { ITEMS } from '../../shared/items.js';
import { NOISE } from '../../shared/noise.js';

export const BUILD_REACH = 6;
export const isBuilt = S => S.done >= S.need;

/** nodes and edges a structure occupies, on whichever storey S.node is. null = part of it has no floor. Mirrors server/game/structs.js. */
export function placed(def, world, S) {
  const n0 = S.node ?? S.z * N + S.x, fl = world.floorOf(n0), bi = world.bOf[n0];
  const at = (x, z) => { if (bi < 0 || fl === 0) return z * N + x; const b = world.buildings[bi]; return x < b.x || z < b.z || x >= b.x + b.w || z >= b.z + b.d ? -1 : world.bnode(b, fl, x - b.x, z - b.z); };
  const edges = def.place === 'open' ? [[n0, S.rot]] : def.place === 'edge' ? edgeRun(def, S.x, S.z, S.rot).map(([x, z, d]) => [at(x, z), d]) : [];
  const cells = def.place === 'cell' ? footprint(def, S.x, S.z, S.rot).map(([x, z]) => at(x, z)) : [];
  return edges.some(e => e[0] < 0) || cells.some(c => c < 0) ? null : { edges, cells };
}
/** ground-cell coords -> node on the same storey as the player */
const sameFloor = (world, x, z, playerNode) => { const bi = world.bOf[playerNode], fl = world.floorOf(playerNode), b = world.buildings[bi]; return fl > 0 && x >= b.x && z >= b.z && x < b.x + b.w && z < b.z + b.d ? world.bnode(b, fl, x - b.x, z - b.z) : z * N + x; };

/** Applies server deltas to the prediction world and can rewind to the pristine world for a reconnect. */
export class WorldSync {
  constructor(world) {
    this.world = world; this.edges0 = world.edges.slice(); this.flags0 = world.flags.slice(); this.trees0 = new Map(world.treeAt);
    this.structs = new Map(); this.over = new Map(); this.cells = new Map(); // edge key -> {id, base}; cell -> {id, was}
  }
  reset() {
    const w = this.world; w.edges.set(this.edges0); w.flags.set(this.flags0);
    w.treeAt.clear(); for (const [c, t] of this.trees0) w.treeAt.set(c, t);
    for (const t of w.trees) t.felled = false;
    this.structs.clear(); this.over.clear(); this.cells.clear();
  }
  _key(node, dir) { // one key for both sides of an edge
    const w = this.world, a = node * 4 + dir; if (w.links.has(a)) return a;
    const m = w.neighbor(node, dir); if (m < 0 || (node >= N * N && m < N * N)) return a;
    return Math.min(a, m * 4 + (dir + 2) % 4);
  }
  setEdge(node, dir, kind) {
    const o = this.over.get(this._key(node, dir));
    if (o) { // a structure covers this edge: remember what is underneath, keep the structure (gates may toggle)
      const S = this.structs.get(o.id);
      if (kind !== EDGE.STRUCT && !(BUILDABLES[S.def].gate && kind === EDGE.DOOR_OPEN)) o.base = kind;
      return;
    }
    this.world.setEdge(node, dir, kind);
  }
  /** the server layers structures over edges and announces what the edge becomes; we only need it to know what lies underneath */
  underEdge(node, dir, kind) { const o = this.over.get(this._key(node, dir)); if (o && kind !== EDGE.STRUCT) o.base = kind; }
  fell(id) { return this.world.fellTree(id); }
  setStruct(S) {
    this._undo(S.id); this.structs.set(S.id, S);
    const def = BUILDABLES[S.def]; if (!def) { console.warn('[world] unknown structure', S.def); return; }
    if (!isBuilt(S)) return;
    const w = this.world;
    const cover = (node, dir, kind) => { const key = this._key(node, dir); if (!this.over.has(key)) this.over.set(key, { id: S.id, base: w.edge(node, dir), node, dir }); w.setEdge(node, dir, kind); };
    const g = placed(def, w, S); if (!g) { console.warn('[world] structure without a floor', S.id); return; }
    for (const [n, d] of g.edges) cover(n, d, def.gate && S.open ? EDGE.DOOR_OPEN : EDGE.STRUCT);
    if (def.blocks) for (const c of g.cells) {
      if (!this.cells.has(c)) this.cells.set(c, { id: S.id, was: w.flags[c] & NF.BLOCKED }); w.flags[c] |= NF.BLOCKED;
    }
  }
  removeStruct(id) { this._undo(id); this.structs.delete(id); }
  _undo(id) {
    const w = this.world;
    for (const [k, o] of this.over) if (o.id === id) { this.over.delete(k); w.setEdge(o.node, o.dir, o.base); }
    for (const [c, o] of this.cells) if (o.id === id) { this.cells.delete(c); if (!o.was) w.flags[c] &= ~NF.BLOCKED; }
  }
  /** node edges a wall-like structure sits on */
  edgesFor(S) { return placed(BUILDABLES[S.def], this.world, S)?.edges || []; }
  structAtCell(cx, cz, filter = () => true) {
    for (const S of this.structs.values()) { const d = BUILDABLES[S.def]; if (d?.place === 'cell' && filter(S, d) && footprint(d, S.x, S.z, S.rot).some(([x, z]) => x === cx && z === cz)) return S; }
    return null;
  }
}

/** centre of a structure in world metres */
export function structCentre(S, world) {
  const d = BUILDABLES[S.def];
  if (d.place === 'cell') { const w = S.rot & 1 ? d.d : d.w, q = S.rot & 1 ? d.w : d.d; return { x: S.x + w / 2 - HALF, z: S.z + q / 2 - HALF, y: S.y }; }
  if (d.place === 'open') return { x: world.worldX(S.node) + DX[S.rot] * .5, z: world.worldZ(S.node) + DZ[S.rot] * .5, y: S.y };
  const along = d.len / 2, x = S.rot & 1 ? S.x + (S.rot === 1 ? 1 : 0) : S.x + along, z = S.rot & 1 ? S.z + along : S.z + (S.rot === 2 ? 1 : 0);
  return { x: x - HALF, z: z - HALF, y: S.y };
}

/** wall runs across the view: which edge direction faces away from a player looking along yaw */
export const rotFromYaw = yaw => { const s = Math.sin(yaw), c = Math.cos(yaw); return Math.abs(s) > Math.abs(c) ? (s > 0 ? 1 : 3) : (c > 0 ? 2 : 0); };

/** snap a point (world metres) to cells or edges. Returns {x,z,node,rot} in cell coords, or null when nothing fits (openings). */
export function snap(def, world, px, pz, rot, playerNode) {
  const cx = px + HALF, cz = pz + HALF;
  if (def.place === 'cell') {
    const w = rot & 1 ? def.d : def.w, d = rot & 1 ? def.w : def.d, x = Math.round(cx - w / 2), z = Math.round(cz - d / 2);
    return { x, z, node: sameFloor(world, x, z, playerNode), rot };
  }
  if (def.place === 'edge') {
    const x = rot & 1 ? Math.round(cx) - (rot === 1 ? 1 : 0) : Math.round(cx - def.len / 2);
    const z = rot & 1 ? Math.round(cz - def.len / 2) : Math.round(cz) - (rot === 2 ? 1 : 0);
    return { x, z, node: sameFloor(world, x, z, playerNode), rot };
  }
  // openings: walk out from the player's node over passable or openable edges, take the opening closest to the point
  const OPENING = k => k === EDGE.DOOR || k === EDGE.DOOR_OPEN || k === EDGE.WINDOW || k === EDGE.WINDOW_BROKEN;
  let best = null, bd = 1.6; const seen = new Set([playerNode]), q = [[playerNode, 0]];
  while (q.length) {
    const [n, g] = q.shift();
    for (let d = 0; d < 4; d++) {
      const k = world.edge(n, d);
      if (OPENING(k)) {
        const dist = Math.hypot(world.worldX(n) + DX[d] * .5 - px, world.worldZ(n) + DZ[d] * .5 - pz);
        if (dist < bd) { bd = dist; best = { x: world.cellX(n), z: world.cellZ(n), node: n, rot: d }; }
      }
      const m = world.neighbor(n, d);
      if (g < BUILD_REACH && m >= 0 && !seen.has(m) && (k === EDGE.OPEN || k === EDGE.DOORWAY || k === EDGE.DOOR_OPEN)) { seen.add(m); q.push([m, g + 1]); }
    }
  }
  return best;
}

/** returns null when the blueprint fits, else a short reason to show the player */
export function whyNot(def, world, structs, p, player) {
  if (!p) return 'Look at a door or window';
  const taken = (test) => { for (const S of structs.values()) if (test(S, BUILDABLES[S.def])) return true; return false; };
  if (def.place === 'open') return taken((S, d) => d.place === 'open' && ((S.node === p.node && S.rot === p.rot) || (world.neighbor(p.node, p.rot) === S.node && (S.rot + 2) % 4 === p.rot))) ? 'Already boarded up' : null;
  const w = world, inMap = n => { const x = w.cellX(n), z = w.cellZ(n); return x >= 2 && z >= 2 && x <= N - 3 && z <= N - 3; };
  if (p.x < 2 || p.z < 2 || p.x > N - 5 || p.z > N - 5) return 'Too close to the edge of the valley';
  const g = placed(def, w, p); if (!g) return 'There is no floor there';
  const nodes = def.place === 'cell' ? g.cells : g.edges.map(e => e[0]); let lo = 1e9, hi = -1e9;
  for (const n of nodes) {
    if (!inMap(n)) return 'Too close to the edge of the valley';
    if (w.flags[n] & NF.WATER) return 'The ground is under water'; if (w.flags[n] & (NF.RAMP | NF.HOLE)) return 'Not on the stairs';
    const y = w.nodeY(n, w.worldX(n), w.worldZ(n)); lo = Math.min(lo, y); hi = Math.max(hi, y);
  }
  if (def.place === 'edge') {
    const keyOf = (n, d) => { const m = w.neighbor(n, d); return m < 0 || (n >= N * N && m < N * N) ? n * 4 + d : Math.min(n * 4 + d, m * 4 + (d + 2) % 4); };
    const used = new Set(); for (const S of structs.values()) { const sd = BUILDABLES[S.def], o = sd && sd.place !== 'cell' && placed(sd, w, S); if (o) for (const [n, d] of o.edges) used.add(keyOf(n, d)); }
    for (const [n, d] of g.edges) { if (used.has(keyOf(n, d))) return 'Something is already here'; if (w.edge(n, d) !== EDGE.OPEN) return 'A wall is there already'; if (player && player.node === n && Math.abs(d & 1 ? player.x - w.worldX(n) - DX[d] * .5 : player.z - w.worldZ(n) - DZ[d] * .5) < .3) return 'You are standing here'; }
  } else {
    const used = new Set(); for (const S of structs.values()) { const sd = BUILDABLES[S.def], o = sd?.place === 'cell' && placed(sd, w, S); if (o) for (const n of o.cells) used.add(n); }
    for (const n of g.cells) {
      if (w.flags[n] & NF.BLOCKED) return w.treeAt.has(n) ? 'A tree is in the way' : 'Something is in the way'; if (used.has(n)) return 'Something is already here';
      if (def.blocks && player && Math.abs(player.x - w.worldX(n)) < .82 && Math.abs(player.z - w.worldZ(n)) < .82) return 'You are standing here';
      for (let d = 0; d < 4; d++) if (g.cells.includes(w.neighbor(n, d)) && w.edge(n, d) !== EDGE.OPEN) return 'A wall is in the way';
    }
  }
  return hi - lo > 1.4 ? 'The ground is too steep' : null;
}

export const countItem = (inv, id) => inv.reduce((s, q) => s + (q && q[0] === id ? +q[1] : 0), 0);
/** cost lines for the menu: [{id,name,need,have,ok}] */
export const costLines = (cost, inv) => Object.entries(cost).map(([id, need]) => { const have = countItem(inv, id); return { id, name: ITEMS[id]?.name || id, need, have, ok: have >= need }; });
/** how loud a buildable is: while hammering, and forever after */
export function buildNoise(def) {
  const units = Object.values(def.cost).reduce((a, b) => a + b, 0);
  return { hammer: NOISE.hammer, blows: units, running: def.noise ? NOISE[def.noise] : 0, name: def.noise || null };
}
export const CATEGORIES = [
  { id: 'walls', name: 'Walls', items: ['wall_log', 'wall_plank', 'wall_scrap', 'wall_metal', 'gate', 'barricade', 'fence_electric'] },
  { id: 'defence', name: 'Traps and watch', items: ['spikes', 'deadfall', 'tin_alarm', 'tower', 'floodlight'] },
  { id: 'living', name: 'Shelter', items: ['shelter', 'bed', 'campfire', 'lantern', 'chest', 'lograck', 'dryrack', 'garden', 'rain'] },
  { id: 'works', name: 'Workshop', items: ['workbench', 'generator', 'sawmill', 'radio'] },
];
export const TIER_TEXT = { 1: 'Draws little attention once it stands', 2: 'Seen from far off. People will notice', 3: 'Runs on power. Light and noise bring them to you' };

export class BuildMode {
  constructor(sync) { this.sync = sync; this.def = null; this.turn = 0; this.at = null; this.reason = null; }
  start(id) { this.def = BUILDABLES[id] || null; this.turn = 0; this.at = null; }
  stop() { this.def = null; this.at = null; }
  rotate() { this.turn = (this.turn + 1) % 4; }
  /** aim = {x,z} world point under the crosshair */
  update(aim, player) {
    if (!this.def) return null;
    let dx = aim.x - player.x, dz = aim.z - player.z; const d = Math.hypot(dx, dz), k = d > BUILD_REACH ? BUILD_REACH / d : 1;
    const rot = (rotFromYaw(player.yaw) + this.turn) % 4;
    this.at = snap(this.def, this.sync.world, player.x + dx * k, player.z + dz * k, rot, player.node);
    this.reason = whyNot(this.def, this.sync.world, this.sync.structs, this.at, player);
    return this.at && { ...this.at, ok: !this.reason };
  }
}
