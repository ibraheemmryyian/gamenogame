// Image sampling, rectangle packing and UV-space rasterisation shared by the human and prop bakers.
import sharp from 'sharp';
import { writeAtomic } from './publish.mjs';
export async function loadImage(file, maxSize = 4096) {
  let s = sharp(file, { limitInputPixels: false }); const m = await s.metadata();
  if (Math.max(m.width, m.height) > maxSize) s = s.resize(maxSize, maxSize, { fit: 'inside' });
  const { data, info } = await s.toColourspace('srgb').ensureAlpha().raw().toBuffer({ resolveWithObject: true });
  return new Img(data, info.width, info.height);
}
// images exported without alpha (black background) get one from their brightness
export function keyBlack(im, lo = 14, hi = 40) { const d = im.data; let has = false; for (let i = 3; i < d.length; i += 4) if (d[i] < 250) { has = true; break; } if (!has) for (let i = 0; i < d.length; i += 4) { const m = Math.max(d[i], d[i + 1], d[i + 2]); d[i + 3] = m <= lo ? 0 : m >= hi ? 255 : (m - lo) / (hi - lo) * 255; } return im; }
export class Img {
  constructor(data, w, h) { this.data = data; this.w = w; this.h = h; this.mips = [this]; }
  mip(l) { // box-filtered halves, alpha weighted so transparent texels do not bleed in
    while (this.mips.length <= l) {
      const s = this.mips.at(-1); if (s.w < 2 || s.h < 2) break;
      const w = s.w >> 1, h = s.h >> 1, d = new Uint8Array(w * h * 4), a = s.data;
      for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) {
        const p = (y * 2 * s.w + x * 2) * 4, q = p + s.w * 4, o = (y * w + x) * 4, A = a[p + 3], B = a[p + 7], C = a[q + 3], D = a[q + 7], t = A + B + C + D;
        for (let c = 0; c < 3; c++) d[o + c] = t ? (a[p + c] * A + a[p + 4 + c] * B + a[q + c] * C + a[q + 4 + c] * D) / t : (a[p + c] + a[p + 4 + c] + a[q + c] + a[q + 4 + c]) / 4;
        d[o + 3] = t / 4;
      }
      this.mips.push(new Img(d, w, h));
    }
    return this.mips[Math.min(l, this.mips.length - 1)];
  }
  // gives transparent texels the colour of their surroundings, for garments whose uvs run past the painted area
  fill() {
    for (let l = 0; this.mip(l + 1) !== this.mips[l]; l++); const M = this.mips, top = M.at(-1); if (this.data.every((x, i) => i % 4 !== 3 || x > 250)) return this;
    for (let l = M.length - 1; l >= 0; l--) { const m = M[l], up = M[l + 1], d = m.data; for (let y = 0; y < m.h; y++) for (let x = 0; x < m.w; x++) { const i = (y * m.w + x) * 4, a = d[i + 3] / 255; if (a >= .98) continue; if (up) { const j = (Math.min(up.h - 1, y >> 1) * up.w + Math.min(up.w - 1, x >> 1)) * 4; for (let c = 0; c < 3; c++) d[i + c] = d[i + c] * a + up.data[j + c] * (1 - a); } } }
    void top; for (const m of M) for (let i = 3; i < m.data.length; i += 4) m.data[i] = 255; return this;
  }
  // bilinear, u right, v down, repeating. writes 0..255 floats into out
  sample(u, v, out) {
    const { w, h, data: d } = this; let x = (u - Math.floor(u)) * w - .5, y = (v - Math.floor(v)) * h - .5;
    let x0 = Math.floor(x), y0 = Math.floor(y); const fx = x - x0, fy = y - y0; x0 = (x0 + w) % w; y0 = (y0 + h) % h;
    const x1 = (x0 + 1) % w, y1 = (y0 + 1) % h, a = (y0 * w + x0) * 4, b = (y0 * w + x1) * 4, c = (y1 * w + x0) * 4, e = (y1 * w + x1) * 4;
    const A = (1 - fx) * (1 - fy), B = fx * (1 - fy), C = (1 - fx) * fy, D = fx * fy;
    for (let k = 0; k < 4; k++) out[k] = d[a + k] * A + d[b + k] * B + d[c + k] * C + d[e + k] * D;
    return out;
  }
}
// Skyline packer. rects: [{w,h}] gets x,y. returns false when it does not fit
export function pack(rects, W, H, pad) {
  let sky = [{ x: 0, y: 0, w: W }];
  for (const r of [...rects].sort((a, b) => b.h - a.h || b.w - a.w)) {
    const w = Math.ceil(r.w) + pad * 2, h = Math.ceil(r.h) + pad * 2; let best = null;
    for (let i = 0; i < sky.length; i++) {
      if (sky[i].x + w > W) break;
      let y = 0, left = w; for (let k = i; left > 0; k++) { y = Math.max(y, sky[k].y); left -= sky[k].w; }
      if (y + h <= H && (!best || y < best.y)) best = { x: sky[i].x, y };
    }
    if (!best) return false;
    r.x = best.x + pad; r.y = best.y + pad;
    const out = [], a = best.x, b = best.x + w; let put = false;
    for (const s of sky) {
      const e = s.x + s.w;
      if (s.x < a) out.push({ x: s.x, y: s.y, w: Math.min(e, a) - s.x });
      if (!put && e > a) { out.push({ x: a, y: best.y + h, w }); put = true; }
      if (e > b) out.push({ x: Math.max(s.x, b), y: s.y, w: e - Math.max(s.x, b) });
    }
    sky = out;
  }
  return true;
}
// largest common scale at which every chart fits
export function packScaled(charts, size, pad) {
  let lo = 0, hi = 20000, ok = null;
  for (let i = 0; i < 34; i++) {
    const s = (lo + hi) / 2, r = charts.map(c => ({ w: Math.max(2, Math.min(c.maxW, c.w * s)), h: Math.max(2, Math.min(c.maxH, c.h * s)) }));
    if (pack(r, size, size, pad)) { lo = s; ok = r; } else hi = s;
  }
  charts.forEach((c, i) => Object.assign(c.rect = {}, ok[i])); return lo;
}
// calls fn(texelIndex, wa, wb, wc) for each texel covered by the triangle (pixel coords), slightly grown
export function rasterTri(size, ax, ay, bx, by, cx, cy, fn, grow = .75) {
  const area = (bx - ax) * (cy - ay) - (by - ay) * (cx - ax); if (Math.abs(area) < 1e-9) return;
  const x0 = Math.max(0, Math.floor(Math.min(ax, bx, cx) - grow)), x1 = Math.min(size - 1, Math.ceil(Math.max(ax, bx, cx) + grow));
  const y0 = Math.max(0, Math.floor(Math.min(ay, by, cy) - grow)), y1 = Math.min(size - 1, Math.ceil(Math.max(ay, by, cy) + grow));
  const ia = 1 / area, ea = -grow * Math.hypot(cx - bx, cy - by) * Math.abs(ia), eb = -grow * Math.hypot(ax - cx, ay - cy) * Math.abs(ia), ec = -grow * Math.hypot(bx - ax, by - ay) * Math.abs(ia);
  for (let y = y0; y <= y1; y++) for (let x = x0; x <= x1; x++) {
    const px = x + .5, py = y + .5, wa = ((bx - px) * (cy - py) - (by - py) * (cx - px)) * ia, wb = ((cx - px) * (ay - py) - (cy - py) * (ax - px)) * ia, wc = 1 - wa - wb;
    if (wa >= ea && wb >= eb && wc >= ec) fn(y * size + x, wa, wb, wc);
  }
}
// spread covered texels outwards so mips and bilinear never touch background
export function dilate(size, mask, chans, steps) {
  let front = []; const S = size, N = [-1, 1, -S, S];
  for (let i = 0; i < S * S; i++) if (mask[i]) { const x = i % S; if ((x && !mask[i - 1]) || (x < S - 1 && !mask[i + 1]) || (i >= S && !mask[i - S]) || (i < S * S - S && !mask[i + S])) front.push(i); }
  for (let k = 0; k < steps && front.length; k++) {
    const next = [];
    for (const i of front) for (const o of N) {
      const j = i + o, x = i % S; if (j < 0 || j >= S * S || mask[j] || (o === -1 && !x) || (o === 1 && x === S - 1)) continue;
      mask[j] = 2; next.push(j); for (const [arr, n] of chans) for (let c = 0; c < n; c++) arr[j * n + c] = arr[i * n + c];
    }
    front = next;
  }
}
// file: a path (written atomically), or a function that gets the encoded bytes
export const webp = async (buf, w, h, ch, file, { q = 82, size = w } = {}) => { let s = sharp(buf, { raw: { width: w, height: h, channels: ch } }); if (size !== w) s = s.resize(size, Math.max(1, Math.round(h * size / w)), { kernel: 'lanczos3' }); return s.webp({ quality: q, alphaQuality: 90, smartSubsample: true, effort: 4 }).toBuffer().then(b => typeof file === 'function' ? file(b) : writeAtomic(file, b)); };

