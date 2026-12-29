// The outer country's eight places, lived in: who stayed there and what their day is, the animals that moved in, and one
// thing to find in each. The words and the names are in shared/placelife.js.
//   By day they work about the place, at dusk they light a fire and sit at it, at night they go in and sleep. So a fire
//   beside a dark house means people, from as far as you can see it. If they are all killed the place stands empty for
//   some days, and then somebody else may move in.
import { HALF, NF, ZS } from '../../shared/constants.js';
import { PLACE_LIFE, NEWCOMER, bearing } from '../../shared/placelife.js';
import { SCENES, SPECIES, BIRDS, TRACE, BIRD } from '../../shared/wildlife.js';
import { ITEMS } from '../../shared/items.js';
import { ANIM } from '../../shared/protocol.js';
import { DOUSE, pick } from '../../shared/weather.js';
import { RNG, hash32 } from '../../shared/rng.js';
import { hyp } from './util.js';
import { WALK } from './npcmove.js';

export const EMPTY_DAYS = 3, FIRE_H = 19, BED_H = 23, UP_H = 6;
const FORECAST = { fog: 'Fog coming in', rain: 'It will rain', storm: 'There will be a storm' }, GUNS = ['pistol', 'shotgun', 'rifle'], TALK_AGAIN = 600;

export class PlaceLife {
  constructor(sim) {
    this.sim = sim; this.rng = new RNG(hash32(sim.seed, 9341)); this.acc = 0; this.empty = {}; this.fires = {}; // empty: place -> the day it was found so. fires: place -> its campfire's id
    this.sites = new Map(sim.world.sites.filter(s => PLACE_LIFE[s.id]).map(s => [s.id, { id: s.id, name: s.name, x: s.x - HALF, z: s.z - HALF, r: s.r }])); this._wild(); this._scenes();
  }
  // --- before anyone comes: animals and scenes, from the map and the seed alone
  _wild() {
    const W = this.sim.wild, w = this.sim.world, r = new RNG(hash32(this.sim.seed, 9342));
    for (const s of this.sites.values()) for (const [kind, dx, dz] of PLACE_LIFE[s.id].wild) {
      const n = kind === 'duck' ? this._water(s.x + dx, s.z + dz, r) : W._spot(s.x + dx, s.z + dz, 12); if (n < 0) continue; const x = w.worldX(n), z = w.worldZ(n);
      if (BIRDS[kind]) W.flocks.push({ id: W.nextId++, kind, n: r.int(...BIRDS[kind].n), hx: x, hz: z, x, z, y: 0, s: BIRD.PERCH, r: 5, awake: false, until: 0, nervous: 0, ver: 0, place: s.id });
      else { const c = r.int(...SPECIES[kind].n); W.groups.push({ id: W.nextId++, kind, hx: x, hz: z, x, z, cap: c, n: c, grow: 0, awake: false, place: s.id }); }
    }
  }
  _water(x, z, r) { const w = this.sim.world; for (let k = 0; k < 40; k++) { const n = w.groundCell(x + r.range(-30, 30), z + r.range(-30, 30)); if (n >= 0 && w.flags[n] & NF.WATER && !this.sim.wild._open(n)) return n; } return -1; }
  _scenes() {
    const H = this.sim.happen, r = new RNG(hash32(this.sim.seed, 9343)); for (const s of this.sites.values()) {
      const D = PLACE_LIFE[s.id].scene; let P = null; for (const gap of [60, 40, 12]) for (let k = 0; k < 160 && !P; k++) { const a = r.range(0, 6.283), d = r.range(.35, 1.15) * s.r, x = s.x + Math.sin(a) * d, z = s.z + Math.cos(a) * d; if (H.flat(x, z) && H.scenes.every(q => hyp(q.x, q.z, x, z) > gap + 8)) P = { x, z }; } if (!P) continue;
      H.scenes.push(this.sim.wild.mark(TRACE.SCENE, P.x, this.sim.world.heightAt(P.x, P.z), P.z, { k: D.as, yaw: r.range(0, 6.283), note: 0, at: s.id, no: H.scenes.length, left: SCENES[D.as].loot ? 1 : 0, crows: false }));
    }
  }
  // --- the people
  populate() { for (const s of this.sites.values()) for (const [name, sex, dispo, goods] of PLACE_LIFE[s.id].folk) this._settle(s, name, sex, dispo, goods); }
  _houses(s) { return this.sim.world.buildings.filter(b => b.site === s.id && b.layout); }
  _settle(s, name, sex, dispo, goods) {
    const w = this.sim.world, r = this.rng, hs = this._houses(s), b = hs.length ? hs.reduce((q, c) => hyp(c.x - HALF, c.z - HALF, s.x, s.z) < hyp(q.x - HALF, q.z - HALF, s.x, s.z) ? c : q) : null, room = b?.layout.rooms.find(q => q.f === 0 && !['corridor', 'stairs', 'bath'].includes(q.kind));
    let bed = this.sim.nav.free(room ? w.bnode(b, 0, room.x + (room.w >> 1), room.z + (room.d >> 1)) : w.groundCell(s.x, s.z)), gun = r.pick(GUNS); const taken = new Set(this.folk(s.id).map(a => a.home)); for (let k = 0; taken.has(bed) && k < 40; k++) { const d = r.int(0, 3), m = w.neighbor(bed, d); if (m >= 0 && w.bOf[m] === w.bOf[bed] && this.sim.nav.step(bed, d, null) >= 0) bed = m; } // a bed each
    const dice = this.sim.rng.s, a = this.sim.people.add({ name, role: 'survivor', sex, faction: 'survivors', dispo, node: bed, home: bed, items: [[gun, 1], [r.pick(['axe', 'machete', 'bat']), 1], [ITEMS[gun].ammo, r.int(14, 24)], ['bandage', 2], ['beans', 2], ...goods] }); this.sim.rng.s = dice; a.stay = s.id; return a; // on our own dice: who lives out here never changes what happens elsewhere
  }
  folk(id) { return [...this.sim.people.npcs.values()].filter(a => a.stay === id && !a.boss); }

