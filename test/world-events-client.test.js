// World events in the web client: what is announced, what the compass and map point at, what can be pried, and how
// the helicopter, the crate and the wreck are drawn. No browser: a stand-in app and renderer.
import { test } from 'node:test'; import assert from 'node:assert/strict';
import * as THREE from 'three';
import { World } from '../shared/world.js';
import { EventsPlay } from '../client/src/events.js';
import { EventsView } from '../client/src/render/events.js';

const world = new World(1337);
const leg = (x0, z0, x1, z1, dur) => ({ x0, z0, x1, z1, dur });
function fakeApp() {
  const app = { toasts: [], logs: [], pins: [], loops: [], sent: [], busy: null, player: { x: 0, y: 10, z: 0 }, renderer: null,
    toast: (t, tone) => app.toasts.push([t, tone]), log: (k, a, b) => app.logs.push([k, a, b]), send: (t, m) => app.sent.push([t, m]),
    hud: { compass: { heard: (key, label, deg, d, strong) => app.pins.push({ key, label, deg, d, strong }) } },
    audio: { ctx: {}, own: () => {}, loop: (k, n, m) => app.loops.push([k, n, m]) } };
  return app;
}
function fakeRenderer() {
  const fx = { calls: [], request: o => fx.calls.push(['light', o]), smoke: () => fx.calls.push(['smoke']), flame: () => {}, impactDust: () => fx.calls.push(['dust']) };
  return { scene: new THREE.Scene(), surf: new THREE.MeshBasicMaterial(), world, ground: { offset: () => 0 }, fx, time: 0, camera: { position: new THREE.Vector3(0, 10, 0) } };
}

test('the radio announces an event once, a herd moving on is not news, and the toll rings for a new one', () => {
  const app = fakeApp(), ev = new EventsPlay(app); let tolls = 0; app.audio.own = n => { if (n === 'toll') tolls++; };
  ev.message('event', { t: 'event', id: 5, kind: 'herd', phase: 'moving', name: 'Herd', text: 'Radio: a big herd', x: 300, y: 0, z: 0, r: 60, ends: 400 });
  ev.message('event', { t: 'event', id: 5, kind: 'herd', phase: 'moving', name: 'Herd', text: 'Radio: a big herd', x: 310, y: 0, z: 0, r: 60, ends: 395 });
  assert.equal(app.toasts.length, 1); assert.equal(app.logs.length, 1); assert.equal(tolls, 1); assert.equal(ev.all.get(5).x, 310, 'the position still updates');
  ev.message('event', { id: 6, kind: 'drop', phase: 'down', name: 'Supply drop', text: 'The helicopter went down. The crate is in the wreck', x: 0, y: 0, z: 0, r: 0, crash: true }); assert.equal(app.toasts.at(-1)[1], 'bad');
  ev.message('eventGone', { id: 5 }); assert.ok(!ev.all.has(5)); ev.welcome([]); assert.equal(ev.all.size, 0, 'welcome forgets what the server no longer has');
});

test('the compass points at the drop area, the helicopter while it flies, a herd only once it is close', () => {
  const app = fakeApp(), ev = new EventsPlay(app), now = performance.now() / 1000;
  ev.set({ id: 1, kind: 'drop', phase: 'inbound', name: 'Supply drop', text: 'x', x: 0, y: 0, z: -400, r: 110, legs: [leg(0, 600, 0, -400, 20), leg(0, -400, 0, -700, 10)], at: 2, alt: 55 }, true);
  ev.set({ id: 2, kind: 'herd', phase: 'moving', name: 'Herd', text: 'y', x: 2000, y: 0, z: 0, r: 60 }, true);
  ev.set({ id: 3, kind: 'stash', phase: 'waiting', name: 'Lockbox', text: 'z', x: 100, y: 40, z: 0, floor: 12 }, true);
  const marks = ev.marks(now); assert.deepEqual(marks.map(m => m.label).sort(), ['Helicopter', 'Herd', 'Lockbox, floor 12', 'Supply drop']);
  const h = marks.find(m => m.label === 'Helicopter'); assert.ok(h.z < 600 && h.z > 0, 'the helicopter is on its way in');
  ev.update(1); const labels = app.pins.map(p => p.label); assert.ok(labels.includes('Supply drop') && labels.includes('Helicopter') && labels.includes('Lockbox, floor 12')); assert.ok(!labels.includes('Herd'), 'a herd 2 km off is not on the compass');
  assert.equal(app.pins.find(p => p.label === 'Supply drop').deg % 360, 0, 'due north'); assert.ok(!ev.mapMarks().some(m => m.label === 'Helicopter'), 'the map shows places, not the helicopter');
});

