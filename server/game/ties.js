// What people remember, and what they do about it. Three things that go on by themselves:
//   ties      somebody in the outer places holds something for or against somebody else (shared/trails.js). When that other
//             one dies they know who did it, and it changes how they speak to you, what they give you, or whether they shoot.
//   the road  survivors talk. How you treat strangers is how the next stranger treats you.
//   payback   kill somebody off the road and their people come looking for you. Tie up their leg and they may come too, with a gift.
//   quarrel   two people settle something between them, near enough for you to hear. The one left standing will tell you why.
// Nobody is told any of this by a message on the screen: you hear it from the people themselves.
import { TIES, PAYBACK, THANKS, QUARRELS } from '../../shared/trails.js';
import { RNG, hash32 } from '../../shared/rng.js';
import { hyp, clamp } from './util.js';
import { JOG } from './npcmove.js';

/** seconds after the deed before they find you */
export const COMES = { payback: [700, 1500], thanks: [500, 1200] };
const HUNT_S = 420, NEAR = [110, 190];

export class Ties {
  constructor(sim) { this.sim = sim; this.rng = new RNG(hash32(sim.seed, 5521)); this.road = {}; this.owed = []; this.fates = {}; this.told = []; this.acc = 0; } // road: player -> -100..100. owed: visits to come. fates: name -> {by, kind}
  _pick(l, v) { return Object.entries(v).reduce((s, [k, x]) => s.replaceAll(`{${k}}`, x), this.rng.pick(l)); }

  // --- what a player is known for
  add(pid, v) { this.road[pid] = clamp((this.road[pid] || 0) + v, -100, 100); }
  /** how a survivor who has never dealt with this player starts out */
  first(a, p) { return a.kind === 'npc' && a.faction === 'survivors' ? Math.round((this.road[p.id] || 0) * .6) : 0; }

  // --- somebody has died
  died(a, killer, kind) {
    if (a.kind !== 'npc') return; if (TIES.some(q => q.about === a.name)) this.fates[a.name] = { by: killer?.kind === 'player' ? killer.id : 0, kind };
    if (a.faction !== 'survivors' || a.boss || killer?.kind !== 'player' || a.angry?.[killer.id] > this.sim.time && a.dispo === 'treacherous') return; // they went for you first: nobody holds that against you
    this.add(killer.id, -30); if (a.hunter || this.owed.some(q => q.p === killer.id && q.k === 'payback')) return; this.owed.push({ k: 'payback', p: killer.id, name: a.name, at: this.sim.time + this.rng.range(...COMES.payback) });
  }
  helped(a, p) { this.add(p.id, 15); if (!this.owed.some(q => q.p === p.id && q.k === 'thanks')) this.owed.push({ k: 'thanks', p: p.id, name: a.name, id: a.id, at: this.sim.time + this.rng.range(...COMES.thanks) }); }
  /** they called, you came close enough to see, and you left them */
  left(a) { for (const id of Object.keys(a.met || {})) if (this.sim.players.all.has(+id)) this.add(+id, -10); }

  // --- what people say
  /** a line about the one they are tied to, or null. `p` is who they are talking to */
  line(a, p) {
    for (const T of TIES) {
      if (T.who !== a.name) continue; const F = this.fates[T.about]; if (!F) { if (T.before && a.introduced && !(this.sim.time < (a.saidTie || 0))) { a.saidTie = this.sim.time + 400; return T.before; } continue; } const mine = F.by === p.id;
      if (!mine) return T.else; const key = `${T.who}/${T.about}/${p.id}`; if (!this.told.includes(key)) { this.told.push(key); a.op[p.id] = T.op; if (T.gift) this._give(a, p, T.gift); } return T.then;
    } return null;
  }
  _give(a, p, gift) { for (const [item, n] of gift) this.sim.loot.drop(item, n, null, (a.x + p.x) / 2, p.y, (a.z + p.z) / 2, p.node); }
  /** does this person open fire on sight for what you did? */
  war(a, b) { return b.kind === 'player' && TIES.some(T => T.war && T.who === a.name && this.fates[T.about]?.by === b.id); }

