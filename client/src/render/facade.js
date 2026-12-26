// Per-type facade character: roofs, cornices, bands, signs, canopies, fire escapes, clutter.
import * as THREE from 'three';
import { FLOOR_H, DOOR_H, SILL_H, WIN_TOP, EDGE, HALF, DX, DZ } from '../../../shared/constants.js';
import { hash32, RNG } from '../../../shared/rng.js';
import { L } from './materials.js';
import { Geo } from './geo.js';

const W = (l, c, g = 90) => [L[l], c, g];
export const STYLES = {
  hospital: { walls: [W('plaster', 0xcfcdc4, 120)], base: W('concrete', 0xa8a69d, 140), frame: W('plain', 0x555b5e), sill: W('concrete', 0xbab8b0), sillOut: .06, mull: 1, transom: .72, door: 'glass', parapet: 1.1, band: W('concrete', 0xb9b7ae, 150), pil: 6 },
  office: { walls: [W('concrete', 0xb4b2aa, 130), W('plaster_grey', 0xb9b5ab, 130), W('concrete_dirty', 0xc0b9ab, 120)], frame: W('plain', 0x35393b), sill: W('concrete', 0xaaa89f), sillOut: .05, mull: 1, transom: .3, door: 'glass', parapet: .9, band: W('concrete', 0xa9a79e, 150), pil: 4 },
  apartment: { walls: [W('brick', 0xd6cbc2, 100), W('brick_old', 0xd8cdbf, 100), W('brick_painted', 0xc9c1b1, 130)], base: W('concrete_dirty', 0xb3afa5, 140), frame: W('plain', 0x8f8d84), sill: W('concrete', 0xb5b2a8), sillOut: .08, lintel: W('concrete', 0xb1ada3), transom: .5, door: 'paint', parapet: .8, band: W('concrete', 0xb0ada3, 130), cornice: 1, escape: 1, ac: 1 },
  store: { walls: [W('brick_painted', 0xc4bdae, 110), W('brick', 0xcabfb5, 100), W('plaster_old', 0xc8bda5, 120)], frame: W('plain', 0x454a4c), sill: W('concrete', 0xaaa79e), sillOut: .05, transom: .8, door: 'glass', parapet: .9, sign: 1, awning: 1, cornice: 1 },
  hardware: { walls: [W('brick_old', 0xcfc4b7, 110), W('concrete_dirty', 0xbab5a8, 120)], frame: W('plain', 0x4b4f50), sill: W('concrete', 0xaaa79e), sillOut: .05, transom: .8, door: 'glass', parapet: 1, sign: 1 },
  gas: { walls: [W('plaster', 0xcac6b9, 140)], base: W('brick_painted', 0xc3bfb2, 130), frame: W('plain', 0x55595a), sill: W('concrete', 0xb0aea6), sillOut: .04, door: 'glass', parapet: .7, sign: 1, pumps: 1 },
  police: { walls: [W('brick_old', 0xc3bcb2, 100)], base: W('concrete', 0xa7a59d, 130), frame: W('plain', 0x3c4245), sill: W('concrete', 0xb4b2aa), sillOut: .07, lintel: W('concrete', 0xb1afa6), grid: 1, door: 'glass', parapet: .9, band: W('concrete', 0xb3b1a8, 130), sign: 1 },
  barracks: { walls: [W('corrugated', 0x8c9484, 90)], frame: W('plain', 0x494e47), sill: W('plain_metal', 0x6c7068), sillOut: .04, door: 'paint', pitch: .22, roof: W('corrugated', 0x8c928b, 140), over: .3 },
  warehouse: { walls: [W('corrugated', 0xb7b9b4, 110), W('corrugated', 0xa3adb0, 120)], frame: W('plain', 0x4b4f50), sill: W('plain_metal', 0x6c7070), sillOut: .04, grid: 1, door: 'paint', pitch: .2, roof: W('corrugated', 0xaaa9a4, 160), over: .25, pipes: 1 },
  // downtown: spandrel panels between continuous glass, thin floor lines, a plant room and mast on the roof
  tower: { walls: [W('plain_metal', 0x5d6870, 70), W('concrete', 0xc8c6be, 120), W('plain', 0x3e4a52, 70), W('plain_metal', 0x7a6a58, 80)], base: W('concrete', 0xa9a79f, 140), frame: W('plain_metal', 0x2c3134, 50), sill: W('plain_metal', 0x50565a, 60), sillOut: .02, mull: 2, door: 'glass', parapet: 1.3, band: W('plain_metal', 0x707980, 60), crown: 1 },
  highrise: { walls: [W('concrete', 0xc4c0b6, 120), W('plaster_grey', 0xb8b4aa, 120), W('brick_painted', 0xc2b9aa, 120)], base: W('concrete_dirty', 0xb3afa5, 140), frame: W('plain', 0x6f6e68), sill: W('concrete', 0xb5b2a8), sillOut: .06, mull: 2, door: 'glass', parapet: 1, band: W('concrete', 0xb0ada3, 130), crown: 1 },
  house: { walls: [W('siding', 0xd6d3c8, 100), W('siding', 0xb4bdc0, 100), W('siding', 0xc9bd9f, 100), W('siding', 0xa9b3a0, 100)], frame: W('plain', 0xb9b6ab), sill: W('plain', 0xb4b1a6), sillOut: .06, casing: W('plain', 0xbab7ac), transom: .5, door: 'white', pitch: .62, roof: W('roof_tiles', 0xc8c4bf, 110), over: .5, porch: 1, chimney: 1, corner: W('plain', 0xbab7ac) },
  cabin: { walls: [W('planks', 0x8c7357, 110)], frame: W('planks', 0x7c6750), sill: W('planks', 0x7c6750), sillOut: .06, casing: W('planks', 0x8a7459), grid: 1, transom: .5, door: 'wood', pitch: .7, roof: W('planks', 0x7a7064, 160), over: .55, logs: 1, chimney: 1 },
  barn: { walls: [W('planks', 0xa8604c, 120), W('planks', 0xa59a8b, 120)], frame: W('planks', 0xb9b2a5), sill: W('planks', 0xb0a99c), sillOut: .05, casing: W('planks', 0xb9b2a5), grid: 1, door: 'wood', pitch: .75, roof: W('corrugated', 0xa89f96, 180), over: .5, corner: W('planks', 0xb9b2a5) },
};
const NAMES = {
  store: [['CORNER MARKET', '#1f3a2c', '#e8e2cf'], ["DALTON'S GROCERY", '#5a1c18', '#efe6d2'], ['LIQUOR & DELI', '#1c2740', '#e9d9a0'], ['LAUNDROMAT', '#d8d4c6', '#25405c'], ['VALLEY PHARMACY', '#e0dfd6', '#1c5a48'], ['SUNRISE DINER', '#7a3d18', '#f3e6c6']],
  hardware: [['HARLAN HARDWARE', '#8a2d1a', '#efe5d0'], ['CITY TOOL & SUPPLY', '#2c2e30', '#d9a441']], police: [['POLICE DEPARTMENT', '#1d2733', '#d8dce0']], gas: [['ROUTE 9 FUEL', '#d5d0c2', '#7e1f18']], hospital: [['SAINT AGNES HOSPITAL', '', '#20343c'], ['EMERGENCY', '#8f1d1b', '#f0ebe2']],
};
const ROWS = []; for (const k in NAMES) for (const n of NAMES[k]) ROWS.push([k, ...n]);
const signUV = type => { const l = ROWS.map((r, i) => [r, i]).filter(r => r[0][0] === type); return seed => { const [r, i] = l[seed % l.length]; return { u0: 0, u1: 1, v0: 1 - (i + 1) / 16, v1: 1 - i / 16, name: r[1] }; }; };
export function signTexture() {
  const c = document.createElement('canvas'); c.width = 2048; c.height = 2048; const x = c.getContext('2d'); x.fillStyle = '#888'; x.fillRect(0, 0, 2048, 2048); const r = new RNG(5);
  ROWS.forEach(([, t, bg, fg], i) => {
    const y = i * 128; x.fillStyle = bg || '#bdbab0'; x.fillRect(0, y, 2048, 128); if (bg) { x.strokeStyle = fg; x.globalAlpha = .55; x.lineWidth = 5; x.strokeRect(14, y + 12, 2020, 104); x.globalAlpha = 1; }
    x.font = `700 84px "Arial Narrow", "Helvetica Neue", Arial, sans-serif`; x.textAlign = 'center'; x.textBaseline = 'middle'; x.letterSpacing = '14px'; if (!bg) { x.fillStyle = 'rgba(0,0,0,.35)'; x.fillText(t, 1029, y + 71, 1900); } x.fillStyle = fg; x.fillText(t, 1024, y + 66, 1900);
    for (let k = 0; k < 260; k++) { x.globalAlpha = r.range(.04, .22); x.fillStyle = r.chance(.7) ? '#3b3227' : '#8a7f6c'; const px = r.range(0, 2048), h = r.range(6, 90); x.fillRect(px, y + r.range(0, 128 - h), r.range(1, 7), h); } x.globalAlpha = 1;
  });
  const t = new THREE.CanvasTexture(c); t.colorSpace = THREE.SRGBColorSpace; t.anisotropy = 8; return t;
}

