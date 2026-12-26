// Retargeting, looping and pose authoring on the shared skeleton. A pose = {p:Vector3 hips, q:Quaternion[] local per bone}.
import { Quaternion, Vector3, Matrix4 } from 'three';
import { BONES, NAMES, IDX, PARENT } from './skeleton.mjs';
import { childOf } from './human.mjs';
import { readBvh } from './bvh.mjs';
export const FPS = 30;
const NB = BONES.length, v3 = (x, y, z) => new Vector3(x, y, z), Q = () => new Quaternion();
export const frameQ = (d, side) => { const x = d.clone().normalize(), y = side.clone().addScaledVector(x, -side.dot(x)).normalize(), z = x.clone().cross(y); return Q().setFromRotationMatrix(new Matrix4().makeBasis(x, y, z)); };
export const align = (d0, s0, d1, s1) => frameQ(d1, s1).multiply(frameQ(d0, s0).invert()); // rotation taking frame 0 to frame 1

export function makeRig(joints) {
  const J = joints, dir = n => J[IDX[childOf(n)]].clone().sub(J[IDX[n]]).normalize(), rig = { J, off: J.map((j, b) => PARENT[b] < 0 ? j.clone() : j.clone().sub(J[PARENT[b]])), dir, A: J.map(() => Q()), hand: {} };
  for (const S of 'LR') {
    const sx = S === 'L' ? 1 : -1, out = v3(sx, 0, 0), u = dir('arm' + S), f = dir('forearm' + S), bend = f.clone().addScaledVector(u, -f.dot(u)).normalize();
    const Au = align(u, bend, out, v3(0, .5, .86)), Af = Au.clone().multiply(Q().setFromUnitVectors(f, u));
    // hand frame in bind space: f = towards fingers, t = towards thumb, n = out of the palm
    const hf = dir('hand' + S), th = J[IDX['thumb' + S]].clone().sub(J[IDX['hand' + S]]); th.addScaledVector(hf, -th.dot(hf)).normalize();
    const palm = S === 'L' ? hf.clone().cross(th).negate() : hf.clone().cross(th);
    rig.hand[S] = { f: hf, t: th, n: palm, bend, u, fd: f };
    const Ah = align(hf, th, out, v3(0, 0, 1)), Ac = Q().setFromUnitVectors(dir('clavicle' + S), v3(sx * .93, .33, -.12).normalize()).slerp(Q(), .5);
    for (const [n, q] of [['clavicle', Ac], ['arm', Au], ['armTwist', Au], ['forearm', Af], ['foreTwist', Af], ['hand', Ah], ['fingers', Ah], ['fingertips', Ah], ['thumb', Ah]]) rig.A[IDX[n + S]] = q.clone();
    rig.legAlign = rig.legAlign || {}; rig.legAlign[S] = { thigh: dir('thigh' + S), shin: dir('shin' + S) };
  }
  rig.legLen = J[IDX.thighL].distanceTo(J[IDX.shinL]) + J[IDX.shinL].distanceTo(J[IDX.footL]); rig.hipY = J[IDX.hips].y;
  return rig;
}
const SRC = { hips: 'Hips', spine: 'LowerBack', spine1: 'Spine', chest: 'Spine1', neck: 'Neck1', head: 'Head', jaw: 'Head' };
for (const [S, W] of [['L', 'Left'], ['R', 'Right']]) Object.assign(SRC, { ['clavicle' + S]: W + 'Shoulder', ['arm' + S]: W + 'Arm', ['armTwist' + S]: W + 'Arm', ['forearm' + S]: W + 'ForeArm', ['foreTwist' + S]: W + 'ForeArm', ['hand' + S]: W + 'Hand', ['fingers' + S]: W + 'Hand', ['fingertips' + S]: W + 'Hand', ['thumb' + S]: W + 'Hand', ['thigh' + S]: W + 'UpLeg', ['shin' + S]: W + 'Leg', ['foot' + S]: W + 'Foot', ['toes' + S]: W + 'ToeBase' });

