// Answers from the JavaScript code that the Godot port must reproduce: protocol frames and World queries (heights, nodes, collision, sight).
// usage: node tools/godot-fixtures.mjs   -> godot/tests/fixtures/. Godot checks them with: godot --headless --path godot --script res://tests/run_tests.gd
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { World } from '../shared/world.js';
import { RNG } from '../shared/rng.js';
import { encodeZombies, encodeActors, decodeZombies, decodeActors } from '../shared/protocol.js';
import { WORLD_SEED, N, HALF, FLOOR_H } from '../shared/constants.js';

export function fixtures(seed = WORLD_SEED) {
  const w = new World(seed), r = new RNG(4242), f = v => +v.toFixed(5);
  const zs = Array.from({ length: 40 }, (_, i) => ({ id: i * 37, x: r.range(-700, 700), y: r.range(0, 90), z: r.range(-700, 700), yaw: r.range(0, 6.28), state: i % 10, type: i % 3, speed: r.range(0, 5), flags: i % 8 }));
  const zbuf = encodeZombies(123.25, zs.length, true, i => zs[i]); const zdec = []; decodeZombies(zbuf, (...a) => zdec.push(a.map(f)));
  const as = Array.from({ length: 6 }, (_, i) => ({ id: 1000 + i, x: r.range(-700, 700), y: r.range(0, 90), z: r.range(-700, 700), yaw: r.range(0, 6.28), pitch: r.range(-1.2, 1.2), anim: i, flags: i * 3, held: i, hp: 20 * i - 3, speed: r.range(0, 6) }));
  const abuf = encodeActors(77.5, as), adec = decodeActors(abuf).list.map(a => [a.id, a.x, a.y, a.z, a.yaw, a.pitch, a.anim, a.flags, a.held, a.hp, a.speed].map(f));
  // points outdoors, and inside buildings on every floor
  const pts = [];
  for (let i = 0; i < 150; i++) { const x = r.range(-760, 760), z = r.range(-760, 760); pts.push([x, w.heightAt(x, z) + 1, z]); }
  for (const b of w.buildings.slice(0, 60)) for (let fl = 0; fl < b.floors; fl++) { const x = b.x - HALF + r.range(0.6, b.w - 0.6), z = b.z - HALF + r.range(0.6, b.d - 0.6); pts.push([x, b.baseY + fl * FLOOR_H + 0.2, z]); }
  const q = pts.map(([x, y, z]) => {
    const n = w.nodeAt(x, z, y), e = { x, z, node: n }, dx = r.range(-3, 3), dz = r.range(-3, 3); w.move(e, dx, dz);
    const x1 = x + r.range(-40, 40), z1 = z + r.range(-40, 40), y1 = y + r.range(-6, 10);
    return { p: [x, y, z].map(f), height: f(w.heightAt(x, z)), node: n, nodeY: f(w.nodeY(n, x, z)), cell: [w.cellX(n), w.cellZ(n)], floor: w.floorOf(n), nb: [0, 1, 2, 3].map(d => w.neighbor(n, d)), pass: [0, 1, 2, 3].map(d => w.canPass(n, d)),
      move: { d: [dx, dz].map(f), to: [e.x, e.z].map(f), node: e.node }, ray: { to: [x1, y1, z1].map(f), f: f(w.raycast(x, y, z, x1, y1, z1)) } };
  });
  return { zbuf, abuf, expect: { seed, zombies: { time: 123.25, full: true, list: zdec }, actors: { time: 77.5, list: adec }, queries: q } };
}

if (process.argv[1] && path.resolve(process.argv[1]) === fileURLToPath(import.meta.url)) {
  const out = path.join(path.dirname(fileURLToPath(import.meta.url)), '..', 'godot', 'tests', 'fixtures'), fx = fixtures(); fs.mkdirSync(out, { recursive: true });
  fs.writeFileSync(path.join(out, 'zombies.bin'), Buffer.from(fx.zbuf)); fs.writeFileSync(path.join(out, 'actors.bin'), Buffer.from(fx.abuf)); fs.writeFileSync(path.join(out, 'expect.json'), JSON.stringify(fx.expect));
  console.log(`fixtures: ${fx.expect.queries.length} world queries -> ${out}`);
}
