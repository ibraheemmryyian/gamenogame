// Player identity, validated movement, body needs, inventory use, crafting, death and respawn.
import { randomUUID } from 'node:crypto';
import { N, SPEED, NF, GROWN } from '../../shared/constants.js';
import { ITEMS, RECIPES, LEARNABLE } from '../../shared/items.js';
import { condOf } from '../../shared/loot.js';
import { SKILLS, STAGES, levelOf, rankOf, kitFor, KEEP_ON_DEATH, scavExtra, craftTime, repairBonus, medHeal, medTime, freshProgress, freshRecord } from '../../shared/progress.js';
import { NOISE } from '../../shared/noise.js';
import { BUILDABLES } from '../../shared/buildables.js';
import { ANIM } from '../../shared/protocol.js';
import { has } from './callings.js';
import * as Inv from './inv.js';
import { clamp, hyp, isCount } from './util.js';
import { held } from './combat.js';
import { BLOCK, canBlock } from './unrealfeel.js';

const COAST = [60 + GROWN, 735 + GROWN], G = 9.81, SAFE_FALL = 3.4, HANG = 1.9, LINGER = 15, AIR_S = 1.9;
const SAVE = ['id', 'token', 'name', 'look', 'x', 'y', 'z', 'yaw', 'pitch', 'hp', 'stamina', 'food', 'water', 'infection', 'bleed', 'inv', 'slot', 'alive', 'kills', 'murders', 'born', 'allies', 'asked', 'credit', 'quests', 'perch', 'diedAt', 'carry', 'crew', 'known', 'skills', 'record'];
const BONUS = { wild: ['herbs', 'cloth'], suburb: ['cloth', 'tin'], city: ['scrap', 'nails'], downtown: ['electronics', 'scrap'], military: ['ammo_9mm', 'scrap'], raiders: ['scrap', 'nails'], haven: ['cloth'] }; // a skilled searcher's extra find, by zone

export class Players {
  constructor(sim) { this.sim = sim; this.all = new Map(); this.byToken = new Map(); this.tNeeds = 0; this.crews = new Map(); this.nextCrew = 1; }
  *online() { for (const p of this.all.values()) if (p.connected && p.alive) yield p; }
  onlineCount() { let n = 0; for (const p of this.all.values()) if (p.connected) n++; return n; }
  allied(a, b) { if (a === b) return true; const p = this.all.get(a), q = this.all.get(b); return !!(p && q && ((p.allies.includes(b) && q.allies.includes(a)) || (p.crew && p.crew === q.crew))); }
  /** may this person work on wood built for a crew? Only its members, for as long as they are members */
  inCrew(p, cr) { return !!cr && this.crews.has(cr) && p.crew === cr; }
  crewOf(p) { return p.crew ? this.crews.get(p.crew) || null : null; }

