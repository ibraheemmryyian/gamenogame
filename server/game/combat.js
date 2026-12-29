// Shooting, stabbing, throwing, bleeding and dying. Players and NPCs go through exactly the same code.
import { HALF, EDGE, DX, DZ, NF, ZS, ZT, PLAYER_R } from '../../shared/constants.js';
import { ITEMS, magOf } from '../../shared/items.js';
import { condOf } from '../../shared/loot.js';
import { RNG, hash32 } from '../../shared/rng.js';
import { ANIM } from '../../shared/protocol.js';
import * as Inv from './inv.js';
import { clamp, hyp, angDiff } from './util.js';
import { PREY0 } from './wildlife.js';
import { POWER, THROUGH, THROUGH_BODY, coverCost, zoneOf, blocked, weary, shove } from './unrealfeel.js';

export const REWIND = 0.12, EYE = 1.62, EYE_CROUCH = 1.1;
const FISTS = { dmg: 9, reach: 1.4, rate: .6, stamina: 4, arc: .8 };
const INNER = new Set(['bleed', 'hunger', 'thirst', 'infection']); // slow harm must not stop you from treating it
// the start of a reload fed by hand, and the time for each round, in seconds
export const SHELLS = { rifle: { start: .55, each: .53 }, shotgun: { start: .4, each: .5 } };
const v3 = (x, y, z) => [+x.toFixed(2), +y.toFixed(2), +z.toFixed(2)];
export const eyeY = a => a.y + (a.crouch ? EYE_CROUCH : EYE);
export const held = a => a.slot >= 0 && a.inv[a.slot] ? a.inv[a.slot] : null;
/** a broken blade or bat still hits, at half strength */
export const bladeScale = it => it && ITEMS[it[0]].kind === 'melee' && condOf(it[2]) <= 0 ? .5 : 1;

export class Combat {
  constructor(sim) { this.sim = sim; this.proj = []; this.fires = []; this.stats = { shots: 0, stealth: 0 }; }
  anim(a, anim, secs) { a.anim = anim; a.animUntil = this.sim.time + secs; }
  /** a player's weapon wears with every shot and every blow that lands. NPC kit does not: they cannot mend it. */
  wear(a, it) {
    const W = it && ITEMS[it[0]]; if (a.kind !== 'player' || !W?.wear) return; const m = it[2] || (it[2] = W.kind === 'weapon' ? { mag: 0 } : {}), was = condOf(m); m.cond = Math.max(0, Math.round((was - W.wear) * 100) / 100); a.invDirty = true;
    if (was > 0 && m.cond <= 0) this.sim.out.to(a.id, { t: 'toast', text: W.kind === 'weapon' ? `Your ${W.name} jams. It needs a repair kit` : `Your ${W.name} is falling apart. It hits at half strength until you mend it`, tone: 'bad' });
  }

