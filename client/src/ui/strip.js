// The loudness strip and the compass, drawn as chalk lines. Distance runs outward from the middle, so a noise
// physically travels to the metre mark where it dies.
import { stripPos, STRIP_MAX, turn, SOUND_LABEL, roughly } from './logic.js';
import { sizeCanvas } from './dom.js';
const CHALK = '#e4e4d6', DIM = 'rgba(228,228,214,.55)', RED = '#ef7a63', SHADE = 'rgba(12,14,10,.6)';
const TRAVEL = .5, LINGER = 1.7, MARKS = [10, 50, 150, 400];
const font = (c, px, w = 600) => { c.font = `${w} ${px}px 'Archivo Narrow', 'Arial Narrow', sans-serif`; };

export class Strip {
  constructor(canvas, { marks = true, max = 26, gain = 1 } = {}) { this.gain = gain; this.cv = canvas; this.g = canvas.getContext('2d'); this.pulses = []; this.t = 0; this.marks = marks; this.max = max; this.bins = new Float32Array(26); this.phase = 0; }
  pulse(r, sharp = 1) { this.pulses.push({ r, t: this.t, sharp }); if (this.pulses.length > this.max) this.pulses.shift(); }
  /** dead: [distance, awake] pairs, drawn as scratches under the line at their distance */
  setDead(list) { const b = this.bins.map(() => 0); for (const [d, w] of list) if (d < STRIP_MAX) b[Math.min(b.length - 1, stripPos(d) * b.length | 0)] += w; for (let i = 0; i < b.length; i++) this.bins[i] += (b[i] - this.bins[i]) * .35; }
  draw(dt, level = 0) {
    this.t += dt; this.phase += dt; const cv = this.cv, g = this.g, q = sizeCanvas(cv), W = cv.width, H = cv.height, mid = W / 2, half = W / 2 - 4 * q, base = this.marks ? H * .5 : H * .55; if (!W) return;
    g.clearRect(0, 0, W, H); this.pulses = this.pulses.filter(p => this.t - p.t < TRAVEL + LINGER);
    if (this.marks) {
      const px = Math.max(10 * q, H * .155); font(g, px); g.textAlign = 'center'; g.textBaseline = 'alphabetic';
      for (const m of MARKS) for (const s of [-1, 1]) { const x = mid + s * stripPos(m) * half; g.fillStyle = SHADE; g.fillRect(x - q, base - 5 * q, 3 * q, 10 * q); g.fillStyle = DIM; g.fillRect(x, base - 4 * q, q, 8 * q); g.lineWidth = 3 * q; g.strokeStyle = SHADE; g.strokeText(m, x, H - 2 * q); g.fillStyle = DIM; g.fillText(m, x, H - 2 * q); }
      const n = this.bins.length; g.lineCap = 'round';
      for (let i = 0; i < n; i++) { const k = Math.min(7, this.bins[i]); if (k < .12) continue; for (const s of [-1, 1]) for (let j = 0; j < Math.ceil(k); j++) { const u = (i + (j * .618 + i * .37) % 1) / n, x = mid + s * u * half, l = (4 + (i * 7 + j * 5) % 5) * q * Math.min(1, .5 + k / 5); for (const [c, w] of [[SHADE, 4 * q], [RED, 1.7 * q]]) { g.globalAlpha = Math.min(1, k - j + .15); g.strokeStyle = c; g.lineWidth = w; g.beginPath(); g.moveTo(x, base + 6 * q); g.lineTo(x + ((j * 3 + i) % 3 - 1) * 2 * q, base + 6 * q + l); g.stroke(); } } g.globalAlpha = 1; }
    }
    const amp = u => { let a = 0; for (const p of this.pulses) { const end = stripPos(p.r), age = this.t - p.t, front = end * Math.min(1, age / TRAVEL) ** .8; if (u > front + .012) continue; const fade = age < TRAVEL ? 1 : 1 - (age - TRAVEL) / LINGER, die = Math.max(0, 1 - (u / end) ** 2.6), wake = Math.exp(-(front - u) * (age < TRAVEL ? 5 : 1.6)); a += (.42 + .58 * end) * fade * fade * die * (.35 + .65 * wake) * p.sharp; } return Math.min(1, a); };
    const lv = Math.max(level, 0), step = Math.max(1, 1.5 * q), pts = [];
    for (let x = -half; x <= half; x += step) { const u = Math.abs(x) / half, a = amp(u), k = u * 145, wob = Math.sin(k + 1.7 * Math.sin(k * .37)) * .62 + Math.sin(k * 2.31 + 4) * .38; pts.push(mid + x, base + wob * Math.sin(this.phase * 26 - u * 60) * a * base * .92 * this.gain + Math.sin(x * .021 / q + 3) * .7 * q + (Math.random() - .5) * a * 3 * q); }
    const line = () => { g.beginPath(); for (let i = 0; i < pts.length; i += 2) i ? g.lineTo(pts[i], pts[i + 1]) : g.moveTo(pts[0], pts[1]); g.stroke(); };
    g.lineJoin = 'round'; g.strokeStyle = SHADE; g.lineWidth = 4.5 * q; line(); g.strokeStyle = lv >= 100 ? RED : CHALK; g.lineWidth = 1.7 * q; line();
    if (this.marks && lv > 1.5) for (const s of [-1, 1]) { const x = mid + s * stripPos(lv) * half, y = base * .62; for (const [c, w] of [[SHADE, 5 * q], [lv >= 100 ? RED : CHALK, 2.2 * q]]) { g.strokeStyle = c; g.lineWidth = w; g.beginPath(); g.moveTo(x - s * 4 * q, base - y); g.quadraticCurveTo(x + s * 3 * q, base, x - s * 4 * q, base + y); g.stroke(); } }
  }
}