  // --- crews: a community base. Everything a member builds belongs to the crew; members share timber, doors, crates and beds
  crewCmd(p, args) {
    const [verb = '', ...rest] = args.trim().split(/\s+/), arg = rest.join(' ').trim(), c = this.crewOf(p), who = () => [...this.all.values()].find(o => o !== p && o.name.toLowerCase() === arg.toLowerCase()), tell = (c, text) => { for (const id of c.members) if (id !== p.id) this.sim.out.to(id, { t: 'toast', text, tone: 'good' }); };
    switch (verb.toLowerCase()) {
      case '': return c ? `${c.name}: ${c.members.map(id => this.all.get(id)?.name || '?').join(', ')}` : 'You are in no crew. /crew new NAME starts one';
      case 'new': { if (c) return `You are already in ${c.name}`; const name = this.cleanName(arg).slice(0, 24); if (!arg) return 'Give the crew a name'; if ([...this.crews.values()].some(q => q.name.toLowerCase() === name.toLowerCase())) return 'That name is taken'; const id = this.nextCrew++; this.crews.set(id, { id, name, boss: p.id, members: [p.id], asked: [] }); p.crew = id; this.sendCrew(p); return `You founded ${name}. /crew invite NAME brings people in`; }
      case 'invite': { if (!c) return 'Start a crew first: /crew new NAME'; const q = who(); if (!q) return 'Nobody by that name'; if (q.crew === c.id) return `${q.name} is already one of you`; if (!c.asked.includes(q.id)) c.asked.push(q.id); this.sim.out.to(q.id, { t: 'toast', text: `${p.name} asks you into ${c.name}. Type /crew join ${c.name}`, tone: 'good' }); return `Asked ${q.name} in`; }
      case 'join': { const k = [...this.crews.values()].find(q => q.name.toLowerCase() === arg.toLowerCase()); if (!k || !k.asked.includes(p.id)) return 'Nobody asked you into that crew'; if (c) this.leaveCrew(p); k.asked = k.asked.filter(i => i !== p.id); k.members.push(p.id); p.crew = k.id; tell(k, `${p.name} joined ${k.name}`); for (const id of k.members) { const m = this.all.get(id); if (m) this.sendCrew(m); } return `You joined ${k.name}. Its walls are yours to build and mend`; }
      case 'leave': { if (!c) return 'You are in no crew'; this.leaveCrew(p); return `You left ${c.name}. What you built for it stays theirs`; }
      case 'kick': { if (!c || c.boss !== p.id) return 'Only whoever founded the crew can do that'; const q = who(); if (!q || q.crew !== c.id) return 'Not one of yours'; this.leaveCrew(q); this.sim.out.to(q.id, { t: 'toast', text: `You are out of ${c.name}`, tone: 'bad' }); return `${q.name} is out`; }
    } return 'Crew: /crew, /crew new NAME, /crew invite NAME, /crew join CREW, /crew leave, /crew kick NAME';
  }
  leaveCrew(p) { const c = this.crewOf(p); p.crew = 0; this.sendCrew(p); if (!c) return; c.members = c.members.filter(i => i !== p.id); if (!c.members.length) { this.crews.delete(c.id); return; } if (c.boss === p.id) c.boss = c.members[0]; for (const id of c.members) { const m = this.all.get(id); if (m) { this.sim.out.to(id, { t: 'toast', text: `${p.name} left ${c.name}`, tone: 'bad' }); this.sendCrew(m); } } }
  crewView(p) { const c = this.crewOf(p); return c ? { id: c.id, name: c.name, boss: c.boss, members: c.members.map(id => ({ id, name: this.all.get(id)?.name || '?' })) } : null; }
  sendCrew(p) { if (this.sim.ready) this.sim.out.to(p.id, { t: 'crew', crew: this.crewView(p) }); }
  serializeCrews() { return { next: this.nextCrew, list: [...this.crews.values()] }; }
  restoreCrews(d) { if (!d) return; this.nextCrew = d.next; for (const c of d.list) this.crews.set(c.id, c); for (const p of this.all.values()) if (p.crew && !this.crews.has(p.crew)) p.crew = 0; }
  cleanName(s) { const n = String(s).replace(/[\u0000-\u001f\u007f<>]/g, '').trim().slice(0, 20); return n || 'Survivor'; }

