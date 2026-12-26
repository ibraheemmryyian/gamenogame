import { test } from 'node:test'; import assert from 'node:assert/strict';
import { World } from '../shared/world.js'; import { N, HALF, EDGE, NF, DX, DZ, FLOOR_H, SPEED } from '../shared/constants.js';
import { BUILDABLES, footprint, edgeRun } from '../shared/buildables.js'; import { BUILDABLES as B } from '../shared/buildables.js';
import { Player, Hands, rightOf, aimPoint, findTarget, MV } from '../client/src/player.js';
import { WorldSync, snap, whyNot, structCentre, rotFromYaw, BuildMode, CATEGORIES } from '../client/src/build.js';
import * as L from '../client/src/ui/logic.js';
import { Net } from '../client/src/net.js';

const world = new World(1337), sync = new WorldSync(world);
const go = { mx: 0, mz: 1, sprint: false, stamina: 100 };
const fresh = () => { sync.reset(); return new Player(sync); };
const faceDir = d => Math.atan2(DX[d], DZ[d]);
const street = () => { const p = fresh(); p.place(612.5 - HALF, world.heightAt(612.5 - HALF, 700.5 - HALF), 700.5 - HALF); return p; };
/** an exterior edge of `kind` on storey f, seen from inside */
const exterior = (kind, f = 0, type) => { for (const b of world.buildings) { if (type && b.type !== type || f >= b.floors) continue; for (let z = 0; z < b.d; z++) for (let x = 0; x < b.w; x++) { const n = world.bnode(b, f, x, z); if (world.flags[n] & (NF.BLOCKED | NF.RAMP)) continue; for (let d = 0; d < 4; d++) { const m = world.neighbor(n, d); if (world.edge(n, d) === kind && m >= 0 && m < N * N && world.bOf[m] < 0 && !(world.flags[m] & NF.BLOCKED)) return { n, d, m, b }; } } } throw new Error('no such edge'); };
const openField = () => { for (let z = 400; z < 1300; z += 7) for (let x = 100; x < 1400; x += 7) { let ok = true; for (let j = -5; j <= 5 && ok; j++) for (let i = -5; i <= 5 && ok; i++) { const c = (z + j) * N + x + i; if (world.flags[c] || world.bOf[c] >= 0 || Math.abs(world.cellHeight(x + i, z + j) - world.cellHeight(x, z)) > .5) ok = false; } if (ok) return { x, z }; } throw new Error('no field'); };

