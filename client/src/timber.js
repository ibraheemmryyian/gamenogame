// Building with real logs, player side: what you are looking at, what would happen, and the feel of doing it.
// The rules are shared/timber.js, the truth is the server; this shows the truth early.
import * as THREE from 'three';
import './timber.css';
import { Timber, REACH, HP, CARRY, QL, R, PT, BLOWS, load, cutAt, openingAt, hitLoose, looseEnds, segSeg, sizeWord } from '../../shared/timber.js';
import { NOISE } from '../../shared/noise.js'; import { ZS } from '../../shared/constants.js'; import { TimberView } from './render/timber.js'; import { h, setText, show } from './ui/dom.js'; import { cap } from './ui/hud.js';

const clamp = (v, a, b) => v < a ? a : v > b ? b : v, ARM = 3, MODES = ['cut', 'door', 'window'], round = v => v.map(x => Math.round(x * 1000) / 1000);
const CUT = { cross: c => c.q === 4 && c.at === 2 ? 'Cut it in half' : `Cut off a ${sizeWord({ k: 'log', q: Math.min(c.at, c.q - c.at) })}`, split: () => 'Split it into planks', spike: c => c.loose ? 'Sharpen it into a stake' : 'Sharpen the top', door: () => 'Cut a doorway', window: () => 'Cut a window' };

export class TimberPlay {
  constructor(game, world) {
    this.game = game; this.T = new Timber(world); this.loose = new Map(); this.carry = new Map(); this.view = null; this.mode = 'lay'; this.turn = 0; this.plan = null; this.cut = null; this.cutMode = 0; this.tick = 0; this.gHold = -1; this.pending = null; this.hideTop = 0; this.last = 0; this.taught = new Set(); this.blows = new Map();
    this.key = h('b'); this.what = h('span.twhat'); this.note = h('span.tnote'); this.keys = h('div.tkeys'); this.el = h('div.tprompt', {}, this.what, this.note, this.keys); game.ui.timber?.remove(); game.ui.timber = this.el; game.hud.el.append(this.el); this.keyset = '';
  }
  attach(R) { this.view?.dispose(); this.view = new TimberView(R, this); R.timber = this.view; }
  get me() { return this.game.state.id; } get mine() { return this.carry.get(this.me) || []; }
  get busy() { return this.mine.length > 0; }
  /** share of walking speed lost to the load */
  get slow() { return load(this.mine).slow; } // the same weight the server holds you to
  fits(l) { const c = this.mine; return !c.length || (c[0].k === l.k && c.length < CARRY[l.k]); }
  say(text, tone) { this.game.toast(text, tone); } once(k, text) { if (!this.taught.has(k)) { this.taught.add(k); this.say(text); } }

