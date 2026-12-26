// Local player: predicted movement on the shared world, camera rig, weapon handling and what you are looking at.
// No DOM and no three.js here: this file is unit tested in node.
import { N, HALF, EDGE, NF, DX, DZ, SPEED, PLAYER_R, SILL_H } from '../../shared/constants.js';
import { ITEMS } from '../../shared/items.js';
import { condOf } from '../../shared/loot.js';
import { stats, reloadTime, loadedAfter } from '../../shared/weapons.js';
import { BUILDABLES, footprint } from '../../shared/buildables.js';
import { ANIM, AF } from '../../shared/protocol.js';
import { NOISE } from '../../shared/noise.js';
import { structCentre, isBuilt } from './build.js';

const clamp = (v, a, b) => v < a ? a : v > b ? b : v;
const GRAVITY = 18, JUMP_V = 5.4, VAULT_S = 0.62, EYE = 1.62, EYE_CROUCH = 1.12;
export const MV = { IDLE: 0, SNEAK: 1, WALK: 2, RUN: 3 };
export const forward = yaw => [Math.sin(yaw), Math.cos(yaw)];
export const rightOf = yaw => [-Math.cos(yaw), Math.sin(yaw)];
export const lookDir = (yaw, pitch) => [Math.sin(yaw) * Math.cos(pitch), Math.sin(pitch), Math.cos(yaw) * Math.cos(pitch)];
const BW = EDGE.WINDOW_BROKEN;

/** Like world.raycast for the camera's short legs, but glass and window frames stop it too: the view never leaves the room. */
export function cameraRay(w, node, x0, y0, z0, x1, y1, z1) {
  const dx = x1 - x0, dz = z1 - z0, dy = y1 - y0; let n = node, cx = w.cellX(n), cz = w.cellZ(n), t = 0; const X = x0 + HALF, Z = z0 + HALF;
  if (Math.floor(X) !== cx || Math.floor(Z) !== cz) return w.raycast(x0, y0, z0, x1, y1, z1);
  for (let g = 0; g < 12; g++) {
    const tx = dx > 0 ? (cx + 1 - X) / dx : dx < 0 ? (cx - X) / dx : Infinity, tz = dz > 0 ? (cz + 1 - Z) / dz : dz < 0 ? (cz - Z) / dz : Infinity; t = Math.min(tx, tz); if (t >= 1) { t = 1; break; }
    const d = tx < tz ? (dx > 0 ? 1 : 3) : dz > 0 ? 2 : 0, k = w.edge(n, d), h = y0 + dy * t - w.nodeY(n, w.worldX(n), w.worldZ(n));
    if (w.timber !== null && w.timber.owns(n, d)) { /* freeform timber is tested by its real shape in raycast */ } else if (k === EDGE.WALL || k === EDGE.WINDOW || k === EDGE.WINDOW_BROKEN || k === EDGE.DOOR || ((k === EDGE.STRUCT || k === EDGE.FENCE) && h < 3.1)) break;
    n = w.neighbor(n, d); if (n < 0) break; cx += DX[d]; cz += DZ[d];
    if (w.cellX(n) !== cx || w.cellZ(n) !== cz) { t = 1; break; }
  }
  return Math.min(t, w.raycast(x0, y0, z0, x1, y1, z1));
}

