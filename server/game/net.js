// WebSocket side of the game: validates what comes in, decides who hears about what, and packs snapshots.
//
// JSON frames are {t:type, ...fields}: where the contract says `struct {S}` / `loot {L}` / `actor {A}` the fields of S/L/A are spread into the frame.
// ZOMBIES header `full`:
//   full = 1  the complete set of zombies this client may see. Forget every id that is not in the frame. About twice a second.
//   full = 0  only the near ones (NEAR_R). An id that is absent has simply not been updated; keep it.
// A zombie that dies is announced by `zdead` and is in no later frame. ACTORS frames are always complete and leave out the receiver.
import { WebSocketServer } from 'ws';
import { samePassword, Lockout } from '../hosting/info.js';
import { INTEREST_R, MAX_SNAP_ZOMBIES, TICK_HZ, SNAP_HZ, ZS, HALF } from '../../shared/constants.js';
import { ITEMS } from '../../shared/items.js';
import { encodeZombies, encodeActors, encodeSwarm, SWARM_CELL, ANIM, AF } from '../../shared/protocol.js';
import { parse, Limiter } from './validate.js';
import { held, bladeScale } from './combat.js';
import { log, warn, errText, hyp } from './util.js';

const NEAR_R = 75, SWARM_MAX = 1500, FULL_EVERY = 5, SNAP_TICKS = Math.round(TICK_HZ / SNAP_HZ), SOFT = 256 * 1024, HARD = 8 * 1024 * 1024, KICK_AFTER = 400;
const HELD = Object.fromEntries(Object.keys(ITEMS).map((k, i) => [k, i + 1]));