  /** connect with a token; unknown or missing tokens make a new person */
  join(name, token) {
    let p = token ? this.byToken.get(token) : null; const fresh = !p;
    if (!p) {
      const id = this.sim.actorId(); p = { id, kind: 'player', token: randomUUID(), name: this.cleanName(name), faction: null, role: 'player', look: { body: id & 1 ? 'm' : 'f', outfit: id % 6, seed: this.sim.rng.int(0, 1e6) }, kills: 0, murders: 0, allies: [], asked: [], credit: {}, quests: {}, alive: false, ...freshProgress() };
      this._transient(p); this.all.set(id, p); this.byToken.set(p.token, p); this._reset(p); this._place(p, this.coast());
    } else if (name) p.name = this.cleanName(name);
    p.connected = true; p.lingerUntil = 0; if (p.alive) this.sim.actors.set(p.id, p); return { p, fresh };
  }
  _transient(p) { Object.assign(p, { connected: false, speed: 0, budget: 1, air: 0, sunk: false, jump: 0, lastState: 0, fall: null, crouch: false, aim: false, light: false, block: false, blockedAt: -1, mv: 0, anim: 0, animUntil: 0, hist: [], reload: null, busy: null, openStore: 0, invDirty: true, stepAt: 0, loud: 0, lastHurt: -99, trail: { x: p.x, z: p.z, t: 0 } }); }
  _reset(p) {
    Object.assign(p, { hp: 100, stamina: 100, food: 80, water: 80, infection: 0, bleed: 0, slot: 0, alive: true, perch: 0, carry: [], kills: 0, born: this.sim.time, inv: Inv.empty(), yaw: Math.PI / 2, pitch: 0 }); this._transient(p);
    for (const [id, n] of [['knife', 1], ['flashlight', 1], ['bandage', 1], ['water', 1], ...kitFor(rankOf(p.record?.done || []))]) Inv.add(p.inv, id, n); // a veteran starts with a little more kit, never a gun
  }
  _place(p, node) { const w = this.sim.world; p.node = node; p.x = w.worldX(node); p.z = w.worldZ(node); p.y = p.gy = w.nodeY(node, p.x, p.z); p.fall = null; p.trail = { x: p.x, z: p.z, t: this.sim.time }; }
  coast() {
    const w = this.sim.world, h = this.sim.horde, r = this.sim.rng; let best = null, bd = -1;
    for (let k = 0; k < 24; k++) { const n = (COAST[1] + r.int(-3, 3)) * N + COAST[0] + r.int(-14, 14); if (w.flags[n] & (NF.BLOCKED | NF.WATER)) continue; let near = 60; h.queryRadius(w.worldX(n), w.worldZ(n), 60, i => { near = Math.min(near, hyp(h.x[i], h.z[i], w.worldX(n), w.worldZ(n))); }); if (near > bd) { bd = near; best = n; } }
    if (best === null) throw new Error('no free cell on the coast road'); return best;
  }
  leave(p) { p.connected = false; p.openStore = 0; this.sim.loot.forget(p.id); if (p.alive && this.sim.time - p.lastHurt < 10) { p.lingerUntil = this.sim.time + LINGER; return; } this._vanish(p); }
  _vanish(p) { p.lingerUntil = 0; if (this.sim.actors.delete(p.id)) this.sim.out.all({ t: 'actorGone', id: p.id }); }
  died(p, killer, kind) {
    this.sim.timber.dropAll(p); const days = Math.floor((this.sim.time - p.born) / 1800 * 10) / 10, R = p.record; // what you carried stays on the body; what you learned stays with you
    R.deaths++; R.bestDays = Math.max(R.bestDays, days); R.totalDays = Math.round((R.totalDays + days) * 10) / 10; for (const k of Object.keys(p.skills)) p.skills[k] = Math.floor(p.skills[k] * KEEP_ON_DEATH);
    p.inv = Inv.empty(); p.diedAt = this.sim.time; p.reload = p.busy = null; p.perch = 0; p.infection = p.bleed = 0; const by = killer ? killer.name : { bite: 'the dead', beast: 'a wild animal', bleed: 'blood loss', hunger: 'hunger', thirst: 'thirst', infection: 'infection', fall: 'a fall', fire: 'fire', blast: 'an explosion', spikes: 'stakes' }[kind] || 'the world';
    this.sim.out.to(p.id, { t: 'dead', by, days, kills: p.kills, prog: this.progView(p) }); if (!p.connected) p.lingerUntil = 0;
  }
  respawn(p, at) {
    if (p.alive) return 'You are still alive'; if (this.sim.time - p.diedAt < 2) return null; let node = -1;
    if (isCount(at)) { const s = this.sim.structs.all.get(at); if (!s || !BUILDABLES[s.def].spawn || !this.sim.structs.complete(s)) return 'That bed is gone'; if (!this.sim.structs.friendly(p, s)) return 'That bed is not yours'; node = s.cells.find(n => !(this.sim.world.flags[n] & NF.BLOCKED)) ?? -1; if (node < 0) return 'That bed is blocked'; }
    else if (at !== undefined && at !== 'coast') return 'Unknown place'; if (node < 0) node = this.sim.story?.rally(p) ?? -1; this._reset(p); this._place(p, node >= 0 ? node : this.coast()); this.sim.actors.set(p.id, p); this.sim.out.all({ t: 'actor', ...this.sim.people.card(p) });
    this.sim.out.to(p.id, { t: 'spawned', you: this.you(p, true) }); return null;
  }

