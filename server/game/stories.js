// What people left behind that belongs together, and what changes in a place after you have been there.
//   trails   a story in three or four parts, laid out across the map. Each part tells you truly where the next one lies.
//   after    somebody comes by a scene you have searched: other words there next time, and sometimes something left for you.
//   graves   people who die where others live are buried there, by name. If nobody is left to bury them, the place shows that too.
// Words: shared/trails.js. The scenes themselves are the ones in shared/wildlife.js.
import { HALF } from '../../shared/constants.js';
import { TRAILS, AFTER } from '../../shared/trails.js';
import { PLACE_LIFE, bearing } from '../../shared/placelife.js';
import { SCENES, TRACE } from '../../shared/wildlife.js';
import { RNG, hash32 } from '../../shared/rng.js';
import { hyp } from './util.js';

export const BACK_S = [900, 2400], BURY_S = 500;
const STEP = [200, 520], GAP = 42;

export class Stories {
  constructor(sim) { this.sim = sim; this.rng = new RNG(hash32(sim.seed, 6113)); this.visits = {}; this.graves = {}; this.ruins = {}; this.bury = []; this.acc = 0; this._trails(); }
  // --- trails
  _spot(as, x, z, near, far, r) {
    const sim = this.sim, H = sim.happen, road = ['road', 'car', 'street'].includes(SCENES[as].where); for (let k = 0; k < 400; k++) {
      let X, Z; if (road) { const p = r.pick(sim.nav.pts), a = r.range(0, 6.283), d = r.range(6, 13); X = p.x + Math.sin(a) * d; Z = p.z + Math.cos(a) * d; } else if (x === null) { X = r.range(-HALF + 90, HALF - 90); Z = r.range(-HALF + 90, HALF - 90); } else { const a = r.range(0, 6.283), d = r.range(near, far); X = x + Math.sin(a) * d; Z = z + Math.cos(a) * d; }
      if (Math.max(Math.abs(X), Math.abs(Z)) > HALF - 60 || (x !== null && (hyp(X, Z, x, z) < near || hyp(X, Z, x, z) > far)) || sim.wild._lived(X, Z, 40) || sim.world.surface[sim.world.groundCell(X, Z)] || !H.flat(X, Z) || H.scenes.some(s => hyp(s.x, s.z, X, Z) < GAP)) continue; return { x: X, z: Z };
    } return null;
  }
  _trails() {
    const H = this.sim.happen, w = this.sim.world; for (const T of TRAILS) {
      const r = new RNG(hash32(this.sim.seed, hash32(6114, TRAILS.indexOf(T)))); let L = null; for (let tries = 0; tries < 12 && !L; tries++) { const l = []; for (const P of T.parts) { const o = l.at(-1), q = o ? this._spot(P.as, o.x, o.z, ...STEP, r) : this._spot(P.as, null, null, 0, 0, r); if (!q || l.some(c => hyp(c.x, c.z, q.x, q.z) < 150)) break; l.push(q); } if (l.length === T.parts.length) L = l; } if (!L) continue; // whole, or not at all
      L.forEach((q, i) => H.scenes.push(this.sim.wild.mark(TRACE.SCENE, q.x, w.heightAt(q.x, q.z), q.z, { k: T.parts[i].as, yaw: r.range(0, 6.283), note: 0, no: H.scenes.length, left: 1, crows: false, trail: T.id, part: i })));
    }
  }
  part(id, i) { return this.sim.happen.scenes.find(s => s.trail === id && s.part === i); }
  /** what searching this scene says, and what may be found: {title, text, table, n: [least, most]} */
  words(T) {
    const S = SCENES[T.k], V = this.visits[T.no]; if (T.say) return { ...T.say, table: null, n: [0, 0] };
    if (V?.again !== undefined) return { title: S.name, text: AFTER[T.k][V.again], table: 'home', n: [1, 1] };
    if (T.trail) { const R = TRAILS.find(q => q.id === T.trail), last = T.part === R.parts.length - 1; let text = R.parts[T.part].text; if (!last) { const q = this.part(T.trail, T.part + 1), way = `${bearing(q.x - T.x, q.z - T.z)}, about ${Math.round(hyp(q.x, q.z, T.x, T.z) / 25) * 25} metres`; text = text.replace(/(^|\. )\{next\}/, (m, a) => a + way[0].toUpperCase() + way.slice(1)).replace('{next}', way); } return { title: `${R.name}, ${T.part + 1} of ${R.parts.length}`, text, table: last ? R.loot[0] : S.loot, n: last ? [R.loot[1], R.loot[1]] : [1, 1] }; }
    const own = T.at ? PLACE_LIFE[T.at].scene : null; return { title: own ? own.name : S.name, text: own ? own.notes[0] : S.notes[T.note], table: S.loot, n: S.finds };
  }
  // --- after you have gone
  searched(T) { if (T.no === undefined) return; const V = this.visits[T.no] ||= { n: 0 }; V.n++; V.at = this.sim.time + this.rng.range(...BACK_S); V.again = undefined; }
  died(a) {
    if (a.kind !== 'npc' || a.hunter) return; for (const s of this.sim.places.sites.values()) if (hyp(a.x, a.z, s.x, s.z) < s.r + 60 && (a.stay === s.id || this.sim.places.folk(s.id).length)) { this.bury.push({ place: s.id, name: a.name, day: this.sim.day, x: a.x, z: a.z, at: this.sim.time + BURY_S, shot: !['bite', 'infection', 'bleed'].includes(a.how) }); return; }
  }
  _near(s) { const W = this.sim.wild, H = this.sim.happen, r = this.rng; for (let k = 0; k < 200; k++) { const a = r.range(0, 6.283), d = r.range(.3, 1.1) * s.r, x = s.x + Math.sin(a) * d, z = s.z + Math.cos(a) * d; if (H.flat(x, z) && ![...W.traces.values()].some(T => T.kind === TRACE.SCENE && hyp(T.x, T.z, x, z) < 14) && !this.sim.playersNear(x, z, 60)) return { x, z }; } return null; }
  _grave(G) { const w = this.sim.world, name = this.sim.places.sites.get(G.place)?.name || 'here'; G.id = this.sim.wild.mark(TRACE.SCENE, G.x, w.heightAt(G.x, G.z), G.z, { k: 'graves', yaw: G.yaw, left: 0, crows: false, say: { title: `Graves at ${name}`, text: `${G.dead.map(d => `${d[0]}, day ${d[1]}.`).join(' ')} ${G.dead.length > 1 ? 'Each one was dug deeper than the last.' : 'Somebody took their time over this.'}` } }).id; }
  _ruin(R) { const w = this.sim.world, name = this.sim.places.sites.get(R.place)?.name || 'here'; R.id = this.sim.wild.mark(TRACE.SCENE, R.x, w.heightAt(R.x, R.z), R.z, { k: 'stand', yaw: R.yaw, left: 0, crows: true, say: { title: `What happened at ${name}`, text: `${R.shot ? 'Brass on the step, and none of it theirs.' : 'The door was opened from the inside, to let somebody in.'} ${R.names.length > 1 ? `${R.names.slice(0, -1).join(', ')} and ${R.names.at(-1)}` : R.names[0]}, day ${R.day}. There was nobody left to dig.` } }).id; }
  tick(dt) {
    if ((this.acc += dt) < 10) return; this.acc = 0; const sim = this.sim, t = sim.time;
    for (const [no, V] of Object.entries(this.visits)) { const T = sim.happen.scenes[no]; if (!T || V.again !== undefined || V.n > 2 || t < V.at || sim.playersNear(T.x, T.z, 90)) continue; V.again = (V.n - 1) % AFTER[T.k].length; T.left = V.left = this.rng.chance(.4) ? 1 : 0; T.ver++; }
    for (const B of [...this.bury]) {
      if (t < B.at) continue; const s = sim.places.sites.get(B.place), alive = sim.places.folk(B.place).length; if (sim.playersNear(B.x, B.z, 45)) continue;
      if (alive) {
        const G = this.graves[B.place]; if (G) { if (sim.playersNear(G.x, G.z, 45)) continue; sim.wild.traces.delete(G.id); G.dead.push([B.name, B.day]); this._grave(G); } else { const q = this._near(s); if (!q) { B.at = t + 60; continue; } this._grave(this.graves[B.place] = { place: B.place, ...q, yaw: this.rng.range(0, 6.283), dead: [[B.name, B.day]] }); }
        for (const [id, c] of sim.loot.corpses) if (c.name === B.name && hyp(c.x, c.z, B.x, B.z) < 4) sim.loot.dropCorpse(id);
      } else if (PLACE_LIFE[B.place].folk.length) { const R = this.ruins[B.place]; if (R) { sim.wild.traces.delete(R.id); if (!R.names.includes(B.name)) R.names.push(B.name); this._ruin(R); } else { const q = this._near(s); if (!q) { B.at = t + 60; continue; } this._ruin(this.ruins[B.place] = { place: B.place, ...q, yaw: this.rng.range(0, 6.283), day: B.day, shot: B.shot, names: [B.name] }); } }
      this.bury.splice(this.bury.indexOf(B), 1);
    }
  }
  serialize() { return { rng: this.rng.s, visits: this.visits, graves: this.graves, ruins: this.ruins, bury: this.bury }; }
  restore(d) { this.rng.s = d.rng; this.visits = d.visits; this.graves = d.graves; this.ruins = d.ruins; this.bury = d.bury; for (const [no, V] of Object.entries(this.visits)) { const T = this.sim.happen.scenes[no]; if (T) T.left = V.again === undefined ? 0 : V.left; } for (const G of Object.values(this.graves)) this._grave(G); for (const R of Object.values(this.ruins)) this._ruin(R); }
}