export class Net {
  constructor() {
    this.wss = new WebSocketServer({ noServer: true, maxPayload: 64 * 1024, perMessageDeflate: false }); this.conns = new Map(); this.all = new Set(); this.sim = null; this.stats = { bad: 0, limited: 0, errors: 0, skipped: 0, joined: 0, refused: 0 }; this.gate = null; this.lockout = new Lockout();
    this.ids = []; this.dist = []; this.ticks = 0; this.accA = 0; this.held = []; this.flush = () => { for (const s of this.held) s.uncork(); this.held.length = 0; }; this.accY = 0; this.accT = 0; this.accS = 0; this.wss.on('connection', (ws, req) => this._open(ws, req));
    this.out = {
      to: (id, m) => { const c = this.conns.get(id); if (c) this._send(c, JSON.stringify(m)); },
      near: (x, z, r, m, except) => { let s = null; for (const c of this.conns.values()) { const p = c.p; if (p.id === except || hyp(p.x, p.z, x, z) > r) continue; this._send(c, s || (s = JSON.stringify(m))); } },
      all: m => { if (!this.conns.size) return; const s = JSON.stringify(m); for (const c of this.conns.values()) this._send(c, s); },
    };
  }
  attach(sim) { this.sim = sim; }
  _send(c, data) { if (c.ws.readyState !== 1) return; if (c.ws.bufferedAmount > HARD) { warn('net', `client ${c.n} is not reading, dropping it`); c.ws.terminate(); return; } this._write(c, data); }
  /** Everything said to one client within a tick (or while handling one message) leaves in a single socket write: a swarm makes hundreds of small frames. */
  _write(c, data) { const s = c.ws._socket; if (s && !this.held.includes(s)) { if (!this.held.length) process.nextTick(this.flush); s.cork(); this.held.push(s); } c.ws.send(data); }
  _open(ws, req) {
    // on this machine and not through a tunnel or proxy: may ask to see what the dead hear
    const local = /^(::1|127\.|::ffff:127\.)/.test(String(req.socket.remoteAddress || '')) && !req.headers?.['x-forwarded-for'] && !req.headers?.['cf-connecting-ip'];
    const c = { ws, ip: String(req.socket.remoteAddress || ''), local, hearing: false, p: null, n: ++this.stats.joined, bad: 0, lim: new Limiter(() => performance.now() / 1000), snaps: this.stats.joined % FULL_EVERY, last: '' }; this.all.add(c); log('net', `client ${c.n} connected from ${req.socket.remoteAddress}`);
    ws.on('message', (raw, bin) => { try { this._message(c, raw, bin); } catch (e) { this.stats.errors++; warn('net', `error handling message from client ${c.n}: ${errText(e)}`); } });
    ws.on('error', e => warn('net', `client ${c.n}: ${e.message}`)); ws.on('close', () => { this.all.delete(c); if (c.p && this.conns.get(c.p.id) === c) { this.conns.delete(c.p.id); this.sim.players.leave(c.p); this.out.all({ t: 'chat', from: '', text: `${c.p.name} left` }); } log('net', `client ${c.n} disconnected`); });
  }
  _reject(c, why) {
    c.bad++; this.stats.bad++; if (c.bad <= 5 || c.bad % 50 === 0) warn('net', `bad message #${c.bad} from client ${c.n}: ${why}`); if (c.bad >= KICK_AFTER) { warn('net', `client ${c.n} kicked after ${c.bad} bad messages`); c.ws.close(1008, 'too many bad messages'); }
  }
  _message(c, raw, bin) {
    if (bin) return this._reject(c, 'unexpected binary frame'); const { msg, err } = parse(raw); if (err) return this._reject(c, err);
    if (!c.lim.ok(msg.t)) { this.stats.limited++; c.limited = (c.limited || 0) + 1; if (c.limited === 1 || c.limited % 200 === 0) warn('net', `client ${c.n} exceeds the rate for ${msg.t} (${c.limited} dropped)`); return; }
    if (msg.t === 'join') return this._join(c, msg); if (!c.p) return this._reject(c, `${msg.t} before join`); const p = c.p, S = this.sim;
    if (msg.t === 'hearing') { c.hearing = !!msg.on && (c.local || !!this.dev); if (msg.on && !c.hearing) this.out.to(p.id, { t: 'toast', text: 'The hearing view works only on the server\'s own computer', tone: 'warn' }); return; }
    if (!p.alive && msg.t !== 'respawn' && msg.t !== 'chat') return; const e = this._do(S, p, msg); if (e) this.out.to(p.id, { t: 'toast', text: e, tone: 'warn' });
  }
  /** returns a text for the player when the request was refused */
  _do(S, p, m) {
    const wood = S.timber.handle(p, m); if (wood !== undefined) return wood;
    switch (m.t) {
      case 'state': S.players.state(p, m); return null; case 'fire': return S.combat.fire(p, m); case 'melee': return m.shove ? S.combat.shove(p, m.yaw) : S.combat.melee(p, m.yaw, m.pitch || 0, 1, m.v >= 2, m.at); case 'reload': return S.combat.reload(p, m.v >= 2); case 'throw': return S.combat.throwItem(p, m);
      case 'equip': return S.players.equip(p, m.slot); case 'use': return S.players.use(p, m.i); case 'move': return S.players.move(p, m); case 'drop': return S.players.drop(p, m.i, m.n); case 'craft': return S.players.craft(p, m.id); case 'attach': return S.players.attach(p, m.i);
      case 'store': return S.loot.store(p, m); case 'build': return S.structs.place(p, m); case 'hammer': return S.structs.hammer(p, m.id); case 'demolish': return S.structs.demolish(p, m.id);
      case 'dialog': return m.npc < 0 ? S.story.answer(p, m.npc, m.choice) : S.people.talk(p, m.npc, m.choice); case 'trade': return S.people.trade(p, m.npc, m.give, m.take); case 'order': return S.people.order(p, m.npc, m.job); case 'respawn': return S.players.respawn(p, m.at); case 'chat': return S.players.chat(p, m.text);
      case 'interact': if (Array.isArray(m.id) !== (m.kind === 'door')) return 'Unknown interaction'; switch (m.kind) {
        case 'loot': return S.loot.pickup(p, m.id); case 'door': return S.loot.door(p, m.id); case 'npc': return S.people.talk(p, m.id); case 'struct': return S.structs.interact(p, m.id); case 'car': return S.loot.car(p, m.id); case 'corpse': return S.loot.openCorpse(p, m.id); case 'event': return S.events.interact(p, m.id); case 'story': return S.story.call(p, m.id); case 'wild': return S.wild.interact(p, m.id);
        case 'tree': { const h = held(p); if (!h || !ITEMS[h[0]].chop) return 'You need an axe in your hands'; const t = S.world.trees[m.id]; if (!t) return 'Nothing to chop'; const now = S.clock(); if (now < (p.nextSwing || 0)) return null; if (p.stamina < ITEMS[h[0]].stamina / 2) return 'Too tired'; p.nextSwing = now + ITEMS[h[0]].rate; p.stamina -= ITEMS[h[0]].stamina; p.stamina = Math.max(0, p.stamina); S.combat.anim(p, ANIM.MELEE, .7); this.out.near(p.x, p.z, 90, { t: 'swing', id: p.id }); const e = S.loot.chop(p, m.id, ITEMS[h[0]].dmg * bladeScale(h)); if (!e) S.combat.wear(p, h); return e; }
        default: return 'Unknown interaction'; }
    } return 'Unknown request';
  }
  /** hosting rules from hush.config.json: a password and a player cap. Closes the socket with a reason the client shows. */
  _admit(c, m) {
    const g = this.gate; if (!g) return true; const refuse = (code, why) => { this.stats.refused++; log('net', `client ${c.n} refused: ${why}`); c.ws.close(code, why); return false; };
    if (g.password) { if (this.lockout.locked(c.ip)) return refuse(4005, 'too many wrong passwords, wait a minute'); if (!samePassword(m.password, g.password)) { this.lockout.fail(c.ip); return refuse(4003, m.password ? 'wrong password' : 'this server needs a password'); } }
    const known = m.token ? this.sim.players.byToken.get(m.token) : null; // someone already playing who reconnects keeps their place
    if (g.maxPlayers && !known?.connected && this.conns.size >= g.maxPlayers) return refuse(4004, `server full (${g.maxPlayers} players)`);
    return true;
  }
  _join(c, m) {
    if (c.p) return this._reject(c, 'joined twice'); if (!this._admit(c, m)) return; const S = this.sim, { p, fresh } = S.players.join(m.name, m.token), old = this.conns.get(p.id); if (old) { this.conns.delete(p.id); old.p = null; old.ws.close(4001, 'signed in elsewhere'); } c.p = p; const w = S.world;
    const doors = [...S.edgeDelta.values()].filter(([n, d]) => !S.structs.complete(S.structs.edgeOf.get(S.ekey(n, d)) || { done: 0, need: 1 })).map(([n, d, k]) => [n, d, k]); for (const s of S.structs.all.values()) if (S.structs.complete(s)) for (const [n, d] of s.edges) doors.push([n, d, w.edge(n, d)]);
    const h = S.horde; this._write(c, JSON.stringify({ t: 'welcome', id: p.id, token: p.token, seed: S.seed, time: S.time, hour: +S.hour.toFixed(3), day: S.day, you: S.players.you(p, true), doors, felled: w.trees.filter(t => t.felled).map(t => t.id), structs: [...S.structs.all.values()].map(s => S.structs.view(s)), loot: S.loot.updateView(p, true), corpses: [...S.loot.corpses.values()].map(q => S.loot.corpseView(q)), actors: [...S.actors.values()].map(a => S.people.card(a)), factions: S.society.view(p.id), events: S.events.views(), horde: { alive: h.alive, count: h.count } }));
    this._send(c, JSON.stringify(S.timber.snapshot())); this.conns.set(p.id, c); for (const m of S.story.welcome(p)) this._send(c, JSON.stringify(m)); S.timber.showCarry(p); S.wild.forget(p.id); if (!p.alive) this.out.to(p.id, { t: 'dead', by: 'the world', days: 0, kills: p.kills }); else for (const o of this.conns.values()) if (o !== c) this._send(o, JSON.stringify({ t: 'actor', ...S.people.card(p) })); this.out.all({ t: 'chat', from: '', text: `${p.name} ${fresh ? 'arrived' : 'is back'}` }); log('net', `client ${c.n} is player ${p.id} ${p.name}${fresh ? ' (new)' : ''}`);
  }

