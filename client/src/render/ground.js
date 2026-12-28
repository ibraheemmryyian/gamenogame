// Terrain, roads, pavements with kerbs, lake.
import * as THREE from 'three';
import { N, HALF, TGRID, TN, WATER_Y } from '../../../shared/constants.js';
import { patch, U, clamp } from './core.js';
import { noise2, fbm } from '../../../shared/rng.js';
import { L, ARRAY_GLSL, arrayUniforms } from './materials.js';
import { Geo } from './geo.js';

export const KERB = 0.12; // pavement rises this much over the street; equals building floors above ground
const CH = 64, NC = N / CH, BL = 4;

export class Ground {
  constructor(world, arr, surfMat) {
    this.world = world; this.group = new THREE.Group(); this.group.name = 'ground';
    const C = world.city; this.C = C;
    this.blockAt = (cx, cz) => { // city block raised above the street?
      const u = cx - C.x0, v = cz - C.z0; if (u < 0 || v < 0 || u >= C.size || v >= C.size) return false;
      return u % (C.block + C.street) >= C.street && v % (C.block + C.street) >= C.street;
    };
    this._normals(); this._control();
    this.mat = this._material(arr);
    this.chunks = [];
    for (let j = 0; j < NC; j++) for (let i = 0; i < NC; i++) {
      const c = { i, j, cx: (i + .5) * CH - HALF, cz: (j + .5) * CH - HALF, lod: -1, meshes: [] };
      const q = this.world.heightAt(c.cx, c.cz); c.y = q; this.chunks.push(c);
    }
    this.blocks = []; for (let j = 0; j < NC; j += BL) for (let i = 0; i < NC; i += BL) this.blocks.push({ list: this.chunks.filter(c => c.i >= i && c.i < i + BL && c.j >= j && c.j < j + BL), mesh: null });
    this._slabs(surfMat); this._water(); this._skirt();
  }
  /** rendered ground minus simulated ground at world x,z (outside buildings) */
  offset(x, z) { const cx = Math.floor(x + HALF), cz = Math.floor(z + HALF); if (cx < 0 || cz < 0 || cx >= N || cz >= N || this.world.bOf[cz * N + cx] >= 0) return 0; return this.blockAt(cx, cz) ? KERB : 0; }
  _normals() {
    const H = this.world.H, nx = this.nx = new Float32Array(TN * TN), nz = this.nz = new Float32Array(TN * TN);
    for (let j = 0; j < TN; j++) for (let i = 0; i < TN; i++) {
      const a = H[j * TN + Math.max(0, i - 1)], b = H[j * TN + Math.min(TN - 1, i + 1)], c = H[Math.max(0, j - 1) * TN + i], d = H[Math.min(TN - 1, j + 1) * TN + i];
      nx[j * TN + i] = (a - b) / (2 * TGRID); nz[j * TN + i] = (c - d) / (2 * TGRID);
    }
  }
  _bil(A, x, z) { const gx = clamp(x / TGRID, 0, TN - 1.001), gz = clamp(z / TGRID, 0, TN - 1.001), i = gx | 0, j = gz | 0, u = gx - i, v = gz - j, q = j * TN + i; return (A[q] * (1 - u) + A[q + 1] * u) * (1 - v) + (A[q + TN] * (1 - u) + A[q + TN + 1] * u) * v; }
  _control() {
    const w = this.world, S = N, half = THREE.DataUtils.toHalfFloat, big = 40;
    const lat = new Float32Array(S * S).fill(big), dl = new Float32Array(S * S).fill(big), al = new Float32Array(S * S);
    for (const r of w.roads) {
      if (r.kind === 'street') continue; const hw = r.kind === 'highway', A = hw ? lat : dl, sc = hw ? 1 : 3 / r.half, R = r.half + 9; let run = 0;
      for (let s = 0; s < r.pts.length - 1; s++) {
        const [ax, az] = r.pts[s], [bx, bz] = r.pts[s + 1], lx = bx - ax, lz = bz - az, len = Math.hypot(lx, lz), ex = lx / len, ez = lz / len;
        for (let z = Math.max(0, Math.floor(Math.min(az, bz) - R)); z <= Math.min(S - 1, Math.max(az, bz) + R); z++) for (let x = Math.max(0, Math.floor(Math.min(ax, bx) - R)); x <= Math.min(S - 1, Math.max(ax, bx) + R); x++) {
          const px = x + .5 - ax, pz = z + .5 - az, t = clamp(px * ex + pz * ez, 0, len), qx = px - ex * t, qz = pz - ez * t, d = Math.hypot(qx, qz); if (d > R) continue;
          const sg = (ex * pz - ez * px) >= 0 ? 1 : -1, q = z * S + x;
          if (d * sc < Math.abs(A[q])) { A[q] = d * sc * sg; if (hw) al[q] = run + t; }
        }
        run += len;
      }
    }
    const c1 = new Uint16Array(S * S * 4), PER = 12;
    for (let i = 0; i < S * S; i++) { const a = al[i] / PER * Math.PI * 2; c1[i * 4] = half(lat[i]); const ok = lat[i] !== big ? 1 : 0; c1[i * 4 + 1] = half(Math.abs(dl[i])); c1[i * 4 + 2] = half(Math.cos(a) * ok); c1[i * 4 + 3] = half(Math.sin(a) * ok); }
    const t1 = new THREE.DataTexture(c1, S, S, THREE.RGBAFormat, THREE.HalfFloatType); t1.magFilter = t1.minFilter = THREE.LinearFilter; t1.needsUpdate = true;
    const c2 = new Uint8Array(S * S * 4);
    const blob = (x, z, r, ch, k) => { for (let j = Math.max(0, Math.floor(z - r)); j <= Math.min(S - 1, z + r); j++) for (let i = Math.max(0, Math.floor(x - r)); i <= Math.min(S - 1, x + r); i++) { const d = Math.hypot(i + .5 - x, j + .5 - z) / r; if (d < 1) { const q = (j * S + i) * 4 + ch; c2[q] = Math.min(255, c2[q] + k * (1 - d * d)); } } };
    for (const t of w.trees) blob(t.x + HALF, t.z + HALF, 6 * t.s, 0, 170);
    for (const b of w.buildings) for (let z = Math.max(0, b.z - 5); z < b.z + b.d + 5; z++) for (let x = Math.max(0, b.x - 5); x < b.x + b.w + 5; x++) { const dx = Math.max(b.x - x, 0, x - b.x - b.w + 1), dz = Math.max(b.z - z, 0, z - b.z - b.d + 1), q = (z * S + x) * 4 + 1; c2[q] = Math.max(c2[q], 255 * (1 - Math.hypot(dx, dz) / 5)); }
    for (const s of w.sites) { if (s.kind === 'farm' || s.kind === 'camp' || s.kind === 'lumber') continue; blob(s.x, s.z, s.r * 1.1, 2, 300); }
    for (const f of w.fences) for (const g of f.gates) { const X = g.dir === 1 ? f.x1 : g.dir === 3 ? f.x0 : g.at + g.w / 2, Z = g.dir === 1 || g.dir === 3 ? g.at + g.w / 2 : g.dir === 0 ? f.z0 : f.z1; blob(X, Z, 12, 2, 255); }
    // alpha = where grass blades may grow
    for (let z = 1; z < S - 1; z++) for (let x = 1; x < S - 1; x++) { const i = z * S + x; let ok = !w.surface[i] || (w.surface[i] === 4 && false); if (ok) for (const q of [i, i - 1, i + 1, i - S, i + S]) if (w.bOf[q] >= 0 || (w.surface[q] && w.surface[q] !== 4)) { ok = false; break; } if (ok && this.blockAt(x, z)) { const P = this.C.block + this.C.street, a = (x - this.C.x0) % P - this.C.street, b = (z - this.C.z0) % P - this.C.street; ok = a >= 5 && b >= 5 && a < this.C.block - 5 && b < this.C.block - 5; } c2[i * 4 + 3] = ok ? 255 * (1 - .75 * c2[i * 4 + 2] / 255) : 0; }
    const t2 = new THREE.DataTexture(c2, S, S); t2.magFilter = THREE.LinearFilter; t2.minFilter = THREE.LinearFilter; t2.needsUpdate = true;
    this.ctl1 = t1; this.ctl2 = t2; this.c2 = c2; this.lat = lat; this.dl = dl;
  }
  _material(arr) {
    const C = this.C, m = new THREE.MeshStandardMaterial({ roughness: 1, metalness: 0 });
    return patch(m, {
      key: 'terrain', uniforms: { ...arrayUniforms(arr), uC1: { value: this.ctl1 }, uC2: { value: this.ctl2 }, uCity: { value: new THREE.Vector4(C.x0, C.z0, C.block + C.street, C.size) } },
      fragPars: ARRAY_GLSL + /* glsl */`uniform sampler2D uC1; uniform sampler2D uC2; uniform vec4 uCity; vec4 hA; vec4 hN; float hPud;
void lay(float id, float w, vec2 p, vec3 n0, float broken){
  if (w < 0.015) return; vec2 a = p * uScale[int(id+0.5)], b = mat2(0.83,-0.55,0.55,0.83) * a * 0.61 + 0.37;
  float k = smoothstep(0.35, 0.65, n0.g) * broken; vec4 A = vec4(0.0), M = vec4(0.0); vec2 ax = dFdx(a), ay = dFdy(a), bx = dFdx(b), by = dFdy(b);
  if (k < 0.99) { A += textureGrad(uAlb, vec3(a, id), ax, ay) * (1.0-k); M += textureGrad(uNrm, vec3(a, id), ax, ay) * (1.0-k); }
  if (k > 0.01) { A += textureGrad(uAlb, vec3(b, id), bx, by) * k; vec4 q = textureGrad(uNrm, vec3(b, id), bx, by); q.xy = (mat2(0.83,0.55,-0.55,0.83) * (q.xy*2.0-1.0))*0.5+0.5; M += q * k; }
  hA += A * w; hN += M * w;
}
float lineAt(float x, float c, float w, float aa){ return 1.0 - smoothstep(w*0.5 - aa, w*0.5 + aa, abs(x - c)); }`,
      fragColor: /* glsl */`
vec2 cp = vWP.xz + ${HALF}.0; vec4 c1 = texture2D(uC1, cp / ${N}.0), c2 = texture2D(uC2, cp / ${N}.0); if (length(c1.ba) < 0.9) c1.r = 40.0; // sign is only meaningful near a highway
vec3 n1 = texture2D(uNoise, cp * 0.021).rgb, n2 = texture2D(uNoise, cp * 0.0043).rgb, n3 = texture2D(uNoise, cp * 0.17).rgb;
vec3 gN = normalize(transpose(mat3(viewMatrix)) * normalize(vNormal)); float slope = 1.0 - gN.y; float dist = length(vWP - cameraPosition), aa = max(0.015, dist * 0.0012);
float edge = (n3.r - 0.5) * 0.9 + (n1.r - 0.5) * 0.7;
// roads
float hw = 1.0 - smoothstep(4.7, 5.25, abs(c1.r) + edge * 0.45), dirt = 1.0 - smoothstep(2.4, 3.9, abs(c1.g) + edge * 1.3);
vec2 q = cp - uCity.xy; vec2 m = mod(q, uCity.z); float inC = step(0.0, q.x) * step(0.0, q.y) * step(q.x, uCity.w) * step(q.y, uCity.w);
vec2 st2 = vec2(m.x < 12.0 ? 1.0 : 0.0, m.y < 12.0 ? 1.0 : 0.0) * inC; float street = max(st2.x, st2.y), cross_ = st2.x * st2.y;
float road = max(hw, street); dirt *= 1.0 - road;
// natural cover
float forest = smoothstep(0.12, 0.6, c2.r + (n1.g - 0.5) * 0.5), rock = smoothstep(0.17, 0.36, slope + (n1.r - 0.5) * 0.12);
float shore = 1.0 - smoothstep(0.3, 2.2, vWP.y + (n1.r - 0.5) * 1.6), bare = clamp(c2.b * 1.1 + (n1.r - 0.6) * 0.8, 0.0, 1.0) * step(0.02, c2.b);
float mudw = clamp(max(max(shore, bare), smoothstep(0.62, 0.8, n2.r * 0.5 + n1.g * 0.5)), 0.0, 1.0); mudw = max(mudw, c2.g * 0.7 * smoothstep(0.35, 0.6, n1.r));
float verge = (1.0 - smoothstep(5.0, 7.5, abs(c1.r) + edge)) * (1.0 - road);
float w1 = rock * (1.0 - road), rem = (1.0 - road) * (1.0 - rock); float wGr = max(verge, dirt * smoothstep(0.35, 0.7, n1.r)) * rem; rem -= wGr; float wMu = max(mudw, dirt) * rem; rem -= wMu;
float wFo = forest * rem; rem -= wFo; float dry = smoothstep(0.4, 0.62, n2.g * 0.6 + n1.g * 0.4);
hA = vec4(0.0); hN = vec4(0.0); float brk = smoothstep(0.45, 0.62, n2.b * 0.5 + n1.g * 0.5);
lay(${L.asphalt}.0, road * (1.0 - brk), cp, n1, 1.0); lay(${L.asphalt_cracked}.0, road * brk, cp, n1, 1.0);
if (w1 > 0.015) { float rx = smoothstep(0.38, 0.62, abs(gN.x) / max(1e-4, abs(gN.x) + abs(gN.z))); lay(${L.rock}.0, w1 * (1.0 - rx), vec2(cp.x, vWP.y * 1.4), n1, 0.0); lay(${L.rock}.0, w1 * rx, vec2(cp.y, vWP.y * 1.4), n1, 0.0); } lay(${L.gravel}.0, wGr, cp, n1, 1.0); lay(${L.mud}.0, wMu, cp, n1, 1.0);
float ff = smoothstep(0.4, 0.6, n1.b); lay(${L.forest}.0, wFo * ff, cp, n1, 1.0); lay(${L.forest_floor}.0, wFo * (1.0 - ff), cp, n1, 1.0); lay(${L.grass}.0, rem * (1.0 - dry), cp, n1, 1.0); lay(${L.grass_dry}.0, rem * dry, cp, n1, 1.0);
vec3 col = hA.rgb * mix(1.0, 0.62 + 0.76 * n2.g, 0.55) * mix(1.0, 0.78 + 0.44 * n1.r, 0.6);
// tyre ruts, oil and paint
if (dirt > 0.01) { float rut = lineAt(abs(c1.g), 0.95, 0.75, 0.22); col *= 1.0 - 0.35 * rut * dirt; }
if (road > 0.01) {
  float wear = smoothstep(0.30, 0.58, n3.r * 0.55 + n1.r * 0.45), paint = 0.0; vec3 pc = vec3(0.62, 0.61, 0.57);
  if (street < 0.5) {
    float al = atan(c1.a, c1.b) / 6.2831853 * 12.0; paint = max(lineAt(abs(c1.r), 4.35, 0.14, aa), 0.0); float y = lineAt(abs(c1.r), 0.16, 0.11, aa); pc = mix(pc, vec3(0.62, 0.42, 0.10), y); paint = max(paint, y);
    col *= 1.0 - 0.22 * (lineAt(abs(c1.r), 1.6, 0.6, 0.3) + lineAt(abs(c1.r), 3.1, 0.6, 0.3));
  } else if (cross_ < 0.5) {
    float la = st2.x > 0.5 ? m.x - 6.0 : m.y - 6.0, lo = (st2.x > 0.5 ? m.y : m.x) - 12.0; float dash = step(fract(lo / 6.0), 0.55);
    float y = lineAt(la, 0.0, 0.13, aa) * dash; float near = min(lo, 64.0 - lo);
    if (near < 5.0) { y = 0.0; paint = step(1.0, near) * step(near, 3.6) * step(fract((la + 6.0) / 1.0), 0.5) * step(abs(la), 5.4); }
    else if (near < 5.6 && abs(la) < 5.4) paint = 1.0; else paint = max(paint, lineAt(abs(la), 3.55, 0.09, aa) * step(fract(lo / 5.4), 0.93) * 0.8 );
    pc = mix(pc, vec3(0.62, 0.42, 0.10), y); paint = max(paint, y);
    col *= 1.0 - 0.18 * (lineAt(abs(la), 1.1, 0.7, 0.3) + lineAt(abs(la), 2.7, 0.7, 0.3)); col *= mix(0.62, 1.0, smoothstep(0.0, 0.8, 6.0 - abs(la))); // gutters
  }
  col = mix(col, pc * (0.55 + 0.6 * hA.g / 0.25 * 0.25 + 0.2 * n3.r), paint * road * (0.25 + 0.6 * wear) * 0.8);
  float oil = smoothstep(0.70, 0.86, n1.g * 0.6 + n3.g * 0.4); col *= 1.0 - 0.35 * oil * road;
  float patchy = step(0.72, texture2D(uNoise, floor(cp / vec2(3.0, 5.0)) * 0.137).a); col *= 1.0 - 0.13 * patchy * road;
}
hPud = uWet * smoothstep(0.60, 0.66, n1.g * 0.62 + n3.r * 0.10 + n2.r * 0.32 - 0.06 * (1.0 - uWet)) * smoothstep(0.985, 0.998, gN.y) * max(road, max(dirt, mudw * 0.9));
diffuseColor.rgb = col * (1.0 - 0.25 * uWet) * (1.0 - 0.45 * hPud);`,
      fragRough: 'roughnessFactor = mix(clamp(hA.a * (1.0 - 0.2 * uWet), 0.55, 1.0), 0.06, smoothstep(0.15, 0.6, hPud)); metalnessFactor = 0.0;',
      fragNormal: /* glsl */`{ vec2 nq = (hN.xy * 2.0 - 1.0) * (1.0 - 0.985 * smoothstep(0.05, 0.4, hPud)); vec3 wn = normalize(vec3(gN.x + nq.x, gN.y, gN.z + nq.y));
  if (uRain > 0.01 && hPud > 0.1) { vec2 rp = cp * 3.0; vec2 ip = floor(rp); float ph = fract(uTime * 1.6 + hash12(ip)); vec2 o = fract(rp) - 0.5; float rr = length(o); wn.xz += o / max(rr, 0.01) * sin((rr - ph * 0.5) * 40.0) * smoothstep(0.08, 0.0, abs(rr - ph * 0.5)) * 0.25 * uRain; wn = normalize(wn); }
  normal = normalize(mat3(viewMatrix) * wn); }`,
      fragLight: 'reflectedLight.indirectDiffuse *= mix(1.0, hN.b, 0.8) * (1.0 - 0.38 * c2.r); { vec3 rr = reflect(normalize(vWP - cameraPosition), normalize(transpose(mat3(viewMatrix)) * normal)); float hz = smoothstep(0.02, 0.55, rr.y + (n1.b - 0.5) * 0.12); reflectedLight.indirectSpecular *= mix(1.0, mix(0.16, 1.0, hz), max(inC, c2.r * 0.8)) * mix(0.4 + 0.6 * smoothstep(0.1, 0.5, hPud), 1.0, road); }',
    });
  }
  _chunkGeo(c, step) {
    const w = this.world, n = CH / step, x0 = c.i * CH, z0 = c.j * CH, V = (n + 1) * (n + 1), sk = n * 4 + 4, pos = new Float32Array((V + sk) * 3), nor = new Int8Array((V + sk) * 4), idx = [];
    let any = false; const m = step === 1 ? 1 : step;
    const put = (i, x, z, dy) => {
      const y = this._bil(w.H, x, z) + dy, nx = this._bil(this.nx, x, z), nz = this._bil(this.nz, x, z), l = 127 / Math.hypot(nx, 1, nz);
      pos[i * 3] = x - HALF; pos[i * 3 + 1] = y; pos[i * 3 + 2] = z - HALF; nor[i * 4] = nx * l; nor[i * 4 + 1] = l; nor[i * 4 + 2] = nz * l;
    };
    const solid = (cx, cz) => cx >= 0 && cz >= 0 && cx < N && cz < N && w.bOf[cz * N + cx] >= 0;
    for (let j = 0; j <= n; j++) for (let i = 0; i <= n; i++) {
      const x = x0 + i * step, z = z0 + j * step; let dy = 0;
      // sink everything a pavement slab or building will cover
      let cov = true; for (const [a, b] of [[-m, -m], [m - 1, -m], [-m, m - 1], [m - 1, m - 1]]) if (!this.blockAt(x + a, z + b) && !solid(x + a, z + b)) { cov = false; break; }
      if (cov) dy = -0.9; put(j * (n + 1) + i, x, z, dy);
    }
    for (let j = 0; j < n; j++) for (let i = 0; i < n; i++) {
      if (step === 1 && solid(x0 + i, z0 + j)) { any = true; continue; }
      const a = j * (n + 1) + i; idx.push(a, a + n + 1, a + 1, a + 1, a + n + 1, a + n + 2);
    }
    let v = V; const side = (get, flip) => { const s = v; for (let i = 0; i <= n; i++) { const [x, z] = get(i); put(v++, x, z, -1.2 - step * .3); } for (let i = 0; i < n; i++) { const [x, z] = get(i), [X, Z] = get(i + 1), a = ((z - z0) / step) * (n + 1) + (x - x0) / step, b = ((Z - z0) / step) * (n + 1) + (X - x0) / step; flip ? idx.push(a, b, s + i, b, s + i + 1, s + i) : idx.push(a, s + i, b, b, s + i, s + i + 1); } };
    side(i => [x0 + i * step, z0], true); side(i => [x0 + i * step, z0 + CH], false); side(i => [x0, z0 + i * step], false); side(i => [x0 + CH, z0 + i * step], true);
    const g = new THREE.BufferGeometry(); g.setAttribute('position', new THREE.BufferAttribute(pos, 3)); g.setAttribute('normal', new THREE.BufferAttribute(nor, 4, true)); g.setIndex(idx); g.computeBoundingSphere(); return g;
  }
  update(cam, budget = 3) {
    for (const c of this.chunks) {
      const d = Math.hypot(Math.max(0, Math.abs(cam.x - c.cx) - CH / 2), Math.max(0, Math.abs(cam.z - c.cz) - CH / 2));
      const want = d < 70 ? 0 : d < 560 ? 1 : 2; // with the fog gone the hills show their shape far off: full height detail (4 m) out to 560 m
      if (c.lod === want) continue; if (c.lod >= 0 && (want < c.lod ? false : d < [70, 560][c.lod] + 16)) continue;
      if (!c.meshes[want]) { if (budget <= 0 && c.lod >= 0) continue; budget -= want === 0 ? 2 : 1; /* a full-detail chunk costs a few ms: at most one per frame */ const m = c.meshes[want] = new THREE.Mesh(this._chunkGeo(c, [1, 4, 16][want]), this.mat); m.receiveShadow = true; m.matrixAutoUpdate = false; m.renderOrder = 2; this.group.add(m); }
      c.meshes.forEach((m, k) => { if (m) m.visible = k === want; }); c.lod = want;
    }
    for (const b of this.blocks) {
      const far = b.list.every(c => c.lod === 2); if (far && !b.mesh) { let nv = 0, ni = 0; for (const c of b.list) { nv += c.meshes[2].geometry.attributes.position.count; ni += c.meshes[2].geometry.index.count; } const P = new Float32Array(nv * 3), Q = new Int8Array(nv * 4), I = new Uint32Array(ni); let v = 0, k = 0; for (const c of b.list) { const g = c.meshes[2].geometry; P.set(g.attributes.position.array, v * 3); Q.set(g.attributes.normal.array, v * 4); for (const q of g.index.array) I[k++] = q + v; v += g.attributes.position.count; }
        const g = new THREE.BufferGeometry(); g.setAttribute('position', new THREE.BufferAttribute(P, 3)); g.setAttribute('normal', new THREE.BufferAttribute(Q, 4, true)); g.setIndex(new THREE.BufferAttribute(I, 1)); g.computeBoundingSphere(); b.mesh = new THREE.Mesh(g, this.mat); b.mesh.receiveShadow = true; b.mesh.renderOrder = 2; b.mesh.matrixAutoUpdate = false; this.group.add(b.mesh); }
      if (b.mesh && b.mesh.visible !== far) b.mesh.visible = far; for (const c of b.list) if (c.lod === 2) c.meshes[2].visible = !far;
    }
  }
  _slabs(surfMat) {
    const w = this.world, C = this.C, P = C.block + C.street;
    for (let bx = 0; bx < C.n; bx++) for (let bz = 0; bz < C.n; bz++) {
      const x0 = C.x0 + C.street + bx * P, z0 = C.z0 + C.street + bz * P, g = new Geo(4096), S = C.block, park = w.parks.some(p => p.x0 === x0 && p.z0 === z0), hosp = w.lots.some(l => l.x0 === x0 && l.z0 === z0 && l.kind === 'hospital');
      const y = (x, z) => w.cellHeight(x, z) + KERB, done = new Uint8Array(S * S), kind = (i, j) => { if (w.bOf[(z0 + j) * N + x0 + i] >= 0) return -1; const e = Math.min(i, j, S - 1 - i, S - 1 - j); return e < 4 ? 0 : park ? 2 : hosp ? 3 : 1; };
      const flat = (i, j) => { const a = y(x0 + i, z0 + j); return Math.abs(y(x0 + i + 1, z0 + j) - a) + Math.abs(y(x0 + i, z0 + j + 1) - a) + Math.abs(y(x0 + i + 1, z0 + j + 1) - a) < 2e-3; };
      const MAT = [[L.pavement, 0xb8b6b0, 90], [L.concrete_floor, 0x9a9892, 130], [L.grass_dry, 0xffffff, 20], [L.asphalt_cracked, 0xffffff, 60]];
      for (let j = 0; j < S; j++) for (let i = 0; i < S; i++) {
        if (done[j * S + i]) continue; const k = kind(i, j); if (k < 0) continue; let a = 1, b = 1;
        if (flat(i, j)) { while (a < 8 && i + a < S && !done[j * S + i + a] && kind(i + a, j) === k && flat(i + a, j)) a++; o: while (b < 8 && j + b < S) { for (let q = 0; q < a; q++) if (done[(j + b) * S + i + q] || kind(i + q, j + b) !== k || !flat(i + q, j + b)) break o; b++; } }
        for (let q = 0; q < b; q++) done.fill(1, (j + q) * S + i, (j + q) * S + i + a);
        const X = x0 + i, Z = z0 + j, e = kk => kk; g.mat(...MAT[k]); const in0 = i === 0 ? .16 : 0, in1 = i + a === S ? .16 : 0, iz0 = j === 0 ? .16 : 0, iz1 = j + b === S ? .16 : 0;
        const ao = (x, z) => { for (let q = 0; q < 4; q++) { const cx = x - (q & 1), cz = z - (q >> 1); if (cx >= 0 && cz >= 0 && w.bOf[cz * N + cx] >= 0) return .45; } return 1; };
        g.quad(X + in0 - HALF, y(X, Z + b), Z + b - iz1 - HALF, X + a - in1 - HALF, y(X + a, Z + b), Z + b - iz1 - HALF, X + a - in1 - HALF, y(X + a, Z), Z + iz0 - HALF, X + in0 - HALF, y(X, Z), Z + iz0 - HALF, [ao(X, Z + b), ao(X + a, Z + b), ao(X + a, Z), ao(X, Z)]);
      }
      // kerb stones: rounded profile swept around the block
      g.mat(L.concrete, 0xa9a7a0, 110);
      const prof = [[0, -.35, 1, 0], [0, KERB - .035, 1, 0], [.012, KERB - .012, .7, .7], [.035, KERB, 0, 1], [.16, KERB, 0, 1]];
      for (let s = 0; s < 4; s++) for (let i = 0; i < S; i += 2) for (let p = 0; p < 4; p++) {
        const at = (t, q) => { const o = prof[q][0], u = Math.min(Math.max(t, o), S - o), p2 = s === 0 ? [u, o] : s === 1 ? [S - o, u] : s === 2 ? [S - u, S - o] : [o, S - u]; const X = x0 + p2[0], Z = z0 + p2[1]; return [X - HALF, w.cellHeight(X, Z) + prof[q][1], Z - HALF]; };
        const a = at(i + 2, p), b = at(i, p), c = at(i, p + 1), d = at(i + 2, p + 1); g.quad(...a, ...b, ...c, ...d);
      }
      const m = new THREE.Mesh(g.build(), surfMat); m.receiveShadow = true; m.matrixAutoUpdate = false; this.group.add(m);
    }
  }
  /** Ranges beyond the map edge, out to about 2.9 km: the rim mountains carry on outwards and settle into lower hills, so from a peak
   *  the world does not stop at a cliff over nothing. Not walkable, one mesh of 64 m cells, a few thousand triangles. */
  _skirt() {
    const w = this.world, S = 64, R = Math.ceil(2900 / S) * S, n = 2 * R / S, E = HALF, pos = [], nor = [], idx = [], at = new Map();
    const h = (x, z) => { const cx = clamp(x, -E + 1, E - 1), cz = clamp(z, -E + 1, E - 1), d = Math.max(Math.abs(x), Math.abs(z)) - E, base = w.heightAt(cx, cz);
      if (d <= 0) return base; const k = Math.exp(-d / 700), ridge = 1 - Math.abs(noise2(x / 420, z / 420, 909) * 2 - 1); return base * k + (1 - k) * (30 + 150 * fbm(x / 900, z / 900, 911, 3)) + ridge * 70 * Math.min(1, d / 300) * (.4 + .6 * k); };
    const v = (i, j) => { const k = j * (n + 1) + i; let q = at.get(k); if (q !== undefined) return q; q = pos.length / 3; at.set(k, q); const x = -R + i * S, z = -R + j * S, y = h(x, z), e = 6, gx = (h(x + e, z) - h(x - e, z)) / (2 * e), gz = (h(x, z + e) - h(x, z - e)) / (2 * e), l = 127 / Math.hypot(gx, 1, gz);
      pos.push(x, y - (Math.max(Math.abs(x), Math.abs(z)) <= E + .5 ? .5 : 0), z); /* the seam tucks under the map's own edge, whose chunk walls hide the rest */ nor.push(-gx * l, l, -gz * l, 0); return q; };
    for (let j = 0; j < n; j++) for (let i = 0; i < n; i++) { const x0 = -R + i * S, z0 = -R + j * S; if (x0 >= -E && x0 + S <= E && z0 >= -E && z0 + S <= E) continue; const a = v(i, j), b = v(i + 1, j), c = v(i, j + 1), d = v(i + 1, j + 1); idx.push(a, c, b, b, c, d); }
    const g = new THREE.BufferGeometry(); g.setAttribute('position', new THREE.Float32BufferAttribute(pos, 3)); g.setAttribute('normal', new THREE.BufferAttribute(new Int8Array(nor), 4, true)); g.setIndex(idx); g.computeBoundingSphere();
    const m = this.skirt = new THREE.Mesh(g, this.mat); m.receiveShadow = false; m.matrixAutoUpdate = false; m.renderOrder = 2; this.group.add(m);
  }
  _water() {
    const H = this.world.H, pos = [], dep = [], idx = [], at = new Map();
    const v = (i, j) => { const k = j * TN + i; let q = at.get(k); if (q === undefined) { q = pos.length / 3; at.set(k, q); pos.push(i * TGRID - HALF, WATER_Y - .06, j * TGRID - HALF); dep.push(-H[k]); } return q; };
    for (let j = 0; j < TN - 1; j++) for (let i = 0; i < TN - 1; i++) { const k = j * TN + i; if (Math.min(H[k], H[k + 1], H[k + TN], H[k + TN + 1]) > .4) continue; const a = v(i, j), b = v(i + 1, j), c = v(i, j + 1), d = v(i + 1, j + 1); idx.push(a, c, b, b, c, d); }
    if (!idx.length) return;
    const g = new THREE.BufferGeometry(); g.setAttribute('position', new THREE.Float32BufferAttribute(pos, 3)); g.setAttribute('aDep', new THREE.Float32BufferAttribute(dep, 1)); g.setIndex(idx); g.computeVertexNormals(); g.computeBoundingSphere();
    const m = new THREE.MeshStandardMaterial({ color: 0x0c1512, roughness: .06, metalness: 0, transparent: true });
    patch(m, { key: 'water', vertexPars: 'attribute float aDep; varying float vDep;', vertexSetup: 'vDep = aDep;', fragPars: 'varying float vDep;',
      fragColor: 'diffuseColor.a = smoothstep(-0.02, 1.3, vDep) * 0.94 + 0.04 * step(0.0, vDep); diffuseColor.rgb = mix(vec3(0.05,0.052,0.035), diffuseColor.rgb, smoothstep(0.0,2.5,vDep));',
      fragNormal: `{ vec2 p = vWP.xz; float t = uTime; vec2 a = texture2D(uNoise, p*0.035 + t*vec2(0.006,0.004)).rg + texture2D(uNoise, p.yx*0.071 - t*vec2(0.009,0.005)).gr + 0.6*texture2D(uNoise, p*0.21 + t*0.02).rg;
        vec3 wn = normalize(vec3((a - 1.3) * 0.16 / (1.0 + length(vWP - cameraPosition)*0.012), 1.0).xzy); normal = normalize(mat3(viewMatrix) * wn); }`,
      fragEnd: 'float fr = pow(1.0 - max(dot(normalize(cameraPosition - vWP), vec3(0,1,0)), 0.0), 4.0); gl_FragColor.a = clamp(gl_FragColor.a + fr * 0.4 * step(0.0, vDep), 0.0, 1.0);' });
    const w = this.water = new THREE.Mesh(g, m); w.renderOrder = 2; this.group.add(w);
  }
}
