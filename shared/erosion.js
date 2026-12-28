// Water erosion on the height grid: thousands of raindrops run downhill, cut gullies where they speed up and leave
// silt where they slow down. It is worked out once on the natural land, before sites, roads and towns are flattened
// into it, so the server, the web client and the Unreal export (tools/unreal-export.mjs) all get the same hills.
// Only + - * / and sqrt, so every machine gets the same numbers.
import { RNG } from './rng.js';

const DROPS = 70000, LIFE = 64, RADIUS = 2;
const INERTIA = 0.2, CAPACITY = 6, MIN_CAPACITY = 0.01, ERODE = 0.35, DEPOSIT = 0.25, GRAVITY = 4, EVAPORATE = 0.02;
const DEEPEST = 9, HIGHEST = 4;   // metres a spot may lose or gain

/** how much erosion changes each vertex of an n x n grid of heights (metres), as a new array */
export function erosion(height, n, seed, keep = () => 1) {
  const h = Float64Array.from(height), rng = new RNG(seed);
  // a soft round brush, so a drop cuts a channel and not a row of pits
  const brush = [];
  let total = 0;
  for (let dy = -RADIUS; dy <= RADIUS; dy++) for (let dx = -RADIUS; dx <= RADIUS; dx++) {
    const w = 1 - Math.sqrt(dx * dx + dy * dy) / (RADIUS + 0.5);
    if (w > 0) { brush.push([dx, dy, w]); total += w; }
  }
  for (const b of brush) b[2] /= total;

  for (let drop = 0; drop < DROPS; drop++) {
    let x = rng.next() * (n - 1.001), y = rng.next() * (n - 1.001), dx = 0, dy = 0, speed = 1, water = 1, silt = 0;
    for (let step = 0; step < LIFE; step++) {
      const i = x | 0, j = y | 0, u = x - i, v = y - j, q = j * n + i;
      const a = h[q], b = h[q + 1], c = h[q + n], d = h[q + n + 1];
      const gx = (b - a) * (1 - v) + (d - c) * v, gy = (c - a) * (1 - u) + (d - b) * u;
      const here = (a * (1 - u) + b * u) * (1 - v) + (c * (1 - u) + d * u) * v;
      dx = dx * INERTIA - gx * (1 - INERTIA);
      dy = dy * INERTIA - gy * (1 - INERTIA);
      const len = Math.sqrt(dx * dx + dy * dy);
      if (len < 1e-9) break;
      dx /= len; dy /= len;
      x += dx; y += dy;
      if (x < 0 || y < 0 || x >= n - 1 || y >= n - 1) break;
      const i2 = x | 0, j2 = y | 0, u2 = x - i2, v2 = y - j2, q2 = j2 * n + i2;
      const there = (h[q2] * (1 - u2) + h[q2 + 1] * u2) * (1 - v2) + (h[q2 + n] * (1 - u2) + h[q2 + n + 1] * u2) * v2;
      const rise = there - here;
      const room = Math.max(-rise * speed * water * CAPACITY, MIN_CAPACITY);
      if (silt > room || rise > 0) {
        const lay = rise > 0 ? Math.min(rise, silt) : (silt - room) * DEPOSIT;
        silt -= lay;
        h[q] += lay * (1 - u) * (1 - v); h[q + 1] += lay * u * (1 - v);
        h[q + n] += lay * (1 - u) * v; h[q + n + 1] += lay * u * v;
      } else {
        const take = Math.min((room - silt) * ERODE, -rise);
        for (const [ox, oy, w] of brush) {
          const cx = i + ox, cy = j + oy;
          if (cx >= 0 && cy >= 0 && cx < n && cy < n) h[cy * n + cx] -= take * w;
        }
        silt += take;
      }
      speed = Math.sqrt(Math.max(0, speed * speed - rise * GRAVITY));
      water *= 1 - EVAPORATE;
    }
  }

  // one gentle blur of the change takes out single-vertex spikes, which cars and feet would trip on
  const change = new Float32Array(n * n), out = new Float32Array(n * n);
  for (let q = 0; q < n * n; q++) change[q] = h[q] - height[q];
  for (let j = 0; j < n; j++) for (let i = 0; i < n; i++) {
    let sum = 0, weight = 0;
    for (let oy = -1; oy <= 1; oy++) for (let ox = -1; ox <= 1; ox++) {
      const x = i + ox, y = j + oy;
      if (x < 0 || y < 0 || x >= n || y >= n) continue;
      const w = (ox === 0 ? 2 : 1) * (oy === 0 ? 2 : 1);
      sum += change[y * n + x] * w; weight += w;
    }
    out[j * n + i] = Math.min(HIGHEST, Math.max(-DEEPEST, sum / weight)) * keep(i, j);
  }
  return out;
}