test('the crate can be pried once it is down and close, and the server answer starts the work', () => {
  const app = fakeApp(), ev = new EventsPlay(app), cam = { x: 0, y: 11.6, z: 0, dir: [0, 0, 1] };
  ev.set({ id: 9, kind: 'drop', phase: 'inbound', name: 'Supply drop', text: 'x', x: 0, y: 10, z: 1.5, r: 110 }, true); assert.equal(ev.target(cam), null, 'not before it lands');
  ev.set({ id: 9, kind: 'drop', phase: 'down', name: 'Supply drop', text: 'y', x: 0, y: 10, z: 1.5, r: 0 }, true); const t = ev.target(cam); assert.equal(t.kind, 'event'); assert.equal(t.verb, 'Pry open'); assert.match(t.detail, /6 seconds/);
  app.player.x = 6; assert.equal(ev.target(cam), null, 'out of reach'); app.player.x = 0;
  ev.message('pry', { t: 'pry', id: 9, s: 6 }); assert.equal(app.busy.dur, 6); assert.match(app.busy.label, /crate/);
  ev.set({ id: 9, kind: 'drop', phase: 'open', name: 'Supply drop', text: 'z', x: 0, y: 10, z: 1.5, r: 0, open: true }, true); assert.equal(ev.target(cam), null, 'nothing left to pry');
});

test('the helicopter flies its legs high, comes down over the drop, and leaves; its rotor sound follows it', () => {
  const R = fakeRenderer(), V = new EventsView(R), app = fakeApp(), ev = new EventsPlay(app); app.renderer = { setEvent: E => V.set(E), removeEvent: id => V.remove(id), heliAt: id => V.heliAt(id) };
  const legs = [leg(0, 600, 0, 0, 20), leg(0, 0, 0, -500, 15)], ground = x => world.heightAt(x[0], x[1]);
  ev.set({ id: 4, kind: 'drop', phase: 'radio', name: 'Supply drop', text: 'radio', x: 30, y: 0, z: 20, r: 110, legs, at: -5, alt: 55 }, true); V.update(.016); const o = V.all.get(4); assert.ok(o.heli); assert.equal(o.heli.visible, false, 'not in the air yet');
  R.time = 6; V.update(.016); assert.ok(o.heli.visible); assert.ok(o.heli.position.z < 600 && o.heli.position.z > 500); assert.ok(o.heli.position.y - ground([0, o.heli.position.z]) > 50, 'cruising high');
  ev.update(.1); assert.ok(app.loops.some(([k, n]) => k === 'heli:4' && n === 'loop:heli'), 'the rotor is heard where it is');
  R.time = 24.5; V.update(.016); assert.ok(o.heli.position.y - ground([0, o.heli.position.z]) < 35, 'low over the drop');
  ev.set({ id: 4, kind: 'drop', phase: 'down', name: 'Supply drop', text: 'down', x: 0, y: ground([0, 0]), z: 0, r: 0, legs, at: 21, alt: 55, flare: 150 }, true); assert.ok(o.box, 'the crate is on the ground'); assert.ok(R.fx.calls.some(c => c[0] === 'dust'));
  V.update(.016); assert.ok(R.fx.calls.some(c => c[0] === 'light' && c[1].color === 0xff2414), 'the flare burns red');
  R.time += 40; V.update(.016); assert.equal(o.heli, null, 'gone over the horizon');
  ev.set({ id: 4, kind: 'drop', phase: 'open', name: 'Supply drop', text: 'open', x: 0, y: 0, z: 0, r: 0, open: true, flare: 100 }, true); assert.ok(o.opened); const lid = o.lid.position.z; assert.ok(lid > .5, 'the lid is off');
  V.remove(4); assert.ok(!V.all.has(4)); assert.equal(V.group.children.length, 0);
});

test('a crash leaves the wreck on the ground, also for someone who arrives later', () => {
  const R = fakeRenderer(), V = new EventsView(R), legs = [leg(0, 600, 0, 0, 20)];
  V.set({ id: 7, kind: 'drop', phase: 'inbound', crash: true, x: 0, y: 0, z: 0, r: 110, legs, at: 0 }); R.time = 30; V.update(.016); V.set({ id: 7, kind: 'drop', phase: 'down', crash: true, x: 0, y: 0, z: 0, r: 0 }); R.time = 60; V.update(.016);
  const o = V.all.get(7); assert.ok(o.heli?.visible, 'the wreck stays'); assert.ok(o.heli.position.y - world.heightAt(0, 0) < 1.5); assert.ok(Math.abs(o.heli.rotation.z) > 1, 'on its side');
  const late = new EventsView(fakeRenderer()); late.set({ id: 8, kind: 'drop', phase: 'down', crash: true, x: 10, y: 0, z: 5, r: 0 }); late.update(.016); assert.ok(late.all.get(8).heli?.visible, 'a late joiner sees the wreck too');
});
