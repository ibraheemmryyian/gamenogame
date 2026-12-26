// How NPCs get around: road route -> local A* -> smoothed walking through the same collision as players.
import { EDGE, NF } from '../../shared/constants.js';
import { hyp } from './util.js';

export const WALK = 1.7, JOG = 3.6, SPRINT = 5.1, BOLT = 6.8; // BOLT: running for your life. The fastest of the dead do 5.9, and only distance makes them give up
export const npcMove = {
  /** ask a to be at x,z. near = close enough distance in metres */
  go(a, x, z, { node, near = 0.8, speed = WALK } = {}) {
    a.goSpeed = speed; const D = a.dest; if (D && hyp(D.ox, D.oz, x, z) < (near > 2 ? 2 : .6) && (node === undefined || node === D.want)) { if (D.node === D.want) D.near = near; return; }
    if (node === undefined) node = this.sim.world.nodeAt(x, z, a.y); const want = node, w = this.sim.world, ox = x, oz = z; node = this.sim.nav.free(node); if (node !== want) { x = w.worldX(node); z = w.worldZ(node); near = Math.max(.8, near - hyp(x, z, ox, oz)); } // the exact spot is taken: stand beside it
    a.dest = { x, z, ox, oz, want, node, near }; a.route = null; a.path = null; a.stuck = 0; a.failed = false;
  },
  halt(a) { a.dest = null; a.path = null; a.route = null; a.speed = 0; },
  at(a, x, z, r = 1.2) { return hyp(a.x, a.z, x, z) <= r; },
  arrived(a) { const D = a.dest; return !!D && (a.node === D.node || hyp(a.x, a.z, D.x, D.z) <= Math.max(.8, D.near)) && Math.abs(a.y - this.sim.world.nodeY(D.node, D.x, D.z)) < 1.5; },
  _dir(n, m) { for (let d = 0; d < 4; d++) if (this.sim.world.neighbor(n, d) === m) return d; return -1; },
  _plan(a) {
    const nav = this.sim.nav, D = a.dest; if (nav.budget <= 0) return false; if (!a.route) a.route = nav.route(a.x, a.z, D.x, D.z);
    while (a.route.length && hyp(a.route[0].x, a.route[0].z, a.x, a.z) < 9) a.route.shift(); if (a.scare && a.scare.until < this.sim.time) a.scare = null; const T = a.route[0] || D, r = nav.find(a.node, T.node, { cap: 7000, who: a, near: a.route.length ? 3 : 0 });
    a.path = r.path; a.pi = 1; a.short = !r.ok; if (r.path.length < 2) { if (a.route.length) a.route.shift(); else { a.failed = !this.arrived(a); a.path = null; if (a.failed) a.dest = null; } return false; } return true;
  },
  /** one tick of walking. speed 0 when nothing to do */
  walk(a, dt) {
    const sim = this.sim, w = sim.world, t = sim.time; if (a.shut) this._shut(a);
    if (!a.dest) { a.speed = 0; return; } if (this.arrived(a)) { a.speed = 0; a.path = null; a.arrivedAt = a.arrivedAt || t; return; } a.arrivedAt = 0;
    if (!a.path && !this._plan(a)) { a.speed = 0; return; } const P = a.path;
    if (a.pi >= P.length) { a.path = null; if (a.route && a.route.length) return; if (a.short && ++a.stuck > 2) { a.failed = true; a.dest = null; } return; }
    let tgt = P[a.pi]; const prev = P[a.pi - 1], d = this._dir(prev, tgt), k = d < 0 ? EDGE.OPEN : w.edge(prev, d); let tx = w.worldX(tgt), tz = w.worldZ(tgt);
    if (k === EDGE.DOOR || k === EDGE.STRUCT) {
      const px = w.worldX(prev), pz = w.worldZ(prev);
      if (hyp(a.x, a.z, px, pz) < .5) {
        if (k === EDGE.DOOR) { sim.loot.setDoor(prev, d, true, a.id); a.shut = { n: prev, d, door: true }; } else {
          const s = sim.structs.edgeOf.get(sim.ekey(prev, d)); if (s && sim.structs.walkCost(prev, d, a) === 2) { sim.structs.setOpen(s, true, a.id); a.shut = { n: prev, d, s: s.id }; } else if (s && a.siege) { a.speed = 0; this.hitStruct(a, s); return; } else { a.path = null; a.stuck++; return; }
        } return;
      } tx = px; tz = pz;
    } else if (k === EDGE.WALL || k === EDGE.WINDOW || k === EDGE.FENCE || k === EDGE.RAIL || (w.flags[tgt] & NF.BLOCKED)) { a.path = null; return; }
    const dx = tx - a.x, dz = tz - a.z, l = Math.hypot(dx, dz), v = a.goSpeed * (a.hp < 35 ? .75 : 1), go = Math.min(l, v * dt); const ox = a.x, oz = a.z;
    if (l > 1e-4) { w.move(a, dx / l * go, dz / l * go, .3); if (!a.lock || t > a.lock) a.yaw = Math.atan2(dx, dz); } a.y = w.nodeY(a.node, a.x, a.z); const mv = hyp(a.x, a.z, ox, oz) / dt; a.speed = a.speed * .6 + mv * .4;
    if (hyp(a.x, a.z, w.worldX(tgt), w.worldZ(tgt)) < .4) { a.pi++; for (let j = Math.min(P.length - 1, a.pi + 7); j > a.pi; j--) if (sim.nav.clear(a, w.worldX(P[j]), w.worldZ(P[j])) === P[j]) { a.pi = j; break; } }
    if (t >= (a.stepAt || 0) && a.speed > .4) { const run = a.speed > 4; a.stepAt = t + (run ? .35 : .55); sim.noise(a.x, a.y, a.z, run ? 'run' : 'walk', { by: a.id, node: a.node }); }
    if (t >= (a.progAt || 0)) { if (a.progX !== undefined && hyp(a.x, a.z, a.progX, a.progZ) < .35 && t - a.progAt < 1) { a.path = null; if (++a.stuck > 3) { a.failed = true; a.dest = null; a.x = w.worldX(a.node); a.z = w.worldZ(a.node); } } else if (a.stuck && !a.short) a.stuck = 0; a.progX = a.x; a.progZ = a.z; a.progAt = t + 1.5; }
  },
  _shut(a) { // people who live behind a door close it after them
    const q = a.shut, p = this.sim.edgePos(q.n, q.d), r = hyp(a.x, a.z, p.x, p.z); if (r < 1.1) return; a.shut = null; if (r > 4) return; if (a.tz && !q.s) return;
    if (q.s) { const s = this.sim.structs.all.get(q.s); if (s && !this.sim.structs.setOpen(s, false, a.id)) a.shut = q; } else if (a.faction === 'haven' || a.faction === 'dogs' || a.boss) this.sim.loot.setDoor(q.n, q.d, false, a.id);
  },
  hitStruct(a, s) { const t = this.sim.time; if (t < (a.nextBash || 0)) return; a.nextBash = t + 1.1; const c = this.sim.structs.pos(s); a.yaw = Math.atan2(c.x - a.x, c.z - a.z); this.sim.combat.anim(a, 5, .6); this.sim.out.near(a.x, a.z, 90, { t: 'swing', id: a.id }); this.sim.noise(c.x, s.y + 1, c.z, 'door_bash', { by: a.id }); this.sim.structs.damage(s, 34, a.id); },
};