  // --- snapshots
  tick(dt) {
    if ((this.accA += dt * 15) >= 1) { this.accA -= 1; this._actors(); } this.ticks++; for (const c of this.conns.values()) if ((this.ticks + c.n) % SNAP_TICKS === 0) this._zombies(c); // half the clients each tick
    if ((this.accS += dt) >= 1 && this.conns.size && this.sim.horde.swarmCells) { this.accS = 0; this._swarm(); }
    if ((this.accY += dt * 5) >= 1) { this.accY -= 1; for (const c of this.conns.values()) { if (!c.p.alive) continue; const s = JSON.stringify({ t: 'you', ...this.sim.players.you(c.p) }); if (s !== c.last) { c.last = s; this._send(c, s); } } }
    if ((this.accH = (this.accH || 0) + dt) >= 0.5) { this.accH = 0; this._heard(); }
    if ((this.accT += dt) >= 10) { // keep last: the flush below belongs inside the timed tick
      this.accT = 0; this.out.all({ t: 'time', hour: +this.sim.hour.toFixed(3), day: this.sim.day, time: this.sim.time }); }
    this.flush();
  }
  /** the hearing view, twice a second, to those who asked: the nearest notes of what the dead around them heard */
  _heard() {
    const h = this.sim.horde; if (!h.setWatch) return; const who = [...this.conns.values()].filter(c => c.hearing);
    if (who.length) { const list = h.takeNotes(); for (const c of who) { const p = c.p, near = list.map(q => [hyp(q.z[0], q.z[2], p.x, p.z), q]).filter(e => e[0] < 60).sort((a, b) => a[0] - b[0]).slice(0, 40).map(e => e[1]); if (near.length && !this._busy(c)) this._send(c, JSON.stringify({ t: 'heard', list: near })); } }
    h.setWatch(who.map(c => ({ x: c.p.x, z: c.p.z })));
  }
  _busy(c) { if (c.ws.bufferedAmount <= SOFT) return false; this.stats.skipped++; return true; }
  _zombies(c) {
    if (c.ws.readyState !== 1) return; const full = ++c.snaps % FULL_EVERY === 0 || c.owed; if (this._busy(c)) { if (full) c.owed = true; return; } c.owed = false; const h = this.sim.horde, p = c.p, ids = this.ids, R = full ? INTEREST_R : NEAR_R; ids.length = 0;
    h.queryRadius(p.x, p.z, R, i => { if (h.state[i] !== ZS.DEAD) ids.push(i); });
    if (ids.length > MAX_SNAP_ZOMBIES) { // nearest first, by counting rings instead of sorting everything
      const D = this.dist, B = 256, cnt = new Uint32Array(B + 1); D.length = ids.length; for (let k = 0; k < ids.length; k++) { const i = ids[k], b = Math.min(B - 1, Math.floor(hyp(h.x[i], h.z[i], p.x, p.z) / R * B)); D[k] = b; cnt[b]++; } let sum = 0, cut = 0; while (cut < B && sum + cnt[cut] <= MAX_SNAP_ZOMBIES) sum += cnt[cut++]; let spare = MAX_SNAP_ZOMBIES - sum, w = 0; for (let k = 0; k < D.length; k++) if (D[k] < cut || (D[k] === cut && spare-- > 0)) ids[w++] = ids[k]; ids.length = w;
    }
    const rec = this.rec || (this.rec = {}); this._write(c, encodeZombies(this.sim.time, ids.length, full, k => { const i = ids[k]; rec.id = i; rec.x = h.x[i]; rec.y = h.y[i]; rec.z = h.z[i]; rec.yaw = h.yaw[i]; rec.state = h.state[i]; rec.type = h.type[i]; rec.speed = h.speed[i]; rec.flags = h.flags[i] & 255; return rec; }));
  }
  /** the far horde, once a second: cells of the outdoor crowd beyond everyone's own zombie radius (shared/protocol.js SWARM) */
  _swarm() {
    const cells = this.sim.horde.swarmCells(SWARM_CELL), t = this.sim.time, R2 = INTEREST_R * INTEREST_R, pick = [];
    for (const c of this.conns.values()) {
      if (c.ws.readyState !== 1 || this._busy(c)) continue; const p = c.p; pick.length = 0;
      for (let k = 0; k < cells.length; k += 5) { const g = cells[k], x = ((g & 255) + 0.5) * SWARM_CELL - HALF, z = ((g >> 8) + 0.5) * SWARM_CELL - HALF, dx = x - p.x, dz = z - p.z; if (dx * dx + dz * dz > R2) pick.push(g, cells[k + 1], cells[k + 2], cells[k + 3], cells[k + 4]); }
      if (pick.length > SWARM_MAX * 5) { const ord = Array.from({ length: pick.length / 5 }, (_, k) => k).sort((a, b) => (pick[b * 5 + 2] * 4 + pick[b * 5 + 1]) - (pick[a * 5 + 2] * 4 + pick[a * 5 + 1])).slice(0, SWARM_MAX), keep = []; for (const k of ord) keep.push(pick[k * 5], pick[k * 5 + 1], pick[k * 5 + 2], pick[k * 5 + 3], pick[k * 5 + 4]); pick.length = 0; pick.push(...keep); } // the awake masses first
      this._write(c, encodeSwarm(t, pick));
    }
  }
  _anim(a) { const t = this.sim.time; if (a.animUntil > t) return a.anim; if (a.missing && !a.escort) return ANIM.SIT; if (a.speed > .25) return a.crouch ? ANIM.SNEAK : ANIM.MOVE; if (a.kind === 'player' && a.aim) return ANIM.AIM; return ANIM.IDLE; }
  _actors() {
    const S = this.sim, t = S.time; if (!this.conns.size) return; const recs = []; for (const a of S.actors.values()) { const it = held(a), aim = a.kind === 'player' ? a.aim : a.lock > t; recs.push({ a, id: a.id, x: a.x, y: a.y + (a.jump || 0), z: a.z, yaw: a.yaw, pitch: a.pitch, anim: this._anim(a), base: (a.kind === 'npc' ? AF.NPC : 0) | (a.crouch ? AF.CROUCH : 0) | (a.light ? AF.LIGHT : 0) | (aim ? AF.AIMING : 0), flags: 0, held: it ? HELD[it[0]] : 0, hp: Math.max(1, a.hp), speed: a.speed }); }
    for (const c of this.conns.values()) { if (c.ws.readyState !== 1 || this._busy(c)) continue; const p = c.p, list = recs.filter(r => r.a !== p && hyp(r.x, r.z, p.x, p.z) < INTEREST_R); for (const r of list) r.flags = r.base | (r.a.kind === 'npc' && S.people.hostile(r.a, p) ? AF.HOSTILE : 0); this._write(c, encodeActors(t, list)); }
  }
  close() { for (const c of this.all) c.ws.close(1001, 'server closing'); this.wss.close(); setTimeout(() => { for (const c of this.all) c.ws.terminate(); }, 400).unref(); }
}
