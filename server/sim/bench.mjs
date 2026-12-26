// node server/sim/bench.mjs [seconds] [pistol|rifle] [count] [flow|noflow] - tick statistics while a crowd converges on the hospital.
// pistol wakes the district (about 2500), rifle the city (about 4000). count: population (default the real one, about 6500).
// noflow keeps every zombie an individual (no swarm.js), to compare. Run it alone: parallel load distorts it.
import { World } from '../../shared/world.js'; import { NOISE } from '../../shared/noise.js'; import { WORLD_SEED, ZS } from '../../shared/constants.js';
import { Horde } from './horde.js';
const secs = +(process.argv[2] || 60), kind = process.argv[3] || 'pistol', count = +process.argv[4] || undefined, fluid = process.argv[5] !== 'noflow', w = new World(WORLD_SEED); let t = performance.now(); const ev = {}; const h = new Horde(w, { seed: 1, count, fluid, on: k => { ev[k] = (ev[k] || 0) + 1; } });
console.log(`horde: ${h.count} zombies, built in ${(performance.now() - t).toFixed(0)} ms, heap ${(process.memoryUsage().rss / 1e6).toFixed(0)} MB rss`);
const b = w.buildings.find(q => q.type === 'hospital'), x = w.worldX(b.x + 26), z = w.worldZ((b.z + b.d + 6) * 1536), ax = x, az = z, node = w.groundCell(ax, az);
const actor = { id: 1, x: ax, y: w.nodeY(node, ax, az), z: az, node, hp: 100, crouch: false, speed: 3, alive: true, visible: true, light: 0 }, all = [], hot = []; let load = 0;
const steady = Array.from({ length: 200 }, () => h.tick(0.05, 0, [actor]) || h.lastMs).slice(100);
const line = (name, L) => { const s = [...L].sort((a, b) => a - b), q = p => s[Math.min(s.length - 1, Math.floor(s.length * p))].toFixed(2); console.log(`${name.padEnd(26)} n=${L.length} avg ${(L.reduce((a, b) => a + b, 0) / L.length).toFixed(2)} p50 ${q(0.5)} p95 ${q(0.95)} p99 ${q(0.99)} max ${q(1)}`); };
for (let i = 0; i < secs * 20; i++) {
  const T = i / 20; if (i % 40 === 0) h.noise(actor.x, actor.y, actor.z, NOISE[kind], { kind, node: actor.node, srcActor: 1 });
  actor.x = ax + Math.sin(T * 0.3) * 8; actor.node = w.groundCell(actor.x, az); actor.y = w.nodeY(actor.node, actor.x, az);
  h.tick(0.05, T, [actor]); all.push(h.lastMs); load = Math.max(load, h.load); const s = i % 20 ? null : h.stats(); if (h.lastAwake >= 1500) hot.push(h.lastMs); if (s) h.lastAwake = s.awake;
  if (i % 200 === 199) { const q = h.stats(); let climb = 0; for (let k = 0; k < h.count; k++) if (h.state[k] === ZS.CLIMB) climb++; console.log(`t=${T.toFixed(0)}s awake ${q.awake} chasing ${q.chasing} flowing ${q.fluid} dead ${q.dead} fields ${q.fields} climbing ${climb}`); }
}
line('idle (player outside)', steady); line('whole run', all); if (hot.length) line('awake >= 1500', hot); else console.log('never reached 1500 awake');
console.log(`governor: highest load step ${load} (0 = nobody was made to think less often)`); console.log('events', JSON.stringify(ev));
