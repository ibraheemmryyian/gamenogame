// Players and NPCs: poses are composed on the CPU (locomotion below, action above, aim pitch in the
// spine) into a small dynamic bone texture that the shared skinning shader reads.
import * as THREE from 'three';
import { ANIM, AF } from '../../../shared/protocol.js';
import { ITEMS } from '../../../shared/items.js';
import { hash32 } from '../../../shared/rng.js';
import { skinMaterial, skinDepth, SkinBatch } from './skin.js';
import { useMaterial } from './props.js';
import { Clock } from './horde.js';
import { angLerp, clamp, lerp, patch } from './core.js';

const IK = Object.keys(ITEMS), ROWS = 256, DELAY = .12, UP = /spine|chest|neck|head|jaw|clav|arm|fore|hand|finger|thumb/;
// how far head and neck turn from the clip towards where the person is looking; the rest is the clip's own movement
const LOOK = { [ANIM.DEAD]: 0, [ANIM.DOWN]: 0, [ANIM.WORK]: 0, [ANIM.RELOAD]: .4, [ANIM.USE]: .5, [ANIM.SIT]: .6, [ANIM.MELEE]: .75 }, eu = new THREE.Euler();
const q1 = new THREE.Quaternion(), q2 = new THREE.Quaternion(), v1 = new THREE.Vector3(), m1 = new THREE.Matrix4(), m2 = new THREE.Matrix4();
const q3 = new THREE.Quaternion(), q4 = new THREE.Quaternion();
const HOLD_ANIMS = new Set([ANIM.IDLE, ANIM.MOVE, ANIM.SNEAK, ANIM.AIM]);
/** Carrying something in the right hand: the locomotion clips were captured empty-handed, with the hand open and the arm hanging, so
 *  the item floated by the thigh. This layer closes the fingers round the grip and bends the elbow so the item is carried in front.
 *  Bind frames are axis aligned, so a rotation about a bind-space axis applies in the bone's own frame. Character faces +z. */
export function holdPose(idx, pos, n) {
  const V = i => new THREE.Vector3(...pos[i]), need = ['armR', 'forearmR', 'handR', 'fingersR', 'fingertipsR', 'thumbR']; if (need.some(k => idx[k] === undefined)) return null;
  const out = new Array(n).fill(null), u = V(idx.forearmR).sub(V(idx.armR)).normalize(); let hinge = u.clone().cross(new THREE.Vector3(0, 0, 1)); if (hinge.lengthSq() < 1e-4) hinge.set(1, 0, 0); hinge.normalize();
  const hf = V(idx.fingersR).sub(V(idx.handR)).normalize(), th = V(idx.thumbR).sub(V(idx.handR)); th.addScaledVector(hf, -th.dot(hf)).normalize(); const palm = hf.clone().cross(th), ax = hf.clone().cross(palm).normalize();
  out[idx.forearmR] = { mul: true, q: new THREE.Quaternion().setFromAxisAngle(hinge, 1), hinge }; // scaled at run time
  out[idx.fingersR] = { q: new THREE.Quaternion().setFromAxisAngle(ax, 1.25) }; out[idx.fingertipsR] = { q: new THREE.Quaternion().setFromAxisAngle(ax, 1.1) };
  out[idx.thumbR] = { q: new THREE.Quaternion().setFromAxisAngle(hf, .3).multiply(new THREE.Quaternion().setFromAxisAngle(ax, .3)) };
  return out;
}