  // --- rays
  _actorAt(a, back) { const h = a.hist; if (!back || !h || !h.length) return a; const t = this.sim.time - back; for (let i = h.length - 1; i > 0; i--) if (h[i - 1].t <= t) { const p = h[i - 1], q = h[i], k = clamp((t - p.t) / Math.max(1e-6, q.t - p.t), 0, 1); return { x: p.x + (q.x - p.x) * k, y: p.y + (q.y - p.y) * k, z: p.z + (q.z - p.z) * k, crouch: p.crouch }; } return h[0]; }
  /** nearest living actor on a ray, using where they were `back` seconds ago */
  firstActor(ox, oy, oz, dx, dy, dz, max, skip, back = 0) {
    let best = null; const hor = dx * dx + dz * dz;
    for (const a of this.sim.actors.values()) {
      if (a.id === skip || !a.alive) continue; const p = this._actorAt(a, back), rx = p.x - ox, rz = p.z - oz; if (rx * rx + rz * rz > (max + 1) * (max + 1)) continue;
      const t = hor > 1e-6 ? (rx * dx + rz * dz) / hor : 0; if (t < 0 || t > max) continue; const ex = rx - dx * t, ez = rz - dz * t, off = ex * ex + ez * ez; if (off > PLAYER_R * PLAYER_R * 1.2) continue;
      const y = oy + dy * t - p.y, top = p.crouch ? 1.25 : 1.78; if (y < 0 || y > top) continue; if (best && best.dist <= t) continue; best = { a, dist: t, head: y > top - 0.27 && off < 0.03 };
    }
    return best;
  }
  /** cars, trees and glass along a ray that world.raycast does not know about */
  _walk(ox, oy, oz, dx, dy, dz, max) {
    const w = this.sim.world, glass = [], step = 0.25; let node = w.nodeAt(ox, oz, oy - 1), cx = Math.floor(ox + HALF), cz = Math.floor(oz + HALF);
    for (let t = step; t < max; t += step) {
      const x = ox + dx * t, y = oy + dy * t, z = oz + dz * t, nx = Math.floor(x + HALF), nz = Math.floor(z + HALF); if (nx === cx && nz === cz) continue;
      const cross = d => { const n = node; if (n < 0) return; if (w.edge(n, d) === EDGE.WINDOW) glass.push([t, n, d]); }; const to = w._nodeAtAir(nx, nz, y); if (to === -2) return { dist: t, glass };
      if (nx !== cx) cross(nx > cx ? 1 : 3); else cross(nz > cz ? 2 : 0);
      if (to >= 0 && w.bOf[to] >= 0 && (node < 0 || w.bOf[node] !== w.bOf[to]) && !glass.some(g => g[0] === t)) { const d = nx > cx ? 3 : nx < cx ? 1 : nz > cz ? 0 : 2; if (w.edge(to, d) === EDGE.WINDOW) glass.push([t, to, d]); }
      node = to; cx = nx; cz = nz;
      if (to >= 0 && w.bOf[to] < 0 && (w.flags[to] & NF.BLOCKED)) {
        const car = this.sim.loot.carAt.get(to), g = y - w.heightAt(x, z); if (car !== undefined && g < 1.45) return { dist: t, car, glass };
        const tr = w.treeAt.get(to); if (tr !== undefined && g < 9) { const T = w.trees[tr], a = (T.x - ox) * dx + (T.z - oz) * dz, h = Math.hypot(dx, dz) || 1, off = Math.abs((T.x - ox) * dz - (T.z - oz) * dx) / h; if (off < 0.3 * T.s && a > 0) return { dist: t, tree: tr, glass }; }
        const s = this.sim.structs.cellOf.get(to); if (s && g < 1.3) return { dist: t, struct: s, glass };
      }
    }
    return { dist: max, glass };
  }
  _structAt(x, y, z, dx, dz) { // which structure stopped a bullet at this point
    const w = this.sim.world, n = w.nodeAt(x - dx * .1, z - dz * .1, y - .5), d = Math.abs(dx) > Math.abs(dz) ? (dx > 0 ? 1 : 3) : dz > 0 ? 2 : 0;
    for (const q of [d, 0, 1, 2, 3]) if (w.edge(n, q) === EDGE.STRUCT) return this.sim.structs.edgeOf.get(this.sim.ekey(n, q)); return null;
  }

