// World events, drawn: the supply helicopter flying the legs the server sent, the crate with its red flare, the wreck
// when it went down, and the lockbox high in a tower. Positions between messages come from shared/events.js legPos.
import * as THREE from 'three';
import { Geo } from './geo.js';
import { L } from './materials.js';
import { legPos } from '../../../shared/events.js';

const OLIVE = 0x5a604c, DARK = 0x2e312c, GLASS = 0x1b2321, CRATE = 0x5d6348, TAU = Math.PI * 2;
const CRUISE = 55, LOW = 28, DIVE = 7; // metres above the ground; seconds of falling when it goes down

function heliBody() {
  const g = new Geo(8192);
  g.mat(L.plain_metal, OLIVE, 120); g.tube(0, 1.7, -2.3, 0, 1.7, 3.0, 1.2, 1.05, 18, true); g.tube(0, 1.6, 3.0, 0, 1.4, 4.5, 1.05, .32, 16, true); // cabin and nose, facing +z
  g.mat(L.plain, GLASS, 10); g.tube(0, 2.05, 2.5, 0, 1.8, 4.15, .86, .28, 14, true); // canopy
  g.mat(L.plain_metal, OLIVE, 140); g.tube(0, 2.0, -2.3, 0, 2.35, -8.7, .55, .2, 12, true); g.bbox(-.06, 2.1, -9.1, .06, 4.1, -8.2, .02); g.bbox(-1.4, 2.25, -8.3, 1.4, 2.33, -7.7, .02); // boom, fin, stabiliser
  g.mat(L.plain_metal, DARK, 160); g.bbox(-.82, 2.75, -1.7, .82, 3.35, 1.3, .12); g.tube(0, 3.35, 0, 0, 3.85, 0, .14, .14, 8, true); g.bbox(-1.25, 1.0, -.2, -1.1, 2.4, 1.7, .03); g.bbox(1.1, 1.0, -.2, 1.25, 2.4, 1.7, .03); // engine, mast, doors
  for (const s of [-1, 1]) { g.tube(s * 1.35, 0, -2.3, s * 1.35, .05, 3.0, .07, .07, 8, true); for (const z of [-1.3, 1.8]) g.tube(s * 1.35, .02, z, s * .85, .95, z, .06, .06, 6, true); } // skids
  return g.build();
}
function heliRotor() { const g = new Geo(1024); g.mat(L.plain_metal, DARK, 60); for (let i = 0; i < 4; i++) { g.frame(Geo.yaw(0, 0, 0, i * TAU / 4)); g.bbox(-.22, -.03, .3, .22, .03, 7.4, .01); } return g.build(); }
function crateGeo(lid) {
  const g = new Geo(2048); g.mat(L.planks, CRATE, 140);
  if (!lid) { g.bbox(-.62, 0, -.42, .62, .66, .42, .02); g.mat(L.plain_metal, DARK, 60); for (const x of [-.5, .5]) g.bbox(x - .04, .05, -.44, x + .04, .62, .44, .005); g.mat(L.plain, 0xd8d2b8, 30); g.bbox(-.3, .25, .421, .3, .4, .425, .001); } // body, straps, stencil plate
  else { g.bbox(-.64, 0, -.44, .64, .07, .44, .015); }
  return g.build();
}
function lockboxGeo(lid) { const g = new Geo(1024); g.mat(L.plain_metal, 0x3a3d3c, 70); if (!lid) { g.bbox(-.26, 0, -.17, .26, .2, .17, .01); g.mat(L.plain_metal, 0x9a8f6a, 20); g.bbox(-.04, .1, .171, .04, .16, .19, .004); } else g.bbox(-.27, 0, -.18, .27, .05, .18, .008); return g.build(); }

