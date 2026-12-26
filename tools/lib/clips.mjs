import * as A from './anim.mjs';
import { NAMES, IDX, PARENT } from './skeleton.mjs';
// Bakes {name:{poses,loop,speed}} into one float texture (3 texels per bone, one row per frame).
// put(bytes) stores the texture and returns its name in the manifest
export function bakeClips(rig, clips, put) {
  const w = NAMES.length * 3, rows = Object.values(clips).reduce((s, c) => s + c.poses.length, 0), out = new Float32Array(rows * w * 4), table = {}; let row = 0;
  for (const [n, c] of Object.entries(clips)) { table[n] = { row, frames: c.poses.length, fps: A.FPS, speed: +(c.speed || 0).toFixed(3), loop: !!c.loop, ...(c.meta || {}) }; for (const p of c.poses) A.bake(rig, p, out, w * 4 * row++); }
  return { file: put(Buffer.from(out.buffer)), table, w, h: rows };
}
// lowest skinned point per frame, from a sample of body vertices
export function lowest(rig, poses, pts) { const m = new Float32Array(NAMES.length * 12); return poses.map(p => { A.bake(rig, p, m, 0); let lo = 1e9; for (const v of pts) { let y = 0; for (let k = 0; k < 4; k++) { const w = v.sw[k]; if (!w) continue; const o = v.si[k] * 12 + 4; y += w * (m[o] * v.p[0] + m[o + 1] * v.p[1] + m[o + 2] * v.p[2] + m[o + 3]); } lo = Math.min(lo, y); } return lo; }); }
// put the clip on the floor: constant offset from a low percentile, plus a smoothed push-up where it still digs in
export function ground(rig, c, pts, { pct = .12, follow = 0 } = {}) {
  const lo = lowest(rig, c.poses, pts), s = [...lo].sort((a, b) => a - b), base = s[Math.floor(s.length * pct)], n = lo.length;
  let fix = lo.map(y => { const e = y - base; return -base - (e < 0 ? e : e * follow); }); const wrap = i => c.loop ? (i + n) % n : Math.max(0, Math.min(n - 1, i));
  const sm = fix.map((_, i) => { let a = 0, t = 0; for (let k = -3; k <= 3; k++) { const w = 4 - Math.abs(k); a += fix[wrap(i + k)] * w; t += w; } return a / t; }); c.poses.forEach((p, i) => { p.p.y += Math.max(sm[i], fix[i] - .01); }); return c;
}