export function decorate(g, o, B, { lo, rng, H, T2 }) {
  const { b, st } = o, w = b.w, d = b.d, X0 = b.x - HALF, Z0 = b.z - HALF, y = b.baseY; const M = a => g.mat(...a); const sides = [0, 1, 2, 3].map(q => B.side(b, q)); const wall = o.wall;
  const bx = (...p) => lo ? g.box(...p.slice(0, 6)) : g.bbox(...p);
  // ---- roofs
  if (st.pitch) {
    const ax = w >= d, run = (ax ? d : w) / 2, rise = run * st.pitch, ov = st.over, len = ax ? w : d, t = .14; const F = ax ? [1, 0, 0, 0, 1, 0, 0, 0, 1, X0, y + H, Z0 + d / 2] : [0, 0, -1, 0, 1, 0, 1, 0, 0, X0 + w / 2, y + H, Z0 + d]; g.frame(F);
    M(wall); for (const e of [0, 1]) { const x = e ? len + T2 : -T2; g._grow(3, 3); const n = e ? 1 : -1, i = g.n; g.vert(x, 0, -run - T2, n, 0, 0, -run, 0); g.vert(x, 0, run + T2, n, 0, 0, run, 0); g.vert(x, rise, 0, n, 0, 0, 0, rise); e ? g.tri(i + 1, i, i + 2) : g.tri(i, i + 1, i + 2); }
    const er = -ov * st.pitch, x0 = -ov, x1 = len + ov, z = run + ov;
    for (const s of [-1, 1]) {
      M(st.roof); const top = t; s > 0 ? g.quad(x0, er + top, z, x1, er + top, z, x1, rise + top, 0, x0, rise + top, 0) : g.quad(x1, er + top, -z, x0, er + top, -z, x0, rise + top, 0, x1, rise + top, 0);
      M(st.casing || st.frame); g.ao = 150; s > 0 ? g.quad(x1, er, z, x0, er, z, x0, rise, 0, x1, rise, 0) : g.quad(x0, er, -z, x1, er, -z, x1, rise, 0, x0, rise, 0); g.ao = 255;
      s > 0 ? g.quad(x0, er - .04, z, x1, er - .04, z, x1, er + top, z, x0, er + top, z) : g.quad(x1, er - .04, -z, x0, er - .04, -z, x0, er + top, -z, x1, er + top, -z);
      for (const [x, n] of [[x0, -1], [x1, 1]]) { const a = [x, er, s * z], q = [x, rise, 0]; (n * s > 0) ? g.quad(...a, x, rise, 0, x, rise + top, 0, x, er + top, s * z) : g.quad(...q, ...a, x, er + top, s * z, x, rise + top, 0); }
      if (!lo) { // gutter, barge boards
        M(st.casing || st.frame); g.tube(x0, er + .02, s * (z + .05), x1, er + .02, s * (z + .05), .06, .06, 7); const Lr = Math.hypot(rise - er, z); for (const x of [x0 - .025, x1 + .0]) { const n = 1; for (let i = 0; i < n; i++) { const a = [er - .07, s * z], c = [rise - .07, 0]; const P = (X, k, h) => [X, a[0] + (c[0] - a[0]) * k + h, a[1] + (c[1] - a[1]) * k]; const q = (A, B2, C, D) => { g.quad(...A, ...B2, ...C, ...D); }; q(P(x, 0, 0), P(x, 1, 0), P(x, 1, .24), P(x, 0, .24)); q(P(x + .025, 1, 0), P(x + .025, 0, 0), P(x + .025, 0, .24), P(x + .025, 1, .24)); q(P(x, 1, 0), P(x, 0, 0), P(x, 0, .24), P(x, 1, .24)); q(P(x + .025, 0, 0), P(x + .025, 1, 0), P(x + .025, 1, .24), P(x + .025, 0, .24)); } }
      }
    }
    if (!lo) { M(st.roof); g.tube(x0, rise + t + .0, 0, x1, rise + t + .0, 0, .09, .09, 8); }
    if (st.chimney) { const cx = len * (.25 + .5 * rng.next()), cz = run * .35; M([L.brick_old, 0xb9a89a, 120]); bx(cx - .38, rise * .3, cz - .3, cx + .38, rise + 1.0, cz + .3, .02); M([L.concrete, 0x9b988f, 150]); bx(cx - .45, rise + 1, cz - .37, cx + .45, rise + 1.12, cz + .37, .02); if (!lo) { M([L.rust, 0xa0a0a0, 100]); g.tube(cx - .14, rise + 1.1, cz, cx - .14, rise + 1.4, cz, .1, .09, 8); } }
    g.frame(null);
  } else {
    const ph = st.parapet || .8, yt = y + H; M([L.gravel, 0x8f8d88, 100]); g.quad(X0, yt + .03, Z0 + d, X0 + w, yt + .03, Z0 + d, X0 + w, yt + .03, Z0, X0, yt + .03, Z0);
    for (const S of sides) { g.frame(S.m); const n = S.len; M(wall); g.quad(-T2, H, T2, n + T2, H, T2, n + T2, H + ph, T2, -T2, H + ph, T2); M([L.concrete_dirty, 0xa3a198, 140]); g.quad(n - T2, H, -T2, T2, H, -T2, T2, H + ph, -T2, n - T2, H + ph, -T2);
      M(st.band || [L.concrete, 0xacaaa1, 150]); bx(-T2 - .07, H + ph, -T2 - .05, n + T2 + .07, H + ph + .1, T2 + .07, .02); }
    g.frame([1, 0, 0, 0, 1, 0, 0, 0, 1, X0, yt, Z0]); roofClutter(g, o, rng, lo, w, d, bx, M); g.frame(null);
  }
  // ---- horizontal bands and pilasters
  for (const S of sides) {
    g.frame(S.m); const n = S.len, front = S.q === b.face;
    if (st.band) { M(st.band); for (let f = 1; f <= b.floors; f++) { const yy = f * FLOOR_H; if (f === b.floors && st.cornice) continue; bx(-T2 - .06, yy - .3, T2 - .03, n + T2 + .06, yy + (st.pil ? .3 : -.08), T2 + (st.pil ? .1 : .06), .015); } }
    if (st.pil) { M(st.band); for (let s = 0; s <= n; s += st.pil) { const c = Math.min(n, s); if (c > 0 && c < n) { let clash = false; for (let f = 0; f < b.floors; f++) if (isOpen(S.kind(f, c)) && isOpen(S.kind(f, c - 1)) && f === 0 && isD(S.kind(f, c))) clash = true; if (clash) continue; } bx(c - .22, 0, T2 - .03, c + .22, H + (st.parapet || 0), T2 + .2, .02); if (n - s < st.pil && s < n) { s = n - st.pil; } } }
    if (st.cornice && !(st.sign && b.floors === 1 && front)) { M(st.band || [L.concrete, 0xb0ada3, 130]); bx(-T2 - .1, H - .32, T2 - .05, n + T2 + .1, H - .16, T2 + .1, .02); bx(-T2 - .24, H - .16, T2 - .05, n + T2 + .24, H + .04, T2 + .24, .03); if (!lo) for (let s = .1; s < n; s += .5) g.box(s, H - .28, T2 + .08, s + .2, H - .15, T2 + .2, 16 | 8); }
    if (st.corner && !lo) { M(st.corner); g.bbox(-T2 - .03, 0, T2 - .1, .1, H, T2 + .03, .01); g.bbox(n - .1, 0, T2 - .1, n + T2 + .03, H, T2 + .03, .01); }
    if (st.logs) logs(g, S, n, H, T2, lo);
    if (lo) { if (front) farFront(g, o, S, n, H, T2, M); continue; }
    // rain pipes, vents, conduit, AC boxes
    if (!st.logs && b.type !== 'barn') { for (const s of [n > 6 ? .35 : -9, n > 16 ? n - .35 : -9]) { if (s < 0 || isOpen(S.kind(0, Math.floor(s))) ) continue; M([L.plain_metal, 0x6a6a64, 150]); g.tube(s, .15, T2 + .1, s, H - .1, T2 + .1, .045, .045, 8, false); for (let yy = 1; yy < H; yy += 2.4) g.box(s - .07, yy, T2, s + .07, yy + .05, T2 + .15); g.tube(s, .15, T2 + .1, s, .04, T2 + .28, .045, .045, 8); } }
    if (st.ac) for (let f = 0; f < b.floors; f++) for (let s = 0; s < n; s++) if (S.kind(f, s) === EDGE.WINDOW && hash32(b.seed, f * 77 + s, S.q) % 9 === 0) { const yy = f * FLOOR_H + SILL_H; M([L.plain_metal, 0x8d8d86, 170]); g.bbox(s + .2, yy + .03, T2 - .05, s + .82, yy + .43, T2 + .4, .02); M([L.plain, 0x1f2122, 60]); for (let k = 0; k < 7; k++) g.box(s + .25, yy + .08 + k * .045, T2 + .4, s + .77, yy + .1 + k * .045, T2 + .412, 16); M([L.rust, 0xb0a090, 100]); g.tube(s + .25, yy - .3, T2, s + .25, yy + .02, T2 + .33, .012, .012, 5); g.tube(s + .77, yy - .3, T2, s + .77, yy + .02, T2 + .33, .012, .012, 5); }
    for (let k = 0; k < n / 9; k++) { const s = rng.range(.6, n - .8), i = Math.floor(s); if (isOpen(S.kind(0, i)) || isOpen(S.kind(0, Math.min(n - 1, i + 1)))) continue; M([L.plain, 0x8a8c88, 160]); const h = rng.range(1.1, 1.7), ww = rng.range(.25, .5); g.bbox(s, h, T2, s + ww, h + rng.range(.35, .7), T2 + .16, .012); g.tube(s + ww / 2, h, T2 + .06, s + ww / 2, .05, T2 + .06, .02, .02, 6, false); }
    // signs, awnings, canopies
    const F = S.m; if (front) front_(g, o, S, n, H, T2, rng, M, F);
    if (st.escape && !front && n >= 14 && (S.q + b.seed) % 2 === 0 && b.floors > 2) escape(g, b, S, n, T2, M);
  }
  g.frame(null);
}
const isOpen = k => k >= EDGE.DOORWAY && k <= EDGE.WINDOW_BROKEN, isD = k => k === EDGE.DOOR || k === EDGE.DOOR_OPEN;