export class Player {
  constructor(sync) {
    this.sync = sync; this.world = sync.world;
    this.x = this.y = this.z = 0; this.node = 0; this.vx = this.vz = this.vy = 0; this.yaw = 0; this.pitch = 0;
    this.grounded = true; this.crouch = false; this.mv = 0; this.speed = 0; this.aim = false; this.light = false;
    this.deck = null; this.vault = null; this.tired = false;
    this.off = { x: 0, y: 0, z: 0 }; this.eye = EYE; this.stepY = 0; // render-only smoothing
    this.kick = 0; this.kickV = 0; this.shake = 0; this.shoulder = 1; this.sh = 1; this.aimT = 0; this.camDist = 2.6; this.dip = 0;
    this.view = 'third'; this.bobPh = 0; this.bobA = 0; // 'first' puts the camera in the head; bobPh advances half a turn per footstep
    this.stride = 0; this.moveYaw = 0; this.events = []; // {k:'step'|'land'|'jump'|'vault', ...} drained by main
  }
  place(x, y, z, hard = true) {
    const rx = this.x + this.off.x, ry = this.y + this.off.y, rz = this.z + this.off.z;
    this.x = x; this.y = y; this.z = z; this.node = this.world.nodeAt(x, z, y); this.vault = null; this.vy = 0;
    this.deck = this._deckAt(x, y, z);
    const d = Math.hypot(rx - x, rz - z, ry - y); // small corrections glide, big ones cut
    if (!hard && d < 4) this.off = { x: rx - x, y: ry - y, z: rz - z }; else { this.off = { x: 0, y: 0, z: 0 }; this.vx = this.vz = 0; }
    if (!this.deck) { const g = this.world.groundAt(this.node, x, z, y); if (y < g || y - g < 0.35) { this.y = g; this.grounded = true; } else this.grounded = false; } else this.grounded = true;
  }
  _deckAt(x, y, z) {
    const S = this.sync.structAtCell(Math.floor(x + HALF), Math.floor(z + HALF), (s, d) => d.deckY && isBuilt(s));
    return S && y > S.y + BUILDABLES[S.def].deckY - 1 ? S : null;
  }
  look(dx, dy, sens, invert) {
    const k = 0.0022 * sens * (1 - 0.45 * this.aimT);
    this.yaw = (this.yaw - dx * k) % (Math.PI * 2); this.pitch = clamp(this.pitch - dy * k * (invert ? -1 : 1), -1.35, 1.3);
  }
  slopeAhead(dx, dz) { // rise per metre in the direction of travel, open ground only
    if (this.world.bOf[this.node] >= 0) return this.world.ramp[this.node] ? 0.35 : 0;
    return (this.world.heightAt(this.x + dx * .8, this.z + dz * .8) - this.world.heightAt(this.x, this.z)) / .8;
  }
  /** cmd: {mx: right +1, mz: forward +1, sprint, aim, stamina 0..100, slow 0..1} */
  step(dt, cmd) {
    dt = Math.min(dt, 0.1); // after a hidden tab
    const mag = Math.hypot(cmd.mx, cmd.mz), [fx, fz] = forward(this.yaw), [rx, rz] = rightOf(this.yaw);
    if (cmd.stamina <= 2) this.tired = true; else if (cmd.stamina > 18) this.tired = false;
    this.aim = !!cmd.aim && !this.vault;
    let mv = mag < .1 ? MV.IDLE : this.crouch ? MV.SNEAK : cmd.sprint && cmd.mz > .1 && !this.aim && !this.tired ? MV.RUN : MV.WALK;
    if (mv === MV.RUN && this.crouch) this.crouch = false;
    let sp = [0, SPEED.sneak, SPEED.walk, SPEED.run][mv]; if (this.aim && mv === MV.WALK) sp *= .62;
    let tx = 0, tz = 0;
    if (mag > .1) {
      const ux = (fx * cmd.mz + rx * cmd.mx) / mag, uz = (fz * cmd.mz + rz * cmd.mx) / mag, sl = this.slopeAhead(ux, uz);
      sp *= clamp(1 / (1 + Math.max(0, sl) * 1.1), .45, 1) * (this.world.flags[this.node] & NF.WATER ? .5 : 1) * (1 - (cmd.slow || 0)) * (cmd.mz < -.1 ? .8 : 1);
      tx = ux * sp; tz = uz * sp; this.moveYaw = Math.atan2(ux, uz);
    }
    const a = 1 - Math.exp(-dt * (this.grounded ? 13 : 1.6)); this.vx += (tx - this.vx) * a; this.vz += (tz - this.vz) * a;
    const x0 = this.x, z0 = this.z, y0 = this.y;
    if (this.vault) this._vault(dt); else {
      this._walk(this.vx * dt, this.vz * dt);
      this._vertical(dt, y0);
    }
    const moved = Math.hypot(this.x - x0, this.z - z0); this.speed = dt > 0 ? moved / dt : 0;
    if (dt > 0 && !this.vault) { // sliding along a wall must not keep pushing into it
      const wx = (this.x - x0) / dt, wz = (this.z - z0) / dt; if (Math.abs(wx) < Math.abs(this.vx)) this.vx = wx; if (Math.abs(wz) < Math.abs(this.vz)) this.vz = wz;
    }
    this.mv = this.speed < .25 ? MV.IDLE : mv === MV.IDLE ? (this.crouch ? MV.SNEAK : MV.WALK) : mv;
    if (this.grounded && this.mv) {
      this.stride += moved; const len = [1, .75, .82, 1.35][this.mv]; this.bobPh += moved * Math.PI / len;
      if (this.stride > len) { this.stride = 0; this.events.push({ k: 'step', mv: this.mv }); }
    }
  }
  /** world.move, except broken windows stay shut: those need a vault */
  _walk(dx, dz) {
    if (this.deck) {
      const d = BUILDABLES[this.deck.def], q = this.deck.rot & 1 ? [d.d, d.w] : [d.w, d.d], m = PLAYER_R + .1, S = this.deck;
      this.x = clamp(this.x + dx, S.x - HALF + m, S.x - HALF + q[0] - m); this.z = clamp(this.z + dz, S.z - HALF + m, S.z - HALF + q[1] - m); this.node = this.world.groundCell(this.x, this.z); return;
    }
    const w = this.world, steps = Math.max(1, Math.ceil(Math.hypot(dx, dz) / .25));
    for (let s = 0; s < steps; s++) {
      const shut = [];
      const scan = n => { if (n < 0) return; for (let d = 0; d < 4; d++) if (w.edges[n * 4 + d] === BW) { w.edges[n * 4 + d] = EDGE.WINDOW; shut.push(n * 4 + d); } };
      const n = this.node; scan(n); for (let d = 0; d < 4; d++) scan(w.neighbor(n, d));
      w.move(this, dx / steps, dz / steps, PLAYER_R);
      for (const e of shut) w.edges[e] = BW;
    }
  }
  _vertical(dt, y0) {
    const g = this.groundY();
    if (this.grounded) {
      if (this.y - g > .6) { this.grounded = false; this.vy = 0; } // walked off something
      else { this.stepY = clamp(this.stepY + this.y - g, -.7, .7); this.y = g; return; }
    }
    this.vy = Math.max(-45, this.vy - GRAVITY * dt); this.y += this.vy * dt;
    if (this.y <= g) { const v = -this.vy; this.y = g; this.vy = 0; this.grounded = true; this.dip = clamp(v * .035, 0, .45); if (v > 2.5) this.events.push({ k: 'land', v }); }
  }
  groundY() { return this.deck ? this.deck.y + BUILDABLES[this.deck.def].deckY : this.world.groundAt(this.node, this.x, this.z, this.grounded ? this.y : this.y - .3); }
  /** Space: climb through a broken window you face, otherwise jump */
  jump() {
    if (!this.grounded || this.vault) return null;
    const wdw = this.windowAhead();
    if (wdw && wdw.kind === BW) {
      const w = this.world, d = wdw.dir;
      this.vault = { t: 0, dir: d, x: w.worldX(wdw.node), z: w.worldZ(wdw.node), from: wdw.node, y: this.y, travelled: 0 };
      this.events.push({ k: 'vault' }); return 'vault';
    }
    if (this.crouch) { this.crouch = false; return 'stand'; }
    this.vy = JUMP_V; this.grounded = false; this.events.push({ k: 'jump' }); return 'jump';
  }
  windowAhead() {
    const w = this.world, [fx, fz] = forward(this.yaw); if (this.deck) return null;
    for (let d = 0; d < 4; d++) {
      const kind = w.edge(this.node, d); if (kind !== EDGE.WINDOW && kind !== BW) continue;
      const gap = Math.abs(d & 1 ? w.worldX(this.node) + DX[d] * .5 - this.x : w.worldZ(this.node) + DZ[d] * .5 - this.z);
      if (gap < .85 && DX[d] * fx + DZ[d] * fz > .55) return { node: this.node, dir: d, kind };
    }
    return null;
  }
  _vault(dt) {
    const v = this.vault, w = this.world; v.t += dt; const k = v.t / VAULT_S;
    // line up with the opening first, then go straight through it
    const side = v.dir & 1 ? v.z - this.z : v.x - this.x, s = clamp(side, -3 * dt, 3 * dt), go = Math.abs(side) > .1 && v.travelled < .05 ? 0 : 1.75 / VAULT_S * dt;
    const mx = (v.dir & 1 ? 0 : s) + DX[v.dir] * go, mz = (v.dir & 1 ? s : 0) + DZ[v.dir] * go;
    w.move(this, mx, mz, PLAYER_R * .75); v.travelled += go;
    const g = this.groundY();
    this.y = this.node === v.from || g > v.y - .7 ? Math.max(g, v.y + Math.sin(Math.min(1, k) * Math.PI) * SILL_H * .85) : Math.max(g, Math.min(this.y, v.y + .2));
    if (v.travelled > 1.55 || k > 1.7) { this.vault = null; this.vx = this.vz = 0; this.vy = 0; this.grounded = this.y - g < .5; if (this.grounded) this.stepY += this.y - g; if (this.grounded) this.y = g; }
  }
  recoil(amount) { this.kickV += amount * 14; }
  /** smoothing and camera. zoomFov = fov of the held weapon when aimed */
  camera(dt, { fov = 70, zoom = 18, canAim = true } = {}) {
    dt = Math.min(dt, .1);
    const ease = r => 1 - Math.exp(-dt * r), o = this.off, k = Math.exp(-dt * 9); o.x *= k; o.y *= k; o.z *= k;
    this.stepY *= Math.exp(-dt * 14); this.dip *= Math.exp(-dt * 7); this.shake *= Math.exp(-dt * 4);
    this.eye += ((this.crouch ? EYE_CROUCH : EYE) - this.eye) * ease(10);
    this.aimT += ((this.aim && canAim ? 1 : 0) - this.aimT) * ease(12); this.sh += (this.shoulder - this.sh) * ease(9);
    this.kickV -= (this.kick * 150 + this.kickV * 18) * dt; this.kick += this.kickV * dt;
    const w = this.world, t = this.aimT, px = this.x + o.x, pz = this.z + o.z, py = this.y + o.y + this.stepY;
    const s = this.shake, now = performance.now() / 1000, wob = f => Math.sin(now * f) * s;
    const pitch = clamp(this.pitch + this.kick + wob(47) * .02, -1.4, 1.4), yaw = this.yaw + wob(39) * .02;
    const eyeY = py + this.eye - this.dip, [rx, rz] = rightOf(yaw), dir = lookDir(yaw, pitch);
    this.bobA += ((this.grounded && !this.vault ? clamp(this.speed / 5.5, 0, 1) : 0) - this.bobA) * ease(8);
    if (this.view === 'first') { // in the head: a little ahead of the neck so the shoulders stay out of the picture, and never into a wall
      const [fx, fz] = forward(yaw), f = Math.max(0, cameraRay(w, this.node, px, eyeY, pz, px + fx * .3, eyeY, pz + fz * .3) * .3 - .2), a = this.bobA * (1 - .8 * t);
      const by = Math.sin(this.bobPh * 2) * .028 * a, bx = Math.sin(this.bobPh) * .018 * a; this.camDist = .3;
      return { x: px + fx * f + rx * bx, y: eyeY + by, z: pz + fz * f + rz * bx, yaw, pitch, dir, fov: fov - zoom * t, firstPerson: true, view: 'first', eye: [px, eyeY, pz], body: { x: px, y: py, z: pz } };
    }
    // shoulder first, then back along the view. Both legs stop short of walls.
    const leg = (ax, ay, az, dx, dy, dz, len, pad) => { const L = len + pad, f = cameraRay(w, w.nodeAt(ax, az, ay - 1), ax, ay, az, ax + dx * L, ay + dy * L, az + dz * L); return Math.max(0, f * L - pad); };
    const side = this.sh * (.48 - .06 * t), sl = leg(px, eyeY, pz, rx * Math.sign(side || 1), 0, rz * Math.sign(side || 1), Math.abs(side), .16) * Math.sign(side || 1);
    const ax = px + rx * sl, az = pz + rz * sl, ay = eyeY + .12;
    const want = 2.7 - 1.45 * t + (this.load || 0), free = leg(ax, ay, az, -dir[0], -dir[1], -dir[2], want, .22);
    this.camDist = free < this.camDist ? free : this.camDist + (free - this.camDist) * ease(5);
    const c = this.camDist;
    return { x: ax - dir[0] * c, y: ay - dir[1] * c, z: az - dir[2] * c, yaw, pitch, dir, fov: fov - zoom * t, firstPerson: c < .65, view: 'third', eye: [px, eyeY, pz], body: { x: px, y: py, z: pz } };
  }
}

