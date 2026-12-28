// Answers from the web client's own code that unreal/Source/Z1/Player/Rules must reproduce:
//  player_web.txt   the scripted scenario unreal/Tests/player_scenario.txt, on a small made-up world
//  player_map.txt   walks, jumps, window climbs, cameras and aim on the real map
// usage: node tools/unreal-fixtures-player.mjs <outDir>   (unreal/Tests/player_test.cpp runs this)
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { N, HALF, EDGE, NF, DAY_SECONDS, ZS, WORLD_SEED, FLOOR_H } from '../shared/constants.js';
import { ITEMS } from '../shared/items.js';
import { ANIM, AF } from '../shared/protocol.js';
import { World } from '../shared/world.js';
import { RNG } from '../shared/rng.js';
import { Player, Hands, aimPoint, dirTo, rightOf, lookDir, MV } from '../client/src/player.js';

const root = path.join(path.dirname(fileURLToPath(import.meta.url)), '..');
const outDir = process.argv[2];
if (!outDir) throw new Error('usage: node tools/unreal-fixtures-player.mjs <outDir>');
const clamp = (v, a, b) => v < a ? a : v > b ? b : v;
const f = v => ' ' + Number(v).toFixed(9);
let clock = 0;
Object.defineProperty(globalThis, 'performance', { value: { now: () => clock * 1000 }, configurable: true });
// ---- web side: the same made-up world
const BW = EDGE.WINDOW_BROKEN;
class TestWorld {
  constructor() { this.windowNode = (5 + HALF) * N + HALF; this.edges = {}; this.setWindow(BW); this.timber = null; this.cars = []; this.treeAt = new Map(); }
  setWindow(k) { this.kind = k; this.edges[this.windowNode * 4 + 2] = k; this.edges[(this.windowNode + N) * 4] = k; }
  groundCell(x, z) { const cx = Math.min(N - 1, Math.max(0, Math.floor(x + HALF))), cz = Math.min(N - 1, Math.max(0, Math.floor(z + HALF))); return cz * N + cx; }
  nodeAt(x, z) { return this.groundCell(x, z); }
  edge(n, d) { return this.edges[n * 4 + d] || 0; }
  cellX(n) { return n % N; } cellZ(n) { return n / N | 0; }
  worldX(n) { return this.cellX(n) + .5 - HALF; } worldZ(n) { return this.cellZ(n) + .5 - HALF; }
  neighbor(n, d) { const x = this.cellX(n) + [0, 1, 0, -1][d], z = this.cellZ(n) + [-1, 0, 1, 0][d]; return x < 0 || z < 0 || x >= N || z >= N ? -1 : z * N + x; }
  heightAt(x, z) { return (z > 10 ? (z - 10) * 0.4 : 0) + (x < -10 ? -1.5 : 0); }
  nodeY(n, x, z) { return this.heightAt(x, z); }
  groundAt(n, x, z) { return this.heightAt(x, z); }
  move(e, dx, dz, r) {
    const z0 = e.z; e.x += dx; e.z += dz; if (e.x > 8 - r) e.x = 8 - r;
    if (this.edge(this.windowNode, 2) !== BW && e.x >= 0 && e.x < 1) { if (z0 < 6 && e.z > 6 - r) e.z = 6 - r; if (z0 > 6 && e.z < 6 + r) e.z = 6 + r; }
    e.node = this.groundCell(e.x, e.z);
  }
  raycast(x0, y0, z0, x1) { return x0 < 8 && x1 > 8 ? (8 - x0) / (x1 - x0) : 1; }
}
const world = new TestWorld();
world.bOf = new Proxy({}, { get: () => -1 }); world.ramp = new Proxy({}, { get: () => 0 });
world.flags = new Proxy({}, { get: (_, n) => world.worldX(+n) > 4 ? NF.WATER : 0 });

