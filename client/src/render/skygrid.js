// Interior daylight: every indoor cell gets a sky visibility flooded in from windows and doors.
import * as THREE from 'three';
import { N, EDGE, NF, DX, DZ } from '../../../shared/constants.js';
import { U } from './core.js';
const LF = 6, SRC = { [EDGE.WINDOW]: .62, [EDGE.WINDOW_BROKEN]: .72, [EDGE.DOOR]: .10, [EDGE.DOOR_OPEN]: .75, [EDGE.DOORWAY]: .75 };
const FLOOR = .035;

export class SkyGrid {
  constructor(world) {
    this.w = world; this.d = new Uint8Array(N * N * LF).fill(255); for (const b of world.buildings) this.bake(b);
    const t = this.t = new THREE.DataArrayTexture(this.d, N, N, LF); t.format = THREE.RedFormat; t.type = THREE.UnsignedByteType; t.unpackAlignment = 1; t.magFilter = t.minFilter = THREE.LinearFilter; t.needsUpdate = true; U.uSkyGrid.value = t;
  }
  bake(b, only = -1) {
    const w = this.w, W = b.w, D = b.d, n = W * D;
    for (let f = 0; f < b.floors; f++) {
      if (f >= LF) break; // storeys above the texture's layers read the top layer, which a tower's floors all share
      if (only >= 0 && f !== only) continue; let v = new Float32Array(n);
      const src = new Float32Array(n);
      for (let z = 0; z < D; z++) for (let x = 0; x < W; x++) for (let q = 0; q < 4; q++) { const nx = x + DX[q], nz = z + DZ[q]; if (nx >= 0 && nz >= 0 && nx < W && nz < D) continue; const s = SRC[w.edge(w.bnode(b, f, x, z), q)] || 0; src[z * W + x] = Math.max(src[z * W + x], s); }
      v.set(src);
      for (let it = 0; it < 16; it++) {
        const o = new Float32Array(src);
        for (let z = 0; z < D; z++) for (let x = 0; x < W; x++) {
          const i = z * W + x, nd = w.bnode(b, f, x, z); let m = o[i], s = v[i], c = 1;
          for (let q = 0; q < 4; q++) { const nx = x + DX[q], nz = z + DZ[q]; if (nx < 0 || nz < 0 || nx >= W || nz >= D) continue; const k = w.edge(nd, q); const p = k === EDGE.OPEN || k === EDGE.RAIL ? .86 : k === EDGE.DOORWAY || k === EDGE.DOOR_OPEN ? .6 : k === EDGE.WINDOW || k === EDGE.WINDOW_BROKEN ? .5 : 0; if (!p) continue; const u = v[nz * W + nx]; m = Math.max(m, u * p); s += u; c++; }
          o[i] = Math.max(o[i], m * .75 + s / c * .25);
        }
        v = o;
      }
      // write, dilated two cells outwards so bilinear lookups at the outer wall never pick up daylight
      for (let z = -2; z < D + 2; z++) for (let x = -2; x < W + 2; x++) {
        const ix = Math.min(W - 1, Math.max(0, x)), iz = Math.min(D - 1, Math.max(0, z)), X = b.x + x, Z = b.z + z; if (X < 0 || Z < 0 || X >= N || Z >= N) continue;
        this.d[f * N * N + Z * N + X] = Math.round(255 * Math.min(1, FLOOR + v[iz * W + ix] * .8));
      }
    }
  }
  /** sky factor at a nav node, 1 outdoors */
  at(node) { const w = this.w; if (node < 0) return 1; const bi = w.bOf[node]; if (bi < 0) return 1; return this.d[Math.min(LF - 1, w.floorOf(node)) * N * N + w.cellZ(node) * N + w.cellX(node)] / 255; }
  refresh(b, f) { if (f >= LF) return; this.bake(b, f); this.t.addLayerUpdate(f); this.t.needsUpdate = true; }
}
