// Small things that go on in the world whether or not anyone is looking, and the traces of what went on before.
//   scenes     camps, graves, a last stand, spilled luggage: places with something to read and, once, something to find.
//              Worked out from the map and the seed, so they are the same every time and need no saving but "searched".
//   party      two or three survivors walking somewhere along the roads. They pass, fight, die or arrive, and are gone.
//   feast      the dead crowd round someone who did not make it. What that person carried is still on them.
//   ambush     the dead find a party that is close enough for you to hear the shots.
//   camp       somebody stops for the night and lights a fire you can see from far off. Sit down or walk round it.
//   hurt       a stranger who cannot get up. Tie the leg and they tell you what they have seen. Leave them and they die there.
//              One in four can get up perfectly well: there is no blood on the ground behind those.
//   quarrel    two people settle something with guns, near enough to hear (ties.js).
//   rush       deer come past you flat out, and what they are running from comes after them.
//   alarm      one of the dead walks into a parked car, and the car starts to scream.
// None of these is announced: you see it, hear it or walk past it. Nothing here creates a zombie: they only call the ones
// that are already near.
import { HALF, N, ZS } from '../../shared/constants.js';
import { SCENES, SCENE_KINDS, SEARCH_S, TRACE, BEAST } from '../../shared/wildlife.js';
import { HURT } from '../../shared/placelife.js';
import { ITEMS } from '../../shared/items.js';
import { zoneAt, roll } from '../../shared/loot.js';
import { ANIM } from '../../shared/protocol.js';
import { RNG, hash32 } from '../../shared/rng.js';
import * as Inv from './inv.js';
import { hyp, log } from './util.js';
import { WALK, JOG } from './npcmove.js';

/** [first after someone is online, then every], seconds */
export const PACE = { party: [[150, 260], [300, 540]], feast: [[200, 330], [330, 600]], ambush: [[60, 150], [90, 200]], camp: [[60, 200], [500, 900]], hurt: [[260, 480], [600, 1100]], rush: [[180, 380], [420, 800]], alarm: [[320, 600], [700, 1300]], quarrel: [[400, 800], [900, 1600]] };
const RETRY = 40, PARTY_LIFE = 1000, PARTY_GONE = 240, SCENES_PER_KM2 = 17, APART = 70, FEAST_CALL = 6, FEAST_S = 300, CAMP_SEEN = 420, BLUFF = .25, HURT_S = 600;

export class Happenings {
  constructor(sim) {
    this.sim = sim; this.rng = new RNG(hash32(sim.seed, 8221)); this.scenes = []; this.searched = new Set(); this.parties = new Map(); this.feasts = []; this.next = {}; this.acc = 0; this.nextParty = 1; this.done = {}; this.hurts = [];
    this._place();
  }

