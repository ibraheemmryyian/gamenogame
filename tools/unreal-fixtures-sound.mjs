// How the server hears it, for the Unreal client's plain C++ (unreal/Source/Z1/Audio/Rules/Z1Acoustics.cpp) to reproduce.
// usage: node tools/unreal-fixtures-sound.mjs <outDir>   (unreal/Tests/acoustics_test.cpp runs this itself)
import fs from 'node:fs';
import path from 'node:path';
import { World } from '../shared/world.js';
import { RNG } from '../shared/rng.js';
import { soundAt } from '../shared/acoustics.js';
import { weatherAt, weatherHearing } from '../shared/weather.js';
import { WORLD_SEED, HALF, FLOOR_H, EDGE, DX, DZ } from '../shared/constants.js';

const out = process.argv[2];
if (!out) throw new Error('usage: node tools/unreal-fixtures-sound.mjs <outDir>');
fs.mkdirSync(out, { recursive: true });
const w = new World(WORLD_SEED), r = new RNG(777), f = v => (+v).toFixed(4), lines = [];
const inside = b => { const fl = r.int(0, Math.min(5, b.floors - 1)), x = b.x - HALF + r.range(0.3, b.w - 0.3), z = b.z - HALF + r.range(0.3, b.d - 0.3); return [x, b.baseY + fl * FLOOR_H + 1.2, z]; };
const around = (b, m) => { const x = b.x - HALF + r.range(-m, b.w + m), z = b.z - HALF + r.range(-m, b.d + m); return [x, w.heightAt(x, z) + 1.2, z]; };
const pick = (b, open) => !open && r.next() < 0.65 ? inside(b) : around(b, open ? 30 : 14);
// player-built walls first, so that every case below is computed with all of them: 7 m squares round open spots
const walls = [], yards = [];
while (yards.length < 200) {
  const x = r.range(-600, 600), z = r.range(-600, 600), c = w.groundCell(x, z); if (w.bOf[c] >= 0) continue;
  const cx = w.worldX(c), cz = w.worldZ(c);
  for (let k = -3; k <= 3; k++) for (const [ox, oz, d] of [[k, -3, 0], [3, k, 1], [k, 3, 2], [-3, k, 3]]) {
    const n = w.groundCell(cx + ox, cz + oz); if (w.bOf[n] >= 0 || w.bOf[w.groundCell(cx + ox + DX[d], cz + oz + DZ[d])] >= 0) continue;
    w.setEdge(n, d, EDGE.STRUCT); walls.push(`${n} ${d}`);
  }
  yards.push([cx, cz]);
}
for (let i = 0; i < 1100; i++) {
  const b = w.buildings[r.int(0, w.buildings.length - 1)], radius = r.pick([9, 17, 27, 32, 45, 60, 150, 260]);
  const open = i >= 700, s = pick(b, open).map(v => +f(v)), l = pick(b, open).map(v => +f(v)), sn = w.nodeAt(s[0], s[2], s[1] - 1), ln = w.nodeAt(l[0], l[2], l[1] - 1);
  const kind = r.pick(['default', 'moan', 'scream', 'glass', 'pistol', 'explosion', 'body_fall', 'car_alarm', 'chop']);
  const got = soundAt(w, ...s, sn, radius, radius * 1.27, kind)(...l, ln);
  lines.push([...s, sn, ...l, ln, radius, kind, got ? f(got.len) : -1, got ? f(got.T) : -1, got ? f(got.clear) : -1].join(' '));
}
// the noise inside a yard, the listener outside it
for (const [cx, cz] of yards) {
  const radius = r.pick([17, 27, 45, 85, 150]), a = r.range(0, 6.283), far = r.range(5, 25), kind = r.pick(['generator', 'chop', 'scream', 'pistol']);
  const s = [cx, w.heightAt(cx, cz) + 1.2, cz].map(v => +f(v)), lx = cx + Math.cos(a) * far, lz = cz + Math.sin(a) * far, l = [lx, w.heightAt(lx, lz), lz].map(v => +f(v));
  const sn = w.nodeAt(s[0], s[2], s[1] - 1), ln = w.nodeAt(l[0], l[2], l[1]);
  const got = soundAt(w, ...s, sn, radius, radius * 1.27, kind)(...l, ln);
  lines.push([...s, sn, ...l, ln, radius, kind, got ? f(got.len) : -1, got ? f(got.T) : -1, got ? f(got.clear) : -1].join(' '));
}
const skies = [];
for (let i = 0; i < 600; i++) {
  const day = r.int(0, 40), hour = +f(r.range(0, 24)), W = weatherAt(w.seed, day, hour), rad = r.pick([9, 45, 150]), indoors = r.int(0, 1);
  skies.push([day, hour, f(W.rain), f(W.wind), rad, indoors, f(weatherHearing(W.rain, W.wind, !!indoors, rad))].join(' '));
}
fs.writeFileSync(path.join(out, 'weather.txt'), `${w.seed}\n` + skies.join('\n'));
fs.writeFileSync(path.join(out, 'walls.txt'), walls.join('\n'));
fs.writeFileSync(path.join(out, 'sound.txt'), lines.join('\n'));
console.log(`sound fixtures: ${lines.length} cases -> ${out}`);
