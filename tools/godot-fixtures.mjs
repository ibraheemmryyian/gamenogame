// Answers from the JavaScript code that the Godot port must reproduce: protocol frames and World queries (heights, nodes, collision, sight).
// usage: node tools/godot-fixtures.mjs   -> godot/tests/fixtures/. Godot checks them with: godot --headless --path godot --script res://tests/run_tests.gd
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { World } from '../shared/world.js';
import { RNG } from '../shared/rng.js';
import { encodeZombies, encodeActors, decodeZombies, decodeActors } from '../shared/protocol.js';
import { WORLD_SEED, N, HALF, FLOOR_H } from '../shared/constants.js';
import { hash32 } from '../shared/rng.js';
import zlib from 'node:zlib';

// the same layout as tools/lib/geo.mjs Bin (which needs meshoptimizer, so it is repeated here for a fixture)
class Bin {
  constructor() { this.parts = []; this.len = 0; }
  add(t) { const pad = (4 - this.len % 4) % 4; if (pad) { this.parts.push(Buffer.alloc(pad)); this.len += pad; } const off = this.len, b = Buffer.from(t.buffer, t.byteOffset, t.byteLength); this.parts.push(b); this.len += b.length; return off; }
  geo(g) { const nv = g.pos.length / 3, n16 = Int16Array.from(g.nrm, v => Math.round(v * 32767)); const r = { nv, ni: g.index.length, pos: this.add(Float32Array.from(g.pos)), nrm: this.add(n16), uv: this.add(Float32Array.from(g.uv)) }; if (g.col) r.col = this.add(Uint8Array.from(g.col, v => Math.round(v * 255))); r.i32 = 0; r.idx = this.add(Uint16Array.from(g.index)); if (g.groups) r.groups = g.groups; return r; }
  bytes() { return Buffer.concat(this.parts); }
}
const pngRGB = (w, h, px) => { const raw = Buffer.alloc((w * 3 + 1) * h); for (let y = 0; y < h; y++) px.copy(raw, y * (w * 3 + 1) + 1, y * w * 3, (y + 1) * w * 3); const ch = (t, d) => { const T = Buffer.from(t), L = Buffer.alloc(4), C = Buffer.alloc(4); L.writeUInt32BE(d.length); C.writeUInt32BE(zlib.crc32(Buffer.concat([T, d])) >>> 0); return Buffer.concat([L, T, d, C]); }; const hd = Buffer.alloc(13); hd.writeUInt32BE(w); hd.writeUInt32BE(h, 4); hd[8] = 8; hd[9] = 2; return Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), ch('IHDR', hd), ch('IDAT', zlib.deflateSync(raw)), ch('IEND', Buffer.alloc(0))]); };

/** a tiny props.json with one two-material prop and two levels of detail, in the web build's format */
export function assetFixture() {
  const bin = new Bin(), quad = (x0, col) => ({ pos: [x0, 0, 0, x0 + 1, 0, 0, x0 + 1, 1, 0, x0, 1, 0], nrm: [0, 0, 1, 0, 0, 1, 0, 0, 1, 0, 0, 1], uv: [0, 1, 1, 1, 1, 0, 0, 0], col: [col, col, col, col, col, col, col, col, col, col, col, col], index: [0, 1, 2, 0, 2, 3] });
  const a = quad(0, 1), b = quad(2, .5), g0 = { pos: [...a.pos, ...b.pos], nrm: [...a.nrm, ...b.nrm], uv: [...a.uv, ...b.uv], col: [...a.col, ...b.col], index: [...a.index, ...b.index.map(i => i + 4)], groups: [[0, 6, 0], [6, 6, 1]] };
  const lods = [{ geo: bin.geo(g0), mats: [0, 1], dist: 0 }, { geo: bin.geo({ ...quad(0, 1), col: undefined }), mats: [1], dist: 30 }];
  const px = Buffer.alloc(4 * 4 * 3); for (let i = 0; i < 16; i++) px.set([200, 40 + i * 10, 30], i * 3);
  const manifest = { materials: [{ name: 'bark', map: 'tex/a.png', rough: .8 }, { name: 'leaf', map: 'tex/a.png', alphaTest: .5, double: true, foliage: true }], props: { box: { bin: 'props/box.bin', lods, size: [3, 1, 0] }, tree_pine: { bin: 'props/box.bin', lods, size: [3, 1, 0] }, rock2: { bin: 'props/box.bin', lods, size: [3, 1, 0] }, street_lamp: { bin: 'props/box.bin', lods, size: [3, 1, 0] } }, tex: {}, hdri: {} };
  return { manifest, bin: bin.bytes(), png: pngRGB(4, 4, px) };
}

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
  return { zbuf, abuf, expect: { hash32: [[0, 0, 0], [5, 7, 9], [123456, 5, 0], [4294967295, 1, 2], [18332, 5, 0]].map(([a, b, c]) => [a, b, c, hash32(a, b, c)]), seed, zombies: { time: 123.25, full: true, list: zdec }, actors: { time: 77.5, list: adec }, queries: q } };
}

if (process.argv[1] && path.resolve(process.argv[1]) === fileURLToPath(import.meta.url)) {
  const out = path.join(path.dirname(fileURLToPath(import.meta.url)), '..', 'godot', 'tests', 'fixtures'), fx = fixtures(); fs.mkdirSync(out, { recursive: true });
  fs.writeFileSync(path.join(out, 'zombies.bin'), Buffer.from(fx.zbuf)); fs.writeFileSync(path.join(out, 'actors.bin'), Buffer.from(fx.abuf)); fs.writeFileSync(path.join(out, 'expect.json'), JSON.stringify(fx.expect));
  const af = assetFixture(), ad = path.join(out, 'assets'); for (const d of ['props', 'tex']) fs.mkdirSync(path.join(ad, d), { recursive: true });
  fs.writeFileSync(path.join(ad, 'props.json'), JSON.stringify(af.manifest)); fs.writeFileSync(path.join(ad, 'props', 'box.bin'), af.bin); fs.writeFileSync(path.join(ad, 'tex', 'a.png'), af.png);
  console.log(`fixtures: ${fx.expect.queries.length} world queries -> ${out}`);
}