  /** Fire a weapon from a point along a unit vector. spread in radians. `deep` (Unreal) lets a round go on through thin cover and bodies. */
  shoot(a, id, sup, o, d, { spread, seed = 0, back = 0, scale = 1, deep = false } = {}) {
    const W = ITEMS[id], sim = this.sim, rng = new RNG(hash32(seed | 0, a.id, 77)), hits = []; this.stats.shots++; let first = null, mark = null; const sp = spread ?? W.spread;
    for (let k = 0; k < (W.pellets || 1); k++) {
      const yaw = Math.atan2(d[0], d[2]) + (rng.next() + rng.next() - 1) * sp, pit = Math.asin(clamp(d[1], -1, 1)) + (rng.next() + rng.next() - 1) * sp, c = Math.cos(pit), dx = Math.sin(yaw) * c, dy = Math.sin(pit), dz = Math.cos(yaw) * c;
      let from = o, gone = 0, power = deep ? POWER[id] || 0 : 0, bodies = deep ? THROUGH[id] || 0 : 0, keep = 1; const struck = new Set();
      for (let leg = 0; leg < 6; leg++) {
        const left = W.range - gone; if (left < .1) break;
        let dist = left * sim.world.raycast(from[0], from[1], from[2], from[0] + dx * left, from[1] + dy * left, from[2] + dz * left), what = dist < left * .999 ? 'wall' : 'none';
        const ob = this._walk(from[0], from[1], from[2], dx, dy, dz, dist); const solid = ob.dist < dist; if (solid) { dist = ob.dist; what = 'wall'; }
        let z = sim.horde.hitscan(from[0], from[1], from[2], dx, dy, dz, dist, back), ac = this.firstActor(from[0], from[1], from[2], dx, dy, dz, z ? z.dist : dist, a.id, back);
        let beast = sim.wild.ray(from[0], from[1], from[2], dx, dy, dz, ac ? ac.dist : z ? z.dist : dist);
        // a round that went through someone must not find them again on its way out
        const again = beast ? struck.has(beast.a) : ac ? struck.has(ac.a) : z ? struck.has(z.id) : false;
        if (again) { const step = (beast || ac || z).dist + .35; from = [from[0] + dx * step, from[1] + dy * step, from[2] + dz * step]; gone += step; continue; }
        const end = beast ? beast.dist : ac ? ac.dist : z ? z.dist : dist; if (beast || ac) what = 'actor'; else if (z) what = 'zombie';
        const hx = from[0] + dx * end, hy = from[1] + dy * end, hz = from[2] + dz * end, far = gone + end, dmg = W.dmg * scale * keep * (1 - 0.5 * clamp((far / W.range - 0.5) * 2, 0, 1));
        for (const [t, n, q] of ob.glass) if (t <= end) sim.loot.breakGlass(n, q, a.id);
        const spot = v3(hx, hy, hz);
        if (beast) { struck.add(beast.a); sim.wild.hurt(beast.a, dmg * (beast.head ? 3 : 1), a.id); this._blood(hx, hy, hz, dx, dz, beast.head); mark = this._marked(mark, deep, beast.head, !beast.a.alive, beast.head ? 'head' : 'body', spot); }
        else if (ac) { struck.add(ac.a); const zone = zoneOf(ac.head, hy - ac.a.y); this.hurt(ac.a, dmg * (ac.head ? 2.2 : deep && zone === 'legs' ? .75 : 1), { by: a.id, kind: 'bullet', dx, dz, head: ac.head }); this._blood(hx, hy, hz, dx, dz, ac.head); mark = this._marked(mark, deep, ac.head, !ac.a.alive, zone, spot); }
        else if (z) { struck.add(z.id); const zone = zoneOf(z.head, hy - sim.horde.y[z.id]), legs = deep && zone === 'legs'; const r = sim.horde.damage(z.id, z.head ? dmg * 4 : legs ? dmg * .75 : dmg, { from: a.id, head: !!z.head, part: z.part, knock: legs ? 1 : W.pellets ? 0.4 : 0, dirX: dx, dirZ: dz }); this._blood(hx, hy, hz, dx, dz, z.head, z.part); if (r && r.killed) this.killedZombie(a, hx, hz); mark = this._marked(mark, deep, z.head, r?.killed, zone, spot); }
        else if (ob.car !== undefined) sim.loot.alarm(ob.car, a.id); else if (what === 'wall') { const s = ob.struct || this._structAt(hx, hy, hz, dx, dz); if (s) sim.structs.damage(s, dmg * 0.18, a.id); }
        if (id === 'bow' && what !== 'none' && rng.chance(.6)) sim.loot.drop('arrow', 1, null, hx - dx * .4, hy, hz - dz * .4);
        hits.push(spot); if (!first || what === 'actor' || what === 'zombie') first = { hit: spot, what };
        // does it go on?
        let on = 0;
        if (beast || ac || z) { if (bodies-- > 0) { on = .3; keep *= THROUGH_BODY; } }
        else if (what === 'wall' && !solid && power > 0) { const cost = coverCost(sim, hx, hy, hz, dx, dy, dz); if (cost !== null && cost <= power) { power -= cost; on = .15; keep *= 1 - .25 * cost; } }
        if (!on) break;
        from = [hx + dx * on, hy + dy * on, hz + dz * on]; gone = far + on;
      }
    }
    if (!first) first = { hit: v3(o[0] + d[0] * W.range, o[1] + d[1] * W.range, o[2] + d[2] * W.range), what: 'none' };
    if (mark) this._mark(a, mark); this.anim(a, ANIM.FIRE, 0.15); const m = { t: 'shot', id: a.id, o: v3(...o), d: d.map(q => +q.toFixed(4)), hit: first.hit, what: first.what, item: id, sup: !!sup }; if (hits.length > 1) m.hits = hits;
    sim.out.near(o[0], o[2], 450, m); sim.noise(o[0], o[1], o[2], sup && W.suppressible ? W.noise + '_suppressed' : W.noise, { by: a.id, node: a.node }); a.lastShot = sim.time; return first;
  }
  _marked(mark, deep, head, kill, zone, spot) {
    const m = { head: !!(mark?.head || head), kill: !!(mark?.kill || kill) };
    if (deep) { const better = !mark?.zone || head; m.zone = better ? zone : mark.zone; m.p = better ? spot : mark.p; }
    return m;
  }
  /** tell a player their shot or blow landed: the client draws a hit marker */
<<<<<<< HEAD
  _mark(a, m) { if (a.kind === 'player') this.sim.out.to(a.id, { t: 'hitmark', head: !!m.head, kill: !!m.kill, melee: !!m.melee }); }
  _blood(x, y, z, dx, dz, head, part) { this.sim.out.near(x, z, 90, { t: 'blood', x: +x.toFixed(2), y: +y.toFixed(2), z: +z.toFixed(2), dx: +dx.toFixed(2), dz: +dz.toFixed(2), head: !!head, part }); }
=======
  _mark(a, m) { if (a.kind === 'player') this.sim.out.to(a.id, { t: 'hitmark', head: !!m.head, kill: !!m.kill, melee: !!m.melee, ...(m.zone && { zone: m.zone, p: m.p }) }); }
  _blood(x, y, z, dx, dz, head) { this.sim.out.near(x, z, 90, { t: 'blood', x: +x.toFixed(2), y: +y.toFixed(2), z: +z.toFixed(2), dx: +dx.toFixed(2), dz: +dz.toFixed(2), head: !!head }); }
>>>>>>> origin/claude/z1-unreal-next
  killedZombie(a, x, z) { a.kills = (a.kills || 0) + 1; this.sim.society.zombieKilled(a, x, z); }

