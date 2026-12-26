// Pure parts of the renderer changes: parked cars on slopes, dynamic resolution, light probe re-bakes, the carry pose.
import { test } from 'node:test'; import assert from 'node:assert/strict';
import * as THREE from 'three';
import { World } from '../shared/world.js';
import { carPose } from '../client/src/render/scenery.js';
import { DynRes } from '../client/src/render/index.js';
import { bakeKey, bakeFar } from '../client/src/render/env.js';
import { holdPose } from '../client/src/render/actors.js';

const SIZE = [1.8, 1.5, 4.6];
/** where a point given in the car's own frame (x right, y up, z forward) ends up in the world */
const toWorld = (m, u, y, v) => [m[0] * u + m[4] * y + m[8] * v + m[12], m[1] * u + m[5] * y + m[9] * v + m[13], m[2] * u + m[6] * y + m[10] * v + m[14]];
const wheels = s => { const wx = s[0] * .4, lz = s[2] * .3; return [[-wx, lz], [wx, lz], [-wx, -lz], [wx, -lz]]; };
const gaps = (H, m, s = SIZE) => wheels(s).map(([u, v]) => { const p = toWorld(m, u, 0, v); return p[1] - H(p[0], p[2]); });

test('a car on flat ground sits level with its wheels on the ground', () => {
  const H = () => 3.2, P = carPose(H, 10, -4, .7, SIZE);
  assert.ok(P.tilt < 1e-6); for (const g of gaps(H, P.matrix)) assert.ok(Math.abs(g) < 1e-6);
  const f = toWorld(P.matrix, 0, 0, 1); assert.ok(Math.abs(f[0] - 10 - Math.sin(.7)) < 1e-6 && Math.abs(f[2] + 4 - Math.cos(.7)) < 1e-6, 'forward follows the yaw as before');
});

test('on a hill a car pitches and rolls with the road: no wheel floats, no corner digs in', () => {
  for (const rot of [0, .4, Math.PI / 2, 2.6, Math.PI]) for (const [a, b] of [[.2, 0], [0, .15], [.12, -.1]]) {
    const H = (x, z) => 5 + a * z + b * x, P = carPose(H, 0, 0, rot, SIZE);
    for (const g of gaps(H, P.matrix)) assert.ok(Math.abs(g) < .02, `wheel gap ${g.toFixed(3)} at rot ${rot} slope ${a},${b}`);
    const want = Math.atan(Math.hypot(a, b)); assert.ok(Math.abs(P.tilt - want) < .01, `tilt ${P.tilt} vs ${want}`);
  }
});

test('on a cliff the tilt stops at about 24 degrees and the body rises clear of the ground', () => {
  const H = (x, z) => 1.2 * z, P = carPose(H, 0, 0, 0, SIZE); assert.ok(P.tilt <= 24.01 * Math.PI / 180);
  const bz = SIZE[2] * .47; for (const v of [-bz, bz]) for (const u of [-SIZE[0] * .4, SIZE[0] * .4]) { const p = toWorld(P.matrix, u, 0, v); assert.ok(p[1] - H(p[0], p[2]) > -.11, 'the underside at the bumpers stays above the ground'); }
});

test('the parked cars of the real map: every wheel within a hand of the ground, far fewer floating than before', () => {
  const w = new World(1337), H = (x, z) => w.heightAt(x, z); let worst = 0, before = 0, after = 0;
  for (const c of w.cars) {
    const P = carPose(H, c.x, c.z, c.rot, SIZE), g = gaps(H, P.matrix); worst = Math.max(worst, ...g.map(Math.abs)); if (Math.max(...g.map(Math.abs)) > .2) after++;
    const s = Math.sin(c.rot), k = Math.cos(c.rot), old = [0, 1, 2, 3].map(i => { const [u, v] = wheels(SIZE)[i]; return Math.abs(c.y - H(c.x + k * u + s * v, c.z - s * u + k * v)); }); if (Math.max(...old) > .2) before++;
  }
  assert.ok(after <= before, `floating cars: ${after} now, ${before} before`); assert.ok(worst < .2, `worst wheel gap ${worst.toFixed(2)} m`);
});