// ---- web side: the real methods of main.js on a stand-in app (drawing, sound and menus do nothing)
const main = fs.readFileSync(path.join(root, 'client/src/main.js'), 'utf8').split('\n');
function method(name) {
  const at = main.findIndex(l => l.startsWith(`  ${name}(`)); if (at < 0) throw new Error(`main.js has no ${name}()`);
  const out = []; let depth = 0;
  for (let i = at; i < main.length; i++) { out.push(main[i]); for (const c of main[i]) depth += c === '{' ? 1 : c === '}' ? -1 : 0; if (!depth) break; }
  return out.join('\n');
}
const deps = { ITEMS, ANIM, AF, ZS, MV, aimPoint, dirTo, rightOf, lookDir, DAY_SECONDS, clamp, innerHeight: 900, innerWidth: 1600 };
const names = ['you', 'equip', 'useItem', 'reload', 'action', 'playFrame', 'anim', 'wallAhead', 'swung', 'meleeYaw', 'act', 'hitmark'];
const methods = new Function(...Object.keys(deps), `return ({ ${names.map(method).join(',\n')} });`)(...Object.values(deps));
const noop = () => new Proxy(function () {}, { get: (_, k) => k === Symbol.toPrimitive ? () => 0 : noop(), apply: () => noop() });
const stub = over => new Proxy(over, { get: (o, k) => k in o ? o[k] : noop() });

let rnd = 1; Math.random = () => { rnd = (Math.imul(rnd, 1103515245) + 12345) >>> 0; return (rnd >>> 8) / 16777216; };
let app, keys, bodies, inv, out;
function newApp() {
  rnd = 1; world.setWindow(BW); inv = Array(8).fill(null); keys = {}; bodies = [];
  app = Object.assign(Object.create(methods), {
    world, t: 0, ammo: 0, shotAt: -9, animT: {}, busy: null, sendT: 0, seq: 0, slowT: 1e9, cam: null, pressed: false, target: null,
    settings: { fov: 70, sens: 1, invert: false }, player: new Player({ world, structAtCell: () => null }), hands: new Hands(),
    state: { phase: 'play', dead: false, hour: 9, id: 1, zeds: new Map(), actors: new Map(), you: { inv: inv.slice(), slot: -1, stamina: 100, weight: 0, reserve: 0 } },
    input: { enabled: true, active: true, aim: false, fire: false, lx: 0, ly: 0, has: k => !!keys[k], takeLook() { return [this.lx, this.ly]; } },
    send: (t, b = {}) => out.push('M ' + JSON.stringify({ t, ...b })),
    toast() {}, ownNoise() {}, tags: () => [], body(e) { if (e.k === 'land' && e.v > 8) app.player.shake += .8; }, targets() {}, slow() {}, saveSettings() {}, sound() {},
    renderer: stub({ muzzleWorld: () => null }), audio: stub({}), hud: stub({ chat: { classList: { contains: () => false } } }),
    ui: stub({ panel: false, settings: { open: false }, book: { open: false, refresh() {} }, talk: { open: false }, trade: { open: false } }),
    timber: stub({ busy: false, slow: 0, strike: () => false, enemyNear: () => false, action: () => false, equip() {}, update() {} }),
    plan: { def: null }, events: { update() {} }, hordeSum: { awakeNear: 0, awake: 0 },
  });
}
const clone = v => JSON.parse(JSON.stringify(v));
const web = [];
const viewSrc = fs.readFileSync(path.join(root, 'client/src/render/viewmodel.js'), 'utf8').replace(/^import .*$/gm, '').replace(/^export /gm, '');
class V3 { constructor(x = 0, y = 0, z = 0) { this.set(x, y, z); } set(x, y, z) { this.x = x; this.y = y; this.z = z; return this; } copy(o) { return this.set(o.x, o.y, o.z); } clone() { return new V3(this.x, this.y, this.z); } }
const THREE = { Vector3: V3, Euler: V3, Quaternion: class {} };
const lerp = (a, b, t) => a + (b - a) * t;
const ViewModel = new Function('THREE', 'ITEMS', 'patch', 'clamp', 'lerp', viewSrc + '\nreturn ViewModel;')(THREE, ITEMS, m => m, clamp, lerp);
let view;
function newView() {
  view = Object.assign(Object.create(ViewModel.prototype), {
    R: { camera: { updateMatrixWorld() {} } }, root: { visible: false, updateMatrixWorld() {} }, pivot: { position: new V3(), rotation: new V3() },
    itemId: "~", def: null, kind: "fist", sky: { value: 1 }, tip: .3, top: .05, sway: [0, 0], lastYaw: null, lastPitch: 0, kick: 0, kickV: 0, jolt: 0, joltV: 0, equipT: 1, blockS: 0, runS: 0, aimS: 0, lastShot: -9,
    poseP: new V3(), poseE: new V3(), fistL: new V3(),
    _arms() {},
    _setItem(id) { this.itemId = id; this.def = id ? ITEMS[id] : null; const d = this.def; this.kind = !d ? 'fist' : d.kind === 'weapon' ? (d.hands === 1 ? 'short' : 'long') : d.kind === 'melee' ? (d.reach < 1.8 ? 'stab' : 'melee') : d.build || d.kind === 'tool' ? 'melee' : 'hold'; this.equipT = 0; },
  });
}

