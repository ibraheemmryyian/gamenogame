// First person: forearms, hands and the held item, drawn from the camera. All motion is procedural: bob with the
// footsteps, sway behind the mouse, recoil, reload, swings, throws, raising a new item, lowering it at a wall.
// Drawn at half size and half the distance: the picture is the same, but a wall in front of the lens no longer cuts it.
import * as THREE from 'three';
import { ITEMS } from '../../../shared/items.js';
import { patch, clamp, lerp } from './core.js';

const SCALE = .5, v1 = new THREE.Vector3(), v2 = new THREE.Vector3(), q1 = new THREE.Quaternion(), Y = new THREE.Vector3(0, 1, 0);
const ease = x => x * x * (3 - 2 * x), out = x => 1 - (1 - x) * (1 - x), inn = x => x * x;
/** key poses, camera space in metres: p position of the grip, r rotation (x up, y left, z roll) */
const P = (x, y, z, rx = 0, ry = 0, rz = 0) => ({ p: [x, y, z], r: [rx, ry, rz] });
const POSE = {
  long: { hip: P(.16, -.19, -.32, 0, .04, 0), run: P(.1, -.27, -.27, -.5, .75, .35) },   // rifle, shotgun
  short: { hip: P(.15, -.17, -.33, .02, .05, 0), run: P(.12, -.26, -.25, -.75, .25, .2) }, // pistol
  melee: { hip: P(.2, -.27, -.36, 1.05, .25, -.3), run: P(.18, -.3, -.3, .7, .35, -.6), wind: P(.32, -.1, -.24, 1.75, .7, -1.1), end: P(-.2, -.33, -.44, .15, -.75, .7) },
  stab: { hip: P(.17, -.24, -.33, .25, .2, -.2), run: P(.15, -.28, -.28, .05, .35, -.3), wind: P(.22, -.2, -.18, .45, .35, -.4), end: P(.03, -.15, -.62, -.05, -.05, .1) },
  fist: { hip: P(.15, -.2, -.3, .3, 0, 0), run: P(.16, -.25, -.24, .1, .2, 0), wind: P(.18, -.18, -.2, .35, .15, 0), end: P(.05, -.12, -.6, .15, -.1, 0) },
  hold: { hip: P(.14, -.2, -.3, .15, .25, 0), run: P(.13, -.26, -.24, -.2, .45, .2), wind: P(.24, -.08, -.18, 1.2, .5, -.3), end: P(.08, -.12, -.62, -.2, .1, 0) },
};
const kindOf = d => !d ? 'fist' : d.kind === 'weapon' ? (d.hands === 1 ? 'short' : 'long') : d.kind === 'melee' ? (d.reach < 1.8 ? 'stab' : 'melee') : d.build || d.kind === 'tool' ? 'melee' : 'hold';

