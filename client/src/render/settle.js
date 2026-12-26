// Death clips come from motion capture of people who stay tense: heads, hands and shins hover. Once at load,
// lay the last pose down for real (rigid body to rest, then limp limbs drop to the floor) and ease that in over the fall.
import * as THREE from 'three';

const LIMP = [[/arm/, 1.1], [/(fore|elbow)/, 1.1], [/hand/, .7], [/thigh|upleg/, .5], [/shin|calf|leg$|leg[LR]$/, .7], [/foot/, .5], [/neck/, .45], [/head/, .55]];
const m = new THREE.Matrix4(), t = new THREE.Matrix4(), v = new THREE.Vector3();

export function settleClips(H, names) {
  const tex = H.boneTex, B = H.skeleton.bones, n = B.length, D = tex?.image?.data; if (!D || tex.userData.settled) return; tex.userData.settled = true;
  const va = H.variants.find(q => q.kind === 'zombie') || H.variants[0], g = va.lods[Math.min(1, va.lods.length - 1)].geometry, P = g.attributes.position.array, I = g.attributes.skinIndex.array, W = g.attributes.skinWeight.array, nv = P.length / 3, main = new Uint8Array(nv);
  for (let i = 0; i < nv; i++) { let b = 0; for (let k = 1; k < 4; k++) if (W[i * 4 + k] > W[i * 4 + b]) b = k; main[i] = I[i * 4 + b]; }
  const under = B.map((_, r) => B.map((_, b) => { while (b >= 0 && b !== r) b = B[b].parent; return b === r; })), read = row => B.map((_, b) => { const o = (row * n + b) * 12; return new THREE.Matrix4().set(D[o], D[o + 1], D[o + 2], D[o + 3], D[o + 4], D[o + 5], D[o + 6], D[o + 7], D[o + 8], D[o + 9], D[o + 10], D[o + 11], 0, 0, 0, 1); });
  const write = (row, M) => M.forEach((q, b) => { const o = (row * n + b) * 12, e = q.elements; for (let r = 0; r < 3; r++) for (let c = 0; c < 4; c++) D[o + r * 4 + c] = e[c * 4 + r]; });
  const skin = M => { const o = new Float32Array(nv * 3); for (let i = 0; i < nv; i++) { let x = 0, y = 0, z = 0, s = 0; for (let k = 0; k < 4; k++) { const w = W[i * 4 + k]; if (!w) continue; v.fromArray(P, i * 3).applyMatrix4(M[I[i * 4 + k]]); x += v.x * w; y += v.y * w; z += v.z * w; s += w; } o[i * 3] = x / s; o[i * 3 + 1] = y / s; o[i * 3 + 2] = z / s; } return o; };
  const joint = (M, b) => v.fromArray(B[b].pos).applyMatrix4(M[b]).clone(), about = (p, ax, a) => new THREE.Matrix4().makeTranslation(p.x, p.y, p.z).multiply(m.makeRotationAxis(ax, a)).multiply(t.makeTranslation(-p.x, -p.y, -p.z));
  const X = new THREE.Vector3(1, 0, 0), Z = new THREE.Vector3(0, 0, 1);
  for (const name of names) {
    const c = H.clips[name]; if (!c || c.loop) continue; const last = read(c.row + c.frames - 1), pts = skin(last); let cx = 0, cy = 0, cz = 0; for (let i = 0; i < nv; i++) { cx += pts[i * 3] / nv; cy += pts[i * 3 + 1] / nv; cz += pts[i * 3 + 2] / nv; } if (cy > .6) continue; // still upright: not a clip that ends on the floor
    // a rigid body rests where its centre of mass is lowest above its lowest point
    const h = (rx, rz) => { const a = -Math.sin(rx), b = Math.cos(rx) * Math.sin(rz), q = Math.cos(rx) * Math.cos(rz); let lo = 1e9; for (let i = 0; i < nv; i++) lo = Math.min(lo, b * (pts[i * 3] - cx) + q * (pts[i * 3 + 1] - cy) + a * (pts[i * 3 + 2] - cz)); return -lo; };
    let rx = 0, rz = 0, best = h(0, 0); for (let s = .08; s > .002; s *= .6) for (let k = 0; k < 12; k++) { let hit = false; for (const [a, b] of [[s, 0], [-s, 0], [0, s], [0, -s]]) { if (Math.abs(rx + a) > .5 || Math.abs(rz + b) > .5) continue; const q = h(rx + a, rz + b); if (q < best - 1e-5) { best = q; rx += a; rz += b; hit = true; } } if (!hit) break; }
    const com = new THREE.Vector3(cx, cy, cz), rest = k => new THREE.Matrix4().makeTranslation(0, (best - cy) * k, 0).multiply(about(com, X, rx * k)).multiply(about(com, Z, rz * k));
    const M = last.map(q => rest(1).multiply(q)), drops = [];
    for (let b = 1; b < n; b++) {
      let lim = 0; if (/twist|clav/i.test(B[b].name)) continue; for (const [re, a] of LIMP) if (re.test(B[b].name)) lim = a; if (!lim) continue; const sub = under[b], S = skin(M), J = joint(M, b), mid = new THREE.Vector3(); let cnt = 0, lo = 1e9; for (let i = 0; i < nv; i++) if (sub[main[i]]) { mid.x += S[i * 3]; mid.y += S[i * 3 + 1]; mid.z += S[i * 3 + 2]; lo = Math.min(lo, S[i * 3 + 1]); cnt++; } if (!cnt || lo < .012) continue;
      mid.multiplyScalar(1 / cnt).sub(J); const ax = new THREE.Vector3(mid.z, 0, -mid.x); if (ax.lengthSq() < 1e-6) continue; ax.normalize(); // turning about this axis lowers the limb
      const low = a => { const R = about(J, ax, a); let q = 1e9; for (let i = 0; i < nv; i++) if (sub[main[i]]) q = Math.min(q, v.fromArray(S, i * 3).applyMatrix4(R).y); return q; };
      let a = 0; for (let s = lim / 24; a < lim; a += s) { const q = low(a + s); if (q < .004 || q > low(a) + 1e-4) break; } if (a <= 0) continue; const R = about(J, ax, a); for (let i = 0; i < n; i++) if (sub[i]) M[i].premultiply(R); drops.push([b, ax, a]);
    }
    const ch = B.findIndex(b => b.name === 'chest'), lie = joint(M, ch < 0 ? 0 : ch); c.lie = [lie.x, lie.z]; // where the chest ends up, for the blood
    for (let f = 0; f < c.frames; f++) { const u = Math.min(1, Math.max(0, (f / (c.frames - 1) - .5) / .45)), k = u * u * (3 - 2 * u); if (!k) continue; const Q = read(c.row + f).map(q => rest(k).multiply(q)); for (const [b, ax, a] of drops) { const R = about(joint(Q, b), ax, a * k); for (let i = 0; i < n; i++) if (under[b][i]) Q[i].premultiply(R); } write(c.row + f, Q); }
  }
  tex.needsUpdate = true;
}
