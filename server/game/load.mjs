// Load check: one real server process and 8 scripted clients. Run it alone, other work on the machine distorts it.
//   node server/game/load.mjs [hospital|downtown] [seconds] [scratchDir] [port]     PROF=1 writes a CPU profile into scratchDir
// hospital: everyone fires in the street below it. downtown: the same eight spread over the whole city, which wakes far more of it.
import { fork } from 'node:child_process'; import fs from 'node:fs'; import os from 'node:os'; import path from 'node:path'; import { fileURLToPath } from 'node:url';
import WebSocket from 'ws'; import { Horde } from '../sim/horde.js'; import { makeSim, spawn, teleport, give } from './testkit.mjs'; import { Store } from './persist.js'; import { HALF, TICK_HZ } from '../../shared/constants.js';
const mode = process.argv[2] || 'hospital', secs = Number(process.argv[3] || 50), base = path.resolve(process.argv[4] || path.join(os.tmpdir(), 'hush-load')), port = Number(process.argv[5] || 3151), CLIENTS = 8, dir = path.join(base, 'load-save-' + process.pid);
if (!['hospital', 'downtown'].includes(mode) || !(secs > 0)) throw new Error('usage: load.mjs [hospital|downtown] [seconds] [scratchDir] [port]');
const wait = ms => new Promise(r => setTimeout(r, ms)), say = s => console.log('[load] ' + s), INDEX = fileURLToPath(new URL('../index.js', import.meta.url)); let proc = null; const bots = [];
class Bot {
  constructor(p) { this.token = p.token; this.bytes = 0; this.kind = {}; this.fixes = 0; this.shots = 0; }
  async open() {
    this.ws = new WebSocket(`ws://127.0.0.1:${port}/ws`); this.ws.binaryType = 'arraybuffer'; this.ws.on('message', (d, bin) => this._on(d, bin)); await new Promise((ok, no) => { this.ws.once('open', ok); this.ws.once('error', no); });
    this.ws.send(JSON.stringify({ t: 'join', name: 'bot', token: this.token })); for (let i = 0; i < 400 && !this.pos; i++) await wait(20); if (!this.pos) throw new Error('no welcome'); this.bytes = 0; this.kind = {};
  }
  _on(d, bin) {
    const n = bin ? d.byteLength : d.length, m = bin ? null : JSON.parse(d), k = bin ? 'bin' + new DataView(d).getUint8(0) : m.t; this.bytes += n; this.kind[k] = (this.kind[k] || 0) + n;
    if (k === 'welcome') this.pos = { x: m.you.x, y: m.you.y, z: m.you.z }; else if (k === 'pos') { this.pos = { x: m.x, y: m.y, z: m.z }; this.fixes++; } else if (k === 'shot') this.shots++; else if (k === 'dead') this.died = true;
  }
  act(k, i, firing) {
    const a = i + k / 60, p = this.pos; p.x += Math.sin(a) * .25; p.z += Math.cos(a) * .25; this.ws.send(JSON.stringify({ t: 'state', ...p, yaw: a, pitch: 0, mv: 3, seq: k }));
    if (firing) this.ws.send(JSON.stringify({ t: 'fire', o: [p.x, p.y + 1.6, p.z], d: [Math.sin(a), 0, Math.cos(a)], seed: k }));
  }
}
try {
  const sim = makeSim({ npcs: true, Horde }), C = sim.world.city, H = sim.world.buildings.find(b => b.type === 'hospital'), P = [];
  for (let i = 0; i < CLIENTS; i++) {
    const p = spawn(sim, 'bot' + i), col = i % 4, row = i >> 2, x = mode === 'hospital' ? H.x + H.w / 2 + (col - 1.5) * 8 : C.x0 + C.size * (.2 + col * .2), z = mode === 'hospital' ? H.z + H.d + 7 + row * 4 : C.z0 + C.size * (.3 + row * .4);
    teleport(sim, p, x - HALF, z - HALF); p.inv.fill(null); give(p, ['carbine', 1, { mag: 30 }], ['ammo_556', 900]); p.slot = 0; p.hp = 1e6; p.food = 39; P.push(p); // hungry on purpose: healing would clamp hp back to 100 and the bots would die
  }
  await new Store(dir).save(sim.serialize());
  proc = fork(INDEX, [], { env: { ...process.env, PORT: String(port), SAVE_DIR: dir }, execArgv: process.env.PROF ? ['--cpu-prof', '--cpu-prof-dir=' + base] : [], stdio: ['ignore', 'ignore', 'inherit', 'ipc'] }); await new Promise((ok, no) => { proc.once('message', ok); proc.once('exit', c => no(new Error('server exited with ' + c))); });
  const health = async () => (await fetch(`http://127.0.0.1:${port}/health`)).json();
  for (const p of P) { const b = new Bot(p); bots.push(b); await b.open(); } const t0 = Date.now(); let k = 0, H1;
  const drive = setInterval(() => { k++; bots.forEach((b, i) => b.act(k, i, k > TICK_HZ * 2)); }, 1000 / TICK_HZ);
  while (Date.now() - t0 < secs * 1000) { await wait(Math.min(10000, secs * 1000 - (Date.now() - t0))); H1 = await health(); say(`${Math.round((Date.now() - t0) / 1000)} s: tick avg ${H1.tick.avg} p99 ${H1.tick.p99} max ${H1.tick.max} ms, late ${H1.tick.late}, awake ${H1.awake}, chasing ${H1.horde.chasing}, dead ${H1.horde.dead}, load step ${H1.horde.load}, horde ${H1.horde.tickMs.toFixed(1)} ms`); }
  clearInterval(drive); const T = (Date.now() - t0) / 1000, kb = bots.map(b => b.bytes / T / 1024), sum = {}; for (const b of bots) for (const [q, n] of Object.entries(b.kind)) sum[q] = (sum[q] || 0) + n / T / 1024 / CLIENTS;
  say(`bandwidth per client: avg ${(kb.reduce((a, b) => a + b, 0) / CLIENTS).toFixed(0)} KB/s, highest ${Math.max(...kb).toFixed(0)} KB/s`); say('by message: ' + Object.entries(sum).sort((a, b) => b[1] - a[1]).slice(0, 8).map(([q, n]) => `${q} ${n.toFixed(1)}`).join(', '));
  say(`corrections ${bots.map(b => b.fixes).join(' ')}, shots seen ${bots[0].shots}, deaths ${bots.filter(b => b.died).length}, tick errors ${H1.tick.errors}, skipped snapshots ${H1.net.skipped}, rss ${H1.rssMb} MB`);
} finally {
  for (const b of bots) b.ws?.terminate(); if (proc && proc.exitCode === null) { const gone = new Promise(r => proc.once('exit', r)); proc.send('shutdown'); await gone; } fs.rmSync(dir, { recursive: true, force: true });
}
