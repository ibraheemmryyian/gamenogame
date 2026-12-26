// GameRenderer: owns the scene and wires the parts together. Contract: docs/plans/2026-12-25-contracts.md
import * as THREE from 'three'; import { EventsView } from './events.js';
import { HALF, NF, FLOOR_H, EDGE, DX, DZ } from '../../../shared/constants.js';
import { U, makeNoiseTexture, lerp, clamp, CASTER, SUN_ONLY, DETAIL } from './core.js';
import { buildArrays, surfaceMaterial } from './materials.js';
import { Ground } from './ground.js';
import { SkyGrid } from './skygrid.js';
import { Buildings } from './buildings.js';
import { PropField } from './props.js';
import { Env } from './env.js';
import { Post } from './post.js';
import { Horde } from './horde.js';
import { Actors } from './actors.js';
import { Scenery } from './scenery.js';
import { Foliage } from './foliage.js';
import { Structures } from './structures.js';
import { FX } from './fx.js';
import { ViewModel } from './viewmodel.js';

export const QUALITY = {
  low: { shadow: 1024, shadowFar: 70, msaa: 0, ao: 5, aoScale: .4, tex: 512, lodScale: 1.6, zShadow: 22, corpses: 150, grass: .4, scale: .8, trees: .7, lights: 3, zTris: 8e5, minScale: .55, treeFar: 2400, underFar: 70 },
  medium: { shadow: 2048, shadowFar: 95, msaa: 2, ao: 7, aoScale: .5, tex: 1024, lodScale: 1.2, zShadow: 34, corpses: 280, grass: .75, scale: 1, trees: .9, lights: 4, zTris: 1.3e6, minScale: .6, treeFar: 2400, underFar: 95 },
  high: { shadow: 2048, shadowFar: 120, msaa: 4, ao: 9, aoScale: .5, tex: 1024, lodScale: 1, zShadow: 45, corpses: 400, grass: 1, scale: 1, trees: 1, lights: 6, zTris: 2e6, minScale: .6, treeFar: 2400, underFar: 105 },
};

/** Holds the frame rate by drawing the 3D picture at a lower resolution when the graphics card, not the game code, is the limit.
 *  Fed one frame at a time; every second it looks at the median frame and the median CPU time and answers a new scale or null. */
export class DynRes {
  constructor({ min = .6, max = 1, slow = 20, fast = 15.5 } = {}) { this.min = min; this.max = max; this.s = max; this.slow = slow; this.fast = fast; this.f = []; this.c = []; this.g = []; this.t = 0; this.good = 0; this.lock = 0; this.raisedAt = -1e9; }
  /** time the graphics card spent on a frame, when the browser can measure it */
  gpu(ms) { if (ms > 0 && ms < 250) this.g.push(ms); }
  frame(ms, cpu, now) {
    if (!(ms > 0) || ms > 250) return null; this.f.push(ms); this.c.push(cpu); this.t += ms; if (this.t < 1000) return null;
    const med = a => a.slice().sort((x, y) => x - y)[a.length >> 1], f = med(this.f), c = med(this.c), g = this.g.length >= 5 ? med(this.g) : null; this.f.length = this.c.length = this.g.length = 0; this.t = 0; let s = this.s;
    const card = g !== null ? g > this.slow * .8 : c < f * .8; // the card, not the game code, holds the frame back
    if (f > this.slow && card) { s = Math.max(this.min, s - (f > this.slow * 1.6 ? .15 : .08)); this.good = 0; if (now - this.raisedAt < 12) this.lock = now + 60; }
    // room to climb: the card has clear headroom, or (with no timer, and vsync hiding headroom) the display rate has held for a while; a
    // climb that has to be undone within 12 s locks climbing for a minute, so it never see-saws
    else if (s < this.max && now > this.lock && (g !== null ? g < this.slow * .6 && f < this.slow : f < this.fast || f < 17.4)) { if (++this.good >= (g !== null || f < this.fast ? 4 : 8)) { s = Math.min(this.max, s + .05); this.good = 0; this.raisedAt = now; } }
    else this.good = 0;
    s = Math.round(s * 100) / 100; if (s === this.s) return null; this.s = s; return s;
  }
}

