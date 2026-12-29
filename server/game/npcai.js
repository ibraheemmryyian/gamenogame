// What NPCs decide to do. think() runs four times a second per person; walking happens every tick.
import { HALF, ZS, N, NF } from '../../shared/constants.js';
import { ITEMS } from '../../shared/items.js';
import { BUILDABLES } from '../../shared/buildables.js';
import { ANIM } from '../../shared/protocol.js';
import * as Inv from './inv.js';
import { hyp, clamp } from './util.js';
import { eyeY } from './combat.js';
import { WALK, JOG, SPRINT, BOLT } from './npcmove.js';

const GUNS = new Set(['pistol', 'pistol_suppressed', 'rifle', 'rifle_suppressed', 'shotgun', 'explosion']), BASE_SOUNDS = new Set(['generator', 'sawmill', 'radio']);
const FIGHTERS = new Set(['guard', 'leader', 'hunter', 'boss', 'patrol', 'raider', 'survivor', 'recruit']);
const ROVERS = new Set(['patrol', 'raider', 'survivor', 'recruit']), WARY_R = 28; // people who are often out in the open
const slotOf = (a, kind) => a.inv.findIndex(s => s && ITEMS[s[0]].kind === kind);

export const npcAi = {
  armed(a) { const i = slotOf(a, 'weapon'); if (i < 0) return -1; const s = a.inv[i]; return (s[2]?.mag > 0 || Inv.count(a.inv, ITEMS[s[0]].ammo) > 0) ? i : -1; },
  think(a) {
    const sim = this.sim, t = sim.time; a.tz = null; a.te = null; if (a.missing) { a.speed = 0; if (!a.escort) return; }
    if (t - a.lastHurt > 12) a.hp = Math.min(100, a.hp + .04); else if (a.hp < 45 && t - a.lastHurt > 4 && Inv.take(a.inv, 'bandage', 1)) { a.hp += 25; sim.combat.anim(a, ANIM.USE, 1.5); }
    this._scan(a); if (a.te) { a.lastSeen = { x: a.te.x, z: a.te.z, t }; a.task = 'fight'; return this.fight(a, a.te); }
    if (a.tz && this.fightDead(a)) { a.task = 'fight'; return; } if (a.runUntil > t && a.scare) { a.task = 'fight'; this.flee(a, a.scare.x, a.scare.z); return; } // out of sight is not out of mind: keep going until they have really lost you
    if (a.task === 'fight') { a.task = null; this.halt(a); } if (a.herdSeen && this.skirt(a, a.herdSeen)) return;
    if (a.talkUntil > t && a.faction !== 'survivors') { this.halt(a); const p = sim.actors.get(a.talkTo); if (p) { a.yaw = Math.atan2(p.x - a.x, p.z - a.z); if (hyp(p.x, p.z, a.x, a.z) > 6) a.talkUntil = 0; } return; } // mid-conversation
    if (a.lastSeen && t - a.lastSeen.t < 9 && FIGHTERS.has(a.role) && a.hp > 40) { this.go(a, a.lastSeen.x, a.lastSeen.z, { near: 3, speed: JOG }); return; }
    if (a.escort) return this.escortThink(a); if (a.boss) return this.recruitThink(a); if (a.faction === 'haven') return this.havenThink(a); if (a.faction === 'dogs') return this.dogThink(a); return this.roamThink(a);
  },
  _scan(a) {
    const sim = this.sim, h = sim.horde, R = this.asleep(a) ? 7 : 22; let bd = R, best = -1, n = 0;
    h.queryRadius(a.x, a.z, R, i => { const st = h.state[i]; if (st === ZS.DEAD || st === ZS.DORMANT || Math.abs(h.y[i] - a.y) > 2.4) return; const d = hyp(h.x[i], h.z[i], a.x, a.z); if (st === ZS.WANDER && d > 7) return; if (d < 15 && (st !== ZS.WANDER || d < 7)) n++; if (d < bd) { bd = d; best = i; } });
    if (best >= 0 && (bd < 2.5 || sim.sees(a.x, eyeY(a), a.z, h.x[best], h.y[best] + 1.2, h.z[best]))) a.tz = { i: best, d: bd, n };
    a.herdSeen = null; if (ROVERS.has(a.role) && !(best >= 0 && bd < 7)) { // a loose herd that has not noticed them yet
      let hd = WARY_R, hi = -1, hn = 0; h.queryRadius(a.x, a.z, WARY_R, i => { if (h.state[i] !== ZS.WANDER) return; hn++; const d = hyp(h.x[i], h.z[i], a.x, a.z); if (d < hd) { hd = d; hi = i; } }); if (hn >= 3 && sim.sees(a.x, eyeY(a), a.z, h.x[hi], h.y[hi] + 1.2, h.z[hi])) a.herdSeen = { x: h.x[hi], z: h.z[hi], n: hn };
    }
    let ed = 70; for (const b of sim.actors.values()) { if (b === a || !b.alive) continue; const d = hyp(a.x, a.z, b.x, b.z); if (d < ed && this.hostile(a, b) && this.sees(a, b, 70)) { ed = d; a.te = b; } }
  },
  shootAt(a, x, y, z, d, person) {
    const sim = this.sim, i = this.armed(a), t = sim.time; if (i < 0) return false; a.slot = i; const it = a.inv[i], W = ITEMS[it[0]]; const meta = it[2] || (it[2] = { mag: 0 }); if (a.reload) return true; if (!(meta.mag > 0)) { sim.combat.reload(a); return true; }
    const oy = eyeY(a), l = Math.hypot(x - a.x, y - oy, z - a.z) || 1, D = [(x - a.x) / l, (y - oy) / l, (z - a.z) / l]; a.yaw = Math.atan2(D[0], D[2]); a.pitch = Math.asin(clamp(D[1], -1, 1)); a.lock = t + .4; a.aim = true; if (t < (a.nextFire || 0)) { if (a.animUntil < t) sim.combat.anim(a, ANIM.AIM, .4); return true; }
    const f = sim.combat.firstActor(a.x, oy, a.z, ...D, l - .4, a.id); if (f && !this.hostile(a, f.a)) return true; // a friend is in the way
    meta.mag--; a.nextFire = t + 60 / W.rpm * (W.auto ? 1.4 : 1.2) + sim.rng.range(.25, person ? 1.3 : .8); sim.combat.shoot(a, it[0], meta.sup, [a.x, oy, a.z], D, { spread: W.spread + (person ? .035 : .022), seed: sim.rng.int(0, 1e9), scale: person ? .6 : 1 }); return true;
  },
  swingAt(a, x, z) { const m = slotOf(a, 'melee'); if (m >= 0) a.slot = m; const y = Math.atan2(x - a.x, z - a.z); a.lock = this.sim.time + .3; a.yaw = y; this.sim.combat.melee(a, y); },
  /** Slip past a herd that is minding its own business: quietly, and by another road if it keeps being in the way. true while doing so */
  skirt(a, q) {
    const t = this.sim.time, C = this.camp(), B = a.boss ? a.base : a.faction === 'dogs' ? C : null; if (a.escort || a.siege || (this.dogs.raid && this.dogs.raid.ids.includes(a.id)) || (a.job === 'follow' && a.boss) || (B && hyp(a.x, a.z, B.x, B.z) < 45)) return false;
    if (a.skirtUntil > t) return !!a.dest; if (t - (a.skirtUntil || -99) > 90) a.skirts = 0; a.skirtUntil = t + 5; if (++a.skirts > 3) { a.skirts = 0; a.trip = a.goal = a.beat = null; } // not this way
    a.fleeUntil = 0; this.flee(a, q.x, q.z, WALK * 1.2); return !!a.dest;
  },
  flee(a, x, z, speed = BOLT) {
    const t = this.sim.time; if (a.fleeUntil > t && a.dest && a.goSpeed >= speed) return; a.fleeUntil = t + 2.5; a.scare = { x, z, until: t + 60 }; const w = this.sim.world, base = a.boss && a.base ? this.sim.nav.free(w.groundCell(a.base.x, a.base.z)) : a.home, hx = w.worldX(base), hz = w.worldZ(base), dh = hyp(a.x, a.z, hx, hz);
    if (dh > 4 && dh < (a.boss ? 400 : 90) && !(a.faction === 'dogs' && a.tz) && // nobody leads them home to the camp
      (hx - a.x) * (x - a.x) + (hz - a.z) * (z - a.z) <= 0) return this.go(a, hx, hz, { node: base, speed }); const b = Math.atan2(a.x - x, a.z - z);
    const h = this.sim.horde; let bn = -1, bv = Infinity; for (const q of [0, .7, -.7, 1.4, -1.4, 2.2, -2.2]) { const nx = clamp(a.x + Math.sin(b + q) * 24, -HALF + 6, HALF - 6), nz = clamp(a.z + Math.cos(b + q) * 24, -HALF + 6, HALF - 6), n = w.groundCell(nx, nz); if ((w.flags[n] & (NF.BLOCKED | NF.WATER)) || w.bOf[n] >= 0) continue; let v = Math.abs(q) * 1.5 + Math.max(0, 80 - (HALF - Math.max(Math.abs(nx), Math.abs(nz)))) / 5; /* not into a corner of the map */ const near = i => { if (h.state[i] !== ZS.DORMANT && h.state[i] !== ZS.DEAD) v++; }; h.queryRadius((a.x + nx) / 2, (a.z + nz) / 2, 11, near); h.queryRadius(nx, nz, 16, near); if (v < bv) { bv = v; bn = n; } }
    if (bn >= 0) this.go(a, w.worldX(bn), w.worldZ(bn), { node: bn, speed, near: 2 }); // towards where there are fewest of them
  },
  fight(a, b) {
    const d = hyp(a.x, a.z, b.x, b.z), brave = FIGHTERS.has(a.role) || a.job === 'guard'; if (!brave || (a.hp < 28 && a.role !== 'guard' && a.role !== 'boss')) return this.flee(a, b.x, b.z, SPRINT);
    if (this.armed(a) >= 0) { const W = ITEMS[a.inv[this.armed(a)][0]]; if (d < Math.min(60, W.range * .75)) { this.halt(a); this.shootAt(a, b.x, b.y + (b.crouch ? .8 : 1.2), b.z, d, true); return; } }
    else if (d < 1.9) { this.halt(a); this.swingAt(a, b.x, b.z); return; } this.go(a, b.x, b.z, { node: b.node, near: 1.2, speed: d > 4 ? SPRINT : JOG });
  },
  /** returns true when the dead have this person's full attention */
  fightDead(a) {
    const h = this.sim.horde, { i, d, n } = a.tz, atBase = !!a.boss && !!a.base && hyp(a.x, a.z, a.base.x, a.base.z) < 14, brave = FIGHTERS.has(a.role) || a.job === 'guard', onRaid = !!this.dogs.raid && this.dogs.raid.ids.includes(a.id), nerve = onRaid ? 10 : atBase ? 9 : a.role === 'survivor' ? 3 : a.role === 'patrol' || a.role === 'raider' ? 4 : 5,
      running = !onRaid && !atBase && this.sim.time - (a.fleeUntil || -99) < 5, many = n >= nerve - (running ? 1 : 0) && a.role !== 'guard'; if (d < 1.9 && !(many && a.hp > 15 && a.dodge !== a.fleeUntil)) { this.halt(a); this.swingAt(a, h.x[i], h.z[i]); return true; }
    if (!brave || a.hp < 30 || many) { if (d < (running ? 22 : 14)) { if (!atBase) a.runUntil = this.sim.time + 12; this.flee(a, h.x[i], h.z[i]); if (d < 1 && a.speed < 1) a.dodge = a.fleeUntil; return true; } return false; }
    const w = this.sim.world, post = hyp(a.x, a.z, w.worldX(a.work), w.worldZ(a.work)); if (this.armed(a) >= 0 && (n >= (a.faction === 'dogs' ? 6 : 3) || d > 4.5 && a.role === 'guard' && a.faction !== 'dogs' && h.state[i] >= ZS.CHASE) && d < 26) { this.halt(a); this.shootAt(a, h.x[i], h.y[i] + 1.25, h.z[i], d, false); return true; }
    if (d < 9 && (a.role !== 'guard' || post < 30)) { this.go(a, h.x[i], h.z[i], { near: 1.2, speed: JOG }); a.slot = Math.max(0, slotOf(a, 'melee')); return true; } return false;
  },

  // --- hearing
  heard(a, x, z, kind, d, by) {
    const t = this.sim.time; if (a.missing) return; if (this.asleep(a) && (kind === 'scream' || GUNS.has(kind)) && d < 120) a.task = null;
    if (GUNS.has(kind)) {
      if (a.faction === 'haven' && !a.boss) { if (a.role === 'guard' && this.sim.society.inHaven(x, z, 20)) a.check = { x, z, until: t + 25 }; } else if (a.faction === 'dogs') { const b = by && this.sim.actors.get(by); if (!(b && b.faction === 'dogs')) { if (a.role === 'patrol' && d < 260 && !a.check) a.check = { x, z, until: t + 90 }; this.intel(x, z, kind); } } else if (a.faction === 'survivors' && !a.boss) { if (a.dispo === 'treacherous' && d < 160 && !a.check) a.check = { x, z, until: t + 60 }; else if (a.dispo === 'wary' && d < 60 && by !== a.id) this.flee(a, x, z); }
    } else if (kind === 'birds_up') { // somebody put those birds up
      if (d < 130 && !a.check && !a.te && ((a.faction === 'dogs' && a.role === 'patrol') || (a.faction === 'survivors' && !a.boss && !a.party && a.dispo === 'treacherous'))) a.check = { x, z, until: t + 45 };
    } else if (kind === 'scream') { if (a.faction === 'haven' && !a.boss && d < 60) a.check = { x, z, until: t + 20 }; } else if (BASE_SOUNDS.has(kind)) { if (a.faction === 'dogs') this.intel(x, z, kind); else if (a.faction === 'survivors' && !a.boss && a.dispo === 'treacherous' && !a.tip) a.tip = { x, z, kind, at: t + 240 }; }
  },
  intel(x, z, kind) { const C = this.camp(), c = this.sim.world.city; if (hyp(x, z, C.x, C.z) < 90 || (GUNS.has(kind) && x + HALF > c.x0 && x + HALF < c.x0 + c.size && z + HALF > c.z0 && z + HALF < c.z0 + c.size)) return; const I = this.dogs.intel, q = I.find(o => hyp(o.x, o.z, x, z) < 60); if (q) { q.at = this.sim.time; q.n++; if (BASE_SOUNDS.has(kind)) q.kind = kind; } else { I.push({ x, z, kind, at: this.sim.time, n: 1 }); if (I.length > 12) I.shift(); } },
  /** walk to a noise and look around. true while busy */
  checkNoise(a, speed = JOG) { const c = a.check; if (!c) return false; if (this.sim.time > c.until || a.failed) { a.check = null; a.failed = false; return false; } this.go(a, c.x, c.z, { near: 4, speed }); if (this.arrived(a)) { if (!c.seen) { c.seen = this.sim.time; c.until = this.sim.time + 5; } a.yaw += .5; } return true; },

  // --- Haven
  sawCrime(list, rec, who) { for (const a of list) if (a.alive) { a.task = null; if (rec.kind === 'murder' || rec.kind === 'assault') { if (a.role === 'guard' || a.role === 'leader') a.angry[who.id] = this.sim.time + 60; } else if (who.kind === 'player') this.say(a, who, rec.kind === 'theft' ? 'Hey! Put that back!' : rec.kind === 'trespass' ? 'What are you doing in there? Get out!' : 'What have you done?', 'bad'); } },
  learned(c) { if (c.kind === 'murder' && c.victimId) for (const d of this.dead) if (d.id === c.victimId) d.known = true; for (const a of this.npcs.values()) if (a.faction === 'haven' && !a.boss) a.op[c.by] = clamp((a.op[c.by] || 0) + (c.kind === 'murder' ? -50 : -5), -100, 100); },
  _workHours(a) { const h = this.sim.hour; if (a.role === 'guard') return a.shift === 0 ? (h >= 6 && h < 18 ? 'work' : h < 21 && h >= 18 ? 'fire' : 'sleep') : (h >= 18 || h < 6 ? 'work' : h < 14 ? 'sleep' : 'fire'); return h < 6 || h >= 22 ? 'sleep' : h < 7.5 || h >= 18 ? 'fire' : 'work'; },
  havenThink(a) {
    const sim = this.sim, t = sim.time, S = sim.society, w = sim.world; for (const r of S.fresh) if (t - r.at < 30 && !r.witnesses.includes(a.id)) { const who = sim.actors.get(r.by); if (who && hyp(who.x, who.z, r.x, r.z) < 22 && hyp(a.x, a.z, r.x, r.z) < 30 && a.check && this.sees(a, who)) S.addWitness(r, a); }
    if (S.pending(a)) {
      a.task = 'report'; if (a.role === 'guard' || a.role === 'leader') { if (!a.reportAt) a.reportAt = t + 2; if (t >= a.reportAt) { a.reportAt = 0; S.report(a); } return; }
      let g = null, bd = Infinity; for (const b of this.npcs.values()) if (b.faction === 'haven' && !b.boss && !b.missing && (b.role === 'guard' || b.role === 'leader')) { const d = hyp(a.x, a.z, b.x, b.z); if (d < bd) { bd = d; g = b; } } if (g) { this.go(a, g.x, g.z, { node: g.node, near: 2.4, speed: JOG }); if (bd < 3.2) { this.halt(a); a.yaw = Math.atan2(g.x - a.x, g.z - a.z); S.report(a); } return; }
    }
    if (this.checkNoise(a)) return; if ((a.role === 'guard' || a.role === 'leader') && this.police(a)) return;
    const what = this._workHours(a); if (what === 'sleep') { this.go(a, w.worldX(a.home), w.worldZ(a.home), { node: a.home }); if (this.arrived(a)) { a.task = 'sleep'; sim.combat.anim(a, ANIM.SIT, .6); } return; } if (a.task === 'sleep') a.task = null;
    if (what === 'fire') { const H = w.sites[0], g = a.id * 2.4, x = H.x - HALF - 1.5 + Math.sin(g) * 3.2, z = H.z - HALF + 6.5 + Math.cos(g) * 3.2; this.go(a, x, z); if (this.arrived(a)) { sim.combat.anim(a, ANIM.SIT, .6); a.yaw = Math.atan2(H.x - HALF - 1.5 - a.x, H.z - HALF + 6.5 - a.z); } return; }
    const wx = w.worldX(a.work), wz = w.worldZ(a.work); if (t > (a.moveAt || 0)) { a.moveAt = t + sim.rng.range(18, 50); const n = w.neighbor(a.work, sim.rng.int(0, 3)); a.spot = n >= 0 && !(w.flags[n] & NF.BLOCKED) && w.bOf[n] === w.bOf[a.work] ? n : a.work; } const s = a.spot ?? a.work; this.go(a, w.worldX(s), w.worldZ(s), { node: s, near: .8 });
    if (this.arrived(a)) { if (a.role === 'guard' || a.role === 'leader') { if (a.turnAt === undefined || t > a.turnAt) { a.turnAt = t + sim.rng.range(4, 9); a.yaw = (a.role === 'guard' ? Math.PI / 2 : 0) + sim.rng.range(-.9, .9); } } else if (hyp(a.x, a.z, wx, wz) < 2) sim.combat.anim(a, ANIM.WORK, .6); }
  },
  /** guards deal with people the community has a problem with */
  police(a) {
    const sim = this.sim, t = sim.time, S = sim.society; if (sim.story?.hold) return false; // nobody is arrested or turned out while the beacon burns
    for (const p of sim.players.online()) {
      const d = hyp(a.x, a.z, p.x, p.z); if (d > 40) continue; const st = S.standing('haven', p.id); if (st !== 'wanted' && st !== 'banished') continue; const inside = S.inHaven(p.x, p.z, 6); if (!inside) { if (d > 25) delete a.warned[p.id]; continue; } if (!this.sees(a, p, 40)) continue;
      if (st === 'banished') { if (!a.warned[p.id]) { a.warned[p.id] = t; this.say(a, p, 'You are not welcome here. Turn round and walk, or we shoot.', 'bad'); } else if (t - a.warned[p.id] > 14) a.angry[p.id] = t + 45; a.yaw = Math.atan2(p.x - a.x, p.z - a.z); a.lock = t + .5; return true; }
      if (t < (p.arrestAt || 0)) continue; a.task = 'arrest'; this.go(a, p.x, p.z, { node: p.node, near: 2.2, speed: JOG }); if (d < 3) { this.halt(a); p.arrestAt = t + 40; p.arrests = (p.arrests || 0) + 1; if (p.arrests > 3) { p.arrests = 0; S.add('haven', p.id, -12, 'You ignored the guards'); } else this.openArrest(a, p); } return true;
    } return false;
  },

  // --- the Quarry Dogs
  camp() { const s = this.sim.world.sites.find(q => q.id === 'raiders'); return { x: s.x - HALF, z: s.z - HALF, gx: s.x - HALF - 46, gz: s.z - HALF }; },
  dogThink(a) {
    const sim = this.sim, D = this.dogs, t = sim.time, w = sim.world, C = this.camp(); a.siege = false; if (D.raid && D.raid.ids.includes(a.id)) return this.raidThink(a, D.raid); if (D.scout && D.scout.id === a.id) return this.scoutThink(a, D.scout);
    if (this.shakedown(a)) return; if (this.checkNoise(a)) return; const night = sim.hour < 6 || sim.hour > 22;
    if (a.role === 'patrol') {
      const lead = [...this.npcs.values()].find(b => b.faction === 'dogs' && b.role === 'patrol' && !(D.raid && D.raid.ids.includes(b.id)) && !(D.scout && D.scout.id === b.id)); if (lead && lead !== a) { if (hyp(a.x, a.z, lead.x, lead.z) > 4) this.go(a, lead.x + (a.id % 2 ? 1.5 : -1.5), lead.z + 1.5, { near: 2.2, speed: lead.speed > .5 ? JOG : WALK }); return; }
      if (a.failed || !a.beat || (this.arrived(a) && t > a.beatAt)) { a.failed = false; a.beat = night ? { x: C.x - 8, z: C.z + 4 } : sim.nav.quiet(sim.rng, p => hyp(p.x, p.z, C.x, C.z) < 460 && p.x > w.city.x0 + w.city.size - HALF + 25) || { x: C.x - 8, z: C.z + 4 }; a.beatAt = t + 1e9; this.go(a, a.beat.x, a.beat.z, { node: a.beat.node, near: 3 }); } else { this.go(a, a.beat.x, a.beat.z, { node: a.beat.node, near: 3 }); if (this.arrived(a) && a.beatAt > t + 1e6) a.beatAt = t + sim.rng.range(15, 60); } return;
    }
    const n = night && a.role !== 'guard' ? a.home : a.work; this.go(a, w.worldX(n), w.worldZ(n), { node: n }); if (this.arrived(a)) { if (night && a.role !== 'guard') { a.task = 'sleep'; sim.combat.anim(a, ANIM.SIT, .6); } else if (a.role === 'guard') { if (t > (a.turnAt || 0)) { a.turnAt = t + sim.rng.range(4, 9); a.yaw = -Math.PI / 2 + sim.rng.range(-1.2, 1.2); } } else sim.combat.anim(a, ANIM.SIT, .6); }
  },
  /** somebody alone on the road pays: half their food and ammunition. Now and then one of them has had enough and it comes to shooting */
  shakedown(a) {
    const t = this.sim.time; for (const b of this.npcs.values()) {
      if (b.faction !== 'survivors' || b.boss || t < (b.paidUntil || 0) || b.task === 'fight' || Math.abs(b.y - a.y) > 2) continue; const d = hyp(a.x, a.z, b.x, b.z); if (d > 16 || !this.sees(a, b, 16)) continue; if (d > 3) { this.go(a, b.x, b.z, { node: b.node, near: 2, speed: JOG }); return true; }
      this.halt(a); this.halt(b); a.yaw = Math.atan2(b.x - a.x, b.z - a.z); b.yaw = a.yaw + Math.PI; b.paidUntil = t + 900; if (b.dispo !== 'treacherous' && this.sim.rng.chance(.12)) { a.angry[b.id] = b.angry[a.id] = t + 60; return true; }
      b.inv.forEach((s, i) => { if (s && ['food', 'ammo'].includes(ITEMS[s[0]].kind) && s[1] > 1) Inv.transfer(b.inv, i, s[1] >> 1, a.inv, 60); }); b.waitUntil = t + 4; return true;
    } return false;
  },
  basesNear(x, z, r) { const S = this.sim.structs, own = new Map(); for (const s of S.all.values()) if (typeof s.owner === 'number' && S.complete(s)) { const c = S.pos(s); if (hyp(c.x, c.z, x, z) < r) { const q = own.get(s.owner) || { x: 0, z: 0, n: 0, owner: s.owner }; q.x += c.x; q.z += c.z; q.n++; own.set(s.owner, q); } } let b = null; for (const q of own.values()) if (!b || q.n > b.n) b = q; return b && { x: b.x / b.n, z: b.z / b.n, n: b.n, owner: b.owner }; },
  scoutThink(a, s) {
    const C = this.camp(); if (s.state === 'go') { this.go(a, s.x, s.z, { near: 24, speed: JOG }); if (this.arrived(a) || hyp(a.x, a.z, s.x, s.z) < 25) { s.found = this.basesNear(s.x, s.z, 60); s.state = 'back'; } else if (a.failed || this.sim.time - s.at > 900) { a.failed = false; s.state = 'back'; } return; }
    this.go(a, C.x - 10, C.z + 4, { near: 6, speed: JOG }); if (this.arrived(a) || a.failed) { a.failed = false; this.dogs.scout = null; this.dogs.intel = this.dogs.intel.filter(q => hyp(q.x, q.z, s.x, s.z) > 70); if (s.found) this.dogs.base = { ...s.found, at: this.sim.time, raidAt: this.sim.time + this.sim.rng.range(50, 130) }; }
  },
  dogsPlan() {
    const D = this.dogs, t = this.sim.time, C = this.camp(), all = [...this.npcs.values()].filter(a => a.faction === 'dogs'); if (!all.length) { D.raid = D.scout = null; return; } D.intel = D.intel.filter(q => t - q.at < 900);
    if (D.scout && !this.npcs.has(D.scout.id)) { D.scout = null; D.intel.shift(); } // nobody came back, nothing learned
    if (!D.scout && !D.raid && !D.base && t > D.nextRaid) { const q = D.intel.find(o => BASE_SOUNDS.has(o.kind) || o.kind === 'grudge' || o.n >= 3), a = q && all.filter(b => (b.role === 'patrol' || b.role === 'raider') && b.hp > 50 && !b.te).sort((m, n) => hyp(m.x, m.z, q.x, q.z) - hyp(n.x, n.z, q.x, q.z))[0]; if (a) { D.scout = { id: a.id, x: q.x, z: q.z, state: 'go', at: t, found: null }; a.check = null; a.task = null; } }
    if (D.base && !D.raid && t > D.base.raidAt) { const ids = all.filter(b => b.role !== 'guard' && b.role !== 'boss' && b.hp > 50 && !(D.scout && D.scout.id === b.id)).slice(0, 5).map(b => b.id); if (ids.length >= 2) { D.raid = { ...D.base, ids, state: 'muster', until: t + 60 }; for (const id of ids) { const b = this.npcs.get(id); b.task = null; b.check = null; } } else D.base = null; }
    const R = D.raid; if (!R) return; const men = R.ids = R.ids.filter(id => this.npcs.has(id)); const ppl = men.map(id => this.npcs.get(id)); if (men.length < 2 && R.state !== 'home') { R.state = 'home'; R.until = t + 300; }
    if (R.state === 'muster' && (t > R.until || ppl.every(b => hyp(b.x, b.z, C.gx, C.gz) < 9))) { R.state = 'march'; R.until = t + 600; } if (R.state === 'march') { if (ppl.some(b => hyp(b.x, b.z, R.x, R.z) < 26)) { R.state = 'sack'; R.until = t + 160; this.sim.out.to(R.owner, { t: 'toast', text: 'Raiders are at your base', tone: 'bad' }); } else if (t > R.until) { R.state = 'home'; R.until = t + 300; } }
    if (R.state === 'sack' && (t > R.until || !this.basesNear(R.x, R.z, 45))) { R.state = 'home'; R.until = t + 400; } if (R.state === 'home' && (t > R.until || !men.length || ppl.every(b => hyp(b.x, b.z, C.x, C.z) < 40))) { D.raid = null; D.base = null; D.nextRaid = t + 1200; D.intel = []; }
  },
  raidThink(a, R) {
    const C = this.camp(), k = R.ids.indexOf(a.id), S = this.sim.structs; if (R.state === 'muster') return this.go(a, C.gx, C.gz + (k - 2) * 1.6, { near: 2, speed: JOG }); if (R.state === 'home') return this.go(a, C.x - 8, C.z + 4 + k, { near: 4, speed: JOG });
    a.siege = hyp(a.x, a.z, R.x, R.z) < 60; if (R.state === 'march') return this.go(a, R.x + Math.sin(k * 1.3) * 3, R.z + Math.cos(k * 1.3) * 3, { near: 6, speed: JOG });
    let s = S.all.get(a.prey); if (!s) { let bv = Infinity; for (const q of S.all.values()) if (q.owner === R.owner && S.complete(q)) { const c = S.pos(q), d = hyp(c.x, c.z, a.x, a.z), full = q.store && q.store.some(e => e); if (hyp(c.x, c.z, R.x, R.z) > 50) continue; const v = d - (full ? 60 : 0) - (q.def === 'generator' ? 25 : 0) + (k * 7 + q.id) % 11; if (v < bv) { bv = v; s = q; } } a.prey = s ? s.id : 0; } if (!s) return;
    const c = S.pos(s); if (S.dist(s, a) < 2.3) { this.halt(a); if (s.store && s.store.some(e => e)) { for (let i = 0; i < s.store.length; i++) if (s.store[i]) Inv.transfer(s.store, i, s.store[i][1], a.inv, 60); S.storeChanged(s); if (s.store.every(e => !e) || Inv.weight(a.inv) > 55) a.robbed = s.id; } this.hitStruct(a, s); } else { this.go(a, c.x, c.z, { near: 1.4, speed: JOG }); if (a.failed) { a.failed = false; a.prey = 0; } }
  },
  dogKilled(a, killer, seen) {
    const id = killer.kind === 'player' ? killer.id : killer.boss; if (!id) return; if (!seen && !this.sim.rng.chance(.6)) return; const D = this.dogs, t = this.sim.time; D.grudge[id] = (D.grudge[id] || 0) + 1; const b = this.sim.structs.basesOf(id); D.nextRaid = Math.min(D.nextRaid, t + 60);
    if (b.length && !D.raid) { const c = this.sim.structs.pos(b[0]), q = this.basesNear(c.x, c.z, 60); D.base = { ...q, owner: id, at: t, raidAt: t + 120 }; } else D.intel.push({ x: killer.x, z: killer.z, kind: 'grudge', at: t, n: 1 });
  },

  // --- people on the road
  roamThink(a) {
    if (a.lame) return this.sim.happen.wait(a); if (a.hunter && this.sim.ties.seek(a)) return; if (a.party && this.sim.happen.walkWith(a)) return; // hurt by the road, or on the road with others (happenings.js)
    const sim = this.sim, t = sim.time; if (a.tip && t > a.tip.at) { this.intel(a.tip.x, a.tip.z, a.tip.kind); a.tip = null; } // word of a loud base is worth something to the Dogs
    for (const p of sim.players.online()) {
      const d = hyp(a.x, a.z, p.x, p.z); if (d > 16 || !this.sees(a, p, 16)) continue; const at = Math.abs(((Math.atan2(a.x - p.x, a.z - p.z) - p.yaw + 9.4248) % 6.2832) - 3.1416), op = this.op(a, p), seen = a.met[p.id];
      if (!seen || t - seen > 600) { a.met[p.id] = t; a.near0 = t; this.say(a, p, op < -20 ? 'You. Stay away from me.' : a.stay ? sim.places.hello(a) : a.dispo === 'wary' ? 'That is close enough.' : 'Easy. I am not looking for trouble.', op < -20 || a.dispo === 'wary' ? 'warn' : 'talk'); }
      if (p.aim && at < .15 && d < 12) { a.aimed = (a.aimed || 0) + 1; if (a.aimed === 4) this.say(a, p, 'Point that somewhere else!', 'bad'); if (a.aimed > 14 && a.dispo !== 'friendly') { a.angry[p.id] = t + 40; a.aimed = 0; } } else a.aimed = 0;
      if (a.dispo === 'treacherous' && op < 40 && d < 10 && t - (a.near0 || t) > 12 && (at > 2 || p.hp < 45) && ![...sim.players.online()].some(q => q !== p && hyp(q.x, q.z, a.x, a.z) < 30)) { a.angry[p.id] = t + 60; return; }
      if (a.dispo === 'wary' && d < 5 && !(a.talkUntil > t)) return this.flee(a, p.x, p.z); if (d < 5 || a.talkUntil > t) { this.halt(a); a.yaw = Math.atan2(p.x - a.x, p.z - a.z); return; }
    }
    if (a.stay && sim.places.live(a)) return; // at home in one of the outer places (placelife.js)
    if (a.visit) { this.go(a, a.visit.x, a.visit.z, { near: 6 }); if (t > a.visit.until || a.failed) { a.visit = null; a.failed = false; } else if (this.arrived(a)) sim.combat.anim(a, ANIM.SIT, .6); return; }
    if (this.checkNoise(a, WALK)) return; if (a.trip) { this.go(a, a.trip.x, a.trip.z, { node: a.trip.node, near: 4 }); if (a.failed || this.arrived(a)) { a.trip = null; a.failed = false; } return; }
    if (!this.scavenge(a, 330, 26)) a.trip = this.elsewhere(a); // pockets full or nothing left here: move on
  },
  /** walk into buildings and take real loot. returns true while there is something to do */
  scavenge(a, range, maxW) {
    const sim = this.sim, t = sim.time, L = sim.loot, w = sim.world; if (a.waitUntil > t) return true; let G = a.goal; if (G && (t > G.until || !G.spots.length || a.failed)) { a.goal = G = null; a.failed = false; a.waitUntil = t + sim.rng.range(3, 12); return true; }
    if (!G) { if (Inv.weight(a.inv) > maxW) return false; const c = w.buildings.filter(b => { if (b.site === 'haven' || b.site === 'raiders') return false; const d = hyp(b.x + b.w / 2 - HALF, b.z + b.d / 2 - HALF, a.x, a.z); return d < range && d > 5; }); if (!c.length) { const p = sim.rng.pick(sim.nav.pts); a.goal = { b: -1, spots: [], until: t }; this.go(a, p.x, p.z, { near: 3 }); a.waitUntil = t + 60; return true; }
      for (let k = 0; k < 5; k++) { const b = sim.rng.pick(c); let dead = 0; sim.horde.queryRadius(b.x + b.w / 2 - HALF, b.z + b.d / 2 - HALF, 24, () => dead++); const spots = L.spotsOf(b.id).filter(i => L.spots[i].n < N * N && L.get(i)).slice(0, 5); if (dead > 4 || !spots.length) continue; a.goal = G = { b: b.id, spots, until: t + 400 }; break; } if (!G) { a.waitUntil = t + 4; if (++a.dry > 3 || !(a.dry > 0)) { a.dry = 0; return false; } return true; } a.dry = 0; }
    const i = G.spots[0], s = L.spots[i]; if (!L.get(i)) { G.spots.shift(); return true; } this.go(a, s.x, s.z, { node: s.n, near: 1.2 }); if (this.arrived(a)) { L.takeInto(i, a.inv, maxW + 6); G.spots.shift(); sim.combat.anim(a, ANIM.USE, 1.2); sim.noise(a.x, a.y, a.z, 'loot', { by: a.id, node: a.node }); a.waitUntil = t + sim.rng.range(2, 6); } return true;
  },
  elsewhere(a) { const C = this.camp(); return this.sim.nav.quiet(this.sim.rng, q => { const d = hyp(q.x, q.z, a.x, a.z); return d > 200 && d < 800 && !this.sim.society.inHaven(q.x, q.z, 20) && hyp(q.x, q.z, C.x, C.z) > 120; }); },
  edgeRoad() { const l = this.sim.nav.pts.filter(q => Math.max(Math.abs(q.x), Math.abs(q.z)) > HALF - 30); return l.length ? this.sim.rng.pick(l) : null; },
  /** a radio mast is calling: somebody who hears it may come. New faces walk in from the edge of the map. */
  radioCall(s) {
    const c = this.sim.structs.pos(s), free = [...this.npcs.values()].filter(a => a.faction === 'survivors' && !a.boss && a.dispo !== 'treacherous' && !a.visit && !((a.op[s.owner] || 0) < -10)), t = this.sim.time; let a = free.sort((p, q) => hyp(p.x, p.z, c.x, c.z) - hyp(q.x, q.z, c.x, c.z))[0];
    if ([...this.npcs.values()].filter(q => q.faction === 'survivors' && !q.boss).length < 6) { const p = this.edgeRoad(); if (p) a = this.newRoamer(p) || a; } if (!a) return false; a.visit = { x: c.x + 3, z: c.z + 3, until: t + 1500 }; a.goal = null; return true;
  },

  // --- people who joined a player
  _chest(a, test) { let b = null, bd = 60; const S = this.sim.structs; for (const s of S.all.values()) if (s.store && S.complete(s) && s.def === 'chest' && S.friendly(a, s) && test(s.store)) { const c = S.pos(s), d = hyp(c.x, c.z, a.x, a.z); if (d < bd) { bd = d; b = s; } } return b; },
  /** walk to a chest and take something; true while on the way */
  _fetch(a, item, n) { const s = this._chest(a, st => Inv.count(st, item) > 0); if (!s) return false; const c = this.sim.structs.pos(s); if (this.sim.structs.dist(s, a) < 2.2) { const i = s.store.findIndex(q => q && q[0] === item); Inv.transfer(s.store, i, Math.min(n, s.store[i][1]), a.inv, 60); this.sim.structs.storeChanged(s); return true; } this.go(a, c.x, c.z, { near: 1.5 }); return !a.failed; },
  _stash(a, keep) { const has = a.inv.findIndex((s, i) => s && !keep(s, i)); if (has < 0) return false; const s = this._chest(a, st => st.some(q => !q)), B = a.base; if (!s) { if (!B) return false; if (hyp(a.x, a.z, B.x, B.z) < 4) { const q = Inv.takeAt(a.inv, has, a.inv[has][1]); this.sim.loot.drop(q[0], q[1], q[2], a.x, a.y, a.z, a.node); return true; } this.go(a, B.x, B.z, { near: 2.5 }); return !a.failed; } const c = this.sim.structs.pos(s); if (this.sim.structs.dist(s, a) < 2.2) { Inv.transfer(a.inv, has, a.inv[has][1], s.store, Infinity); this.sim.structs.storeChanged(s); return true; } this.go(a, c.x, c.z, { near: 1.5 }); return !a.failed; },
  escortThink(a) { const p = this.sim.actors.get(a.escort); if (this.sim.society.inHaven(a.x, a.z)) { const id = a.escort; a.escort = 0; a.missing = false; this.halt(a); this.finishQuest('missing', id); return; } if (p && hyp(a.x, a.z, p.x, p.z) > 3) this.go(a, p.x, p.z, { node: p.node, near: 2.2, speed: p.speed > 4 ? 4.6 : JOG }); else this.halt(a); },
  recruitThink(a) {
    const sim = this.sim, t = sim.time, boss = sim.players.all.get(a.boss), B = a.base; if (a.failed) { a.failed = false; a.waitUntil = t + 3; } if (a.waitUntil > t) return; const keep = s => ITEMS[s[0]].kind === 'weapon' || ITEMS[s[0]].kind === 'melee' || ITEMS[s[0]].kind === 'ammo' || s[0] === 'hammer' || s[0] === 'bandage';
    if (a.job === 'follow' && boss && boss.connected && boss.alive) { if (hyp(a.x, a.z, boss.x, boss.z) > 3.5) this.go(a, boss.x, boss.z, { node: boss.node, near: 2.5, speed: boss.speed > 4 ? 4.8 : JOG }); else this.halt(a); return; }
    if (a.job === 'chop') {
      if (Inv.count(a.inv, 'log') >= 3) { if (this._stash(a, s => s[0] !== 'log')) return; } if (!Inv.count(a.inv, 'axe')) { if (this._fetch(a, 'axe', 1)) return; return this.idle(a, 'I need an axe. Put one in a crate.'); }
      const log = sim.loot.nearest(a.x, a.z, 9, L => L.item === 'log'); if (log) { this.go(a, log.x, log.z, { near: 1 }); if (this.arrived(a)) sim.loot.takeInto(log.id, a.inv, 60); return; }
      const w = sim.world; let T = w.trees[a.tree]; if (!T || T.felled) { let bd = 70; T = null; const c = w.groundCell(B.x, B.z), cx = c % N, cz = c / N | 0; for (let j = -60; j <= 60; j++) for (let i = -60; i <= 60; i++) { const q = w.treeAt.get((cz + j) * N + cx + i); if (q === undefined || a.badTrees?.has(q)) continue; const d = Math.hypot(i, j); if (d < bd && d > 5) { bd = d; T = w.trees[q]; } } a.tree = T ? T.id : -1; if (!T) return this.idle(a, 'No trees left near here.'); }
      const dT = hyp(a.x, a.z, T.x, T.z); if (dT < 2.1 || (dT < 2.5 && this.arrived(a))) { this.halt(a); if (t > (a.nextBash || 0)) { a.nextBash = t + 1.2; a.slot = a.inv.findIndex(s => s && s[0] === 'axe'); a.yaw = Math.atan2(T.x - a.x, T.z - a.z); sim.combat.anim(a, ANIM.MELEE, .8); sim.loot.chop(a, T.id, 45); } } else { this.go(a, T.x, T.z, { near: 1.7 }); if (a.failed || this.arrived(a)) { a.failed = false; a.tree = -1; (a.badTrees ||= new Set()).add(T.id); } } return; // no way to stand beside it: try another
    }
    if (a.job === 'build') {
      let s = null, bd = 70; const S = sim.structs; for (const q of S.all.values()) { if (!S.friendly(a, q)) continue; const def = BUILDABLES[q.def], c = S.pos(q), d = hyp(c.x, c.z, a.x, a.z); if (d >= bd) continue; const lack = S.complete(q) ? (q.hp < def.hp * .85 ? Object.keys(def.cost) : null) : Object.keys(def.cost).filter(m => (q.got[m] || 0) < def.cost[m]); if (!lack || !lack.some(m => Inv.count(a.inv, m) || this._chest(a, st => Inv.count(st, m)))) continue; bd = d; s = q; a.lack = lack; }
      if (!s) { if (this._stash(a, keep)) return; return this.idle(a); } if (!Inv.count(a.inv, 'hammer')) { if (this._fetch(a, 'hammer', 1)) return; return this.idle(a, 'I need a hammer. Put one in a crate.'); } const m = a.lack.find(q => Inv.count(a.inv, q)); if (!m) { for (const q of a.lack) if (this._fetch(a, q, 12)) return; return this.idle(a); }
      if (S.dist(s, a) < 2.6) { this.halt(a); const c = S.pos(s); a.yaw = Math.atan2(c.x - a.x, c.z - a.z); if (t > (a.nextBash || 0)) { a.nextBash = t + .9; if (S.hammer(a, s.id)) a.waitUntil = t + 2; } } else { const c = S.pos(s); this.go(a, c.x, c.z, { near: 1.8 }); } return;
    }
    if (a.job === 'forage') { const full = Inv.weight(a.inv) > 24; if (full || a.unload) { a.unload = this._stash(a, keep); if (a.unload) return; } if (this.scavenge(a, 260, 24)) return; }
    this.idle(a);
  },
  idle(a, why) { const B = a.base, t = this.sim.time; if (why && t > (a.sayAt || 0)) { a.sayAt = t + 120; const p = this.sim.players.all.get(a.boss); if (p && p.connected) this.say(a, p, why, 'warn'); } if (B && hyp(a.x, a.z, B.x, B.z) > 7) this.go(a, B.x + Math.sin(a.id) * 4, B.z + Math.cos(a.id) * 4, { near: 2.5 }); else if (t > (a.turnAt || 0)) { a.turnAt = t + 6; a.yaw += this.sim.rng.range(-1.5, 1.5); } },
  quit(a, betray) {
    const p = this.sim.players.all.get(a.boss), S = this.sim.structs; if (betray) { const s = this._chest(a, st => st.some(q => q)); if (s) { for (let i = 0; i < s.store.length; i++) if (s.store[i]) Inv.transfer(s.store, i, s.store[i][1], a.inv, 60); S.storeChanged(s); } for (const q of S.all.values()) if (q.owner === a.boss && BUILDABLES[q.def].gate && S.complete(q)) S.setOpen(q, true, a.id); }
    a.op[a.boss] = -40; a.boss = 0; a.job = null; a.base = null; a.visit = null; a.goal = null; a.faction = 'survivors'; a.role = 'survivor'; if (p) this.sim.out.to(p.id, { t: 'toast', text: betray ? `${a.name} robbed your stores and left the gate open` : `${a.name} has left you`, tone: 'bad' }); this.sim.out.all({ t: 'actor', ...this.card(a) });
  },
  daily() {
    const day = this.sim.day, Q = this.quests, t = this.sim.time; if (this.stockDay !== day) this.restock();
    for (const a of [...this.npcs.values()]) if (a.boss && a.fedDay < day) { a.fedDay = day; const food = ['beans', 'cooked_meat', 'jerky', 'potato', 'apple'], s = this._chest(a, st => food.some(f => Inv.count(st, f))); let ate = food.some(f => Inv.take(a.inv, f, 1)); if (!ate && s) { ate = food.some(f => Inv.take(s.store, f, 1)); this.sim.structs.storeChanged(s); } a.loyalty = clamp(a.loyalty + (ate ? 6 : -22), 0, 100); if (!ate) { const p = this.sim.players.all.get(a.boss); if (p && p.connected) this.say(a, p, 'There was nothing to eat today.', 'warn'); } }
    for (const a of [...this.npcs.values()]) if (a.boss && a.loyalty < 20) this.quit(a, a.dispo === 'treacherous' || this.sim.rng.chance(.35));
    if (Q.antibiotics.state !== 'done' && Q.antibiotics.state !== 'failed' && day > 6) { Q.antibiotics.state = 'failed'; const w = [...this.npcs.values()].find(a => a.role === 'cook'); if (w) this.sim.combat.kill(w, { kind: 'infection' }); }
    if (Q.missing.state !== 'done' && Q.missing.state !== 'failed' && day > 8) { const w = [...this.npcs.values()].find(a => a.missing && !a.escort); if (w) this.sim.combat.kill(w, { kind: 'bleed' }); }
    if (t > (this.nextArrival ??= t + 500)) { this.nextArrival = t + 500; if ([...this.npcs.values()].filter(a => a.faction === 'survivors' && !a.boss).length < 7) { const p = this.edgeRoad(); if (p) this.newRoamer(p); } } // somebody new walks in from outside
    if (t > (this.nextDog ??= t + 700)) { this.nextDog = t + 700; this.newDog(); }
    for (const s of this.sim.structs.all.values()) if (BUILDABLES[s.def].recruits && s.on && typeof s.owner === 'number' && t > (s.nextCall ??= t + 120)) { s.nextCall = t + 400; this.radioCall(s); }
  },
};