  // --- player requests: return an error text, or null
  fire(p, m) {
    const it = held(p), W = it && ITEMS[it[0]], now = this.sim.clock(); if (!W || W.kind !== 'weapon') return 'Nothing to fire';
    if (p.reload) { if (W.mag > 1 && it[2]?.mag > 0 && (W.id === 'shotgun' || p.reload.shells)) p.reload = null; else return null; } const gap = 60 / W.rpm;
    if (now < (p.nextFire || 0) - Math.min(0.045, gap * 0.4)) { p.early = (p.early || 0) + 1; return null; } if (p.busy) return null; const meta = it[2] || (it[2] = { mag: 0 }); if (condOf(meta) <= 0) return `Your ${W.name} is jammed. Mend it with a repair kit`;
    if (!(meta.mag > 0)) { this.reload(p, m.v >= 2); return null; } const len = Math.hypot(...m.d); if (len < 1e-3) return 'Bad direction'; const d = m.d.map(q => q / len);
    let o = m.o; const ey = eyeY(p); if (Math.hypot(o[0] - p.x, o[1] - ey, o[2] - p.z) > 1.3 || !this.sim.sees(p.x, ey, p.z, o[0], o[1], o[2])) o = [p.x, ey, p.z];
    p.nextFire = Math.max(now, p.nextFire || 0) + gap; meta.mag--; p.invDirty = true; p.yaw = Math.atan2(d[0], d[2]);
    const spread = W.spread * (p.aim ? 0.6 : 1.9) * (p.speed > 1 ? 1.7 : 1) * (p.crouch ? 0.8 : 1) * (p.stamina < 15 ? 1.4 : 1); this.shoot(p, it[0], meta.sup, o, d, { spread, seed: m.seed || 0, back: REWIND, deep: m.v >= 2 }); this.wear(p, it); return null;
  }
  /** `shells` (Unreal): the rifle and the shotgun take one round at a time, and a shot stops the reload */
  reload(a, shells = false) {
    const it = held(a), W = it && ITEMS[it[0]]; if (!W || W.kind !== 'weapon' || a.reload || a.busy) return null; const meta = it[2] || (it[2] = { mag: 0 }); if (meta.mag >= magOf(W.id, meta)) return null;
    if (!Inv.count(a.inv, W.ammo)) return 'No ammunition'; const one = shells && SHELLS[W.id], time = one ? one.start + one.each : W.reload; a.reload = { until: this.sim.time + time, it, shells: !!one }; this.anim(a, ANIM.RELOAD, time); return null;
  }
  _finishReload(a) {
    const { it, shells, until } = a.reload; a.reload = null; if (held(a) !== it) return; const W = ITEMS[it[0]], k = Math.min(magOf(W.id, it[2]) - it[2].mag, Inv.count(a.inv, W.ammo), shells ? 1 : Infinity); if (k > 0 && Inv.take(a.inv, W.ammo, k)) it[2].mag += k; a.invDirty = true;
    if (shells && k > 0 && it[2].mag < magOf(W.id, it[2]) && Inv.count(a.inv, W.ammo)) { const each = SHELLS[W.id].each; a.reload = { until: until + each, it, shells }; this.anim(a, ANIM.RELOAD, each); }
  }