  /** called by npcai for someone who lives in a place. true while it has something for them to do */
  live(a) {
    const s = this.sites.get(a.stay), sim = this.sim, t = sim.time, P = sim.people; if (!s) { a.stay = ''; return false; } const h = sim.hour, w = sim.world;
    if (a.failed) { a.failed = false; a.spot = null; a.waitUntil = t + 4; } if (a.waitUntil > t) return true;
    if (h >= BED_H || h < UP_H) { const bx = w.worldX(a.home), bz = w.worldZ(a.home); if (hyp(a.x, a.z, bx, bz) > 1.3 || Math.abs(a.y - w.nodeY(a.home, bx, bz)) > 1) { a.task = null; P.go(a, bx, bz, { node: a.home, near: .8 }); if (!P.arrived(a)) return true; } P.halt(a); a.task = 'sleep'; a.spot = null; return true; }
    if (a.task === 'sleep') a.task = null; if (sim.weather.now.rain >= DOUSE) { const bx = w.worldX(a.home), bz = w.worldZ(a.home); a.spot = null; if (hyp(a.x, a.z, bx, bz) > 1.3) P.go(a, bx, bz, { node: a.home, near: .8, speed: WALK * 1.6 }); else { P.halt(a); sim.combat.anim(a, ANIM.SIT, .6); } return true; } // in out of the rain
    const fire = h >= FIRE_H ? this._fire(s) : null;
    if (fire) { const c = sim.structs.pos(fire), k = a.id * 2.4, x = c.x + Math.sin(k) * 1.8, z = c.z + Math.cos(k) * 1.8; if (hyp(a.x, a.z, c.x, c.z) > 3) { P.go(a, x, z, { near: 1 }); return true; } P.halt(a); a.yaw = Math.atan2(c.x - a.x, c.z - a.z); sim.combat.anim(a, ANIM.SIT, .6); if (!fire.on) { fire.on = true; sim.structs.send(fire); } return true; }
    if (!a.spot) a.spot = this._work(s); if (!a.spot) return true; P.go(a, a.spot.x, a.spot.z, { near: 1.2, speed: WALK }); if (!P.arrived(a)) return true;
    a.doneAt ||= t + this.rng.range(25, 70); if (t > a.doneAt) { a.doneAt = 0; a.spot = null; a.waitUntil = t + this.rng.range(1, 5); return true; } if (Math.sin(t * .35 + a.id) > -.2) sim.combat.anim(a, ANIM.WORK, .6); return true;
  }
  /** something to be busy with: by a tree, a wall or a car of the place */
  _work(s) { const n = this.sim.wild._spot(s.x, s.z, s.r * .7); if (n < 0) return null; return { x: this.sim.world.worldX(n), z: this.sim.world.worldZ(n) }; }
  _fire(s) {
    const S = this.sim.structs, old = S.all.get(this.fires[s.id]); if (old) return old; if (this.fires[s.id] === 0) return null;
    const w = this.sim.world, home = this.folk(s.id)[0], b = home && w.bOf[home.home] >= 0 ? w.buildings[w.bOf[home.home]] : null, cx = b ? b.x + b.w / 2 - HALF : s.x, cz = b ? b.z + b.d / 2 - HALF : s.z;
    for (let k = 0; k < 40; k++) { const A = k * 2.4, d = (b ? Math.max(b.w, b.d) / 2 + 3 : 2) + k * .3, x = cx + Math.sin(A) * d, z = cz + Math.cos(A) * d; if (!this.sim.happen.flat(x, z)) continue; const q = S.create('campfire', Math.floor(x + HALF), Math.floor(z + HALF), undefined, 0, 'survivors', { done: 1 }); if (!q.err) { this.fires[s.id] = q.s.id; return q.s; } } this.fires[s.id] = 0; return null;
  }
  tick(dt) {
    if ((this.acc += dt) < 5) return; this.acc = 0; const sim = this.sim, h = sim.hour, S = sim.structs;
    for (const [id, f] of Object.entries(this.fires)) { const s = S.all.get(f); if (f && !s) { delete this.fires[id]; continue; } if (s?.on && ((h >= UP_H && h < FIRE_H) || h >= BED_H || h < UP_H)) { s.on = false; S.send(s); } } // out before they sleep: a light nobody watches is a light for the dead
    if (!sim.people.npcs.size) return; for (const s of this.sites.values()) {
      if (!PLACE_LIFE[s.id].folk.length) continue; if (this.folk(s.id).length) { delete this.empty[s.id]; continue; } const d = this.empty[s.id]; if (d === undefined) { this.empty[s.id] = sim.day; continue; }
      if (sim.day - d < EMPTY_DAYS || sim.playersNear(s.x, s.z, 260)) continue; let dead = 0; sim.horde.queryRadius(s.x, s.z, 60, i => { if (sim.horde.state[i] !== ZS.DORMANT && sim.horde.state[i] !== ZS.DEAD) dead++; }); if (dead > 12) continue; // not while it is overrun
      const who = sim.people.stranger(); if (who) this._settle(s, who[0], who[1], this.rng.weighted([['friendly', 5], ['wary', 4], ['treacherous', 1]]), [['water', 1], ['cloth', 2]]);
    }
  }
  // --- what they say
  line(a, i) { const f = PLACE_LIFE[a.stay]?.folk.find(q => q[0] === a.name); return f ? f[i] : NEWCOMER[a.id % NEWCOMER.length]; }
  hello(a) { return this.line(a, 4); }
  talk(a) { return this.line(a, 5); }
  /** Something true and near that is worth knowing, for whoever asks what they have seen. Empty when there is nothing */
  word(a, p) {
    const sim = this.sim, say = (x, z) => { const d = hyp(x, z, a.x, a.z); return `${bearing(x - a.x, z - a.z)} of here, ${d < 60 ? 'very close' : `about ${Math.round(d / 50) * 50} metres`}`; }, l = [];
    let S = null, sd = 450; for (const q of sim.happen.scenes) { if (!q.left) continue; const d = hyp(q.x, q.z, a.x, a.z); if (d < sd) { sd = d; S = q; } } if (S) l.push([sd, `There is something ${say(S.x, S.z)}. ${{ camp: 'A camp, with nobody in it.', stand: 'Somebody made a stand there and lost.', roadblock: 'Bags, all over the ground.', hunter: 'A hunter\'s hide.', triage: 'An aid tent.', graves: 'Graves.' }[S.k]} I did not go through it.`]);
    let G = null, gd = 350; for (const q of sim.wild.groups) if (q.kind === 'deer' && q.n) { const d = hyp(q.x, q.z, a.x, a.z); if (d < gd) { gd = d; G = q; } } if (G) l.push([gd + 60, `Deer ${say(G.x, G.z)}. Go slowly, they hear everything.`]);
    const F = sim.happen.feasts.find(q => hyp(q.x, q.z, a.x, a.z) < 400); if (F) l.push([0, `They got somebody ${say(F.x, F.z)}. They are still at it. Stay away from there.`]);
    let n = 0, zx = 0, zz = 0; sim.horde.queryRadius(a.x, a.z, 160, i => { if (sim.horde.state[i] !== ZS.WANDER) return; n++; zx += sim.horde.x[i]; zz += sim.horde.z[i]; }); if (n > 14) l.push([120, `A lot of them ${say(zx / n, zz / n)}. More than I could count.`]);
    if (a.stay && !sim.weather.forced) { const b = Math.floor((sim.day * 24 + sim.hour) / 3), now = pick(sim.seed, b), next = pick(sim.seed, b + 1); if (next !== now && FORECAST[next]) l.push([200, `${FORECAST[next]} by ${((b + 1) * 3) % 12 || 12}.`]); } // people who live by it can tell
    return l.sort((q, c) => q[0] - c[0]).slice(0, 2).map(q => q[1]).join(' ');
  }
  serialize() { return { rng: this.rng.s, empty: this.empty, fires: this.fires }; }
  restore(d) { this.rng.s = d.rng; this.empty = d.empty; this.fires = d.fires; }
}
