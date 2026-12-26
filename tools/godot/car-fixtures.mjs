// Golden car poses for godot/vehicles/tests: the web renderer's carPose on a bumpy test ground.
// carPose is copied from client/src/render/scenery.js (PR #3, branch claude/z1-perf-visuals) because that file imports three.js.
// usage: node tools/godot/car-fixtures.mjs -> godot/vehicles/tests/fixtures/cars.json
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

export function carPose(H, x, z, rot, size) {
  const [sx, , sz] = size, s = Math.sin(rot), k = Math.cos(rot), wx = sx * .4, lz = sz * .3, bz = sz * .47;
  const at = (u, v) => H(x + k * u + s * v, z - s * u + k * v);
  const fl = at(-wx, lz), fr = at(wx, lz), rl = at(-wx, -lz), rr = at(wx, -lz);
  let F = [s * 2 * lz, (fl + fr - rl - rr) / 2, k * 2 * lz], R = [k * 2 * wx, (fr + rr - fl - rl) / 2, -s * 2 * wx];
  const cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]], norm = a => { const l = Math.hypot(...a) || 1; return a.map(q => q / l); };
  let up = norm(cross(F, R)); const MAX = Math.sin(24 * Math.PI / 180), h = Math.hypot(up[0], up[2]); if (h > MAX) { const q = MAX / h; up = [up[0] * q, Math.sqrt(1 - MAX * MAX), up[2] * q]; }
  F = norm(F); const d = F[0] * up[0] + F[1] * up[1] + F[2] * up[2]; F = norm([F[0] - up[0] * d, F[1] - up[1] * d, F[2] - up[2] * d]); R = cross(up, F);
  const mid = (fl + fr + rl + rr) / 4, plane = (u, v) => mid + R[1] * u + F[1] * v;
  let lift = 0; for (const [u, v] of [[-wx, bz], [wx, bz], [-wx, -bz], [wx, -bz], [0, bz], [0, -bz], [-wx, 0], [wx, 0]]) lift = Math.max(lift, at(u, v) - plane(u, v) - .1);
  const y = mid + lift; return { basis: [...R, ...up, ...F], ground: H(x, z), y, tilt: Math.acos(Math.min(1, up[1])) };
}
export const bumpy = (x, z) => 3 * Math.sin(x * 0.21) + 2 * Math.cos(z * 0.17 + x * 0.05) + (Math.abs(x - 10) < 1.2 ? 0.8 : 0);

if (process.argv[1] && path.resolve(process.argv[1]) === fileURLToPath(import.meta.url)) {
  const out = [];
  for (let i = 0; i < 40; i++) { const x = -20 + i * 1.07, z = (i % 7) * 2.3 - 6, rot = i * 0.61, size = [[1.8, 1.45, 4.65], [1.94, 2.02, 5.1], [1.96, 1.8, 5.45]][i % 3], p = carPose(bumpy, x, z, rot, size); out.push({ x, z, rot, size, ...p }); }
  const dir = path.join(path.dirname(fileURLToPath(import.meta.url)), '..', '..', 'godot', 'vehicles', 'tests', 'fixtures'); fs.mkdirSync(dir, { recursive: true });
  fs.writeFileSync(path.join(dir, 'cars.json'), JSON.stringify(out)); console.log(`${out.length} poses, max tilt ${Math.max(...out.map(p => p.tilt)).toFixed(3)} rad`);
}