  /** swing whatever is in hand; used by players and NPCs */
  melee(a, yaw, pitch = 0, bonus = 1, tired = false) {
    const it = held(a), W = it && ITEMS[it[0]].kind === 'melee' ? ITEMS[it[0]] : FISTS, now = this.sim.clock(), sim = this.sim; if (now < (a.nextSwing || 0) - 0.03 || a.busy) return null; if (a.kind === 'player' && !tired && a.stamina < W.stamina * .5) return 'Too tired';
    const arms = tired ? weary(a.stamina) : null; if (arms) bonus *= arms.power; // tired arms swing slower and softer (Unreal), they do not refuse
    a.nextSwing = now + W.rate * (arms ? arms.slow : 1); if (a.kind === 'player') { a.stamina = Math.max(0, a.stamina - W.stamina); bonus *= bladeScale(it); } a.yaw = yaw; this.anim(a, ANIM.MELEE, Math.min(.7, W.rate)); sim.out.near(a.x, a.z, 90, { t: 'swing', id: a.id });
    const h = sim.horde, ey = eyeY(a) - .2, list = [], reach = W.reach + .35, cone = W.arc / 2 + .15, back = a.kind === 'player' ? REWIND : 0; // a player swung at what their screen showed, a moment ago
    h.queryRadius(a.x, a.z, reach + (back ? .8 : 0), i => { if (h.state[i] === ZS.DEAD || Math.abs(h.y[i] - a.y) > 1.6) return; const X = h.x[i] - (h.mx?.[i] || 0) * back, Z = h.z[i] - (h.mz?.[i] || 0) * back, d = hyp(X, Z, a.x, a.z), dir = Math.atan2(X - a.x, Z - a.z); if (d > reach || (d > .5 && Math.abs(angDiff(dir, yaw)) > cone)) return; if (sim.sees(a.x, ey, a.z, h.x[i], h.y[i] + 1.1, h.z[i])) list.push({ d, i, dir }); });
    for (const b of sim.actors.values()) { if (b === a || !b.alive || Math.abs(b.y - a.y) > 1.6 || (a.kind === 'npc' && !sim.people.hostile(a, b))) continue; const q = this._actorAt(b, back), d = hyp(q.x, q.z, a.x, a.z), dir = Math.atan2(q.x - a.x, q.z - a.z); if (d < reach && Math.abs(angDiff(dir, yaw)) < cone && sim.sees(a.x, ey, a.z, b.x, b.y + 1.1, b.z)) list.push({ d, b, dir }); }
    if (a.kind === 'player') list.push(...sim.wild.reach(a, reach, yaw, cone));
    list.sort((p, q) => p.d - q.d); const max = W.arc >= 1 ? 3 : 1; let loud = 'melee';
    list.slice(0, max).forEach((e, k) => {
      const dx = Math.sin(e.dir), dz = Math.cos(e.dir), dmg = W.dmg * bonus * (k ? .6 : 1);
      if (e.w) { sim.wild.hurt(e.w, dmg, a.id); if (k === 0) this._mark(a, { kill: !e.w.alive, melee: true }); return this._blood(e.w.x, e.w.y + e.w.S.h * .6, e.w.z, dx, dz, false); }
      if (e.b) { this.hurt(e.b, dmg * .8, { by: a.id, kind: 'melee', dx, dz }); if (k === 0) this._mark(a, { kill: !e.b.alive, melee: true }); return this._blood(e.b.x, e.b.y + 1.2, e.b.z, dx, dz, false); }
      const i = e.i, st = h.state[i], back = Math.abs(angDiff(h.yaw[i], e.dir)) < 1.2, stealth = W.stealthKill && k === 0 && (st === ZS.DORMANT || (st === ZS.WANDER && back)); if (stealth) { loud = 'sneak'; this.stats.stealth++; }
      // a player's blow finds the head when they aim at it; NPCs keep their luck
      const aimed = a.kind === 'player' ? Math.abs(pitch - Math.atan2(h.y[i] + (h.type[i] === ZT.CRAWLER ? .35 : 1.55) - eyeY(a), Math.max(.35, e.d))) < .24 : pitch > -.25 && sim.rng.chance(.3);
      const head = k === 0 && aimed, low = !head && a.kind === 'player' && Math.abs(pitch - Math.atan2(h.y[i] + .45 - eyeY(a), Math.max(.35, e.d))) < .22, part = stealth || head ? 'head' : low ? 'legs' : 'body'; // swinging low takes their legs
      const r = h.damage(i, stealth ? 1e4 : head ? dmg * 1.8 : dmg, { from: a.id, head: stealth || head, part, knock: W.knock ? 1 : 0, dirX: dx, dirZ: dz }); this._blood(h.x[i], h.y[i] + (low ? .5 : 1.3), h.z[i], dx, dz, stealth || head, part); if (r && r.killed) this.killedZombie(a, h.x[i], h.z[i]); if (k === 0) this._mark(a, { head: stealth || head, kill: !!r?.killed, melee: true });
    });
    if (list.length && W !== FISTS) this.wear(a, it); if (!list.length && this._hitWorld(a, W, yaw)) { if (W !== FISTS) this.wear(a, it); return null; } if (W.id !== 'knife') sim.noise(a.x, a.y + 1, a.z, loud, { by: a.id, node: a.node, quiet: loud === 'sneak' }); return null;
  }
  shove(p, yaw) { return shove(this, p, yaw); }
  _hitWorld(a, W, yaw) {
    const w = this.sim.world, sx = Math.sin(yaw), sz = Math.cos(yaw), L = this.sim.loot; let node = a.node, cx = w.cellX(node), cz = w.cellZ(node);
    for (let t = .1; t <= Math.min(1.7, W.reach); t += .1) {
      const nx = Math.floor(a.x + sx * t + HALF), nz = Math.floor(a.z + sz * t + HALF); if (nx === cx && nz === cz) continue; const d = nx > cx ? 1 : nx < cx ? 3 : nz > cz ? 2 : 0, k = w.edge(node, d), s = this.sim.structs.edgeOf.get(this.sim.ekey(node, d));
      if (s && this.sim.structs.complete(s) && !s.open) { if (this.sim.structs.friendly(a, s)) return false; this.sim.structs.damage(s, W.dmg * .35, a.id); this.sim.edgeNoise(node, d, 'door_bash', a.id); return true; }
      if (k === EDGE.WINDOW) return L.breakGlass(node, d, a.id); if (k === EDGE.DOOR) return L.bashDoor(node, d, W.dmg * (W.pry ? 3 : 1), a.id); if (k !== EDGE.OPEN && k !== EDGE.DOORWAY && k !== EDGE.DOOR_OPEN && k !== EDGE.WINDOW_BROKEN) return false;
      const m = w.neighbor(node, d); if (m < 0) return false; const tr = w.treeAt.get(m); if (tr !== undefined && W.chop) { L.chop(a, tr, W.dmg); return true; } const car = L.carAt.get(m); if (car !== undefined) return L.alarm(car, a.id);
      const c = this.sim.structs.cellOf.get(m); if (c && this.sim.structs.complete(c) && !this.sim.structs.friendly(a, c)) { this.sim.structs.damage(c, W.dmg * .5, a.id); this.sim.noise(a.x, a.y + 1, a.z, 'door_bash', { by: a.id, node: a.node }); return true; } if (w.flags[m] & NF.BLOCKED) return false; node = m; cx += DX[d]; cz += DZ[d];
    }
    return false;
  }
  throwItem(p, m) {
    const it = held(p), def = it && ITEMS[it[0]]; if (!def || def.kind !== 'throw') return 'Nothing to throw'; const now = this.sim.clock(); if (now < (p.nextThrow || 0) || p.busy) return null; const len = Math.hypot(...m.d); if (len < 1e-3) return 'Bad direction';
    if (!Inv.takeAt(p.inv, p.slot, 1)) return 'Nothing to throw'; p.nextThrow = now + 0.8; p.invDirty = true; const d = m.d.map(q => q / len), sp = 15, y = eyeY(p); const v = [d[0] * sp, d[1] * sp + 2.5, d[2] * sp];
    this.proj.push({ item: def.id, x: p.x, y, z: p.z, v, fuse: def.fuse, by: p.id, still: false, ring: 0, next: 0 }); this.anim(p, ANIM.USE, .4); this.sim.out.near(p.x, p.z, 200, { t: 'throw', id: p.id, item: def.id, o: v3(p.x, y, p.z), v: v3(...v), fuse: def.fuse }); return null;
  }
  _proj(q, dt) {
    const w = this.sim.world, def = ITEMS[q.item];
    if (!q.still) {
      q.v[1] -= 9.81 * dt; const nx = q.x + q.v[0] * dt, ny = q.y + q.v[1] * dt, nz = q.z + q.v[2] * dt, t = w.raycast(q.x, q.y, q.z, nx, ny, nz);
      if (t < .999) { // bounce: straight down first, then sideways
        const n = w.nodeAt(q.x, q.z, q.y), fl = w.nodeY(n, q.x, q.z); if (def.id === 'molotov') { this.ignite(q.x, q.y, q.z, def, q.by); return false; }
        if (q.y + q.v[1] * dt <= fl + .1) { q.y = fl + .05; q.v = [q.v[0] * .45, Math.abs(q.v[1]) * .3, q.v[2] * .45]; if (Math.hypot(...q.v) < 1.2) { q.still = true; q.y = fl; } } else { q.v[0] *= -.35; q.v[2] *= -.35; }
      } else { q.x = nx; q.y = ny; q.z = nz; const n = w.nodeAt(q.x, q.z, q.y), fl = w.nodeY(n, q.x, q.z); if (q.y < fl) { if (def.id === 'molotov') { this.ignite(q.x, fl, q.z, def, q.by); return false; } q.y = fl + .02; q.v = [q.v[0] * .45, Math.abs(q.v[1]) * .3, q.v[2] * .45]; if (Math.hypot(...q.v) < 1.2) q.still = true; } }
      if (def.id === 'molotov' && this.firstActor(q.x, q.y, q.z, 0, -1, 0, .1, q.by)) { this.ignite(q.x, q.y, q.z, def, q.by); return false; }
    }
    if ((q.fuse -= dt) > 0) return true; if (def.id === 'grenade') { this.explode(q.x, q.y, q.z, def.radius, def.dmg, q.by); return false; } if (def.id === 'molotov') return q.fuse > -8;
    q.ring += dt; if (this.sim.time >= q.next) { q.next = this.sim.time + 1.5; this.sim.noise(q.x, q.y + .2, q.z, 'noisemaker', { by: q.by }); } return q.ring < def.lasts;
  }
  ignite(x, y, z, def, by) { this.sim.noise(x, y, z, 'glass', { by }); this.fires.push({ x, y, z, r: def.radius, until: this.sim.time + def.burn, by, next: 0 }); this.sim.horde.igniteArea(x, y, z, def.radius, def.burn); this.sim.out.near(x, z, 260, { t: 'fire', x, y, z, r: def.radius, s: def.burn }); }
  explode(x, y, z, r, dmg, by) {
    const sim = this.sim, w = sim.world; sim.out.near(x, z, 600, { t: 'boom', x, y, z, r }); sim.horde.explode(x, y + .3, z, r, dmg);
    for (const a of [...sim.actors.values()]) { const d = Math.hypot(a.x - x, a.y - y, a.z - z); if (a.alive && d < r && sim.sees(x, y + .5, z, a.x, a.y + 1, a.z)) this.hurt(a, dmg * (1 - d / r), { by, kind: 'blast', dx: (a.x - x) / (d || 1), dz: (a.z - z) / (d || 1) }); }
    for (const s of [...sim.structs.all.values()]) { const c = sim.structs.pos(s), d = Math.hypot(c.x - x, c.z - z); if (d < r && Math.abs(s.y - y) < 4) sim.structs.damage(s, dmg * 2 * (1 - d / r), by); }
    sim.timber.blast(x, y, z, r, dmg * 2, by); for (const b of [...sim.wild.beasts.values()]) { const d = hyp(b.x, b.z, x, z); if (d < r) sim.wild.hurt(b, dmg * (1 - d / r), by); }
    const n = w.nodeAt(x, z, y), seen = new Set([n]), q = [n]; for (let i = 0; i < q.length && i < 400; i++) for (let d = 0; d < 4; d++) { if (w.edge(q[i], d) === EDGE.WINDOW) sim.loot.breakGlass(q[i], d, by); const m = w.neighbor(q[i], d); if (m >= 0 && !seen.has(m) && w.edge(q[i], d) !== EDGE.WALL && hyp(w.worldX(m), w.worldZ(m), x, z) < r) { seen.add(m); q.push(m); } }
    sim.noise(x, y, z, 'explosion', { by });
  }