test('dynamic resolution: drops when the card is slow, holds when the game code is slow, climbs back when there is room', () => {
  const run = (d, sec, ms, cpu, gpu, t0) => { d.f.length = d.c.length = d.g.length = 0; d.t = 0; let t = t0; /* each phase starts a fresh one-second window */ for (let i = 0; i < sec * 1000 / ms; i++) { t += ms / 1000; if (gpu !== null) d.gpu(gpu); d.frame(ms, cpu, t); } return t; };
  const d = new DynRes({ min: .6 }); let t = run(d, 3, 30, 4, null, 0); assert.ok(d.s < 1, 'GPU bound at 33 fps: fewer pixels'); assert.ok(d.s >= .6);
  const low = d.s; t = run(d, 3, 30, 28, null, t); assert.equal(d.s, low, 'CPU bound: resolution would not help, so it stays');
  t = run(d, 3, 30, 28, 27, t); assert.ok(d.s < low, 'a measured GPU time wins over the CPU guess');
  t = run(d, 40, 10, 4, 6, t + 100); assert.equal(d.s, 1, 'with room to spare it climbs back to full resolution');
  const e = new DynRes({ min: .6 }); run(e, 30, 16.7, 6, 9, 0); assert.equal(e.s, 1, 'a steady 60 fps never touches it');
  const v = new DynRes({ min: .6 }); let tv = run(v, 3, 30, 3, null, 0); const dropped = v.s; run(v, 20, 16.7, 4, null, tv + 100); assert.ok(v.s > dropped, 'on a 60 Hz screen with no GPU timer it still climbs back once the frame rate holds');
  const f = new DynRes(); f.frame(5000, 1, 1); assert.equal(f.f.length, 0, 'a hitch (tab switch, loading) is ignored');
});

test('light probe: slow sky drift keeps one bake, a jump re-bakes at once', () => {
  assert.equal(bakeKey([1, 0, 0], .1, .3), bakeKey([.99, .01, 0], .12, .31));
  assert.notEqual(bakeKey([1, 0, 0], .1, .3), bakeKey([.6, .4, 0], .1, .3));
  assert.ok(!bakeFar([1, 0, 0], [.95, .05, 0])); assert.ok(bakeFar([1, 0, 0], [.5, .5, 0])); assert.ok(bakeFar(null, [1, 0, 0]));
});

test('carry pose: the elbow bends the forearm forward and the fingers close', () => {
  const names = ['hips', 'armR', 'forearmR', 'handR', 'fingersR', 'fingertipsR', 'thumbR'], idx = Object.fromEntries(names.map((n, i) => [n, i]));
  const pos = [[0, 1, 0], [-.2, 1.42, -.02], [-.42, 1.18, -.03], [-.6, .98, -.02], [-.66, .9, -.02], [-.7, .86, -.02], [-.62, .93, .03]], H = holdPose(idx, pos, names.length);
  const h = H[idx.forearmR], q = new THREE.Quaternion().setFromAxisAngle(h.hinge, .55), arm = new THREE.Vector3(...pos[3]).sub(new THREE.Vector3(...pos[2])), bent = arm.clone().applyQuaternion(q);
  assert.ok(bent.z > arm.z + .05, 'the hand comes forward'); assert.ok(Math.abs(bent.length() - arm.length()) < 1e-9);
  for (const k of ['fingersR', 'fingertipsR', 'thumbR']) assert.ok(1 - Math.abs(H[idx[k]].q.w) > .01, k + ' turns');
  assert.equal(holdPose({}, [], 1), null, 'a skeleton without the bones gets no carry pose');
});

test('instances: a camera that holds still sends nothing new to the card; moved trees always do', async () => {
  const { PropField } = await import('../client/src/render/props.js'), g = new THREE.BoxGeometry(1, 4, 1); g.computeBoundingSphere(); const mat = new THREE.MeshStandardMaterial();
  const F = new PropField({ prop: () => ({ lods: [{ geometry: g, material: mat, dist: 0 }], size: [1, 4, 1] }) }, { key: 't', max: 500 }); for (let i = 0; i < 50; i++) F.add('x', (i % 10) * 5, 0, 10 + Math.floor(i / 10) * 5, 0, 1, 1);
  const cam = new THREE.PerspectiveCamera(66, 1.6, .1, 3000); cam.position.set(20, 2, 0); cam.lookAt(20, 2, 40); cam.updateMatrixWorld(); const fr = new THREE.Frustum().setFromProjectionMatrix(new THREE.Matrix4().multiplyMatrices(cam.projectionMatrix, cam.matrixWorldInverse));
  F.cull(cam.position, fr, .65); const im = F.models.get('x').lods[0].mesh, v = im.instanceMatrix.version; assert.ok(im.count > 0);
  F.cull(cam.position, fr, .65); assert.equal(im.instanceMatrix.version, v, 'same picks: no upload');
  F.dirty = true; F.cull(cam.position, fr, .65); assert.ok(im.instanceMatrix.version > v, 'dirty field: uploads again');
});

test('the ranges beyond the map edge start just under the map rim and reach out past the far corner', async () => {
  const { Ground } = await import('../client/src/render/ground.js'), w = new World(1337), G = new Ground(w, { un: {} }, new THREE.MeshStandardMaterial()), P = G.skirt.geometry.attributes.position;
  let seam = -1e9, far = 0; for (let i = 0; i < P.count; i++) { const x = P.getX(i), z = P.getZ(i), e = Math.max(Math.abs(x), Math.abs(z)); far = Math.max(far, e); if (e === 768) seam = Math.max(seam, P.getY(i) - w.heightAt(Math.max(-767, Math.min(767, x)), Math.max(-767, Math.min(767, z)))); }
  assert.ok(seam < 0 && seam > -1, `seam ${seam}`); assert.ok(far > 2800, 'reaches past the far corner of the map seen from inside');
});
