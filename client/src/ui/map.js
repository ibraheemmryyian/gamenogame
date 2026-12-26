// Paper map, surveyed from the generated world: contours, woods, roads, buildings, water. Your own notes sit on top.
import { N, HALF, TGRID, TN, WATER_Y } from '../../../shared/constants.js';
import { sizeCanvas } from './dom.js';
const INK = '#2b3026', ROAD = '#6d6650';
export function drawBase(world, S = 2048) {
  const c = document.createElement('canvas'); c.width = c.height = S; const g = c.getContext('2d'), k = S / N, H = world.H; g.fillStyle = '#c3c9b4'; g.fillRect(0, 0, S, S);
  // woods as soft tone, water as wash: per terrain vertex
  const t = document.createElement('canvas'); t.width = t.height = TN; const tg = t.getContext('2d'), im = tg.createImageData(TN, TN), wood = new Float32Array(TN * TN);
  for (const q of world.trees) { const i = (q.x + HALF) / TGRID | 0, j = (q.z + HALF) / TGRID | 0; for (let a = -1; a <= 1; a++) for (let b = -1; b <= 1; b++) { const p = (j + a) * TN + i + b; if (p >= 0 && p < wood.length) wood[p] += a || b ? .12 : .3; } }
  for (let j = 0; j < TN; j++) for (let i = 0; i < TN; i++) { const p = j * TN + i, h = H[p], o = p * 4, dx = (H[p + (i < TN - 1 ? 1 : 0)] - h) - (H[Math.min(H.length - 1, p + TN)] - h), sh = Math.max(-1, Math.min(1, dx / 5)); if (h < WATER_Y) im.data.set([84, 116, 122, 150], o); else { const w = Math.min(1, wood[p]); im.data.set(sh > 0 ? [96, 108, 72, w * 95 + sh * 20] : [58, 66, 46, w * 95 - sh * 60], o); } }
  tg.putImageData(im, 0, 0); g.imageSmoothingQuality = 'high'; g.drawImage(t, 0, 0, S * TN * TGRID / N, S * TN * TGRID / N);
  // contours by marching squares
  const cs = TGRID * k; for (let lv = 0; lv < 120; lv += 5) {
    g.beginPath(); for (let j = 0; j < TN - 1; j++) for (let i = 0; i < TN - 1; i++) {
      const a = H[j * TN + i] - lv, b = H[j * TN + i + 1] - lv, d = H[(j + 1) * TN + i] - lv, e = H[(j + 1) * TN + i + 1] - lv, id = (a > 0) | (b > 0) << 1 | (e > 0) << 2 | (d > 0) << 3; if (!id || id === 15) continue;
      const T = [i + a / (a - b), j], R = [i + 1, j + b / (b - e)], B = [i + d / (d - e), j + 1], L = [i, j + a / (a - d)], seg = { 1: [L, T], 2: [T, R], 3: [L, R], 4: [R, B], 5: [L, T, R, B], 6: [T, B], 7: [L, B], 8: [L, B], 9: [T, B], 10: [T, R, L, B], 11: [R, B], 12: [L, R], 13: [T, R], 14: [L, T] }[id];
      for (let s = 0; s < seg.length; s += 2) { g.moveTo(seg[s][0] * cs, seg[s][1] * cs); g.lineTo(seg[s + 1][0] * cs, seg[s + 1][1] * cs); }
    } g.strokeStyle = lv === 0 ? 'rgba(52,86,94,.95)' : lv % 25 === 0 ? 'rgba(122,92,58,.55)' : 'rgba(122,92,58,.26)'; g.lineWidth = lv === 0 ? 2 : 1; g.stroke();
  }
  g.lineCap = 'butt'; g.lineJoin = 'round'; for (const pass of [0, 1]) for (const kind of ['dirt', 'street', 'highway']) for (const r of world.roads) { if (r.kind !== kind) continue; g.beginPath(); r.pts.forEach(([x, z], i) => i ? g.lineTo(x * k, z * k) : g.moveTo(x * k, z * k)); g.setLineDash(kind === 'dirt' ? [7, 6] : []); const w = kind === 'street' ? r.half * 2 * k * .8 : kind === 'highway' ? 7 : 2.4; if (kind === 'dirt') { if (pass) { g.strokeStyle = ROAD; g.lineWidth = w; g.stroke(); } } else { g.strokeStyle = pass ? '#dfe0cc' : INK; g.lineWidth = pass ? w : w + 3; g.stroke(); } } g.setLineDash([]);
  for (const p of world.parks) { g.fillStyle = 'rgba(92,110,66,.35)'; g.fillRect(p.x0 * k, p.z0 * k, (p.x1 - p.x0) * k, (p.z1 - p.z0) * k); }
  for (const b of world.buildings) { g.fillStyle = b.type === 'hospital' ? '#7d2a20' : INK; g.fillRect(b.x * k, b.z * k, b.w * k, b.d * k); }
  g.strokeStyle = INK; g.lineWidth = 2; for (const f of world.fences) g.strokeRect(f.x0 * k, f.z0 * k, (f.x1 - f.x0) * k, (f.z1 - f.z0) * k); return c;
}
export class PaperMap {
  constructor(canvas) { this.cv = canvas; this.g = canvas.getContext('2d'); this.zoom = 1; this.cx = this.cz = N / 2; this.base = null; }
  setWorld(w) { this.world = w; this.base = null; }
  scale() { return Math.max(this.cv.width, this.cv.height) / N * this.zoom; }
  clamp() { const s = this.scale(), hw = this.cv.width / 2 / s, hh = this.cv.height / 2 / s; this.cx = hw * 2 > N ? N / 2 : Math.max(hw, Math.min(N - hw, this.cx)); this.cz = hh * 2 > N ? N / 2 : Math.max(hh, Math.min(N - hh, this.cz)); }
  toWorld(px, py) { const s = this.scale(), q = this.cv.width / this.cv.clientWidth; return { x: (px * q - this.cv.width / 2) / s + this.cx - HALF, z: (py * q - this.cv.height / 2) / s + this.cz - HALF }; }
  pan(dx, dy) { const s = this.scale(), q = this.cv.width / this.cv.clientWidth; this.cx -= dx * q / s; this.cz -= dy * q / s; }
  zoomAt(px, py, f) { const a = this.toWorld(px, py); this.zoom = Math.max(1, Math.min(9, this.zoom * f)); const b = this.toWorld(px, py); this.cx += a.x - b.x; this.cz += a.z - b.z; }
  centre(x, z, zoom) { this.cx = x + HALF; this.cz = z + HALF; if (zoom) this.zoom = zoom; }
  draw({ me, notes, homes = [], shaking = [], events = [] }) {
    if (!this.world) return; this.base ||= drawBase(this.world); const q = sizeCanvas(this.cv), g = this.g, W = this.cv.width, H = this.cv.height; if (!W) return; this.clamp(); const s = this.scale(), B = this.base.width / N; g.setTransform(1, 0, 0, 1, 0, 0); g.fillStyle = '#c3c9b4'; g.fillRect(0, 0, W, H); g.imageSmoothingQuality = 'high'; const X = x => (x - this.cx) * s + W / 2, Z = z => (z - this.cz) * s + H / 2; g.drawImage(this.base, X(0), Z(0), N * s, N * s);
    const px = parseFloat(getComputedStyle(this.cv).fontSize) * q, halo = (t, x, y, col) => { g.lineJoin = 'round'; g.lineWidth = 4 * q; g.strokeStyle = 'rgba(195,201,180,.9)'; g.strokeText(t, x, y); g.fillStyle = col; g.fillText(t, x, y); };
    g.textAlign = 'center'; g.textBaseline = 'middle'; g.font = `600 ${px * .95}px 'Archivo Narrow', sans-serif`; for (const p of this.world.sites) halo(p.name, X(p.x), Z(p.z - p.r) - px * .8, INK);
    const hs = this.world.buildings.find(b => b.type === 'hospital'); if (hs) halo('Mercy Hospital', X(hs.x + hs.w / 2), Z(hs.z) - px * .7, '#7d2a20'); g.font = `700 ${px * 1.15}px 'Stardos Stencil', serif`; if (this.zoom < 5) halo('Old Town', X(this.world.cityMid[0]), Z(this.world.city.z0) - px * 1.1, INK);
    for (const [b, lv] of shaking) { const o = this.world.buildings[b]; if (!o) continue; g.strokeStyle = `rgba(156,42,32,${.4 + lv * .6})`; g.lineWidth = 2.5 * q; for (let i = 0; i < 3; i++) { g.beginPath(); g.ellipse(X(o.x + o.w / 2), Z(o.z + o.d / 2), (o.w * .7 + i * 5) * s, (o.d * .8 + i * 5) * s, i * .2, 0, 6.29); g.stroke(); } }
    for (const o of homes) { const x = X(o.x + HALF), y = Z(o.z + HALF); g.strokeStyle = '#3d5a5c'; g.lineWidth = 2.5 * q; g.beginPath(); g.moveTo(x - 7 * q, y); g.lineTo(x, y - 7 * q); g.lineTo(x + 7 * q, y); g.lineTo(x + 5 * q, y); g.lineTo(x + 5 * q, y + 6 * q); g.lineTo(x - 5 * q, y + 6 * q); g.lineTo(x - 5 * q, y); g.stroke(); }
    g.font = `400 ${px * 1.6}px 'Nanum Pen Script', cursive`; g.textAlign = 'left'; for (const n of notes) { const x = X(n.x + HALF), y = Z(n.z + HALF); g.strokeStyle = '#3d5a5c'; g.lineWidth = 2.6 * q; g.beginPath(); g.moveTo(x - 5 * q, y - 5 * q); g.lineTo(x + 5 * q, y + 5 * q); g.moveTo(x + 5 * q, y - 6 * q); g.lineTo(x - 5 * q, y + 5 * q); g.stroke(); halo(n.text, x + 10 * q, y, '#3d5a5c'); }
    g.font = `700 ${px * 1.05}px 'Archivo Narrow', sans-serif`; g.textAlign = 'center'; for (const e of events) { const x = X(e.x + HALF), y = Z(e.z + HALF), red = e.strong ? '#9c2a20' : '#3d5a5c'; g.strokeStyle = red; g.lineWidth = 2.4 * q; if (e.r > 4) { g.setLineDash([6 * q, 5 * q]); g.beginPath(); g.arc(x, y, e.r * s, 0, 6.29); g.stroke(); g.setLineDash([]); } g.beginPath(); g.arc(x, y, 6 * q, 0, 6.29); g.moveTo(x - 10 * q, y); g.lineTo(x + 10 * q, y); g.moveTo(x, y - 10 * q); g.lineTo(x, y + 10 * q); g.stroke(); halo(e.label, x, y - 16 * q, red); } // world events: an area while it is only a rumour, a cross once it is down
    if (me) { const x = X(me.x + HALF), y = Z(me.z + HALF); g.save(); g.translate(x, y); g.rotate(Math.PI - me.yaw); g.beginPath(); g.moveTo(0, -11 * q); g.lineTo(7 * q, 8 * q); g.lineTo(0, 4 * q); g.lineTo(-7 * q, 8 * q); g.closePath(); g.fillStyle = '#9c2a20'; g.strokeStyle = 'rgba(228,232,214,.95)'; g.lineWidth = 2.5 * q; g.stroke(); g.fill(); g.restore(); }
    // scale bar and north
    const m = [500, 200, 100, 50].find(v => v * s < W * .22) || 50, y = H - px * 1.4, x0 = px * 1.4; g.strokeStyle = INK; g.lineWidth = 2 * q; g.beginPath(); g.moveTo(x0, y - 5 * q); g.lineTo(x0, y); g.lineTo(x0 + m * s, y); g.lineTo(x0 + m * s, y - 5 * q); g.stroke(); g.font = `600 ${px * .9}px 'Archivo Narrow', sans-serif`; g.textAlign = 'left'; halo(`${m} m`, x0 + m * s + 7 * q, y - 3 * q, INK); g.textAlign = 'center'; g.font = `700 ${px * 1.4}px 'Stardos Stencil', serif`; halo('N', W - px * 1.8, px * 2.6, INK); g.beginPath(); g.moveTo(W - px * 1.8, px * .7); g.lineTo(W - px * 2.2, px * 1.7); g.lineTo(W - px * 1.4, px * 1.7); g.fill();
  }
}
