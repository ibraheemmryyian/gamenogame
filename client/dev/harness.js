// Render harness: window.hush.scene(name) poses a view, .shot() renders n frames. ?q=high&live=1
import * as THREE from 'three';
import { World } from '../../shared/world.js';
import { N, HALF, ZS, ZT, EDGE, NF, DX, DZ } from '../../shared/constants.js';
import { encodeZombies } from '../../shared/protocol.js';
import { loadAssets } from '../src/assets.js';
import { GameRenderer } from '../src/render/index.js';
import { SCENES } from './scenes.js';
const P = new URLSearchParams(location.search), canvas = document.getElementById('c'), T0 = performance.now();
const world = new World(1337), t1 = performance.now();
const tmp = new THREE.WebGLRenderer({ canvas: document.createElement('canvas') }); let assets; // assets only need a renderer for caps
{ const f = tmp.initTexture; tmp.initTexture = () => {}; assets = await loadAssets(tmp, () => {}); tmp.dispose(); }
const t2 = performance.now(), R = new GameRenderer(canvas, world, assets, { quality: P.get('q') || 'high' }), t3 = performance.now();
const gl = R.r.getContext(), ext = gl.getExtension('WEBGL_debug_renderer_info');
console.log('GPU ' + gl.getParameter(ext ? ext.UNMASKED_RENDERER_WEBGL : gl.RENDERER)); console.log(`world ${Math.round(t1 - T0)} ms, assets ${Math.round(t2 - t1)} ms, renderer ${Math.round(t3 - t2)} ms`);
// ---- a small fake server: zombies walk about, 10 Hz packets
const sim = { z: [], t: 0, acc: 0, actors: [] };
function spawn(cx, cz, r, n, o = {}) { let s = 7 + sim.z.length; const rnd = () => (s = Math.imul(s, 48271) % 2147483647, (s & 0xffffff) / 0xffffff); let tries = 0; while (n > 0 && tries++ < 60000) { const a = rnd() * 6.283, d = Math.sqrt(rnd()) * r, x = cx + Math.cos(a) * d * (o.ax || 1), z = cz + Math.sin(a) * d * (o.az || 1), nd = world.nodeAt(x, z, o.y ?? -1e9); if (world.flags[nd] & NF.BLOCKED) continue; if (!o.indoor && world.bOf[nd] >= 0) continue; const k = rnd(); sim.z.push({ id: sim.z.length + 1, x, z, node: nd, y: world.nodeY(nd, x, z), yaw: o.yaw !== undefined ? o.yaw + (rnd() - .5) * 1.2 : rnd() * 6.283, state: o.state ?? ZS.WANDER, type: k < .04 ? ZT.CRAWLER : k < .3 ? ZT.RUNNER : ZT.WALKER, speed: o.speed ?? (k < .3 ? 0 : 1 + rnd() * .5), flags: 0, tx: o.tx, tz: o.tz }); n--; } }
function step(dt) { for (const z of sim.z) { if (z.state === ZS.DEAD) continue;
    if (z.fall) { const f = z.fall; f.t += dt; f.vy -= 9.8 * dt; z.x += f.dx * dt; z.z += f.dz * dt; const n = world.nodeAt(z.x, z.z, -1e9), g = world.nodeY(n, z.x, z.z); z.y = Math.max(g, z.y + f.vy * dt); if (z.y <= g) { f.land ??= f.t; f.dx = f.dz = 0; const u = f.t - f.land; z.state = u < .9 ? ZS.FALL : ZS.GETUP; if (u > 2.6) { z.fall = null; z.node = n; z.state = ZS.CHASE; } } z.v = 0; continue; } if (z.tx !== undefined) z.yaw = Math.atan2(z.tx - z.x, z.tz - z.z) + Math.sin(z.id * 3.1 + sim.t * .5) * .3; else if (z.speed) z.yaw += Math.sin(sim.t * .3 + z.id) * dt * .4; const e = { x: z.x, z: z.z, node: z.node }; world.move(e, Math.sin(z.yaw) * z.speed * dt, Math.cos(z.yaw) * z.speed * dt); const v = Math.hypot(e.x - z.x, e.z - z.z) / dt; if (v < z.speed * .3) z.yaw += 1.2 * dt * 5; z.x = e.x; z.z = e.z; z.node = e.node; z.y = world.nodeY(z.node, z.x, z.z); z.v = v; } }