for (const line of fs.readFileSync(path.join(root, 'unreal/Tests/player_scenario.txt'), 'utf8').split('\n')) {
  const a = line.trim().split(/\s+/), c = a[0]; if (!c || c[0] === '#') continue; web.push('# ' + line.replace(/\r$/, '')); out = web;
  const n = a.slice(1).map(Number), s = app?.state, p = app?.player;
  switch (c) {
    case 'new': newApp(); break;
    case 'view-new': newView(); break;
    case 'view': {
      const [item, t, yaw, pitch, aim, run, bob, bobPh, shotAt, swingAt, swingDur, reload, use, block, dt] = [a[1] === '-' ? null : a[1], ...a.slice(2).map(Number)];
      view.update(dt, { item, t, yaw, pitch, aim, run, bob, bobPh, shotAt, swingAt, swingDur, reload, use, block });
      const q = view.pivot.position, r = view.pivot.rotation, l = view.fistL; web.push('V' + [q.x, q.y, q.z, r.x, r.y, r.z, l.x, l.y, l.z].map(f).join('')); break;
    }
    case 'view-hit': view.hit(n[0]); break;
    case 'inv': inv[n[0]] = a[2] === '-' ? null : [a[2], +a[3], { mag: +a[4], cond: +a[5], ...(+a[6] ? { sup: 1 } : {}), ...(+a[7] ? { ext: 1 } : {}) }]; break;
    case 'you': {
      const m = { inv: clone(inv) }; if (a[2] !== '-') m.slot = +a[2]; if (a[3] !== '-') m.ammo = +a[3];
      const sl = m.slot ?? s.you.slot, d = sl >= 0 && inv[sl] ? ITEMS[inv[sl][0]] : null; m.reserve = d?.ammo ? inv.reduce((q, x) => q + (x?.[0] === d.ammo ? x[1] : 0), 0) : 0;
      app.you(m, !!n[0]); break;
    }
    case 'stamina': s.you.stamina = n[0]; break;
    case 'weight': s.you.weight = n[0]; break;
    case 'yaw': p.yaw = n[0]; break;
    case 'pitch': p.pitch = n[0]; break;
    case 'window': world.setWindow(n[0]); break;
    case 'equip': if (!s.dead) app.equip(n[0]); break;
    case 'reload': if (!s.dead) app.reload(); break;
    case 'use': if (!s.dead) app.useItem(n[0]); break;
    case 'wheel': app.action('wheel', n[0]); break;
    case 'jump': app.action('jump'); break;
    case 'crouch': app.action('crouch'); break;
    case 'viewtoggle': app.action('view'); break;
    case 'shoulder': app.action('shoulder'); break;
    case 'light': app.action('light'); break;
    case 'mode': app.action('mode'); break;
    case 'empty': app.action('hands'); break;
    case 'nobodies': s.zeds.clear(); break;
    case 'body': s.zeds.set(n[0], { x: n[1], y: n[2], z: n[3], type: 0, state: 0 }); break;
    case 'pos': p.place(n[0], n[1], n[2], false); break;
    case 'hurt': p.shake = Math.min(2.2, p.shake + n[0] / 14); app.busy = null; break;
    case 'hitmark': app.hitmark({ head: !!n[0], kill: !!n[1], melee: !!n[2] }); break;
    case 'dead': s.dead = true; app.busy = null; break;
    case 'spawn': s.dead = false; app.you({ inv: clone(inv), slot: -1, stamina: 100 }, true); p.crouch = false; p.place(n[0], n[1], n[2]); p.yaw = n[3]; break;
    case 'frames': {
      const [count, dt, mx, mz, sprint, aim, fire, press, lx, ly] = n;
      for (let i = 0; i < count; i++) {
        keys = { right: mx > 0, left: mx < 0, forward: mz > 0, back: mz < 0, sprint: !!sprint };
        Object.assign(app.input, { aim: !!aim, fire: !!fire, lx, ly }); app.pressed = !!press && i === 0;
        app.t += dt; clock = app.t; app.playFrame(dt);
        const q = app.player, k = app.cam, h = app.hands;
        web.push('S' + [q.x, q.y, q.z, q.yaw, q.pitch, q.vx, q.vz, q.grounded ? 1 : 0, q.mv, q.bobPh, k.x, k.y, k.z, k.pitch, k.fov, k.firstPerson ? 1 : 0, app.ammo, h.spread, h.cool, h.reloadT, app.anim(), app.state.you.stamina, app.wallAhead(k)].map(f).join(''));
      }
      break;
    }
    default: throw new Error('unknown command: ' + c);
  }
}