  // --- what the server says
  message(t, m) {
    if (t === 'timber') { this.apply(m); return true; } if (t === 'tcutfx') { this.chop(m); return true; } return false;
  }
  apply(m) {
    const T = this.T, V = this.view, A = this.game.audio, mine = m.by && m.by === this.me; let at = null;
    if (m.full) { T.clear(); this.loose.clear(); this.carry.clear(); this.pending = null; V.anim.clear(); V.shaking.clear(); }
    const was = new Map(); for (const id of m.gone || []) { const p = T.pieces.get(id); if (!p) continue; was.set(id, p); p.mt ||= V.rest(p); T.remove(p); V.steady([id]); at = p; }
    const lost = []; for (const id of m.lgone || []) { const l = this.loose.get(id); if (l) { l.mt ||= V.restLoose(l); lost.push(l); this.loose.delete(id); } }
    for (const p of m.pieces || []) { const old = T.pieces.get(p.id); if (old) T.remove(old); T.add(p); if (old && p.k === 'door') continue; at = p;
      if (m.why === 'place') { const from = mine ? this.pending?.from : this._shoulder(m.by), s = p.up ? .52 : .4, t0 = mine && this.pending ? this.pending.t : 0; V.play_(p.id, { kind: 'lay', from: from || null, s, t: Math.min(t0, s * .8), done: q => this.landed(q) }); if (mine) { this.pending = null; this.hideTop = 0; } } }
    for (const l of m.loose || []) { const old = this.loose.get(l.id); this.loose.set(l.id, l); const f = m.fly?.[l.id]; if (f) V.play_(l.id, { kind: 'fly', from: (mine ? V.inHand() : this._shoulder(m.by)) || null, o: f.v ? f.o : null, v: f.v, s: f.s, done: q => this.thud(q) }); else if (old && m.why === 'slump') V.play_(l.id, { kind: 'fall', from: old.mt || V.restLoose(old), s: Math.sqrt(Math.max(.1, old.y - l.y) / 4.9), done: q => this.thud(q) }); else if (m.why === 'felled') V.play_(l.id, { kind: 'fall', from: V.restLoose(l).setPosition(l.x, l.y + .22, l.z), s: .2, delay: 1e9, done: q => this.thud(q, .8) }); }
    if (m.why === 'felled') V.comesDown(m.tree, m.loose.map(l => l.id));
    if (m.fall) for (const id in m.fall) { const p = was.get(+id); m.fall[id].forEach((lid, i) => { const l = this.loose.get(lid); if (l && p) { const m0 = p.k === 'door' ? null : p.mt.clone(), y = (p.a[1] + p.b[1]) / 2; V.play_(lid, { kind: 'fall', from: m0, s: Math.max(.16, Math.sqrt(2 * Math.max(.05, y - l.y) / 9.8)), delay: i * .04, done: q => this.thud(q, 1.4) }); } }); }
    else if ((m.why === 'cross' || m.why === 'split' || m.why === 'open') && (was.size || lost.length)) { const src = was.values().next().value || lost[0], c = src.mt; for (const l of m.loose || []) { const from = V.restLoose(l).clone(); from.elements[12] += (c.elements[12] - from.elements[12]) * (l.k === 'plank' ? .85 : .1); from.elements[14] += (c.elements[14] - from.elements[14]) * (l.k === 'plank' ? .85 : .1); if (was.size) from.elements[13] = c.elements[13]; else from.elements[13] += l.k === 'plank' ? .1 : .03; V.play_(l.id, { kind: 'fall', from, s: was.size ? .4 : .22, done: q => this.thud(q, .7) }); } const e = c.elements; A.play('splinter', { x: e[12], y: e[13], z: e[14], r: 40, gain: .8 }); V.chips(e[12], e[13], e[14], 26); }
    for (const id in m.carry || {}) { const c = m.carry[id]; if (c.length) this.carry.set(+id, c); else this.carry.delete(+id); if (+id === this.me) this.loaded(c); }
    for (const [id, hp] of m.hp || []) { const p = T.pieces.get(id); if (!p) continue; if (hp < p.hp) { const c = p.a.map((v, i) => (v + p.b[i]) / 2); if (Math.random() < .5) V.chips(...c, 5); if (hp / HP[p.k] < .45 && p.hp / HP[p.k] >= .45) A.play('door', { x: c[0], y: c[1], z: c[2], r: 45, gain: .9, rate: .55 }); } p.hp = hp; }
    if (m.creak) { V.creak(m.creak); for (const id of m.creak.slice(0, 5)) { const p = T.pieces.get(id); if (p) A.play('door', { x: p.a[0], y: p.a[1], z: p.a[2], r: 60, gain: 1, rate: .42 + Math.random() * .25, delay: Math.random() * .4 }); } } if (m.steady) V.steady(m.steady);
    if (m.why === 'break') for (const p of was.values()) { const c = p.a.map((v, i) => (v + p.b[i]) / 2); V.chips(...c, 40); V.dust(...c, 1.4); A.play('splinter', { x: c[0], y: c[1], z: c[2], r: 70, gain: 1 }); }
    if (mine && (m.why === 'pick' || m.why === 'take')) { A.own('vault', .3, { rate: .8 }); A.own('place', .22, { rate: 1.25 }); this.once('carry', 'On your shoulder. Look where it should go and click. R stands it up or lays it down, G puts it down'); }
    V.touch(); this.tick = 0;
  }
  _shoulder(id) { const o = this.view.R.actors.list.get(id); return o?.load?.length && o.loadAt ? this.view.carried(o, o.load.length - 1) : null; }
  loaded(c) { this.game.hands.reloadT = 0; if (!c.length) { this.plan = null; this.view.showGhost(null); } else if (c.at(-1).k === 'plank') this.mode = 'lay'; }
  landed(p) { const c = p.a.map((v, i) => (v + p.b[i]) / 2), y = Math.min(p.a[1], p.b[1]), A = this.game.audio, me = this.game.player, d = Math.hypot(c[0] - me.x, c[2] - me.z); A.play('place', { x: c[0], y: c[1], z: c[2], r: 30, gain: 1, rate: p.k === 'log' ? .74 : 1.3 }); if (p.k !== 'log' || (!p.up && !p.flat)) A.play('hammer', { x: c[0], y: c[1], z: c[2], r: 45, gain: .7, delay: .06 }); else A.play('body_fall', { x: c[0], y: c[1], z: c[2], r: 24, gain: .35, rate: .8 }); if (d < 5) me.shake = Math.min(1.4, me.shake + (p.k === 'log' ? .32 : .12)); if (p.earth) this.view.dust(p.up ? p.a[0] : c[0], p.up ? p.a[1] + .42 : y - .1, p.up ? p.a[2] : c[2], p.k === 'log' ? 1 : .4); else this.view.chips(c[0], y, c[2], 4); }
  thud(l, k = 1) { const me = this.game.player, d = Math.hypot(l.x - me.x, l.z - me.z); this.game.audio.play('body_fall', { x: l.x, y: l.y, z: l.z, r: 34 * k, gain: .75, rate: l.k === 'log' ? .7 : 1.2 }); this.game.audio.play('place', { x: l.x, y: l.y, z: l.z, r: 30 * k, gain: .7, rate: l.k === 'log' ? .66 : 1.15 }); this.view.dust(l.x, l.y - .1, l.z, k); if (d < 7) me.shake = Math.min(1.6, me.shake + (l.k === 'log' ? .4 : .1) * k * (1 - d / 8)); }
  chop(m) { const p = this.T.pieces.get(m.id) || this.loose.get(m.id), me = this.game.player, n = m.by === this.me; if (m.n < m.of) this.blows.set(m.id, { n: m.n, of: m.of, t: this.game.t }); else this.blows.delete(m.id); this.view.chips(m.x, m.y + (m.m === 'cross' ? R * .7 : 0), m.z, 10 + m.n * 5, n ? [-Math.sin(me.yaw) * .5, 0, -Math.cos(me.yaw) * .5] : null); this.game.audio.play('chop', { x: m.x, y: m.y, z: m.z, r: NOISE.chop, gain: .9, rate: m.m === 'split' ? .82 : m.m === 'spike' ? 1.25 : 1 + m.n * .04 }); if (n) me.shake += .28; if (p) this.view.touch(); }

