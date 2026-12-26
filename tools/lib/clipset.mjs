// Every animation clip in the game: which mocap take it comes from, how it loops, what is authored on top.
import { Matrix4, Vector3, Quaternion } from 'three';
import * as A from './anim.mjs';
import { bakeClips, ground } from './clips.mjs';
import { IDX, NAMES } from './skeleton.mjs';
const v = (x, y, z) => new Vector3(x, y, z), TAU = Math.PI * 2;
export function samplePts(B, J) { // sparse body points in the shared bind pose, good enough for floor contact
  const pts = []; const at = (n, dx, dy, dz) => { const j = J[IDX[n]], si = [IDX[n], 0, 0, 0]; pts.push({ p: [j.x + dx, j.y + dy, j.z + dz], si, sw: [1, 0, 0, 0] }); };
  for (const S of 'LR') { const f = J[IDX['foot' + S]].y, t = J[IDX['toes' + S]].y; for (const x of [-.035, .035]) { at('foot' + S, x, -f, -.06); at('toes' + S, x, -t, .0); at('toes' + S, x * .7, -t, .07); } at('shin' + S, 0, 0, .06); at('shin' + S, 0, 0, -.05); at('hand' + S, 0, 0, 0); at('fingers' + S, 0, -.02, 0); at('forearm' + S, 0, 0, -.045); at('arm' + S, 0, .05, 0); at('arm' + S, 0, 0, -.07); }
  at('hips', 0, 0, -.12); at('hips', .14, 0, 0); at('hips', -.14, 0, 0); at('hips', 0, 0, .11); at('chest', 0, 0, -.13); at('chest', 0, 0, .13); at('spine1', 0, .05, .13); at('head', 0, .12, -.1); at('head', 0, .1, .11); at('head', .08, .1, 0); at('head', -.08, .1, 0); at('head', 0, .21, 0); return pts;
}
// where held items sit: grip = gun (barrel along the fingers), gripMelee = shaft (blade up past the thumb)
export function grips(J) {
  const rig = A.makeRig(J), H = rig.hand.R, c = J[IDX.handR].clone().addScaledVector(H.f, .085).addScaledVector(H.n, .03), m = (z, y) => { const x = y.clone().cross(z).normalize(); return new Matrix4().makeBasis(x, z.clone().cross(x), z.clone().normalize()).setPosition(c).toArray().map(q => +q.toFixed(5)); };
  const tilt = H.t.clone().multiplyScalar(.9).addScaledVector(H.f, .43).normalize(); return { hand: { bone: IDX.handR, grip: m(H.f, H.t), gripMelee: m(tilt, H.f.clone().negate()) } };
}
export async function buildClipset(B, J, SRC, file) {
  const rig = A.makeRig(J), pts = samplePts(B, J), C = {}, T = n => A.take(rig, SRC, n), ph = (i, n, k = 1, o = 0) => Math.sin(TAU * (i / n * k + o));
  if (process.env.TAKES) { for (const n of process.env.TAKES.split(',')) { const p = T(n), s = Math.max(1, Math.ceil(p.length / 200)); C['raw_' + n] = { poses: p.filter((_, i) => i % s === 0).map(q => { const o = A.clone(q); o.p.x = o.p.z = 0; for (const S of 'LR') A.curl(rig, o, S, .3); return o; }), loop: false, meta: { len: p.length / 30 } }; } return bakeClips(rig, C, file); }
  const hands = (p, l, r = l) => { A.curl(rig, p, 'L', l, l * .9); A.curl(rig, p, 'R', r, r * .9); return p; };
  const loop = (name, tk, o, fx = p => p, k = 8) => { const p = T(tk), l = A.findLoop(rig, p, o), m = A.makeLoop(p, l, k, o); m.poses.forEach((q, i) => fx(q, i, m.poses.length)); C[name] = ground(rig, { ...m, speed: o.still ? 0 : m.speed, loop: true }, pts, { follow: o.still ? 1 : 0 }); console.log(`  ${name}: ${tk} @${(l.a / 30).toFixed(1)}s ${(l.n / 30).toFixed(2)}s cost ${l.c.toFixed(3)} speed ${C[name].speed.toFixed(2)}`); };
  const once = (name, poses, frames, fx = p => p, g = { follow: 0 }, meta) => { const s = A.resample(poses, frames); s.forEach((q, i) => fx(q, i, frames)); C[name] = ground(rig, { poses: s, loop: false, speed: 0, meta }, pts, g); };
  // dead weight: rounded back, neck craned forward, head lolling to one side
  const slouch = (p, k, side = 1, w = 0) => { A.rot(rig, p, 'spine1', .20 * k, 0, .06 * side * k); A.rot(rig, p, 'chest', .16 * k, .05 * side * k, 0); A.rot(rig, p, 'neck', .10 * k, 0, .10 * side * k + w * .05); A.rot(rig, p, 'head', -.22 * k + w * .04, .1 * side * w, .16 * side * k); A.rot(rig, p, 'jaw', .10 + .05 * w); return p; };
  const reach = (p, S, fwd, up, out, w, hang = .5) => { const { P } = A.fk(rig, p), s = P[IDX['arm' + S]], sx = S === 'L' ? 1 : -1; const f = v(sx * .1, -hang, 1).normalize(); return A.armIK(rig, p, S, v(s.x + sx * out, s.y + up, s.z + fwd), v(sx * .5, -.85, -.1), A.handRot(rig, S, f, v(-sx * .75, .6, .25)), w); };

  loop('z_idle', '77_02', { min: 3, max: 6, straight: false, still: 1 }, (p, i, n) => hands(slouch(p, 1.15, 1, ph(i, n, 2)), .55, .4));
  loop('z_idle2', '111_28', { min: 3, max: 6, straight: false, still: 1 }, (p, i, n) => hands(slouch(p, 1.5, -1, ph(i, n, 1) * 1.4), .35, .6));
  loop('z_walk1', '120_22', { min: 1.8, max: 4.5 }, (p, i, n) => hands(slouch(p, .45, 1, ph(i, n, 2)), .5));
  loop('z_walk2', '104_41', { minSpeed: .45, min: 1.8, max: 4.5 }, (p, i, n) => { slouch(p, .8, -1, ph(i, n, 2)); reach(p, 'L', .30, -.40 + .03 * ph(i, n, 2), .02, .8); reach(p, 'R', .16, -.52 + .03 * ph(i, n, 2, .4), .05, .85); hands(p, .5, .35); });
  loop('z_limp', '105_24', { min: 1.6, max: 4, minSpeed: .45 }, (p, i, n) => { slouch(p, .8, 1, ph(i, n, 1)); hands(p, .5); });
  loop('z_jog', '16_35', { min: .6, max: 1.3 }, (p, i, n) => { slouch(p, .9, 1, ph(i, n, 2)); reach(p, 'L', .40, -.20 + .07 * ph(i, n, 1), .0, .75); reach(p, 'R', .28, -.34 + .07 * ph(i, n, 1, .5), .05, .7); hands(p, .5, .6); });
  loop('z_run', '09_01', { min: .5, max: 1.05 }, (p, i, n) => { A.rot(rig, p, 'spine', .16); slouch(p, .9, -1, ph(i, n, 2)); reach(p, 'L', .47, -.10 + .10 * ph(i, n, 1), .02, .8, .1); reach(p, 'R', .45, -.16 + .10 * ph(i, n, 1, .5), .02, .8, .1); hands(p, .6, .5); A.rot(rig, p, 'jaw', .22); });
  loop('s_idle', '82_08', { from: 0, to: 9, min: 2.5, max: 5, straight: false, still: 1 }, p => hands(p, .5, .75));
  loop('s_walk', '07_01', { min: .9, max: 1.3 }, p => hands(p, .5, .8)); loop('s_run', '09_01', { min: .5, max: 1.05 }, p => hands(p, .9, 1.0));
  loop('s_sneak', '136_09', { from: 1.5, min: .9, max: 3 }, p => hands(p, .5, .8));
  loop('s_sit', '114_05', { from: 0, to: 3, min: 1.2, max: 2.6, straight: false, still: 1 }, p => hands(p, .5));
  loop('s_work', '62_07', { from: 2, to: 7.5, min: .5, max: 2, energy: .05, straight: false, still: 1 }, p => hands(p, .7, 1.2));
  loop('s_downed', '113_08', { from: 6, to: 10, min: 1.2, max: 3, straight: false, still: 1 }, (p, i, n) => { A.rot(rig, p, 'head', -.12 + .05 * ph(i, n), .2 * ph(i, n)); hands(p, .4); });
  // --- one shots cut from mocap
  const fall = T('90_16'), drop = T('90_18'), hipY = fall.map(p => p.p.y), first = (ps, th) => ps.findIndex(p => p.p.y < th), f0 = first(fall, .82), d0 = first(drop, .85); console.log(`  falls start at ${(f0 / 30).toFixed(2)}s and ${(d0 / 30).toFixed(2)}s, rest hip ${hipY.at(-1).toFixed(2)}`);
  const seg = (ps, a, b) => A.turn(ps.slice(Math.max(0, a), b), -A.yawOf(ps[Math.max(0, a)]), ps[Math.max(0, a)].p).map(q => { q.p.x -= ps[Math.max(0, a)].p.x; q.p.z -= ps[Math.max(0, a)].p.z; return q; });
  const limp = (p, i, n) => { hands(p, .45, .3); const t = i / n; slouch(p, .5 * (1 - t)); A.rot(rig, p, 'jaw', .15); };
  const low = { pct: .0, follow: 0 }, settle = { pct: .5, follow: .85 };
  once('z_die2', seg(drop, d0 - 12, d0 + 40), 44, limp, settle); once('z_fall', seg(fall, f0 - 4, f0 + 40), 32, (p, i, n) => hands(p, .3), settle);
  once('s_die', seg(drop, d0 - 16, d0 + 40), 50, p => hands(p, .4), settle);
  const up = T('139_16'); const ym = Math.min(...up.map(p => p.p.y)); let u0 = up.findIndex(p => p.p.y > ym + .08), u1 = up.findIndex(p => p.p.y > ym + .76); if (u1 < 0) u1 = up.length - 1; console.log(`  getup ${(u0 / 30).toFixed(2)}..${(u1 / 30).toFixed(2)}s`);
  const gu = up.slice(Math.max(0, u0 - 22), Math.min(up.length, u1 + 12)), fin = gu.at(-1), guT = A.turn(gu, -A.yawOf(fin), fin.p); guT.forEach(q => { q.p.x -= fin.p.x; q.p.z -= fin.p.z; });
  once('z_getup', guT, 62, (p, i, n) => { slouch(p, .9 * (i / n), 1); hands(p, .3 + .2 * i / n); }, { pct: .3, follow: .6 });
  // belly crawl on the prone pose: chest propped up, arms reach and haul in turn, legs trail
  { const b = A.clone(guT[0]), F = A.fk(rig, b), d = F.P[IDX.head].clone().sub(F.P[0]), prone = A.turn([b], -Math.atan2(d.x, d.z), b.p)[0], n = 48, poses = [], sp = .56; console.log('  prone heading ' + Math.atan2(d.x, d.z).toFixed(2)); prone.p.set(0, .13, 0);
    for (let i = 0; i < n; i++) {
      const p = A.clone(prone), u = i / n, s = Math.sin(TAU * u), c = Math.cos(TAU * u); A.rot(rig, p, 'hips', -.06, .10 * s, .16 * c); A.rot(rig, p, 'spine', -.14, -.06 * s, -.05 * c); A.rot(rig, p, 'spine1', -.20, -.05 * s, -.06 * c); A.rot(rig, p, 'chest', -.16, .1 * s, .04 * c); A.rot(rig, p, 'neck', -.22, .06 * s); A.rot(rig, p, 'head', -.42, .1 * s, .18); A.rot(rig, p, 'jaw', .22);
      for (const [S, o] of [['L', 0], ['R', .5]]) { const sx = S === 'L' ? 1 : -1, t = (u + o) % 1, st = t / .62, G = A.fk(rig, p), a = G.P[IDX['arm' + S]]; let z, y; if (t < .62) { z = .52 - sp * t * n / 30; y = .045; } else { const w = (t - .62) / .38, e = w * w * (3 - 2 * w); z = .52 - sp * .62 * n / 30 * (1 - e); y = .045 + .13 * Math.sin(Math.PI * w); } A.armIK(rig, p, S, v(sx * .24 + .02 * s, y, .52 + z - .12), v(sx * .9, .5, -.4), A.handRot(rig, S, v(-sx * .25, -.12 + (t > .62 ? .3 : 0), 1).normalize(), v(-sx, 0, -.2).normalize())); A.rot(rig, p, 'thigh' + S, 0, sx * (.10 + .16 * Math.max(0, S === 'L' ? s : -s))); A.rot(rig, p, 'shin' + S, 0, -sx * .22 * Math.max(0, S === 'L' ? s : -s)); }
      hands(p, .25, .3); poses.push(p);
    }
    C.z_crawl = ground(rig, { poses, loop: true, speed: sp }, pts, { pct: .5, follow: 1 }); }
  // collapse = getting up, backwards and accelerating
  { const rev = [...guT].reverse(), n = 40, e = A.resample(rev, 400); once('z_die1', Array.from({ length: n }, (_, i) => e[Math.min(399, Math.round(399 * Math.pow(i / (n - 1), 1.5)))]), n, (p, i) => { slouch(p, .7 * Math.max(0, 1 - i / 25), -1); hands(p, .4, .3); A.rot(rig, p, 'jaw', .15); }, { pct: .4, follow: .8 }); }
  // --- ladder climb, vertical drift removed; meta.climb = metres per second upwards
  { const p = T('14_33').map(A.clone); let a = p.findIndex((q, i) => i > 5 && q.p.y > p[0].p.y + .25), b = p.findIndex((q, i) => i > a + 10 && p[Math.min(p.length - 1, i + 8)].p.y - q.p.y < .02); if (b < a + 25) b = a + 45; const y0 = p[a].p.y, vy = (p[b].p.y - y0) / (b - a); p.forEach((q, i) => { q.p.y -= vy * (i - a); }); const l = A.findLoop(rig, p.slice(Math.max(0, a - 6), b + 14), { min: .8, max: 1.8, straight: false }), m = A.makeLoop(p.slice(Math.max(0, a - 6), b + 14), l, 8);
    m.poses.forEach((q, i) => { const n = m.poses.length; slouch(q, .3, 1, ph(i, n)); A.rot(rig, q, 'head', -.35); reach(q, 'L', .34, .22 + .30 * ph(i, n), .02, .85, -1.2); reach(q, 'R', .34, .22 + .30 * ph(i, n, 1, .5), .02, .85, -1.2); hands(q, .8); q.p.y += .9 - m.poses[0].p.y * 0 - .9; }); const mean = m.poses.reduce((s, q) => s + q.p.y, 0) / m.poses.length; m.poses.forEach(q => { q.p.y += .92 - mean; }); C.z_climb = { ...m, speed: 0, loop: true, meta: { climb: +(vy * 30).toFixed(2) } }; console.log(`  z_climb ${(m.poses.length / 30).toFixed(2)}s climbs ${(vy * 30).toFixed(2)} m/s`); }
  // --- authored on standing poses. Hand targets are relative to the shoulders' midpoint; feet stay planted unless stepped
  const author = (name, basePose, dur, keys, { fx = () => {}, loop: lp = false, legs = true, meta } = {}) => {
    const n = Math.round(dur * 30), K = A.keyed(keys), base = A.clone(basePose), F = A.fk(rig, base), poses = [];
    for (let i = 0; i < n; i++) {
      const t = lp ? i / 30 : i / Math.max(1, n - 1) * dur, k = K(t), p = A.clone(base); p.p.add(v(k.hx || 0, k.hy || 0, k.hz || 0)); if (k.yaw) A.rot(rig, p, 'hips', 0, k.yaw);
      A.rot(rig, p, 'spine', (k.lean || 0) * .4, (k.twist || 0) * .3); A.rot(rig, p, 'spine1', (k.lean || 0) * .35, (k.twist || 0) * .4); A.rot(rig, p, 'chest', (k.lean || 0) * .25, (k.twist || 0) * .3, k.tilt || 0); A.rot(rig, p, 'neck', (k.head || 0) * .4, (k.look || 0) * .5); A.rot(rig, p, 'head', (k.head || 0) * .6, (k.look || 0) * .5, k.roll || 0); if (k.jaw) A.rot(rig, p, 'jaw', k.jaw);
      if (legs) for (const S of 'LR') { const o = k['foot' + S] || [0, 0, 0]; A.legIK(rig, p, S, F.P[IDX['foot' + S]].clone().add(v(...o))); }
      const G = A.fk(rig, p), mid = G.P[IDX.armL].clone().add(G.P[IDX.armR]).multiplyScalar(.5);
      for (const S of 'LR') { const h = k['hand' + S]; if (!h) continue; const sx = S === 'L' ? 1 : -1, f = k['f' + S], th = k['t' + S], pole = k['pole' + S] || [sx * .6, -.8, -.2]; A.armIK(rig, p, S, mid.clone().add(v(...h)), v(...pole), f ? A.handRot(rig, S, v(...f).normalize(), v(...(th || [-sx * .7, .7, 0])).normalize()) : null, k['w' + S] ?? 1); }
      hands(p, k.gripL ?? .5, k.gripR ?? .5); fx(p, i, n, k); poses.push(p);
    }
    C[name] = ground(rig, { poses, loop: lp, speed: 0, meta }, pts, { pct: .5 });
  };
  const zi = C.z_idle.poses[0], si = C.s_idle.poses[0], wide = (p, dz = .16) => { const q = A.clone(p), { P } = A.fk(rig, q); q.p.y -= .05; A.legIK(rig, q, 'L', P[IDX.footL].clone().add(v(.03, 0, dz))); A.legIK(rig, q, 'R', P[IDX.footR].clone().add(v(-.04, 0, -dz * .8))); return q; };
  author('z_attack1', zi, .95, [ // both arms grab and drag down
    { t: 0, lean: 0, hz: 0, head: 0, jaw: .1, handL: [.24, -.42, .16], handR: [-.24, -.42, .16], fL: [0, -1, .5], fR: [0, -1, .5], footL: [0, 0, 0], gripL: .5, gripR: .5 },
    { t: .22, lean: -.12, hz: -.05, head: -.25, jaw: .3, handL: [.30, -.05, .26], handR: [-.30, .02, .24], fL: [.1, .5, 1], fR: [-.1, .5, 1], footL: [0, .06, .08], gripL: .2, gripR: .2 },
    { t: .45, lean: .45, hz: .24, hy: -.05, head: -.5, jaw: .5, handL: [.13, -.06, .54], handR: [-.13, -.02, .56], fL: [-.1, .1, 1], fR: [.1, .1, 1], footL: [0, 0, .34], gripL: .25, gripR: .25 },
    { t: .66, lean: .55, hz: .26, hy: -.09, head: -.3, jaw: .15, handL: [.10, -.22, .34], handR: [-.10, -.20, .34], fL: [-.4, -.2, 1], fR: [.4, -.2, 1], footL: [0, 0, .34], gripL: 1, gripR: 1 },
    { t: .95, lean: 0, hz: 0, hy: 0, head: 0, jaw: .1, handL: [.24, -.42, .16], handR: [-.24, -.42, .16], fL: [0, -1, .5], fR: [0, -1, .5], footL: [0, 0, 0], gripL: .5, gripR: .5 }]);
  author('z_attack2', zi, .85, [ // right hand claws across
    { t: 0, lean: 0, twist: 0, hz: 0, head: 0, jaw: .1, handL: [.24, -.42, .16], handR: [-.24, -.42, .16], fL: [0, -1, .5], fR: [0, -1, .5], footR: [0, 0, 0], gripL: .5, gripR: .5 },
    { t: .24, lean: -.05, twist: -.55, hz: -.02, head: -.2, jaw: .35, handL: [.22, -.25, .30], handR: [-.42, .22, .0], fL: [-.1, 0, 1], fR: [-.2, 1, .3], footR: [0, .05, .1], gripL: .4, gripR: .35 },
    { t: .42, lean: .38, twist: .45, hz: .2, hy: -.04, head: -.4, jaw: .5, handL: [.26, -.30, .22], handR: [-.02, -.05, .55], fL: [0, -.4, 1], fR: [.6, 0, 1], footR: [0, 0, .36], gripL: .5, gripR: .5 },
    { t: .56, lean: .42, twist: .75, hz: .22, hy: -.05, head: -.3, jaw: .3, handL: [.28, -.36, .16], handR: [.26, -.26, .36], fL: [0, -.6, 1], fR: [1, -.4, .5], footR: [0, 0, .36], gripL: .5, gripR: .8 },
    { t: .85, lean: 0, twist: 0, hz: 0, hy: 0, head: 0, jaw: .1, handL: [.24, -.42, .16], handR: [-.24, -.42, .16], fL: [0, -1, .5], fR: [0, -1, .5], footR: [0, 0, 0], gripL: .5, gripR: .5 }]);
  author('z_stagger', zi, .8, [{ t: 0, lean: 0, twist: 0, hz: 0, head: 0, footR: [0, 0, 0], handL: [.24, -.42, .16], handR: [-.24, -.42, .16] }, { t: .12, lean: -.38, twist: .45, hz: -.12, hy: -.03, head: -.35, roll: .2, footR: [0, .05, -.12], handL: [.36, -.20, .26], handR: [-.42, -.16, .2], jaw: .3 }, { t: .34, lean: -.12, twist: .3, hz: -.2, hy: -.05, head: .3, roll: .1, footR: [0, 0, -.32], handL: [.34, -.34, .2], handR: [-.36, -.32, .1], jaw: .2 }, { t: .8, lean: 0, twist: 0, hz: 0, hy: 0, head: 0, roll: 0, footR: [0, 0, 0], handL: [.24, -.42, .16], handR: [-.24, -.42, .16], jaw: .1 }]);
  const stance = wide(si), br = n => (p, i) => A.rot(rig, p, 'chest', .012 * Math.sin(TAU * i / n));
  const RIFLE = { twist: -.35, look: .28, head: .1, roll: -.08, handR: [-.10, -.10, .28], fR: [0, 0, 1], tR: [0, 1, 0], poleR: [-.8, -.6, -.1], handL: [.02, -.10, .56], fL: [-.45, .35, 1], tL: [-.2, 1, 0], poleL: [.5, -.9, 0], gripR: 1.0, gripL: .8 };
  const PISTOL = { twist: 0, look: 0, head: .06, handR: [-.03, -.05, .52], fR: [.06, 0, 1], tR: [0, 1, 0], poleR: [-.7, -.7, 0], handL: [.045, -.10, .50], fL: [-.55, .1, 1], tL: [0, 1, .1], poleL: [.7, -.7, 0], gripR: 1.0, gripL: 1.0 };
  author('s_aim_idle', stance, 3, [{ t: 0, ...RIFLE }, { t: 1.5, ...RIFLE, handR: [-.10, -.105, .283], handL: [.02, -.106, .562] }, { t: 3, ...RIFLE }], { loop: true, fx: br(90) });
  author('s_aim_pistol', stance, 3, [{ t: 0, ...PISTOL }, { t: 1.5, ...PISTOL, handR: [-.03, -.054, .52], handL: [.045, -.104, .50] }, { t: 3, ...PISTOL }], { loop: true, fx: br(90) });
  const low1 = { ...RIFLE, head: .35, look: .15, handR: [-.14, -.24, .24], fR: [.25, .35, 1], tR: [.25, 1, -.3] };
  author('s_reload', stance, 2, [{ t: 0, ...RIFLE }, { t: .25, ...low1, handL: [.02, -.20, .42] }, { t: .6, ...low1, handL: [.20, -.52, .06], fL: [0, -1, .2], tL: [0, .2, 1] }, { t: .85, ...low1, handL: [.18, -.48, .12], fL: [0, -.8, .5], tL: [-.2, .6, 1] }, { t: 1.2, ...low1, handL: [-.02, -.30, .36], fL: [-.4, .7, .7], tL: [-.6, .5, 0] }, { t: 1.35, ...low1, handL: [-.02, -.24, .36], fL: [-.4, .7, .7], tL: [-.6, .5, 0] }, { t: 1.6, ...low1, handL: [-.06, -.16, .30], fL: [-.8, .2, .6], tL: [0, 1, 0] }, { t: 2, ...RIFLE }]);
  author('s_use', stance, 2, [{ t: 0, lean: .12, head: .4, handR: [-.10, -.30, .30], handL: [.10, -.30, .30], fR: [.6, .2, 1], fL: [-.6, .2, 1], tR: [.3, 1, 0], tL: [-.3, 1, 0], gripR: .9, gripL: .8 }, { t: .5, lean: .13, head: .42, handR: [-.04, -.26, .32], handL: [.12, -.31, .29], fR: [.8, .3, 1], fL: [-.6, .2, 1], tR: [.3, 1, 0], tL: [-.3, 1, 0], gripR: 1.1, gripL: .8 }, { t: 1, lean: .12, head: .4, handR: [-.12, -.31, .27], handL: [.09, -.29, .30], fR: [.6, .1, 1], fL: [-.7, .2, 1], tR: [.3, 1, 0], tL: [-.3, 1, 0], gripR: .8, gripL: .9 }, { t: 1.5, lean: .13, head: .43, handR: [-.05, -.29, .33], handL: [.11, -.30, .28], fR: [.8, .1, 1], fL: [-.6, .3, 1], tR: [.3, 1, 0], tL: [-.3, 1, 0], gripR: 1.1, gripL: .8 }, { t: 2, lean: .12, head: .4, handR: [-.10, -.30, .30], handL: [.10, -.30, .30], fR: [.6, .2, 1], fL: [-.6, .2, 1], tR: [.3, 1, 0], tL: [-.3, 1, 0], gripR: .9, gripL: .8 }], { loop: true });
  { const cp = C.s_sneak.poses[0], q = A.clone(cp); q.p.set(0, q.p.y, 0); author('s_crouch_idle', wide(q, .04), 3, [{ t: 0, lean: 0, handR: [-.2, -.36, .28], handL: [.18, -.38, .26], fR: [.2, -.3, 1], fL: [-.2, -.4, 1], gripR: .9 }, { t: 1.5, lean: .03, handR: [-.2, -.365, .285], handL: [.18, -.385, .265], fR: [.2, -.3, 1], fL: [-.2, -.4, 1], gripR: .9 }, { t: 3, lean: 0, handR: [-.2, -.36, .28], handL: [.18, -.38, .26], fR: [.2, -.3, 1], fL: [-.2, -.4, 1], gripR: .9 }], { loop: true }); }
  const sw = (hR, hL, fR, tR) => ({ handR: hR, handL: hL, fR, tR, fL: [-.7, 0, .7], tL: tR });
  author('s_melee', stance, .8, [ // two-handed diagonal swing, impact at 45 %
    { t: 0, twist: -.2, lean: .05, hz: 0, head: .05, look: .2, gripR: 1.3, gripL: 1.3, ...sw([-.16, -.28, .28], [-.08, -.33, .30], [.6, 0, .8], [-.1, .8, .6]), footL: [0, 0, 0] },
    { t: .2, twist: -.75, lean: -.12, hz: -.05, head: .0, look: .6, gripR: 1.3, gripL: 1.3, ...sw([-.30, .16, .02], [-.20, .12, .10], [.2, .8, .3], [-.3, .5, -.8]), footL: [0, .03, .05] },
    { t: .36, twist: .1, lean: .22, hz: .1, hy: -.04, head: .1, look: 0, gripR: 1.3, gripL: 1.3, ...sw([.0, -.12, .50], [.07, -.18, .44], [.8, .2, .5], [.0, .25, 1]), footL: [0, 0, .16] },
    { t: .5, twist: .65, lean: .3, hz: .12, hy: -.05, head: .1, look: -.4, gripR: 1.3, gripL: 1.3, ...sw([.22, -.36, .34], [.26, -.38, .24], [.9, -.2, -.1], [.8, -.5, .5]), footL: [0, 0, .16] },
    { t: .8, twist: -.2, lean: .05, hz: 0, hy: 0, head: .05, look: .2, gripR: 1.3, gripL: 1.3, ...sw([-.16, -.28, .28], [-.08, -.33, .30], [.6, 0, .8], [-.1, .8, .6]), footL: [0, 0, 0] }], { meta: { hit: .42 } });
  return bakeClips(rig, C, file);
}