fs.writeFileSync(path.join(outDir, 'player_web.txt'), web.join('\n') + '\n');

// ---- the real map: random walking with the real Player, camera and aim
const map = new World(WORLD_SEED), r = new RNG(77), rows = [];
const player = new Player({ world: map, structAtCell: () => null });
// climbing needs broken windows: break a good share of them, and tell the C++ side which
for (const b of map.buildings) for (let z = 0; z < b.d; z++) for (let x = 0; x < b.w; x++) {
  const n = map.bnode(b, 0, x, z);
  for (let d = 0; d < 4; d++) if (map.edge(n, d) === EDGE.WINDOW && r.next() < .6) { map.setEdge(n, d, EDGE.WINDOW_BROKEN); rows.push(`e ${n} ${d} ${EDGE.WINDOW_BROKEN}`); }
}
const q = v => +v.toFixed(6);
const starts = [[-466, 192], [0, 0], [40, -30], [-516, 192], [300, 300]];
for (let i = 0; i < 90; i++) { const b = r.pick(map.buildings); starts.push([q(b.x - HALF + r.range(.6, b.w - .6)), q(b.z - HALF + r.range(.6, b.d - .6)), b.baseY + r.int(0, b.floors - 1) * FLOOR_H + .2]); }
const count = { frames: 0, vaults: 0 };
for (const [x, z, at] of starts) {
  const y = q(at ?? map.heightAt(x, z)); rows.push(`p ${x} ${y} ${z}`);
  player.place(x, y, z); player.yaw = 0; player.pitch = 0; player.crouch = false; player.vx = player.vz = player.vy = 0;
  player.eye = 1.62; player.stepY = player.kick = player.kickV = player.shake = player.aimT = player.dip = player.bobPh = player.bobA = 0; player.sh = player.shoulder = 1; player.camDist = 2.6; player.tired = false;
  player.view = r.next() < .3 ? 'first' : 'third'; rows.push(`view ${player.view === 'first' ? 1 : 0}`);
  for (let seg = 0; seg < 12; seg++) {
    player.yaw = q(r.range(-3.14, 3.14)); player.pitch = q(r.range(-.6, .5));
    // face a broken window when one is in this cell, so climbing gets tested
    for (let d = 0; d < 4; d++) if (map.edge(player.node, d) === EDGE.WINDOW_BROKEN && r.next() < .8) { player.yaw = q([Math.PI, Math.PI / 2, 0, -Math.PI / 2][d]); break; }
    const mx = r.int(-1, 1), mz = r.next() < .8 ? 1 : -1, sprint = r.next() < .4 ? 1 : 0, aim = r.next() < .15 ? 1 : 0, jump = r.next() < .35 ? 1 : 0;
    if (r.next() < .1) player.crouch = !player.crouch;
    rows.push(`s ${player.yaw} ${player.pitch} ${mx} ${mz} ${sprint} ${aim} ${jump} ${player.crouch ? 1 : 0}`);
    if (jump) player.jump();
    for (let i = 0; i < 24; i++) {
      if (i === 12 && r.next() < .5) { rows.push('j'); player.jump(); }
      clock += 1 / 60; player.step(1 / 60, { mx, mz, sprint: !!sprint, aim: !!aim, stamina: 100, slow: 0 });
      for (const e of player.events.splice(0)) if (e.k === 'vault') count.vaults++;
      const c = player.camera(1 / 60, {}), a = aimPoint(map, c, [], 60);
      rows.push('f' + [clock, player.x, player.y, player.z, player.node, player.grounded ? 1 : 0, c.x, c.y, c.z, c.firstPerson ? 1 : 0, a.t].map(f).join('')); count.frames++;
    }
  }
}
fs.writeFileSync(path.join(outDir, 'player_map.txt'), rows.join('\n') + '\n');
console.log(`player fixtures: ${web.length} scenario lines, ${count.frames} real-map frames, ${count.vaults} window climbs`);