export class ViewModel {
  constructor(R) {
    this.R = R; this.sky = { value: 1 }; this.root = new THREE.Group(); this.root.scale.setScalar(SCALE); this.root.visible = false; R.camera.add(this.root);
    this.pivot = new THREE.Group(); this.root.add(this.pivot); // the grip of the right hand
    const mat = (c, rough) => { const m = new THREE.MeshStandardMaterial({ color: c, roughness: rough, metalness: 0 }); m.userData = { uSky: this.sky }; return patch(m, { sky: 'uniform', key: 'vm' }); };
    this.mSleeve = mat(0x34362f, .95); this.mSkin = mat(0x9c7660, .7);
    const fore = new THREE.CylinderGeometry(.036, .046, 1, 10, 1, true).translate(0, .5, 0), hand = new THREE.BoxGeometry(.075, .095, .05).translate(0, .04, 0);
    const arm = () => { const g = new THREE.Group(), a = new THREE.Mesh(fore, this.mSleeve), h = new THREE.Mesh(hand, this.mSkin); g.add(a, h); for (const m of [a, h]) { m.frustumCulled = false; m.receiveShadow = true; m.renderOrder = 2; } this.root.add(g); return { g, a, h }; };
    this.armR = arm(); this.armL = arm();
    this.item = null; this.itemId = undefined; this.kind = 'fist'; this.def = null; this.tip = .3; this.top = .05;
    this.sway = [0, 0]; this.lastYaw = null; this.lastPitch = 0; this.kick = 0; this.kickV = 0; this.jolt = 0; this.joltV = 0; this.equipT = 1; this.blockS = 0; this.runS = 0; this.aimS = 0; this.lastShot = -9;
    this.poseP = new THREE.Vector3(); this.poseE = new THREE.Euler(0, 0, 0, 'YXZ'); this.muzzleL = new THREE.Vector3(); this.fistL = new THREE.Vector3();
  }
  get active() { return this.root.visible; }
  _setItem(id) {
    if (this.item) { this.pivot.remove(this.item); this.item = null; } this.itemId = id; this.def = id ? ITEMS[id] : null; this.kind = kindOf(this.def); this.equipT = 0;
    const p = id && this.R.assets.prop?.(ITEMS[id].model); if (!p || p.missing) return; const l = p.lods[0];
    const m = [].concat(l.material).map(q => { const c = q.clone(); c.userData = { uSky: this.sky }; return patch(c, { sky: 'uniform', key: 'vm' }); });
    const it = this.item = new THREE.Mesh(l.geometry, m.length > 1 ? m : m[0]); it.frustumCulled = false; it.receiveShadow = true; it.castShadow = false; it.renderOrder = 2;
    if (!l.geometry.boundingBox) l.geometry.computeBoundingBox(); const b = l.geometry.boundingBox; this.tip = b.max.z; this.top = Math.max(.02, b.max.y); this.muzzleL.set(0, this.top * .6, this.tip);
    it.rotation.y = Math.PI; // models hold the grip at the origin with the barrel or blade along +z; the camera looks down -z
    this.pivot.add(it);
  }
  /** s: what main knows this frame, or null when the camera is not in the head */
  update(dt, s) {
    if (!s) { this.root.visible = false; this.lastYaw = null; return; } this.root.visible = true; dt = Math.min(dt, .1);
    if (s.item !== this.itemId) this._setItem(s.item); this.sky.value = s.sky ?? 1; const K = POSE[this.kind], k = r => 1 - Math.exp(-dt * r);
    // sway: the hands lag behind the look
    const c = this.R.camera; if (this.lastYaw === null) { this.lastYaw = s.yaw; this.lastPitch = s.pitch; } let dy = s.yaw - this.lastYaw; dy = Math.atan2(Math.sin(dy), Math.cos(dy)); const dp = s.pitch - this.lastPitch; this.lastYaw = s.yaw; this.lastPitch = s.pitch;
    const sw = 1 - .75 * this.aimS; this.sway[0] += (clamp(dy * 1.6, -.07, .07) * sw - this.sway[0]) * k(9); this.sway[1] += (clamp(-dp * 1.6, -.06, .06) * sw - this.sway[1]) * k(9);
    this.aimS += ((s.aim > .5 && this.def?.kind === 'weapon' ? 1 : 0) - this.aimS) * k(14); this.runS += (s.run - this.runS) * k(8); this.blockS += (s.block - this.blockS) * k(10); this.equipT = Math.min(1, this.equipT + dt / .32);
    if (s.shotAt !== this.lastShot) { this.lastShot = s.shotAt; this.kickV += 1 + (this.def?.recoil || .02) * 22; } this.kickV -= (this.kick * 260 + this.kickV * 22) * dt; this.kick += this.kickV * dt;
    this.joltV -= (this.jolt * 300 + this.joltV * 20) * dt; this.jolt += this.joltV * dt;
    // the pose: hip or sights, then whatever the hands are doing on top
    const pp = this.poseP, pe = this.poseE; let [x, y, z] = K.hip.p, [rx, ry, rz] = K.hip.r;
    if (this.kind === 'long' || this.kind === 'short') { const a = ease(this.aimS), ay = -this.top - .012; x = lerp(x, 0, a); y = lerp(y, ay, a); z = lerp(z, this.kind === 'long' ? -.24 : -.3, a); rx *= 1 - a; ry *= 1 - a; }
    const R = ease(this.runS * (1 - this.aimS)); x = lerp(x, K.run.p[0], R); y = lerp(y, K.run.p[1], R); z = lerp(z, K.run.p[2], R); rx = lerp(rx, K.run.r[0], R); ry = lerp(ry, K.run.r[1], R); rz = lerp(rz, K.run.r[2], R);
    // a swing: wind up, strike through, come back. Throws and hammer blows use the same arc
    const st = (s.t - s.swingAt) / Math.max(.25, s.swingDur || .5);
    if (K.wind && st >= 0 && st < 1) {
      const A = { p: [x, y, z], r: [rx, ry, rz] }, W = K.wind, E = K.end, mixP = (a, b, f) => a.map((v, i) => lerp(v, b[i], f)); let q;
      if (st < .16) { const f = out(st / .16); q = { p: mixP(A.p, W.p, f), r: mixP(A.r, W.r, f) }; } else if (st < .34) { const f = inn((st - .16) / .18); q = { p: mixP(W.p, E.p, f), r: mixP(W.r, E.r, f) }; } else { const f = ease((st - .34) / .66); q = { p: mixP(E.p, A.p, f), r: mixP(E.r, A.r, f) }; }
      [x, y, z] = q.p; [rx, ry, rz] = q.r;
    }
    if (s.reload >= 0) { const r = Math.sin(Math.PI * clamp(s.reload, 0, 1)); y -= .1 * r; z += .04 * r; rx -= .35 * r; rz += .7 * r; ry -= .15 * r; } // magazine side up, into the light
    if (s.use > 0) { const u = Math.sin(Math.PI * clamp(s.use, 0, 1)) ** .5; x = lerp(x, .02, u); y = lerp(y, -.1, u); z = lerp(z, -.16, u); rx = lerp(rx, .9, u); } // to the mouth
    const e = 1 - this.equipT; y -= .32 * e * e; rx -= .9 * e * e; // raising what you just took out
    const b = ease(this.blockS); y -= .06 * b; z += .1 * b; rx -= .75 * b; ry += .3 * b; // a wall in front: lower it
    const bob = s.bob * (1 - .85 * this.aimS) * (1 - .4 * this.runS), ph = s.bobPh; x += Math.sin(ph) * .014 * bob + this.sway[0]; y += Math.sin(ph * 2) * .011 * bob + this.sway[1] - .004 * Math.sin(s.t * 1.3) * (1 - this.aimS); rz += Math.sin(ph) * .03 * bob;
    z += .2 * this.kick + .08 * this.jolt; rx += .5 * this.kick * (this.kind === 'short' ? 1.5 : 1) + .25 * this.jolt; y += .03 * this.kick; // recoil drives the grip back and the muzzle up
    pp.set(x, y, z); pe.set(rx, ry, rz); this.pivot.position.copy(pp); this.pivot.rotation.copy(pe);
    this.fistL.set(-.15 + this.sway[0] - Math.sin(ph) * .014 * bob, -.21 + this.sway[1] + Math.sin(ph * 2) * .011 * bob - .32 * e * e - .06 * b, -.29 + .1 * b);
    this._arms(); this.root.updateMatrixWorld(true); c.updateMatrixWorld();
  }
  /** forearms run from below the picture to the hands; the left hand goes where the item needs it */
  _arms() {
    const piv = this.pivot, R = this.armR, L = this.armL, two = this.kind === 'long' || this.kind === 'short', fist = this.kind === 'fist';
    piv.updateMatrix(); const gripR = v1.set(0, -.01, .02).applyMatrix4(piv.matrix); this._reach(R, new THREE.Vector3(.3, -.55, .12), gripR);
    if (two || fist) { const at = fist ? v2.copy(this.fistL) : (this.kind === 'long' ? v2.set(-.012, -.02, -Math.min(.32, this.tip * .55)) : v2.set(-.035, -.045, .01)).applyMatrix4(piv.matrix); this._reach(L, new THREE.Vector3(-.26, -.6, .15), at); L.g.visible = true; }
    else L.g.visible = false;
  }
  _reach(A, from, to) { const d = v2.copy(to).sub(from), len = Math.max(.05, d.length() - .05); A.g.position.copy(from); q1.setFromUnitVectors(Y, d.normalize()); A.g.quaternion.copy(q1); A.a.scale.set(1, len, 1); A.h.position.set(0, len, 0); }
  /** a confirmed hit: the hands feel it */
  hit(k = 1) { this.joltV += 5 * k; }
  /** world position of the muzzle of the item in first person */
  muzzle() { if (!this.item) return null; this.item.updateWorldMatrix(true, false); return this.muzzleL.clone().applyMatrix4(this.item.matrixWorld); }
}
