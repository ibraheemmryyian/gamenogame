// Answers from the JavaScript rules that the Unreal client's plain C++ (unreal/Source/Z1/Core/Rules) must reproduce.
// usage: node tools/unreal-fixtures.mjs <outDir>   (unreal/Tests/run.sh does this)
import fs from 'node:fs';
import path from 'node:path';
import { World } from '../shared/world.js';
import { RNG, hash32 } from '../shared/rng.js';
import { encodeZombies, encodeActors, encodeSwarm, decodeZombies, decodeActors, decodeSwarm } from '../shared/protocol.js';
import { WORLD_SEED, N, HALF, FLOOR_H, EDGE } from '../shared/constants.js';

const out = process.argv[2];
if (!out) throw new Error('usage: node tools/unreal-fixtures.mjs <outDir>');
fs.mkdirSync(out, { recursive: true });
const w = new World(WORLD_SEED), r = new RNG(4242), f = v => (+v).toFixed(6);
const bytes = a => Buffer.from(a.buffer, a.byteOffset, a.byteLength);
const write = (name, data) => fs.writeFileSync(path.join(out, name), data);

// world data, unpacked
write('height.bin', bytes(w.H));
write('nav.bin', Buffer.concat([bytes(w.edges), bytes(w.flags), bytes(w.ramp), bytes(w.rampStep), bytes(w.bOf)]));
write('buildings.txt', w.buildings.map(b => [b.id, b.type, b.x, b.z, b.w, b.d, b.floors, b.baseY, b.nodeBase].join(' ')).join('\n'));
write('trees.txt', w.trees.map(t => [t.id, t.x, t.y, t.z, t.s].join(' ')).join('\n'));
write('links.txt', [...w.links].map(([k, v]) => `${k} ${v}`).join('\n'));
// road centre lines in game x, z: kind, half width, then the points
write('roads.txt', w.roads.map(o => [o.kind, o.half, o.pts.length, ...o.pts.flatMap(([x, z]) => [x - HALF, z - HALF])].join(' ')).join('\n'));

// frames and what they decode to
const zs = Array.from({ length: 40 }, (_, i) => ({ id: i * 37, x: r.range(-700, 700), y: r.range(0, 90), z: r.range(-700, 700), yaw: r.range(0, 6.28), state: i % 10, type: i % 3, speed: r.range(0, 5), flags: i % 8 }));
const zbuf = Buffer.from(encodeZombies(123.25, zs.length, true, i => zs[i])), zlines = []; decodeZombies(zbuf.buffer.slice(zbuf.byteOffset, zbuf.byteOffset + zbuf.length), (...a) => zlines.push(a.map(f).join(' ')));
write('zombies.bin', zbuf); write('zombies.txt', zlines.join('\n'));
const as = Array.from({ length: 6 }, (_, i) => ({ id: 1000 + i, x: r.range(-700, 700), y: r.range(0, 90), z: r.range(-700, 700), yaw: r.range(0, 6.28), pitch: r.range(-1.2, 1.2), anim: i, flags: i * 3, held: i, hp: 20 * i - 3, speed: r.range(0, 6) }));
const abuf = Buffer.from(encodeActors(77.5, as));
write('actors.bin', abuf); write('actors.txt', decodeActors(abuf.buffer.slice(abuf.byteOffset, abuf.byteOffset + abuf.length)).list.map(a => [a.id, a.x, a.y, a.z, a.yaw, a.pitch, a.anim, a.flags, a.held, a.hp, a.speed].map(f).join(' ')).join('\n'));
const cells = []; for (let i = 0; i < 30; i++) cells.push(r.int(0, 191) | r.int(0, 191) << 8, r.int(0, 300), r.int(0, 300), r.range(-9, 9), r.range(-9, 9));
const sbuf = Buffer.from(encodeSwarm(9.5, cells)), slines = []; decodeSwarm(sbuf.buffer.slice(sbuf.byteOffset, sbuf.byteOffset + sbuf.length), (...a) => slines.push(a.map(f).join(' ')), HALF);
write('swarm.bin', sbuf); write('swarm.txt', slines.join('\n'));
write('hash.txt', [[0, 0, 0], [5, 7, 9], [123456, 5, 0], [4294967295, 1, 2], [18332, 5, 0]].map(([a, b, c]) => `${a} ${b} ${c} ${hash32(a, b, c)}`).join('\n'));
const q = new RNG(99); write('rng.txt', Array.from({ length: 20 }, () => f(q.next())).join('\n'));

// world queries: outdoors, and inside buildings on every floor, then again after some doors and windows change
const pts = [];
for (let i = 0; i < 600; i++) { const x = r.range(-760, 760), z = r.range(-760, 760); pts.push([x, w.heightAt(x, z) + 1, z]); }
for (const b of w.buildings) for (let fl = 0; fl < b.floors; fl++) for (let k = 0; k < 3; k++) { const x = b.x - HALF + r.range(0.6, b.w - 0.6), z = b.z - HALF + r.range(0.6, b.d - 0.6); pts.push([x, b.baseY + fl * FLOOR_H + 0.2, z]); }
const line = ([x, y, z]) => {
  const n = w.nodeAt(x, z, y), e = { x, z, node: n }, dx = r.range(-3, 3), dz = r.range(-3, 3); w.move(e, dx, dz);
  const x1 = x + r.range(-40, 40), z1 = z + r.range(-40, 40), y1 = y + r.range(-6, 10);
  return ['q', f(x), f(y), f(z), f(w.heightAt(x, z)), n, f(w.nodeY(n, x, z)), w.cellX(n), w.cellZ(n), w.floorOf(n), ...[0, 1, 2, 3].map(d => w.neighbor(n, d)), ...[0, 1, 2, 3].map(d => w.canPass(n, d) ? 1 : 0), f(dx), f(dz), f(e.x), f(e.z), e.node, f(x1), f(y1), f(z1), f(w.raycast(x, y, z, x1, y1, z1))].join(' ');
};
// the exact inputs matter near walls, so round them before asking
const round = p => p.map(v => +f(v));
const lines = pts.map(p => line(round(p)));
for (const b of w.buildings) for (let k = 0; k < 4; k++) {
  const n = w.bnode(b, 0, r.int(0, b.w - 1), r.int(0, b.d - 1)), d = r.int(0, 3), kind = r.pick([EDGE.DOOR_OPEN, EDGE.WINDOW_BROKEN, EDGE.WALL]);
  w.setEdge(n, d, kind); lines.push(`e ${n} ${d} ${kind}`);
}
for (let i = 0; i < 200; i++) { const id = r.int(0, w.trees.length - 1); w.fellTree(id); lines.push(`f ${id}`); }
lines.push(...pts.slice(600).map(p => line(round(p))));
write('queries.txt', lines.join('\n'));
console.log(`fixtures: ${pts.length} points -> ${out}`);