  // --- movement
  correct(p, force) { const t = this.sim.clock(); if (!force && t - (p.lastPos || -1) < 0.12) return; p.lastPos = t; p.corrections = (p.corrections || 0) + 1; this.sim.out.to(p.id, { t: 'pos', x: +p.x.toFixed(3), y: +p.y.toFixed(3), z: +p.z.toFixed(3) }); }
  /** The client says where it is; we walk our own copy there through the real walls, within a speed budget. */
  state(p, m) {
    p.yaw = m.yaw; p.pitch = clamp(m.pitch, -1.55, 1.55); p.mv = m.mv; p.crouch = !!m.crouch; p.aim = !!m.aim; p.light = !!m.light && (Inv.count(p.inv, 'flashlight') > 0); p.seq = m.seq; p.block = !!m.block && !p.busy && canBlock(held(p) && ITEMS[held(p)[0]]);
    const dx = m.x - p.x, dz = m.z - p.z, d = Math.hypot(dx, dz); if (p.perch) { p.x = m.x; p.z = m.z; this.sim.structs.deck(p); if (d > 3) this.correct(p); return; }
    if (d > 1e-4) {
      const go = Math.min(d, Math.max(0, p.budget)); p.budget -= go; const oy = p.gy, w = this.sim.world; if (go > 0) { w.move(p, dx / d * go, dz / d * go); this._ground(p, oy); if (p.busy && go > .12) p.busy = null; }
      if (hyp(p.x, p.z, m.x, m.z) > 0.45) this.correct(p);
    }
    if (!p.fall) { const g = this.sim.world.groundAt(p.node, p.x, p.z, p.y); if (m.y > g + 1.6 || m.y < g - 1.6) this.correct(p); p.y = g; p.jump = p.sunk ? 0 : clamp(m.y - g, 0, 1.25); } else p.jump = 0; // feet are the server's: a jump is only drawn (p.jump), it never lifts the body, the eyes or the reach, and nobody hangs up there
  }
  // going over an edge crouched is lowering yourself by your hands first
  _ground(p, oy) { const g = this.sim.world.groundAt(p.node, p.x, p.z, p.y); if (p.fall) return; if (oy - g > 1.3) { const hang = p.crouch; p.fall = { top: oy - (hang ? HANG : 0), v: 0, hang }; p.y = oy; } else p.y = g; p.gy = g; }
  /** Whatever held this player up is gone (tower deck, timber floor, anything raised): they fall from where they are onto what is really below,
   *  _fall() does the damage. Call it after the support has left the world and the client has been told so. Offline people are just set down. */
  letFall(p) { const w = this.sim.world; p.perch = 0; p.gy = w.groundAt(p.node, p.x, p.z, p.y - .4); if (p.alive && !p.fall && p.y - p.gy > .3 && (p.connected || p.lingerUntil)) { p.fall = { top: p.y, v: 0 }; this.correct(p, true); } else if (!p.fall) p.y = p.gy; }
  _fall(p, dt) {
    const f = p.fall, y0 = p.y; f.v += G * dt; p.y -= f.v * dt; const g = this.sim.world.groundAt(p.node, p.x, p.z, y0 - .4); if (p.y > g) return; p.y = p.gy = g; p.fall = null; const drop = f.top - g; this.sim.noise(p.x, p.y, p.z, 'land', { by: p.id, node: p.node, scale: f.hang ? .4 : 1 });
    if (drop > SAFE_FALL) { this.sim.combat.hurt(p, (drop - SAFE_FALL) * 13 + 6, { kind: 'fall' }); if (p.alive && drop > 6) p.bleed = Math.min(3, p.bleed + 1); }
  }
  maxSpeed(p) { return p.carry?.length || p.sled || this.sim.timber.helping.has(p.id) ? this.sim.timber.maxSpeed(p) : p.crouch ? SPEED.sneak * 1.5 : p.stamina <= 0 ? 4.3 : SPEED.run * 1.12; }

