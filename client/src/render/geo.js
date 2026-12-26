// Growable geometry builder. UVs are planar in metres so any texture tiles at its real size.
import * as THREE from 'three';

export class Geo {
  constructor(cap = 4096) {
    this.n = 0; this.ni = 0; this.cap = cap; this.icap = cap * 2;
    this.pos = new Float32Array(cap * 3); this.nor = new Int8Array(cap * 4); this.uv = new Float32Array(cap * 2); this.col = new Uint8Array(cap * 4); this.lay = new Uint8Array(cap * 4); this.idx = new Uint32Array(this.icap);
    this.m = null; this.layer = 0; this.floor = 255; this.grime = 90; this.r = 255; this.g = 255; this.b = 255; this.ao = 255;
  }
  mat(layer, tint = 0xffffff, grime = 90, ao = 1) { this.layer = layer; this.r = tint >> 16 & 255; this.g = tint >> 8 & 255; this.b = tint & 255; this.grime = grime; this.ao = Math.round(ao * 255); return this; }
  /** affine frame: x' = ox + ax*x + bx*y + cx*z ... as 12 numbers (a,b,c columns, origin) or null */
  frame(m) { this.m = m; return this; }
  static yaw(x, y, z, r) { const s = Math.sin(r), c = Math.cos(r); return [c, 0, -s, 0, 1, 0, s, 0, c, x, y, z]; }
  static mul(A, B) { // A then applied after B
    const o = new Array(12); for (let k = 0; k < 4; k++) for (let i = 0; i < 3; i++) o[k * 3 + i] = A[i] * B[k * 3] + A[3 + i] * B[k * 3 + 1] + A[6 + i] * B[k * 3 + 2] + (k === 3 ? A[9 + i] : 0); return o;
  }
  _grow(v, i) {
    if (this.n + v > this.cap) { while (this.n + v > this.cap) this.cap *= 2; const g = (a, k) => { const b = new a.constructor(this.cap * k); b.set(a); return b; }; this.pos = g(this.pos, 3); this.nor = g(this.nor, 4); this.uv = g(this.uv, 2); this.col = g(this.col, 4); this.lay = g(this.lay, 4); }
    if (this.ni + i > this.icap) { while (this.ni + i > this.icap) this.icap *= 2; const b = new Uint32Array(this.icap); b.set(this.idx); this.idx = b; }
  }
  vert(x, y, z, nx, ny, nz, u, v, ao = this.ao) {
    const m = this.m; if (m) { const X = m[0] * x + m[3] * y + m[6] * z + m[9], Y = m[1] * x + m[4] * y + m[7] * z + m[10], Z = m[2] * x + m[5] * y + m[8] * z + m[11]; const a = m[0] * nx + m[3] * ny + m[6] * nz, b = m[1] * nx + m[4] * ny + m[7] * nz, c = m[2] * nx + m[5] * ny + m[8] * nz; x = X; y = Y; z = Z; nx = a; ny = b; nz = c; }
    const i = this.n++; this.pos[i * 3] = x; this.pos[i * 3 + 1] = y; this.pos[i * 3 + 2] = z;
    const l = 127 / (Math.hypot(nx, ny, nz) || 1); this.nor[i * 4] = nx * l; this.nor[i * 4 + 1] = ny * l; this.nor[i * 4 + 2] = nz * l;
    this.uv[i * 2] = u; this.uv[i * 2 + 1] = v; const c = i * 4; this.col[c] = this.r; this.col[c + 1] = this.g; this.col[c + 2] = this.b; this.col[c + 3] = ao; this.lay[c] = this.layer; this.lay[c + 1] = this.floor; this.lay[c + 2] = this.grime;
    return i;
  }
  tri(a, b, c) { this.idx[this.ni++] = a; this.idx[this.ni++] = b; this.idx[this.ni++] = c; }
  /** quad counter-clockwise seen from outside. Normal from the winding; uv planar in metres (u along the horizontal). aos = optional 4 ao values */
  quad(ax, ay, az, bx, by, bz, cx, cy, cz, dx, dy, dz, aos = null, rotUv = false) {
    this._grow(4, 6);
    let ux = bx - ax, uy = by - ay, uz = bz - az, vx = dx - ax, vy = dy - ay, vz = dz - az;
    if (ux * ux + uy * uy + uz * uz < 1e-10) { ux = cx - dx; uy = cy - dy; uz = cz - dz; } if (vx * vx + vy * vy + vz * vz < 1e-10) { vx = cx - bx; vy = cy - by; vz = cz - bz; }
    let nx = uy * vz - uz * vy, ny = uz * vx - ux * vz, nz = ux * vy - uy * vx; const l = Math.hypot(nx, ny, nz) || 1; nx /= l; ny /= l; nz /= l;
    let tx, ty, tz; if (Math.abs(ny) > 0.999) { tx = 1; ty = 0; tz = 0; } else { tx = nz; ty = 0; tz = -nx; const q = Math.hypot(tx, tz); tx /= q; tz /= q; }
    const wx = ny * tz - nz * ty, wy = nz * tx - nx * tz, wz = nx * ty - ny * tx;
    const o = this.m ? this.m[9] + this.m[11] : 0, i = this.n, P = [ax, ay, az, bx, by, bz, cx, cy, cz, dx, dy, dz];
    for (let k = 0; k < 4; k++) { const x = P[k * 3], y = P[k * 3 + 1], z = P[k * 3 + 2], u = x * tx + y * ty + z * tz + o, v = x * wx + y * wy + z * wz; this.vert(x, y, z, nx, ny, nz, rotUv ? v : u, rotUv ? u : v, aos ? aos[k] * 255 : this.ao); }
    this.tri(i, i + 1, i + 2); this.tri(i, i + 2, i + 3);
  }
  /** axis-aligned box; skip = bitmask of faces to omit (1:-x 2:+x 4:-y 8:+y 16:-z 32:+z) */
  box(x0, y0, z0, x1, y1, z1, skip = 0, rot = false) {
    if (!(skip & 1)) this.quad(x0, y0, z0, x0, y0, z1, x0, y1, z1, x0, y1, z0, null, rot);
    if (!(skip & 2)) this.quad(x1, y0, z1, x1, y0, z0, x1, y1, z0, x1, y1, z1, null, rot);
    if (!(skip & 4)) this.quad(x0, y0, z0, x1, y0, z0, x1, y0, z1, x0, y0, z1, null, rot);
    if (!(skip & 8)) this.quad(x0, y1, z1, x1, y1, z1, x1, y1, z0, x0, y1, z0, null, rot);
    if (!(skip & 16)) this.quad(x1, y0, z0, x0, y0, z0, x0, y1, z0, x1, y1, z0, null, rot);
    if (!(skip & 32)) this.quad(x0, y0, z1, x1, y0, z1, x1, y1, z1, x0, y1, z1, null, rot);
  }
  /** box whose edges are chamfered so highlights catch them */
  bbox(x0, y0, z0, x1, y1, z1, b = 0.015, rot = false) {
    b = Math.min(b, (x1 - x0) / 3, (y1 - y0) / 3, (z1 - z0) / 3); const X0 = x0 + b, X1 = x1 - b, Y0 = y0 + b, Y1 = y1 - b, Z0 = z0 + b, Z1 = z1 - b, q = (...p) => this.quad(...p, null, rot);
    q(x0, Y0, Z0, x0, Y0, Z1, x0, Y1, Z1, x0, Y1, Z0); q(x1, Y0, Z1, x1, Y0, Z0, x1, Y1, Z0, x1, Y1, Z1);
    q(X0, y0, Z0, X1, y0, Z0, X1, y0, Z1, X0, y0, Z1); q(X0, y1, Z1, X1, y1, Z1, X1, y1, Z0, X0, y1, Z0);
    q(X1, Y0, z0, X0, Y0, z0, X0, Y1, z0, X1, Y1, z0); q(X0, Y0, z1, X1, Y0, z1, X1, Y1, z1, X0, Y1, z1);
    // vertical chamfers
    q(x0, Y0, Z1, X0, Y0, z1, X0, Y1, z1, x0, Y1, Z1); q(X1, Y0, z1, x1, Y0, Z1, x1, Y1, Z1, X1, Y1, z1); q(x1, Y0, Z0, X1, Y0, z0, X1, Y1, z0, x1, Y1, Z0); q(X0, Y0, z0, x0, Y0, Z0, x0, Y1, Z0, X0, Y1, z0);
    // top and bottom chamfers
    q(X0, Y1, z1, X1, Y1, z1, X1, y1, Z1, X0, y1, Z1); q(X1, Y1, z0, X0, Y1, z0, X0, y1, Z0, X1, y1, Z0); q(x1, Y1, Z1, x1, Y1, Z0, X1, y1, Z0, X1, y1, Z1); q(x0, Y1, Z0, x0, Y1, Z1, X0, y1, Z1, X0, y1, Z0);
    q(X1, Y0, z1, X0, Y0, z1, X0, y0, Z1, X1, y0, Z1); q(X0, Y0, z0, X1, Y0, z0, X1, y0, Z0, X0, y0, Z0); q(x1, Y0, Z0, x1, Y0, Z1, X1, y0, Z1, X1, y0, Z0); q(x0, Y0, Z1, x0, Y0, Z0, X0, y0, Z0, X0, y0, Z1);
  }
  /** round bar between two points, radius r0 -> r1 */
  tube(ax, ay, az, bx, by, bz, r0, r1 = r0, seg = 8, caps = true, wob = 0) {
    let dx = bx - ax, dy = by - ay, dz = bz - az; const L = Math.hypot(dx, dy, dz) || 1; dx /= L; dy /= L; dz /= L;
    let ux = Math.abs(dy) > .9 ? 1 : 0, uy = Math.abs(dy) > .9 ? 0 : 1, uz = 0; let vx = dy * uz - dz * uy, vy = dz * ux - dx * uz, vz = dx * uy - dy * ux; let q = Math.hypot(vx, vy, vz); vx /= q; vy /= q; vz /= q; ux = vy * dz - vz * dy; uy = vz * dx - vx * dz; uz = vx * dy - vy * dx;
    this._grow(seg * 2 + 2 + (caps ? seg * 2 + 4 : 0), seg * 6 + (caps ? seg * 6 : 0));
    const i0 = this.n, per = Math.PI * 2 * Math.max(r0, r1);
    for (let k = 0; k <= seg; k++) {
      const a = k / seg * Math.PI * 2, c = Math.cos(a), s = Math.sin(a), nx = ux * c + vx * s, ny = uy * c + vy * s, nz = uz * c + vz * s, w = 1 + wob * Math.sin(a * 3 + ax * 9 + az * 7);
      this.vert(ax + nx * r0 * w, ay + ny * r0 * w, az + nz * r0 * w, nx, ny, nz, k / seg * per, 0); this.vert(bx + nx * r1 * w, by + ny * r1 * w, bz + nz * r1 * w, nx, ny, nz, k / seg * per, L);
    }
    for (let k = 0; k < seg; k++) { const a = i0 + k * 2; this.tri(a, a + 2, a + 1); this.tri(a + 1, a + 2, a + 3); }
    if (caps) for (const [px, py, pz, r, sg] of [[ax, ay, az, r0, -1], [bx, by, bz, r1, 1]]) {
      if (r < 1e-3) continue; const c0 = this.vert(px, py, pz, dx * sg, dy * sg, dz * sg, 0, 0);
      for (let k = 0; k <= seg; k++) { const a = k / seg * Math.PI * 2, c = Math.cos(a) * r, s = Math.sin(a) * r; this.vert(px + ux * c + vx * s, py + uy * c + vy * s, pz + uz * c + vz * s, dx * sg, dy * sg, dz * sg, c, s); }
      for (let k = 0; k < seg; k++) sg > 0 ? this.tri(c0, c0 + 1 + k, c0 + 2 + k) : this.tri(c0, c0 + 2 + k, c0 + 1 + k);
    }
  }
  build() {
    const g = new THREE.BufferGeometry(), n = this.n;
    g.setAttribute('position', new THREE.BufferAttribute(this.pos.slice(0, n * 3), 3)); g.setAttribute('normal', new THREE.BufferAttribute(this.nor.slice(0, n * 4), 4, true));
    g.setAttribute('auv', new THREE.BufferAttribute(this.uv.slice(0, n * 2), 2)); g.setAttribute('aCol', new THREE.BufferAttribute(this.col.slice(0, n * 4), 4, true)); g.setAttribute('aL', new THREE.BufferAttribute(this.lay.slice(0, n * 4), 4, false));
    g.setIndex(new THREE.BufferAttribute(n < 65536 ? new Uint16Array(this.idx.subarray(0, this.ni)) : this.idx.slice(0, this.ni), 1)); g.computeBoundingSphere(); g.computeBoundingBox(); if (!(g.boundingSphere.radius >= 0)) console.warn('[render] NaN geometry ' + new Error().stack.split('\n').slice(2, 5).join(' ')); return g;
  }
}
