// Player identity, validated movement, body needs, inventory use, crafting, death and respawn.
import { randomUUID } from 'node:crypto';
import { N, SPEED, NF } from '../../shared/constants.js';
import { ITEMS, RECIPES } from '../../shared/items.js';
import { NOISE } from '../../shared/noise.js';
import { BUILDABLES } from '../../shared/buildables.js';
import { ANIM } from '../../shared/protocol.js';
import * as Inv from './inv.js';
import { clamp, hyp, isCount } from './util.js';
import { held } from './combat.js';
import { load } from '../../shared/timber.js';

const COAST = [60, 735], G = 9.81, SAFE_FALL = 3.4, LINGER = 15, AIR_S = 1.9;
const SAVE = ['id', 'token', 'name', 'look', 'x', 'y', 'z', 'yaw', 'pitch', 'hp', 'stamina', 'food', 'water', 'infection', 'bleed', 'inv', 'slot', 'alive', 'kills', 'murders', 'born', 'allies', 'asked', 'credit', 'quests', 'perch', 'diedAt', 'carry', 'crew'];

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
      const id = this.sim.actorId(); p = { id, kind: 'player', token: randomUUID(), name: this.cleanName(name), faction: null, role: 'player', look: { body: id & 1 ? 'm' : 'f', outfit: id % 6, seed: this.sim.rng.int(0, 1e6) }, kills: 0, murders: 0, allies: [], asked: [], credit: {}, quests: {}, alive: false };
      this._transient(p); this.all.set(id, p); this.byToken.set(p.token, p); this._reset(p); this._place(p, this.coast());
    } else if (name) p.name = this.cleanName(name);
    p.connected = true; p.lingerUntil = 0; if (p.alive) this.sim.actors.set(p.id, p); return { p, fresh };
  }
  _transient(p) { Object.assign(p, { connected: false, speed: 0, budget: 1, air: 0, sunk: false, jump: 0, lastState: 0, fall: null, crouch: false, aim: false, light: false, mv: 0, anim: 0, animUntil: 0, hist: [], reload: null, busy: null, openStore: 0, invDirty: true, stepAt: 0, loud: 0, lastHurt: -99, trail: { x: p.x, z: p.z, t: 0 } }); }
  _reset(p) {
    Object.assign(p, { hp: 100, stamina: 100, food: 80, water: 80, infection: 0, bleed: 0, slot: 0, alive: true, perch: 0, carry: [], kills: 0, born: this.sim.time, inv: Inv.empty(), yaw: Math.PI / 2, pitch: 0 }); this._transient(p);
    for (const [id, n] of [['knife', 1], ['flashlight', 1], ['bandage', 1], ['water', 1]]) Inv.add(p.inv, id, n);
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
    this.sim.timber.dropAll(p);
    p.inv = Inv.empty(); p.diedAt = this.sim.time; p.reload = p.busy = null; p.perch = 0; p.infection = p.bleed = 0; const by = killer ? killer.name : { bite: 'the dead', bleed: 'blood loss', hunger: 'hunger', thirst: 'thirst', infection: 'infection', fall: 'a fall', fire: 'fire', blast: 'an explosion', spikes: 'stakes' }[kind] || 'the world';
    this.sim.out.to(p.id, { t: 'dead', by, days: Math.floor((this.sim.time - p.born) / 1800 * 10) / 10, kills: p.kills }); if (!p.connected) p.lingerUntil = 0;
  }
  respawn(p, at) {
    if (p.alive) return 'You are still alive'; if (this.sim.time - p.diedAt < 2) return null; let node = -1;
    if (isCount(at)) { const s = this.sim.structs.all.get(at); if (!s || !BUILDABLES[s.def].spawn || !this.sim.structs.complete(s)) return 'That bed is gone'; if (!this.sim.structs.friendly(p, s)) return 'That bed is not yours'; node = s.cells.find(n => !(this.sim.world.flags[n] & NF.BLOCKED)) ?? -1; if (node < 0) return 'That bed is blocked'; }
    else if (at !== undefined && at !== 'coast') return 'Unknown place'; this._reset(p); this._place(p, node >= 0 ? node : this.coast()); this.sim.actors.set(p.id, p); this.sim.out.all({ t: 'actor', ...this.sim.people.card(p) });
    this.sim.out.to(p.id, { t: 'spawned', you: this.you(p, true) }); return null;
  }

  // --- movement
  correct(p, force) { const t = this.sim.clock(); if (!force && t - (p.lastPos || -1) < 0.12) return; p.lastPos = t; p.corrections = (p.corrections || 0) + 1; this.sim.out.to(p.id, { t: 'pos', x: +p.x.toFixed(3), y: +p.y.toFixed(3), z: +p.z.toFixed(3) }); }
  /** The client says where it is; we walk our own copy there through the real walls, within a speed budget. */
  state(p, m) {
    p.yaw = m.yaw; p.pitch = clamp(m.pitch, -1.55, 1.55); p.mv = m.mv; p.crouch = !!m.crouch; p.aim = !!m.aim; p.light = !!m.light && (Inv.count(p.inv, 'flashlight') > 0); p.seq = m.seq;
    const dx = m.x - p.x, dz = m.z - p.z, d = Math.hypot(dx, dz); if (p.perch) { p.x = m.x; p.z = m.z; this.sim.structs.deck(p); if (d > 3) this.correct(p); return; }
    if (d > 1e-4) {
      const go = Math.min(d, Math.max(0, p.budget)); p.budget -= go; const oy = p.gy, w = this.sim.world; if (go > 0) { w.move(p, dx / d * go, dz / d * go); this._ground(p, oy); if (p.busy && go > .12) p.busy = null; }
      if (hyp(p.x, p.z, m.x, m.z) > 0.45) this.correct(p);
    }
    if (!p.fall) { const g = this.sim.world.groundAt(p.node, p.x, p.z, p.y); if (m.y > g + 1.6 || m.y < g - 1.6) this.correct(p); p.y = g; p.jump = p.sunk ? 0 : clamp(m.y - g, 0, 1.25); } else p.jump = 0; // feet are the server's: a jump is only drawn (p.jump), it never lifts the body, the eyes or the reach, and nobody hangs up there
  }
  _ground(p, oy) { const g = this.sim.world.groundAt(p.node, p.x, p.z, p.y); if (p.fall) return; if (oy - g > 1.3) { p.fall = { top: oy, v: 0 }; p.y = oy; } else p.y = g; p.gy = g; }
  /** Whatever held this player up is gone (tower deck, timber floor, anything raised): they fall from where they are onto what is really below,
   *  _fall() does the damage. Call it after the support has left the world and the client has been told so. Offline people are just set down. */
  letFall(p) { const w = this.sim.world; p.perch = 0; p.gy = w.groundAt(p.node, p.x, p.z, p.y - .4); if (p.alive && !p.fall && p.y - p.gy > .3 && (p.connected || p.lingerUntil)) { p.fall = { top: p.y, v: 0 }; this.correct(p, true); } else if (!p.fall) p.y = p.gy; }
  _fall(p, dt) {
    const f = p.fall, y0 = p.y; f.v += G * dt; p.y -= f.v * dt; const g = this.sim.world.groundAt(p.node, p.x, p.z, y0 - .4); if (p.y > g) return; p.y = p.gy = g; p.fall = null; const drop = f.top - g; this.sim.noise(p.x, p.y, p.z, 'land', { by: p.id, node: p.node });
    if (drop > SAFE_FALL) { this.sim.combat.hurt(p, (drop - SAFE_FALL) * 13 + 6, { kind: 'fall' }); if (p.alive && drop > 6) p.bleed = Math.min(3, p.bleed + 1); }
  }
  maxSpeed(p) { return p.carry?.length ? this.sim.timber.maxSpeed(p) : p.crouch ? SPEED.sneak * 1.5 : p.stamina <= 0 ? 4.3 : SPEED.run * 1.12; }

  tick(dt) {
    const t = this.sim.time, needs = (this.tNeeds -= dt) <= 0; if (needs) this.tNeeds = 1;
    for (const p of this.all.values()) {
      if (!p.alive) continue; if (!p.connected) { if (p.lingerUntil) { if (p.fall) this._fall(p, dt); if (p.alive && t > p.lingerUntil) this._vanish(p); } continue; }
      p.budget = Math.min(this.maxSpeed(p) * 0.7, p.budget + this.maxSpeed(p) * dt); p.air = !p.perch && !p.fall && (p.jump || 0) > .25 ? p.air + dt : Math.max(0, p.air - dt); if (p.air > AIR_S) p.sunk = true; else if (!p.air) p.sunk = false; if (p.fall) this._fall(p, dt); if (!p.alive) continue;
      const tr = p.trail; if (t - tr.t >= 0.2) { const v = hyp(p.x, p.z, tr.x, tr.z) / (t - tr.t); p.speed = p.speed * .3 + v * .7; if (p.speed < .05) p.speed = 0; tr.x = p.x; tr.z = p.z; tr.t = t; }
      const run = p.speed > 4, walk = p.speed > 2.1; p.stamina = clamp(p.stamina + (run ? -7 : p.speed > .3 ? 7 : 12) * dt * (p.food < 5 || p.water < 5 ? .5 : 1), 0, 100);
      const kind = run ? 'run' : walk ? 'walk' : p.speed > .3 ? 'sneak' : null; const soft = !(this.sim.world.flags[p.node] & (NF.ROAD | NF.INDOOR)), scale = (this.sim.world.flags[p.node] & NF.WATER ? 1.5 : soft ? .8 : 1) * load(p.carry).step; p.loud = kind ? Math.round(NOISE[kind] * scale) : 0;
      if (kind && !p.fall && t >= p.stepAt) { p.stepAt = t + (run ? .32 : walk ? .5 : .8); this.sim.noise(p.x, p.y, p.z, kind, { by: p.id, node: p.node, scale }); }
      if (p.busy && t >= p.busy.until) { const b = p.busy; p.busy = null; const e = b.done(); if (e) this.sim.out.to(p.id, { t: 'toast', text: e, tone: 'bad' }); }
      if (needs) this._needs(p);
    }
  }
  _needs(p) {
    const run = p.speed > 4 ? 1.6 : 1; p.food = Math.max(0, p.food - 0.021 * run); p.water = Math.max(0, p.water - 0.03 * run); const C = this.sim.combat; if (p.infection > 0) p.infection = Math.min(100, p.infection + 0.07);
    if (p.bleed) C.hurt(p, p.bleed * .45, { kind: 'bleed' }); if (p.alive && p.food <= 0) C.hurt(p, .25, { kind: 'hunger' }); if (p.alive && p.water <= 0) C.hurt(p, .35, { kind: 'thirst' }); if (p.alive && p.infection > 50) C.hurt(p, (p.infection - 50) / 60, { kind: 'infection' });
    if (p.alive && !p.bleed && p.food > 40 && p.water > 40 && p.infection < 25 && this.sim.time - p.lastHurt > 8) p.hp = Math.min(100, p.hp + .2);
  }

  // --- inventory
  use(p, i) {
    const s = Inv.slotOk(p.inv, i) ? p.inv[i] : null, d = s && ITEMS[s[0]]; if (!d) return 'Nothing there'; if (p.busy) return null;
    const act = () => {
      const c = p.inv[i]; if (!c || c[0] !== d.id || !Inv.takeAt(p.inv, i, 1)) return 'It is gone'; const cook = d.kind === 'food' && this.sim.structs.near(p.x, p.z, 4, (D, q) => D.cook && q.on) ? 1.4 : 1;
      if (d.food) p.food = Math.min(100, p.food + d.food * cook); if (d.water) p.water = Math.min(100, p.water + d.water); if (d.heal) p.hp = Math.min(100, p.hp + d.heal); if (d.stopsBleed) p.bleed = 0; if (d.cures) p.infection = 0; if (d.id === 'beans') Inv.add(p.inv, 'tin', 1);
      p.invDirty = true; this.sim.noise(p.x, p.y, p.z, 'loot', { by: p.id, node: p.node }); return null;
    };
    if (['food', 'drink', 'med'].includes(d.kind)) { const t = d.use || 1.2; p.busy = { until: this.sim.time + t, done: act }; this.sim.combat.anim(p, ANIM.USE, t); return null; }
    if (d.kind === 'attach') return this.attach(p, i); if (i < 6) { this.equip(p, i); return null; } return 'You cannot use that';
  }
  equip(p, slot) { if (slot < -1 || slot > 5) return 'Bad slot'; if (slot !== p.slot) { p.slot = slot; p.reload = null; p.nextFire = Math.max(p.nextFire || 0, this.sim.clock() + .35); p.invDirty = true; } return null; }
  /** i = suppressor slot, or -1 to take the suppressor off the held gun */
  attach(p, i) {
    const g = held(p); if (!g || !ITEMS[g[0]].suppressible) return 'Hold a gun that takes a suppressor'; const meta = g[2] || (g[2] = { mag: 0 }); if (i === -1) { if (!meta.sup) return 'Nothing to remove'; if (Inv.add(p.inv, 'suppressor', 1)) return 'You cannot carry more'; delete meta.sup; p.invDirty = true; return null; }
    if (meta.sup) return 'Already suppressed'; if (!Inv.slotOk(p.inv, i) || p.inv[i]?.[0] !== 'suppressor' || !Inv.takeAt(p.inv, i, 1)) return 'That is not a suppressor'; meta.sup = 1; p.invDirty = true; return null;
  }
  move(p, m) { if (!Inv.move(p.inv, m.from, m.to, m.n)) return 'Cannot move that'; if (p.reload) p.reload = null; p.invDirty = true; return null; }
  drop(p, i, n) { const s = Inv.slotOk(p.inv, i) ? p.inv[i] : null; if (!s) return 'Nothing there'; const t = Inv.takeAt(p.inv, i, n === undefined ? s[1] : n); if (!t) return 'Bad amount'; this.sim.loot.drop(t[0], t[1], t[2], p.x, p.y, p.z, p.node); p.invDirty = true; return null; }
  craft(p, id) {
    const r = RECIPES.find(q => q.id === id); if (!r) return 'Unknown recipe'; if (p.busy) return null; if (r.bench && !this.sim.structs.near(p.x, p.z, 4.5, D => D.bench)) return 'You need a workbench'; for (const [k, n] of Object.entries(r.in)) if (Inv.count(p.inv, k) < n) return `Missing ${ITEMS[k].name}`;
    this.sim.combat.anim(p, ANIM.WORK, r.time); p.busy = { until: this.sim.time + r.time, done: () => { if (!Inv.craft(p.inv, r)) return 'No room, or materials are gone'; p.invDirty = true; this.sim.out.to(p.id, { t: 'toast', text: `Made ${r.out[1]} ${ITEMS[r.out[0]].name}`, tone: 'good' }); return null; } }; if (r.noise) this.sim.noise(p.x, p.y + 1, p.z, r.noise, { by: p.id, node: p.node }); return null;
  }
  chat(p, text) {
    text = text.replace(/[\u0000-\u001f\u007f]/g, ' ').trim().slice(0, 200); if (!text) return null; const cm = /^\/crew\b(.*)$/i.exec(text); if (cm) return this.crewCmd(p, cm[1]); const m = /^\/(ally|unally)\s+(.+)$/i.exec(text); if (!m) { if (text[0] === '/') return 'Commands: /ally NAME, /unally NAME, /crew'; this.sim.out.all({ t: 'chat', from: p.name, text }); return null; }
    const q = [...this.all.values()].find(o => o !== p && o.name.toLowerCase() === m[2].trim().toLowerCase()); if (!q) return 'Nobody by that name';
    if (m[1].toLowerCase() === 'unally') { p.allies = p.allies.filter(i => i !== q.id); return `You no longer share with ${q.name}`; } if (!p.allies.includes(q.id)) p.allies.push(q.id); const both = q.allies.includes(p.id);
    this.sim.out.to(q.id, { t: 'toast', text: both ? `${p.name} is now your ally` : `${p.name} offers an alliance. Type /ally ${p.name}`, tone: 'good' }); return both ? `${q.name} is now your ally` : `Offer sent to ${q.name}`;
  }
  you(p, full = false) {
    const g = held(p), W = g && ITEMS[g[0]].kind === 'weapon' ? ITEMS[g[0]] : null; const y = { hp: Math.ceil(p.hp), stamina: Math.round(p.stamina), food: Math.round(p.food), water: Math.round(p.water), infection: Math.round(p.infection), bleed: p.bleed, inv: p.inv, slot: p.slot, ammo: W ? g[2]?.mag || 0 : 0, reserve: W ? Inv.count(p.inv, W.ammo) : 0, weight: Inv.weight(p.inv), loudness: p.loud || 0 };
    if (full) Object.assign(y, { id: p.id, name: p.name, x: +p.x.toFixed(3), y: +p.y.toFixed(3), z: +p.z.toFixed(3), yaw: +p.yaw.toFixed(3), alive: p.alive, allies: p.allies, crew: this.crewView(p), look: p.look }); return y;
  }
  serialize() { return [...this.all.values()].map(p => Object.fromEntries(SAVE.map(k => [k, p[k]]))); }
  restore(list) { for (const d of list) { Inv.check(d.inv, `player ${d.id}`); const p = { kind: 'player', faction: null, role: 'player', ...d }; p.node = this.sim.world.nodeAt(p.x, p.z, p.y); p.gy = this.sim.world.nodeY(p.node, p.x, p.z); this._transient(p); if (this.sim.world.flags[p.node] & NF.BLOCKED && !p.perch) this._place(p, this.sim.nav.free(p.node)); this.all.set(p.id, p); this.byToken.set(p.token, p); } }
}