  tick(dt) {
    const t = this.sim.time, needs = (this.tNeeds -= dt) <= 0; if (needs) this.tNeeds = 1;
    for (const p of this.all.values()) {
      if (!p.alive) continue; if (!p.connected) { if (p.lingerUntil) { if (p.fall) this._fall(p, dt); if (p.alive && t > p.lingerUntil) this._vanish(p); } continue; }
      p.budget = Math.min(this.maxSpeed(p) * 0.7, p.budget + this.maxSpeed(p) * dt); p.air = !p.perch && !p.fall && (p.jump || 0) > .25 ? p.air + dt : Math.max(0, p.air - dt); if (p.air > AIR_S) p.sunk = true; else if (!p.air) p.sunk = false; if (p.fall) this._fall(p, dt); if (!p.alive) continue;
      const tr = p.trail; if (t - tr.t >= 0.2) { const v = hyp(p.x, p.z, tr.x, tr.z) / (t - tr.t); p.speed = p.speed * .3 + v * .7; if (p.speed < .05) p.speed = 0; tr.x = p.x; tr.z = p.z; tr.t = t; }
      const run = p.speed > 4, walk = p.speed > 2.1; p.stamina = clamp(p.stamina + (run ? -7 : (p.speed > .3 ? 7 : 12) * (p.block ? BLOCK.regen : 1)) * dt * (p.food < 5 || p.water < 5 ? .5 : 1), 0, 100);
      const wet = this.sim.world.flags[p.node] & NF.WATER, kind = run ? 'run' : p.speed > .3 ? (wet ? 'wade' : walk ? 'walk' : 'sneak') : null; const soft = !(this.sim.world.flags[p.node] & (NF.ROAD | NF.INDOOR)), scale = (wet ? (run ? 1.5 : walk ? 1 : .3) : soft ? .8 : run && this.sim.world.ramp[p.node] ? 1.25 : run && this.sim.world.bOf[p.node] >= 0 ? 1.15 : 1) * this.sim.timber.burden(p).step; p.loud = kind ? Math.round(NOISE[kind] * scale) : 0;
      if (kind && !p.fall && t >= p.stepAt) { p.stepAt = t + (run ? .32 : walk ? .5 : .8); this.sim.noise(p.x, p.y, p.z, kind, { by: p.id, node: p.node, scale }); }
      if (p.busy && t >= p.busy.until) { const b = p.busy; p.busy = null; const e = b.done(); if (e) this.sim.out.to(p.id, { t: 'toast', text: e, tone: 'bad' }); }
      if (needs) this._needs(p);
    }
  }
  _needs(p) {
    const f = this.sim.world.floorOf(p.node) + 1, days = Math.floor((this.sim.time - p.born) / 1800 * 10) / 10; if (f > p.record.floor || days > p.record.bestDays) this.note(p, r => { r.floor = Math.max(r.floor, f); r.bestDays = Math.max(r.bestDays, days); });
    const run = p.speed > 4 ? 1.6 : 1; p.food = Math.max(0, p.food - 0.021 * run); p.water = Math.max(0, p.water - 0.03 * run); const C = this.sim.combat; if (p.infection > 0) p.infection = Math.min(100, p.infection + 0.07);
    if (p.bleed) C.hurt(p, p.bleed * .45, { kind: 'bleed' }); if (p.alive && p.food <= 0) C.hurt(p, .25, { kind: 'hunger' }); if (p.alive && p.water <= 0) C.hurt(p, .35, { kind: 'thirst' }); if (p.alive && p.infection > 50) C.hurt(p, (p.infection - 50) / 60, { kind: 'infection' });
    if (p.alive && !p.bleed && p.food > 40 && p.water > 40 && p.infection < 25 && this.sim.time - p.lastHurt > 8) p.hp = Math.min(100, p.hp + .2);
  }

