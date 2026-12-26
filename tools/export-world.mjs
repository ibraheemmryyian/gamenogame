// Writes the generated world to plain files a native engine can load (the Godot client in godot/ reads them from godot/data/world/).
// usage: node tools/export-world.mjs [seed] [outDir]
// The server stays the source of truth: the same seed gives the same world here, in the browser and on the server.
import fs from 'node:fs';
import path from 'node:path';
import zlib from 'node:zlib';
import { fileURLToPath } from 'node:url';
import { generateWorld } from '../shared/worldgen.js';
import { World } from '../shared/world.js';
import { N, HALF, TGRID, TN, WATER_Y, WORLD_SEED, FLOOR_H } from '../shared/constants.js';

export const TREE_KINDS = ['pine', 'fir', 'broadleaf', 'dead'];
export const TREE_STRIDE = 6; // floats per tree: x, y, z, scale, rotation, kind index

/** 8-bit greyscale PNG, no dependencies */
export function pngGrey(w, h, px) {
  const raw = Buffer.alloc((w + 1) * h);
  for (let y = 0; y < h; y++) { raw[y * (w + 1)] = 0; Buffer.from(px.buffer, px.byteOffset + y * w, w).copy(raw, y * (w + 1) + 1); }
  const chunk = (type, data) => { const t = Buffer.from(type, 'ascii'), len = Buffer.alloc(4), crc = Buffer.alloc(4); len.writeUInt32BE(data.length); crc.writeUInt32BE(zlib.crc32(Buffer.concat([t, data])) >>> 0); return Buffer.concat([len, t, data, crc]); };
  const ihdr = Buffer.alloc(13); ihdr.writeUInt32BE(w, 0); ihdr.writeUInt32BE(h, 4); ihdr[8] = 8; ihdr[9] = 0; ihdr[10] = 0; ihdr[11] = 0; ihdr[12] = 0;
  return Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), chunk('IHDR', ihdr), chunk('IDAT', zlib.deflateSync(raw, { level: 9 })), chunk('IEND', Buffer.alloc(0))]);
}

const r2 = v => Math.round(v * 100) / 100;

/** everything a renderer needs to draw the whole map, in world metres (centred on the origin, +y up) */
export function exportWorld(seed = WORLD_SEED) {
  const g = new World(seed);
  const trees = new Float32Array(g.trees.length * TREE_STRIDE);
  g.trees.forEach((t, i) => trees.set([t.x, t.y, t.z, t.s, t.rot, Math.max(0, TREE_KINDS.indexOf(t.kind))], i * TREE_STRIDE));
  const meta = {
    format: 1, seed, size: N, half: HALF, grid: TGRID, verts: TN, water: WATER_Y, floorHeight: FLOOR_H,
    files: { height: 'height.bin', surface: 'surface.png', trees: 'trees.bin', nav: 'nav.bin.gz' },
    // nav.bin.gz, gzip of these arrays back to back, in this order (the same arrays shared/world.js builds and the server collides with)
    nav: { nodes: g.nodeCount, groundNodes: N * N, rawBytes: g.nodeCount * 9, parts: [['edges', 'u8', 4], ['flags', 'u8', 1], ['ramp', 'u8', 1], ['rampStep', 'u8', 1], ['bOf', 'i16', 1]], links: [...g.links].map(([k, v]) => [k, v]) },
    surfaceCodes: { 0: 'none', 1: 'street', 2: 'highway', 3: 'dirt', 4: 'pavement' },
    treeKinds: TREE_KINDS, treeCount: g.trees.length,
    buildings: g.buildings.map(b => ({ id: b.id, type: b.type, x: r2(b.x - HALF), z: r2(b.z - HALF), cx: b.x, cz: b.z, w: b.w, d: b.d, floors: b.floors, face: b.face, site: b.site, seed: b.seed, y: b.baseY, nodeBase: b.nodeBase })),
    cars: g.cars.map(c => ({ model: c.model, x: r2(c.x), y: r2(c.y), z: r2(c.z), rot: r2(c.rot) })),
    props: g.props.map(o => ({ model: o.model, x: r2(o.x), y: r2(o.y), z: r2(o.z), rot: r2(o.rot), s: o.s ?? 1 })),
    rocks: g.rocks.map(r => ({ x: r2(r.x), y: r2(r.y), z: r2(r.z), s: r2(r.s), rot: r2(r.rot) })),
    sites: g.sites.map(s => ({ id: s.id, name: s.name, kind: s.kind, x: r2(s.x - HALF), z: r2(s.z - HALF), y: r2(s.y), r: s.r })),
    lake: { x: g.lake.x - HALF, z: g.lake.z - HALF, r: g.lake.r },
  };
  const n = g.nodeCount, nav = Buffer.alloc(n * 9);
  Buffer.from(g.edges.buffer, g.edges.byteOffset, n * 4).copy(nav, 0);
  Buffer.from(g.flags.buffer, g.flags.byteOffset, n).copy(nav, n * 4);
  Buffer.from(g.ramp.buffer, g.ramp.byteOffset, n).copy(nav, n * 5);
  Buffer.from(g.rampStep.buffer, g.rampStep.byteOffset, n).copy(nav, n * 6);
  Buffer.from(g.bOf.buffer, g.bOf.byteOffset, n * 2).copy(nav, n * 7);
  return { meta, height: g.H, surface: g.surface, trees, nav };
}

export function writeWorld(outDir, seed = WORLD_SEED) {
  const w = exportWorld(seed); fs.mkdirSync(outDir, { recursive: true });
  fs.writeFileSync(path.join(outDir, 'height.bin'), Buffer.from(w.height.buffer, w.height.byteOffset, w.height.byteLength));
  fs.writeFileSync(path.join(outDir, 'trees.bin'), Buffer.from(w.trees.buffer));
  fs.writeFileSync(path.join(outDir, 'surface.png'), pngGrey(N, N, w.surface));
  fs.writeFileSync(path.join(outDir, 'nav.bin.gz'), zlib.gzipSync(w.nav, { level: 9 }));
  fs.writeFileSync(path.join(outDir, 'world.json'), JSON.stringify(w.meta));
  return w;
}

if (process.argv[1] && path.resolve(process.argv[1]) === fileURLToPath(import.meta.url)) {
  const seed = process.argv[2] ? Number(process.argv[2]) : WORLD_SEED, out = process.argv[3] || path.join(path.dirname(fileURLToPath(import.meta.url)), '..', 'godot', 'data', 'world');
  const w = writeWorld(out, seed); console.log(`world ${seed}: ${w.meta.treeCount} trees, ${w.meta.buildings.length} buildings, ${w.meta.cars.length} cars -> ${out}`);
}