export function toLocal(R) { return R.map((r, b) => PARENT[b] < 0 ? r.clone() : R[PARENT[b]].clone().invert().multiply(r)); }
export function fk(rig, pose) { const R = [], P = []; for (let b = 0; b < NB; b++) { const p = PARENT[b]; if (p < 0) { R[b] = pose.q[b].clone(); P[b] = pose.p.clone(); } else { R[b] = R[p].clone().multiply(pose.q[b]); P[b] = rig.off[b].clone().applyQuaternion(R[p]).add(P[p]); } } return { R, P }; }
export const clone = p => ({ p: p.p.clone(), q: p.q.map(q => q.clone()) });
export const lerp = (a, b, t) => ({ p: a.p.clone().lerp(b.p, t), q: a.q.map((q, i) => q.clone().slerp(b.q[i], t)) });
const takes = new Map();
// whole take at 30 fps as local poses
export function take(rig, dir, name) {
  if (takes.has(name)) return takes.get(name);
  const b = readBvh(`${dir}/cmu/${name}.bvh`), T = b.T, step = b.fps / FPS, n = Math.floor((b.frames - 2) / step), out = [];
  const leg = T.pos[b.idx.LeftUpLeg].distanceTo(T.pos[b.idx.LeftLeg]) + T.pos[b.idx.LeftLeg].distanceTo(T.pos[b.idx.LeftFoot]), k = rig.legLen / leg, A = rig.A.map(q => q.clone());
  for (const [S, W] of [['L', 'Left'], ['R', 'Right']]) {
    const d = (x, y) => T.pos[b.idx[y]].clone().sub(T.pos[b.idx[x]]).normalize(), la = rig.legAlign[S];
    A[IDX['thigh' + S]] = Q().setFromUnitVectors(la.thigh, d(W + 'UpLeg', W + 'Leg')); A[IDX['shin' + S]] = Q().setFromUnitVectors(la.shin, d(W + 'Leg', W + 'Foot'));
  }
  const src = NAMES.map(x => b.idx[SRC[x]]), prev = [];
  for (let i = 0; i < n; i++) {
    const c = 1 + i * step, acc = [-2, 0, 2].map(o => b.at(c + o)), R = NAMES.map((_, j) => { const q = acc[1].rot[src[j]].clone(); const s = acc[0].rot[src[j]].clone().slerp(acc[2].rot[src[j]], .5); return q.slerp(s, .5).multiply(A[j]); });
    const hip = acc[1].pos[0].clone().multiplyScalar(k); hip.y += rig.hipY - T.pos[0].y * k + 0; // both stand at rest height in the T pose
    const q = toLocal(R); q.forEach((x, j) => { if (prev[j] && prev[j].dot(x) < 0) x.set(-x.x, -x.y, -x.z, -x.w); prev[j] = x; }); out.push({ p: hip, q });
  }
  takes.set(name, out); return out;
}
export const yawOf = pose => { const f = v3(0, 0, 1).applyQuaternion(pose.q[0]); return Math.atan2(f.x, f.z); };
const RY = a => Q().setFromAxisAngle(v3(0, 1, 0), a);
export function turn(poses, a, about = poses[0].p) { const r = RY(a), c = v3(about.x, 0, about.z); return poses.map(s => { const o = clone(s); o.p.sub(c).applyQuaternion(r); o.q[0].premultiply(r); return o; }); }
const FEAT = ['head', 'handL', 'handR', 'shinL', 'shinR', 'footL', 'footR', 'toesL', 'toesR', 'chest'].map(n => IDX[n]);
function feats(rig, poses) { return poses.map(s => { const inv = RY(-yawOf(s)), P = fk(rig, s).P; return FEAT.flatMap(b => P[b].clone().sub(P[0]).applyQuaternion(inv).toArray().concat()).concat(s.p.y); }); }
// best loop inside [from,to) seconds with length in [min,max] seconds. straight = walk in a line
export function findLoop(rig, poses, { from = 0, to = 1e9, min = 1, max = 3, straight = true, minSpeed = 0, energy = 0 }) {
  const a0 = Math.round(from * FPS), a1 = Math.min(poses.length - 10, Math.round(to * FPS)), F = feats(rig, poses); let best = null;
  const d = (i, j) => { let s = 0; for (let k = 0; k < F[i].length; k++) s += (F[i][k] - F[j][k]) ** 2; return s; };
  for (let a = a0 + 1; a < a1; a++) for (let n = Math.round(min * FPS); n <= max * FPS && a + n + 8 < a1 + 8 && a + n + 8 < poses.length; n++) {
    let c = d(a, a + n) + d(a + 3, a + n + 3) + d(a + 6, a + n + 6); let dy = Math.abs(yawOf(poses[a]) - yawOf(poses[a + n])); dy = Math.min(dy, Math.PI * 2 - dy); c += dy * dy * (straight ? 2 : .3);
    if (minSpeed) { const p = poses[a].p, q = poses[a + n].p, sp = Math.hypot(q.x - p.x, q.z - p.z) / (n / FPS); if (sp < minSpeed) continue; }
    if (energy) { let e = 0; for (let k = 3; k < n; k += 3) e = Math.max(e, d(a, a + k)); if (e < energy) continue; }
    if (straight) { const m = poses[a + (n >> 1)].p, p = poses[a].p, q = poses[a + n].p, lx = q.x - p.x, lz = q.z - p.z, l = Math.hypot(lx, lz) || 1, o = ((m.x - p.x) * lz - (m.z - p.z) * lx) / l; c += o * o * 2; }
    c *= 1 + .1 * (n / FPS - min); if (!best || c < best.c) best = { a, n, c };
  }
  return best;
}
// frames a..a+n, facing +z, forward drift removed, first k frames blended with what follows the end
export function makeLoop(poses, { a, n }, k = 8, { face = null } = {}) {
  k = Math.min(k, n >> 1, poses.length - a - n - 1); const A = poses[a].p, B = poses[a + n].p, dx = B.x - A.x, dz = B.z - A.z, dist = Math.hypot(dx, dz), speed = dist / (n / FPS);
  let s = v3(), yaw = face; if (yaw === null) { if (dist > .3) yaw = Math.atan2(dx, dz); else { for (let i = 0; i < n; i++) { const y = yawOf(poses[a + i]); s.x += Math.sin(y); s.z += Math.cos(y); } yaw = Math.atan2(s.x, s.z); } }
  const flat = []; for (let i = 0; i < n + k; i++) { const o = clone(poses[a + i]); o.p.x -= A.x + dx * i / n; o.p.z -= A.z + dz * i / n; flat.push(o); }
  const out = []; for (let i = 0; i < n; i++) out.push(i < k ? lerp(flat[n + i], flat[i], (i + .5) / k) : flat[i]);
  const c = out.reduce((m, o) => m.add(o.p), v3()).divideScalar(n); c.y = 0; for (const o of out) o.p.sub(c);
  return { poses: turn(out, -yaw, v3()), speed };
}
export function cut(poses, t0, t1, { face = 0, anchor = 0 } = {}) { // one-shot; keeps root motion relative to the anchor frame
  const a = Math.round(t0 * FPS), b = Math.min(poses.length, Math.round(t1 * FPS)), s = poses.slice(a, b), c = s[Math.min(s.length - 1, Math.round(anchor * (s.length - 1)))]; return turn(s, face - yawOf(c), c.p);
}
export function resample(poses, n) { return Array.from({ length: n }, (_, i) => { const x = i * (poses.length - 1) / Math.max(1, n - 1), k = Math.min(poses.length - 2, Math.floor(x)); return poses.length < 2 ? clone(poses[0]) : lerp(poses[k], poses[k + 1], x - k); }); }
// --- authoring helpers. World-axis rotation of one bone (children follow)
export function rot(rig, pose, bone, x, y = 0, z = 0) { const b = IDX[bone], { R } = fk(rig, pose), p = PARENT[b], q = Q().setFromAxisAngle(v3(0, 1, 0), y).multiply(Q().setFromAxisAngle(v3(1, 0, 0), x)).multiply(Q().setFromAxisAngle(v3(0, 0, 1), z)); const g = q.multiply(R[b]); pose.q[b] = p < 0 ? g : R[p].clone().invert().multiply(g); return pose; }
// two-bone arm IK. target/pole in world space, handQ = world rotation of the hand bone or null, w = blend with the existing pose
export function armIK(rig, pose, S, target, pole, handQ = null, w = 1) {
  const { R, P } = fk(rig, pose), a = IDX['arm' + S], f = IDX['forearm' + S], h = IDX['hand' + S], l1 = rig.off[f].length(), l2 = rig.off[h].length(), s = P[a], d = target.clone().sub(s), L = Math.min(d.length(), (l1 + l2) * .995), dir = d.normalize();
  const c = Math.max(-1, Math.min(1, (l1 * l1 + L * L - l2 * l2) / (2 * l1 * L))), ph = pole.clone().addScaledVector(dir, -pole.dot(dir)).normalize(), e = s.clone().addScaledVector(dir, l1 * c).addScaledVector(ph, l1 * Math.sqrt(1 - c * c)), end = s.clone().addScaledVector(dir, L);
  const u = e.clone().sub(s).normalize(), g = end.clone().sub(e).normalize(), H = rig.hand[S]; let bend = g.clone().addScaledVector(u, -g.dot(u)); if (bend.length() < .02) bend = ph.clone().negate(); bend.normalize();
  const Ru = align(H.u, H.bend, u, bend), Rf = align(H.u, H.bend, g, bend.clone().addScaledVector(g, -bend.dot(g)).lengthSq() > 1e-4 ? bend : ph).multiply(Q().setFromUnitVectors(H.fd, H.u)); const o = clone(pose);
  o.q[a] = R[PARENT[a]].clone().invert().multiply(Ru); o.q[f] = Ru.clone().invert().multiply(Rf); if (handQ) o.q[h] = Rf.clone().invert().multiply(handQ); else o.q[h] = Q().slerp(pose.q[h], .4);
  for (const b of [a, f, h]) pose.q[b].slerp(o.q[b], w); return pose;
}
// world rotation of a hand whose fingers point along f and whose thumb side points along t
export const handRot = (rig, S, f, t) => align(rig.hand[S].f, rig.hand[S].t, f, t);
export function curl(rig, pose, S, a, b = a, th = .35) { // finger flexion in radians
  const H = rig.hand[S], ax = H.f.clone().cross(H.n).normalize(); pose.q[IDX['fingers' + S]].setFromAxisAngle(ax, a); pose.q[IDX['fingertips' + S]].setFromAxisAngle(ax, b); const ta = H.f.clone().multiplyScalar(S === 'L' ? -1 : 1); pose.q[IDX['thumb' + S]].setFromAxisAngle(ta, th * .7).multiply(Q().setFromAxisAngle(ax, th * .5)); return pose;
}
function twistOf(q, ax) { const d = q.x * ax.x + q.y * ax.y + q.z * ax.z, t = new Quaternion(ax.x * d, ax.y * d, ax.z * d, q.w); return t.lengthSq() < 1e-8 ? Q() : t.normalize(); }
// final global rotations with half of the arm/forearm roll moved into the twist bones
export function solve(rig, pose) {
  const q = pose.q.map(x => x.clone());
  for (const S of 'LR') {
    const a = IDX['arm' + S], at = IDX['armTwist' + S], ft = IDX['foreTwist' + S], h = IDX['hand' + S], u = rig.dir('arm' + S), f = rig.dir('forearm' + S);
    q[at] = Q(); q[ft] = Q().slerp(twistOf(q[h], f), .6); const tw = twistOf(q[a], u); const half = Q().slerp(tw.w < 0 ? new Quaternion(-tw.x, -tw.y, -tw.z, -tw.w) : tw, .5); q['x' + a] = half;
  }
  const { R, P } = fk(rig, { p: pose.p, q });
  for (const S of 'LR') { const a = IDX['arm' + S]; R[a] = R[a].clone().multiply(q['x' + a].clone().invert()); }
  return { R, P };
}
// 3 rows of M = T(P) R T(-J) per bone
export function bake(rig, pose, out, o) { const { R, P } = solve(rig, pose), m = new Matrix4(), t = v3(); for (let b = 0; b < NB; b++) { t.copy(rig.J[b]).applyQuaternion(R[b]).negate().add(P[b]); m.makeRotationFromQuaternion(R[b]); const e = m.elements; out.set([e[0], e[4], e[8], t.x, e[1], e[5], e[9], t.y, e[2], e[6], e[10], t.z], o + b * 12); } }
// ankle IK with the knee kept in the plane it already bends in; the foot keeps its world rotation
export function legIK(rig, pose, S, target) {
  const { R, P } = fk(rig, pose), a = IDX['thigh' + S], k = IDX['shin' + S], h = IDX['foot' + S], l1 = rig.off[k].length(), l2 = rig.off[h].length(), s = P[a], d = target.clone().sub(s), L = Math.min(d.length(), (l1 + l2) * .998), dir = d.normalize();
  const pole = v3(0, 0, 1).applyQuaternion(R[a]); pole.addScaledVector(dir, -pole.dot(dir)).normalize();
  const c = Math.max(-1, Math.min(1, (l1 * l1 + L * L - l2 * l2) / (2 * l1 * L))), e = s.clone().addScaledVector(dir, l1 * c).addScaledVector(pole, l1 * Math.sqrt(1 - c * c)), end = s.clone().addScaledVector(dir, L);
  const Ra = Q().setFromUnitVectors(P[k].clone().sub(P[a]).normalize(), e.clone().sub(s).normalize()).multiply(R[a]), Rk = Q().setFromUnitVectors(P[h].clone().sub(P[k]).normalize(), end.clone().sub(e).normalize()).multiply(R[k]);
  pose.q[a] = R[PARENT[a]].clone().invert().multiply(Ra); pose.q[k] = Ra.clone().invert().multiply(Rk); pose.q[h] = Rk.clone().invert().multiply(R[h]); return pose;
}
// smooth keyframes: keys [{t, name: number|[x,y,z]}], missing names hold/interpolate from their neighbours
export function keyed(keys) {
  const names = new Set(keys.flatMap(k => Object.keys(k).filter(n => n !== 't')));
  return t => { const o = {}; for (const n of names) { const ks = keys.filter(k => n in k); let i = 0; while (i < ks.length - 1 && ks[i + 1].t <= t) i++; const a = ks[i], b = ks[Math.min(ks.length - 1, i + 1)], p = ks[Math.max(0, i - 1)], q = ks[Math.min(ks.length - 1, i + 2)]; const f = (P, A_, B, D) => { if (a === b || t <= a.t) return A_; const h = b.t - a.t, u = Math.min(1, (t - a.t) / h), m0 = p === a ? 0 : (B - P) / (b.t - p.t) * h, m1 = q === b ? 0 : (D - A_) / (q.t - a.t) * h, u2 = u * u, u3 = u2 * u; return (2 * u3 - 3 * u2 + 1) * A_ + (u3 - 2 * u2 + u) * m0 + (3 * u2 - 2 * u3) * B + (u3 - u2) * m1; }; o[n] = Array.isArray(a[n]) ? a[n].map((_, k) => f(p[n][k], a[n][k], b[n][k], q[n][k])) : f(p[n], a[n], b[n], q[n]); } return o; };
}