  // --- inventory
  use(p, i) {
    const s = Inv.slotOk(p.inv, i) ? p.inv[i] : null, d = s && ITEMS[s[0]]; if (!d) return 'Nothing there'; if (p.busy) return null;
    const act = () => {
      const c = p.inv[i]; if (!c || c[0] !== d.id || !Inv.takeAt(p.inv, i, 1)) return 'It is gone'; const cook = d.kind === 'food' && this.sim.structs.near(p.x, p.z, 4, (D, q) => D.cook && q.on) ? 1.4 : 1;
      const med = d.kind === 'med', heal = d.heal ? Math.min(100 - p.hp, d.heal * (med ? medHeal(this.level(p, 'med')) * (has(p, 'medic') ? 1.2 : 1) : 1)) : 0, xp = med ? heal / 5 + (d.stopsBleed && p.bleed ? 3 : 0) + (d.cures && p.infection ? 4 : 0) : 0; // treating a real wound teaches, a plaster on a scratch does not
      if (d.id === 'raw_meat') { if (cook > 1) { const left = Inv.add(p.inv, 'cooked_meat', 1); if (left) this.sim.loot.drop('cooked_meat', left, null, p.x, p.y, p.z, p.node); p.invDirty = true; this.sim.wild.cooked(p); return null; } p.water = Math.max(0, p.water - 12); }
      if (d.food) p.food = Math.min(100, p.food + d.food * cook); if (d.water) p.water = Math.min(100, p.water + d.water); if (heal) p.hp += heal; if (d.stopsBleed) p.bleed = 0; if (d.cures) p.infection = 0; if (d.id === 'beans') Inv.add(p.inv, 'tin', 1);
      p.invDirty = true; this.sim.noise(p.x, p.y, p.z, 'loot', { by: p.id, node: p.node }); if (xp >= 1) this.gain(p, 'med', Math.round(xp)); return null;
    };
    if (['food', 'drink', 'med'].includes(d.kind)) { const t = (d.use || 1.2) * (d.kind === 'med' ? medTime(this.level(p, 'med')) * (has(p, 'steady') ? .7 : 1) : 1); p.busy = { until: this.sim.time + t, done: act }; this.sim.combat.anim(p, ANIM.USE, t); return null; }
    if (d.kind === 'repair') return this.repair(p, i); if (d.kind === 'note') return this.read(p, i);
    if (d.kind === 'attach') return this.attach(p, i); if (i < 6) { this.equip(p, i); return null; } return 'You cannot use that';
  }
  equip(p, slot) { if (slot < -1 || slot > 5) return 'Bad slot'; if (slot !== p.slot) { p.slot = slot; p.reload = null; p.nextFire = Math.max(p.nextFire || 0, this.sim.clock() + .35); p.invDirty = true; } return null; }
  /** i = slot of a suppressor or an extended magazine to fit to the held gun; -1 takes the suppressor off, -2 the magazine */
  attach(p, i) {
    const g = held(p), W = g && ITEMS[g[0]]; if (!W || W.kind !== 'weapon') return 'Hold a gun first'; const meta = g[2] || (g[2] = { mag: 0 });
    if (i === -1) { if (!meta.sup) return 'Nothing to remove'; if (Inv.add(p.inv, 'suppressor', 1)) return 'You cannot carry more'; delete meta.sup; p.invDirty = true; return null; }
    if (i === -2) { // the rounds that only fitted the long magazine come out with it
      if (!meta.ext) return 'Nothing to remove'; const c = Inv.clone(p.inv), cm = c[p.slot][2], over = Math.max(0, meta.mag - W.mag); if (Inv.add(c, 'ext_mag', 1) || (over && Inv.add(c, W.ammo, over))) return 'You cannot carry more';
      cm.mag -= over; delete cm.ext; for (let k = 0; k < c.length; k++) p.inv[k] = c[k]; p.reload = null; p.invDirty = true; return null;
    }
    const it = Inv.slotOk(p.inv, i) ? p.inv[i]?.[0] : null;
    if (it === 'suppressor') { if (!W.suppressible) return 'This gun takes no suppressor'; if (meta.sup) return 'Already suppressed'; Inv.takeAt(p.inv, i, 1); meta.sup = 1; p.invDirty = true; return null; }
    if (it === 'ext_mag') { if (!ITEMS.ext_mag.fits.includes(W.id)) return 'That magazine does not fit this gun'; if (meta.ext) return 'It already has a long magazine'; Inv.takeAt(p.inv, i, 1); meta.ext = 1; p.invDirty = true; return null; }
    return 'That does not fit a gun';
  }
  /** a repair kit on the weapon in your hands */
  repair(p, i) {
    if (p.busy) return null; const g = held(p), W = g && ITEMS[g[0]]; if (!W || !W.wear) return 'Hold the weapon you want to mend'; if (condOf(g[2]) >= 100) return 'It needs no mending'; const L = this.level(p, 'craft'), t = ITEMS.repair_kit.use * craftTime(L) * (has(p, 'hands') ? .8 : 1);
    this.sim.combat.anim(p, ANIM.WORK, t); p.busy = { until: this.sim.time + t, done: () => {
      if (held(p) !== g || !p.inv[i] || p.inv[i][0] !== 'repair_kit' || !Inv.takeAt(p.inv, i, 1)) return 'The kit or the weapon is gone'; const m = g[2] || (g[2] = W.kind === 'weapon' ? { mag: 0 } : {}), was = condOf(m);
      m.cond = Math.min(100, was + ITEMS.repair_kit.repair + repairBonus(L) + (has(p, 'mender') ? 20 : 0)); p.invDirty = true; this.sim.out.to(p.id, { t: 'toast', text: `${W.name} mended`, tone: 'good' }); this.gain(p, 'craft', 3, false); this.note(p, R => R.mended++); return null; } };
    this.sim.noise(p.x, p.y, p.z, 'loot', { by: p.id, node: p.node }); return null;
  }
  /** read a schematic: the recipe is yours for good, the paper is used up */
  read(p, i) {
    if (p.busy) return null; const s = p.inv[i], r = RECIPES.find(q => q.id === s[2]?.r && q.learn); if (!r) return 'The pages are too damaged to read'; const name = ITEMS[r.out[0]].name;
    if (p.known.includes(r.id)) return `You already know how to make ${name}. Someone else might not`;
    const t = ITEMS.schematic.use; this.sim.combat.anim(p, ANIM.USE, t); p.busy = { until: this.sim.time + t, done: () => {
      if (p.inv[i] !== s || !Inv.takeAt(p.inv, i, 1)) return 'The schematic is gone'; if (!p.known.includes(r.id)) p.known.push(r.id); p.invDirty = true;
      this.sim.out.to(p.id, { t: 'toast', text: `You can now make ${name}. You will remember it`, tone: 'good' }); this.note(p, () => {}); return null; } }; return null;
  }