export class Actors {
  constructor(R) {
    this.R = R; this.w = R.world; const H = this.H = R.assets?.humans; this.list = new Map(); this.bodies = new Map(); this.mats = new Map(); this.meta = new Map(); this.clock = new Clock(); this.group = new THREE.Group(); R.scene.add(this.group); this.ok = !!(H?.boneTex && H.variants.length); this.me = null; if (!this.ok) return;
    const B = this.B = H.skeleton.bones, n = this.n = B.length; this.par = B.map(b => b.parent); this.pos = B.map(b => b.pos); this.rest = B.map(b => b.rest); this.up = B.map(b => UP.test(b.name)); this.idx = Object.fromEntries(B.map((b, i) => [b.name, i])); this.spine = ['spine', 'spine1', 'chest'].map(k => this.idx[k]).filter(i => i !== undefined);
    this.data = new Float32Array(ROWS * n * 3 * 4); const t = this.tex = new THREE.DataTexture(this.data, n * 3, ROWS, THREE.RGBAFormat, THREE.FloatType); t.minFilter = t.magFilter = THREE.NearestFilter; t.needsUpdate = true; this.boneU = { value: t }; this.free = Array.from({ length: ROWS }, (_, i) => ROWS - 1 - i); this.cache = new Map(); this.depth = skinDepth(this.boneU); this.blank = new THREE.MeshBasicMaterial();
    this.vars = H.variants.filter(v => v.kind === 'survivor'); if (!this.vars.length) this.vars = H.variants.slice(); this.batches = new Map();
    const raw = H.clips, keys = new Set(Reflect.ownKeys(raw)); this.clip = k => keys.has(k) ? raw[k] : keys.has('s_idle') ? raw.s_idle : raw[[...keys][0]];
    const id = new THREE.Matrix4(); this.grip = H.hand?.grip ? new THREE.Matrix4().fromArray(H.hand.grip) : id; this.gripM = H.hand?.gripMelee ? new THREE.Matrix4().fromArray(H.hand.gripMelee) : this.grip; this.hand = H.hand?.bone ?? this.idx.handR ?? 0; this.head = H.head?.bone ?? this.idx.head; this.hold = holdPose(this.idx, this.pos, n);
  }
  // local rotations + hips position of a baked frame, recovered from the skin matrices
  _pose(row) {
    let p = this.cache.get(row); if (p) return p; const src = this.H.boneTex.image.data, w = this.n * 12, g = []; p = { q: new Float32Array(this.n * 4), y: null };
    for (let b = 0; b < this.n; b++) { const o = row * w + b * 12; m1.set(src[o], src[o + 1], src[o + 2], 0, src[o + 4], src[o + 5], src[o + 6], 0, src[o + 8], src[o + 9], src[o + 10], 0, 0, 0, 0, 1); const q = new THREE.Quaternion().setFromRotationMatrix(m1); g.push(q); const l = this.par[b] < 0 ? q : q1.copy(g[this.par[b]]).invert().multiply(q); p.q[b * 4] = l.x; p.q[b * 4 + 1] = l.y; p.q[b * 4 + 2] = l.z; p.q[b * 4 + 3] = l.w; if (b === 0) { const [x, y, z] = this.pos[0]; p.y = [src[o] * x + src[o + 1] * y + src[o + 2] * z + src[o + 3], src[o + 4] * x + src[o + 5] * y + src[o + 6] * z + src[o + 7], src[o + 8] * x + src[o + 9] * y + src[o + 10] * z + src[o + 11]]; } }
    if (this.cache.size > 3000) this.cache.clear(); this.cache.set(row, p); return p;
  }
  set(A) { this.meta.set(A.id, A); const o = this.list.get(A.id); if (o) { o.meta = A; o.v = this._variant(A); if (o.tag) { this.group.remove(o.tag); o.tag = null; } } }
  remove(id) { this.meta.delete(id); const o = this.list.get(id); if (o) { this._drop(o); this.list.delete(id); } }
  _drop(o) { if (o.row !== undefined) this.free.push(o.row); if (o.item) this.group.remove(o.item); if (o.tag) this.group.remove(o.tag); }
  _variant(A) { const l = A?.look || {}, s = this.vars.filter(v => !l.body || v.sex === l.body), p = s.length ? s : this.vars; return p[Math.abs(l.outfit ?? hash32(A?.id || 0, 3)) % p.length]; }
  _new(id) { const A = this.meta.get(id) || { id }; return { id, meta: A, v: this.ok ? this._variant(A) : null, row: this.free?.pop(), snaps: [], x: 0, y: 0, z: 0, yaw: 0, pitch: 0, anim: 0, sp: 0, flags: 0, held: 0, lo: { c: null, f: 0 }, up: { c: null, f: 0 }, q: null, sky: 1, aim: 0, kick: 0, seed: (hash32(id, 9) & 1023) / 1023 }; }
  apply(list, time, local) {
    if (time !== undefined) this.clock.sample(time, local); const seen = new Set();
    for (const a of list) { seen.add(a.id); let o = this.list.get(a.id); if (!o) { this.list.set(a.id, o = this._new(a.id)); } o.snaps.push({ ...a, y: a.y + this.R.ground.offset(a.x, a.z), t: time ?? local }); if (o.snaps.length > 6) o.snaps.shift(); }
    for (const [id, o] of this.list) if (!seen.has(id) && id !== 'me') { this._drop(o); this.list.delete(id); }
  }
  fired(id) { const o = this.list.get(id); if (o) o.kick = 1; else if (this.me && (id === undefined || id === this.R.local?.id)) this.me.kick = 1; }
  /** another blow while the melee state is still held: play the swing again. No id: our own body */
  swing(id) { const o = id === undefined ? this.me : this.list.get(id); if (o) o.again = true; }
  /** blood at a point: the person standing there recoils from the blow (m.dx, m.dz = direction it travelled) */
  flinch(m) { let best = null, bd = 1.1; for (const o of this.list.values()) { const d = Math.hypot(o.x - m.x, o.z - m.z); if (d < bd && m.y > o.y - .2 && m.y < o.y + 2.2) { bd = d; best = o; } } if (best) { best.hitK = Math.min(1, (best.hitK || 0) * .5 + (m.head ? 1 : .8)); best.hitDx = m.dx || 0; best.hitDz = m.dz || 0; } }
  /** dead players and NPCs: they fall where someone stood a moment ago, otherwise they already lie there */
  setCorpse(c) {
    if (!this.ok) return false; const old = this.bodies.get(c.id); if (old) { old.meta = c; return false; } const o = this._new(c.id), y = c.y + this.R.ground.offset(c.x, c.z); Object.assign(o, { meta: c, v: this._variant(c), x: c.x, y, z: c.z, yaw: c.yaw || 0, anim: ANIM.DEAD, vsp: 0, sky: this.R._skyAt(c.x, c.y + .5, c.z) });
    let near = null; for (const a of this.list.values()) if (a.q && Math.hypot(a.x - c.x, a.z - c.z) < 2.5 && (!near || (a.meta?.name === c.name && near.meta?.name !== c.name))) near = a;
    if (near) { o.q = near.q.slice(); o.hips = near.hips.slice(); o.has = true; } else { const k = this.clip('s_die'); o.lo = { n: 's_die', c: k, f: k.frames - 1.001 }; }
    this.bodies.set(c.id, o); return true;
  }
  removeCorpse(id) { const o = this.bodies.get(id); if (o) { this._drop(o); this.bodies.delete(id); } }
  _tracks(o, dt) {
    const a = o.anim, s = o.vsp, C = this.clip, item = o.held ? ITEMS[IK[o.held - 1]] : null, crouch = o.flags & AF.CROUCH || a === ANIM.SNEAK; let lo, up = null, once = false;
    if (a === ANIM.DEAD) { lo = 's_die'; once = true; } else if (a === ANIM.DOWN) lo = 's_downed'; else if (a === ANIM.SIT) lo = 's_sit'; else if (a === ANIM.WORK && s < .3) lo = 's_work'; else if (s > .25) lo = crouch ? 's_sneak' : s > (o.lo.n === 's_run' ? 2.3 : 2.6) ? 's_run' : 's_walk'; else lo = crouch ? 's_crouch_idle' : 's_idle';
    const gun = item?.kind === 'weapon', aim = a === ANIM.AIM || a === ANIM.FIRE || !!(o.flags & AF.AIMING); let ready = 0;
    if (a !== ANIM.DEAD && a !== ANIM.DOWN) { if (a === ANIM.MELEE) up = 's_melee'; else if (a === ANIM.RELOAD) up = 's_reload'; else if (a === ANIM.USE) up = 's_use'; else if (gun && (aim || (item.hands === 2 && a !== ANIM.SIT && a !== ANIM.WORK))) { up = item.hands === 1 ? 's_aim_pistol' : 's_aim_idle'; ready = aim ? 0 : 1; } }
    const run = (t, name, dist) => { const c = C(name); if (t.n !== name) { t.fade = 1; t.pq = t.q ? t.q.slice() : null; if (!(t.c?.loop && c.loop && t.c.speed && c.speed)) t.f = 0; else t.f = t.f / t.c.frames * c.frames; t.n = name; t.c = c; } let r = c.fps; if (dist && c.speed > .05) r = c.fps * o.vsp * (o.back ? -1 : 1) / (c.speed * (o.v.scale || 1)); t.f += r * dt; t.f = c.loop ? ((t.f % c.frames) + c.frames) % c.frames : Math.min(t.f, c.frames - 1.001); };
    run(o.lo, lo, true); if (up) { if (a === ANIM.MELEE && (o.lastA !== a || o.again)) { o.up.f = 0; o.again = false; } run(o.up, up, false); if (a === ANIM.MELEE && o.up.f >= o.up.c.frames - 1.1 && !o.up.c.loop) { /* hold until the state changes */ } } else o.up.n = null;
    o.lastA = a; o.upW = lerp(o.upW ?? 0, up ? 1 : 0, Math.min(1, dt * 9)); o.holdW = lerp(o.holdW ?? 0, item && !up && HOLD_ANIMS.has(a) && !crouch ? 1 : item && !up && crouch ? .6 : 0, Math.min(1, dt * 8)); o.flex = s > 3 ? .3 : .55; o.ready = lerp(o.ready ?? 0, ready, Math.min(1, dt * 9)); const full = a === ANIM.DEAD || a === ANIM.DOWN; o.pitchW = lerp(o.pitchW ?? 0, full ? 0 : aim ? 1 : .35, Math.min(1, dt * 9)); o.look = lerp(o.look ?? 0, LOOK[a] ?? .88, Math.min(1, dt * 9)); o.lookP = lerp(o.lookP ?? 0, clamp(o.pitch || 0, -1, 1) * (aim ? 1 : .7), Math.min(1, dt * 12));
  }
  _compose(o, dt) {
    const n = this.n, Q = o.q ||= new Float32Array(n * 4), first = !o.has; o.has = true; const S = (t) => { const c = t.c, f = Math.floor(t.f), g = c.loop ? (f + 1) % c.frames : Math.min(c.frames - 1, f + 1); return [this._pose(c.row + f), this._pose(c.row + g), t.f - f]; };
    const [a, b, k] = S(o.lo), U = o.upW > .01 && o.up.c ? S(o.up) : null, sm = first ? 1 : 1 - Math.exp(-dt * 16), hips = o.hips ||= a.y.slice(); for (let i = 0; i < 3; i++) hips[i] += (lerp(a.y[i], b.y[i], k) - hips[i]) * sm;
    // legs point where the body travels, up to about 70 degrees off; the chest turns back to where the person looks.
    // Walking backwards the legs face the other way and the clip runs in reverse (o.back), so a back-diagonal is twisted too.
    const free = o.anim !== ANIM.DEAD && o.anim !== ANIM.DOWN && o.anim !== ANIM.SIT && o.anim !== ANIM.WORK; let tw = 0;
    if (free && o.vsp > .3 && o.mvYaw !== undefined) { let r = o.mvYaw - o.yaw + (o.back ? Math.PI : 0); r = Math.atan2(Math.sin(r), Math.cos(r)); tw = clamp(r, -1.22, 1.22); }
    o.twist = first ? tw : lerp(o.twist ?? 0, tw, 1 - Math.exp(-dt * 9)); const hk = o.hitK || 0, fy = Math.sin(o.yaw), fz = Math.cos(o.yaw), along = hk ? (o.hitDx || 0) * fy + (o.hitDz || 0) * fz : 0, side = hk ? (o.hitDx || 0) * fz - (o.hitDz || 0) * fy : 0;
    const twR = this._twR ||= new THREE.Quaternion(), twS = this._twS ||= new THREE.Quaternion(); twR.setFromAxisAngle(v1.set(0, 1, 0), o.twist); twS.setFromAxisAngle(v1.set(0, 1, 0), (-o.twist + side * .35 * hk) / Math.max(1, this.spine.length));
    const pitch = clamp(o.pitch, -1.25, 1.25) * o.pitchW - (o.ready || 0) * .42 * o.upW - along * .32 * hk, G = this._g ||= Array.from({ length: n }, () => new THREE.Quaternion()), P = this._p ||= Array.from({ length: n }, () => new THREE.Vector3());
    for (let i = 0; i < n; i++) {
      const j = i * 4; q1.fromArray(a.q, j).slerp(q2.fromArray(b.q, j), k); if (U && this.up[i]) { const uq = this._uq ||= new THREE.Quaternion(); uq.fromArray(U[0].q, j).slerp(q2.fromArray(U[1].q, j), U[2]); q1.slerp(uq, o.upW); }
      q2.fromArray(Q, j); if (first || q2.lengthSq() < .5) q2.copy(q1); else q2.slerp(q1, this.up[i] && o.anim === ANIM.MELEE ? Math.min(1, sm * 2) : sm); q2.toArray(Q, j);
      let lq = q2; const hd = this.hold?.[i], hw = (o.holdW || 0) * (1 - o.upW); if (hd && hw > .01) { lq = q3.copy(q2); if (hd.mul) lq.multiply(q4.setFromAxisAngle(hd.hinge, (o.flex || .55) * hw)); else lq.slerp(hd.q, hw); }
      const p = this.par[i]; if (p < 0) { G[i].copy(lq).premultiply(twR); P[i].set(hips[0], hips[1], hips[2]); } else { G[i].copy(G[p]); if (this.spine.includes(i)) { const ax = this._ax ||= new THREE.Quaternion(); ax.setFromAxisAngle(v1.set(1, 0, 0), -(pitch + (o.kick || 0) * .05) / this.spine.length); G[i].premultiply(twS).premultiply(ax); } P[i].set(...this.rest[i]).applyQuaternion(G[p]).add(P[p]); G[i].multiply(lq); if (o.look > .01 && (i === this.head || i === this.idx.neck)) G[i].slerp(q1.setFromEuler(eu.set(-o.lookP, 0, 0)), i === this.head ? o.look : o.look * .5); }
    }
    // the premultiplied pitch turned the spine bone in model space; children inherit it through G
    this.R.timber?.pose(o, G, P, this); // logs on the shoulder
    const w = n * 12, off = o.row * w, D = this.data; for (let i = 0; i < n; i++) { m1.makeRotationFromQuaternion(G[i]); const e = m1.elements, [x, y, z] = this.pos[i], at = off + i * 12, hide = o.hideHead && (i === this.head || i === this.idx.jaw || i === this.idx.neck) ? .001 : 1; for (let r = 0; r < 3; r++) { const A = e[r] * hide, B = e[4 + r] * hide, C = e[8 + r] * hide, T = r === 0 ? P[i].x : r === 1 ? P[i].y : P[i].z; D[at + r * 4] = A; D[at + r * 4 + 1] = B; D[at + r * 4 + 2] = C; D[at + r * 4 + 3] = T - (A * x + B * y + C * z); } }
    this.dirty = true; const h = o.headP ||= new THREE.Vector3(); const s = o.v.scale || 1; h.copy(P[this.head]).applyQuaternion(q1.identity()); v1.set(0, .09, .1).applyQuaternion(G[this.head]); h.add(v1).multiplyScalar(s); const c = Math.cos(o.yaw), sn = Math.sin(o.yaw); h.set(o.x + h.x * c + h.z * sn, o.y + h.y, o.z - h.x * sn + h.z * c);
    m1.makeRotationFromQuaternion(G[this.hand]); m1.setPosition(P[this.hand]); m2.makeTranslation(-this.pos[this.hand][0], -this.pos[this.hand][1], -this.pos[this.hand][2]); (o.handM ||= new THREE.Matrix4()).multiplyMatrices(m1, m2);
  }
  _held(o) {
    const id = o.held ? IK[o.held - 1] : null; if (o.itemId !== id) { if (o.item) this.group.remove(o.item); o.item = null; o.itemId = id; if (id) { const p = this.R.assets.prop(ITEMS[id].model); if (p && !p.missing) { const l = p.lods[0], u = o.skyU ||= { value: 1 }; const mat = [].concat(l.material).map(m => { const c = m.clone(); c.userData = { uSky: u }; return patch(c, { sky: 'uniform', key: 'held' }); }); const m = o.item = new THREE.Mesh(l.geometry, mat.length > 1 ? mat : mat[0]); m.castShadow = m.receiveShadow = true; m.matrixAutoUpdate = false; m.frustumCulled = false; if (!l.geometry.boundingBox) l.geometry.computeBoundingBox(); o.tip = l.geometry.boundingBox.max.z; o.tipY = (l.geometry.boundingBox.max.y) * .75; this.group.add(m); } } }
    if (!o.item) return; o.item.visible = !o.hidden; if (o.skyU) o.skyU.value = o.sky; const s = o.v.scale || 1, c = Math.cos(o.yaw) * s, sn = Math.sin(o.yaw) * s; o.item.matrix.set(c, 0, sn, o.x, 0, s, 0, o.y, -sn, 0, c, o.z, 0, 0, 0, 1).multiply(o.handM).multiply(ITEMS[id].kind === 'melee' || ITEMS[id].kind === 'tool' ? this.gripM : this.grip); o.item.matrixWorldNeedsUpdate = true;
  }
  _batch(v, l) { const k = v.id + l; let b = this.batches.get(k); if (!b) { const L = v.lods[Math.min(l, v.lods.length - 1)], zed = v.kind === 'zombie'; const mk = v.id + (l ? 0 : 1); let mat = this.mats.get(mk); if (!mat) this.mats.set(mk, mat = skinMaterial(v.lods[0].material, this.boneU, l ? 0 : 1, { zombie: zed })); b = new SkinBatch(L.geometry, mat, this.group, { cap: 4 }); this.batches.set(k, b); } return b; }
  _shadow(v) { const k = v.id + 's'; let b = this.batches.get(k); if (!b) { b = new SkinBatch(v.lods[Math.min(1, v.lods.length - 1)].geometry, this.blank, this.group, { cap: 4, shadowOnly: true, depth: this.depth }); this.batches.set(k, b); } return b; }
  _tag(o, d) {
    const name = o.meta?.name, show = name && (o.meta.npc || o.flags & AF.NPC) && d < 9 && o.anim !== ANIM.DEAD; if (!show) { if (o.tag) o.tag.visible = false; return; }
    if (!o.tag) { const c = document.createElement('canvas'); c.width = 512; c.height = 64; const x = c.getContext('2d'); x.font = '600 34px "Archivo Narrow", "Arial Narrow", sans-serif'; x.textAlign = 'center'; x.textBaseline = 'middle'; x.shadowColor = '#000'; x.shadowBlur = 8; x.fillStyle = '#d9d6cc'; x.fillText(String(name).slice(0, 28), 256, 32); const t = new THREE.CanvasTexture(c); t.colorSpace = THREE.SRGBColorSpace; o.tag = new THREE.Sprite(new THREE.SpriteMaterial({ map: t, transparent: true, depthWrite: false, fog: false })); o.tag.scale.set(1.28, .16, 1); o.tag.renderOrder = 9; this.group.add(o.tag); }
    o.tag.visible = true; o.tag.material.opacity = clamp((9 - d) / 3, 0, .85); const ex = 1 / Math.max(.4, this.R.exposure); o.tag.material.color.setScalar(ex * .8); o.tag.position.set(o.x, o.headP.y + .36, o.z);
  }
  update(dt, local, cam, frustum) {
    if (!this.ok) return; const T = this.clock.now(local) - DELAY, p = this.R.local;
    if (p) { let o = this.me; if (!o) { o = this.me = this._new(p.id ?? 'me'); } if (p.look || p.name) { if (o.meta !== p) { o.meta = { look: p.look }; o.v = this._variant({ id: 1, look: p.look }); } } const off = this.R.ground.offset(p.x, p.z); o.vsp = p.speed ?? 0; const mv = Math.hypot(p.x - (o.x || p.x), p.z - (o.z || p.z)); if (mv > .001 && mv < 1) { o.back = ((p.x - o.x) * Math.sin(p.yaw) + (p.z - o.z) * Math.cos(p.yaw)) < -.3 * mv; o.mvYaw = Math.atan2(p.x - o.x, p.z - o.z); } o.x = p.x; o.off = o.off === undefined ? off : lerp(o.off, off, Math.min(1, dt * 14)); o.y = this.R._py ?? p.y + o.off; o.z = p.z; o.yaw = p.yaw; o.pitch = p.pitch || 0; o.anim = p.anim ?? 0; o.held = typeof p.held === 'string' ? IK.indexOf(p.held) + 1 : p.held || 0; o.flags = p.crouch ? AF.CROUCH : 0; o.hideHead = !!p.firstPerson; if (p.firstPerson && (o.anim === ANIM.AIM || o.anim === ANIM.FIRE)) { o.y += .1; o.x += Math.sin(p.yaw) * .04; o.z += Math.cos(p.yaw) * .04; } o.hidden = false; }
    const all = [...this.list.values()].filter(o => !(p && p.id !== undefined && o.id === p.id)); if (p && this.me) all.push(this.me);
    for (const o of all) {
      if (o.row === undefined) continue;
      if (o !== this.me) { const s = o.snaps; let a = s[0], b = s[s.length - 1]; for (let i = 0; i < s.length; i++) if (s[i].t <= T) { a = s[i]; b = s[Math.min(s.length - 1, i + 1)]; } const k = b.t > a.t ? clamp((T - a.t) / (b.t - a.t), 0, 1) : 1; o.x = lerp(a.x, b.x, k); o.y = lerp(a.y, b.y, k); o.z = lerp(a.z, b.z, k); o.yaw = angLerp(a.yaw, b.yaw, k); o.pitch = lerp(a.pitch, b.pitch, k); o.anim = a.anim; o.flags = a.flags; o.held = a.held; o.vsp = lerp(o.vsp ?? a.speed, a.speed, Math.min(1, dt * 10)); if (b !== a) { const dx = b.x - a.x, dz = b.z - a.z, l = Math.hypot(dx, dz); o.back = l > .02 && (dx * Math.sin(o.yaw) + dz * Math.cos(o.yaw)) < -.3 * l; if (l > .02) o.mvYaw = Math.atan2(dx, dz); } }
      const d = Math.hypot(o.x - cam.x, o.y + 1 - cam.y, o.z - cam.z); o.d = d; o.kick = Math.max(0, (o.kick || 0) - dt * 7); o.hitK = Math.max(0, (o.hitK || 0) - dt * 4.5); const sk = this.R._skyAt(o.x, o.y + .5, o.z); o.sky += (sk - o.sky) * Math.min(1, dt * 6); if (d > 260) { if (o.item) o.item.visible = false; continue; }
      this._tracks(o, dt); this._compose(o, dt); this._held(o); const sc = o.v.scale || 1, l = d < 14 ? 0 : d < 40 ? 1 : 2; const squeezed = o === this.me && p.firstPerson && !!this.R.freeCam; if (squeezed && o.item) o.item.visible = false; if (!squeezed) this._batch(o.v, l).push(o.x, o.y, o.z, o.yaw, o.row, o.row, 0, o.row, 0, o.sky, o.seed, sc); if (d < 50) this._shadow(o.v).push(o.x, o.y, o.z, o.yaw, o.row, o.row, 0, o.row, 0, 1, 0, sc); if (o !== this.me) { this._tag(o, d); if (o.flags & AF.LIGHT && d < 90) { const fx = Math.sin(o.yaw), fz = Math.cos(o.yaw), cp = Math.cos(o.pitch); this.R.fx.request({ spot: 1, x: o.x + fx * .35, y: o.y + 1.4, z: o.z + fz * .35, dx: fx * cp, dy: Math.sin(o.pitch), dz: fz * cp, p: 70 }); } }
    }
    for (const o of this.bodies.values()) {
      if (o.row === undefined || (p && p.anim === ANIM.DEAD && Math.hypot(o.x - p.x, o.z - p.z) < 1.5)) continue; const d = o.d = Math.hypot(o.x - cam.x, o.y - cam.y, o.z - cam.z); if (d > 200) continue; // our own body is drawn by the local player until respawn
      if (!o.still) { const settled = o.has !== undefined && o.lo.f >= (o.lo.c?.frames ?? 1e9) - 1.01; this._tracks(o, dt); this._compose(o, dt); o.rest = settled ? (o.rest || 0) + dt : 0; o.still = o.rest > .7; }
      const sc = o.v.scale || 1; this._batch(o.v, d < 14 ? 0 : d < 40 ? 1 : 2).push(o.x, o.y, o.z, o.yaw, o.row, o.row, 0, o.row, 0, o.sky, o.seed, sc); if (d < 50) this._shadow(o.v).push(o.x, o.y, o.z, o.yaw, o.row, o.row, 0, o.row, 0, 1, 0, sc);
    }
    for (const b of this.batches.values()) b.flush(); if (this.dirty) { this.tex.needsUpdate = true; this.dirty = false; }
  }
  localEye() { return this.me?.headP || null; }
  /** world position of the muzzle for an actor id (local player by default) */
  muzzle(id) { const o = id === undefined ? this.me : this.list.get(id) || (this.R.local?.id === id ? this.me : null); if (o && o === this.me && this.R.vm?.active) { const v = this.R.vm.muzzle(); if (v) return v; } if (!o) return id === undefined ? this.R.camera.position.clone() : null; if (o.item) { return new THREE.Vector3(0, o.tipY * .5, o.tip).applyMatrix4(o.item.matrix); } return new THREE.Vector3(o.x + Math.sin(o.yaw) * .4, o.y + 1.35, o.z + Math.cos(o.yaw) * .4); }
}
