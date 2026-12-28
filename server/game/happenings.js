// Small things that go on in the world whether or not anyone is looking, and the traces of what went on before.
//   scenes     camps, graves, a last stand, spilled luggage: places with something to read and, once, something to find.
//              Worked out from the map and the seed, so they are the same every time and need no saving but "searched".
//   party      two or three survivors walking somewhere along the roads. They pass, fight, die or arrive, and are gone.
//   feast      the dead crowd round someone who did not make it. What that person carried is still on them.
//   ambush     the dead find a party that is close enough for you to hear the shots.
// Nothing here creates a zombie: a feast and an ambush only call the ones that are already near.
import { HALF, N, ZS } from '../../shared/constants.js';
import { SCENES, SCENE_KINDS, SEARCH_S, TRACE } from '../../shared/wildlife.js';
import { ITEMS } from '../../shared/items.js';
import { zoneAt, roll } from '../../shared/loot.js';
import { ANIM } from '../../shared/protocol.js';
import { RNG, hash32 } from '../../shared/rng.js';
import * as Inv from './inv.js';
import { hyp, log } from './util.js';
import { WALK, JOG } from './npcmove.js';

/** [first after someone is online, then every], seconds */
export const PACE = { party: [[150, 260], [300, 540]], feast: [[200, 330], [330, 600]], ambush: [[60, 150], [90, 200]] };
const RETRY = 40, PARTY_LIFE = 1000, PARTY_GONE = 240, SCENES_PER_KM2 = 17, APART = 70, FEAST_CALL = 6, FEAST_S = 300;

export class Happenings {
  constructor(sim) {
    this.sim = sim; this.rng = new RNG(hash32(sim.seed, 8221)); this.scenes = []; this.searched = new Set(); this.parties = new Map(); this.feasts = []; this.next = {}; this.acc = 0; this.nextParty = 1; this.done = {};
    this._place();
  }

  // --- what happened before ----------------------------------------------------------------------------
  _place() {
    const w = this.sim.world, r = new RNG(hash32(this.sim.seed, 8222)), want = Math.round((N / 1000) ** 2 * SCENES_PER_KM2), W = this.sim.wild, notes = {}, C = {};
    const flat = (x, z) => { let lo = 1e9, hi = -1e9; for (const [a, b] of [[0, 0], [3, 0], [-3, 0], [0, 3], [0, -3]]) { const n = w.groundCell(x + a, z + b); if (!W._open(n)) return false; const h = w.heightAt(x + a, z + b); lo = Math.min(lo, h); hi = Math.max(hi, h); } return hi - lo < 1.3; };
    const roads = this.sim.nav.pts;
    const find = where => { // a candidate spot for a kind of place, or null
      if (where === 'car') { if (!w.cars.length) return null; const c = r.pick(w.cars), s = r.chance(.5) ? 1 : -1, x = c.x - Math.sin(c.rot) * 4.2 * s, z = c.z - Math.cos(c.rot) * 4.2 * s; return { x, z, yaw: c.rot }; }
      if (where === 'road' || where === 'street') { const p = r.pick(roads), a = r.range(0, 6.283), d = where === 'road' ? r.range(6, 13) : r.range(3, 9), x = p.x + Math.sin(a) * d, z = p.z + Math.cos(a) * d, s = w.surface[w.groundCell(x, z)]; return where === 'street' ? (s === 4 ? { x, z, yaw: a } : null) : s === 1 || s === 4 ? null : { x, z, yaw: a }; }
      const x = r.range(-HALF + 70, HALF - 70), z = r.range(-HALF + 70, HALF - 70); return w.surface[w.groundCell(x, z)] ? null : { x, z, yaw: r.range(0, 6.283) };
    };
    for (let i = 0; i < want; i++) {
      const kind = SCENE_KINDS[i % SCENE_KINDS.length], S = SCENES[kind]; let P = null;
      for (let k = 0; k < 60 && !P; k++) { const q = find(S.where); if (q && Math.max(Math.abs(q.x), Math.abs(q.z)) < HALF - 40 && flat(q.x, q.z) && !W._lived(q.x, q.z, 25) && this.scenes.every(s => hyp(s.x, s.z, q.x, q.z) > APART)) P = q; } if (!P) continue;
      const bag = notes[kind] ||= S.notes.map((_, j) => j).sort(() => r.next() - .5); C[kind] = (C[kind] || 0) + 1; const note = bag[(C[kind] - 1) % bag.length], y = w.heightAt(P.x, P.z);
      const T = W.mark(TRACE.SCENE, P.x, y, P.z, { k: kind, yaw: P.yaw, note, no: this.scenes.length, left: S.loot ? 1 : 0, crows: kind === 'stand' && r.chance(.5) }); this.scenes.push(T);
    }
  }
  /** read what there is to read; the first to look also finds what is left */
  search(p, T) {
    const S = SCENES[T.k], sim = this.sim; sim.combat.anim(p, ANIM.USE, SEARCH_S); sim.noise(p.x, p.y, p.z, 'loot', { by: p.id, node: p.node }); sim.out.to(p.id, { t: 'wildwork', id: T.id, s: SEARCH_S });
    p.busy = { until: sim.time + SEARCH_S, done: () => {
      sim.out.to(p.id, { t: 'scene', id: T.id, title: S.name, text: S.notes[T.note] }); if (!T.left) return null; T.left = 0; T.ver++; this.searched.add(T.no); const r = this.rng, zone = zoneAt(T.x + HALF, T.z + HALF);
      for (let k = r.int(...S.finds); k > 0; k--) { const f = roll(r, S.loot, zone); if (!f) continue; const left = Inv.add(p.inv, f.item, f.n, f.meta); if (left) sim.loot.drop(f.item, left, f.meta, p.x, p.y, p.z, p.node); sim.out.to(p.id, { t: 'toast', text: `Found ${f.n} ${ITEMS[f.item].name}`, tone: 'good' }); } p.invDirty = true; return null; } }; return null;
  }

