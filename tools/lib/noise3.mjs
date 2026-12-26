const h3 = (x, y, z, s) => { let h = Math.imul(x, 374761393) ^ Math.imul(y, 668265263) ^ Math.imul(z, 2147483647) ^ Math.imul(s, 1274126177); h = Math.imul(h ^ (h >>> 13), 1274126177); h = Math.imul(h ^ (h >>> 16), 2246822519); return ((h ^ (h >>> 13)) >>> 0) / 4294967296; };
export function noise3(x, y, z, s = 0) {
  const X = Math.floor(x), Y = Math.floor(y), Z = Math.floor(z); let u = x - X, v = y - Y, w = z - Z;
  u = u * u * (3 - 2 * u); v = v * v * (3 - 2 * v); w = w * w * (3 - 2 * w);
  const a = h3(X, Y, Z, s), b = h3(X + 1, Y, Z, s), c = h3(X, Y + 1, Z, s), d = h3(X + 1, Y + 1, Z, s), e = h3(X, Y, Z + 1, s), f = h3(X + 1, Y, Z + 1, s), g = h3(X, Y + 1, Z + 1, s), h = h3(X + 1, Y + 1, Z + 1, s);
  const p = a + (b - a) * u, q = c + (d - c) * u, r = e + (f - e) * u, t = g + (h - g) * u, m = p + (q - p) * v, n = r + (t - r) * v;
  return m + (n - m) * w;
}
export function fbm3(x, y, z, s = 0, o = 3) { let a = 0, k = .5, t = 0; for (let i = 0; i < o; i++) { a += noise3(x, y, z, s + i * 17) * k; t += k; k *= .5; x *= 2.03; y *= 2.01; z *= 2.05; } return a / t; }
export const smooth = (a, b, x) => { let t = (x - a) / (b - a); t = t < 0 ? 0 : t > 1 ? 1 : t; return t * t * (3 - 2 * t); };
export const mix = (a, b, t) => a + (b - a) * t;
export function rng(seed) { let s = seed >>> 0 || 1; return () => { s = (s + 0x6D2B79F5) | 0; let t = Math.imul(s ^ (s >>> 15), 1 | s); t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t; return ((t ^ (t >>> 14)) >>> 0) / 4294967296; }; }