// ---- effects: thrown things bouncing on the real map (render/fx.js) and shots passing close (main.js)
{
  const fx = fs.readFileSync(path.join(root, 'client/src/render/fx.js'), 'utf8');
  const loop = fx.slice(fx.indexOf('for (let i = this.thrown.length - 1'), fx.indexOf('// tracers'));
  if (!loop.startsWith('for (')) throw new Error('fx.js has no thrown-things loop');
  const step = new Function('R', 'dt', loop);
  const map = new World(WORLD_SEED), R = { world: map, scene: { remove() {} } };
  const rng = new RNG(77), between = (a, b) => a + rng.next() * (b - a), out = [];
  const self = { thrown: [], _floor: (x, y, z) => map.nodeY(map.nodeAt(x, z, y), x, z) };
  const houses = map.buildings.slice(0, 40);
  for (let n = 0; n < 120; n++) {
    const b = houses[n % houses.length], x = b.x - HALF + between(-3, b.w + 3), z = b.z - HALF + between(-3, b.d + 3);
    const at = [x, map.heightAt(x, z) + 1.5, z], v = [between(-15, 15), between(-3, 12), between(-15, 15)], molotov = n % 4 === 0, life = molotov ? 4 : between(1, 3);
    const q = { g: { position: { x: at[0], y: at[1], z: at[2] }, rotation: { x: 0, z: 0 } }, v: [...v], t: 0, life, item: molotov ? 'molotov' : 'grenade', rest: false };
    self.thrown.push(q);
    out.push('t' + [molotov ? 1 : 0, ...at, ...v, life].map(f).join(''));
    for (let i = 0; i < 200 && self.thrown.length; i++) {
      step.call(self, R, 1 / 30);
      out.push('f' + [q.g.position.x, q.g.position.y, q.g.position.z, self.thrown.length ? 1 : 0].map(f).join(''));
    }
    self.thrown.length = 0;
  }
  let played = null;
  const whizz = new Function(`return ({ ${method('whizz')} }).whizz;`)();
  for (let n = 0; n < 600; n++) {
    const me = { x: between(-3, 3), y: between(-1, 1), z: between(-3, 3), shake: 0 }, o = [between(-30, 30), between(0, 3), between(-30, 30)];
    const aim = [me.x + between(-3, 3), me.y + 1.5 + between(-2, 2), me.z + between(-3, 3)], l = Math.hypot(aim[0] - o[0], aim[1] - o[1], aim[2] - o[2]), d = [0, 1, 2].map(i => (aim[i] - o[i]) / l), len = between(2, 60), hit = [0, 1, 2].map(i => o[i] + d[i] * len);
    played = null;
    whizz.call({ player: me, audio: { play: (_, at) => { played = at; } } }, { o, d, hit });
    out.push('w' + [me.x, me.y, me.z, ...o, ...d, ...hit, played ? 1 : 0, ...(played ? [played.x, played.y, played.z] : [0, 0, 0])].map(f).join(''));
  }
  fs.writeFileSync(path.join(outDir, 'player_fx.txt'), out.join('\n') + '\n');
}