  // --- damage and death
  bite({ zombie, actorId, dmg }) {
    if (actorId >= PREY0) return this.sim.wild.bitten(actorId, dmg, zombie); // a wounded animal
    if (this.sim.timber.bite({ zombie, actorId, dmg })) return; // it hit the log in between, or the post you stand on
    const a = this.sim.actors.get(actorId), h = this.sim.horde; if (!a || !a.alive || a.perch) return; const dx = a.x - h.x[zombie], dz = a.z - h.z[zombie], l = Math.hypot(dx, dz) || 1;
    this.hurt(a, dmg, { kind: 'bite', dx: dx / l, dz: dz / l }); if (a.alive && a.kind === 'player' && a.blockedAt !== this.sim.time && !a.infection && this.sim.rng.chance(.12)) { a.infection = 3; this.sim.out.to(a.id, { t: 'toast', text: 'The bite burns. You need antibiotics', tone: 'bad' }); }
  }
  hurt(a, dmg, { by = 0, kind = 'other', dx = 0, dz = 0 } = {}) {
    if (!a.alive || !(dmg > 0)) return; const src = by && by !== a.id ? this.sim.actors.get(by) : null; if (a.kind === 'npc') { if (src && src.kind === 'npc' && !this.sim.people.hostile(src, a) && ((src.faction === a.faction && a.faction !== 'survivors') || (src.boss && src.boss === a.boss))) return; dmg *= src ? .85 : kind === 'bite' ? (a.faction === 'dogs' ? .28 : .45) : 1; } if (a.kind === 'player' && src?.kind === 'player' && this.sim.events?.blocks(src, a)) return; // a radio ceasefire holds
    let guarded = false; if (a.kind === 'player' && (kind === 'melee' || kind === 'bite' || kind === 'beast')) { const left = blocked(this.sim, a, dmg, dx, dz); guarded = left < dmg; dmg = left; }
    a.hp -= dmg; a.lastHurt = this.sim.time; if (!INNER.has(kind)) a.busy = null; a.lastBy = by; a.lastKind = kind;
    if (a.kind === 'player') { this.sim.out.to(a.id, { t: 'hurt', dmg: Math.round(dmg), dx: +dx.toFixed(2), dz: +dz.toFixed(2), by }); const ch = { bullet: .5, bite: .28, melee: .3, beast: .35, blast: .4, spikes: .5 }[kind] || 0; if (!guarded && this.sim.rng.chance(ch)) a.bleed = Math.min(3, a.bleed + 1); }
    if (src) this.sim.society.assaulted(src, a, dmg, a.hp <= 0); if (a.kind === 'npc') this.sim.people.onHurt(a, src, kind); if (a.hp <= 0) this.kill(a, { by, kind });
  }
  kill(a, { by = 0, kind = 'other' } = {}) {
    if (!a.alive) return; a.alive = false; a.hp = 0; const killer = by && by !== a.id ? this.sim.actors.get(by) : null; this.sim.noise(a.x, a.y, a.z, 'body_fall', { node: a.node });
    if (killer) killer.murders = (killer.murders || 0) + 1; this.sim.actors.delete(a.id); this.sim.loot.corpse(a); this.sim.out.all({ t: 'actorGone', id: a.id, dead: true });
    if (killer) this.sim.society.killed(killer, a); if (a.kind === 'player') this.sim.players.died(a, killer, kind); else this.sim.people.died(a, killer, kind);
  }
  tick(dt) {
    const t = this.sim.time; for (const a of this.sim.actors.values()) { const h = a.hist || (a.hist = []); h.push({ t, x: a.x, y: a.y, z: a.z, crouch: a.crouch }); if (h.length > 8) h.shift(); if (a.reload && t >= a.reload.until) this._finishReload(a); }
    this.proj = this.proj.filter(q => this._proj(q, dt));
    for (const f of this.fires) if (t >= f.next) { f.next = t + .5; this.sim.timber.blast(f.x, f.y, f.z, f.r, 9, f.by); for (const a of [...this.sim.actors.values()]) if (a.alive && Math.abs(a.y - f.y) < 2 && hyp(a.x, a.z, f.x, f.z) < f.r) this.hurt(a, 6, { by: f.by, kind: 'fire' }); for (const s of [...this.sim.structs.all.values()]) { const c = this.sim.structs.pos(s); if (hyp(c.x, c.z, f.x, f.z) < f.r && Math.abs(s.y - f.y) < 3) this.sim.structs.damage(s, 6, f.by); } }
    this.fires = this.fires.filter(f => t < f.until);
  }
}