  // --- visits
  tick(dt) {
    if ((this.acc += dt) < 1) return; this.acc = 0; const sim = this.sim, t = sim.time; if (!sim.people.npcs.size) return;
    for (const V of [...this.owed]) {
      if (t < V.at) continue; const p = sim.actors.get(V.p); if (!p || !p.alive || !p.connected || sim.world.bOf[p.node] >= 0 || sim.society.inHaven(p.x, p.z, 60)) { V.at = t + 45; continue; } if (!this._send(V, p)) { V.at = t + 60; continue; } this.owed.splice(this.owed.indexOf(V), 1);
    }
    // people who only came for this move on, out of sight
    for (const a of [...sim.people.npcs.values()]) if ((a.hunter && (t > a.hunter.until || !sim.actors.get(a.hunter.p)) && !sim.playersNear(a.x, a.z, 90)) || (a.passing && t > a.passing && !a.boss && !a.hunter && !a.lame && !sim.playersNear(a.x, a.z, 240) && !this.owed.some(q => q.id === a.id))) { sim.people.npcs.delete(a.id); sim.actors.delete(a.id); a.alive = false; sim.out.all({ t: 'actorGone', id: a.id }); }
  }
  _from(p) { const sim = this.sim, l = sim.nav.pts.filter(q => { const d = hyp(q.x, q.z, p.x, p.z); return d > NEAR[0] && d < NEAR[1] && !sim.playersNear(q.x, q.z, 90) && !sim.society.inHaven(q.x, q.z, 40); }); return l.length ? this.rng.pick(l) : null; }
  _send(V, p) {
    const sim = this.sim, r = this.rng, at = this._from(p); if (!at) return false; const pay = V.k === 'payback';
    const n = pay ? 2 : 1, out = []; for (let k = 0; k < n; k++) {
      const old = !pay && sim.people.npcs.get(V.id), who = pay ? sim.people.stranger() : [V.name, old ? old.look.body : 'm']; if (!who || (!pay && !old)) return !pay; // the one who would have thanked you did not live to
      if (old && !sim.playersNear(old.x, old.z, 90)) { old.node = sim.nav.free(sim.world.groundCell(at.x, at.z)); old.x = sim.world.worldX(old.node); old.z = sim.world.worldZ(old.node); old.y = sim.world.nodeY(old.node, old.x, old.z); sim.people.halt(old); old.trip = old.goal = null; }
      const a = old || sim.people.add({ name: who[0], role: 'survivor', sex: who[1], faction: 'survivors', dispo: 'wary', node: sim.world.groundCell(at.x + k * 1.6, at.z + k), items: [[k ? 'pistol' : 'rifle', 1], [k ? 'ammo_9mm' : 'ammo_762', k ? 22 : 10], ['machete', 1], ['bandage', 1]] });
      a.hunter = { p: p.id, k: V.k, name: V.name, until: sim.time + HUNT_S, said: 0, lead: k === 0 }; out.push(a);
    } return out.length > 0;
  }
  /** called by npcai for someone who has come to find a player. true while they are at it */
  seek(a) {
    const sim = this.sim, H = a.hunter, p = sim.actors.get(H.p), t = sim.time; if (!p || !p.alive || t > H.until || H.done) { if (t > H.until + 200 || H.done) a.hunter = H.k === 'thanks' ? null : { ...H, until: Math.min(H.until, t) }; return false; }
    const d = hyp(p.x, p.z, a.x, a.z), sees = sim.people.sees({ ...a, yaw: Math.atan2(p.x - a.x, p.z - a.z) }, p, 45);
    if (H.k === 'thanks') {
      if (d < 4 && sees) { sim.people.halt(a); a.yaw = Math.atan2(p.x - a.x, p.z - a.z); sim.people.say(a, p, this.rng.pick(THANKS), 'good'); a.met[p.id] = t; const g = this.rng.pick([[['ammo_9mm', 18], ['medkit', 1]], [['antibiotics', 1], ['ammo_12g', 8]], [['suppressor', 1]], [['cooked_meat', 3], ['molotov', 1], ['duct_tape', 1]]]); this._give(a, p, g); a.op[p.id] = 60; H.done = 1; a.hunter = null; return true; }
      sim.people.go(a, p.x, p.z, { near: 2.5, speed: d > 50 ? JOG : undefined }); return true;
    }
    if (d < 34 && sees) { if (!H.said) { H.said = t; if (H.lead) sim.people.say(a, p, this._pick(PAYBACK, { name: H.name, you: p.name }), 'bad'); } if (t - H.said > 2.5) { a.angry[p.id] = t + 120; H.done = 1; } sim.people.halt(a); a.yaw = Math.atan2(p.x - a.x, p.z - a.z); return true; } // a breath in which you can still run
    sim.people.go(a, p.x, p.z, { near: 6, speed: d > 80 ? JOG : undefined }); return true;
  }

  // --- a quarrel (a happening: see happenings.js)
  quarrel(ps, t) {
    const sim = this.sim, r = this.rng, p = r.pick(ps), at = sim.nav.pts.filter(q => { const d = hyp(q.x, q.z, p.x, p.z); return d > 80 && d < 170 && !ps.some(o => hyp(o.x, o.z, q.x, q.z) < 75) && !sim.wild._lived(q.x, q.z, 90); }); if (!at.length) return false; const A = r.pick(at);
    const l = []; for (let k = 0; k < 2; k++) { const who = sim.people.stranger(); if (!who) return false; const gun = r.pick(['pistol', 'shotgun', 'rifle']), n = sim.world.groundCell(A.x + k * 18, A.z + (k ? 6 : 0)); l.push(sim.people.add({ name: who[0], role: 'survivor', sex: who[1], faction: 'survivors', dispo: 'wary', node: n, items: [[gun, 1], [{ pistol: 'ammo_9mm', shotgun: 'ammo_12g', rifle: 'ammo_762' }[gun], 12], ['knife', 1], ['beans', 1]] })); }
    l[0].angry[l[1].id] = l[1].angry[l[0].id] = t + 90; const why = r.pick(QUARRELS); for (const a of l) { a.why = why; a.passing = t + 600; } return true;
  }
  serialize() { return { rng: this.rng.s, road: this.road, owed: this.owed, fates: this.fates, told: this.told }; }
  restore(d) { this.rng.s = d.rng; this.road = d.road; this.owed = d.owed; this.fates = d.fates; this.told = d.told; }
}