function farFront(g, o, S, n, H, T2, M) {
  const { b, st } = o; let d0 = -1, d1 = -1; for (let s = 0; s < n; s++) if (isD(S.kind(0, s))) { if (d0 < 0) d0 = s; d1 = s + 1; } const dc = d0 < 0 ? n / 2 : (d0 + d1) / 2;
  if (b.type === 'hospital') { M([L.concrete, 0xb7b5ac, 150]); g.box(dc - 5.2, 2.75, T2, dc + 5.2, 3.2, T2 + 5.4); for (const s of [-4.7, 4.7]) g.box(dc + s - .2, -.12, T2 + 4.6, dc + s + .2, 2.75, T2 + 5); M([L.plain, 0x8f1d1b, 60]); g.box(dc - 3.52, 2.78, T2 + 5.4, dc + 3.52, 3.18, T2 + 5.42); }
  if (b.type === 'police') { M([L.concrete, 0xb0aea5, 140]); g.box(dc - 2, 2.35, T2, dc + 2, 2.55, T2 + 1.5); }
  if (st.porch) { M(st.roof); g.box(dc - 2, 2.5, T2, dc + 2, 2.8, T2 + 1.75); M(st.casing); for (const s of [-1.78, 1.78]) g.box(dc + s - .06, 0, T2 + 1.5, dc + s + .06, 2.5, T2 + 1.62); }
  if (st.pumps) { M([L.plain, 0xc0bdb2, 170]); g.box(n / 2 - 5.5, 4.3, 4, n / 2 + 5.5, 4.85, 12); for (const s of [-3, 3]) { M([L.plain, 0x8c8e8a, 150]); g.box(n / 2 + s - .15, -.8, 7.85, n / 2 + s + .15, 4.3, 8.15); for (const z of [6.5, 9.5]) g.box(n / 2 + s - .32, .05, z - .42, n / 2 + s + .32, 1.8, z + .42); } }
  if (st.awning) { M([L.fabric, [0x4f5a50, 0x6b3a32, 0x55585c][b.seed % 3], 170]); let s = 0; while (s < n) { if (!isOpen(S.kind(0, s))) { s++; continue; } let e = s; while (e < n && isOpen(S.kind(0, e))) e++; if (e - s >= 2) g.box(s, 2.1, T2, e, 2.3, T2 + 1); s = e; } }
}
function front_(g, o, S, n, H, T2, rng, M, F) {
  const { b, st } = o; let d0 = -1, d1 = -1; for (let s = 0; s < n; s++) if (isD(S.kind(0, s))) { if (d0 < 0) d0 = s; d1 = s + 1; } const dc = d0 < 0 ? n / 2 : (d0 + d1) / 2;
  const put = (type, s0, y0, s1, y1, z, k = 0) => { const u = signUV(type)(k); o.signList.push([F, s0, y0, s1, y1, z, u.u0, u.v0, u.u1, u.v1]); };
  if (st.sign) {
    const wS = Math.min(n - .8, 11.5), s0 = Math.max(.4, Math.min(n - .4 - wS, dc - wS / 2)), y0 = H > 4 ? 2.62 : 2.62, y1 = y0 + wS / 16 * 1.0; M([L.plain, 0x3c4042, 120]); g.bbox(s0 - .08, y0 - .08, T2, s0 + wS + .08, y1 + .08, T2 + .16, .02); put(b.type, s0, y0, s0 + wS, y1, T2 + .166, b.seed >>> 3);
    M([L.plain_metal, 0x3f4344, 100]); for (let s = s0 + .8; s < s0 + wS; s += 2.2) { g.tube(s, y1 + .08, T2 + .1, s, y1 + .32, T2 + .5, .014, .014, 6, false); g.tube(s, y1 + .34, T2 + .45, s, y1 + .22, T2 + .6, .05, .11, 9); }
  }
  if (st.awning) { let s = 0; while (s < n) { if (S.kind(0, s) !== EDGE.WINDOW && S.kind(0, s) !== EDGE.WINDOW_BROKEN && !isD(S.kind(0, s))) { s++; continue; } let e = s; while (e < n && isOpen(S.kind(0, e))) e++; if (e - s >= 2) { const c = [0x4f5a50, 0x6b3a32, 0x55585c][b.seed % 3], y0 = 2.52, a = s + .02, q = e - .02; M([L.fabric, c, 170]); const seg = Math.max(1, Math.round((q - a) / 1.2)); for (let i = 0; i < seg; i++) { const u0 = a + (q - a) * i / seg, u1 = a + (q - a) * (i + 1) / seg, um = (u0 + u1) / 2, sag = .05; for (const [p, r, h0, h1] of [[u0, um, 0, sag], [um, u1, sag, 0]]) { g.quad(p, y0 - .42 - h0, T2 + 1, r, y0 - .42 - h1, T2 + 1, r, y0, T2 + .01, p, y0, T2 + .01); g.quad(r, y0 - .44 - h1, T2 + 1, p, y0 - .44 - h0, T2 + 1, p, y0 - .02, T2 + .01, r, y0 - .02, T2 + .01); g.quad(p, y0 - .62 - h0 * 2, T2 + 1.005, r, y0 - .62 - h1 * 2, T2 + 1.005, r, y0 - .42 - h1, T2 + 1, p, y0 - .42 - h0, T2 + 1); g.quad(r, y0 - .62 - h1 * 2, T2 + .995, p, y0 - .62 - h0 * 2, T2 + .995, p, y0 - .42 - h0, T2 + .995, r, y0 - .42 - h1, T2 + .995); } } M([L.plain_metal, 0x4a4c4c, 120]); for (const u of [a + .05, q - .05]) { g.tube(u, y0 - .44, T2 + .98, u, y0 - .5, T2, .012, .012, 6, false); g.tube(u, y0 - .02, T2, u, y0 - .44, T2 + .98, .012, .012, 6, false); } } s = e; } }
  if (b.type === 'hospital') {
    const cw = 5.2, dp = 5.4; M([L.concrete, 0xb7b5ac, 150]); g.bbox(dc - cw, 2.75, T2, dc + cw, 3.2, T2 + dp, .03); M([L.plaster, 0x9da09a, 120]); g.ao = 140; g.quad(dc - cw + .3, 2.745, T2, dc + cw - .3, 2.745, T2, dc + cw - .3, 2.745, T2 + dp - .3, dc - cw + .3, 2.745, T2 + dp - .3); g.ao = 255;
    M([L.concrete, 0xa9a79f, 160]); for (const s of [dc - cw + .5, dc + cw - .5]) { g.tube(s, -.12, T2 + dp - .6, s, 2.76, T2 + dp - .6, .21, .21, 16); g.bbox(s - .32, -.13, T2 + dp - .92, s + .32, .12, T2 + dp - .28, .03); }
    put('hospital', dc - 3.52, 2.76, dc + 3.52, 3.2, T2 + dp + .006, 1); const yb = H - FLOOR_H * 1 + 2.42; put('hospital', n / 2 - 6.4, H + .12, n / 2 + 6.4, H + .92, T2 + .3, 0); M([L.plain, 0xa9a69c, 130]); g.box(n / 2 - 6.5, H + .06, T2, n / 2 + 6.5, H + .98, T2 + .294);
    M([L.plain, 0x8f1f1c, 70]); const cx = 5, cy = H + .55; g.bbox(cx - .14, cy - .42, T2, cx + .14, cy + .42, T2 + .1, .015); g.bbox(cx - .42, cy - .14, T2, cx + .42, cy + .14, T2 + .1, .015);
  }
  if (b.type === 'police') { M([L.concrete, 0xb0aea5, 140]); g.bbox(dc - 2, 2.35, T2, dc + 2, 2.55, T2 + 1.5, .02); M([L.plain_metal, 0x55595b, 90]); g.tube(dc - 1.8, 2.35, T2 + 1.4, dc - 1.8, 0, T2 + 1.4, .05, .05, 8); g.tube(dc + 1.8, 2.35, T2 + 1.4, dc + 1.8, 0, T2 + 1.4, .05, .05, 8); for (const s of [-2.3, 2.3]) { M([L.plain, 0x7f93a6, 40]); g.tube(dc + s, 1.95, T2 + .2, dc + s, 2.25, T2 + .2, .12, .12, 12); } }
  if (st.porch) { const pw = 1.9, dp = 1.7; M([L.planks, 0x9b9184, 150]); g.bbox(dc - pw, -.14, T2, dc + pw, 0, T2 + dp, .012); M(st.casing); for (const s of [-1, 1]) { g.bbox(dc + s * (pw - .12) - .06, 0, T2 + dp - .2, dc + s * (pw - .12) + .06, 2.5, T2 + dp - .08, .012); g.bbox(dc + s * (pw - .12) - .03, .82, T2, dc + s * (pw - .12) + .03, .88, T2 + dp - .2, .008); for (let k = .15; k < dp - .3; k += .16) g.box(dc + s * (pw - .12) - .014, .05, T2 + k, dc + s * (pw - .12) + .014, .82, T2 + k + .028, 12); } g.bbox(dc - pw, 2.5, T2, dc + pw, 2.66, T2 + dp, .012); M(st.roof); g.quad(dc - pw - .12, 2.68, T2 + dp + .14, dc + pw + .12, 2.68, T2 + dp + .14, dc + pw + .12, 3.12, T2, dc - pw - .12, 3.12, T2); M(st.casing); g._grow(6, 6); for (const s of [-1, 1]) { const x = dc + s * (pw + .11), i = g.n; g.vert(x, 2.66, T2 + dp + .13, s, 0, 0, 0, 0); g.vert(x, 2.66, T2, s, 0, 0, dp, 0); g.vert(x, 3.1, T2, s, 0, 0, dp, .4); s > 0 ? g.tri(i, i + 1, i + 2) : g.tri(i + 1, i, i + 2); } M([L.concrete, 0xa5a39b, 150]); g.bbox(dc - .8, -.45, T2 + dp, dc + .8, -.13, T2 + dp + .32, .015); }
  if (st.pumps) { // forecourt canopy with two pump islands
    const z0 = 5, z1 = 11, h = 4.3; M([L.plain, 0xc0bdb2, 170]); g.bbox(n / 2 - 5.5, h, z0 - 1, n / 2 + 5.5, h + .55, z1 + 1, .03); M([L.plain, 0x7e2a22, 120]); g.bbox(n / 2 - 5.54, h + .12, z0 - 1.04, n / 2 + 5.54, h + .3, z1 + 1.04, .02); put('gas', n / 2 - 2.8, h + .1, n / 2 + 2.8, h + .45, z1 + 1.05);
    for (const s of [-3, 3]) { M([L.plain, 0x8c8e8a, 150]); g.bbox(n / 2 + s - .15, -.8, (z0 + z1) / 2 - .15, n / 2 + s + .15, h, (z0 + z1) / 2 + .15, .02); M([L.concrete, 0xaaa89f, 150]); g.bbox(n / 2 + s - .55, -.8, z0 + .6, n / 2 + s + .55, .05, z1 - .6, .04); for (const z of [z0 + 1.5, z1 - 1.5]) { M([L.plain, 0xb0aca0, 160]); g.bbox(n / 2 + s - .32, .05, z - .42, n / 2 + s + .32, 1.65, z + .42, .04); M([L.plain, 0x15191a, 40]); for (const k of [-1, 1]) g.bbox(n / 2 + s + (k > 0 ? .315 : -.335), 1.05, z - .28, n / 2 + s + (k > 0 ? .335 : -.315), 1.45, z + .28, .006); M([L.plain, 0x7e2a22, 90]); g.bbox(n / 2 + s - .34, 1.65, z - .44, n / 2 + s + .34, 1.85, z + .44, .03); M([L.plain, 0x101111, 40]); g.tube(n / 2 + s + .34, 1.3, z + .4, n / 2 + s + .5, .35, z + .46, .02, .02, 6, false); g.tube(n / 2 + s + .5, .35, z + .46, n / 2 + s + .36, 1.0, z + .3, .02, .02, 6, false); } }
  }
}
function escape(g, b, S, n, T2, M) {
  const s0 = Math.floor(n / 2) - 3, W2 = 5.2, dp = 1.05; M([L.rust, 0x8a7f78, 130]);
  for (let f = 1; f < b.floors; f++) { const y = f * FLOOR_H + .02, a = s0, c = s0 + W2, z0 = T2 + .02, z1 = T2 + dp;
    for (let z = z0; z < z1; z += .115) g.box(a, y - .02, z, c, y + .012, z + .05); for (const s of [a, c - .05, (a + c) / 2]) { g.box(s, y - .07, z0, s + .05, y - .02, z1); g.tube(s + .025, y - .75, T2, s + .025, y - .06, z1 - .1, .016, .016, 5, false); }
    const rail = (x0, za, x1, zb) => { for (const h of [.5, 1]) g.tube(x0, y + h, za, x1, y + h, zb, .016, .016, 6, false); const L2 = Math.hypot(x1 - x0, zb - za), k = Math.max(1, Math.round(L2 / .16)); for (let i = 0; i <= k; i++) { const t = i / k, x = x0 + (x1 - x0) * t, z = za + (zb - za) * t; g.box(x - .007, y, z - .007, x + .007, y + 1, z + .007, 12); } }; rail(a, z1, c, z1); rail(a, z0, a, z1); rail(c - .02, z0, c - .02, z1);
    if (f > 1) { const y0 = y - FLOOR_H, flip = f % 2; for (let i = 0; i < 13; i++) { const t = i / 13, x = flip ? a + .5 + t * 3.6 : c - .5 - t * 3.6; g.box(x - .11, y0 + t * FLOOR_H + .2, z0 + .42, x + .11, y0 + t * FLOOR_H + .225, z1 - .08); } for (const z of [z0 + .4, z1 - .06]) { g.tube(flip ? a + .5 : c - .5, y0 + .1, z, flip ? a + 4.1 : c - 4.1, y + .02, z, .028, .028, 5, false); g.tube(flip ? a + .5 : c - .5, y0 + .95, z, flip ? a + 4.1 : c - 4.1, y + .9, z, .014, .014, 5, false); } } }
  { const x = s0 + .6, y1 = FLOOR_H; for (const s of [0, .42]) g.tube(x + s, 2.1, T2 + dp - .15, x + s, y1 + 1, T2 + dp - .15, .018, .018, 6); for (let h = 2.2; h < y1; h += .3) g.tube(x, h, T2 + dp - .15, x + .42, h, T2 + dp - .15, .011, .011, 5, false); }
}
function logs(g, S, n, H, T2, lo) {
  g.mat(L.bark_pine, 0xb59a7a, 100); const R = .135, st = .245, seg = lo ? 5 : 9; let row = 0;
  for (let y = R; y < H; y += st, row++) { let s = 0; const ext = row % 2 ? .28 : .16; while (s < n) { const k = S.kind(0, s), blocked = isOpen(k) && (isD(k) ? y < DOOR_H + .12 : y > SILL_H - .14 && y < WIN_TOP + .14); if (blocked) { s++; continue; } let e = s + 1; while (e < n) { const q = S.kind(0, e); if (isOpen(q) && (isD(q) ? y < DOOR_H + .12 : y > SILL_H - .14 && y < WIN_TOP + .14)) break; e++; } g.tube(s === 0 ? -T2 - ext : s + (s ? -.06 : 0), y, T2 - .01, e === n ? n + T2 + ext : e + .06, y, T2 - .01, R, R * .94, seg, true, .03); s = e; } }
}
// a tower's top: a plant room, and on the tallest a mast with a red cap so the skyline reads from every hill
function crown(g, o, lo, w, d, bx, M) {
  const { b } = o, h = hash32(b.seed, 41), pw = w * (.34 + (h & 7) / 70), pd = d * (.34 + (h >>> 3 & 7) / 70), ph = 3.4 + (h >>> 6 & 3) * .6, x = w / 2, z = d / 2;
  M(o.wall); bx(x - pw / 2, 0, z - pd / 2, x + pw / 2, ph, z + pd / 2, .03);
  M([L.concrete, 0x9e9c94, 150]); bx(x - pw / 2 - .15, ph, z - pd / 2 - .15, x + pw / 2 + .15, ph + .25, z + pd / 2 + .15, .03);
  M([L.plain_metal, 0x4b5154, 80]); for (let i = 0; i < 3; i++) { const lx = x - pw / 2 + pw * (i + .5) / 3; bx(lx - pw / 8, ph * .25, z + pd / 2, lx + pw / 8, ph * .8, z + pd / 2 + .06, .01); } // louvres
  if (b.floors < 20) return;
  const mh = 6 + b.floors * .35; M([L.plain_metal, 0x8e9193, 70]);
  if (lo) bx(x - .18, ph + .25, z - .18, x + .18, ph + mh, z + .18); else { g.tube(x, ph + .25, z, x, ph + mh, z, .22, .09, 8); for (const k of [.35, .65]) g.tube(x - 1.1, ph + mh * k, z, x + 1.1, ph + mh * k, z, .04, .04, 6); }
  M([L.plain, 0xd8261c, 0]); bx(x - .22, ph + mh, z - .22, x + .22, ph + mh + .4, z + .22, .02);
}
function roofClutter(g, o, rng, lo, w, d, bx, M) {
  const { b } = o, big = b.floors > 1 && w * d > 250; const spots = []; const free = (x, z, r) => { if (x < r + .5 || z < r + .5 || x > w - r - .5 || z > d - r - .5 || spots.some(s => Math.hypot(s[0] - x, s[1] - z) < s[2] + r)) return false; spots.push([x, z, r]); return true; };
  if (o.st.crown && free(w / 2, d / 2, Math.min(w, d) * .36)) crown(g, o, lo, w, d, bx, M);
  if (big && free(w * .3, d * .5, 2.6)) { M(o.wall); const x = w * .3, z = d * .5; bx(x - 1.9, 0, z - 1.6, x + 1.9, 2.5, z + 1.6, .02); M([L.concrete, 0xa8a69d, 150]); bx(x - 2.05, 2.5, z - 1.75, x + 2.05, 2.65, z + 1.75, .02); M([L.plain, 0x5b625e, 130]); bx(x - .45, .05, z + 1.58, x + .45, 2.05, z + 1.63, .01); }
  for (let i = 0; i < Math.min(9, w * d / 60); i++) { const x = rng.range(1.5, w - 1.5), z = rng.range(1.5, d - 1.5), s = rng.range(.6, 1.1); if (!free(x, z, s + .4)) continue; M([L.plain, 0xa3a59f, 170]); bx(x - s, .18, z - s * .7, x + s, 1.05 + s * .3, z + s * .7, .025); if (lo) continue; M([L.concrete, 0x9a988f, 150]); g.box(x - s * .9, 0, z - s * .8, x - s * .6, .2, z + s * .8); g.box(x + s * .6, 0, z - s * .8, x + s * .9, .2, z + s * .8); M([L.plain, 0x1a1c1d, 60]); g.tube(x, 1.05 + s * .3, z, x, 1.12 + s * .3, z, s * .5, s * .5, 16); for (let k = 0; k < 8; k++) g.box(x - s * .85, .3 + k * .09, z + s * .7, x + s * .85, .335 + k * .09, z + s * .7 + .012, 16); }
  if (b.type === 'apartment' && b.floors >= 3 && free(w * .72, d * .4, 1.8)) { const x = w * .72, z = d * .4; M([L.rust, 0x7d746c, 120]); for (const [i, j] of [[-1, -1], [1, -1], [-1, 1], [1, 1]]) { lo ? g.box(x + i - .05, 0, z + j - .05, x + i + .05, 2.4, z + j + .05) : g.tube(x + i, 0, z + j, x + i * .95, 2.4, z + j * .95, .05, .05, 6); } g.box(x - 1.3, 2.35, z - 1.3, x + 1.3, 2.45, z + 1.3); M([L.planks, 0x7d6c5a, 170]); g.tube(x, 2.45, z, x, 4.9, z, 1.35, 1.3, lo ? 10 : 22); if (!lo) { M([L.rust, 0x6f6660, 100]); for (const h of [2.7, 3.3, 3.9, 4.5]) g.tube(x, h, z, x, h + .05, z, 1.37, 1.37, 22, false); } M([L.roof_tiles, 0x8d8984, 120]); g.tube(x, 4.9, z, x, 5.8, z, 1.5, .05, lo ? 10 : 22); }
  if (!lo) for (let i = 0; i < 6; i++) { const x = rng.range(.8, w - .8), z = rng.range(.8, d - .8); if (!free(x, z, .25)) continue; M([L.plain_metal, 0x80827d, 140]); g.tube(x, 0, z, x, .7, z, .07, .07, 8); g.tube(x, .7, z, x, .82, z, .13, .1, 8); }
}
