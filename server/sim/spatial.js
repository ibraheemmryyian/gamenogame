// Two intrusive linked-list hashes, updated incrementally:
//  node lists  - bodies per nav cell (layer aware: storeys never mix), used for crowd separation
//  chunk lists - 16 m squares over all storeys, used for radius queries, hearing, sight and rays
import { N, HALF } from '../../shared/constants.js';
export const CH = 16, CHN = Math.ceil(N / CH);
export const chunkOf = (x, z) => {
  let a = ((x + HALF) / CH) | 0, b = ((z + HALF) / CH) | 0; a = a < 0 ? 0 : a >= CHN ? CHN - 1 : a; b = b < 0 ? 0 : b >= CHN ? CHN - 1 : b; return b * CHN + a;
};
export class Spatial {
  constructor(nodeCount, count) {
    this.nHead = new Int32Array(nodeCount).fill(-1); this.nNext = new Int32Array(count).fill(-1); this.nPrev = new Int32Array(count).fill(-1); this.at = new Int32Array(count).fill(-1);
    this.occ = new Uint8Array(nodeCount);
    this.cHead = new Int32Array(CHN * CHN).fill(-1); this.cNext = new Int32Array(count).fill(-1); this.cPrev = new Int32Array(count).fill(-1); this.cAt = new Int32Array(count).fill(-1);
  }
  put(i, n, x, z) {
    const o = this.at[i];
    if (o !== n) {
      if (o >= 0) this._outN(i, o);
      const h = this.nHead[n]; this.nNext[i] = h; this.nPrev[i] = -1; if (h >= 0) this.nPrev[h] = i; this.nHead[n] = i; this.at[i] = n; if (this.occ[n] < 255) this.occ[n]++;
    }
    const c = chunkOf(x, z), p = this.cAt[i];
    if (p !== c) {
      if (p >= 0) this._outC(i, p);
      const h = this.cHead[c]; this.cNext[i] = h; this.cPrev[i] = -1; if (h >= 0) this.cPrev[h] = i; this.cHead[c] = i; this.cAt[i] = c;
    }
  }
  remove(i) { if (this.at[i] >= 0) { this._outN(i, this.at[i]); this.at[i] = -1; } if (this.cAt[i] >= 0) { this._outC(i, this.cAt[i]); this.cAt[i] = -1; } }
  _outN(i, n) { const a = this.nPrev[i], b = this.nNext[i]; if (a >= 0) this.nNext[a] = b; else this.nHead[n] = b; if (b >= 0) this.nPrev[b] = a; if (this.occ[n] > 0) this.occ[n]--; }
  _outC(i, c) { const a = this.cPrev[i], b = this.cNext[i]; if (a >= 0) this.cNext[a] = b; else this.cHead[c] = b; if (b >= 0) this.cPrev[b] = a; }
}