export class EventsView {
  constructor(R) {
    this.R = R; this.all = new Map(); this.group = new THREE.Group(); this.group.name = 'events'; R.scene.add(this.group);
    this.geo = { body: heliBody(), rotor: heliRotor(), crate: crateGeo(false), crateLid: crateGeo(true), box: lockboxGeo(false), boxLid: lockboxGeo(true) };
    this.blur = new THREE.MeshBasicMaterial({ color: 0x1a1c19, transparent: true, opacity: .16, depthWrite: false, side: THREE.DoubleSide }); this.disc = new THREE.CircleGeometry(7.4, 40); this.disc.rotateX(-Math.PI / 2);
  }
  _mesh(geo, parent = this.group) { const m = new THREE.Mesh(geo, this.R.surf); m.castShadow = m.receiveShadow = true; parent.add(m); return m; }
  _heli() {
    const g = new THREE.Group(); g.rotation.order = 'YXZ'; this._mesh(this.geo.body, g); const rotor = new THREE.Group(); rotor.position.set(0, 3.9, 0); this._mesh(this.geo.rotor, rotor); const d = new THREE.Mesh(this.disc, this.blur); d.renderOrder = 3; rotor.add(d); g.add(rotor); g.userData.rotor = rotor; this.group.add(g); return g;
  }
  _ground(x, z) { const w = this.R.world; return w.heightAt(x, z) + this.R.ground.offset(x, z); }
  set(E) {
    let o = this.all.get(E.id); if (!o) this.all.set(E.id, o = { E, recv: 0 }); const was = o.E; o.E = E; o.recv = this.R.time;
    if (E.kind === 'drop' || E.kind === 'stash') {
      const there = E.kind === 'stash' || E.phase === 'down' || E.phase === 'open';
      if (there && !o.box) { const box = new THREE.Group(), y = E.kind === 'stash' ? E.y : this._ground(E.x, E.z); box.position.set(E.x, y, E.z); box.rotation.y = (E.id * 2.399) % TAU; this._mesh(E.kind === 'stash' ? this.geo.box : this.geo.crate, box); o.lid = this._mesh(E.kind === 'stash' ? this.geo.boxLid : this.geo.crateLid, box); o.lid.position.y = E.kind === 'stash' ? .2 : .66; this.group.add(box); o.box = box; if (E.kind === 'drop' && was && was.phase !== 'down') this.R.fx.impactDust(E.x, y + .3, E.z, 2.2); }
      if (o.lid && E.open && !o.opened) { o.opened = true; o.lid.position.set(E.kind === 'stash' ? .05 : .2, E.kind === 'stash' ? .21 : .04, E.kind === 'stash' ? -.33 : .9); o.lid.rotation.x = E.kind === 'stash' ? -1.2 : .08; this.R.fx.impactDust(E.x, o.box.position.y + .5, E.z, .6); }
    }
    if (E.kind === 'drop') {
      if (E.legs) { o.legs = E.legs; o.at = E.at; o.legT = this.R.time; } else if (E.crash && !o.legs && (E.phase === 'down' || E.phase === 'open')) { o.legs = [{ x0: E.x - 1, z0: E.z, x1: E.x, z1: E.z, dur: 1 }]; o.at = 30; o.legT = this.R.time; } // joined after it went down: just the wreck
      if (o.legs && !o.heli && !o.flown) o.heli = this._heli();
    }
  }
  remove(id) { const o = this.all.get(id); if (!o) return; for (const k of ['heli', 'box']) if (o[k]) this.group.remove(o[k]); this.all.delete(id); }
  update(dt) {
    const R = this.R, fx = R.fx, cam = R.camera.position;
    for (const o of this.all.values()) {
      const E = o.E;
      if (o.heli) this._fly(o, dt);
      if (E.kind === 'drop' && o.box) { const x = E.x, z = E.z, y = o.box.position.y, d = Math.hypot(cam.x - x, cam.z - z), burning = (E.flare ?? 0) - (R.time - o.recv) > 0;
        if (burning && d < 900) { fx.request({ x: x + .9, y: y + .5, z, color: 0xff2414, p: 60, d: 30, flicker: 1 }); if (d < 400 && Math.random() < dt * 14) fx.smoke(x + .9, y + .25, z, 1, { s: .12, e: 1.8, v: .2, up: 1.4, life: 5, a: .38, c: [.62, .22, .2], sp: .05 }); if (d < 90) fx.flame(x + .9, y + .12, z, .05, dt, .7); }
        if (E.crash && d < 700 && Math.random() < dt * 6) fx.smoke(x, y + 1.5, z, 1, { s: .5, e: 4, v: .3, up: 2.2, life: 9, a: .45, c: [.16, .16, .15], sp: 1.2 }); }
    }
  }
  /** where the helicopter is: the legs give x/z; height eases down over the drop and, for a crash, all the way in */
  _fly(o, dt) {
    const E = o.E, g = o.heli, at = o.at + (this.R.time - o.legT); if (at < 0) { g.visible = false; return; }
    const q = legPos(o.legs, at), L0 = o.legs[0], left = L0.dur - at, ground = this._ground(q.x, q.z);
    if (q.done && !E.crash) { this.group.remove(g); o.heli = null; o.flown = true; return; } g.visible = true;
    let alt = CRUISE, pitch = .07, roll = 0;
    if (!E.crash) { const near = Math.abs(left) / 9; alt = LOW + (CRUISE - LOW) * Math.min(1, near * near); if (left > 0 && left < 9) pitch = .16; }
    else if (left < DIVE) { const k = Math.max(0, left) / DIVE; alt = 2.2 + (CRUISE - 2.2) * k * k; pitch = .35 * (1 - k); roll = 1.1 * (1 - k); if (left > 0 && Math.random() < dt * 30) this.R.fx.smoke(q.x, ground + alt + 2, q.z, 1, { s: .4, e: 2.5, v: .5, up: .2, life: 4, a: .5, c: [.14, .14, .13], sp: .5 }); }
    if (E.crash && left <= 0) { alt = .4; pitch = .3; roll = 1.25; g.userData.rotor.rotation.z = .3; } else g.userData.rotor.rotation.y += dt * 26;
    g.position.set(q.x, ground + alt, q.z); g.rotation.set(pitch, q.yaw, roll);
    if (!E.crash && alt < 36 && Math.random() < dt * 10) this.R.fx.impactDust(q.x + (Math.random() - .5) * 14, ground + .2, q.z + (Math.random() - .5) * 14, 1.6); // downwash
  }
  /** for the client's sound: the helicopter's position now, or null */
  heliAt(id) { const o = this.all.get(id); return o?.heli?.visible ? o.heli.position : null; }
}
