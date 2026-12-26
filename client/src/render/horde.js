// The horde: snapshot interpolation, clip choice, LOD batches, corpses.
import * as THREE from 'three';
import { ZS, ZT } from '../../../shared/constants.js';
import { decodeZombies } from '../../../shared/protocol.js';
import { hash32 } from '../../../shared/rng.js';
import { skinMaterial, skinDepth, SkinBatch } from './skin.js';
import { angLerp, clamp } from './core.js';
import { settleClips } from './settle.js';

const SN = 4, DELAY = .12, MAXID = 65536;
/** server clock estimate from packet stamps: follows the least delayed packets */
export class Clock { constructor() { this.off = null; } sample(server, local) { const o = server - local; if (this.off === null || Math.abs(o - this.off) > 2) this.off = o; else this.off += (o > this.off ? .25 : .02) * (o - this.off); } now(local) { return this.off === null ? 0 : local + this.off; } }

export class Horde {
  constructor(world, assets, sky, ground, q) {
    this.w = world; this.sky = sky; this.ground = ground; this.q = q; this.group = new THREE.Group(); this.group.name = 'horde'; this.clock = new Clock(); const H = this.H = assets?.humans; this.ok = !!(H?.boneTex && H.variants.length);
    this.live = new Map(); this.corpses = new Map(); this.shown = 0; this.shadowed = 0; this.gen = 0; if (!this.ok) { console.warn('[render] no human assets, horde invisible'); return; }
    settleClips(H, ['z_die1', 'z_die2', 's_die']);
    const has = n => Object.prototype.hasOwnProperty.call(H.clips, n) || Reflect.ownKeys(H.clips).includes(n); this.clip = {}; const any = Object.keys(H.clips).map(k => H.clips[k])[0];
    for (const [n, alt] of Object.entries({ z_idle: ['raw_20_08'], z_idle2: ['z_idle'], z_walk1: ['raw_104_41'], z_walk2: ['z_walk1'], z_limp: ['z_walk1'], z_jog: ['z_walk1'], z_run: ['z_jog'], z_crawl: ['z_walk1'], z_attack1: ['z_idle'], z_attack2: ['z_attack1'], z_fall: ['z_idle'], z_getup: ['z_idle'], z_stagger: ['z_idle'], z_climb: ['z_idle'], z_die1: ['z_idle'], z_die2: ['z_die1'] })) { let c = has(n) ? H.clips[n] : null; for (const a of alt) if (!c) c = this.clip[a] || (has(a) ? H.clips[a] : null); this.clip[n] = c || any; }
    this.boneU = { value: H.boneTex }; let zs = H.variants.filter(v => v.kind === 'zombie'); if (!zs.length) zs = H.variants; const dep = skinDepth(this.boneU), blank = new THREE.MeshBasicMaterial();
    this.vars = zs.map(v => { const mats = [2, 1, 0].map(k => skinMaterial(v.lods[0].material, this.boneU, k)); return { t: v.lods.map(l => l.geometry.index.count / 3), scale: v.scale || 1, dist: v.lods.map((l, i) => l.dist ?? [0, 14, 40, 95][i]), b: v.lods.map((l, i) => new SkinBatch(l.geometry, mats[Math.min(2, i)], this.group, { cap: 32, order: i - 5 })), sh: new SkinBatch(v.lods[Math.min(2, v.lods.length - 1)].geometry, blank, this.group, { cap: 32, shadowOnly: true, depth: dep }), shFar: new SkinBatch(v.lods.at(-1).geometry, blank, this.group, { cap: 32, shadowOnly: true, depth: dep }) }; });
  }
  _new(id) { const h = hash32(id, 4242), n = this.vars?.length || 1; return { id, h, v: h % n, seed: (h >>> 8 & 1023) / 1023, sc: .95 + (h >>> 18 & 63) / 63 * .11, t: new Float64Array(SN), p: new Float32Array(SN * 4), n: 0, st: 0, ty: 0, sp: 0, fl: 0, x: 0, y: 0, z: 0, yaw: 0, c: null, f: (h & 255), c0: 0, r0: 0, r1: 0, rt: 0, rp: 0, bl: 0, sky: 1, skyT: 1, gen: 0, last: 0, vis: 0 }; }
  apply(buf, local) {
    const g = ++this.gen; let time = 0; const v = new DataView(buf); time = v.getFloat64(4, true); this.clock.sample(time, local);
    const r = decodeZombies(buf, (id, x, y, z, yaw, st, ty, sp, fl) => {
      let o = this.live.get(id); if (!o) { if (st === ZS.DEAD && this.corpses.has(id)) return; this.live.set(id, o = this._new(id)); }
      if (o.dead) return; y += this.ground ? this.ground.offset(x, z) : 0;
      const k = (o.n % SN); if (o.n && Math.hypot(x - o.lx, z - o.lz) > 12) o.n = 0; const i = o.n ? o.n % SN : 0; o.t[i] = time; o.p[i * 4] = x; o.p[i * 4 + 1] = y; o.p[i * 4 + 2] = z; o.p[i * 4 + 3] = yaw; o.n = o.n ? o.n + 1 : 1; o.lx = x; o.lz = z; o.gen = g; o.sp = sp; o.ty = ty; o.fl = fl; o.nst = st; o.nstT = time;
      if (o.n === 1) { o.x = x; o.y = y; o.z = z; o.yaw = yaw; o.st = st; }
      o.skyT = this.sky.at(this.w.nodeAt(x, z, y)); if (o.n === 1) o.sky = o.skyT;
    });
    if (r.full) for (const [id, o] of this.live) if (o.gen !== g && !o.dead) this.live.delete(id);
    return r;
  }
  dead(msg) {
    if (this.corpses.has(msg.id)) return; let o = this.live.get(msg.id); const y = msg.y + (this.ground ? this.ground.offset(msg.x, msg.z) : 0);
    if (!o) { o = this._new(msg.id); o.x = msg.x; o.y = y; o.z = msg.z; o.yaw = msg.yaw || 0; o.sky = this.sky.at(this.w.nodeAt(msg.x, msg.z, msg.y)); o.settled = true; } else o.tgt = [msg.x, y, msg.z];
    o.dead = true; o.st = ZS.DEAD; this.live.delete(msg.id); this.corpses.set(msg.id, o); this._setClip(o, o.h & 512 ? 'z_die1' : 'z_die2', true); if (o.settled) { o.f = o.c.frames - 1; o.bl = 0; }
  }
  _setClip(o, name, restart) { const c = this.clip[name]; if (!c || (o.c === c && !restart)) return; o.rp = o.rt < .5 ? o.r0 : o.r1; o.bl = o.c ? 1 : 0; const was = o.cn; o.c = c; o.cn = name; if (restart || !c.loop) o.f = 0; else if (was && c.loop) o.f = ((o.f / 60) % 1) * c.frames; else o.f = (o.h >>> 4) % c.frames; }
  _choose(o) {
    const h = o.h, s = o.vsp; if (o.st !== o.pst) { const ps = o.pst; o.pst = o.st; const one = { [ZS.FALL]: 'z_fall', [ZS.GETUP]: 'z_getup', [ZS.STAGGER]: 'z_stagger' }[o.st]; if (one) { this._setClip(o, one, ps !== undefined); return; } if (o.st === ZS.CLIMB) { this._setClip(o, 'z_climb', false); return; } }
    if (o.st === ZS.FALL || o.st === ZS.GETUP || o.st === ZS.STAGGER || o.st === ZS.CLIMB) return;
    if (o.st === ZS.ATTACK && o.ty !== ZT.CRAWLER) { const done = o.cn?.startsWith('z_attack') && !o.c.loop && o.f >= o.c.frames - 1; if (!o.cn?.startsWith('z_attack') || done) { o.an = (o.an || 0) + 1; this._setClip(o, (h >>> 6) + o.an & 1 ? 'z_attack1' : 'z_attack2', true); } return; }
    if (o.ty === ZT.CRAWLER) return this._setClip(o, 'z_crawl');
    const cur = o.cn, moving = s > (cur === 'z_idle' || cur === 'z_idle2' ? .28 : .14);
    if (!moving) return this._setClip(o, h & 32 ? 'z_idle' : 'z_idle2');
    if (s > (cur === 'z_run' ? 4.1 : 4.6)) return this._setClip(o, 'z_run'); if (s > (cur === 'z_jog' || cur === 'z_run' ? 1.6 : 1.8)) return this._setClip(o, 'z_jog');
    // slow gaits only at speeds their stride can cover, otherwise the feet skate or flicker
    let w = (h >>> 6) % 3; if (w === 2 && s > (cur === 'z_limp' ? 1.1 : 1)) w = 1; if (w === 1 && s > (cur === 'z_walk2' ? 1.4 : 1.28)) w = 0; this._setClip(o, ['z_walk1', 'z_walk2', 'z_limp'][w]);
  }
  _advance(o, dt) {
    const c = o.c; if (!c) return; let rate = c.fps; if (c.speed > .05 && c.loop) { rate = c.fps * o.vsp / (c.speed * o.sc * this.vars[o.v].scale); rate = Math.min(rate, c.fps * 3.2); if (o.cn === 'z_crawl' && o.vsp < .05) rate = 0; }
    o.f += rate * dt; let f; if (c.loop) { o.f %= c.frames; f = o.f; const a = Math.floor(f); o.r0 = c.row + a; o.r1 = c.row + (a + 1) % c.frames; o.rt = f - a; } else { f = Math.min(o.f, c.frames - 1); const a = Math.floor(f); o.r0 = c.row + a; o.r1 = c.row + Math.min(c.frames - 1, a + 1); o.rt = f - a; }
    if (o.bl > 0) o.bl = Math.max(0, o.bl - dt / .22);
  }
  update(dt, local, cam, frustum) {
    if (!this.ok) return; const T = this.clock.now(local) - DELAY, S = SN, sph = this._s ||= new THREE.Sphere(), shD = this.q.zShadow, ls = this.ls = clamp((this.ls ?? this.q.lodScale) * ((this.tris ?? 0) > this.q.zTris ? 1.04 : (this.tris ?? 0) < this.q.zTris * .85 ? .985 : 1), this.q.lodScale, 4); this.tris = 0; this.shown = this.shadowed = 0; const maxD = 330;
    const list = this._list ||= []; list.length = 0; (this.burning ||= []).length = 0; const draw = o => { const dx = o.x - cam.x, dy = o.y + 1 - cam.y, dz = o.z - cam.z; o.d = Math.sqrt(dx * dx + dy * dy + dz * dz); if (o.d <= maxD) list.push(o); };
    const emit = o => {
      const V = this.vars[o.v], d = o.d, sc = o.sc * V.scale;
      if (d < shD) { (d < 10 ? V.sh : V.shFar).push(o.x, o.y, o.z, o.yaw, o.r0, o.r1, o.rt, o.rp, o.bl, o.sky, o.seed, sc); this.shadowed++; }
      sph.center.set(o.x, o.y + .9, o.z); sph.radius = 1.35; if (!frustum.intersectsSphere(sph)) return;
      let l = V.b.length - 1; while (l > 0 && d * ls < V.dist[l]) l--; this.tris += V.t[l]; V.b[l].push(o.x, o.y, o.z, o.yaw, o.r0, o.r1, o.rt, o.rp, o.bl, o.sky, o.seed, sc); this.shown++;
    };
    for (const o of this.live.values()) {
      const n = Math.min(o.n, S); let a = -1, b = -1; // bracketing snapshots
      for (let k = 0; k < n; k++) { const i = (o.n - 1 - k) % S; if (o.t[i] <= T) { a = i; break; } b = i; }
      const px = o.x, pz = o.z, P = o.p; if (a < 0) a = b; if (b < 0) { // past the newest: brief capped extrapolation
        b = a; const pi = (o.n - 2) % S; if (n > 1) { const e = Math.min(.1, T - o.t[a]), k = e / Math.max(.05, o.t[a] - o.t[pi]); o.x = P[a * 4] + (P[a * 4] - P[pi * 4]) * k; o.y = P[a * 4 + 1]; o.z = P[a * 4 + 2] + (P[a * 4 + 2] - P[pi * 4 + 2]) * k; } o.yaw = angLerp(o.yaw, P[a * 4 + 3], Math.min(1, dt * 10)); }
      else { const k = a === b ? 0 : clamp((T - o.t[a]) / (o.t[b] - o.t[a]), 0, 1); o.x = P[a * 4] + (P[b * 4] - P[a * 4]) * k; o.y = P[a * 4 + 1] + (P[b * 4 + 1] - P[a * 4 + 1]) * k; o.z = P[a * 4 + 2] + (P[b * 4 + 2] - P[a * 4 + 2]) * k; o.yaw = angLerp(o.yaw, angLerp(P[a * 4 + 3], P[b * 4 + 3], k), Math.min(1, dt * 12)); }
      if (o.nst !== undefined && T >= o.nstT - .1) o.st = o.nst; if (o.st === ZS.DEAD) { this.dead({ id: o.id, x: o.x, y: o.y - (this.ground ? this.ground.offset(o.x, o.z) : 0), z: o.z, yaw: o.yaw }); continue; }
      const v = dt > 0 ? Math.hypot(o.x - px, o.z - pz) / dt : 0; o.vsp = o.vsp === undefined ? o.sp : o.vsp + (Math.min(v, 9) - o.vsp) * Math.min(1, dt * 9); o.sky += (o.skyT - o.sky) * Math.min(1, dt * 5);
      this._choose(o); this._advance(o, dt); draw(o); if (o.fl & 2 && o.d < 90) this.burning.push(o);
    }
    for (const o of this.corpses.values()) { if (o.f < o.c.frames - 1 || o.bl > 0) this._advance(o, dt); else if (!o.r1) { this._advance(o, 0); } if (o.tgt) { const k = Math.min(1, dt * 4); o.x += (o.tgt[0] - o.x) * k; o.y += (o.tgt[1] - o.y) * k; o.z += (o.tgt[2] - o.z) * k; } draw(o); }
    if (this.corpses.size > this.q.corpses) { let k = this.corpses.size - this.q.corpses; for (const pass of [40, 0]) for (const [id, o] of this.corpses) { if (k <= 0) break; if (o.d > pass) { this.corpses.delete(id); k--; } } }
    list.sort((a, b) => a.d - b.d); for (const o of list) emit(o); // nearest first: in a crowd most of what is behind never gets shaded
    for (const V of this.vars) { for (const b of V.b) b.flush(); V.sh.flush(); V.shFar.flush(); }
  }
}