  // --- keys. true = handled here
  action(a, v) {
    if (this.game.plan.def) return false;
    if (this.busy) switch (a) {
      case 'fire': this.put(); return true; case 'aim': case 'reload': this.flip(); return true; case 'wheel': this.turn += v * Math.PI / 12; this.tick = 0; this.game.sound('pencil'); return true;
      case 'drop': this.gHold = 0; return true; case 'hands': this.drop(); return true; case 'demolish': return true; default: return false;
    }
    if (a === 'aim' && this.cut && (this.cut.canOpen || this.cut.canSharpen)) { this.cutMode = (this.cutMode + 1) % MODES.length; this.tick = 0; this.game.sound('pencil'); return true; }
    if (a === 'demolish' && this.game.target?.kind === 'timber' && this.game.target.p) { this.game.send('ttake', { id: this.game.target.id }); return true; } return false;
  }
  flip() { if (this.mine.at(-1).k === 'plank') this.turn += Math.PI / 2; else this.mode = this.mode === 'lay' ? 'stand' : 'lay'; this.tick = 0; this.game.sound('pencil'); }
  /** drawing a weapon with a log on the shoulder: the log goes first */
  equip(i) { if (this.busy && i >= 0) this.drop(true); }
  drop(all, v) { const c = this.mine; if (!c.length) return; const p = this.game.player; this.game.send('tdrop', { ...(all ? { n: c.length } : {}), ...(v ? { v } : {}) }); p.vx *= .5; p.vz *= .5; this.game.animT.use = this.game.t + .35; this.game.audio.own('vault', .25); }
  put() {
    const g = this.plan, G = this.game; if (this.pending || G.t - this.last < .28) return; if (!g || g.why) { this.say(g?.why || 'Look where it should go', 'bad'); return; } if (!G.send('tplace', { p: g.piece })) return;
    this.last = G.t; this.pending = { t: 0, from: this.view.inHand(), piece: { ...g.piece, id: 1 }, at: G.t }; this.hideTop = g.piece.k === 'door' ? 4 : 1; G.animT.work = G.t + .45; G.audio.own('vault', .22, { rate: .9 }); this.view.showGhost(null); this.plan = null;
    const V = this.view; V.anim.set(-1, { t: 0, delay: 0, kind: 'lay', s: .5, from: this.pending.from, piece: { ...g.piece, id: -1 } }); if (g.piece.k === 'door') V.anim.delete(-1); V.dirty = true; this.turn = 0;
  }
  /** the axe came down: did it land on timber? */
  strike() { const c = this.cut; if (!c || this.enemyNear()) return false; if (!c.open) this.job = null; else if (!this.job) this.job = { ids: c.open.list.map(q => q.p.id), c: c.open.c, h: c.open.h, y0: c.open.y0, y1: c.open.y1 }; this.game.send('tcut', { id: c.id, m: c.m, at: c.at || 0 }); return true; }
  hammer() { const t = this.game.target; if (t?.kind !== 'timber' || !t.p || t.p.hp >= HP[t.p.k]) return false; this.game.send('tfix', { id: t.id }); this.game.animT.work = this.game.t + .5; return true; }
  enemyNear() { const p = this.game.player, s = Math.sin(p.yaw), c = Math.cos(p.yaw); for (const q of this.game.state.zeds.values()) { if (q.state === ZS.DEAD || Math.abs(q.y - p.y) > 1.6) continue; const x = q.x - p.x, z = q.z - p.z, d = Math.hypot(x, z); if (d < 2.4 && (d < .6 || (x * s + z * c) / d > .55)) return true; } return false; }

