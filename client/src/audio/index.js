// The sound of the world: positional voices with distance, occlusion and rooms; the horde bed; weather; sparse music.
// Works on a live AudioContext or, for measurement, on an OfflineAudioContext (see dev checks).
import { RECIPES, SR } from './synth.js';
import { NOISE } from '../../../shared/noise.js';
import { ITEMS } from '../../../shared/items.js';
import { NF, ZS, ZT, HALF } from '../../../shared/constants.js';

const clamp = (v, a, b) => v < a ? a : v > b ? b : v, MAX_VOICES = 30, C_SOUND = 343;
const LOOPS = { car_alarm: ['loop:car_alarm', 2.7, .5], generator: ['loop:generator', 4.6, .55], sawmill: ['loop:sawmill', 4.6, .5], radio: ['loop:radio', 9, .35], noisemaker: ['loop:noisemaker', 2.6, .5], flare: ['loop:flare', 4.8, .5], siren: ['loop:car_alarm', 2.6, .6] };
// every gun's report, plain and suppressed, straight from the arsenal. Quiet ones (bows, suppressed, rimfire) have no valley tail
const GUNS = new Set(Object.values(ITEMS).filter(d => d.kind === 'weapon').flatMap(d => [d.noise, d.noise + '_suppressed'])), quietGun = (k, r) => k.includes('suppressed') || (r ?? NOISE[k]) < 70;
/** sounds the player hears at once from prediction; the server echo of these is ignored */
export const PREDICTED = new Set(['sneak', 'walk', 'run', 'land', 'melee', 'blade', 'melee_heavy', 'clang', ...GUNS]);
const FEET = new Set(['sneak', 'walk', 'run']); // other people's steps are driven by watching them move
const LEVEL = { glass: .8, door: .4, door_bash: .8, chop: .75, tree_fall: 1, hammer: .7, loot: .35, place: .5, tin_alarm: .7, body_fall: .55, melee: .35, moan: .75, scream: 1, land: .5, blade: .28, melee_heavy: .45, clang: .65, explosion: 1.4, crate_pry: .6, herd: .9 };
const NAME = { moan: 'z_idle', scream: 'z_scream' };
const NO_CASE = new Set(['arrow', 'bolt', 'nail']); // nothing is thrown out of a bow, a crossbow or a nail gun; a revolver and a break-open keep theirs until the reload