/** nearest thing on a ray among capsules [{x,y,z,h,r,...}]; returns {t, item} or null */
export function rayCapsules(o, d, max, items) {
  let best = null;
  for (const it of items) {
    const ox = it.x - o[0], oz = it.z - o[2], hd = d[0] * d[0] + d[2] * d[2]; if (hd < 1e-6) continue;
    const t = (ox * d[0] + oz * d[2]) / hd; if (t < 0 || t > max || (best && t > best.t)) continue;
    const mx = o[0] + d[0] * t - it.x, mz = o[2] + d[2] * t - it.z, y = o[1] + d[1] * t;
    if (mx * mx + mz * mz < it.r * it.r && y > it.y - .1 && y < it.y + it.h) best = { t, item: it };
  }
  return best;
}
/** Where the crosshair rests: converge the shot from the eye on whatever the camera ray meets first. */
export function aimPoint(world, cam, bodies, max = 300) {
  const o = [cam.x, cam.y, cam.z], d = cam.dir, skip = Math.hypot(cam.x - cam.eye[0], cam.y - cam.eye[1], cam.z - cam.eye[2]);
  const s = [o[0] + d[0] * skip, o[1] + d[1] * skip, o[2] + d[2] * skip]; // start level with the player, never behind
  let t = world.raycast(s[0], s[1], s[2], s[0] + d[0] * max, s[1] + d[1] * max, s[2] + d[2] * max) * max;
  const hit = rayCapsules(s, d, t, bodies); if (hit) t = hit.t; t = Math.max(t, 1);
  return { p: [s[0] + d[0] * t, s[1] + d[1] * t, s[2] + d[2] * t], t, hit: hit?.item || null };
}
export function dirTo(a, b) { const x = b[0] - a[0], y = b[1] - a[1], z = b[2] - a[2], l = Math.hypot(x, y, z) || 1; return [x / l, y / l, z / l]; }