function tick(dt) { sim.t += dt; sim.acc += dt; if (sim.z.length && sim.acc >= .1) { step(sim.acc); sim.acc = 0; R.applyZombies(encodeZombies(sim.t, sim.z.length, true, i => { const z = sim.z[i]; return { ...z, speed: z.v || 0 }; })); } if (sim.onTick) sim.onTick(dt, sim); }
import { ITEMS } from '../../shared/items.js';
const ctx = { items: ITEMS, R, world, assets, sim, spawn, THREE, HALF, N, ZS, ZT, EDGE, NF, DX, DZ };
let manual = 0; R._now = () => manual;
const tq = gl.getExtension('EXT_disjoint_timer_query_webgl2'); let gpuQ = [], gpuT = [], rec = null;
const frame = dt => { manual += dt; const t0 = performance.now(); tick(dt); const t1 = performance.now(); let q = null; if (rec && tq && gpuQ.length < 8) { q = gl.createQuery(); gl.beginQuery(tq.TIME_ELAPSED_EXT, q); } R.render(dt); if (q) { gl.endQuery(tq.TIME_ELAPSED_EXT); gpuQ.push(q); } if (rec) { rec.net.push(t1 - t0); rec.ren.push(performance.now() - t1); while (gpuQ.length && gl.getQueryParameter(gpuQ[0], gl.QUERY_RESULT_AVAILABLE)) { const z = gpuQ.shift(); gpuT.push(gl.getQueryParameter(z, gl.QUERY_RESULT) / 1e6); gl.deleteQuery(z); } } };
window.hush = {
  ctx, scenes: Object.keys(SCENES),
  async scene(name, o = {}) { sim.z = []; sim.onTick = null; R.horde.live?.clear(); R.horde.corpses?.clear(); for (const id of [...R.actors.bodies.keys()]) R.removeCorpse(id); for (const id of [...R.structs.all.keys()]) R.structs.remove(id, true); R.ghost(null); R.setFlashlight(false); if (R.actors.list.size) R.applyActors([], sim.t); const s = SCENES[name]; R.freeCam = null; R.local = null; const res = await s(ctx, o); return res || null; },
  /** settle: run frames in simulated time and leave the last one on screen */
  async settle(n = 40, dt = 1 / 30) { for (let i = 0; i < n; i++) { frame(dt); if (i % 8 === 7) await new Promise(r => setTimeout(r)); } gl.finish(); return R.stats(); },
  grab() { frame(1 / 60); return canvas.toDataURL('image/jpeg', .9); },
  /** real-time loop, returns frame time percentiles, plus GPU-bound time from forced finishes */
  async bench(sec = 6) { rec = { net: [], ren: [] }; gpuT = []; const t = []; let last = performance.now(); const end = last + sec * 1000; const cpu = []; await new Promise(done => { const f = now => { const a = performance.now(); t.push(a - last); const dt = (a - last) / 1000; last = a; frame(Math.min(.1, dt)); cpu.push(performance.now() - a); a < end ? requestAnimationFrame(f) : done(); }; requestAnimationFrame(f); }); const pc = (a, p) => +[...a].sort((x, y) => x - y)[Math.floor((a.length - 1) * p)].toFixed(2); t.splice(0, 10); cpu.splice(0, 10); const s = R.stats(); const g = gpuT.slice(10), rr = rec.ren.slice(10), nn = rec.net.slice(10); rec = null; return { frames: t.length, gpu50: g.length ? pc(g, .5) : -1, gpu95: g.length ? pc(g, .95) : -1, render50: pc(rr, .5), render95: pc(rr, .95), net95: pc(nn, .95), avg: +(t.reduce((q, v) => q + v, 0) / t.length).toFixed(2), p50: pc(t, .5), p95: pc(t, .95), p99: pc(t, .99), cpu50: pc(cpu, .5), cpu95: pc(cpu, .95), ...s }; },
};
if (P.get('live')) { await window.hush.scene(P.get('s') || Object.keys(SCENES)[0]); let last = performance.now(); const l = () => { const n = performance.now(); frame(Math.min(.1, (n - last) / 1000)); last = n; document.getElementById('s').textContent = JSON.stringify(R.stats()); requestAnimationFrame(l); }; l(); }
window.ready = true;
