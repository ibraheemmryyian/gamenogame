// CMU BVH reader. Rotations are returned as world-space deltas from the T-pose stored in frame 0.
import fs from 'node:fs';
import { Quaternion, Vector3 } from 'three';
const UNIT = 0.056444; // CMU length unit -> metres
const AX = { X: new Vector3(1, 0, 0), Y: new Vector3(0, 1, 0), Z: new Vector3(0, 0, 1) };
export function readBvh(file) {
  const tok = fs.readFileSync(file, 'utf8').split(/\s+/), joints = [], stack = []; let i = 0, nch = 0, cur = null, end = false;
  for (; i < tok.length; i++) {
    const t = tok[i];
    if (t === 'ROOT' || t === 'JOINT') { cur = { name: tok[++i], parent: stack.length ? stack.at(-1) : -1, off: null, ch: [], ci: 0 }; joints.push(cur); end = false; }
    else if (t === 'End') { end = true; i++; }
    else if (t === '{') stack.push(end ? -9 : joints.length - 1);
    else if (t === '}') { stack.pop(); end = false; }
    else if (t === 'OFFSET') { const o = new Vector3(+tok[i + 1], +tok[i + 2], +tok[i + 3]).multiplyScalar(UNIT); if (end) cur.end = o; else cur.off = o; i += 3; }
    else if (t === 'CHANNELS') { const n = +tok[++i]; cur.ci = nch; nch += n; for (let k = 0; k < n; k++) cur.ch.push(tok[++i]); }
    else if (t === 'MOTION') break;
  }
  while (tok[i] !== 'Frames:') i++;
  const frames = +tok[i + 1], dt = +tok[i + 4]; i += 5;
  const data = new Float32Array(frames * nch); for (let k = 0; k < data.length; k++) data[k] = +tok[i + k];
  const idx = Object.fromEntries(joints.map((j, k) => [j.name, k])), q = new Quaternion();
  const pose = f => {
    const rot = [], pos = [];
    joints.forEach((j, k) => {
      const l = new Quaternion(), p = j.off.clone();
      j.ch.forEach((c, n) => {
        const v = data[f * nch + j.ci + n];
        if (c.endsWith('position')) { if (n === 0) p.set(0, 0, 0); p['xyz'['XYZ'.indexOf(c[0])]] = v * UNIT; } else l.multiply(q.setFromAxisAngle(AX[c[0]], v * Math.PI / 180));
      });
      if (j.parent < 0) { rot[k] = l; pos[k] = p; } else { rot[k] = rot[j.parent].clone().multiply(l); pos[k] = p.applyQuaternion(rot[j.parent]).add(pos[j.parent]); }
    });
    return { rot, pos };
  };
  const T = pose(0), inv = T.rot.map(r => r.clone().invert());
  return { joints, idx, frames, fps: 1 / dt, T, at(f) { const p = pose(Math.max(1, Math.min(frames - 1, Math.round(f)))); p.rot.forEach((r, k) => r.multiply(inv[k])); return p; } };
}