const POINTS = [['N', 0], ['E', 90], ['S', 180], ['W', 270]];
export class Compass {
  constructor(canvas) { this.cv = canvas; this.g = canvas.getContext('2d'); this.marks = []; this.t = 0; }
  /** something heard. key merges repeats (a car alarm is one mark, not fifty) */
  heard(key, kind, deg, dist, strong) { const m = this.marks.find(q => q.key === key) || (this.marks.push({ key }), this.marks.at(-1)); Object.assign(m, { kind, deg, dist, t: this.t, strong }); if (this.marks.length > 14) this.marks.shift(); }
  draw(dt, heading, span = 150) {
    this.t += dt; const cv = this.cv, g = this.g, q = sizeCanvas(cv), W = cv.width, H = cv.height, u = H / 58; if (!W) return; g.clearRect(0, 0, W, H); const X = deg => W / 2 + turn(heading, deg) / span * W, edge = x => Math.max(0, Math.min(1, Math.min(x, W - x) / (W * .16))), y = 28 * u;
    g.textAlign = 'center'; g.textBaseline = 'alphabetic';
    for (let d = 0; d < 360; d += 15) { const x = X(d); if (x < 0 || x > W) continue; g.globalAlpha = edge(x) * .85; const big = d % 45 === 0, l = (big ? 9 : 5) * u; if (d % 90 === 0) continue; g.fillStyle = SHADE; g.fillRect(x - 1.5 * q, y - l, 3 * q, l); g.fillStyle = CHALK; g.fillRect(x - .5 * q, y - l, q, l); }
    g.font = `700 ${22 * u}px 'Stardos Stencil', serif`; for (const [t, d] of POINTS) { const x = X(d); if (x < 0 || x > W) continue; g.globalAlpha = edge(x); g.lineWidth = 4 * q; g.strokeStyle = SHADE; g.lineJoin = 'round'; g.strokeText(t, x, y); g.fillStyle = CHALK; g.fillText(t, x, y); }
    g.globalAlpha = 1; g.fillStyle = CHALK; g.beginPath(); g.moveTo(W / 2, 7 * u); g.lineTo(W / 2 - 4.5 * u, 0); g.lineTo(W / 2 + 4.5 * u, 0); g.closePath(); g.strokeStyle = SHADE; g.lineWidth = 2 * q; g.stroke(); g.fill();
    this.marks = this.marks.filter(m => this.t - m.t < (m.strong ? 9 : 5)); const used = [];
    for (const m of [...this.marks].reverse()) {
      const age = this.t - m.t, life = m.strong ? 9 : 5, a = Math.min(1, (life - age) / 2); let x = X(m.deg); const off = x < W * .06 ? -1 : x > W * .94 ? 1 : 0; x = Math.max(W * .06, Math.min(W * .94, x)); const s = (5 + 9 * Math.exp(-age * 5)) * u;
      g.globalAlpha = a; for (const [c, w] of [[SHADE, 6 * q], [m.strong ? RED : CHALK, 2.4 * q]]) { g.strokeStyle = c; g.lineWidth = w; g.lineCap = 'round'; g.beginPath(); if (off) { g.moveTo(x - off * s * .5, y + 7 * u - s * .7); g.lineTo(x + off * s * .5, y + 7 * u); g.lineTo(x - off * s * .5, y + 7 * u + s * .7); } else { g.moveTo(x - s * .7, y + 5 * u); g.lineTo(x, y + 5 * u + s); g.lineTo(x + s * .7, y + 5 * u); } g.stroke(); }
      const txt = `${SOUND_LABEL[m.kind] || m.kind}, ${roughly(m.dist)}`; font(g, 14 * u); const w = g.measureText(txt).width, tx = Math.max(w / 2 + 4 * q, Math.min(W - w / 2 - 4 * q, x)); if (used.some(([p, r]) => Math.abs(p - tx) < (r + w) / 2 + 8 * q)) continue; used.push([tx, w]); g.lineWidth = 4 * q; g.strokeStyle = SHADE; g.strokeText(txt, tx, H - 3 * u); g.fillStyle = m.strong ? RED : CHALK; g.fillText(txt, tx, H - 3 * u);
    } g.globalAlpha = 1;
  }
}