  // --- the director --------------------------------------------------------------------------------------
  tick(dt) {
    const sim = this.sim, t = sim.time; if ((this.acc += dt) < 1) return; this.acc = 0; this._parties(t); this._feasts(t); const ps = [...sim.players.online()]; if (!ps.length || !sim.people.npcs.size) return; // a world without people has none to send out
    for (const k of Object.keys(PACE)) { if (this.next[k] === undefined) { this.next[k] = t + this.rng.range(...PACE[k][0]); continue; } if (t < this.next[k]) continue; const ok = this['_' + k](ps, t); this.next[k] = t + (ok ? this.rng.range(...PACE[k][1]) : RETRY); if (ok) { this.done[k] = (this.done[k] || 0) + 1; log('happen', `${k} near ${ps[0].name}`); } }
  }
  /** start one now; tests use it */
  start(kind, t = this.sim.time) { return this['_' + kind]([...this.sim.players.online()], t); }

  // --- survivors on the move ------------------------------------------------------------------------------
  _party(ps, t) {
    if (this.parties.size) return false; const sim = this.sim, r = this.rng, p = r.pick(ps), S = sim.society, far = q => ps.every(o => hyp(o.x, o.z, q.x, q.z) > 130), ok = q => !S.inHaven(q.x, q.z, 30) && !sim.wild._lived(q.x, q.z, 60);
    const from = sim.nav.pts.filter(q => { const d = hyp(q.x, q.z, p.x, p.z); return d > 170 && d < 330 && far(q) && ok(q); }); if (!from.length) return false; const A = r.pick(from), dx = p.x - A.x, dz = p.z - A.z, L = Math.hypot(dx, dz) || 1;
    let to = sim.nav.pts.filter(q => ((q.x - p.x) * dx + (q.z - p.z) * dz) / L > 150 && hyp(q.x, q.z, p.x, p.z) < 620 && ok(q)); if (!to.length) to = sim.nav.pts.filter(q => hyp(q.x, q.z, A.x, A.z) > 260 && hyp(q.x, q.z, p.x, p.z) < 420 && ok(q)); if (!to.length) return false; // past you if there is a past you, else somewhere near
    const B = r.pick(to), n = r.int(2, 3), id = this.nextParty++, ids = [], dispo = r.weighted([['friendly', 6], ['wary', 4]]);
    for (let k = 0; k < n; k++) {
      const who = sim.people.stranger(); if (!who) break; const gun = r.pick(['pistol', 'shotgun', 'rifle', 'bow']); const items = [[r.pick(['bat', 'machete', 'axe', 'crowbar']), 1], ['beans', r.int(1, 2)], ['water', 1], ['bandage', 1]]; if (k === 0 || r.chance(.6)) items.push([gun, 1], [ITEMS[gun].ammo, r.int(8, 18)]);
      const a = sim.people.add({ name: who[0], role: 'survivor', sex: who[1], faction: 'survivors', dispo, node: sim.nav.free(sim.world.groundCell(A.x + (k % 2) * 1.5, A.z + k * 1.2)), items }); a.party = id; ids.push(a.id);
    } if (!ids.length) return false;
    this.parties.set(id, { id, ids, x: B.x, z: B.z, node: B.node, until: t + PARTY_LIFE, seen: t + 120 }); return true;
  }
  /** called by npcai for someone who walks with a party: true while it has something for them to do */
  walkWith(a) {
    const P = this.parties.get(a.party), sim = this.sim, t = sim.time; if (!P) { a.party = 0; return false; } const lead = sim.actors.get(P.ids[0]);
    for (const p of sim.players.online()) { const d = hyp(p.x, p.z, a.x, a.z); if (d > 14 || !sim.people.sees(a, p, 14)) continue; if (!a.met[p.id]) { a.met[p.id] = t; if (a === lead) sim.people.say(a, p, a.dispo === 'wary' ? 'Keep walking. So will we.' : this.rng.pick(['Which way did you come from? Is it clear?', 'Keep your voice down. They are close.', 'We are not stopping. You should not either.', 'There were five of us this morning.']), a.dispo === 'wary' ? 'warn' : 'talk'); } if (d < 4 && t - a.met[p.id] < 9) { sim.people.halt(a); a.yaw = Math.atan2(p.x - a.x, p.z - a.z); return true; } }
    if (!lead) return true; if (a !== lead) { const k = P.ids.indexOf(a.id), d = hyp(a.x, a.z, lead.x, lead.z); if (d > 2.4 + k) sim.people.go(a, lead.x - Math.sin(lead.yaw) * (1 + k), lead.z - Math.cos(lead.yaw) * (1 + k), { near: 2, speed: d > 9 ? JOG : WALK * 1.1 }); else sim.people.halt(a); return true; }
    let back = 0; for (const id of P.ids) { const b = sim.actors.get(id); if (b) back = Math.max(back, hyp(b.x, b.z, a.x, a.z)); } if (back > 16) { sim.people.halt(a); return true; } // nobody is left behind
    sim.people.go(a, P.x, P.z, { node: P.node, near: 5 }); if (sim.people.arrived(a) || a.failed) { a.failed = false; const q = sim.people.elsewhere(a); if (q) { P.x = q.x; P.z = q.z; P.node = q.node; } } return true;
  }
  _parties(t) {
    const sim = this.sim; for (const P of [...this.parties.values()]) {
      P.ids = P.ids.filter(id => sim.actors.get(id)?.party === P.id); if (!P.ids.length) { this.parties.delete(P.id); continue; } const near = P.ids.some(id => { const a = sim.actors.get(id); return sim.playersNear(a.x, a.z, PARTY_GONE); }); if (near) P.seen = t; if (near && t < P.until + 600) continue;
      if (t > P.until || t - P.seen > 90) { for (const id of P.ids) { const a = sim.actors.get(id); sim.people.npcs.delete(id); sim.actors.delete(id); sim.out.all({ t: 'actorGone', id }); if (a) a.alive = false; } this.parties.delete(P.id); } // they walked on, out of everyone's sight
    }
  }
  /** the dead near a party that is near a player go for it: gunfire you can walk towards, or away from */
  _ambush(ps, t) {
    if (!this.sim.horde.lure) return false; for (const P of this.parties.values()) { const a = this.sim.actors.get(P.ids[0]); if (!a) continue; const d = Math.min(...ps.map(p => hyp(p.x, p.z, a.x, a.z))); if (d < 45 || d > 200) continue; return this.sim.horde.lure(a.x, a.z, { maxDist: 75, max: 6 }) > 0; } return false;
  }