  // --- what happened before ----------------------------------------------------------------------------
  _place() {
    const w = this.sim.world, r = new RNG(hash32(this.sim.seed, 8222)), want = Math.round((N / 1000) ** 2 * SCENES_PER_KM2), W = this.sim.wild, notes = {}, C = {};
    const flat = (x, z) => this.flat(x, z);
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
  /** open, level ground a few metres across */
  flat(x, z) { const w = this.sim.world, W = this.sim.wild; let lo = 1e9, hi = -1e9; for (const [a, b] of [[0, 0], [3, 0], [-3, 0], [0, 3], [0, -3]]) { const n = w.groundCell(x + a, z + b); if (!W._open(n)) return false; const h = w.heightAt(x + a, z + b); lo = Math.min(lo, h); hi = Math.max(hi, h); } return hi - lo < 1.3; }
  /** read what there is to read; the first to look also finds what is left */
  search(p, T) {
    const sim = this.sim, W = sim.stories.words(T); sim.combat.anim(p, ANIM.USE, SEARCH_S); sim.noise(p.x, p.y, p.z, 'loot', { by: p.id, node: p.node }); sim.out.to(p.id, { t: 'wildwork', id: T.id, s: SEARCH_S });
    p.busy = { until: sim.time + SEARCH_S, done: () => {
      sim.out.to(p.id, { t: 'scene', id: T.id, title: W.title, text: W.text }); const had = T.left; sim.stories.searched(T); if (!had) return null; T.left = 0; T.ver++; this.searched.add(T.no); const r = this.rng, zone = zoneAt(T.x + HALF, T.z + HALF);
      for (let k = W.table ? r.int(...W.n) : 0; k > 0; k--) { const f = roll(r, W.table, zone); if (!f) continue; const left = Inv.add(p.inv, f.item, f.n, f.meta); if (left) sim.loot.drop(f.item, left, f.meta, p.x, p.y, p.z, p.node); sim.out.to(p.id, { t: 'toast', text: `Found ${f.n} ${ITEMS[f.item].name}`, tone: 'good' }); } p.invDirty = true; return null; } }; return null;
  }

  // --- the director --------------------------------------------------------------------------------------
  tick(dt) {
    const sim = this.sim, t = sim.time; if ((this.acc += dt) < 1) return; this.acc = 0; this._parties(t); this._feasts(t); this._hurts(t); const ps = [...sim.players.online()]; if (!ps.length || !sim.people.npcs.size) return; // a world without people has none to send out
    for (const k of Object.keys(PACE)) { if (this.next[k] === undefined) { this.next[k] = t + this.rng.range(...PACE[k][0]); continue; } if (t < this.next[k]) continue; const ok = this['_' + k](ps, t); this.next[k] = t + (ok ? this.rng.range(...PACE[k][1]) : RETRY); if (ok) { this.done[k] = (this.done[k] || 0) + 1; log('happen', `${k} near ${ps[0].name}`); } }
  }
  /** start one now; tests use it */
  start(kind, t = this.sim.time) { return this['_' + kind]([...this.sim.players.online()], t); }

  // --- survivors on the move ------------------------------------------------------------------------------
  _party(ps, t) {
    if ([...this.parties.values()].some(P => !P.camp)) return false; const sim = this.sim, r = this.rng, p = r.pick(ps), S = sim.society, far = q => ps.every(o => hyp(o.x, o.z, q.x, q.z) > 130), ok = q => !S.inHaven(q.x, q.z, 30) && !sim.wild._lived(q.x, q.z, 60);
    const from = sim.nav.pts.filter(q => { const d = hyp(q.x, q.z, p.x, p.z); return d > 170 && d < 330 && far(q) && ok(q); }); if (!from.length) return false; const A = r.pick(from), dx = p.x - A.x, dz = p.z - A.z, L = Math.hypot(dx, dz) || 1;
    let to = sim.nav.pts.filter(q => ((q.x - p.x) * dx + (q.z - p.z) * dz) / L > 150 && hyp(q.x, q.z, p.x, p.z) < 620 && ok(q)); if (!to.length) to = sim.nav.pts.filter(q => hyp(q.x, q.z, A.x, A.z) > 260 && hyp(q.x, q.z, p.x, p.z) < 420 && ok(q)); if (!to.length) return false; // past you if there is a past you, else somewhere near
    const B = r.pick(to); return !!this._group(A, B, r.int(2, 3), t + PARTY_LIFE);
  }
  /** people who travel together, at A, on their way to B */
  _group(A, B, n, until, more = {}) {
    const sim = this.sim, r = this.rng, t = sim.time, id = this.nextParty++, ids = [], dispo = r.weighted([['friendly', 6], ['wary', 4]]);
    for (let k = 0; k < n; k++) {
      const who = sim.people.stranger(); if (!who) break; const gun = r.pick(['pistol', 'shotgun', 'rifle', 'bow']); const items = [[r.pick(['bat', 'machete', 'axe', 'crowbar']), 1], ['beans', r.int(1, 2)], ['water', 1], ['bandage', 1]]; if (k === 0 || r.chance(.6)) items.push([gun, 1], [ITEMS[gun].ammo, r.int(8, 18)]);
      const a = sim.people.add({ name: who[0], role: 'survivor', sex: who[1], faction: 'survivors', dispo, node: sim.nav.free(sim.world.groundCell(A.x + (k % 2) * 1.5, A.z + k * 1.2)), items }); a.party = id; ids.push(a.id);
    } if (!ids.length) return null;
    const P = { id, ids, x: B.x, z: B.z, node: B.node, until, seen: t + 120, ...more }; this.parties.set(id, P); return P;
  }
  /** called by npcai for someone who walks with a party: true while it has something for them to do */
  walkWith(a) {
    const P = this.parties.get(a.party), sim = this.sim, t = sim.time; if (!P) { a.party = 0; return false; } const lead = sim.actors.get(P.ids[0]); if (P.camp) return this._sit(a, P, lead);
    for (const p of sim.players.online()) { const d = hyp(p.x, p.z, a.x, a.z); if (d > 14 || !sim.people.sees(a, p, 14)) continue; if (!a.met[p.id]) { a.met[p.id] = t; if (a === lead) sim.people.say(a, p, a.dispo === 'wary' ? 'Keep walking. So will we.' : this.rng.pick(['Which way did you come from? Is it clear?', 'Keep your voice down. They are close.', 'We are not stopping. You should not either.', 'There were five of us this morning.']), a.dispo === 'wary' ? 'warn' : 'talk'); } if (d < 4 && t - a.met[p.id] < 9) { sim.people.halt(a); a.yaw = Math.atan2(p.x - a.x, p.z - a.z); return true; } }
    if (!lead) return true; if (a !== lead) { const k = P.ids.indexOf(a.id), d = hyp(a.x, a.z, lead.x, lead.z); if (d > 2.4 + k) sim.people.go(a, lead.x - Math.sin(lead.yaw) * (1 + k), lead.z - Math.cos(lead.yaw) * (1 + k), { near: 2, speed: d > 9 ? JOG : WALK * 1.1 }); else sim.people.halt(a); return true; }
    let back = 0; for (const id of P.ids) { const b = sim.actors.get(id); if (b) back = Math.max(back, hyp(b.x, b.z, a.x, a.z)); } if (back > 16) { sim.people.halt(a); return true; } // nobody is left behind
    sim.people.go(a, P.x, P.z, { node: P.node, near: 5 }); if (sim.people.arrived(a) || a.failed) { a.failed = false; const q = sim.people.elsewhere(a); if (q) { P.x = q.x; P.z = q.z; P.node = q.node; } } return true;
  }
  _parties(t) {
    const sim = this.sim; for (const P of [...this.parties.values()]) {
      P.ids = P.ids.filter(id => sim.actors.get(id)?.party === P.id); if (!P.ids.length) { this._douse(P); this.parties.delete(P.id); continue; } const near = P.ids.some(id => { const a = sim.actors.get(id); return sim.playersNear(a.x, a.z, P.camp ? CAMP_SEEN : PARTY_GONE); }); if (near) P.seen = t; if (near && t < P.until + 600) continue;
      if (t > P.until || t - P.seen > 90) { for (const id of P.ids) { const a = sim.actors.get(id); sim.people.npcs.delete(id); sim.actors.delete(id); sim.out.all({ t: 'actorGone', id }); if (a) a.alive = false; } this._douse(P); this.parties.delete(P.id); } // they walked on, out of everyone's sight
    }
  }
  // --- a fire in the dark ----------------------------------------------------------------------------------
  _camp(ps, t) {
    const sim = this.sim, r = this.rng, h = sim.hour, S = sim.structs; if (!(h >= 20 || h < 3) || sim.weather.now.rain > .3 || [...this.parties.values()].some(P => P.camp)) return false; const p = r.pick(ps);
    for (let k = 0; k < 40; k++) {
      const A = r.pick(sim.nav.pts), a = r.range(0, 6.283), d = r.range(12, 26), x = A.x + Math.sin(a) * d, z = A.z + Math.cos(a) * d, far = hyp(x, z, p.x, p.z);
      if (far < 90 || far > 300 || ps.some(q => hyp(q.x, q.z, x, z) < 85) || sim.society.inHaven(x, z, 60) || sim.wild._lived(x, z, 80) || !this.flat(x, z)) continue; let dead = 0; sim.horde.queryRadius(x, z, 45, () => dead++); if (dead > 3) continue;
      const q = S.create('campfire', Math.floor(x + HALF), Math.floor(z + HALF), undefined, 0, 'survivors', { done: 1 }); if (q.err) continue; const c = S.pos(q.s), B = sim.people.elsewhere({ x, z }) || A;
      const P = this._group({ x: c.x + 1.5, z: c.z }, B, r.int(1, 2), t + 3600, { camp: q.s.id }); if (!P) { S.remove(q.s); return false; } return true;
    } return false;
  }
  _sit(a, P, lead) {
    const sim = this.sim, t = sim.time, h = sim.hour, f = sim.structs.all.get(P.camp); if (!f || !f.on || (h >= 5.5 && h < 19)) { this._douse(P); P.camp = 0; P.until = t + PARTY_LIFE; return true; } // first light, or the rain or somebody put the fire out: on their way
    const c = sim.structs.pos(f), k = P.ids.indexOf(a.id) * 2.6 + P.id; for (const p of sim.players.online()) { const d = hyp(p.x, p.z, a.x, a.z); if (d > 15 || a.met[p.id] || !sim.people.sees(a, p, 15)) continue; a.met[p.id] = t; if (a === lead) sim.people.say(a, p, a.dispo === 'wary' ? 'I can see you. Stay on that side of the fire.' : this.rng.pick(['There is room at the fire, if you put that away.', 'Sit down before something sees you standing.', 'We go at first light. You can stay until then.']), a.dispo === 'wary' ? 'warn' : 'talk'); }
    if (a.talkUntil > t) return true; if (hyp(a.x, a.z, c.x, c.z) > 2.8) { sim.people.go(a, c.x + Math.sin(k) * 1.7, c.z + Math.cos(k) * 1.7, { near: 1 }); return true; } sim.people.halt(a); a.yaw = Math.atan2(c.x - a.x, c.z - a.z); sim.combat.anim(a, ANIM.SIT, .6); return true;
  }
  _douse(P) { const f = P.camp && this.sim.structs.all.get(P.camp); if (f) this.sim.structs.remove(f); }

  // --- somebody who cannot get up ----------------------------------------------------------------------------
  _hurt(ps, t) {
    if (this.hurts.length) return false; const sim = this.sim, r = this.rng, p = r.pick(ps), w = sim.world;
    for (let k = 0; k < 40; k++) {
      const A = r.pick(sim.nav.pts), a = r.range(0, 6.283), x = A.x + Math.sin(a) * r.range(5, 9), z = A.z + Math.cos(a) * r.range(5, 9), d = hyp(x, z, p.x, p.z); if (d < 80 || d > 260 || ps.some(q => hyp(q.x, q.z, x, z) < 75) || sim.society.inHaven(x, z, 60) || sim.wild._lived(x, z, 60) || !sim.wild._open(w.groundCell(x, z))) continue; let dead = 0; sim.horde.queryRadius(x, z, 35, () => dead++); if (dead > 2) continue;
      const who = sim.people.stranger(); if (!who) return false; const bluff = r.chance(BLUFF), n = sim.people.add({ name: who[0], role: 'survivor', sex: who[1], faction: 'survivors', dispo: bluff ? 'treacherous' : 'friendly', node: w.groundCell(x, z), items: bluff ? [['pistol', 1], ['ammo_9mm', 14], ['machete', 1], ['cloth', 2], ['soda', 1]] : [['knife', 1], ['water', 1], [r.pick(['painkillers', 'ammo_12g', 'antibiotics', 'electronics']), r.int(1, 2)], ['nails', 15]] });
      n.passing = t + HURT_S + 900; n.lame = { until: t + HURT_S, bluff, smell: t + 150, call: 0 }; if (!bluff) { n.hp = 32; let X = n.x, Z = n.z, b = r.range(0, 6.283); for (let q = 0; q < 7; q++) { sim.wild.bleedOn(X, w.heightAt(X, Z), Z, q ? r.range(.35, .7) : 1.1); b += r.range(-.5, .5); const nx = X + Math.sin(b) * 2.6, nz = Z + Math.cos(b) * 2.6; if (!sim.wild._open(w.groundCell(nx, nz))) break; X = nx; Z = nz; } }
      this.hurts.push(n.id); return true;
    } return false;
  }
  /** called by npcai for them, four times a second */
  wait(a) {
    const sim = this.sim, t = sim.time, L = a.lame; sim.people.halt(a); sim.combat.anim(a, ANIM.SIT, .6); if (!L.bluff) a.hp = Math.min(a.hp, 32);
    for (const p of sim.players.online()) {
      const d = hyp(p.x, p.z, a.x, a.z); if (!p.alive || d > 32 || !sim.people.sees({ ...a, yaw: Math.atan2(p.x - a.x, p.z - a.z) }, p, 32)) continue; if (d < 14) { a.yaw = Math.atan2(p.x - a.x, p.z - a.z); a.met[p.id] = t; }
      if (t > L.call) { L.call = t + 28; sim.people.say(a, p, this.rng.pick(HURT.call), 'talk'); } if (L.bluff && d < 3.2) { L.close = (L.close || 0) + 1; if (L.close > 8) this._turn(a, p); }
    }
  }
  _turn(a, p) { const t = this.sim.time; a.lame = null; a.talkUntil = 0; a.lock = 0; a.op[p.id] = -40; a.angry[p.id] = t + 60; a.met[p.id] = t; this.sim.people.say(a, p, 'Nothing personal.', 'bad'); }
  /** a player kneels down to help */
  bind(a, p, with_) {
    const sim = this.sim; if (a.lame.bluff) { this._turn(a, p); return null; } const m = with_.find(q => Inv.count(p.inv, q)); if (!m || !Inv.take(p.inv, m, 1)) return { text: 'With what?' }; p.invDirty = true; sim.combat.anim(p, ANIM.USE, 1.5);
    a.lame = null; a.hp = 75; a.op[p.id] = 45; a.met[p.id] = sim.time; sim.ties.helped(a, p); const w = sim.places.word(a); return { text: `${this.rng.pick(HURT.thanks)}${w ? ` ${w}` : ''}` };
  }
  _hurts(t) {
    const sim = this.sim; this.hurts = this.hurts.filter(id => sim.actors.get(id)?.lame); for (const id of this.hurts) {
      const a = sim.actors.get(id), L = a.lame; if (!L.bluff && t > L.smell && sim.horde.lure) { L.smell = t + 150; sim.horde.lure(a.x, a.z, { maxDist: 70, max: 2 }); } // blood carries
      if (t < L.until || sim.playersNear(a.x, a.z, L.bluff ? 60 : 12)) continue; if (L.bluff) { a.lame = null; continue; } // nobody came: off to try another road
      sim.ties.left(a); sim.combat.kill(a, { kind: 'bleed' }); const c = [...sim.loot.corpses.values()].at(-1); if (c && hyp(c.x, c.z, a.x, a.z) < 1) this.feasts.push({ x: c.x, z: c.z, until: t + FEAST_S, next: t + 20, corpse: c.id });
    }
  }

  // --- what comes past you -------------------------------------------------------------------------------------
  _rush(ps, t) {
    const sim = this.sim, W = sim.wild, r = this.rng, p = r.pick(ps); if (!sim.horde.lure || sim.world.bOf[p.node] >= 0) return false;
    for (const g of W.groups) {
      if (g.kind !== 'deer' || !g.awake || g.flee > t) continue; const kin = W._kin(g).filter(a => a.st !== BEAST.RUN), d = hyp(g.x, g.z, p.x, p.z); if (kin.length < 2 || d < 55 || d > 150) continue;
      const dx = (p.x - g.x) / d, dz = (p.z - g.z) / d, side = r.chance(.5) ? 1 : -1, tx = p.x + dz * 20 * side, tz = p.z - dx * 20 * side, l = hyp(tx, tz, g.x, g.z), fx = g.x - (tx - g.x) / l * 25, fz = g.z - (tz - g.z) / l * 25; // past you, not over you
      if (sim.horde.lure(p.x - dx * 25, p.z - dz * 25, { maxDist: 150, max: 6 }) < 2) return false; // nothing to run from
      for (const a of kin) { a.scared = 'dead'; W._bolt(a, fx, fz, t, true); a.until = t + (d + 90) / a.S.run; } g.flee = t + 1.2; g.fx = fx; g.fz = fz; W.cry('deer_alarm', g.x, sim.world.heightAt(g.x, g.z) + 1, g.z); return true;
    } return false;
  }
  _quarrel(ps, t) { return this.sim.ties.quarrel(ps, t); }
  _alarm(ps) {
    const sim = this.sim, h = sim.horde, l = []; for (const c of sim.world.cars) { if (!c.alarm || sim.loot.alarmDead(c.id) || ps.some(p => hyp(p.x, p.z, c.x, c.z) < 45) || !ps.some(p => hyp(p.x, p.z, c.x, c.z) < 180) || sim.wild._lived(c.x, c.z, 60)) continue; let n = 0; h.queryRadius(c.x, c.z, 14, i => { if (h.state[i] === ZS.WANDER) n++; }); if (n) l.push(c); }
    return l.length > 0 && sim.loot.alarm(this.rng.pick(l).id, 0);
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
  serialize() { return { rng: this.rng.s, scenes: this.scenes.length, searched: [...this.searched], next: this.next, nextParty: this.nextParty, parties: [...this.parties.values()], hurts: this.hurts }; }
  restore(d) {
    this.rng.s = d.rng; this.next = d.next || {}; this.nextParty = d.nextParty || 1; this.hurts = d.hurts || []; if (d.scenes === this.scenes.length) for (const no of d.searched) { const T = this.scenes[no]; if (T) { T.left = 0; this.searched.add(no); } }
    for (const P of d.parties || []) { const ids = P.ids.filter(id => this.sim.people.npcs.has(id)); if (!ids.length) continue; for (const id of ids) this.sim.people.npcs.get(id).party = P.id; this.parties.set(P.id, { ...P, ids }); } // people are saved with everyone else; this puts the group back together
  }
}