export class AudioEngine {
  constructor({ ctx = null, volume = .8, buffers = null } = {}) {
    this.ctx = ctx; this.volume = volume; this.buf = buffers || new Map(); this.ready = !!buffers; this.voices = new Set(); this.loops = new Map(); this.beds = {};
    this.l = { x: 0, y: 1.6, z: 0, yaw: 0, pitch: 0, node: 0 }; this.world = null; this.indoor = 0; this.room = 'room'; this.timers = {}; this.tension = 0; this.lastState = new Map(); this.voiceT = new Map(); this.lunged = new Set();
    this.stats = { played: 0, dropped: 0 }; if (ctx) this._graph();
  }
  /** call from a user gesture */
  async start() {
    if (!this.ctx) { this.ctx = new AudioContext({ latencyHint: 'interactive' }); this._graph(); }
    if (this.ctx.state === 'suspended') await this.ctx.resume();
  }
  /** synthesise everything off the main thread; quick sounds first */
  load(onProgress = () => {}) {
    if (this.loading) return this.loading;
    const names = Object.keys(RECIPES), order = ['ir', ...names.filter(n => !n.startsWith('loop')), ...names.filter(n => n.startsWith('loop') && !n.includes('dread')), ...names.filter(n => n.includes('dread'))];
    const total = names.reduce((a, n) => a + RECIPES[n].length, 3); let got = 0;
    return this.loading = new Promise((res, rej) => {
      const w = new Worker(new URL('./worker.js', import.meta.url), { type: 'module' });
      w.onerror = e => { console.error('[audio] synthesis failed:', e.message); rej(new Error(e.message)); };
      w.onmessage = ({ data: d }) => {
        if (d.done) { w.terminate(); this.ready = true; res(); return; }
        const b = new AudioBuffer({ length: d.ch[0].length, numberOfChannels: d.ch.length, sampleRate: SR }); d.ch.forEach((c, i) => b.copyToChannel(c, i));
        if (!this.buf.has(d.name)) this.buf.set(d.name, []); this.buf.get(d.name)[d.variant] = b; onProgress(++got / total);
      };
      w.postMessage({ names: order });
    });
  }
  setWorld(w) { this.world = w; }
  setVolume(v) { this.volume = v; if (this.ctx) this.master.gain.setTargetAtTime(v, this.ctx.currentTime, .05); }
  _graph() {
    const c = this.ctx, G = (v, to) => { const g = c.createGain(); g.gain.value = v; if (to) g.connect(to); return g; };
    // soft clip after the limiter: whatever happens upstream, the output stays inside +-0.97
    const clip = c.createWaveShaper(), n = 2049, curve = new Float32Array(n); for (let i = 0; i < n; i++) { const x = (i / (n - 1) * 2 - 1) * 1; const a = Math.abs(x); curve[i] = Math.sign(x) * (a < .7 ? a : .7 + .27 * Math.tanh((a - .7) / .27)); } clip.curve = curve; clip.connect(c.destination);
    const lim = c.createDynamicsCompressor(); lim.threshold.value = -9; lim.knee.value = 4; lim.ratio.value = 20; lim.attack.value = .001; lim.release.value = .16; const post = G(.78, clip); lim.connect(post);
    this.master = G(this.volume, lim); this.deaf = c.createBiquadFilter(); this.deaf.type = 'lowpass'; this.deaf.frequency.value = 20000; this.deaf.connect(this.master);
    this.duck = G(1, this.deaf); this.bus = { sfx: G(1, this.deaf), horde: G(1, this.duck), amb: G(1, this.duck), music: G(.55, this.duck), ui: G(.5, this.master) };
    this.rev = {}; for (const [k, lv] of [['room', .5], ['hall', .7], ['valley', .8]]) { const v = c.createConvolver(); v.normalize = true; v.connect(G(lv, this.deaf)); this.rev[k] = { node: v, set: false }; }
  }
  _ir() { for (const k in this.rev) if (!this.rev[k].set && this.buf.get(`ir:${k}`)?.[0]) { const b = this.buf.get(`ir:${k}`)[0]; if (b.sampleRate !== this.ctx.sampleRate) this._resampleIr(k, b); else this.rev[k].node.buffer = b; this.rev[k].set = true; } }
  _resampleIr(k, b) { // convolver buffers must match the context rate
    const r = this.ctx.sampleRate, o = new AudioBuffer({ length: Math.floor(b.length * r / b.sampleRate), numberOfChannels: 2, sampleRate: r });
    for (let ch = 0; ch < 2; ch++) { const a = b.getChannelData(ch), d = o.getChannelData(ch); for (let i = 0; i < d.length; i++) { const p = i * b.sampleRate / r, j = p | 0; d[i] = a[j] + ((a[j + 1] ?? 0) - a[j]) * (p - j); } }
    this.rev[k].node.buffer = o;
  }
  /** a variant, never the one this sound played last time: repeats are what make synthesised sound read as fake */
  pick(name) { const v = this.buf.get(name); if (!v?.length) return null; const last = this.lastPick?.get(name); let i = Math.random() * v.length | 0; if (v.length > 1 && i === last) i = (i + 1 + (Math.random() * (v.length - 1) | 0)) % v.length; (this.lastPick ||= new Map()).set(name, i); return v[i] || v[0]; }
  listener(l) {
    Object.assign(this.l, l); if (!this.ctx) return; const L = this.ctx.listener, t = this.ctx.currentTime, cp = Math.cos(l.pitch), f = [Math.sin(l.yaw) * cp, Math.sin(l.pitch), Math.cos(l.yaw) * cp];
    if (L.positionX) { for (const [p, v] of [[L.positionX, l.x], [L.positionY, l.y], [L.positionZ, l.z], [L.forwardX, f[0]], [L.forwardY, f[1]], [L.forwardZ, f[2]]]) p.setTargetAtTime(v, t, .012); } else { L.setPosition(l.x, l.y, l.z); L.setOrientation(...f, 0, 1, 0); }
    if (this.world) { const w = this.world, b = w.bOf[l.node]; this.indoor = b >= 0 ? 1 : 0; if (b >= 0) this.room = w.buildings[b].type === 'hospital' || w.buildings[b].type === 'warehouse' || w.buildings[b].type === 'barn' ? 'hall' : 'room'; }
  }
  /** distance and wall model shared by one-shots and loops */
  path(x, y, z, r, node) {
    const l = this.l, d = Math.hypot(x - l.x, y - l.y, z - l.z), reach = r * 1.35 + 6; let g = clamp(1 - d / reach, 0, 1) ** 1.6 * (1 / (1 + d / 60)) ** .35, cut = 18000 * Math.exp(-d / 130) + 350, blocked = false;
    if (this.world && d > 1.2 && g > .002) {
      blocked = this.world.raycast(l.x, l.y, l.z, x, y + .3, z) < .985; const w = this.world, sb = w.bOf[node ?? w.nodeAt(x, z, y)], lb = w.bOf[l.node];
      if (blocked) { const across = sb !== lb && (sb >= 0 || lb >= 0); g *= across ? .5 : .68; cut = Math.min(cut, across ? 750 : 1500); }
    }
    return { d, g, cut, blocked };
  }
  /** one positional sound. r = radius in metres at which it is only just audible */
  play(name, { x, y, z, r = 30, gain = 1, rate = 1, node, delay = 0, bus = 'sfx', travel = true, priority = 0, sendMul = 1 } = {}) {
    const b = this.pick(name); if (!b || !this.ctx) return null;
    const p = this.path(x, y, z, r, node); const g = p.g * gain; if (g < .004) return null;
    if (this.voices.size >= MAX_VOICES) { let low = null; for (const v of this.voices) if (!low || v.w < low.w) low = v; if (low.w >= g + priority) { this.stats.dropped++; return null; } low.src.stop(); this.voices.delete(low); }
    this._ir(); const c = this.ctx, t = c.currentTime + delay + (travel && p.d > 12 ? p.d / C_SOUND : 0), src = c.createBufferSource(); src.buffer = b; src.playbackRate.value = rate * (.95 + Math.random() * .1);
    const f = c.createBiquadFilter(); f.type = 'lowpass'; f.frequency.value = p.cut; f.Q.value = .4; const v = c.createGain(); v.gain.value = g;
    const pan = c.createPanner(); pan.panningModel = p.d < 90 ? 'HRTF' : 'equalpower'; pan.rolloffFactor = 0; this._place(pan, x, y, z);
    src.connect(f).connect(v).connect(pan).connect(this.bus[bus]); this._send(v, p, sendMul);
    const V = { src, w: g + priority }; this.voices.add(V); src.onended = () => { this.voices.delete(V); pan.disconnect(); v.disconnect(); }; src.start(t); this.stats.played++; return V;
  }
  _place(pan, x, y, z) { pan.positionX.value = x; pan.positionY.value = y; pan.positionZ.value = z; }
  _send(node, p, mul = 1) { const c = this.ctx, k = this.indoor ? this.room : 'valley', s = c.createGain(); s.gain.value = (this.indoor ? .55 : clamp(p.d / 160, .05, .7)) * mul; node.connect(s).connect(this.rev[k].node); }
  /** sound at the listener: interface, own body */
  own(name, gain = 1, { bus = 'sfx', rate = 1, delay = 0, pan = 0, send = 0 } = {}) {
    const b = this.pick(name); if (!b || !this.ctx) return; this._ir(); const c = this.ctx, s = c.createBufferSource(), g = c.createGain(); s.buffer = b; s.playbackRate.value = rate * (.96 + Math.random() * .08); g.gain.value = gain;
    const q = c.createStereoPanner(); q.pan.value = pan; s.connect(g).connect(q).connect(this.bus[bus]); if (send) { const k = c.createGain(); k.gain.value = send; g.connect(k).connect(this.rev[this.indoor ? this.room : 'valley'].node); } s.start(c.currentTime + delay);
  }
  _duck(depth, release) { const g = this.duck.gain, t = this.ctx.currentTime; g.cancelScheduledValues(t); g.setTargetAtTime(depth, t, .008); g.setTargetAtTime(1, t + .12, release); }
  /** your own weapon: loud, dry, chest-heavy, then the valley or the room answers */
  shot(noise, scale = 1) {
    if (!this.ctx) return; const r = NOISE[noise] * scale, quiet = quietGun(noise, r), big = r >= 200 && !quiet;
    this.own(noise, quiet ? .5 : big ? 1.15 : 1, { send: quiet ? .12 : this.indoor ? .9 : .5 });
    if (quiet) { this._duck(.75, .2); return; }
    this.own(big ? 'tail_big' : 'tail_small', this.indoor ? .22 : big ? .62 : .45, { delay: .05, pan: Math.random() * .8 - .4 }); this._duck(big ? .22 : .35, big ? .9 : .5);
  }
  /** a server `sound` message */
  sound(m, meId) {
    if (!this.ctx) return; const mine = m.by && m.by === meId; if (mine && PREDICTED.has(m.k)) return; if (FEET.has(m.k)) return;
    const L = LOOPS[m.k]; if (L) { this.loop(`${m.k}:${Math.round(m.x)}:${Math.round(m.z)}`, L[0], m, L[1], L[2]); return; }
    const d = Math.hypot(m.x - this.l.x, m.z - this.l.z);
    if (GUNS.has(m.k)) {
      const near = clamp(1 - d / 220, .12, 1), quiet = quietGun(m.k, m.r); this.play(m.k, { ...m, gain: 1.2 * near, priority: 1 });
      if (!quiet) { this.play(m.r < 200 ? 'tail_small' : 'tail_big', { ...m, r: m.r * 1.3, gain: .55 + .5 * clamp(d / 150, 0, 1), priority: 1, delay: .04 }); if (d < 60) this._duck(.55, .4); }
      return;
    }
    if (m.k === 'explosion') { this.play('explosion', { ...m, gain: 1.5, priority: 2 }); if (d < 90) this._duck(.15, 1.6); if (d < 14) this.ring(1 - d / 14); return; }
    const name = NAME[m.k] || m.k; if (!RECIPES[name]) { console.warn('[audio] no sound for', m.k); return; }
    this.play(name, { ...m, r: Math.max(m.r, 14), gain: LEVEL[m.k] ?? .6, priority: m.k === 'scream' || m.k === 'glass' ? .5 : 0 });
  }
  ring(k) { const c = this.ctx, o = c.createOscillator(), g = c.createGain(), t = c.currentTime; o.frequency.value = 5900; g.gain.setValueAtTime(0, t); g.gain.linearRampToValueAtTime(.05 * k, t + .05); g.gain.setTargetAtTime(0, t + .4, 1.3); o.connect(g).connect(this.master); o.start(t); o.stop(t + 6); this.deaf.frequency.cancelScheduledValues(t); this.deaf.frequency.setValueAtTime(20000 - 18900 * k, t + .03); this.deaf.frequency.exponentialRampToValueAtTime(20000, t + 4.5); }
  loop(key, name, m, ttl, gain) {
    let L = this.loops.get(key); const c = this.ctx; if (L) { L.until = c.currentTime + ttl; const moved = L.m.x !== m.x || L.m.y !== m.y || L.m.z !== m.z; Object.assign(L.m, m); if (moved) this._place(L.pan, L.m.x, L.m.y, L.m.z); return; } // a moving source (the helicopter) carries its sound with it
    const b = this.pick(name); if (!b) return; const src = c.createBufferSource(); src.buffer = b; src.loop = true; const f = c.createBiquadFilter(); f.type = 'lowpass'; f.frequency.value = 400; const g = c.createGain(); g.gain.value = 0; const pan = c.createPanner(); pan.panningModel = 'HRTF'; pan.rolloffFactor = 0; this._place(pan, m.x, m.y, m.z); src.connect(f).connect(g).connect(pan).connect(this.bus.sfx); this._ir(); this._send(g, { d: 60 }, .5); src.start();
    L = { src, f, g, pan, m: { ...m }, until: c.currentTime + ttl, gain, next: 0 }; this.loops.set(key, L);
  }
  _bed(name, target, bus, tau = 1, pos = null) {
    if (!this.buf.get(name)) return; const c = this.ctx, t = c.currentTime; let B = this.beds[name];
    if (!B) { if (target < .003) return; const src = c.createBufferSource(); src.buffer = this.pick(name); src.loop = true; const f = c.createBiquadFilter(); f.type = 'lowpass'; f.frequency.value = 18000; const g = c.createGain(); g.gain.value = 0; src.connect(f).connect(g); let pan = null; if (pos) { pan = c.createPanner(); pan.panningModel = 'HRTF'; pan.rolloffFactor = 0; g.connect(pan).connect(this.bus[bus]); const wide = c.createGain(); wide.gain.value = .35; g.connect(wide).connect(this.bus[bus]); } else g.connect(this.bus[bus]); src.start(t, Math.random() * src.buffer.duration * .5); B = this.beds[name] = { src, f, g, pan, v: 0 }; }
    B.g.gain.setTargetAtTime(target, t, tau); B.v = target; if (pos) { for (const [p, v] of [[B.pan.positionX, pos.x], [B.pan.positionY, pos.y], [B.pan.positionZ, pos.z]]) p.setTargetAtTime(v, t, .25); B.f.frequency.setTargetAtTime(pos.cut, t, .3); }
  }
  /** what the dead around you add up to. zeds: iterable of {x,y,z,state}; far: optional [{x,z,awake}] cells of the awake horde beyond
   *  the server's zombie radius, which only swell the distant bed: a migrating horde is heard long before it is seen */
  static horde(zeds, l, far) {
    const h = { near: 0, mid: 0, far: 0, awake: 0, awakeNear: 0, x: 0, y: 0, z: 0, w: 0, nearest: 999 };
    for (const q of zeds) {
      const d = Math.hypot(q.x - l.x, q.y - l.y, q.z - l.z); if (q.state < ZS.ALERT || q.state === ZS.DEAD) continue; h.awake++; if (d < 60) h.awakeNear++; if (d < h.nearest) h.nearest = d;
      h.near += clamp(1 - d / 26, 0, 1); h.mid += clamp(1 - d / 80, 0, 1); h.far += clamp(1 - d / 240, 0, 1); const w = 1 / (4 + d); h.x += q.x * w; h.y += q.y * w; h.z += q.z * w; h.w += w;
    }
    if (far) for (const c of far) { const d = Math.hypot(c.x - l.x, c.z - l.z), k = clamp(1 - d / 900, 0, 1) * 0.35; if (k <= 0) continue; h.far += c.awake * k; h.distant = (h.distant || 0) + c.awake; const w = c.awake * 0.25 / (4 + d); h.x += c.x * w; h.y += l.y * w; h.z += c.z * w; h.w += w; }
    if (h.w) { h.x /= h.w; h.y /= h.w; h.z /= h.w; } return h;
  }
  /** env: {zeds: Map id->z, horde, agit, hour, rain, hp, stamina, running, dead, tension} each frame; heavy parts are throttled */
  update(dt, env) {
    if (!this.ctx || !this.buf.size) return; const now = this.ctx.currentTime, T = this.timers;
    for (const [k, L] of this.loops) { if (now > L.until) { L.g.gain.setTargetAtTime(0, now, .15); if (now > L.until + 1) { L.src.stop(); L.pan.disconnect(); this.loops.delete(k); } } else if (now > L.next) { L.next = now + .25; const p = this.path(L.m.x, L.m.y, L.m.z, L.m.r); L.g.gain.setTargetAtTime(p.g * L.gain, now, .12); L.f.frequency.setTargetAtTime(p.cut, now, .12); } }
    if (now >= (T.beds || 0)) { T.beds = now + .2; this._beds(env, now); }
    if (now >= (T.voices || 0)) { T.voices = now + .12; this._zombies(env, now); }
    const tired = env.stamina < 32 || env.panting; if (tired && !env.dead && now >= (T.breath || 0)) { T.breath = now + 1.25 + env.stamina * .012; const g = .16 + .2 * clamp(1 - env.stamina / 32, 0, 1); this.own('breath_in', g); this.own('breath_out', g, { delay: .58 }); }
    if ((env.hp < 30 || env.tension > .85) && !env.dead && now >= (T.heart || 0)) { T.heart = now + (env.hp < 30 ? .75 + env.hp * .008 : .7); this.own('heart', env.hp < 30 ? .75 : .4); }
    if (env.dead !== this.wasDead) { this.wasDead = env.dead; this.deaf.frequency.cancelScheduledValues(now); this.deaf.frequency.setTargetAtTime(env.dead ? 380 : 20000, now, env.dead ? .8 : .3); }
  }
  _beds(env, now) {
    const h = env.horde, l = this.l, inn = this.indoor, sat = (v, k) => 1 - Math.exp(-v / k);
    const pos = h.w ? { x: h.x, y: h.y + 1.4, z: h.z, cut: 15000 } : { x: l.x, y: l.y, z: l.z + 1, cut: 9000 };
    if (h.w && this.world) { const blocked = this.world.raycast(l.x, l.y, l.z, pos.x, pos.y, pos.z) < .97; if (blocked) pos.cut = inn ? 900 : 2200; }
    this._bed('loop:horde_near', .95 * sat(h.near, 5), 'horde', .35, pos); this._bed('loop:horde_mid', .8 * sat(h.mid, 14), 'horde', .6, pos); this._bed('loop:horde_far', .7 * sat(h.far, 40), 'horde', 1.2, pos);
    this._bed('loop:trample', .6 * sat(h.near + h.mid * .3, 14), 'horde', .4, pos); this._bed('loop:rumble', clamp(env.agit * .95 + .35 * sat(h.mid, 30), 0, 1.1), 'horde', .5);
    const w = this.world, city = w ? clamp(1.25 - Math.hypot(l.x + HALF - w.cityMid[0], l.z + HALF - w.cityMid[1]) / 420, 0, 1) : 0, storm = clamp(env.rain, 0, 1), alt = clamp(l.y / 60, 0, 1);
    this._bed('loop:wind', (.12 + .16 * alt + .2 * storm) * (inn ? .3 : 1), 'amb', 1.5); this._bed('loop:rain', storm * (inn ? .16 : .42), 'amb', .8); if (this.beds['loop:rain']) this.beds['loop:rain'].f.frequency.setTargetAtTime(inn ? 900 : 16000, now, .3); if (this.beds['loop:wind']) this.beds['loop:wind'].f.frequency.setTargetAtTime(inn ? 420 : 9000, now, .3);
    this._bed('loop:city', city * (inn ? .16 : .3), 'amb', 2); this._bed('loop:forest', (1 - city) * (inn ? .03 : .16), 'amb', 2);
    // birds go quiet first: that silence is the warning
    this.calm = (this.calm ?? 1) + ((env.tension > .12 || env.agit > .15 ? 0 : 1) - (this.calm ?? 1)) * (env.tension > .12 ? .3 : .006);
    const day = env.hour > 5.5 && env.hour < 20; if (!inn && now >= (this.timers.bird || 0)) { this.timers.bird = now + 1.2 + Math.random() * (city > .5 ? 14 : 5); if (day && storm < .4 && this.calm > .6) { const a = Math.random() * 6.28, d = 14 + Math.random() * 30; this.play(Math.random() < .12 ? 'crow' : 'chirp', { x: l.x + Math.sin(a) * d, y: l.y + 7, z: l.z + Math.cos(a) * d, r: 80, gain: .22, bus: 'amb' }); } }
    const t = this.tension += (env.tension - this.tension) * (env.tension > this.tension ? .05 : .012), band = (a, b, c) => clamp((t - a) / (b - a), 0, 1) * (c ? 1 - clamp((t - c) / .2, 0, 1) : 1);
    this._bed('loop:dread0', .3 * band(.1, .3, .75), 'music', 3); this._bed('loop:dread1', .5 * band(.38, .6, 1.2), 'music', 2); this._bed('loop:dread2', .62 * band(.7, .92), 'music', 1.2);
    if (now >= (this.timers.toll || 20)) { this.timers.toll = now + 24 + Math.random() * 50; const night = env.hour < 5 || env.hour > 21; if (t > .15 && t < .8 || night) this.own('toll', .3, { bus: 'music', pan: Math.random() - .5, send: .5 }); }
  }
  _zombies(env, now) {
    const l = this.l; let budget = 3; const list = [];
    for (const [id, q] of env.zeds) { const d = Math.hypot(q.x - l.x, q.z - l.z); if (d < 75) list.push([d, id, q]); } list.sort((a, b) => a[0] - b[0]);
    for (const [d, id, q] of list.slice(0, 60)) {
      if (!budget) break; const was = this.lastState.get(id); this.lastState.set(id, q.state); const v = this.voiceT.get(id) ?? now + Math.random() * 6; if (!this.voiceT.has(id)) this.voiceT.set(id, v);
      const say = (name, gain, r, next, node) => { if (this.play(name, { x: q.x, y: q.y + (q.type === ZT.CRAWLER ? .3 : 1.6), z: q.z, r, gain, rate: .88 + (id * 37 % 23) / 90, bus: 'horde', priority: gain * .2 })) budget--; this.voiceT.set(id, now + next); };
      const lunge = (q.flags & 8) !== 0, lunged = this.lunged.has(id); if (lunge !== lunged) { if (lunge) this.lunged.add(id); else this.lunged.delete(id); }
      if (lunge && !lunged && q.state !== ZS.DEAD) { say(q.type === ZT.RUNNER ? 'z_scream' : 'z_alert', 1, 30, 1.2); continue; } // it throws itself at you
      if (was !== undefined && was < ZS.ALERT && (q.state === ZS.ALERT || q.state === ZS.CHASE)) { say(q.type === ZT.RUNNER ? 'z_scream' : 'z_alert', .95, q.type === ZT.RUNNER ? 95 : 50, 2.5); continue; }
      if (was !== ZS.DEAD && q.state === ZS.DEAD) { say('z_die', .55, 26, 999); continue; }
      if (now < v || q.state === ZS.DEAD) continue;
      if (q.state === ZS.ATTACK) say('z_attack', .95, 34, .7 + Math.random() * .8); else if (q.state === ZS.CHASE) say(q.type === ZT.RUNNER && Math.random() < .5 ? 'z_scream' : Math.random() < .5 ? 'z_alert' : 'z_attack', .85, q.type === ZT.RUNNER ? 80 : 45, 1.6 + Math.random() * 3.5);
      else if (q.state === ZS.ALERT) say('z_alert', .5, 34, 3 + Math.random() * 5); else if (d < 32) say('z_idle', .5, NOISE.moan * 1.6, 5 + Math.random() * 13); else this.voiceT.set(id, now + 3);
    }
    if (this.lastState.size > 4000) for (const id of this.lastState.keys()) if (!env.zeds.has(id)) { this.lastState.delete(id); this.voiceT.delete(id); this.lunged.delete(id); }
  }
  /** surface under a node, for footsteps */
  surface(node, x, z) {
    const w = this.world; if (!w) return 'dirt'; if (w.flags[node] & NF.WATER) return 'water'; const b = w.bOf[node];
    if (b >= 0) return ['cabin', 'house', 'barn'].includes(w.buildings[b].type) ? 'wood' : 'concrete'; const s = w.surface[w.groundCell(x, z)]; return s === 1 || s === 2 ? 'asphalt' : s === 3 ? 'dirt' : s === 4 ? 'concrete' : 'grass';
  }
  step(mv, node, x, z) { const g = [0, .09, .26, .5][mv] || .2; this.own(`step_${this.surface(node, x, z)}`, g * (.9 + Math.random() * .2), { rate: (mv === 3 ? 1.04 : .96) * (.97 + Math.random() * .06), pan: (this.foot = -(this.foot || .12)), send: this.indoor ? .3 : 0 }); if (mv === 3 && (this.gearN = (this.gearN || 0) + 1) % 2 === 0) this.own('gear', .14, { pan: this.foot * .5, delay: .03 }); }
  stepAt(speed, node, x, y, z, bus = 'sfx') { const run = speed > 4; this.play(`step_${this.surface(node, x, z)}`, { x, y, z, node, r: run ? NOISE.run * 1.6 : speed > 2 ? NOISE.walk * 1.7 : 4, gain: run ? .7 : .45, travel: false, bus }); }
  /** a bullet stopped by the world at x,y,z travelling along d: the surface decides the sound; hard ones sometimes sing off */
  impact(x, y, z, d) {
    if (!this.ctx || !this.world) return; const w = this.world, n = w.nodeAt(x - (d?.[0] || 0) * .05, z - (d?.[2] || 0) * .05, y), b = w.bOf[n]; let k;
    if (b >= 0) k = ['cabin', 'house', 'barn'].includes(w.buildings[b].type) ? 'impact_wood' : 'impact_hard';
    else if (y - w.heightAt(x, z) < .25) { const s = this.surface(n, x, z); k = s === 'asphalt' || s === 'concrete' ? 'impact_hard' : s === 'water' ? 'step_water' : 'impact_dirt'; }
    else k = w.cars?.some(c => Math.abs(c.x - x) < 2.6 && Math.abs(c.z - z) < 2.6) ? 'impact_metal' : 'impact_wood'; // above open ground: a car, a tree or something built
    this.play(k, { x, y, z, node: n, r: 34, gain: k === 'impact_metal' ? .6 : .75, priority: .3 });
    if ((k === 'impact_hard' || k === 'impact_metal') && Math.random() < .22) this.play('ricochet', { x, y, z, node: n, r: 60, gain: .45, delay: .02 });
  }
  /** brass hitting the ground beside you; soft ground swallows most of it */
  shell(item, node, x, y, z) { const d = ITEMS[item]; if (!this.ctx || !d || NO_CASE.has(d.cal) || d.load === 'single' && d.id !== 'shotgun' && d.id !== 'rifle' || d.reloadStyle === 'break') return; const s = this.surface(node, x, z), soft = s === 'grass' || s === 'dirt' || s === 'water', shot = !!d.pellets; this.play(shot ? 'shell_case' : 'brass', { x: x + .4, y: y + .05, z, node, r: 9, gain: soft ? .12 : .38, travel: false, delay: shot ? .5 : .32 + Math.random() * .12, sendMul: .3 }); }
  /** your own swing: what it sounds like depends on the weight in your hands */
  swing(def) { if (!this.ctx) return; const heavy = (def?.rate || .6) >= .9 || (def?.dmg || 0) >= 55, light = !def?.dmg || (def.reach || 1.4) < 1.8; this.own(heavy ? 'swing_heavy' : light ? 'swing_light' : 'swing_mid', heavy ? .5 : light ? .32 : .42, { rate: .94 + Math.random() * .12, send: this.indoor ? .15 : 0 }); }
  use(id) { const d = ITEMS[id]; this.own(d.kind === 'drink' ? 'drink' : d.kind === 'food' ? 'eat' : 'bandage', .5); }
  silence() { for (const L of this.loops.values()) L.src.stop(); this.loops.clear(); this.lastState.clear(); this.voiceT.clear(); }
}