  // --- the dead at a body ------------------------------------------------------------------------------------
  _feast(ps, t) {
    const sim = this.sim, h = sim.horde, r = this.rng; if (!h.lure || this.feasts.length > 1) return false; const p = r.pick(ps);
    const loose = []; h.queryRadius(p.x, p.z, 175, i => { if (h.state[i] === ZS.WANDER && hyp(h.x[i], h.z[i], p.x, p.z) > 75) loose.push(i); }); if (loose.length < 3) return false; const crowd = (x, z, R) => { let c = 0; h.queryRadius(x, z, R, i => { if (h.state[i] === ZS.WANDER) c++; }); return c; };
    const spots = Array.from({ length: 24 }, () => r.pick(loose)).map(i => ({ x: h.x[i] + r.range(-2, 2), z: h.z[i] + r.range(-2, 2) })).sort((a, b) => crowd(b.x, b.z, 16) - crowd(a.x, a.z, 16)); // where most of them already stand
    for (const q0 of spots) {
      const n = sim.world.groundCell(q0.x, q0.z), x = sim.world.worldX(n), z = sim.world.worldZ(n); if (!sim.wild._open(n) || sim.wild._lived(x, z) || ps.some(q => hyp(q.x, q.z, x, z) < 70) || crowd(x, z, 60) < 3) continue; const y = sim.world.nodeY(n, x, z), F = { x, z, until: t + FEAST_S, next: 0 };
      if (r.chance(.4)) F.body = sim.wild.carcass('deer', x, y, z, r.range(0, 6.28)).id; else {
        const who = sim.people.stranger() || ['Somebody', 'm'], inv = Inv.empty(12); for (const [item, m] of r.pick([[['beans', 2], ['bandage', 1], ['ammo_9mm', 9]], [['water', 1], ['cloth', 4], ['painkillers', 1]], [['ammo_12g', 5], ['jerky', 2], ['bandage', 2]], [['antibiotics', 1], ['water', 1]], [['nails', 25], ['scrap', 3], ['soda', 1]]])) Inv.add(inv, item, m);
        const c = sim.loot.corpse({ x, z, node: n, yaw: r.range(-3, 3), name: who[0], look: { body: who[1], outfit: r.int(0, 5), seed: r.int(0, 1e6) }, kind: 'npc', faction: 'survivors', inv }); F.corpse = c.id; for (let q = 0; q < 5; q++) sim.wild.bleedOn(x + r.range(-1.6, 1.6), y, z + r.range(-1.6, 1.6), r.range(.5, 1.3));
      } this.feasts.push(F); return true;
    } return false;
  }
  _feasts(t) {
    const h = this.sim.horde; this.feasts = this.feasts.filter(F => t < F.until && (F.corpse ? this.sim.loot.corpses.has(F.corpse) : this.sim.wild.traces.has(F.body)));
    for (const F of this.feasts) if (t >= F.next) { F.next = t + FEAST_CALL; h.keepAt?.(F.x, F.z, 14); let there = 0; h.queryRadius(F.x, F.z, 6, i => { if (h.state[i] !== ZS.DEAD) there++; }); if (there < 6) h.lure(F.x, F.z, { maxDist: 60, max: 6 - there }); if (there && F.corpse) this.sim.wild.cry('feeding', F.x, this.sim.world.heightAt(F.x, F.z) + .3, F.z); }
  }

  // --- saving --------------------------------------------------------------------------------------------------
  serialize() { return { rng: this.rng.s, scenes: this.scenes.length, searched: [...this.searched], next: this.next, nextParty: this.nextParty, parties: [...this.parties.values()] }; }
  restore(d) {
    this.rng.s = d.rng; this.next = d.next || {}; this.nextParty = d.nextParty || 1; if (d.scenes === this.scenes.length) for (const no of d.searched) { const T = this.scenes[no]; if (T) { T.left = 0; this.searched.add(no); } }
    for (const P of d.parties || []) { const ids = P.ids.filter(id => this.sim.people.npcs.has(id)); if (!ids.length) continue; for (const id of ids) this.sim.people.npcs.get(id).party = P.id; this.parties.set(P.id, { ...P, ids }); } // people are saved with everyone else; this puts the group back together
  }
}