  // --- what am I looking at
  ray(cam) { const e = cam.eye, d = cam.dir, k = Math.hypot(cam.x - e[0], cam.y - e[1], cam.z - e[2]); return { o: [cam.x + d[0] * k, cam.y + d[1] * k, cam.z + d[2] * k], d }; } // along the crosshair, from level with the eyes
  /** timber under the crosshair within an arm's length -> an entry for the ordinary prompt, or null */
  target(cam) {
    const p = this.game.player, { o, d } = this.ray(cam), near = [...this.loose.values()].filter(l => Math.abs(l.x - p.x) < 5 && Math.abs(l.z - p.z) < 5 && !this.view.anim.has(l.id)), hit = this.T.hit(...o, ...o.map((v, i) => v + d[i] * 5)), lo = hitLoose(near, o, d, 5), eye = [p.x, p.y + 1.3, p.z]; this.cut = null;
    let q = null; if (hit && (!lo || hit.f < lo.f)) { const P = hit.p; if (segSeg(P.a, P.b, [eye[0], p.y + .7, eye[2]], [eye[0], p.y + 1.6, eye[2]]).d < ARM) q = { p: P, s: hit.s }; } else if (lo) { const [a, b] = looseEnds(lo.l); if (segSeg(a, b, [eye[0], p.y + .7, eye[2]], [eye[0], p.y + 1.6, eye[2]]).d < ARM) q = { l: lo.l, s: lo.s }; }
    if (this.busy && q && (q.p ? q.p.k !== 'door' : !this.fits(q.l))) q = null; // arms full: only a door or one more log is any use
    const J = this.job; if (J && !this.busy && this.game.hands.def?.chop && Math.hypot(J.c[0] - p.x, J.c[2] - p.z) < 3.6) { // an opening that was begun: the crosshair now looks through the hole, the next log is still meant
      const c = segSeg([J.c[0], J.y0, J.c[2]], [J.c[0], J.y1, J.c[2]], o, o.map((v, i) => v + d[i] * 6)); if (c.d < J.h + .1) { const id = J.ids.find(i => this.T.pieces.has(i)), P = this.T.pieces.get(id); if (P) q = { p: P, s: P.len / 2, job: true }; else this.job = null; } } else this.job = null;
    if (!q) { // the crosshair slides past a log at your feet: take the nearest one in front
      let b = null; for (const l of near) { const c = segSeg(...looseEnds(l), o, o.map((v, i) => v + d[i] * 4)); if (c.d < .55 && (!b || c.d < b.d) && Math.hypot(c.x[0] - p.x, c.x[2] - p.z) < 2.3) b = { d: c.d, l, s: c.s * l.q * QL }; } if (b && !this.game.hands.def?.chop && (!this.busy || this.fits(b.l))) q = b; if (!q) return null; }
    const axe = this.game.hands.def?.chop, w = q.p || q.l, name = sizeWord(w) || 'door';
    if (axe && !this.busy && !(this.enemyNear())) {
      let wall = q.p ? openingAt(this.T, q.p, q.s, 'door') : null; if (wall && wall.tall < 3 && !q.job) wall = null; const mode = wall || q.job ? MODES[this.cutMode] : 'cut'; let c = null; if (mode !== 'cut') { const open = openingAt(this.T, q.p, q.s, mode); if (open) c = { m: mode, at: 0, open }; } const sharpen = !!q.l && w.k === 'log' && !w.sp; if (sharpen && this.cutMode % 2) c = { m: 'spike', at: 0, blows: BLOWS.spike, loose: true }; c ||= cutAt(q.p ? w : { ...w, up: false }, q.s);
      if (c) { const ends = q.p ? [w.a, w.b] : looseEnds(w); this.cut = { ...c, id: w.id, k: w.k, q: w.q, ends, near: q.s > w.q * QL / 2, canOpen: !!wall || !!q.job, canSharpen: sharpen }; const b = this.blows.get(c.open ? c.open.list[0].p.id : w.id), left = c.open ? c.open.list.length * 2 - (b?.n || 0) : c.blows - (b?.n || 0); return { kind: 'timber', id: w.id, p: q.p, l: q.l, name: CUT[c.m](this.cut), verb: null, cut: true, detail: `${left} ${left === 1 ? 'blow' : 'blows'}, each carries ${NOISE.chop} m${wall ? `. Right mouse: ${['doorway', 'window', 'single cut'][this.cutMode]}` : sharpen ? `. Right mouse: ${this.cutMode % 2 ? 'cut instead' : 'sharpen into a stake'}` : ''}` }; }
    }
    if (q.l) return { kind: 'timber', id: w.id, l: w, name, verb: 'Shoulder', hold: 0, detail: w.k === 'log' ? 'Quiet work. Two at most' : 'You can carry eight' };
    const hurt = w.hp < HP[w.k] * .97 ? `${Math.max(1, Math.round(w.hp / HP[w.k] * 100))}% intact` : ''; if (w.k === 'door') return { kind: 'timber', id: w.id, p: w, name: 'door', verb: w.open ? 'Close' : 'Open', hold: 0, detail: hurt || `Carries ${NOISE.door} m` };
    const load = this.T.dependents([w.id]); let fall = 0; if (load.size) { fall = load.size; } if (this.game.hands.def?.build && hurt) return { kind: 'timber', id: w.id, p: w, name: `Peg the ${name} tight again`, verb: null, detail: `${hurt}. Each blow carries ${NOISE.hammer} m` }; return { kind: 'timber', id: w.id, p: w, name, verb: 'Take back', hold: .7, detail: [hurt, fall ? `Carries ${fall} ${fall === 1 ? 'piece' : 'pieces'}` : ''].filter(Boolean).join('. ') };
  }
  interact(t) { const G = this.game; if (t.l) { G.send('tpick', { id: t.id }); G.animT.use = G.t + .45; } else if (t.p.k === 'door') G.send('tdoor', { id: t.id }); else { G.send('ttake', { id: t.id }); G.animT.use = G.t + .5; } }

