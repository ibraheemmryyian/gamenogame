// HUSH client: load, title, connect, predict, draw. The server is right about everything; this makes it feel immediate.
import { pickEndpoint, tokenKeyFor } from './endpoint.js';
import { freshProgress } from '../../shared/progress.js';
import * as THREE from 'three';
import { World } from '../../shared/world.js'; import { WORLD_SEED, DAY_SECONDS, ZS, HALF, EDGE } from '../../shared/constants.js'; import { decodeZombies, decodeActors, decodeSwarm, ANIM, AF } from '../../shared/protocol.js'; import { ITEMS } from '../../shared/items.js'; import { stats, nextRound } from '../../shared/weapons.js'; import { BUILDABLES } from '../../shared/buildables.js'; import { NOISE } from '../../shared/noise.js'; import { noise2 } from '../../shared/rng.js';
import { Net, store } from './net.js'; import { Input } from './input.js'; import { Player, Hands, aimPoint, dirTo, findTarget, MV, lookDir, rightOf } from './player.js'; import { WorldSync, BuildMode, isBuilt, structCentre } from './build.js'; import { AudioEngine, PREDICTED } from './audio/index.js'; import { UI } from './ui/index.js'; import { TimberPlay } from './timber.js'; import { EventsPlay } from './events.js'; import { renderIcons } from './ui/icons.js'; import { compassName, bearingTo, moveItem, roughly, rankName } from './ui/logic.js';

const Q = new URLSearchParams(location.search), canvas = document.getElementById('view'), clamp = (v, a, b) => v < a ? a : v > b ? b : v;
const DEFAULTS = { name: '', sens: 1, fov: 70, volume: .8, music: .8, invert: false, quality: 'high', view: 'third' };
const loadSettings = () => { const raw = store.get('hush.settings'); if (!raw) return { ...DEFAULTS }; try { return { ...DEFAULTS, ...JSON.parse(raw) }; } catch (e) { console.warn('[settings] unreadable, using defaults:', e.message); return { ...DEFAULTS }; } };
const EMPTY = () => ({ hp: 100, stamina: 100, food: 100, water: 100, infection: 0, bleed: 0, inv: new Array(24).fill(null), slot: -1, ammo: 0, reserve: 0, weight: 0, loudness: 0 });