/** Held item: rate of fire, magazine, reload and use timers. The server decides hits; this keeps the feel immediate.
 *  `st` is the gun as it is now (its rounds and attachments, shared/weapons.js) */
export class Hands {
  constructor() { this.slot = -1; this.item = null; this.meta = null; this.st = null; this.cool = 0; this.reloadT = 0; this.reloadDur = 0; this.semi = {}; this.useT = 0; this.spread = 0; this.held = false; this.pendingMag = null; }
  get def() { return this.item ? ITEMS[this.item] : null; }
  equip(slot, inv) { this.slot = slot; this.sync(inv); this.reloadT = this.useT = 0; this.cool = Math.max(this.cool, this.def?.draw ?? .28); this.pendingMag = null; }
  sync(inv) { const s = this.slot >= 0 ? inv[this.slot] : null, id = s ? s[0] : null; if (id !== this.item) { this.reloadT = this.useT = 0; } this.item = id; this.meta = s ? s[2] || null : null; this.st = stats(this.def, this.meta); }
  get auto() { return !!this.def?.auto && !this.semi[this.item]; }
  toggleMode() { if (!this.def?.auto) return null; this.semi[this.item] = !this.semi[this.item]; return this.auto ? 'Automatic' : 'Single shots'; }
  /** returns what happened this frame: {k:'shot'|'dry'|'jam'|'melee'|'throw'|'use'|'hammer'|'reload'|'reloaded'|'interrupt'}[] */
  update(dt, { fire, pressed, ammo, reserve, stamina, moving, aim, run }) {
    const out = [], d = this.def, kind = d?.kind, S = this.st; this.cool = Math.max(0, this.cool - dt);
    const rest = kind === 'weapon' ? S.spread * (aim ? S.aimMul / .6 : 2.6) + (run ? .06 : moving ? .012 : 0) : 0; this.spread += (rest - this.spread) * (1 - Math.exp(-dt * (S?.handling || 9) * 1.3));
    if (this.reloadT > 0) { this.reloadT -= dt; if (this.reloadT <= 0) { this.reloadT = 0; out.push({ k: 'reloaded' }); } }
    if (kind === 'weapon') {
      if (pressed && this.reloadT > 0 && S.load === 'single') { const n = Math.min(loadedAfter(S, this.reloadDur - this.reloadT), reserve); if (ammo + n > 0) { this.reloadT = 0; out.push({ k: 'interrupt', n }); return out; } } // a shot stops a shell-by-shell reload
      if ((pressed || (fire && this.auto)) && this.cool <= 0 && !this.reloadT && !run) {
        if (condOf(this.meta) <= 0) { if (pressed) { this.cool = .25; out.push({ k: 'jam' }); } } // the server refuses a jammed gun; say so here instead
        else if (ammo > 0) { this.cool = 60 / S.rpm; this.spread = Math.min(.16, this.spread + S.recoil * .7); out.push({ k: 'shot', def: S }); }
        else if (pressed) { this.cool = .25; out.push({ k: reserve > 0 ? 'reload' : 'dry' }); }
      }
    } else if (kind === 'throw') { if (pressed && this.cool <= 0) { this.cool = .8; out.push({ k: 'throw', def: d }); } }
    else if (kind === 'food' || kind === 'drink' || kind === 'med') {
      if (fire && this.cool <= 0) { this.useT += dt; if (this.useT >= this.useTime) { this.useT = 0; this.cool = .4; out.push({ k: 'use', def: d }); } } else this.useT = 0;
    } else if (d?.build) { if (fire && this.cool <= 0) { this.cool = .45; out.push({ k: 'hammer', def: d }); } }
    else if (fire && this.cool <= 0) {
      const m = kind === 'melee' ? d : { rate: .6, reach: 1.4, stamina: 4, noise: 'melee' };
      if (stamina > m.stamina * .5) { this.cool = m.rate; out.push({ k: 'melee', def: m }); }
    }
    return out;
  }
  get useTime() { return this.def?.use || 1.2; }
  /** start a reload. True when it started */
  reload(ammo, reserve) { const d = this.def, S = this.st; if (d?.kind !== 'weapon' || this.reloadT || reserve <= 0 || ammo >= S.mag) return false; this.reloadT = this.reloadDur = reloadTime(S, ammo, reserve); return true; }
}