test('compass: north is -z, east is +x, turning the mouse right turns clockwise', () => {
  assert.equal(L.bearing(0), 180); assert.equal(L.bearing(Math.PI), 0); assert.ok(Math.abs(L.bearing(Math.PI / 2) - 90) < 1e-9);
  assert.ok(Math.abs(L.bearingTo(0, 0, 0, -10)) < 1e-9); assert.ok(Math.abs(L.bearingTo(0, 0, 10, 0) - 90) < 1e-9);
  assert.equal(L.turn(350, 10), 20); assert.equal(L.turn(10, 350), -20); assert.equal(L.turn(0, 180), 180); assert.equal(L.compassName(225), 'south-west'); assert.equal(L.compassName(359), 'north');
  const p = fresh(); const b0 = L.bearing(p.yaw); p.look(100, 0, 1, false); assert.ok(L.turn(b0, L.bearing(p.yaw)) > 0);
  const [rx, rz] = rightOf(Math.PI / 2); assert.ok(Math.abs(rx) < 1e-9 && rz === 1); // facing east, right is south
});
test('walking speed matches the shared table and never exceeds it', () => {
  for (const [cmd, crouch, want, mv] of [[go, false, SPEED.walk, MV.WALK], [{ ...go, sprint: true }, false, SPEED.run, MV.RUN], [go, true, SPEED.sneak, MV.SNEAK]]) {
    const p = street(); p.crouch = crouch; let max = 0; for (let i = 0; i < 90; i++) { p.step(1 / 60, cmd); max = Math.max(max, p.speed); }
    assert.ok(Math.abs(p.speed - want) < want * .12, `${p.speed} vs ${want}`); assert.ok(max <= want + 1e-6); assert.equal(p.mv, mv);
  }
});
test('prediction stops at walls and reports no speed against them', () => {
  const { n, d, b } = exterior(EDGE.WALL), p = fresh(); p.place(world.worldX(n), world.nodeY(n, world.worldX(n), world.worldZ(n)), world.worldZ(n)); p.yaw = faceDir(d);
  for (let i = 0; i < 120; i++) p.step(1 / 60, { ...go, sprint: true }); assert.equal(world.bOf[p.node], b.id); assert.ok(p.speed < .05);
});
test('a broken window needs a vault; an upper one drops you to the ground', () => {
  for (const f of [0, 1]) {
    const { n, d, b } = exterior(EDGE.WINDOW, f, f ? 'house' : undefined), p = fresh(); sync.setEdge(n, d, EDGE.WINDOW_BROKEN);
    const x = world.worldX(n), z = world.worldZ(n); p.place(x, world.nodeY(n, x, z), z); assert.equal(p.node, n); p.yaw = faceDir(d);
    for (let i = 0; i < 60; i++) p.step(1 / 60, go); assert.equal(world.bOf[p.node], b.id, 'walked through a window');
    assert.equal(world.edge(n, d), EDGE.WINDOW_BROKEN, 'edge restored'); const y0 = p.y;
    assert.equal(p.jump(), 'vault'); let max = 0; for (let i = 0; i < 120; i++) { p.step(1 / 60, { ...go, mz: 0 }); max = Math.max(max, p.y - y0); }
    assert.ok(world.bOf[p.node] < 0, 'outside'); assert.ok(p.grounded); assert.ok(max < 1); if (f) assert.ok(y0 - p.y > FLOOR_H * .6, `fell ${y0 - p.y}`);
  }
});
test('stairs: up and down without ever leaving the ground', () => {
  const h = world.buildings.find(b => b.type === 'hospital'), l = h.layout.links.find(q => q.f === 0 && q.f2 === 1), p = fresh(), top = world.bnode(h, 0, l.i % h.w, l.i / h.w | 0);
  const x = world.worldX(top) - DX[l.dir] * 4.4, z = world.worldZ(top) - DZ[l.dir] * 4.4; p.place(x, world.nodeY(world.nodeAt(x, z, h.baseY), x, z), z); p.yaw = faceDir(l.dir);
  for (let i = 0; i < 170; i++) { p.step(1 / 60, go); assert.ok(p.grounded); } assert.equal(world.floorOf(p.node), 1);
  p.yaw += Math.PI; for (let i = 0; i < 130; i++) { p.step(1 / 60, { ...go, sprint: true }); assert.ok(p.grounded, 'bounced on the way down'); } assert.equal(world.floorOf(p.node), 0);
});
test('jump lands again, a long frame does not teleport, small corrections glide', () => {
  const p = street(); const y0 = p.y; p.jump(); let top = 0; for (let i = 0; i < 60; i++) { p.step(1 / 60, { ...go, mz: 0 }); top = Math.max(top, p.y - y0); } assert.ok(top > .5 && top < 1.1); assert.ok(p.grounded);
  const x = p.x, z = p.z; p.step(30, go); assert.ok(Math.hypot(p.x - x, p.z - z) < .7);
  const rx = p.x + p.off.x; p.place(p.x + 1, p.y, p.z, false); assert.ok(Math.abs(p.x + p.off.x - rx) < 1e-9); for (let i = 0; i < 10; i++) p.camera(.1); assert.ok(Math.abs(p.off.x) < .05); p.place(p.x + 50, p.y, p.z, false); assert.equal(p.off.x, 0);
});
test('structures change collision and give it back', () => {
  sync.reset(); const f = openField(), S = { id: 5, def: 'wall_log', x: f.x, z: f.z, rot: 2, node: f.z * N + f.x, y: 0, done: 0, need: 3, hp: 900 };
  sync.setStruct(S); assert.equal(world.edge(S.node, 2), EDGE.OPEN, 'a plan does not block'); sync.setStruct({ ...S, done: 3 }); for (const [x, z, d] of edgeRun(BUILDABLES.wall_log, S.x, S.z, 2)) assert.equal(world.edge(z * N + x, d), EDGE.STRUCT);
  sync.removeStruct(5); assert.equal(world.edge(S.node, 2), EDGE.OPEN);
  sync.setStruct({ ...S, def: 'gate', done: 3 }); assert.equal(world.edge(S.node, 2), EDGE.STRUCT); sync.setStruct({ ...S, def: 'gate', done: 3, open: true }); assert.equal(world.edge(S.node, 2), EDGE.DOOR_OPEN); sync.removeStruct(5); assert.equal(world.edge(S.node, 2), EDGE.OPEN);
  const w = exterior(EDGE.WINDOW); sync.setStruct({ id: 6, def: 'barricade', x: 0, z: 0, node: w.n, rot: w.d, done: 1, need: 1 }); assert.equal(world.edge(w.n, w.d), EDGE.STRUCT); assert.equal(world.edge(w.m, (w.d + 2) % 4), EDGE.STRUCT);
  sync.setEdge(w.m, (w.d + 2) % 4, EDGE.WINDOW_BROKEN); assert.equal(world.edge(w.n, w.d), EDGE.STRUCT); sync.removeStruct(6); assert.equal(world.edge(w.n, w.d), EDGE.WINDOW_BROKEN);
  sync.setStruct({ id: 7, def: 'barricade', x: 0, z: 0, node: w.n, rot: w.d, done: 1, need: 1 }); sync.underEdge(w.n, w.d, EDGE.STRUCT); sync.underEdge(w.n, w.d, EDGE.WINDOW); sync.removeStruct(7); assert.equal(world.edge(w.n, w.d), EDGE.WINDOW, 'the server knows what lies under a structure');
});
test('reconnect rewinds the world exactly', () => {
  sync.reset(); const e = world.edges.slice(), fl = world.flags.slice(), w = exterior(EDGE.DOOR), t = world.trees[10], f = openField();
  sync.setEdge(w.n, w.d, EDGE.DOOR_OPEN); sync.fell(10); sync.setStruct({ id: 1, def: 'chest', x: f.x, z: f.z, rot: 0, done: 1, need: 1 }); assert.ok(world.flags[f.z * N + f.x] & NF.BLOCKED);
  sync.reset(); assert.deepEqual(world.edges, e); assert.deepEqual(world.flags, fl); assert.equal(t.felled, false); assert.ok(world.treeAt.has(world.groundCell(t.x, t.z)));
});
test('tower deck: stand on it, stay on it, fall when it goes', () => {
  const p = fresh(), f = openField(), S = { id: 9, def: 'tower', x: f.x, z: f.z, rot: 0, y: world.cellHeight(f.x + 1.5, f.z + 1.5), done: 1, need: 1 }; sync.setStruct(S);
  p.place(f.x + 1.5 - HALF, S.y + 4, f.z + 1.5 - HALF); assert.equal(p.deck, S); for (let i = 0; i < 200; i++) p.step(1 / 60, { ...go, sprint: true }); assert.ok(Math.abs(p.y - S.y - 4) < 1e-6); assert.ok(p.z < f.z + 3 - HALF);
  sync.removeStruct(9); p.deck = null; for (let i = 0; i < 120; i++) p.step(1 / 60, { ...go, mz: 0 }); assert.ok(Math.abs(p.y - world.heightAt(p.x, p.z)) < .01);
});
test('snapping: cells, edges in all rotations, and openings', () => {
  sync.reset(); const f = openField(), px = f.x + .5 - HALF, pz = f.z + .5 - HALF, node = world.groundCell(px, pz);
  assert.equal(rotFromYaw(0), 2); assert.equal(rotFromYaw(Math.PI / 2), 1); assert.equal(rotFromYaw(Math.PI), 0);
  for (let rot = 0; rot < 4; rot++) for (const id of ['wall_log', 'tower', 'spikes', 'chest', 'sawmill']) { const s = snap(B[id], world, px, pz, rot, node), c = structCentre({ def: id, ...s, y: 0 }, world); assert.ok(Math.hypot(c.x - px, c.z - pz) <= .75, `${id} rot ${rot} off by ${Math.hypot(c.x - px, c.z - pz)}`); assert.equal(whyNot(B[id], world, sync.structs, s, null), null); }
  const w = exterior(EDGE.WINDOW), wx = world.worldX(w.n) + DX[w.d] * .5, wz = world.worldZ(w.n) + DZ[w.d] * .5, s = snap(B.barricade, world, wx, wz, 0, w.n); assert.equal(s.node, w.n); assert.equal(s.rot, w.d);
  assert.ok(whyNot(B.barricade, world, sync.structs, null, null)); assert.match(whyNot(B.chest, world, sync.structs, { x: w.b.x, z: w.b.z, node: w.b.z * N + w.b.x, rot: 0 }, null) || 'ok', /ok|way/);
  sync.setStruct({ id: 1, def: 'wall_log', ...snap(B.wall_log, world, px, pz, 2, node), done: 0, need: 3 }); assert.ok(whyNot(B.wall_log, world, sync.structs, snap(B.wall_log, world, px, pz, 2, node), null));
  const t = world.trees[50], c = world.groundCell(t.x, t.z); assert.match(whyNot(B.chest, world, sync.structs, { x: c % N, z: c / N | 0, node: c, rot: 0 }, null), /tree/);
  assert.deepEqual(CATEGORIES.flatMap(q => q.items).sort(), Object.keys(B).sort(), 'every buildable is in the menu');
  const bm = new BuildMode(sync); bm.start('wall_plank'); const r = bm.update({ x: px + 40, z: pz }, { x: px, z: pz, y: 0, yaw: Math.PI / 2, node }); assert.ok(Math.abs(r.x + HALF * 0 - f.x) <= 8);
});
test('inventory: merge, swap, split, overflow and refusals', () => {
  const inv = [['ammo_9mm', 50], ['ammo_9mm', 20], ['pistol', 1, { mag: 3 }], null]; assert.deepEqual(L.moveItem(inv, 1, 0)[0], ['ammo_9mm', 60]); assert.deepEqual(L.moveItem(inv, 1, 0)[1], ['ammo_9mm', 10]);
  assert.deepEqual(L.moveItem(inv, 2, 3)[3], ['pistol', 1, { mag: 3 }]); const sp = L.moveItem(inv, 0, 3, L.split(50)); assert.equal(sp[0][1], 25); assert.equal(sp[3][1], 25); assert.equal(L.moveItem(inv, 0, 2, 5), null, 'cannot half-swap');
  const sw = L.moveItem(inv, 0, 2); assert.equal(sw[0][0], 'pistol'); assert.equal(sw[2][1], 50); assert.equal(L.moveItem(inv, 3, 0), null); assert.equal(L.moveItem(inv, 0, 0), null); assert.equal(inv[0][1], 50, 'input untouched');
  assert.deepEqual(L.itemActions([['pistol', 1, {}], ['suppressor', 1]], 1, 0), ['attach', 'hold'].filter(a => a !== 'hold').concat('drop')); assert.equal(L.itemActions([['beans', 2], null], 0, -1)[0], 'use');
});
test('recipes, clock, threat and vitals wording', () => {
  const inv = [['cloth', 2], ['scrap', 4]]; assert.equal(L.sortedRecipes(inv, false)[0].s.ok, true); assert.equal(L.recipeState({ in: { scrap: 4, cloth: 2 }, bench: 1 }, inv, false).ok, false);
  assert.equal(L.clock(9.5), '09:30'); assert.equal(L.clock(24), '00:00'); assert.equal(L.threatLevel({}).word, 'Quiet'); assert.equal(L.threatLevel({ awakeNear: 3 }).word, 'Stirring'); assert.equal(L.threatLevel({ awakeNear: 12, agit: 1 }).word, 'Swarming');
  assert.deepEqual(L.vitals({}), []); assert.equal(L.vitals({ hp: 20, food: 3, bleed: 1 })[0].id, 'bleed');
});
test('weapons: magazine, fire rate, modes, reload and eating', () => {
  const h = new Hands(), inv = [['carbine', 1, { mag: 30 }], ['beans', 1]]; h.equip(0, inv); h.cool = 0; const o = { fire: true, pressed: false, ammo: 30, reserve: 30, stamina: 100 };
  let shots = 0; for (let i = 0; i < 60; i++) shots += h.update(1 / 60, { ...o, pressed: i === 0 }).filter(e => e.k === 'shot').length; assert.ok(shots >= 10 && shots <= 12, `${shots} rounds in 1 s at 680 rpm`);
  h.toggleMode(); shots = 0; for (let i = 0; i < 60; i++) shots += h.update(1 / 60, { ...o, pressed: i === 0 }).length; assert.ok(shots <= 1); assert.equal(h.update(1, { ...o, pressed: true, ammo: 0 })[0].k, 'reload'); assert.ok(h.reload(0, 30)); assert.ok(!h.reload(0, 30));
  h.equip(1, inv); h.cool = 0; let used = 0; for (let i = 0; i < 90; i++) used += h.update(1 / 60, o).filter(e => e.k === 'use').length; assert.equal(used, 1);
});
test('aim converges on the body under the crosshair, not the wall behind it', () => {
  const p = street(); p.yaw = 0; p.pitch = 0; for (let i = 0; i < 60; i++) p.camera(1 / 60); const c = p.camera(1 / 60), t = 9; const body = { x: c.x + c.dir[0] * t, z: c.z + c.dir[2] * t, y: p.y, h: 1.8, r: .4 };
  const a = aimPoint(world, c, [body]); assert.equal(a.hit, body); assert.equal(aimPoint(world, c, [{ ...body, x: body.x + 2 }]).hit, null);
});
test('targets: a door in front of you beats nothing, a loot pile names itself', () => {
  const { n, d } = exterior(EDGE.DOOR), p = fresh(), x = world.worldX(n), z = world.worldZ(n); p.place(x, world.nodeY(n, x, z), z); p.yaw = faceDir(d); p.pitch = -.15; for (let i = 0; i < 90; i++) p.camera(1 / 60);
  const args = { world, sync, player: p, cam: p.camera(1 / 60), loot: new Map(), corpses: new Map(), actors: new Map(), hands: new Hands(), inv: [] }; const t = findTarget(args); assert.equal(t.kind, 'door'); assert.equal(t.verb, 'Open');
});
test('net: joins with the saved token, routes messages, reconnects after a drop', async () => {
  const socks = []; class WS { constructor() { this.readyState = 1; this.sent = []; socks.push(this); setTimeout(() => this.onopen(), 0); } send(s) { this.sent.push(JSON.parse(s)); } close() { this.onclose({ code: 1000 }); } }
  const got = [], net = new Net('ws://x', { name: 'A', WS, on: (t, m) => got.push([t, m]) }); net.connect(); await new Promise(r => setTimeout(r, 5)); assert.equal(socks[0].sent[0].t, 'join'); assert.equal(net.send('state'), false, 'nothing before welcome');
  socks[0].onmessage({ data: JSON.stringify({ t: 'welcome', id: 4 }) }); assert.ok(net.send('reload')); assert.ok(got.some(g => g[0] === 'welcome')); socks[0].onclose({ code: 1006 }); assert.ok(got.some(g => g[0] === 'status' && g[1].state === 'lost')); await new Promise(r => setTimeout(r, 800)); assert.equal(socks.length, 2); net.close();
});
test('the camera never leaves the room through a window', () => {
  const { n, d } = exterior(EDGE.WINDOW), p = fresh(), x = world.worldX(n), z = world.worldZ(n); p.place(x, world.nodeY(n, x, z), z);
  p.yaw = faceDir((d + 2) % 4); for (let i = 0; i < 60; i++) { const c = p.camera(1 / 60); assert.equal(world.bOf[world.groundCell(c.x, c.z)], world.bOf[n], `camera outside at frame ${i}`); }
});