class Game {
  constructor() {
    this.settings = loadSettings(); if (Q.get('name')) this.settings.name = Q.get('name').slice(0, 20); if (['low', 'medium', 'high'].includes(Q.get('quality'))) this.settings.quality = Q.get('quality');
    this.state = { phase: 'title', id: 0, you: EMPTY(), actors: new Map(), loot: new Map(), corpses: new Map(), structs: new Map(), zeds: new Map(), factions: {}, agit: new Map(), journal: [], box: null, prog: freshProgress(), hour: 17.2, day: 1, rain: 0, horde: null, dead: false, tension: 0 };
    this.store = store; this.info = null; this.audio = new AudioEngine({ volume: this.settings.volume }); this.ui = new UI(document.getElementById('ui'), this); this.hud = this.ui.hud; this.events = new EventsPlay(this); this.hands = new Hands(); this.hordeSum = AudioEngine.horde([], { x: 0, y: 0, z: 0 });
    this.input = new Input(canvas, { onAction: (a, v, e) => this.action(a, v, e), onLock: (on, refused) => this.onLock(on, refused) }); this.input.free = Q.get('autojoin') === '1';
    this.renderer = null; this.world = null; this.net = null; this.sendT = 0; this.seq = 0; this.slowT = 0; this.last = performance.now(); this.t = 0; this.hold = 0; this.target = null; this.busy = null; this.animT = {}; this.shotAt = -9; this.ammo = 0; this.slotAt = -9; this.pressed = false; this.lowFps = 0;
    addEventListener('resize', () => this.resize()); addEventListener('keydown', e => { if (this.ui.key(e)) e.stopImmediatePropagation(); }, true);
    addEventListener('pointerdown', () => this.audio.start().catch(e => console.warn('[audio]', e.message))); addEventListener('keydown', () => this.audio.start().catch(e => console.warn('[audio]', e.message)));
    document.addEventListener('visibilitychange', () => { const c = this.audio.ctx; if (c) (document.hidden ? c.suspend() : c.resume()).catch(e => console.warn('[audio]', e.message)); this.last = performance.now(); });
    canvas.addEventListener('mousedown', () => { if (this.state.phase === 'play' && !this.ui.panel && !this.input.locked && !navigator.webdriver) this.input.lock(); });
    canvas.addEventListener('webglcontextlost', e => { e.preventDefault(); this.lost = true; this.input.unlock(); this.ui.notice.show('The picture is gone', 'The graphics driver stopped responding. Your survivor is still out there, so reload soon.', ['Reload', () => location.reload()]); });
  }
  get me() { return this.player; }
  // ---------------------------------------------------------------- boot
  async boot() {
    const tick = () => new Promise(r => setTimeout(r)), title = this.ui.title; requestAnimationFrame(() => this.frame());
    this.audio.load().catch(e => title.fail(`Sound could not be prepared: ${e.message}`)); this.loadInfo(); title.progress(0, 'world'); await tick(); await tick();
    this.useWorld(new World(WORLD_SEED)); title.progress(.06, 'assets');
    const stub = import.meta.env.DEV && (Q.has('stub')) ? await import('./ui/dev/stub-renderer.js') : null, [{ loadAssets }, { GameRenderer }] = stub ? [stub, stub] : await Promise.all([import('./assets.js'), import('./render/index.js')]); this.GameRenderer = GameRenderer;
    this.assets = await loadAssets(null, (f, l) => title.progress(.06 + f * .84, l)); title.progress(.92, 'renderer'); await tick(); this.makeRenderer(); title.progress(1, 'ready');
    if (!this.assets.stub) renderIcons(THREE, this.assets).then(() => { this.hud.beltKey = ''; this.ui.book.refresh(); });
    this.ready = true; title.ready(); console.log('[hush] ready'); if (Q.get('autojoin') === '1') this.play(this.settings.name || 'Survivor');
  }
  useWorld(w) { this.world = w; this.sync = new WorldSync(w); this.state.structs = this.sync.structs; this.player = new Player(this.sync); this.player.view = this.settings.view === 'first' ? 'first' : 'third'; this.plan = new BuildMode(this.sync); this.timber = new TimberPlay(this, w); this.audio.setWorld(w); const n = store.get(`hush.notes.${w.seed}`); try { this.ui.book.notes = n ? JSON.parse(n) : []; } catch (e) { console.warn('[notes] unreadable:', e.message); this.ui.book.notes = []; } }
  makeRenderer() { this.renderer = new this.GameRenderer(canvas, this.world, this.assets, { quality: this.settings.quality }); this.timber.attach(this.renderer); this.resize(); }
  resize() { this.renderer?.resize(innerWidth, innerHeight); if (this.ui.book.open && this.ui.book.tab === 'map') this.ui.book.drawMap(); }
  /** this server's name, password rule and server list, for the title and the server browser */
  loadInfo() { fetch('/info', { cache: 'no-store' }).then(r => r.ok ? r.json() : null).then(i => { if (i?.game !== 'hush') return; this.info = i; this.ui.title.server(i); }).catch(e => console.warn('[hush] server info unavailable:', e.message)); }
  async play(name, password = '') {
    this.settings.name = name; this.saveSettings(); this.audio.start().catch(e => console.warn('[audio]', e.message)); this.ui.title.waiting('Joining'); this.ui.title.fail(''); if (!this.input.free) this.input.lock();
    const Impl = import.meta.env.DEV && Q.has('mock') ? (await import('./ui/dev/mock-net.js')).Net : Net, url = pickEndpoint(location, Q.get('ws'), !!import.meta.env.DEV);
    this.net = new Impl(url, { name, password, tokenKey: tokenKeyFor(url, Q.get('name') ? name : ''), on: (t, m) => { try { this.message(t, m); } catch (e) { const k = this.failed ||= {}; k[t] = (k[t] || 0) + 1; if (k[t] <= 3) console.error(`[net] handling "${t}" failed:`, e); } } }); this.net.connect();
  }
  quit() { this.net?.close(); location.reload(); }
  // ---------------------------------------------------------------- messages
  message(t, m) {
    const s = this.state, r = this.renderer, w = this.world; if (this.timber.message(t, m) || this.events.message(t, m)) return;
    switch (t) {
      case 'status': this.status(m); break; case 'welcome': this.welcome(m); break; case 'you': this.you(m); break;
      case 'swarm': { if (s.phase !== 'play') break; const cells = []; decodeSwarm(m, (x, z, n, awake) => { if (awake) cells.push({ x, z, awake }); }, HALF); s.swarm = cells; break; } // the far horde, heard not seen
      case 'zombies': { if (s.phase !== 'play') break; r.applyZombies(m, performance.now() / 1000); const seen = new Set(), full = decodeZombies(m, (id, x, y, z, yaw, state, type, speed, flags) => { seen.add(id); const q = s.zeds.get(id); if (q) { q.walk = (q.walk || 0) + Math.hypot(x - q.x, z - q.z); Object.assign(q, { x, y, z, yaw, state, type, speed, flags }); } else s.zeds.set(id, { x, y, z, yaw, state, type, speed, flags, walk: 0 }); }).full; if (full) for (const id of s.zeds.keys()) if (!seen.has(id)) s.zeds.delete(id); break; }
      case 'actors': { if (s.phase !== 'play') break; const d = decodeActors(m); r.applyActors(d.list.filter(a => a.id !== s.id), d.time); for (const a of d.list) if (a.id !== s.id) { const q = s.actors.get(a.id) || {}; q.walk = (q.walk || 0) + (q.x === undefined ? 0 : Math.hypot(a.x - q.x, a.z - q.z)); s.actors.set(a.id, Object.assign(q, a)); } break; }
      case 'actor': { const q = s.actors.get(m.id) || {}; if (m.id !== s.id) s.actors.set(m.id, Object.assign(q, m)); else s.look = m.look; r.setActor(m); break; }
      case 'actorGone': s.actors.delete(m.id); r.removeActor(m.id); if (this.ui.talk.npc === m.id || this.ui.trade.npc === m.id) { this.ui.talk.close(); this.ui.trade.close(); this.resume(); } break;
      case 'pos': this.player.place(m.x, m.y, m.z, false); this.fixes = (this.fixes || 0) + 1; break;
      case 'hurt': this.hud.hurt(this.player.yaw, m.dx, m.dz, m.dmg); this.player.shake = Math.min(2.2, this.player.shake + m.dmg / 14); this.audio.own('hurt', .55); this.audio.own('hit', .5); this.busy = null; break;
      case 'dead': if (m.prog) s.prog = m.prog; this.died(m); break; case 'spawned': this.spawned(m.you); break;
      case 'prog': s.prog = { known: m.known, skills: m.skills, record: m.record }; this.ui.book.refresh(); break;
      case 'rank': this.toast(`You are now a ${m.name}. Fresh starts get more kit`, 'good'); this.log('rank', `You became a ${m.name}`, ''); this.audio.own('toll', .3, { bus: 'music' }); break;
      case 'edge': if (m.why === 'struct') { this.sync.underEdge(m.node, m.dir, m.kind); break; } this.sync.setEdge(m.node, m.dir, m.kind); r.edgeChanged(m.node, m.dir); break; // structures bring their own message
      case 'felled': this.sync.fell(m.id); r.treeFelled(m.id, m.dir); break; case 'treehit': { const q = w.trees[m.id]; r.treeHit?.(m.id); if (q && Math.hypot(q.x - this.player.x, q.z - this.player.z) < 3) this.player.shake += .15; break; }
      case 'struct': this.struct(m); break; case 'structGone': { const S = s.structs.get(m.id); this.sync.removeStruct(m.id); if (S) this.edgesOf(S); r.removeStruct(m.id); if (this.player.deck?.id === m.id) { this.player.deck = null; this.player.grounded = false; } if (s.box?.id === m.id) this.closeAll(); break; }
      case 'loot': s.loot.set(m.id, m); r.setLoot(m); break; case 'lootGone': s.loot.delete(m.id); r.removeLoot(m.id); break;
      case 'corpse': { const { store: box, ...c } = m; s.corpses.set(m.id, c); if (r.setCorpse) r.setCorpse(c); if (box) this.openBox({ kind: 'corpse', id: m.id, name: m.name ? `What ${m.name} carried` : 'On the body', store: box }); break; } case 'corpseGone': s.corpses.delete(m.id); r.removeCorpse?.(m.id); if (s.box?.id === m.id) this.closeAll(); break;
      case 'sound': this.heard(m); break; case 'shot': if (m.id !== s.id) { r.shot(m); this.whizz(m); if (m.what === 'wall') this.audio.impact(...m.hit, m.d); } break; case 'hitmark': this.hitmark(m); break; case 'swing': if (m.id !== s.id) { r.swing?.(m.id); const a = s.actors.get(m.id); if (a) this.audio.play('swing_mid', { x: a.x, y: a.y + 1.2, z: a.z, r: 16, gain: .55 }); } break;
      case 'blood': r.blood(m); r.flinch(m); this.audio.play('hit', { x: m.x, y: m.y, z: m.z, r: 26, gain: m.head ? .8 : .55 }); break; case 'boom': { r.boom(m); const d = Math.hypot(m.x - this.player.x, m.z - this.player.z); this.player.shake += clamp(3 - d / 14, 0, 3); break; } case 'fire': r.fire(m); this.fireLoop(m); break; case 'throw': r.throwItem(m); break;
      case 'agit': s.agit.set(m.b, { level: m.level, count: m.count, t: this.t }); r.agitation(m.b, m.level); break; case 'pour': r.pour(m); this.audio.play('z_scream', { ...m, r: 120, gain: .7 }); break; case 'zdead': { const q = s.zeds.get(m.id); if (q) q.state = ZS.DEAD; r.zombieDead(m); break; }
      case 'crew': s.crew = m.crew; break; // who shares your base: /crew in chat
      case 'dialog': this.dialog(m); break; case 'rep': { const f = s.factions[m.faction] ||= { name: m.faction, rep: 0 }; const up = m.value > f.rep; f.rep = m.value; f.standing = null; if (m.why) { this.toast(m.why, up ? 'good' : 'bad'); this.log('rep', m.why, `${f.name} now rates you ${m.value}`); } break; }
      case 'factions': s.factions = m.factions || {}; break; case 'crime': { const n = m.witnesses, k = Array.isArray(n) ? n.length : n; this.toast(m.text, 'bad'); this.log('crime', m.text, k ? `${k === 1 ? 'One witness' : k + ' witnesses'}. It is not on record until one of them talks` : ''); this.audio.own('toll', .35, { bus: 'music' }); break; }
      case 'toast': this.toast(m.text, m.tone); break; case 'chat': this.hud.say(m.from, m.text); break; case 'time': s.hour = m.hour; s.day = m.day ?? s.day; break; case 'error': this.toast(m.text || 'The server refused that', 'bad'); break;
      default: console.warn('[net] unhandled message', t, JSON.stringify(m)?.slice(0, 200));
    }
  }
  status(m) {
    if (m.state === 'joined') { this.ui.notice.hide(); this.netText = ''; return; }
    if (m.state === 'refused') { const why = m.reason || 'The server would not let you in.', text = why.charAt(0).toUpperCase() + why.slice(1) + '.'; if (this.state.phase === 'title') { this.ui.title.waiting(null); this.ui.title.fail(text); if (m.code === 4003) this.ui.title.askPassword(true); } else { this.input.enabled = false; this.closePanels(); this.audio.silence(); this.ui.notice.show('Turned away', text, ['Back to title', () => this.quit()]); } return; }
    if (m.state !== 'lost') return;
    if (this.state.phase === 'title') { this.ui.title.waiting(null); this.ui.title.fail(m.reason || 'No answer from the server. Trying again.'); return; }
    this.input.enabled = false; this.closePanels(); this.audio.silence(); this.ui.notice.show('Lost contact', `The server stopped answering${m.reason ? ` (${m.reason})` : ''}. Trying again${m.attempt > 1 ? `, attempt ${m.attempt}` : ''}. Your place is kept.`, ['Back to title', () => this.quit()]);
  }
  welcome(m) {
    const s = this.state, again = s.phase === 'play'; if (m.seed !== undefined && m.seed !== this.world.seed) { if (again) { location.reload(); return; } console.log('[hush] building world', m.seed); this.useWorld(new World(m.seed)); canvas.replaceWith(canvas); this.renderer.dispose?.(); this.makeRenderer(); }
    const w = this.world, r = this.renderer, before = w.edges.slice(), felled = new Set(w.trees.filter(t => t.felled).map(t => t.id)), old = { structs: [...s.structs.keys()], loot: [...s.loot.keys()], actors: [...s.actors.keys()], corpses: [...s.corpses.keys()] };
    this.sync.reset(); for (const S of m.structs || []) this.sync.setStruct(S); for (const [n, d, k] of m.doors || []) if (k !== EDGE.STRUCT && !this.sync.over.has(this.sync._key(n, d))) this.sync.setEdge(n, d, k); for (const id of m.felled || []) { this.sync.fell(id); if (!felled.has(id)) r.treeFelled(id, 0); }
    for (let i = 0; i < before.length; i++) if (before[i] !== w.edges[i]) r.edgeChanged(i >> 2, i & 3);
    for (const S of m.structs || []) r.setStruct(S); for (const id of old.structs) if (!s.structs.has(id)) r.removeStruct(id);
    s.loot.clear(); for (const L of m.loot || []) { s.loot.set(L.id, L); r.setLoot(L); } for (const id of old.loot) if (!s.loot.has(id)) r.removeLoot(id);
    s.corpses.clear(); for (const c of m.corpses || []) { s.corpses.set(c.id, c); r.setCorpse?.(c); } for (const id of old.corpses) if (!s.corpses.has(id)) r.removeCorpse?.(id);
    s.actors.clear(); s.zeds.clear(); s.agit.clear(); s.id = m.id; for (const A of m.actors || []) { if (A.id === m.id) s.look = A.look; else s.actors.set(A.id, { ...A }); r.setActor(A); } for (const id of old.actors) if (!s.actors.has(id)) r.removeActor(id);
    if (Array.isArray(m.factions)) s.factions = Object.fromEntries(m.factions.map(f => [f.id, { ...f, rep: f.rep ?? f.value ?? 0 }])); else s.factions = m.factions || {}; for (const a of m.agit || []) this.message('agit', a);
    s.hour = m.hour ?? s.hour; s.day = m.day ?? s.day; s.population = m.horde; this.events.welcome(m.events); s.phase = 'play'; this.ui.title.show(false); this.hud.el.classList.add('on'); r.freeCam = null; this.input.enabled = true;
    if (m.you) { s.look = m.you.look || s.look; this.you(m.you, true); if (m.you.x !== undefined) this.player.place(m.you.x, m.you.y, m.you.z); if (m.you.yaw !== undefined && !again) this.player.yaw = m.you.yaw; if (m.you.alive !== false) { s.dead = false; this.ui.death.hide(); } }
    this.resume();
  }
  you(m, force) {
    const s = this.state, slot = s.you.slot; if (m.prog) s.prog = m.prog; Object.assign(s.you, m); delete s.you.t; delete s.you.prog; if (!force && this.t - this.slotAt < .8) s.you.slot = slot; // our own choice is newer than this message
    if (m.inv) { if (force || this.hands.slot !== s.you.slot) this.hands.equip(s.you.slot, s.you.inv); else this.hands.sync(s.you.inv); }
    if (m.ammo !== undefined) this.ammo = this.t - this.shotAt > .4 ? m.ammo : Math.min(this.ammo, m.ammo); if (m.inv) { this.ui.book.refresh(); if (this.ui.trade.open) this.ui.trade.draw(); }
  }
  edgesOf(S) { const w = this.world, seen = new Set(); for (const [n, d] of S.def && BUILDABLES[S.def].place !== 'cell' ? this.sync.edgesFor(S) : []) { if (!seen.has(n * 4 + d)) { seen.add(n * 4 + d); this.renderer.edgeChanged(n, d); } } }
  struct(m) {
    const { t: _t, store: box, ...S } = m, s = this.state, old = s.structs.get(S.id); this.sync.setStruct(S); this.renderer.setStruct(S); if (!old || old.done !== S.done || old.open !== S.open) this.edgesOf(S);
    if (box) this.openBox({ kind: 'struct', id: S.id, name: BUILDABLES[S.def].name, store: box }); if (old && isBuilt(S) && !isBuilt(old)) { this.audio.play('place', { ...structCentre(S, this.world), r: 25, gain: .6 }); if (S.owner === s.id) this.toast(`${BUILDABLES[S.def].name} finished`, 'good'); }
  }
  openBox(b) { const s = this.state; if (s.box?.id === b.id) { s.box = b; this.ui.book.refresh(); } else if (this.wantBox === b.id) { this.wantBox = 0; s.box = b; this.audio.own('loot', .4); this.openBook('pack', true); } }
  heard(m) {
    const s = this.state, mine = m.by === s.id && s.id; this.audio.sound(m, s.id); if (mine && PREDICTED.has(m.k)) return; this.hud.heard(m, this.player, mine); if (mine || (m.r >= 30 && Math.hypot(m.x - this.player.x, m.z - this.player.z) < 160)) this.renderer.noiseRing(m.x, m.y, m.z, m.r);
  }
  /** a noise we made and already know about */
  ownNoise(k, scale = 1) { const p = this.player, r = NOISE[k] * scale; this.hud.heard({ k, r, x: p.x, z: p.z }, p, true); if (r >= 12) this.renderer.noiseRing(p.x, p.y + .1, p.z, r); }
  whizz(m) { const p = this.player, [ox, oy, oz] = m.o, [dx, dy, dz] = m.d, t = (p.x - ox) * dx + (p.y + 1.5 - oy) * dy + (p.z - oz) * dz, len = Math.hypot(m.hit[0] - ox, m.hit[1] - oy, m.hit[2] - oz); if (t < 4 || t > len) return; const x = ox + dx * t, y = oy + dy * t, z = oz + dz * t; if (Math.hypot(x - p.x, y - p.y - 1.5, z - p.z) < 2.4) { this.audio.play('whizz', { x, y, z, r: 12, gain: 1.1, travel: false, priority: 1 }); p.shake += .35; } }
  /** the server confirms a hit of ours: a mark on the crosshair, a click in the ear, the hands feel it */
  hitmark(m) { this.hud.hitmark(!!m.head, !!m.kill); this.audio.own(m.kill ? 'hit_kill' : 'hit_tick', m.kill ? .5 : m.head ? .42 : .32, { bus: 'ui', rate: m.head ? 1.25 : 1 }); this.renderer.viewHit(m.melee ? 1 : .25); if (m.melee) { this.audio.own('smack', m.head ? .55 : .45, { send: .1 }); this.player.shake = Math.min(2.2, this.player.shake + (m.kill ? .3 : .2)); } }
  count(id) { return this.state.you.inv.reduce((a, q) => a + (q?.[0] === id ? q[1] : 0), 0); }
  /** the next kind of round for the held gun: what is loaded goes back into the pack */
  switchAmmo() { const h = this.hands, d = h.def; if (d?.kind !== 'weapon' || h.reloadT) return; const n = nextRound(d, h.meta, id => this.count(id)); if (!n) { this.toast(`You have no other rounds for the ${d.name.toLowerCase()}`, 'bad'); return; } this.send('ammo'); this.audio.own('reload', .4); this.toast(`Loading ${ITEMS[n].name}`); }
  fireLoop(m) { if (!this.audio.ctx) return; this.audio.loop(`fire:${m.x}:${m.z}`, 'loop:fire', { x: m.x, y: m.y, z: m.z, r: 40 }, m.s, .7); }
  dialog(m) { if (this.ui.book.open) this.ui.book.close(); if (m.trade) { this.ui.talk.hide(); this.ui.trade.show(m); } else { this.ui.trade.hide(); this.ui.talk.show(m); } this.input.unlock(); this.input.clear(); }
  died(m) { const s = this.state; s.dead = true; s.box = null; this.closePanels(); this.plan.stop(); this.busy = null; const p = this.player, beds = [...s.structs.values()].filter(S => BUILDABLES[S.def]?.spawn && isBuilt(S) && S.owner === s.id).map(S => { const c = structCentre(S, this.world), d = Math.hypot(c.x - p.x, c.z - p.z); return { id: S.id, name: `${BUILDABLES[S.def].name.toLowerCase()}${d > 12 ? `, ${roughly(d)} ${compassName(bearingTo(p.x, p.z, c.x, c.z))}` : ''}`, d }; }).sort((a, b) => a.d - b.d).slice(0, 6); this.log('death', m.by ? `Killed by ${m.by}` : 'Died'); this.ui.death.show(m, beds); this.input.unlock(); }
  spawned(y) { this.state.dead = false; this.ui.death.hide(); this.you(y, true); this.player.crouch = false; this.player.place(y.x, y.y, y.z); if (y.yaw !== undefined) this.player.yaw = y.yaw; this.hud.flashV = 0; this.resume(); }
  log(kind, text, note = '') { const s = this.state; s.journal.push({ kind, text, note, day: s.day, hour: s.hour }); if (s.journal.length > 120) s.journal.shift(); this.ui.book.refresh(); }
  // ---------------------------------------------------------------- ui hooks
  send(t, m) { return this.net?.send(t, m); }
  toast(t, tone) { this.hud.toast(t, tone); } sound(n) { this.audio.own(n, .5, { bus: 'ui' }); }
  closePanels() { this.ui.closePanels(); this.hud.openChat(false); this.input.clear(); }
  closeAll() { this.closePanels(); this.resume(); }
  resume() { if (this.state.phase !== 'play' || this.ui.panel) return; this.ui.resume.show(false); canvas.focus(); if (!this.input.free) this.input.lock(); }
  openBook(tab, keepBox) { if (this.state.dead) return; if (!keepBox) this.state.box = null; this.plan.stop(); this.ui.talk.close(); this.ui.trade.close(); if (this.ui.paused) { this.ui.paused = false; this.ui.pause.show(false); } this.ui.book.show(tab); this.input.clear(); this.input.unlock(); this.ui.resume.show(false); }
  openServers() { this.ui.servers.show(true); } closeServers() { this.ui.servers.show(false); }
  openSettings() { this.ui.settings.show(true); } closeSettings() { this.ui.settings.show(false); this.saveSettings(); if (this.ui.paused) this.ui.pause.show(true); }
  saveSettings() { store.set('hush.settings', JSON.stringify(this.settings)); }
  applySettings(key) { if (key === 'view') { this.player.view = this.settings.view === 'first' ? 'first' : 'third'; this.saveSettings(); } this.audio.setVolume(this.settings.volume); if (this.audio.bus) this.audio.bus.music.gain.value = .55 * this.settings.music; if (key === 'quality') { this.saveSettings(); if (this.renderer?.setQuality) this.renderer.setQuality(this.settings.quality); else this.ui.settings.note.textContent = 'The new picture setting starts when you reload the page.'; } }
  onLock(on, refused) { if (on) { this.ui.resume.show(false); return; } if (this.state.phase !== 'play' || this.ui.panel || this.input.free || this.state.dead || this.ui.notice.el.classList.contains('on')) return; if (refused) this.ui.resume.show(true); else this.ui.openPause(); }
  saveNotes(n) { store.set(`hush.notes.${this.world.seed}`, JSON.stringify(n)); }
  nearBench() { const p = this.player; for (const S of this.state.structs.values()) if (BUILDABLES[S.def]?.bench && isBuilt(S)) { const c = structCentre(S, this.world); if (Math.hypot(c.x - p.x, c.z - p.z) < 4.4) return true; } return false; }
  move(from, to, n) { const y = this.state.you, next = moveItem(y.inv, from, to, n); if (!next) { this.ui.book.refresh(); return; } y.inv = next; this.hands.sync(next); this.audio.own('loot', .25); this.send('move', { from, to, n: n ?? undefined }); this.ui.book.refresh(); }
  equip(i) { this.timber.equip(i); const y = this.state.you; if (i === y.slot) i = -1; y.slot = i; this.slotAt = this.t; this.hands.equip(i, y.inv); const s = y.inv[i]; this.ammo = s?.[2]?.mag || 0; const d = s && ITEMS[s[0]], st = d?.kind === 'weapon' ? stats(d, s[2]) : null; y.reserve = st ? this.count(st.am) : 0; this.send('equip', { slot: i }); this.audio.own('loot', .22); this.busy = null; this.ui.book.refresh(); }
  useItem(i) { const s = this.state.you.inv[i], d = s && ITEMS[s[0]]; if (!d || this.busy) return; if (d.kind === 'attach') { this.send('attach', { i }); return; } const t = d.use || 1.2; this.send('use', { i }); this.audio.use(d.id); this.busy = { label: `${d.kind === 'food' ? 'Eating' : d.kind === 'drink' ? 'Drinking' : 'Using'} ${d.name.toLowerCase()}`, hint: 'Walking off stops it', t: 0, dur: t, anim: ANIM.USE }; }
  craft(r) { if (this.busy) return; this.send('craft', { id: r.id }); this.busy = { label: `Making ${ITEMS[r.out[0]].name.toLowerCase()}`, hint: 'Walking off stops it', t: 0, dur: r.time, anim: ANIM.WORK }; this.audio.own(r.noise === 'hammer' ? 'hammer' : r.noise === 'chop' ? 'chop' : 'bandage', .4); if (this.ui.book.open) this.closeAll(); }
  startPlan(id) { this.closePanels(); this.plan.start(id); this.resume(); }
  chatDone(t) { if (t) this.send('chat', { text: t }); canvas.focus(); }
  // ---------------------------------------------------------------- input
  action(a, v, e) {
    const s = this.state, ui = this.ui; if (s.phase !== 'play') { if (a === 'escape' && ui.servers.open) this.closeServers(); else if (a === 'escape' && ui.settings.open) this.closeSettings(); return; }
    if (a === 'escape') { if (ui.settings.open) this.closeSettings(); else if (s.dead) return; else if (ui.panel) this.closeAll(); else if (this.plan.def) this.plan.stop(); else { ui.openPause(); this.input.unlock(); } return true; }
    if (s.dead || ui.settings.open) return; const tab = { pack: 'pack', build: 'plans', map: 'map', journal: 'journal', road: 'road' }[a];
    if (tab) { if (ui.talk.open || ui.trade.open) return true; if (this.plan.def && a === 'build') this.plan.stop(); else if (ui.book.open && ui.book.tab === tab) this.closeAll(); else this.openBook(tab, tab === 'pack' && ui.book.open); return true; }
    if (ui.book.open && a === 'interact' && s.box) { this.closeAll(); return true; }
    if (ui.panel || !this.input.enabled) return; const p = this.player, h = this.hands, d = h.def;
    if (a === 'chat') { this.input.clear(); this.hud.openChat(true); return true; } if (a === 'digit' && v <= 6) { this.plan.stop(); this.equip(v - 1); return true; } if (!this.input.active) return; if (this.timber.action(a, v)) return;
    switch (a) {
      case 'fire': if (this.plan.def) this.place(); else this.pressed = true; break; case 'aim': if (this.plan.def) this.plan.stop(); break;
      case 'wheel': { let k = s.you.slot; for (let i = 0; i < 6; i++) { k = ((k < 0 ? (v > 0 ? -1 : 6) : k) + v + 6) % 6; if (s.you.inv[k]) break; } if (k !== s.you.slot && s.you.inv[k]) this.equip(k); break; }
      case 'crouch': p.crouch = !p.crouch; break; case 'jump': p.jump(); break; case 'hands': if (s.you.slot >= 0) this.equip(s.you.slot); break; case 'shoulder': p.shoulder *= -1; break; case 'view': { this.settings.view = p.view = p.view === 'first' ? 'third' : 'first'; this.saveSettings(); this.ui.settings.redraw?.(); this.toast(p.view === 'first' ? 'First person' : 'Over the shoulder'); break; }
      case 'reload': if (this.plan.def) { this.plan.rotate(); this.sound('pencil'); } else this.reload(); break;
      case 'light': if (!s.you.inv.some(q => q?.[0] === 'flashlight')) this.toast('You have no flashlight', 'bad'); else { p.light = !p.light; this.audio.own('light', .4); this.renderer.setFlashlight(p.light); } break;
      case 'mode': { const m = h.toggleMode(); if (m) this.audio.own('light', .3); break; } case 'ammo': this.switchAmmo(); break; case 'demolish': if (this.target?.kind === 'struct') this.send('demolish', { id: this.target.id }); break;
      case 'interact': this.hold = 0; this.holdDone = false; break;
    }
  }
  reload() { const y = this.state.you, h = this.hands, S = h.st; if (h.reload(this.ammo, y.reserve)) { this.send('reload'); const k = S.reloadStyle === 'break' ? 'break_open' : S.load === 'single' ? 'shell_in' : 'reload'; this.audio.own(k, .5); if (S.load === 'single') { const n = Math.min(S.mag - this.ammo, y.reserve); for (let i = 1; i < Math.min(n, 9); i++) this.audio.own('shell_in', .42, { delay: S.reload + S.per * i - .12, rate: .95 + Math.random() * .1 }); } if (S.cycle) this.audio.own(S.cycle, .45, { delay: h.reloadT - .45 }); } else if (h.def?.kind === 'weapon' && !y.reserve && this.ammo < S.mag) this.toast(`No ${ITEMS[S.am].name} left`, 'bad'); }
  place() { const a = this.plan.at; if (!a || this.plan.reason) { this.toast(this.plan.reason || 'It does not fit here', 'bad'); return; } this.send('build', { id: this.plan.def.id, x: a.x, z: a.z, node: a.node, rot: a.rot }); this.audio.own('place', .4); if (!this.taughtBuild) { this.taughtBuild = true; this.toast('Marked out. Walk up to it and hold E to build it, piece by piece'); } }
  interact(t) {
    const p = this.player; if (t.kind === 'timber') { this.timber.interact(t); return; } if (t.kind === 'event') { this.send('interact', { kind: 'event', id: t.id }); return; } if (t.act === 'bench') { this.openBook('pack'); return; } if (t.act === 'hammer') { this.send('hammer', { id: t.id }); this.animT.work = this.t + .5; return; }
    if (t.kind === 'corpse' || (t.kind === 'struct' && (BUILDABLES[t.S.def].store || BUILDABLES[t.S.def].converts))) this.wantBox = t.id; if (t.kind === 'car') this.busy = null; if (t.kind === 'loot') this.animT.use = this.t + .4; this.send('interact', { kind: t.kind, id: t.id }); if (t.kind === 'npc') p.vx = p.vz = 0;
  }
  // ---------------------------------------------------------------- frame
  frame() {
    requestAnimationFrame(() => this.frame()); const now = performance.now(), dt = Math.min(.25, (now - this.last) / 1000); this.last = now; this.t += dt; if (this.lost || document.hidden) return;
    try { if (this.state.phase === 'title') this.titleFrame(dt); else this.playFrame(dt); this.errors = 0; } catch (e) { this.errors = (this.errors || 0) + 1; if (this.errors < 4 || this.errors % 300 === 0) console.error('[frame]', e); if (this.errors === 60) this.ui.notice.show('Something broke', `The game could not draw the last second: ${e.message}`, ['Reload', () => location.reload()]); }
    this.pressed = false;
  }
  titleFrame(dt) {
    this.ui.title.update(dt); const r = this.renderer; if (!r || !this.ready) return; const c = this.world.city, a = this.t * .012, x = c.x0 + 6 - HALF + Math.sin(a) * 1.5, z = c.z0 + 96 - HALF; // looking down a dead street at the hospital
    r.freeCam = { x, y: this.world.heightAt(x, z) + 2.1, z, yaw: .42 + Math.sin(a) * .1, pitch: .05, fov: 58 }; r.setTime(17.4); r.setWeather(.1); r.render(dt);
  }
  playFrame(dt) {
    const s = this.state, p = this.player, I = this.input, r = this.renderer, y = s.you, play = !this.ui.panel && !s.dead; s.hour = (s.hour + dt * 24 / DAY_SECONDS) % 24; const [lx, ly] = I.takeLook(); if (play) p.look(lx, ly, this.settings.sens, this.settings.invert);
    const move = play && !this.hud.chat.classList.contains('open'), ax = (a, b) => move ? (I.has(a) ? 1 : 0) - (I.has(b) ? 1 : 0) : 0, over = y.weight > 42 ? .3 : 0; const gun = this.hands.def?.kind === 'weapon';
    p.step(dt, { mx: ax('right', 'left'), mz: ax('forward', 'back'), sprint: move && I.has('sprint') && !this.timber.busy, aim: play && I.aim && gun && !this.timber.busy && !this.hands.reloadT && !this.plan.def, stamina: s.dead ? 0 : y.stamina, slow: Math.min(.85, over + this.timber.slow + (this.busy ? .55 : 0)) });
    for (const e of p.events.splice(0)) this.body(e); const w = this.world, cam = p.camera(dt, { fov: this.settings.fov, zoom: this.hands.st?.zoom ?? 20 }); this.cam = cam;
    if (s.dead) { this.deadT = (this.deadT || 0) + dt; const k = 1 - Math.exp(-this.deadT * .5); cam.x -= cam.dir[0] * k; cam.y += k * 2.2; cam.z -= cam.dir[2] * k; cam.pitch = Math.min(cam.pitch, -.75 * k); cam.firstPerson = false; } else this.deadT = 0;
    const bodies = []; for (const [id, q] of s.zeds) if (q.state !== ZS.DEAD && Math.abs(q.x - p.x) < 200 && Math.abs(q.z - p.z) < 200) bodies.push({ id, x: q.x, y: q.y, z: q.z, h: q.type === 2 ? .7 : 1.85, r: .42 }); for (const a of s.actors.values()) if (a.x !== undefined) bodies.push({ id: a.id, x: a.x, y: a.y, z: a.z, h: 1.85, r: .42 });
    if (this.busy) { this.busy.t += dt; if (this.busy.t >= this.busy.dur || (p.speed > 2.2 && this.busy.t > .15)) this.busy = null; }
    if (play) { this.act(dt, cam, bodies); this.targets(dt, cam); } else { this.target = null; this.hold = 0; } this.timber.update(dt, cam, play); this.events.update(dt);
    if ((this.sendT += dt) >= .05) { this.sendT = Math.min(.05, this.sendT - .05); if (!s.dead) this.send('state', { x: +p.x.toFixed(3), y: +p.y.toFixed(3), z: +p.z.toFixed(3), yaw: +p.yaw.toFixed(4), pitch: +p.pitch.toFixed(4), mv: p.mv, crouch: p.crouch, aim: p.aim, light: p.light, seq: ++this.seq }); }
    if ((this.slowT -= dt) <= 0) { this.slowT = .2; this.slow(); }
    // --- draw
    const ghost = this.plan.def && play ? this.plan.update(this.groundAim(cam), p) : null; if (this.plan.def && play) { r.ghost(this.plan.def.id, ghost || null); this.hadGhost = true; } else if (this.hadGhost) { r.ghost(null); this.hadGhost = false; }
    const hd = this.hands, fp = cam.firstPerson && !s.dead && !this.timber.busy;
    r.setView(fp ? { item: hd.item, t: this.t, yaw: cam.yaw, pitch: cam.pitch, aim: p.aimT, run: p.mv === MV.RUN && !p.aim ? 1 : 0, bob: p.bobA, bobPh: p.bobPh, shotAt: this.shotAt, swingAt: this.swingAt ?? -9, swingDur: this.swingDur || .5, reload: hd.reloadT > 0 && hd.reloadDur ? 1 - hd.reloadT / hd.reloadDur : -1, meta: hd.meta, use: this.busy?.anim === ANIM.USE ? this.busy.t / this.busy.dur : hd.useT > 0 ? hd.useT / hd.useTime : 0, block: this.wallAhead(cam) } : null);
    r.setLocalPlayer({ x: cam.body.x, y: cam.body.y, z: cam.body.z, yaw: p.yaw, pitch: p.pitch, speed: p.speed, anim: this.anim(), held: this.timber.busy ? null : this.hands.item, crouch: p.crouch, firstPerson: cam.firstPerson, aim: p.aim, light: p.light, look: s.look, moveYaw: p.moveYaw, id: s.id });
    r.freeCam = cam; r.setTime(s.hour); r.setWeather(s.rain); r.render(dt);
    this.audio.listener({ x: cam.x, y: cam.y, z: cam.z, yaw: cam.yaw, pitch: cam.pitch, node: p.node }); this.audio.update(dt, { zeds: s.zeds, horde: this.hordeSum, agit: this.agitNear || 0, hour: s.hour, rain: s.rain, hp: y.hp, stamina: y.stamina, dead: s.dead, tension: s.tension });
    const away = s.dead || this.ui.talk.open; if (this.away !== away) { this.away = away; this.hud.el.classList.toggle('away', away); }
    this.hud.update(dt, { you: y, yaw: p.yaw, threat: { awakeNear: this.hordeSum.awakeNear, awakeFar: this.hordeSum.awake, agit: this.agitNear || 0 }, item: this.timber.busy ? null : this.hands.item, meta: this.hands.meta, ammo: this.ammo, reloading: this.hands.reloadT > 0, mode: [this.hands.def?.auto ? (this.hands.auto ? 'Automatic' : 'Single shots') : '', this.hands.st?.am && this.hands.st.am !== this.hands.def?.ammo ? ITEMS[this.hands.st.am].name : ''].filter(Boolean).join(', '), spread: this.hands.spread, pxPerRad: innerHeight / 2 / Math.tan(cam.fov * Math.PI / 360), aim: p.aim, target: play ? this.target : null, hold: this.target?.hold ? this.hold / this.target.hold : 0, busy: this.busy && { label: this.busy.label, hint: this.busy.hint, v: this.busy.t / this.busy.dur }, plan: this.plan.def && play ? { name: this.plan.def.name, reason: this.plan.reason } : null, net: this.netText, tags: play ? this.tags(cam) : [] });
  }
  anim() { const t = this.t, a = this.animT, p = this.player; if (this.state.dead) return ANIM.DEAD; if (t < (a.fire || 0)) return ANIM.FIRE; if (t < (a.melee || 0)) return ANIM.MELEE; if (this.hands.reloadT > 0) return ANIM.RELOAD; if (this.busy) return this.busy.anim; if (t < (a.work || 0)) return ANIM.WORK; if (t < (a.use || 0)) return ANIM.USE; if (p.aim) return ANIM.AIM; if (p.mv === MV.SNEAK) return ANIM.SNEAK; return p.mv ? ANIM.MOVE : ANIM.IDLE; }
  body(e) { const p = this.player; if (e.k === 'step') { this.audio.step(e.mv, p.node, p.x, p.z); this.ownNoise(['sneak', 'sneak', 'walk', 'run'][e.mv]); } else if (e.k === 'land') { this.audio.own('land', clamp(e.v / 9, .25, 1)); this.ownNoise('land'); if (e.v > 8) p.shake += .8; } else if (e.k === 'vault') this.audio.own('vault', .5); else if (e.k === 'jump') this.audio.own('loot', .2); }
  /** 0..1: how close a wall is in front of the eye, for lowering what is in your hands */
  wallAhead(cam) { const d = cam.dir, L = .62, k = this.world.raycast(cam.x, cam.y - .05, cam.z, cam.x + d[0] * L, cam.y - .05 + d[1] * L, cam.z + d[2] * L); return k < 1 ? clamp((1 - k) * 1.6, 0, 1) : 0; }
  /** a swing of the hands, for the first-person arms and our own body */
  swung(dur) { this.swingAt = this.t; this.swingDur = clamp(dur, .35, .8); this.renderer.swing(); }
  /** where to aim a blow: the body under the crosshair if it is in reach, otherwise straight ahead */
  meleeYaw(cam, bodies, reach) { const p = this.player, a = aimPoint(this.world, cam, bodies, reach + 1.6); if (a.hit) { const x = a.hit.x - p.x, z = a.hit.z - p.z; if (Math.hypot(x, z) < reach + .6 && Math.hypot(x, z) > .2) return Math.atan2(x, z); } return p.yaw; }
  /** where a blueprint would go: the crosshair on the ground, or a few metres ahead */
  groundAim(cam) { const a = aimPoint(this.world, cam, [], 14).p, p = this.player; const d = Math.hypot(a[0] - p.x, a[2] - p.z); if (d > 1.2 && d < 8) return { x: a[0], z: a[2] }; const k = d <= 1.2 ? 1.6 : 4; return { x: p.x + Math.sin(p.yaw) * k, z: p.z + Math.cos(p.yaw) * k }; }
  act(dt, cam, bodies) {
    const p = this.player, y = this.state.you, h = this.hands, I = this.input; if (this.plan.def || this.timber.busy) { h.update(dt, { fire: false, pressed: false, ammo: 0, reserve: 0, stamina: 0 }); return; }
    for (const e of h.update(dt, { fire: I.fire && !this.busy, pressed: this.pressed && !this.busy, ammo: this.ammo, reserve: y.reserve, stamina: y.stamina, moving: p.speed > 1, aim: p.aim, run: p.mv === MV.RUN && !p.aim })) {
      if (e.k === 'reload') this.reload(); else if (e.k === 'dry') { this.audio.own('dry', .4); this.toast(`No ${ITEMS[h.st.am].name} left`, 'bad'); } else if (e.k === 'jam') { this.audio.own('dry', .4); this.toast(`Jammed. Mend it with a repair kit`, 'bad'); }
      else if (e.k === 'interrupt') { this.ammo += e.n; if (h.st.cycle) this.audio.own(h.st.cycle, .4); }
      else if (e.k === 'shot') {
        const S = e.def, a = aimPoint(this.world, cam, bodies, S.range), o = [p.x, cam.eye[1], p.z], d = dirTo(o, a.p), sup = S.sup, k = S.noise, seed = Math.random() * 1e9 | 0; this.send('fire', { o: o.map(v => +v.toFixed(3)), d: d.map(v => +v.toFixed(5)), seed });
        this.ammo--; this.shotAt = this.t; this.animT.fire = this.t + .13;
        this.audio.shot(k, S.quiet); if (S.cycle && this.ammo > 0) this.audio.own(S.cycle, .4, { delay: Math.min(.3, 30 / S.rpm) }); this.ownNoise(k, S.quiet); p.recoil(S.recoil * (p.aim ? .8 : 1.15) * (p.crouch ? .8 : 1)); p.yaw += (Math.random() - .5) * S.recoil * .35; p.shake += S.recoil * 3; const m = this.renderer.muzzleWorld(), hit = a.t >= S.range * .99 ? 'none' : a.hit ? 'zombie' : 'wall'; this.renderer.shot({ id: this.state.id, o: m ? [m.x, m.y, m.z] : o, d, hit: a.p, what: hit, item: h.item, sup }); if (hit === 'wall') this.audio.impact(...a.p, d); this.audio.shell(h.item, p.node, p.x, p.y, p.z);
      } else if (e.k === 'melee') { if (this.timber.strike()) { /* the axe went into timber */ } else if (this.target?.kind === 'tree' && e.def.chop && !this.timber.enemyNear()) this.send('interact', { kind: 'tree', id: this.target.id }); else this.send('melee', { yaw: +this.meleeYaw(cam, bodies, e.def.reach || 1.4).toFixed(4), pitch: +p.pitch.toFixed(4) }); this.audio.swing(e.def); this.animT.melee = this.t + Math.min(.7, e.def.rate); this.swung(e.def.rate); y.stamina = Math.max(0, y.stamina - e.def.stamina); this.ownNoise(e.def.noise || 'melee'); }
      else if (e.k === 'throw') { const a = aimPoint(this.world, cam, [], 60), o = [p.x, cam.eye[1], p.z]; this.send('throw', { d: dirTo(o, a.p).map(v => +v.toFixed(4)) }); this.audio.own(h.item === 'grenade' ? 'pin' : 'swing_mid', .4); this.animT.use = this.t + .4; this.swung(.55); }
      else if (e.k === 'use') this.useItem(y.slot); else if (e.k === 'hammer') { const t = this.target; if (t?.kind === 'struct') { this.send('hammer', { id: t.id }); this.animT.work = this.t + .5; } else this.timber.hammer(); this.swung(.45); }
    }
  }
  targets(dt, cam) {
    const s = this.state; if ((this.findT = (this.findT || 0) - dt) <= 0) { this.findT = .08; let t = this.plan.def ? null : findTarget({ world: this.world, sync: this.sync, player: this.player, cam, loot: s.loot, corpses: s.corpses, actors: s.actors, hands: this.hands, inv: s.you.inv }); const wood = this.plan.def ? null : this.timber.target(cam); if (wood && (!t || t.kind === 'tree' || t.kind === 'car' || t.kind === 'hint' || wood.cut)) t = wood; const ev = this.plan.def ? null : this.events.target(cam); if (ev && (!t || ['tree', 'car', 'hint', 'loot', 'door'].includes(t.kind))) t = ev; if (!t || !this.target || String(t.id) !== String(this.target.id) || t.kind !== this.target.kind) { this.hold = 0; } this.target = t; }
    const t = this.target; if (!t?.verb || t.kind === 'hint' || !this.input.has('interact') || this.busy) { if (!this.input.has('interact')) { this.holdDone = false; } this.hold = 0; return; }
    if (t.repeat) { this.repT = (this.repT || 0) - dt; if (this.repT <= 0) { this.repT = t.repeat; this.interact(t); } return; } if (this.holdDone) return; this.hold += dt; if (this.hold >= (t.hold || 0)) { this.holdDone = true; this.hold = 0; this.interact(t); }
  }
  tags(cam) { const out = [], f = innerHeight / 2 / Math.tan(cam.fov * Math.PI / 360), [rx, rz] = rightOf(cam.yaw), d = cam.dir, up = lookDir(cam.yaw, cam.pitch + Math.PI / 2); for (const a of this.state.actors.values()) { if (a.x === undefined || a.npc || (a.flags & AF.NPC) || !a.name) continue; const x = a.x - cam.x, y = a.y + 2.05 - cam.y, z = a.z - cam.z, dist = Math.hypot(x, y, z); if (dist > 45) continue; const q = x * d[0] + y * d[1] + z * d[2]; if (q < .5) continue; if (this.world.raycast(cam.x, cam.y, cam.z, a.x, a.y + 1.7, a.z) < .98) continue; out.push({ name: a.rank ? `${a.name}, ${rankName(a.rank)}` : a.name, x: innerWidth / 2 + (x * rx + z * rz) / q * f, y: innerHeight / 2 - (x * up[0] + y * up[1] + z * up[2]) / q * f, a: clamp(1.4 - dist / 40, .25, 1) }); if (out.length > 11) break; } return out; }
  /** five times a second: what is out there, tension, other people's footsteps, weather */
  slow() {
    const s = this.state, p = this.player, l = { x: p.x, y: p.y + 1.6, z: p.z }, H = this.hordeSum = AudioEngine.horde(s.zeds.values(), l, s.swarm); this.hud.strip.setDead([...s.zeds.values()].filter(q => q.state >= ZS.ALERT && q.state !== ZS.DEAD).map(q => [Math.hypot(q.x - p.x, q.z - p.z), 1]));
    let ag = 0; for (const [b, a] of s.agit) { if (this.t - a.t > 20) { s.agit.delete(b); this.renderer.agitation(b, 0); continue; } const o = this.world.buildings[b], d = Math.max(0, Math.hypot(o.x + o.w / 2 - HALF - p.x, o.z + o.d / 2 - HALF - p.z) - Math.max(o.w, o.d) / 2); ag = Math.max(ag, a.level * clamp(1.05 - d / 190, 0, 1)); } this.agitNear = ag;
    s.tension = clamp(H.near / 5 * .55 + H.mid / 22 * .45 + ag * .55 + (this.t - this.shotAt < 6 ? .12 : 0) + (s.you.hp < 30 ? .15 : 0), 0, 1); let feet = 7; for (const [, q] of s.zeds) { if (q.walk < (q.speed > 4 ? 1.4 : .75)) continue; q.walk = 0; if (feet > 0 && Math.hypot(q.x - p.x, q.z - p.z) < 20 && q.state !== ZS.DEAD) { feet--; this.audio.stepAt(Math.min(3, q.speed), this.world.nodeAt(q.x, q.z, q.y), q.x, q.y, q.z, 'horde'); } }
    for (const a of s.actors.values()) { if (!(a.walk > (a.speed > 4 ? 1.4 : .8))) continue; a.walk = 0; if (Math.hypot(a.x - p.x, a.z - p.z) < 40) this.audio.stepAt(a.flags & AF.CROUCH ? 1 : a.speed, this.world.nodeAt(a.x, a.z, a.y), a.x, a.y, a.z); }
    const h = s.day * 24 + s.hour; s.rain = clamp((noise2(h / 3.4, 7, this.world.seed) - .62) / .2, 0, 1); // same sky for everyone: it depends only on the clock
    if (s.box) { const c = s.box.kind === 'corpse' ? s.corpses.get(s.box.id) : structCentre(s.structs.get(s.box.id) || { def: 'chest', x: 0, z: 0, rot: 0 }, this.world); if (!c || Math.hypot(c.x - p.x, c.z - p.z) > 4.5) this.closeAll(); }
    const npc = this.ui.talk.open ? this.ui.talk.npc : this.ui.trade.open ? this.ui.trade.npc : 0, who = npc && s.actors.get(npc); if (npc && (!who || (who.x !== undefined && Math.hypot(who.x - p.x, who.z - p.z) > 4.6))) this.closeAll();
    if (this.ui.book.open && this.ui.book.tab === 'map') this.ui.book.drawMap(); if (this.renderer && !document.hidden) { const f = this.renderer.stats().fps; if (f < 28 && this.t > 20) { if ((this.lowFps += .2) > 8 && !this.warned && this.settings.quality !== 'low') { this.warned = true; this.toast('Running slowly. A lower picture setting would help', 'bad'); } } else this.lowFps = 0; }
  }
}

const game = new Game(); window.__hush = { game, get state() { return game.state; }, get renderer() { return game.renderer; }, get net() { return game.net; }, get world() { return game.world; }, get player() { return game.player; }, get audio() { return game.audio; } };
game.boot().catch(e => { console.error('[boot]', e); game.ui.title.fail(`The game could not start: ${e.message}`); game.ui.title.waiting('Reload the page'); });