/** What the player can act on, best first. Returns {kind,id,verb,name,detail,hold,point} or null. */
export function findTarget({ world, sync, player, cam, loot, corpses, actors, hands, inv }) {
  const eye = cam.eye, d = cam.dir, cand = [];
  const add = (x, y, z, reach, slack, make) => {
    const vx = x - eye[0], vy = y - eye[1], vz = z - eye[2], dist = Math.hypot(vx, vy, vz); if (Math.hypot(vx, vz) > reach || Math.abs(vy) > 2.6) return;
    // judge from the camera, that is where the crosshair is
    const cx = x - cam.x, cy = y - cam.y, cz = z - cam.z, along = cx * d[0] + cy * d[1] + cz * d[2]; if (along <= 0) return;
    const off = Math.sqrt(Math.max(0, cx * cx + cy * cy + cz * cz - along * along)); if (off > slack) return;
    cand.push({ score: off / slack + dist * .12, x, y, z, make });
  };
  const near = n => { const o = [n]; for (let q = 0; q < 4; q++) { const m = world.neighbor(n, q); if (m >= 0) o.push(m); } return o; };
  for (const n of near(player.node)) for (let q = 0; q < 4; q++) {
    const k = world.edge(n, q); if (k !== EDGE.DOOR && k !== EDGE.DOOR_OPEN && k !== EDGE.WINDOW && k !== EDGE.WINDOW_BROKEN) continue;
    if (sync.over.has(sync._key(n, q))) continue;
    const x = world.worldX(n) + DX[q] * .5, z = world.worldZ(n) + DZ[q] * .5, y = world.nodeY(n, world.worldX(n), world.worldZ(n)) + 1.15, dist = Math.hypot(x - player.x, z - player.z);
    if (k === EDGE.WINDOW) { if (dist < 1.3) add(x, y + .3, z, 1.5, .5, () => ({ kind: 'hint', name: 'Window', verb: null, detail: `Strike it to break in. The glass carries ${NOISE.glass} m` })); }
    else if (k === EDGE.WINDOW_BROKEN) { if (dist < 1.2 && player.windowAhead()?.kind === BW) add(x, y + .3, z, 1.5, .9, () => ({ kind: 'hint', name: 'Broken window', key: 'jump', verb: 'Climb through' })); }
    else add(x, y, z, 2.3, .85, () => ({ kind: 'door', id: [n, q], name: 'Door', verb: k === EDGE.DOOR ? 'Open' : 'Close', hold: 0 }));
  }
  for (const L of loot.values()) if (Math.abs(L.x - player.x) < 3 && Math.abs(L.z - player.z) < 3) add(L.x, L.y + .1, L.z, 2.4, .55, () => { const it = ITEMS[L.item]; return { kind: 'loot', id: L.id, name: it ? it.name + (L.n > 1 ? ` x${L.n}` : '') : L.item, ...(L.own ? { verb: 'Steal', steal: true, hold: .6, detail: 'This belongs to Haven. It only counts if someone sees you' } : { verb: 'Take', hold: .25 }) }; });
  for (const c of corpses.values()) if (Math.abs(c.x - player.x) < 3 && Math.abs(c.z - player.z) < 3) add(c.x, c.y + .25, c.z, 2.4, .8, () => ({ kind: 'corpse', id: c.id, name: c.name ? `Body of ${c.name}` : 'Body', verb: 'Search', hold: .6 }));
  for (const a of actors.values()) if (Math.abs(a.x - player.x) < 4 && Math.abs(a.z - player.z) < 4 && a.anim !== ANIM.DEAD) {
    const npc = a.npc || (a.flags & AF.NPC); if (npc) add(a.x, a.y + 1.3, a.z, 3.2, .75, () => ({ kind: 'npc', id: a.id, name: a.name || 'Stranger', verb: a.flags & AF.HOSTILE ? null : 'Talk to', detail: a.flags & AF.HOSTILE ? 'Hostile' : a.role || '', hold: 0 }));
  }
  for (const S of sync.structs.values()) {
    const def = BUILDABLES[S.def]; if (!def) continue; const c = structCentre(S, world); if (Math.hypot(c.x - player.x, c.z - player.z) > 5) continue;
    let px = c.x, pz = c.z; if (def.place === 'cell') { const f = footprint(def, S.x, S.z, S.rot).map(([x, z]) => [x + .5 - HALF, z + .5 - HALF]).sort((a, b) => Math.hypot(a[0] - player.x, a[1] - player.z) - Math.hypot(b[0] - player.x, b[1] - player.z))[0]; [px, pz] = f; }
    const h = def.place === 'cell' ? (def.blocks ? .7 : .3) : 1.2, base = player.deck?.id === S.id ? player.y - S.y : 0;
    add(px, S.y + h + base, pz, 3.6, base ? 9 : 1.25, () => structAction(S, def, player));
  }
  for (const c of world.cars) if (Math.abs(c.x - player.x) < 4 && Math.abs(c.z - player.z) < 4) add(c.x, c.y + .9, c.z, 3.2, 1.7, () => ({ kind: 'car', id: c.id, name: 'Abandoned car', verb: 'Search', detail: 'The alarm may still have power', hold: 1.5 }));
  if (world.treeAt.size) { const pc = world.groundCell(player.x, player.z); if (player.node < N * N) for (let j = -2; j <= 2; j++) for (let i = -2; i <= 2; i++) {
    const id = world.treeAt.get(pc + j * N + i); if (id === undefined) continue; const t = world.trees[id];
    add(t.x, clamp(eye[1], t.y + .5, t.y + 2.2), t.z, 2.6, .8, () => ({ kind: 'tree', id, name: t.kind === 'dead' ? 'Dead tree' : t.kind === 'broadleaf' ? 'Broadleaf' : t.kind === 'fir' ? 'Fir' : 'Pine', verb: null, detail: hands.def?.chop ? `Swing to fell it. Each blow carries ${NOISE.chop} m, the fall ${NOISE.tree_fall} m` : 'An axe would bring this down' }));
  } }
  cand.sort((a, b) => a.score - b.score);
  for (const c of cand) {
    const t = c.make(); if (!t) continue;
    if (t.kind !== 'door' && t.kind !== 'hint' && t.kind !== 'struct' && world.raycast(eye[0], eye[1], eye[2], c.x, c.y, c.z) < .9) continue;
    return { ...t, point: [c.x, c.y, c.z] };
  }
  return null;
}
const HAND_MADE = new Set(['campfire', 'bed', 'tin_alarm', 'spikes']); // no hammer needed
export function structAction(S, def, player) {
  const base = { kind: 'struct', id: S.id, S, name: def.name, hold: 0 };
  if (!isBuilt(S)) return { ...base, name: `${def.name} (plan)`, verb: HAND_MADE.has(S.def) ? 'Put together' : 'Hammer in', act: 'hammer', repeat: .45, detail: `${S.done} of ${S.need} pieces in place. ${HAND_MADE.has(S.def) ? 'Quiet work' : `Each blow carries ${NOISE.hammer} m`}` };
  const hurt = S.hp < def.hp * .98 ? `${Math.max(1, Math.round(S.hp / def.hp * 100))}% intact` : '';
  if (def.store) return { ...base, verb: 'Open', detail: hurt };
  if (def.gate) return { ...base, verb: S.open ? 'Close' : 'Open', detail: hurt };
  if (def.climb) return { ...base, verb: player.deck?.id === S.id ? 'Climb down' : 'Climb', detail: hurt };
  if (def.power) return { ...base, verb: S.on ? 'Shut off' : 'Start', detail: `${S.fuel > 0 ? 'Fuel for ' + Math.max(1, Math.round(S.fuel / 60)) + ' min' : 'Out of fuel'}. Running, it carries ${NOISE[def.noise]} m` };
  if (def.converts) return { ...base, verb: 'Feed and empty', detail: `${S.on ? (S.queue ? 'Cutting' : 'Ready') : 'No power'}. Cutting carries ${NOISE[def.noise]} m` };
  if (def.needs) return { ...base, verb: null, detail: S.on ? 'Powered' : 'No power. It needs a running generator within 30 m' };
  if (def.cook) return { ...base, verb: S.on ? 'Put out' : 'Light', detail: hurt };
  if (def.grows || def.gives) return { ...base, verb: S.stock ? (def.grows ? 'Dig up' : 'Collect') : null, detail: S.stock ? `${S.stock} ready` : def.grows ? 'Still growing' : 'Waiting for rain' };
  if (def.bench) return { ...base, verb: 'Work at', act: 'bench', detail: hurt };
  if (def.spawn) return { ...base, verb: null, detail: 'You can wake up here if you die' };
  return { ...base, verb: null, detail: hurt || 'Undamaged' };
}
