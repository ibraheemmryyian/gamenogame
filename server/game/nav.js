// Pathing for people. Local A* over the shared node graph, plus a coarse road graph for long trips.
import { N, HALF, EDGE, NF, DX, DZ } from '../../shared/constants.js';

const SCARE_R = 18, COST = new Float32Array(16).fill(-1);
COST[EDGE.OPEN] = 1; COST[EDGE.DOORWAY] = 1; COST[EDGE.DOOR_OPEN] = 1; COST[EDGE.DOOR] = 3; COST[EDGE.WINDOW_BROKEN] = 7;

export class Nav {
  /** structCost(node,dir) -> extra cost to go through a player/NPC structure, or -1 */
  constructor(world, structCost = () => -1) {
    this.w = world; this.structCost = structCost;
    const n = world.nodeCount;
    this.g = new Float32Array(n); this.from = new Int32Array(n); this.seen = new Uint32Array(n); this.done = new Uint32Array(n); this.id = 0;
    this.hk = new Float64Array(65536); this.hv = new Int32Array(65536); this.hn = 0;
    this.budget = 0; this.expanded = 0;
    this._roads();
  }
  _push(k, v) { let i = this.hn++; const K = this.hk, V = this.hv; while (i) { const p = (i - 1) >> 1; if (K[p] <= k) break; K[i] = K[p]; V[i] = V[p]; i = p; } K[i] = k; V[i] = v; }
  _pop() {
    const K = this.hk, V = this.hv, out = V[0], k = K[--this.hn], v = V[this.hn]; let i = 0; const n = this.hn;
    for (;;) { let c = i * 2 + 1; if (c >= n) break; if (c + 1 < n && K[c + 1] < K[c]) c++; if (K[c] >= k) break; K[i] = K[c]; V[i] = V[c]; i = c; }
    K[i] = k; V[i] = v; return out;
  }
  /** Cost of walking from n through dir, -1 if impossible for a person. */
  step(n, dir, who) {
    const w = this.w, k = w.edges[n * 4 + dir]; let c = COST[k];
    if (k === EDGE.STRUCT) c = this.structCost(n, dir, who);
    if (c < 0) return -1;
    const m = w.neighbor(n, dir); if (m < 0) return -1;
    if (n >= N * N && m < N * N && !w.links.has(n * 4 + dir)) return -1; // no jumping out of upper windows
    const f = w.flags[m]; if (f & (NF.BLOCKED | NF.HOLE)) return -1;
    if (f & NF.WATER) c += 5; if (f & NF.HAZARD) c += 25; if (!(f & (NF.ROAD | NF.INDOOR))) c += 0.15;
    if (who && who.scare && Math.abs(w.worldX(m) - who.scare.x) + Math.abs(w.worldZ(m) - who.scare.z) < SCARE_R) c += 6; // they remember where they had to run
    return c;
  }
  /** A*. Returns {path:[nodes], ok}. When the goal is out of reach within cap, path leads to the closest node found. */
  find(start, goal, { cap = 5000, who, near = 0 } = {}) {
    const w = this.w, id = ++this.id, g = this.g, seen = this.seen, done = this.done, from = this.from;
    const gx = w.cellX(goal), gz = w.cellZ(goal), gf = w.floorOf(goal);
    const h = n => Math.abs(w.cellX(n) - gx) + Math.abs(w.cellZ(n) - gz) + Math.abs(w.floorOf(n) - gf) * 12;
    this.hn = 0; g[start] = 0; seen[start] = id; from[start] = -1; this._push(h(start), start);
    let best = start, bh = h(start), n = 0, ok = false;
    while (this.hn && n < cap) {
      const c = this._pop(); if (done[c] === id) continue; done[c] = id; n++;
      const hc = h(c); if (hc < bh) { bh = hc; best = c; }
      if (c === goal || hc <= near) { best = c; ok = true; break; }
      for (let d = 0; d < 4; d++) {
        const s = this.step(c, d, who); if (s < 0) continue;
        const m = w.neighbor(c, d), ng = g[c] + s; if (done[m] === id || (seen[m] === id && g[m] <= ng)) continue;
        if (this.hn >= 65530) break;
        g[m] = ng; seen[m] = id; from[m] = c; this._push(ng + h(m) * 1.25, m);
      }
    }
    this.budget -= n; this.expanded += n;
    const path = []; for (let c = best; c !== -1; c = from[c]) path.push(c);
    return { path: path.reverse(), ok };
  }
  /** nearest standable node to n (BFS over cells, same building/outdoors class) */
  free(n, max = 400) {
    const w = this.w; if (!(w.flags[n] & (NF.BLOCKED | NF.HOLE | NF.WATER))) return n;
    const q = [n], seen = new Set(q), bi = w.bOf[n];
    for (let i = 0; i < q.length && i < max; i++) for (let d = 0; d < 4; d++) {
      const m = w.neighbor(q[i], d); if (m < 0 || seen.has(m) || w.bOf[m] !== bi) continue;
      if (!(w.flags[m] & (NF.BLOCKED | NF.HOLE | NF.WATER))) return m; seen.add(m); q.push(m);
    }
    return n;
  }
  _roads() {
    const pts = [], adj = [], w = this.w; this.pts = pts; this.adj = adj;
    const C = w.city, inner = p => p.x + HALF > C.x0 - 4 && p.x + HALF < C.x0 + C.size + 4 && p.z + HALF > C.z0 - 4 && p.z + HALF < C.z0 + C.size + 4; // people go round the city, not through it
    const link = (a, b) => { if (a === b || adj[a].some(e => e[0] === b)) return; const d = Math.hypot(pts[a].x - pts[b].x, pts[a].z - pts[b].z) * (inner(pts[a]) && inner(pts[b]) ? 3 : 1); adj[a].push([b, d]); adj[b].push([a, d]); };
    const O = 62, a = C.x0 - O, b = C.x0 + C.size + O, c = C.z0 - O, d = C.z0 + C.size + O, trail = { pts: [[a, c], [b, c], [b, d], [a, d], [a, c]] }; // the footpath locals use to stay clear of the city
    [...w.roads, trail].forEach((r, ri) => {
      let prev = -1;
      for (let s = 0; s < r.pts.length - 1; s++) {
        const [ax, az] = r.pts[s], [bx, bz] = r.pts[s + 1], n = Math.max(1, Math.ceil(Math.hypot(bx - ax, bz - az) / 18));
        for (let k = s ? 1 : 0; k <= n; k++) {
          const cx = Math.min(N - 4, Math.max(3, ax + (bx - ax) * k / n)), cz = Math.min(N - 4, Math.max(3, az + (bz - az) * k / n));
          const node = this.free(w.groundCell(cx - HALF, cz - HALF)), i = pts.push({ x: w.worldX(node), z: w.worldZ(node), node, ri }) - 1; adj.push([]);
          if (prev >= 0) link(prev, i); prev = i;
        }
      }
    });
    for (let a = 0; a < pts.length; a++) for (let b = a + 1; b < pts.length; b++) if (pts[a].ri !== pts[b].ri && Math.hypot(pts[a].x - pts[b].x, pts[a].z - pts[b].z) < 13) link(a, b);
  }
  /** how many of the dead are up and about near a road point; people remember it for a while. dangerAt is set by the sim */
  risk(i) { const p = this.pts[i], t = this.now ? this.now() : 0; if (!this.dangerAt) return 0; if (p.at === undefined || t - p.at > 20) { p.at = t; p.danger = Math.min(10, this.dangerAt(p.x, p.z)); } return p.danger; }
  /** a random road point that passes test, the quietest of a few */
  quiet(rng, test, tries = 5) { const l = []; this.pts.forEach((p, i) => { if (test(p)) l.push(i); }); if (!l.length) return null; let b = -1, bd = Infinity; for (let k = 0; k < tries; k++) { const i = rng.pick(l), d = this.risk(i); if (d < bd) { bd = d; b = i; } } return this.pts[b]; }
  nearestPt(x, z) { let b = 0, bd = Infinity; this.pts.forEach((p, i) => { const d = (p.x - x) ** 2 + (p.z - z) ** 2; if (d < bd) { bd = d; b = i; } }); return b; }
  /** list of {x,z,node} way points along roads between two places (empty = just walk) */
  route(x0, z0, x1, z1) {
    const direct = Math.hypot(x1 - x0, z1 - z0); if (direct < 55) return [];
    const a = this.nearestPt(x0, z0), b = this.nearestPt(x1, z1), P = this.pts, n = P.length;
    if (Math.hypot(P[a].x - x0, P[a].z - z0) + Math.hypot(P[b].x - x1, P[b].z - z1) > direct * 1.1) return this._straight(x0, z0, x1, z1);
    const dist = new Float64Array(n).fill(Infinity), prev = new Int32Array(n).fill(-1), fin = new Uint8Array(n); dist[a] = 0;
    for (;;) {
      let c = -1, bd = Infinity; for (let i = 0; i < n; i++) if (!fin[i] && dist[i] < bd) { bd = dist[i]; c = i; }
      if (c < 0) return this._straight(x0, z0, x1, z1); if (c === b) break; fin[c] = 1;
      for (const [m, len] of this.adj[c]) { const d = len + this.risk(m) * 30; if (bd + d < dist[m]) { dist[m] = bd + d; prev[m] = c; } }
    }
    const out = []; for (let c = b; c >= 0; c = prev[c]) out.push(P[c]);
    out.reverse();
    const last = P[b]; return [...this._straight(x0, z0, P[a].x, P[a].z), ...out, ...this._straight(last.x, last.z, x1, z1)];
  }
  _straight(x0, z0, x1, z1) {
    const d = Math.hypot(x1 - x0, z1 - z0), k = Math.floor(d / 30), out = [];
    for (let i = 1; i < k; i++) { const node = this.free(this.w.groundCell(x0 + (x1 - x0) * i / k, z0 + (z1 - z0) * i / k)); out.push({ x: this.w.worldX(node), z: this.w.worldZ(node), node }); }
    return out;
  }
  /** can a person walk straight from e to x,z without touching anything? used to smooth paths */
  clear(e, x, z) {
    const w = this.w, d = Math.hypot(x - e.x, z - e.z), k = Math.ceil(d / 0.45), p = { x: e.x, z: e.z, node: e.node };
    for (let i = 0; i < k; i++) {
      w.move(p, (x - e.x) / k, (z - e.z) / k, 0.34);
      const tx = e.x + (x - e.x) * (i + 1) / k, tz = e.z + (z - e.z) * (i + 1) / k;
      if (Math.abs(p.x - tx) > 0.05 || Math.abs(p.z - tz) > 0.05 || (w.flags[p.node] & NF.HAZARD)) return -1;
    }
    return p.node;
  }
}