export class GameRenderer {
  constructor(canvas, world, assets, { quality = 'high' } = {}) {
    const q = this.q = { ...(QUALITY[quality] || QUALITY.high) }; this.quality = quality; this.world = world; this.assets = assets;
    const r = this.r = new THREE.WebGLRenderer({ canvas, antialias: false, powerPreference: 'high-performance', stencil: false });
    r.shadowMap.enabled = true; r.shadowMap.type = THREE.PCFShadowMap; r.toneMapping = THREE.NoToneMapping; r.info.autoReset = false; r.setPixelRatio(1);
    this.scene = new THREE.Scene(); this.scene.matrixWorldAutoUpdate = true; this.camera = new THREE.PerspectiveCamera(66, 1, .08, 3200); /* far enough for the far corner of the map and the ranges beyond it */ this.camera.position.set(0, 30, 0); this.scene.add(this.camera);
    U.uNoise.value = makeNoiseTexture(); this.arr = buildArrays(r, assets, q.tex); this.surf = surfaceMaterial(this.arr); this.surfI = surfaceMaterial(this.arr, { key: 'inst' });
    this.sky = new SkyGrid(world); this.env = new Env(r, this.scene, assets, q); this.env.sun.shadow.camera.layers.enable(CASTER); this.env.sun.shadow.camera.layers.enable(SUN_ONLY); this.camera.layers.enable(DETAIL);
    this.ground = new Ground(world, this.arr, this.surf); this.scene.add(this.ground.group);
    this.furn = new PropField(assets, { key: 'furn', shadowDist: 0, minPx: .0055, max: 60 }); this.scene.add(this.furn.group);
    this.outdoor = new PropField(assets, { key: 'out', patchOpts: m => m.userData?.paint ? { key: 'paint' } : m.userData?.rock ? { key: 'rock', fragColor: '{ float l = dot(diffuseColor.rgb, vec3(0.3, 0.6, 0.1)); vec3 mo = texture2D(uNoise, vWP.xz * 0.23 + vWP.y * 0.31).rgb; diffuseColor.rgb = mix(vec3(l) * vec3(1.75, 1.7, 1.6), diffuseColor.rgb, 0.16) * (0.72 + 0.56 * mo.g); }', fragRough: 'roughnessFactor = max(roughnessFactor, 0.7);' } : { key: 'plainv', vertexPos: '\n#ifdef USE_INSTANCING_COLOR\n vColor.rgb = vec3(1.0);\n#ifdef USE_COLOR\n vColor.rgb = color.rgb;\n#endif\n#endif\n' }, shadowDist: 38, minPx: .0028, max: 2400 }); this.scene.add(this.outdoor.group);
    this.fx = new FX(this); this.scenery = new Scenery(this); this.foliage = new Foliage(this); this.structs = new Structures(this);
    this.buildings = new Buildings(world, assets, this.arr, this.surf, this.sky, this.furn, q); this.scene.add(this.buildings.group);
    this.horde = new Horde(world, assets, this.sky, this.ground, q); this.scene.add(this.horde.group); this.actors = new Actors(this); this.events = new EventsView(this); this.vm = new ViewModel(this); this.viewState = null;
    this.post = new Post(r, q); this.dyn = new DynRes({ min: q.minScale ?? .6 }); this.dynOn = !/[?&]dynres=0/.test(globalThis.location?.search || ''); this._gl = r.getContext(); this._tq = this._gl.getExtension?.('EXT_disjoint_timer_query_webgl2'); this._qs = []; U.uMsaa.value = q.msaa ? 1 : 0; this.local = null; this.time = 0; this._broken = new Set(); this.exposure = 1; this.frustum = new THREE.Frustum(); this._pv = new THREE.Matrix4(); this.fpsAvg = 16; this.view = { x: 0, y: 30, z: 0, sky: 1 }; this.freeCam = null;
    const s = canvas.getBoundingClientRect?.() || {}; this.resize(s.width || 1280, s.height || 720); this.last = null;
  }
  setTime(h) { this.env.setTime(h); } setWeather(x) { this.env.setWeather(x); }
  /** apply a picture setting without a reload */
  setQuality(name) {
    const n = QUALITY[name]; if (!n || name === this.quality) return; const was = { ...this.q }; this.quality = name; Object.assign(this.q, n);
    this.post.dispose(); this.post = new Post(this.r, this.q); this.dyn = new DynRes({ min: n.minScale ?? .6 }); U.uMsaa.value = n.msaa ? 1 : 0; this.resize(this._w, this._h);
    if (was.tex !== n.tex) { const a = buildArrays(this.r, this.assets, n.tex); this.arr.dispose(); this.arr.un.uAlb.value = a.alb; this.arr.un.uNrm.value = a.nrm; Object.assign(this.arr, { alb: a.alb, nrm: a.nrm, dispose: a.dispose }); }
    const s = this.env.sun.shadow; s.mapSize.set(n.shadow, n.shadow); s.camera.far = n.shadowFar; s.map?.dispose(); s.map = null; s.needsUpdate = true; this.foliage.setQuality(this.q); this.fx.setLamps(n.lights); this.horde.ls = n.lodScale;
  }
  dispose() {
    const geo = new Set(), mat = new Set(), tex = new Set(); this.scene.traverse(o => { if (o.geometry) geo.add(o.geometry); for (const m of [].concat(o.material || [], o.customDepthMaterial || [])) mat.add(m); if (o.isInstancedMesh || o.isLight) o.dispose?.(); });
    for (const m of mat) { for (const k in m) if (m[k]?.isTexture) tex.add(m[k]); m.dispose(); } for (const g of geo) g.dispose(); for (const t of [...tex, ...this.env.tex, this.sky.t, this.ground.ctl1, this.ground.ctl2, this.actors.tex, this.assets.humans?.boneTex, U.uNoise.value]) t?.dispose(); for (const t of this.foliage.targets || []) t.dispose();
    this.arr.dispose(); this.post.dispose(); this.env.dispose(); this.scene.clear(); this.r.resetState(); this.r.dispose();
  }
  _now() { return performance.now() / 1000; }
  applyZombies(buf) { this.horde.apply(buf, this._now()); }
  applyActors(list, time) { this.actors.apply(list, time, this._now()); }
  setActor(A) { this.actors.set(A); } removeActor(id) { this.actors.remove(id); }
  setCorpse(c) { if (this.actors.setCorpse(c)) this.fx.pool(this._chest(c, this.actors.clip('s_die'), c.yaw)); } removeCorpse(id) { this.actors.removeCorpse(id); } swing(id) { this.actors.swing(id); }
  setLocalPlayer(p) { this.local = p; }
  /** first-person hands: state from main each frame, or null */
  setView(s) { this.viewState = s; } viewHit(k) { this.vm.hit(k); }
  /** another person or NPC was struck at this point: their body flinches */
  flinch(m) { this.actors.flinch?.(m); }
  edgeChanged(node, dir) {
    const w = this.world, k = w.edge(node, dir); this.buildings.edgeChanged(node, dir); let n = node, d = dir; if (w.bOf[n] < 0) { const m = w.neighbor(n, d); if (m < 0 || w.bOf[m] < 0) return; n = m; d = (d + 2) % 4; }
    const x = w.worldX(n) + DX[d] * .5, z = w.worldZ(n) + DZ[d] * .5, y = w.nodeY(n, x, z); if (k === EDGE.WINDOW_BROKEN && !this._broken.has(n * 4 + d)) { this._broken.add(n * 4 + d); this.fx.glass(x, y + 1.6, z, DX[d], DZ[d]); } else if (k === EDGE.DOOR_OPEN || k === EDGE.DOOR) this.sky.refresh(w.buildings[w.bOf[n]], w.floorOf(n));
  }
  treeFelled(id, dir) { this.foliage.fell(id, dir); } treeHit(id) { this.foliage.hit(id); }
  setStruct(S) { this.structs.set(S); } removeStruct(id) { this.structs.remove(id); }
  setLoot(l) { this.structs.setLoot(l); } removeLoot(id) { this.structs.removeLoot(id); }
  ghost(def, o) { this.structs.ghost(def, o); }
  shot(m) { this.fx.shot(m); this.actors.fired(m.id); } blood(m) { this.fx.blood(m); } boom(m) { this.fx.boom(m); } fire(m) { this.fx.fire(m); } throwItem(m) { this.fx.throwItem(m); } noiseRing(x, y, z, r) { this.fx.ring(x, y, z, r); }
  setEvent(E) { this.events.set(E); } removeEvent(id) { this.events.remove(id); } heliAt(id) { return this.events.heliAt(id); }
  agitation(b, level) { this.buildings.agitate(b, level, this.time + 1.6); this.fx.agitate(b, level); }
  pour(m) { this.fx.pour(m); }
  zombieDead(m) { const had = this.horde.corpses.has(m.id); this.horde.dead(m); if (had) return; const o = this.horde.corpses.get(m.id); this.fx.pool(o ? this._chest(m, o.c, o.yaw) : m); }
  /** ground point under the chest of a body lying in the last pose of clip c */
  _chest(m, c, yaw = 0) { const [x, z] = c?.lie || [0, 0], s = Math.sin(yaw), k = Math.cos(yaw); return { x: m.x + x * k + z * s, y: m.y, z: m.z - x * s + z * k }; }
  setFlashlight(on) { this.fx.flashOn = !!on; }
  muzzleWorld() { return this.actors.muzzle(); }
  resize(w, h) { w = this._w = Math.max(2, Math.floor(w)); h = this._h = Math.max(2, Math.floor(h)); this.r.setSize(w, h, false); this.camera.aspect = w / h; this.camera.updateProjectionMatrix(); const k = this.q.scale * (this.dyn?.s ?? 1); this.post.resize(Math.floor(w * k), Math.floor(h * k)); }
  /** zombies on fire: flames on the body, light from the nearest few */
  _burn(dt) { const b = this.horde.burning; if (!b?.length) return; b.sort((p, q) => p.d - q.d); const k = Math.min(1, 14 / b.length); b.forEach((o, i) => { if (o.d < 60) this.fx.flame(o.x, o.y + (o.ty === 2 ? .1 : .55), o.z, .3, dt, 1.5 * k); if (i < 3) this.fx.request({ x: o.x, y: o.y + 1.2, z: o.z, color: 0xff7a30, p: 12, d: 9, flicker: 1 }); }); }
  _camera(dt) {
    const c = this.camera, p = this.local; if (this.freeCam) { const f = this.freeCam, s = this.fx.shake(dt, f.x, f.y, f.z); c.position.set(f.x + s[0], f.y + s[1], f.z + s[2]); c.rotation.set((f.pitch || 0) + s[3], (f.yaw || 0) + Math.PI + s[4], s[5], 'YXZ'); if (f.fov && c.fov !== f.fov) { c.fov = f.fov; c.updateProjectionMatrix(); } this.view.sky = this._skyAt(f.x, f.y, f.z); return; }
    if (!p) return; const w = this.world, off = this.ground.offset(p.x, p.z), fx = Math.sin(p.yaw), fz = Math.cos(p.yaw), cp = Math.cos(p.pitch || 0), sp = Math.sin(p.pitch || 0), crouch = p.crouch ? 1 : 0; this._cr = lerp(this._cr ?? crouch, crouch, Math.min(1, dt * 9)); const py = this._py = this._py === undefined || Math.abs(this._py - p.y - off) > 1.6 ? p.y + off : lerp(this._py, p.y + off, Math.min(1, dt * 18)), eye = 1.62 - .55 * this._cr, aim = p.anim === 3 || p.anim === 4; this._aim = lerp(this._aim ?? 0, aim ? 1 : 0, Math.min(1, dt * 10));
    let fov = 66; const sway = Math.sin(this.time * 1.1) * .0025; let x, y, z;
    if (p.firstPerson) { const h = this.actors.localEye(); x = h ? h.x : p.x + fx * .12; y = h ? lerp(py + eye, h.y, .5) : py + eye; z = h ? h.z : p.z + fz * .12; x = lerp(x, p.x + fx * .13, .6); z = lerp(z, p.z + fz * .13, .6); fov = lerp(74, 58, this._aim); }
    else {
      const back = lerp(2.35, 1.25, this._aim), side = lerp(.52, .46, this._aim), up = lerp(.12, .06, this._aim), rx = -fz, rz = fx, ox = p.x, oy = py + eye, oz = p.z; fov = lerp(66, 50, this._aim);
      const sx = ox + rx * side, sz = oz + rz * side, k0 = w.raycast(ox, oy, oz, ox + rx * (side + .2), oy, oz + rz * (side + .2)), s0 = Math.min(1, k0 * (side + .2) / side - .2 / side) ; const bx = ox + rx * side * Math.max(0, s0), bz = oz + rz * side * Math.max(0, s0);
      const tx = bx - fx * cp * back, ty = oy + up - sp * back, tz = bz - fz * cp * back, L = Math.hypot(tx - bx, ty - oy, tz - bz), ex = (L + .25) / L; let k = 1; for (const [a, b] of [[0, 0], [.16, 0], [-.16, 0], [0, .14]]) k = Math.min(k, w.raycast(bx + rx * a, oy + b, bz + rz * a, bx + rx * a + (tx - bx) * ex, oy + b + (ty - oy) * ex, bz + rz * a + (tz - bz) * ex) * ex - .25 / L);
      k = clamp(k, .06, 1); this._k ??= k; this._k = k < this._k ? k : lerp(this._k, k, Math.min(1, dt * 5)); x = bx + (tx - bx) * this._k; y = oy + (ty - oy) * this._k; z = bz + (tz - bz) * this._k; const g = w.nodeY(w.nodeAt(x, z, y), x, z) + .2; if (y < g) y = g;
    }
    const s = this.fx.shake(dt, x, y, z); c.position.set(x + s[0], y + s[1], z + s[2]); c.rotation.set((p.pitch || 0) + sway + s[3] + this.fx.kick, p.yaw + Math.PI + s[4], s[5], 'YXZ'); if (Math.abs(c.fov - fov) > .05) { c.fov = fov; c.updateProjectionMatrix(); }
    this.view.sky = this._skyAt(p.x, p.y + 1, p.z);
  }
  _skyAt(x, y, z) { const w = this.world, n = w.nodeAt(x, z, y); return w.bOf[n] >= 0 && y < w.buildings[w.bOf[n]].topY ? this.sky.at(n) : 1; }
  render(dt = .016) {
    const now = this._now(), cpu0 = performance.now(); let frameMs = 0; if (this.last !== null) { frameMs = (now - this.last) * 1000; this.fpsAvg = lerp(this.fpsAvg, frameMs, .06); } this.last = now; dt = clamp(dt, 0, .1); this.time += dt; U.uTime.value = this.time; const r = this.r, c = this.camera; r.info.reset();
    this._camera(dt); this.vm.update(dt, this.viewState && { ...this.viewState, sky: this.actors.me?.sky ?? 1 }); { const l = this.local; if (l && !l.firstPerson) U.uPlayer.value.set(l.x, l.y + (l.crouch ? .8 : 1.15) + this.ground.offset(l.x, l.z), l.z, 1); else U.uPlayer.value.w = 0; } c.updateMatrixWorld(); this._pv.multiplyMatrices(c.projectionMatrix, c.matrixWorldInverse); this.frustum.setFromProjectionMatrix(this._pv); const p = c.position, tan = Math.tan(c.fov * Math.PI / 360);
    const first = !this._warm; this._warm = true; this.ground.update(p, first ? 1e9 : 2); this.buildings.update(p, dt, this.time, first ? 1e9 : 1);
    this.horde.update(dt, now, p, this.frustum); this.actors.update(dt, now, p, this.frustum); this.timber?.update(dt); this.foliage.update(dt, c, this.frustum, tan); this.structs.update(dt); this.events.update(dt); this._burn(dt); this.fx.update(dt); this.furn.cull(p, this.frustum, tan); this.outdoor.cull(p, this.frustum, tan);
    // eyes adapt: interiors open up, but never to daylight
    const ex = this.env.targetExposure * lerp(lerp(3.4, 1.5, this.env.night), 1, Math.pow(clamp(this.view.sky, 0, 1), .6)); this.exposure = first ? ex : lerp(this.exposure, ex, Math.min(1, dt * 1.6));
    const gq = this._gpuBegin(); r.setRenderTarget(this.post.scene); r.render(this.scene, c); r.setRenderTarget(null); this.post.render(c, { exposure: this.exposure, time: this.time, night: this.env.night, hurt: this.fx.hurt || 0 }); this._gpuEnd(gq);
    if (this.dynOn && !first) { const s = this.dyn.frame(frameMs, performance.now() - cpu0, now); if (s !== null) this.resize(this._w, this._h); }
  }
  /** GPU time of a frame, read a few frames later; skipped when someone else (the bench harness) is already timing */
  _gpuBegin() { const gl = this._gl, tq = this._tq; if (!tq || !this.dynOn || this._qs.length > 3 || gl.getQuery(tq.TIME_ELAPSED_EXT, gl.CURRENT_QUERY)) return null; const q = gl.createQuery(); gl.beginQuery(tq.TIME_ELAPSED_EXT, q); return q; }
  _gpuEnd(q) { const gl = this._gl, tq = this._tq; if (q) { gl.endQuery(tq.TIME_ELAPSED_EXT); this._qs.push(q); } if (!this._qs.length) return; const dis = gl.getParameter(tq.GPU_DISJOINT_EXT);
    while (this._qs.length && gl.getQueryParameter(this._qs[0], gl.QUERY_RESULT_AVAILABLE)) { const z = this._qs.shift(); if (!dis) this.dyn.gpu(gl.getQueryParameter(z, gl.QUERY_RESULT) / 1e6); gl.deleteQuery(z); } }
  stats() { const i = this.r.info; return { fps: Math.round(1000 / this.fpsAvg), calls: i.render.calls, tris: i.render.triangles, zombies: this.horde.shown, zombiesLive: this.horde.live.size, corpses: this.horde.corpses.size, textures: i.memory.textures, geometries: i.memory.geometries, programs: i.programs?.length, scale: this.q.scale * (this.dyn?.s ?? 1) }; }
}
