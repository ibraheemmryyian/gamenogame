// The native-engine export carries the same world the server and the browser build from the seed.
import test from 'node:test';
import assert from 'node:assert/strict';
import zlib from 'node:zlib';
import { exportWorld, pngGrey, TREE_STRIDE, TREE_KINDS } from '../tools/export-world.mjs';
import { World } from '../shared/world.js';
import { N, TN, HALF, WORLD_SEED } from '../shared/constants.js';

test('export holds every tree, building and the full height grid', () => {
  const w = exportWorld(WORLD_SEED), ref = new World(WORLD_SEED);
  assert.equal(w.height.length, TN * TN);
  assert.equal(w.trees.length, ref.trees.length * TREE_STRIDE);
  assert.equal(w.meta.treeCount, ref.trees.length);
  assert.equal(w.meta.buildings.length, ref.buildings.length);
  for (const i of [0, 77, ref.trees.length - 1]) {
    const t = ref.trees[i], o = i * TREE_STRIDE;
    assert.ok(Math.abs(w.trees[o] - t.x) < 1e-3 && Math.abs(w.trees[o + 2] - t.z) < 1e-3);
    assert.equal(TREE_KINDS[w.trees[o + 5]], t.kind);
  }
  assert.equal(w.nav.length, ref.nodeCount * 9);
  assert.equal(w.nav[777 * 4 + 1], ref.edges[777 * 4 + 1]);
  assert.equal(w.meta.nav.links.length, ref.links.size);
  const b = ref.buildings[5], e = w.meta.buildings[5];
  assert.equal(e.x, b.x - HALF); assert.equal(e.w, b.w);
  // a world point reads the same height from the export as from the game's own lookup
  const x = 123.4, z = -321.9, gx = (x + HALF) / 4, gz = (z + HALF) / 4, i = gx | 0, j = gz | 0, u = gx - i, v = gz - j, H = w.height;
  const h = (H[j * TN + i] * (1 - u) + H[j * TN + i + 1] * u) * (1 - v) + (H[(j + 1) * TN + i] * (1 - u) + H[(j + 1) * TN + i + 1] * u) * v;
  assert.ok(Math.abs(h - ref.heightAt(x, z)) < 1e-3);
});

test('export is the same every time for a seed', () => {
  const a = exportWorld(WORLD_SEED), b = exportWorld(WORLD_SEED);
  assert.deepEqual(Buffer.from(a.trees.buffer), Buffer.from(b.trees.buffer));
  assert.deepEqual(a.meta, b.meta);
});

test('surface map PNG decodes back to the road mask', () => {
  const w = exportWorld(WORLD_SEED), png = pngGrey(N, N, w.surface);
  assert.deepEqual([...png.subarray(0, 8)], [137, 80, 78, 71, 13, 10, 26, 10]);
  let o = 8, idat = []; while (o < png.length) { const len = png.readUInt32BE(o), type = png.toString('ascii', o + 4, o + 8); if (type === 'IDAT') idat.push(png.subarray(o + 8, o + 8 + len)); assert.equal(png.readUInt32BE(o + 8 + len), zlib.crc32(png.subarray(o + 4, o + 8 + len)) >>> 0); o += 12 + len; }
  const raw = zlib.inflateSync(Buffer.concat(idat));
  assert.equal(raw.length, (N + 1) * N);
  for (const q of [0, N * 700 + 650, N * N - 1]) { const y = q / N | 0, x = q % N; assert.equal(raw[y * (N + 1) + 1 + x], w.surface[q]); }
});