// Orthographic render of textured primitives. right/up/dir are unit vectors (dir points towards the camera).
// prims: {pos,nrm,uv,index,img,cut,tint}. Returns straight-alpha rgba, a tangent-space normal (x right, y up in the image) and depth.
export function orthoRender(prims, { right, up, dir, cx, cy, halfW, halfH, w, h, ss = 2, shade = null }) {
  const W = w * ss, H = h * ss, z = new Float32Array(W * H).fill(-1e9), rgb = new Float32Array(W * H * 3), n = new Float32Array(W * H * 3), s4 = [0, 0, 0, 0], d3 = (a, i, b) => a[i] * b[0] + a[i + 1] * b[1] + a[i + 2] * b[2];
  for (const p of prims) {
    const nv = p.pos.length / 3, X = new Float32Array(nv), Y = new Float32Array(nv), Z = new Float32Array(nv), kx = W / (2 * halfW), ky = H / (2 * halfH);
    for (let i = 0; i < nv; i++) { X[i] = (d3(p.pos, i * 3, right) - cx + halfW) * kx; Y[i] = (halfH - d3(p.pos, i * 3, up) + cy) * ky; Z[i] = d3(p.pos, i * 3, dir); }
    const a0 = p.index[0], tw = p.img ? p.img.w : 1, ti = p.tint || [1, 1, 1]; let img = p.img;
    if (img) { let ua = 0, pa = 0; for (let t = 0; t < p.index.length; t += 3 * Math.max(1, Math.floor(p.index.length / 6000))) { const [a, b, c] = [p.index[t], p.index[t + 1], p.index[t + 2]]; pa += Math.abs((X[b] - X[a]) * (Y[c] - Y[a]) - (Y[b] - Y[a]) * (X[c] - X[a])); ua += Math.abs((p.uv[b * 2] - p.uv[a * 2]) * (p.uv[c * 2 + 1] - p.uv[a * 2 + 1]) - (p.uv[b * 2 + 1] - p.uv[a * 2 + 1]) * (p.uv[c * 2] - p.uv[a * 2])) * img.w * img.h; } img = img.mip(Math.max(0, Math.round(Math.log2(Math.sqrt(ua / Math.max(1e-6, pa)) || 1)))); }
    for (let t = 0; t < p.index.length; t += 3) {
      const a = p.index[t], b = p.index[t + 1], c = p.index[t + 2], ax = X[a], ay = Y[a], bx = X[b], by = Y[b], qx = X[c], qy = Y[c], A = (bx - ax) * (qy - ay) - (by - ay) * (qx - ax); if (Math.abs(A) < 1e-7) continue;
      const x0 = Math.max(0, Math.ceil(Math.min(ax, bx, qx) - .5)), x1 = Math.min(W - 1, Math.floor(Math.max(ax, bx, qx) - .5)), y0 = Math.max(0, Math.ceil(Math.min(ay, by, qy) - .5)), y1 = Math.min(H - 1, Math.floor(Math.max(ay, by, qy) - .5));
      for (let y = y0; y <= y1; y++) for (let x = x0; x <= x1; x++) {
        const px = x + .5, py = y + .5, wa = ((bx - px) * (qy - py) - (by - py) * (qx - px)) / A, wb = ((qx - px) * (ay - py) - (qy - py) * (ax - px)) / A, wc = 1 - wa - wb; if (wa < 0 || wb < 0 || wc < 0) continue;
        const o = y * W + x, d = Z[a] * wa + Z[b] * wb + Z[c] * wc; if (d <= z[o]) continue;
        if (img) { img.sample(p.uv[a * 2] * wa + p.uv[b * 2] * wb + p.uv[c * 2] * wc, p.uv[a * 2 + 1] * wa + p.uv[b * 2 + 1] * wb + p.uv[c * 2 + 1] * wc, s4); if (p.cut && s4[3] < 110) continue; } else s4[0] = s4[1] = s4[2] = 160;
        z[o] = d; let nx = p.nrm[a * 3] * wa + p.nrm[b * 3] * wb + p.nrm[c * 3] * wc, ny = p.nrm[a * 3 + 1] * wa + p.nrm[b * 3 + 1] * wb + p.nrm[c * 3 + 1] * wc, nz = p.nrm[a * 3 + 2] * wa + p.nrm[b * 3 + 2] * wb + p.nrm[c * 3 + 2] * wc;
        let r = nx * right[0] + ny * right[1] + nz * right[2], u = nx * up[0] + ny * up[1] + nz * up[2], f = nx * dir[0] + ny * dir[1] + nz * dir[2]; if (f < 0) { r = -r; u = -u; f = -f; }
        n[o * 3] = r; n[o * 3 + 1] = u; n[o * 3 + 2] = f; let g = shade ? shade(d, px / W, py / H) : 1; if (p.col) g *= p.col[a * 3] * wa + p.col[b * 3] * wb + p.col[c * 3] * wc; rgb[o * 3] = s4[0] * ti[0] * g; rgb[o * 3 + 1] = s4[1] * ti[1] * g; rgb[o * 3 + 2] = s4[2] * ti[2] * g;
      }
    }
  }
  const out = new Uint8Array(w * h * 4), nm = new Uint8Array(w * h * 3), acc = new Float32Array(w * h * 7), mask = new Uint8Array(w * h);
  for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) { const o = y * W + x; if (z[o] < -1e8) continue; const q = ((y / ss | 0) * w + (x / ss | 0)) * 7; for (let k = 0; k < 3; k++) { acc[q + k] += rgb[o * 3 + k]; acc[q + 3 + k] += n[o * 3 + k]; } acc[q + 6]++; }
  const col = new Float32Array(w * h * 3), no = new Float32Array(w * h * 3), al = new Float32Array(w * h);
  for (let i = 0; i < w * h; i++) { const c = acc[i * 7 + 6]; if (!c) continue; mask[i] = 1; al[i] = c / (ss * ss); for (let k = 0; k < 3; k++) { col[i * 3 + k] = acc[i * 7 + k] / c; no[i * 3 + k] = acc[i * 7 + 3 + k] / c; } }
  if (w === h) dilate(w, mask, [[col, 3], [no, 3]], 24);
  for (let i = 0; i < w * h; i++) { for (let k = 0; k < 3; k++) out[i * 4 + k] = mask[i] ? Math.min(255, col[i * 3 + k]) : 60; out[i * 4 + 3] = al[i] * 255; const x = no[i * 3], y = no[i * 3 + 1], f = no[i * 3 + 2], l = Math.hypot(x, y, f) || 1; nm[i * 3] = (x / l * .5 + .5) * 255; nm[i * 3 + 1] = (y / l * .5 + .5) * 255; nm[i * 3 + 2] = ((mask[i] ? f / l : 1) * .5 + .5) * 255; }
  return { rgba: Buffer.from(out), normal: Buffer.from(nm), w, h };
}