  // --- every frame
  update(dt, cam, play) {
    const G = this.game, c = this.mine, p = G.player; p.load = (p.load || 0) + ((c.length && c[0].k === 'log' ? .95 : c.length ? .5 : 0) - (p.load || 0)) * (1 - Math.exp(-dt * 5)); if (this.pending) { this.pending.t += dt; if (this.pending.t > 1.2) { this.pending = null; this.hideTop = 0; this.view.anim.delete(-1); this.view.dirty = true; } } if (this.view.anim.has(-1) && !this.pending) { this.view.anim.delete(-1); this.view.dirty = true; }
    if (this.gHold >= 0) { if (G.input.has('drop')) this.gHold += dt; else { const far = this.gHold > .28; this.gHold = -1; if (far) this.drop(false, round([cam.dir[0], cam.dir[1] + .1, cam.dir[2]])); else this.drop(false); } }
    if (!play || !c.length) { if (this.plan) { this.plan = null; this.view.showGhost(null); } this.view.showCut(play ? this.cut : null); if (!play) this.cut = null; this.prompt(null); return; }
    this.cut = null; this.view.showCut(null); if ((this.tick -= dt) <= 0 && !this.pending) {
      this.tick = .045; const top = c.at(-1), n = c.filter(q => q.k === top.k && q.q === top.q).length, { o, d } = this.ray(cam), t0 = performance.now(); const g = this.T.propose({ held: { k: top.k, q: top.q, n, sp: top.sp }, mode: top.k === 'plank' ? 'lay' : this.mode, o, d, yaw: p.yaw, turn: this.turn, feet: p }); this.cost = performance.now() - t0;
      if (g && !g.why && segSeg(g.piece.a, g.piece.b, [p.x, p.y + .8, p.z], [p.x, p.y + 1.6, p.z]).d > REACH - .15) g.why = 'Too far away'; if (g) g.sp = top.sp; this.plan = g; this.view.showGhost(g, [p.x, p.y + 1.5, p.z]);
    } this.prompt(this.plan, c);
  }
  prompt(g, c) {
    const other = this.game.target?.kind === 'timber'; show(this.el, !!g && !other); if (!g || other) return; const p = g.piece, loud = p.k !== 'log' || /Brace|rafter|climbing|ramp|Bar the|Board up|stake/.test(g.label) ? NOISE.hammer : NOISE.place; setText(this.what, g.why || g.label); this.what.classList.toggle('why', !!g.why); setText(this.note, g.why ? g.label : `Carries ${loud} m`); this.note.classList.toggle('tloud', !g.why && loud > 30);
    const top = c.at(-1), keys = [['Left mouse', p.k === 'door' ? 'Hang it' : 'Place'], ['reload', top.k === 'plank' ? 'Turn' : this.mode === 'lay' ? 'Stand it up' : 'Lay it down'], ['Wheel', 'Angle'], ['drop', 'Put down, hold to throw']], id = JSON.stringify(keys); if (id !== this.keyset) { this.keyset = id; this.keys.replaceChildren(...keys.map(([k, t]) => h('span', {}, cap(k), ` ${t}`))); }
  }
}