  // --- what carries between lives
  level(p, k) { return levelOf(p.skills?.[k] || 0); }
  progView(p) { return { known: [...p.known], skills: { ...p.skills }, record: { ...p.record } }; }
  sendProg(p) { this.sim.out.to(p.id, { t: 'prog', ...this.progView(p) }); }
  gain(p, k, xp, send = true) { if (p.kind !== 'player' || !(xp > 0)) return; if (has(p, 'teacher')) xp *= 2; const was = this.level(p, k); p.skills[k] = (p.skills[k] || 0) + xp; const now = this.level(p, k); if (now > was) this.sim.out.to(p.id, { t: 'toast', text: `${SKILLS[k].name} is now level ${now}`, tone: 'good' }); if (send) this.sendProg(p); }
  /** change the record, then see which milestones on the road that finishes; a new rank is told to everyone */
  note(p, change) {
    if (p.kind !== 'player') return; const r = p.record, was = rankOf(r.done); change(r); r.learned = p.known.length;
    for (const st of STAGES) for (const m of st.milestones) if (!r.done.includes(m.id) && m.test(r, p.known.length, LEARNABLE.length)) { r.done.push(m.id); this.sim.out.to(p.id, { t: 'toast', text: `Done: ${m.text}`, tone: 'good' }); }
    const now = rankOf(r.done); if (now > was) { const st = STAGES[now]; this.sim.out.to(p.id, { t: 'rank', rank: now, name: st.rank, kit: st.kit }); this.sim.out.all({ t: 'chat', from: '', text: `${p.name} is now a ${st.rank}` }); if (p.alive) this.sim.out.all({ t: 'actor', ...this.sim.people.card(p) }); }
    this.sendProg(p);
  }
  /** a structure of theirs was finished (by them or by a recruit) */
  built(s, def) { const p = this.all.get(s.owner); if (!p) return; const k = def.spawn ? 'spawn' : def.bench ? 'bench' : def.place === 'edge' ? 'wall' : null; if (k && !p.record.built.includes(k)) this.note(p, r => r.built.push(k)); }
  /** a search in the world (a loot spot or a car): teaches scavenging, and a skilled hand sometimes turns up a little more */
  searched(p, zone, xp, car = false) {
    const L = this.level(p, 'scav'); this.gain(p, 'scav', xp, false); this.note(p, r => { r.searched++; if (zone === 'downtown') r.downtown++; if (zone === 'military') r.military++; }); const luck = scavExtra(L) + (has(p, 'eye') ? .1 : 0) + (has(p, 'scrounger') ? .1 : 0); if (!luck || !this.sim.rng.chance(luck * (car ? 1.2 : 1))) return;
    const item = this.sim.rng.pick(BONUS[zone] || BONUS.city), n = Math.min(ITEMS[item].stack, this.sim.rng.int(1, 2)), left = Inv.add(p.inv, item, n); if (left) this.sim.loot.drop(item, left, null, p.x, p.y, p.z, p.node);
    p.invDirty = true; this.sim.out.to(p.id, { t: 'toast', text: `A practised eye: ${n} ${ITEMS[item].name} as well`, tone: 'good' });
  }
  move(p, m) { if (!Inv.move(p.inv, m.from, m.to, m.n)) return 'Cannot move that'; if (p.reload) p.reload = null; p.invDirty = true; return null; }
  drop(p, i, n) { const s = Inv.slotOk(p.inv, i) ? p.inv[i] : null; if (!s) return 'Nothing there'; const t = Inv.takeAt(p.inv, i, n === undefined ? s[1] : n); if (!t) return 'Bad amount'; this.sim.loot.drop(t[0], t[1], t[2], p.x, p.y, p.z, p.node); p.invDirty = true; return null; }
  craft(p, id) {
    const r = RECIPES.find(q => q.id === id); if (!r) return 'Unknown recipe'; if (p.busy) return null; if (r.learn && !p.known.includes(r.id)) return `You do not know how to make ${ITEMS[r.out[0]].name}. Find its schematic`;
    if (r.bench && !this.sim.structs.near(p.x, p.z, 4.5, D => D.bench)) return 'You need a workbench'; for (const [k, n] of Object.entries(r.in)) if (Inv.count(p.inv, k) < n) return `Missing ${ITEMS[k].name}`; const t = r.time * craftTime(this.level(p, 'craft')) * (has(p, 'hands') ? .8 : 1);
    this.sim.combat.anim(p, ANIM.WORK, t); p.busy = { until: this.sim.time + t, done: () => { if (!Inv.craft(p.inv, r)) return 'No room, or materials are gone'; if (has(p, 'thrift') && this.sim.rng.chance(.2)) Inv.add(p.inv, Object.keys(r.in)[0], 1); if (has(p, 'double') && this.sim.rng.chance(1 / 6)) Inv.add(p.inv, r.out[0], 1); p.invDirty = true; this.sim.out.to(p.id, { t: 'toast', text: `Made ${r.out[1]} ${ITEMS[r.out[0]].name}`, tone: 'good' }); this.gain(p, 'craft', Math.ceil(r.time), false); this.note(p, R => R.made++); return null; } }; if (r.noise) this.sim.noise(p.x, p.y + 1, p.z, r.noise, { by: p.id, node: p.node }); return null;
  }
  chat(p, text) {
    text = text.replace(/[\u0000-\u001f\u007f]/g, ' ').trim().slice(0, 200); if (!text) return null; const cm = /^\/crew\b(.*)$/i.exec(text); if (cm) return this.crewCmd(p, cm[1]); const m = /^\/(ally|unally)\s+(.+)$/i.exec(text); if (!m) { if (text[0] === '/') return 'Commands: /ally NAME, /unally NAME, /crew'; this.sim.out.all({ t: 'chat', from: p.name, text }); return null; }
    const q = [...this.all.values()].find(o => o !== p && o.name.toLowerCase() === m[2].trim().toLowerCase()); if (!q) return 'Nobody by that name';
    if (m[1].toLowerCase() === 'unally') { p.allies = p.allies.filter(i => i !== q.id); return `You no longer share with ${q.name}`; } if (!p.allies.includes(q.id)) p.allies.push(q.id); const both = q.allies.includes(p.id);
    this.sim.out.to(q.id, { t: 'toast', text: both ? `${p.name} is now your ally` : `${p.name} offers an alliance. Type /ally ${p.name}`, tone: 'good' }); return both ? `${q.name} is now your ally` : `Offer sent to ${q.name}`;
  }
  you(p, full = false) {
    const g = held(p), W = g && ITEMS[g[0]].kind === 'weapon' ? ITEMS[g[0]] : null; const y = { hp: Math.ceil(p.hp), stamina: Math.round(p.stamina), food: Math.round(p.food), water: Math.round(p.water), infection: Math.round(p.infection), bleed: p.bleed, inv: p.inv, slot: p.slot, ammo: W ? g[2]?.mag || 0 : 0, reserve: W ? Inv.count(p.inv, W.ammo) : 0, weight: Inv.weight(p.inv), loudness: p.loud || 0 };
    if (full) Object.assign(y, { id: p.id, name: p.name, x: +p.x.toFixed(3), y: +p.y.toFixed(3), z: +p.z.toFixed(3), yaw: +p.yaw.toFixed(3), alive: p.alive, allies: p.allies, crew: this.crewView(p), look: p.look, prog: this.progView(p) }); return y;
  }
  serialize() { return [...this.all.values()].map(p => Object.fromEntries(SAVE.map(k => [k, p[k]]))); }
  restore(list) { for (const d of list) { Inv.check(d.inv, `player ${d.id}`); const p = { kind: 'player', faction: null, role: 'player', ...d }, f = freshProgress(); p.known ||= f.known; p.skills = { ...f.skills, ...p.skills }; p.record = { ...freshRecord(), ...p.record }; /* saves from before progression start everyone fresh */ p.node = this.sim.world.nodeAt(p.x, p.z, p.y); p.gy = this.sim.world.nodeY(p.node, p.x, p.z); this._transient(p); if (this.sim.world.flags[p.node] & NF.BLOCKED && !p.perch) this._place(p, this.sim.nav.free(p.node)); this.all.set(p.id, p); this.byToken.set(p.token, p); } }
}
