// Builds the Godot client's people from sources this repository can always fetch (node tools/fetch-assets.mjs mh cmu):
// the MakeHuman base body, its rig and morph targets (CC0) and the CMU motion capture takes the web build uses.
// The web build dresses its people in MakeHuman clothing packs from files.makehumancommunity.org; this builder
// works without them: clothing is painted onto the body and pushed out from it by the garment's thickness.
//
// Output (godot/player/assets/humans/) has the same layout as the web build's client/public/assets/humans.json,
// so the Godot client loads either one: these committed stand-ins, or the web build's own dressed people.
//
// usage: node tools/fetch-assets.mjs mh cmu && node tools/build-godot-humans.mjs [variantId ...]
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { Quaternion, Vector3 } from 'three';
import * as MH from './lib/mh.mjs';
import { loadBase, sharedSkeleton, jointsOf, childOf, BODY_DEFAULT } from './lib/human.mjs';
import { NAMES, IDX, PARENT } from './lib/skeleton.mjs';
import { loadImage, rasterTri, dilate, webp } from './lib/atlas.mjs';
import { noise3, fbm3, smooth, mix, rng } from './lib/noise3.mjs';
import { smoothNormals, vertexAO, simplify, compact, Bin } from './lib/geo.mjs';
import { LITE } from './godot-humans-variants.mjs';

const HERE = path.dirname(fileURLToPath(import.meta.url)), SRC = path.join(HERE, '..', 'assets-src'), OUT = path.join(HERE, '..', 'godot', 'player', 'assets', 'humans');
const NB = NAMES.length, NBODY = 13380, SIZE = 1024, BODY_V = 0.875; // body uvs fill the top 7/8 of the atlas, the eyes the strip below
const V3 = (a, i) => new Vector3(a[i * 3], a[i * 3 + 1], a[i * 3 + 2]);

// ---------------------------------------------------------------- body in the shared skeleton
function norm(pos) { let lo = 1e9, hi = -1e9; for (let i = 0; i < NBODY; i++) { lo = Math.min(lo, pos[i * 3 + 1]); hi = Math.max(hi, pos[i * 3 + 1]); } const s = 1.75 / (hi - lo), o = new Float64Array(pos.length); for (let i = 0; i < pos.length; i++) o[i] = (pos[i] - (i % 3 === 1 ? lo : 0)) * s; return o; }
// per-bone align and stretch that carries this body's joints onto the shared ones (as tools/lib/human.mjs does)
function warpFn(from, to) {
  const M = NAMES.map((n, b) => { const c = childOf(n); if (!c) return { q: null, s: 1, d: null }; const k = IDX[c], a = from[k].clone().sub(from[b]), t = to[k].clone().sub(to[b]); return { q: new Quaternion().setFromUnitVectors(a.clone().normalize(), t.clone().normalize()), s: t.length() / a.length(), d: a.normalize() }; });
  for (const n of ['fingertips', 'thumb', 'toes']) for (const S of 'LR') { const b = IDX[n + S], p = PARENT[b]; M[b] = { q: M[p].q, s: 1, d: null }; }
  const v = new Vector3(), r = new Vector3();
  return (p, w, o) => { r.set(0, 0, 0); for (let b = 0; b < NB; b++) { if (!w[b]) continue; const m = M[b]; v.copy(p).sub(from[b]); if (m.d) v.addScaledVector(m.d, v.dot(m.d) * (m.s - 1)); if (m.q) v.applyQuaternion(m.q); r.addScaledVector(v.add(to[b]), w[b]); } return o.copy(r); };
}
const top4 = w => { const e = []; for (let b = 0; b < NB; b++) if (w[b] > 0) e.push([w[b], b]); e.sort((a, b) => b[0] - a[0]); e.length = Math.min(4, e.length); if (!e.length) e.push([1, 0]); const s = e.reduce((q, x) => q + x[0], 0), o = e.map(x => Math.round(x[0] / s * 255)); o[0] += 255 - o.reduce((q, x) => q + x, 0); const si = [0, 0, 0, 0], sw = [0, 0, 0, 0]; e.forEach((x, i) => { si[i] = x[1]; sw[i] = o[i]; }); return [si, sw]; };

// ---------------------------------------------------------------- where on the body a point is
// a point on a chain of joints: 0 at the first joint, 1 at the second, 2 at the third ...
function chainT(J, chain, p) {
  let best = 1e9, t = 0;
  for (let k = 0; k + 1 < chain.length; k++) {
    const a = J[IDX[chain[k]]], b = J[IDX[chain[k + 1]]], ab = b.clone().sub(a), u = Math.max(0, Math.min(1, p.clone().sub(a).dot(ab) / ab.lengthSq())), d = a.clone().addScaledVector(ab, u).distanceTo(p);
    if (d < best) { best = d; t = k + u; }
  }
  return t;
}
const sum = (w, names) => names.reduce((s, n) => s + w[IDX[n]], 0);
function features(J, p, w) {
  const S = p.x > 0 ? 'L' : 'R', arm = sum(w, ['arm', 'armTwist', 'forearm', 'foreTwist', 'hand', 'fingers', 'fingertips', 'thumb'].map(n => n + S)), leg = sum(w, ['thigh', 'shin', 'foot', 'toes'].map(n => n + S));
  const head = w[IDX.head] + w[IDX.jaw] + w[IDX.neck] * .5, h = J[IDX.head];
  return { x: p.x, y: p.y, z: p.z, arm, leg, head, armT: chainT(J, ['arm' + S, 'forearm' + S, 'hand' + S, 'fingertips' + S], p), legT: chainT(J, ['thigh' + S, 'shin' + S, 'foot' + S, 'toes' + S], p), hx: p.x - h.x, hy: p.y - h.y, hz: p.z - h.z };
}
const FK = ['x', 'y', 'z', 'arm', 'leg', 'head', 'armT', 'legT', 'hx', 'hy', 'hz'];

// ---------------------------------------------------------------- garments
// each garment: covers(f) -> 0..1 (soft edge of about `soft`), thickness in metres, paint(o, f) for its texels
function garments(spec, J, eyeY) {
  const waist = J[IDX.hips].y + .07, neckY = J[IDX.neck].y, out = [];
  const edge = (d, soft) => smooth(-soft, soft, d); // d > 0 inside
  const torso = f => f.arm < .5 && f.leg < .5 && f.head < .5;
  for (const g of spec.clothes) {
    const G = { ...g, th: g.th ?? { tshirt: .006, shirt: .008, sweater: .012, jacket: .016, coat: .02, scrubs: .009, gown: .011, trousers: .01, jeans: .009, cargo: .014, shorts: .009, boots: .011, shoes: .006, vest: .03, hivis: .02, cap: .012, helmet: .028, hair: g.long ? .016 : .012, beanie: .012 }[g.k] ?? .005 };
    const sleeve = { tshirt: .52, scrubs: .48, gown: .42 }[g.k] ?? (g.short ? .52 : 1.94), hemY = waist + (g.hem ?? ({ jacket: -.16, coat: -.42, sweater: -.1, gown: -.5, vest: .02, hivis: -.05 }[g.k] ?? -.08));
    if (['tshirt', 'shirt', 'sweater', 'jacket', 'coat', 'scrubs', 'gown'].includes(g.k)) {
      const vneck = g.k === 'scrubs' || g.k === 'gown' ? .06 : g.k === 'shirt' ? .045 : .015;
      G.cov = (f, s) => { if (f.head > .5) return 0; if (f.arm >= .5) return edge(sleeve - f.armT, s * 4); const front = smooth(.0, .06, f.z), neck = neckY - .02 - vneck * front * smooth(.05, .0, Math.abs(f.x)); const top = edge(neck - f.y, s), bot = edge(f.y - hemY, s); return Math.min(top, bot); };
      G.sleeveT = sleeve; G.neck = neckY; G.hemY = hemY;
    } else if (['trousers', 'jeans', 'cargo', 'shorts', 'scrubsPants'].includes(g.k)) {
      const hemT = g.k === 'shorts' ? .72 : (g.hemT ?? 1.97);
      G.cov = (f, s) => { if (f.head > .5 || f.arm >= .5) return 0; if (f.leg >= .5) return edge(hemT - f.legT, s * 3); return edge(waist + .015 - f.y, s); };
      G.waist = waist;
    } else if (g.k === 'boots' || g.k === 'shoes') {
      const top = g.k === 'boots' ? 1.55 : 1.93;
      G.cov = (f, s) => f.leg >= .5 ? edge(f.legT - top, s * 3) : 0;
    } else if (g.k === 'vest' || g.k === 'hivis') {
      G.cov = (f, s) => { if (!torso(f)) return 0; const top = J[IDX.clavicleL].y - .025 - .05 * smooth(.08, .16, Math.abs(f.x)); return Math.min(edge(top - f.y, s), edge(f.y - hemY, s), edge(.2 - f.arm * .6 - Math.abs(f.x) * .9 + .1, s)); };
    } else if (['hair', 'cap', 'helmet', 'beanie'].includes(g.k)) {
      const lines = { hair: [-.085, .068], cap: [-.02, .078], helmet: [-.035, .062], beanie: [-.015, .074] }[g.k], bald = g.bald ?? 0;
      G.cov = (f, s) => { if (f.head < .5) return 0; const back = lines[0] + (g.long ? -.06 : 0), front = lines[1]; const hl = eyeY + mix(back, front, smooth(-.03, .09, f.hz)); let c = edge(f.hy - hl, s); const ear = smooth(.062, .072, Math.abs(f.hx)) * smooth(-.035, -.02, f.hy - eyeY) * smooth(.045, .03, f.hy - eyeY) * smooth(-.03, -.01, f.hz) * smooth(.075, .055, f.hz); c *= 1 - ear; return bald ? c * smooth(bald + .02, bald - .02, Math.hypot(f.hx, f.hz + .01) * 6) : c; };
    } else throw new Error('unknown garment ' + g.k);
    out.push(G);
  }
  return out;
}

// ---------------------------------------------------------------- painting
const lum = o => o.r * .3 + o.g * .59 + o.b * .11;
const to = (o, r, g, b, t) => { o.r = mix(o.r, r, t); o.g = mix(o.g, g, t); o.b = mix(o.b, b, t); };
const mul = (o, k) => { o.r *= k; o.g *= k; o.b *= k; };
function paintSkin(o, f, X) {
  const { spec, z, seed } = X, [r, g, b] = spec.tone, n1 = fbm3(o.x * 7, o.y * 7, o.z * 7, seed, 3), n2 = fbm3(o.x * 30, o.y * 30, o.z * 30, seed + 4, 3), n3 = fbm3(o.x * 140, o.y * 140, o.z * 140, seed + 7, 2);
  o.r = r; o.g = g; o.b = b; mul(o, .92 + n1 * .14 + n3 * .06); o.h = (n3 - .5) * .0004 + (n2 - .5) * .0004; o.rough = .5 + n2 * .14;
  // face: cheeks and lips warmer, eye sockets and brows darker
  const dE = Math.min(Math.hypot(o.x - X.eL.x, o.y - X.eL.y, o.z - X.eL.z), Math.hypot(o.x - X.eR.x, o.y - X.eR.y, o.z - X.eR.z));
  if (f.head > .5) {
    const lip = Math.exp(-Math.pow((o.y - X.mouth.y) / .009, 2) - Math.pow(o.x / .026, 2)) * smooth(.0, .02, o.z - X.mouth.z + .035); to(o, r * .78, g * .48, b * .48, lip * .55);
    const cheek = Math.exp(-Math.pow((Math.abs(o.x) - .04) / .025, 2) - Math.pow((o.y - X.eL.y + .035) / .025, 2)) * smooth(.0, .03, o.z - X.eL.z + .04); to(o, r * 1.02, g * .78, b * .74, cheek * .25);
    to(o, r * .62, g * .55, b * .55, Math.exp(-Math.pow(dE / .024, 2)) * .45);
    const brow = Math.exp(-Math.pow((o.y - X.eL.y - .022) / .006, 2)) * smooth(.04, .028, Math.abs(Math.abs(o.x) - .033)) * smooth(-.01, .01, o.z - X.eL.z + .01); to(o, X.hairC[0], X.hairC[1], X.hairC[2], Math.min(.85, brow * (.7 + n3 * .5)));
    if (spec.stubble && !z) { const st = smooth(X.mouth.y + .045, X.mouth.y + .02, o.y) * smooth(X.mouth.y - .07, X.mouth.y - .04, o.y) * smooth(-.02, .02, o.z - X.mouth.z + .07); to(o, X.hairC[0] * .9, X.hairC[1] * .9, X.hairC[2] * .9, st * spec.stubble * (.5 + n3 * .5)); }
  }
  if (z) {
    const l = Math.min(1.25, lum(o) / lum({ r, g, b })), d = (spec.dead || [.56, .60, .50]).map(x => x * .6), e = l * l * .55 + l * .45;
    o.r = mix(o.r * .55, d[0] * e, .72); o.g = mix(o.g * .62, d[1] * e, .72); o.b = mix(o.b * .62, d[2] * e, .72);
    to(o, .40, .30, .32, smooth(.50, .72, n1 * .55 + n2 * .45) * .62); to(o, .44, .46, .24, smooth(.56, .74, fbm3(o.x * 9, o.y * 9, o.z * 9, seed + 40)) * .35);
    const v = Math.abs(noise3(o.x * 30 + n1 * 5, o.y * 22 + n2 * 2, o.z * 30, seed + 60) - .5) * 2; to(o, .24, .24, .31, smooth(.075, .0, v) * .5 * smooth(.35, .55, n1 + .1));
    const sock = Math.exp(-Math.pow(dE / .021, 2)); to(o, .15, .085, .085, Math.min(.74, sock * .9));
    mul(o, .9 + n2 * .38); o.h += (n2 - .5) * .0022; o.rough = .62 + n2 * .25;
    for (const w of X.wounds) { const dd = Math.hypot(o.x - w.p.x, o.y - w.p.y, o.z - w.p.z); if (dd > w.r * 2.6) continue; const q = dd / w.r + (fbm3(o.x * 130, o.y * 130, o.z * 130, w.s, 2) - .5) * 1.3; to(o, .22, .05, .04, smooth(1.75, .95, q) * .8); to(o, .30, .035, .025, smooth(1.0, .7, q)); to(o, .07, .012, .012, smooth(.55, .15, q)); o.h -= smooth(1, .5, q) * .003; if (q < 1) o.rough = .3; }
  } else if (spec.grime) to(o, .30, .24, .19, smooth(.5, .75, n1 * .5 + n2 * .5) * .4 * spec.grime);
}
function paintCloth(o, f, G, X) {
  const { z, seed } = X, c = G.c, n1 = fbm3(o.x * 6, o.y * 6, o.z * 6, seed + 11, 3), n2 = fbm3(o.x * 26, o.y * 26, o.z * 26, seed + 19, 3), n3 = fbm3(o.x * 110, o.y * 110, o.z * 110, seed + 23, 2);
  o.r = c[0]; o.g = c[1]; o.b = c[2]; o.rough = G.rough ?? .9; o.metal = 0; o.h = 0;
  const k = G.k, P = o, tw = (a, s) => Math.sin(a * s * Math.PI * 2);
  if (k === 'jeans') { const twill = tw(P.x + P.y * .6 + P.z, 380) * .5 + .5; mul(o, .82 + twill * .14 + n3 * .1); to(o, c[0] * 1.6, c[1] * 1.6, c[2] * 1.5, smooth(.55, .8, n1 * .6 + n2 * .4) * .35); o.h += twill * .0003; }
  else if (k === 'sweater') { const rib = Math.abs(tw(Math.atan2(P.x, P.z) * .16 + P.x * 2, 60)), knit = Math.abs(tw(P.y, 220)); mul(o, .84 + rib * .1 + knit * .08); o.h += rib * .0006 + knit * .0004; }
  else if (k === 'cargo' || G.camo) { if (G.camo) { const a = (fbm3(P.x * 5, P.y * 4, P.z * 5, seed + 70, 3) - .5) * 3 + .5, b = (fbm3(P.x * 9, P.y * 7, P.z * 9, seed + 71, 3) - .5) * 3 + .5; const cs = G.camo; let q = cs[0]; if (a > .54) q = cs[1]; if (b > .58) q = cs[2]; if (a < .4 && b < .45) q = cs[3] || cs[0]; o.r = q[0]; o.g = q[1]; o.b = q[2]; } mul(o, .88 + n3 * .14); o.h += (tw(P.y, 160) * .5 + .5) * .0002; }
  else if (k === 'hair') { const strand = noise3(Math.atan2(P.x, P.z + .02) * 60, P.y * 18, 0, seed + 80); mul(o, .65 + strand * .6); o.h += strand * .0012; o.rough = .55; }
  else if (k === 'helmet') { o.rough = .7; mul(o, .9 + n2 * .2); const net = Math.min(Math.abs(((Math.atan2(P.x, P.z) * 9 + P.y * 47) % 1 + 1) % 1 - .5), Math.abs(((Math.atan2(P.x, P.z) * 9 - P.y * 47) % 1 + 1) % 1 - .5)); if (G.net) { const kk = smooth(.13, .05, net); mul(o, .72 + kk * .45); o.h += kk * .0016; } }
  else mul(o, .86 + n3 * .16);
  // construction: hems, collars, button lines, pockets, seams, belt
  const ridge = (d, w) => smooth(w, 0, Math.abs(d));
  let seam = 0;
  if (G.sleeveT && f.arm >= .5) seam = Math.max(seam, ridge(G.sleeveT - .025 - f.armT, .012));
  if (G.hemY && f.arm < .5 && f.leg < .5) seam = Math.max(seam, ridge(o.y - G.hemY - .012, .005));
  if (G.neck && f.head < .5 && f.arm < .5) seam = Math.max(seam, ridge(o.y - G.neck + .035 + .01 * smooth(0, .06, o.z), .006));
  if ((k === 'jacket' || k === 'shirt' || k === 'coat') && o.z > 0 && f.arm < .5) { const placket = ridge(o.x, .004); seam = Math.max(seam, placket); if (k !== 'jacket') { const btn = smooth(.0045, .002, Math.hypot(o.x, ((o.y * 1e3) % 85) / 1e3 - .04)); to(o, c[0] * .5, c[1] * .5, c[2] * .5, btn); o.h += btn * .0012; } else { to(o, .55, .52, .48, smooth(.0012, .0004, Math.abs(o.x)) * .7); } }
  if (G.waist && f.arm < .5 && f.leg < .5) { const belt = smooth(.022, .016, Math.abs(o.y - G.waist + .012)); to(o, .12, .09, .07, belt * (G.belt ?? .9)); o.h += belt * .0018; const buckle = smooth(.02, .015, Math.abs(o.x)) * belt * smooth(0, .04, o.z); to(o, .55, .5, .4, buckle); if (buckle > .5) { o.metal = .8; o.rough = .4; } }
  if ((k === 'jeans' || k === 'cargo' || k === 'trousers') && f.leg >= .5) {
    const ax = Math.sign(o.x), lx = Math.abs(o.x);
    seam = Math.max(seam, ridge(lx - .09 - (f.legT * .01), .004) * smooth(.0, .02, Math.abs(o.z) - .0) * 0, ridge(Math.atan2(lx - .1, o.z) - 1.57, .03) * .8);
    if (k === 'cargo') { const pk = smooth(.08, .07, Math.abs(f.legT - .45) * .25 + Math.abs(o.z) * .0) * smooth(.06, .03, Math.abs(Math.atan2(lx - .1, o.z) - 1.45) * .1) ; const box = smooth(.05, .045, Math.abs(f.legT - .55) * .45) * smooth(.62, .55, Math.abs(Math.atan2(lx - .1, o.z) - 1.5)); o.h += box * .002; seam = Math.max(seam, box * (1 - smooth(.04, .035, Math.abs(f.legT - .55) * .45)) * 2); void pk; void ax; }
  }
  if (k === 'vest' || k === 'hivis') {
    if (k === 'vest') { const strap = Math.max(smooth(.012, .008, Math.abs(((o.y * 1e3) % 55) / 1e3 - .0275)), 0); to(o, c[0] * .62, c[1] * .62, c[2] * .62, strap * .8); o.h += strap * .0015; const pouch = smooth(.04, .035, Math.abs(Math.abs(o.x) - .07)) * smooth(.05, .045, Math.abs(o.y - G.pouchY)) * smooth(0, .03, o.z); o.h += pouch * .006; seam = Math.max(seam, pouch * (1 - smooth(.035, .03, Math.abs(Math.abs(o.x) - .07)) * smooth(.045, .04, Math.abs(o.y - G.pouchY)))); }
    else { const band = smooth(.022, .018, Math.abs(o.y - (G.hemY + .1))) + smooth(.022, .018, Math.abs(o.y - (G.hemY + .24))); to(o, .78, .78, .74, Math.min(1, band)); if (band > .5) o.rough = .35; }
  }
  if (k === 'boots' || k === 'shoes') { o.rough = .62; G.dirt ??= .3; const sole = smooth(.03, .018, o.y); to(o, .07, .06, .05, sole); const lace = smooth(.006, .002, Math.abs(o.x - J0(X, f))) * smooth(0, .02, o.z) * smooth(.14, .1, o.y); o.h += lace * .001; seam = Math.max(seam, smooth(.003, 0, Math.abs(o.y - .032)) * .7); }
  if (k === 'cap') { const brim = smooth(.0, .02, o.z - X.eL.z + .015) * smooth(X.eL.y + .065, X.eL.y + .055, o.y); o.h += brim * .004; seam = Math.max(seam, ridge(o.y - X.eL.y - .06, .004) * smooth(0, .03, o.z)); }
  to(o, c[0] * .45, c[1] * .45, c[2] * .45, seam * .55); o.h += seam * .0008;
  // folds where joints bend
  const fold = f.arm >= .5 ? Math.exp(-Math.pow((f.armT - 1) / .2, 2)) : f.leg >= .5 ? Math.exp(-Math.pow((f.legT - 1) / .18, 2)) + Math.exp(-Math.pow((f.legT - .05) / .15, 2)) * .5 : 0;
  if (fold > .01) { const w = noise3(o.x * 40, o.y * 140, o.z * 40, seed + 31); o.h += (w - .5) * .004 * fold; mul(o, 1 - (.5 - w) * .25 * fold); }
  // dirt from the ground up, worn knees and elbows
  const g = z ? Math.min(G.dirt ?? .85, .85) : Math.min(X.spec.grime ?? .35, G.dirt ?? 1), low = smooth(.55, .05, o.y), knee = f.leg >= .5 ? Math.exp(-Math.pow((f.legT - 1) / .08, 2)) * smooth(0, .05, o.z) : 0, l = lum(o);
  to(o, l, l, l, .25 * g); const d = smooth(.40, .72, n1 * .5 + n2 * .35 + n3 * .15 + low * .22 + knee * .15); to(o, .27, .215, .155, d * .7 * g); o.rough = Math.min(.97, o.rough + d * .08);
  o.h += (n3 - .5) * .0006 + (n2 - .5) * .0018;
  if (k === 'boots' || k === 'shoes') mul(o, .5); // leather reads dark under daylight
}
const J0 = () => 0;

// ---------------------------------------------------------------- one person
export async function buildLite(B, shared, spec, clips) {
  const R = rng(spec.seed || 1), z = spec.kind === 'zombie', seed = (spec.seed || 1) * 13;
  const body = norm(MH.shapeBody(B.base, B.data, { ...BODY_DEFAULT, ...spec.shape, sex: spec.sex === 'f' ? 'female' : 'male' }));
  const from = jointsOf(B, body), warp = warpFn(from, shared), J = shared;
  const faces = B.base.faces.filter(f => f.g === 'body'), tris = [], tuv = [];
  for (const f of faces) for (let k = 1; k + 1 < f.v.length; k++) { tris.push(f.v[0], f.v[k], f.v[k + 1]); tuv.push(f.t[0], f.t[k], f.t[k + 1]); }
  const nv = body.length / 3, used = new Uint8Array(nv); tris.forEach(i => { used[i] = 1; });
  const P = new Float64Array(nv * 3), tmp = new Vector3(), out = new Vector3();
  for (let i = 0; i < nv; i++) if (used[i]) { tmp.set(body[i * 3], body[i * 3 + 1], body[i * 3 + 2]); warp(tmp, B.weights.subarray(i * NB, i * NB + NB), out); P[i * 3] = out.x; P[i * 3 + 1] = out.y; P[i * 3 + 2] = out.z; }
  let N = smoothNormals(P, tris);
  // eyes: the MakeHuman low-poly eye proxy, fitted to this body and carried along with it
  const ec = MH.readMhclo(path.join(B.data, 'eyes', 'low-poly', 'low-poly.mhclo')), eo = MH.readObj(path.join(B.data, 'eyes', 'low-poly', 'low-poly.obj')), epos = MH.fitMhclo(ec, body), env = epos.length / 3, EW = new Float32Array(env * NB);
  ec.refs.forEach((r, k) => { let s = 0; r.i.forEach((i, q) => { const w = Math.max(0, r.w[q]); for (let b = 0; b < NB; b++) EW[k * NB + b] += w * B.weights[i * NB + b]; s += w; }); if (s) for (let b = 0; b < NB; b++) EW[k * NB + b] /= s; });
  const EP = new Float64Array(env * 3); for (let i = 0; i < env; i++) { tmp.set(epos[i * 3], epos[i * 3 + 1], epos[i * 3 + 2]); warp(tmp, EW.subarray(i * NB, i * NB + NB), out); EP[i * 3] = out.x; EP[i * 3 + 1] = out.y; EP[i * 3 + 2] = out.z; }
  const etris = [], etuv = []; for (const f of eo.faces) for (let k = 1; k + 1 < f.v.length; k++) { etris.push(f.v[0], f.v[k], f.v[k + 1]); etuv.push(f.t[0], f.t[k], f.t[k + 1]); }
  const eL = new Vector3(), eR = new Vector3(); let nl = 0, nr = 0; for (let i = 0; i < env; i++) { const v = V3(EP, i); if (v.x > 0) { eL.add(v); nl++; } else { eR.add(v); nr++; } } eL.divideScalar(nl); eR.divideScalar(nr);
  const mouth = new Vector3(0, eL.y - .072, 0); { let mz = -9; for (let i = 0; i < NBODY; i++) if (used[i] && Math.abs(P[i * 3]) < .01 && Math.abs(P[i * 3 + 1] - mouth.y) < .01) mz = Math.max(mz, P[i * 3 + 2]); mouth.z = mz; }
  // features and garments per vertex, then push clothing out by its thickness
  const G = garments(spec, J, (eL.y + eR.y) / 2 - J[IDX.head].y), F = [], pushOut = new Float64Array(nv);
  for (const g of G) if (g.k === 'vest') g.pouchY = J[IDX.hips].y + .18;
  const tearsAt = []; if (z) for (let i = 0; i < (spec.tears ?? 8); i++) { const v = tris[Math.floor(R() * tris.length)]; tearsAt.push({ p: V3(P, v), r: .025 + R() * .05, s: R() * 1e3 | 0 }); }
  const tear = p => { let t = 0; for (const w of tearsAt) { const d = p.distanceTo(w.p) / w.r; if (d < 1.5) t = Math.max(t, smooth(1.1, .9, d + (fbm3(p.x * 75, p.y * 28, p.z * 75, w.s, 3) - .5) * 1.4)); } return t; };
  for (let i = 0; i < nv; i++) {
    if (!used[i]) { F.push(null); continue; } const p = V3(P, i), f = features(J, p, B.weights.subarray(i * NB, i * NB + NB)); F.push(f);
    let th = 0; for (const g of G) th = Math.max(th, g.cov(f, .012) * g.th); if (z) th *= 1 - tear(p) * .85; pushOut[i] = th;
  }
  // smooth the push a little so hems are a fold, not a crack
  for (let it = 0; it < 2; it++) { const s = new Float64Array(nv), c = new Float64Array(nv); for (let t = 0; t < tris.length; t += 3) for (let a = 0; a < 3; a++) for (let b = 0; b < 3; b++) { s[tris[t + a]] += pushOut[tris[t + b]]; c[tris[t + a]]++; } for (let i = 0; i < nv; i++) if (c[i]) pushOut[i] = mix(pushOut[i], s[i] / c[i], .35); }
  for (let i = 0; i < nv; i++) if (used[i]) for (let a = 0; a < 3; a++) P[i * 3 + a] += N[i * 3 + a] * pushOut[i];
  // in shoes the toes are one shape: every foot vertex goes out to at least an elliptic shoe around the foot's centre line
  if (G.some(g => g.k === 'boots' || g.k === 'shoes')) {
    for (const S of 'LR') {
      const ank = J[IDX['foot' + S]], toe = J[IDX['toes' + S]], dir = new Vector3(toe.x - ank.x, 0, toe.z - ank.z).normalize(), side = new Vector3(dir.z, 0, -dir.x);
      const heel = new Vector3(ank.x, 0, ank.z).addScaledVector(dir, -.075), len = new Vector3(toe.x, 0, toe.z).distanceTo(heel) + .085;
      for (let i = 0; i < nv; i++) {
        if (!used[i]) continue; const fw = Math.min(1, (B.weights[i * NB + IDX['foot' + S]] + B.weights[i * NB + IDX['toes' + S]]) * 1.4 - .2); if (fw <= 0) continue;
        const p = V3(P, i), rel = new Vector3(p.x - heel.x, 0, p.z - heel.z), t = Math.max(0, Math.min(1, rel.dot(dir) / len));
        const cx = rel.dot(side), cy = p.y - .045 + t * .012, wHalf = .046 * (1 - Math.pow(Math.max(0, t - .72) / .28, 2) * .55) * (.92 + .08 * Math.sin(t * Math.PI)), hHalf = .05 * (1 - t * .38);
        const r = Math.hypot(cx, cy), ang = Math.atan2(cy, cx), re = 1 / Math.sqrt(Math.pow(Math.cos(ang) / wHalf, 2) + Math.pow(Math.sin(ang) / hHalf, 2));
        if (r < re && r > 1e-5) { const k = mix(1, re / r, fw); const nx = cx * k, ny = cy * k; P[i * 3] = heel.x + dir.x * rel.dot(dir) + side.x * nx; P[i * 3 + 2] = heel.z + dir.z * rel.dot(dir) + side.z * nx; P[i * 3 + 1] = Math.max(.0, ny + .045 - t * .012); }
      }
    }
  }
  N = smoothNormals(P, tris);
  const ao = vertexAO(P, N, tris, { dirs: 48, res: 256 });
  // ---- paint the atlas
  const S2 = SIZE * SIZE, col = new Float32Array(S2 * 3), hgt = new Float32Array(S2), rgh = new Float32Array(S2), met = new Float32Array(S2), aoB = new Float32Array(S2), mask = new Uint8Array(S2), scl = new Float32Array(S2);
  const hairG = G.find(g => g.k === 'hair'), hairC = hairG ? hairG.c : [.12, .1, .08];
  const wounds = []; if (z) for (let i = 0; i < 9; i++) { const v = tris[Math.floor(R() * tris.length)], p = V3(P, v); if (p.distanceTo(mouth) < .035 || p.distanceTo(eL) < .035 || p.distanceTo(eR) < .035) continue; wounds.push({ p, r: .008 + R() * .022, s: i * 31 }); }
  const X = { spec, z, seed, eL, eR, mouth, hairC, wounds }, o = {}, uvOf = (u, v) => [u * SIZE, (1 - v) * BODY_V * SIZE];
  const blood = (p, f) => { if (!z) return 0; const run = fbm3(p.x * 55, p.y * 9, p.z * 55, seed + 21, 3), up = p.y - mouth.y, front = smooth(-.02, .06, p.z - (mouth.z - .11)), rx = p.x / .052, bib = Math.exp(-rx * rx) * front * (up > 0 ? smooth(.022, 0, up) : smooth(-(spec.bib ?? .32), -.01, up)); let b = smooth(.38, .62, bib * .75 + run * .42 + (spec.gore ?? .5) * .12 - .1) * smooth(.06, .25, bib); const pt = fbm3(p.x * 4.6, p.y * 3.4, p.z * 4.6, seed + 91, 2) * .66 + run * .22, gt = .74 - (spec.gore ?? .5) * .12; if (f.head < .5) b = Math.max(b, smooth(gt, gt + .05, pt) * .9); for (const S of 'LR') { const h = J[IDX['fingers' + S]], d = p.distanceTo(h); b = Math.max(b, smooth(.26, .12, d) * smooth(.45, .6, run)); } return b; };
  for (let t = 0; t < tris.length; t += 3) {
    const [a, b, c] = [0, 1, 2].map(k => tris[t + k]), [ua, ub, uc] = [0, 1, 2].map(k => uvOf(B.base.uv[tuv[t + k] * 2], B.base.uv[tuv[t + k] * 2 + 1]));
    const A3 = V3(P, a), B3 = V3(P, b), C3 = V3(P, c), area3 = B3.clone().sub(A3).cross(C3.clone().sub(A3)).length() / 2, areaP = Math.abs((ub[0] - ua[0]) * (uc[1] - ua[1]) - (ub[1] - ua[1]) * (uc[0] - ua[0])) / 2, mpt = Math.sqrt(area3 / Math.max(1e-9, areaP));
    rasterTri(SIZE, ua[0], ua[1], ub[0], ub[1], uc[0], uc[1], (i, wa, wb, wc) => {
      const inside = wa >= -1e-4 && wb >= -1e-4 && wc >= -1e-4; if (mask[i] === 1 || (mask[i] && !inside)) return; mask[i] = inside ? 1 : 3;
      o.x = P[a * 3] * wa + P[b * 3] * wb + P[c * 3] * wc; o.y = P[a * 3 + 1] * wa + P[b * 3 + 1] * wb + P[c * 3 + 1] * wc; o.z = P[a * 3 + 2] * wa + P[b * 3 + 2] * wb + P[c * 3 + 2] * wc;
      const f = {}; for (const k of FK) f[k] = F[a][k] * wa + F[b][k] * wb + F[c][k] * wc; o.metal = 0;
      const p = new Vector3(o.x, o.y, o.z); let top = null; for (const g of G) if (g.cov(f, .0015) > .5) top = g; // later garments lie over earlier ones
      if (top && z && tear(p) > .5) { paintSkin(o, f, X); const rim = smooth(.5, .65, tear(p)); mul(o, 1 - rim * .5); o.h -= .003; }
      else if (top) paintCloth(o, f, top, X); else paintSkin(o, f, X);
      const bl = blood(p, f); if (bl > 0) { const fresh = spec.fresh ?? .45, w = smooth(.35, .6, fbm3(o.x * 26, o.y * 26, o.z * 26, seed + 9, 3)); to(o, mix(.13, .27, fresh * w), .024, .019, Math.min(.94, bl * 1.05)); o.rough = mix(o.rough, mix(.7, .32, fresh * w), bl); }
      col[i * 3] = o.r; col[i * 3 + 1] = o.g; col[i * 3 + 2] = o.b; hgt[i] = o.h; rgh[i] = o.rough; met[i] = o.metal; aoB[i] = ao[a] * wa + ao[b] * wb + ao[c] * wc; scl[i] = mpt;
    });
  }
  // eyes in the strip below the body
  const eyeImg = await loadImage(path.join(B.data, 'eyes', 'materials', 'brown_eye.png'), 512), s4 = [0, 0, 0, 0], ER = Math.round(SIZE * (1 - BODY_V));
  for (let y = 0; y < ER; y++) for (let x = 0; x < ER; x++) {
    const i = (Math.round(SIZE * BODY_V) + y) * SIZE + x; eyeImg.sample(x / ER, y / ER, s4); o.r = s4[0] / 255; o.g = s4[1] / 255; o.b = s4[2] / 255; const L = lum(o);
    if (spec.eye) { const iris = smooth(.3, .12, L) * smooth(.05, .1, L); to(o, spec.eye[0] * L * 2.2, spec.eye[1] * L * 2.2, spec.eye[2] * L * 2.2, iris * .8); }
    if (z) { to(o, L, L, L, .7); o.r *= 1; o.g *= .95; o.b *= .8; const iris = smooth(.35, .12, L); to(o, .70, .73, .66, iris * .62); }
    col[i * 3] = o.r; col[i * 3 + 1] = o.g; col[i * 3 + 2] = o.b; hgt[i] = 0; rgh[i] = z ? .22 : .08; met[i] = 0; aoB[i] = 1; scl[i] = .0005; mask[i] = 1;
  }
  dilate(SIZE, mask, [[col, 3], [hgt, 1], [rgh, 1], [met, 1], [aoB, 1], [scl, 1]], 10);
  const B8 = v => Math.max(0, Math.min(255, Math.round(v * 255))), map8 = Buffer.alloc(S2 * 4), n8 = Buffer.alloc(S2 * 3), arm8 = Buffer.alloc(S2 * 3), srgb = v => Math.pow(Math.max(0, v), 1 / 2.2);
  for (let i = 0; i < S2; i++) {
    const m = mask[i]; for (let c = 0; c < 3; c++) map8[i * 4 + c] = m ? B8(srgb(col[i * 3 + c])) : 60; map8[i * 4 + 3] = 255;
    let x = 0, y = 0; if (m) { const l = i % SIZE ? hgt[i - 1] : hgt[i], r = hgt[i + 1] ?? hgt[i], u = hgt[i - SIZE] ?? hgt[i], d = hgt[i + SIZE] ?? hgt[i], k = .5 / (scl[i] || 1); x = -(r - l) * k; y = -(d - u) * k; const e = Math.hypot(x, y); if (e > .85) { x *= .85 / e; y *= .85 / e; } }
    n8[i * 3] = B8(x * .5 + .5); n8[i * 3 + 1] = B8(y * .5 + .5); n8[i * 3 + 2] = B8(Math.sqrt(Math.max(0, 1 - x * x - y * y)) * .5 + .5);
    arm8[i * 3] = m ? B8(.35 + .65 * aoB[i]) : 255; arm8[i * 3 + 1] = m ? B8(rgh[i]) : 200; arm8[i * 3 + 2] = m ? B8(met[i]) : 0;
  }
  // ---- vertices: unique (position, uv) pairs, body then eyes
  const pos = [], nrm = [], uv = [], si = [], sw = [], key = new Map(), idx = [], put = (src, nrmS, W, v, u, v2, k) => { let j = key.get(k); if (j === undefined) { key.set(k, j = pos.length / 3); pos.push(src[v * 3], src[v * 3 + 1], src[v * 3 + 2]); nrm.push(nrmS[v * 3], nrmS[v * 3 + 1], nrmS[v * 3 + 2]); uv.push(u, v2); const [a, b] = top4(W.subarray(v * NB, v * NB + NB)); si.push(...a); sw.push(...b); } idx.push(j); };
  for (let t = 0; t < tris.length; t++) { const v = tris[t], ti = tuv[t]; put(P, N, B.weights, v, B.base.uv[ti * 2], (1 - B.base.uv[ti * 2 + 1]) * BODY_V, v * 65536 + ti); }
  const bodyTris = idx.length / 3, EN = smoothNormals(EP, etris);
  for (let t = 0; t < etris.length; t++) { const v = etris[t], ti = etuv[t]; put(EP, EN, EW, v, eo.uv[ti * 2] * (1 - BODY_V), BODY_V + (1 - eo.uv[ti * 2 + 1]) * (1 - BODY_V), -1 - (v * 65536 + ti)); }
  const Gm = { pos: Float32Array.from(pos), nrm: Float32Array.from(nrm), uv: Float32Array.from(uv), si: Uint8Array.from(si), sw: Uint8Array.from(sw) };
  const body0 = idx.slice(0, bodyTris * 3), eyes = idx.slice(bodyTris * 3);
  const lod = (t, withEyes) => { const r = Array.from(simplify({ ...Gm, index: Uint32Array.from(body0) }, t, { err: 1, nw: .5, uw: 1 })); return withEyes ? r.concat(eyes) : r; };
  const bin = new Bin(), lods = [lod(14000, true), lod(3000, true), lod(900, false), lod(260, false)].map(ix => bin.geo(compact(Gm, Uint32Array.from(ix))));
  const id = spec.id, file = n => `humans/${id}${n}`;
  fs.writeFileSync(path.join(OUT, '..', file('.bin')), bin.bytes());
  await webp(map8, SIZE, SIZE, 4, path.join(OUT, '..', file('_map.webp')), { q: 86 });
  await webp(n8, SIZE, SIZE, 3, path.join(OUT, '..', file('_nrm.webp')), { q: 86 });
  await webp(arm8, SIZE, SIZE, 3, path.join(OUT, '..', file('_arm.webp')), { q: 80, size: SIZE / 2 });
  void clips;
  return { id, sex: spec.sex, kind: spec.kind, tags: spec.tags || [], height: spec.height || (spec.sex === 'f' ? 1.66 : 1.78), bin: file('.bin'), lods, map: file('_map.webp'), normal: file('_nrm.webp'), arm: file('_arm.webp'), tris: lods.map(l => l.ni / 3), texPerM: 0 };
}

// ---------------------------------------------------------------- clips the web build doesn't have yet
// z_lunge: the server's lunge (flag 8, a half-second throw at a player within about 2.6 m): load back, throw the chest and
// both arms forward with the jaw wide open, catch the step, settle. Authored on the zombie idle's standing pose.
async function godotClips(B, J) {
  const A = await import('./lib/anim.mjs'), { ground } = await import('./lib/clips.mjs'), { samplePts } = await import('./lib/clipset.mjs');
  const rig = A.makeRig(J), pts = samplePts(B, J), v = (x, y, z) => new Vector3(x, y, z), take = A.take(rig, SRC, '77_02'), base = A.clone(take[Math.min(take.length - 1, 108)]); base.p.x = base.p.z = 0;
  base.q[0] = A.turn([base], -A.yawOf(base))[0].q[0];
  const slouch = (p, k) => { A.rot(rig, p, 'spine1', .2 * k); A.rot(rig, p, 'chest', .16 * k); A.rot(rig, p, 'neck', .1 * k); A.rot(rig, p, 'head', -.22 * k); return p; };
  const F = A.fk(rig, base), keys = [
    { t: 0, lean: .2, hz: 0, hy: 0, head: 0, jaw: .15, handL: [.24, -.42, .16], handR: [-.24, -.42, .16], footL: [0, 0, 0], footR: [0, 0, 0] },
    { t: .14, lean: -.05, hz: -.08, hy: -.1, head: -.35, jaw: .45, handL: [.34, -.02, .1], handR: [-.34, .0, .08], footL: [0, 0, 0], footR: [0, 0, -.05] },
    { t: .3, lean: .75, hz: .42, hy: -.12, head: -.6, jaw: .75, handL: [.16, .02, .66], handR: [-.16, .05, .68], footL: [0, .1, .5], footR: [0, 0, 0] },
    { t: .42, lean: .7, hz: .5, hy: -.16, head: -.45, jaw: .55, handL: [.14, -.14, .58], handR: [-.14, -.12, .6], footL: [0, 0, .55], footR: [0, 0, 0] },
    { t: .55, lean: .35, hz: .5, hy: -.06, head: -.15, jaw: .25, handL: [.24, -.36, .3], handR: [-.24, -.36, .3], footL: [0, 0, .55], footR: [0, 0, .15] }];
  const K = A.keyed(keys), n = Math.round(.55 * 30), poses = [];
  for (let i = 0; i < n; i++) {
    const k = K(i / (n - 1) * .55), p = A.clone(base); p.p.add(v(0, k.hy || 0, k.hz || 0)); slouch(p, .9);
    A.rot(rig, p, 'spine', k.lean * .4); A.rot(rig, p, 'spine1', k.lean * .35); A.rot(rig, p, 'chest', k.lean * .25); A.rot(rig, p, 'neck', k.head * .4); A.rot(rig, p, 'head', k.head * .6); A.rot(rig, p, 'jaw', k.jaw);
    for (const S of 'LR') A.legIK(rig, p, S, F.P[IDX['foot' + S]].clone().add(v(...k['foot' + S])));
    const G = A.fk(rig, p), mid = G.P[IDX.armL].clone().add(G.P[IDX.armR]).multiplyScalar(.5);
    for (const S of 'LR') { const sx = S === 'L' ? 1 : -1; A.armIK(rig, p, S, mid.clone().add(v(...k['hand' + S])), v(sx * .6, -.8, -.2), A.handRot(rig, S, v(-sx * .1, .25, 1).normalize(), v(-sx * .7, .7, 0).normalize()), 1); A.curl(rig, p, S, .6, .55); }
    poses.push(p);
  }
  const clips = { z_lunge: ground(rig, { poses, loop: false, speed: 0, meta: { snarl: .12, reach: 2.6 } }, pts, { pct: .5 }) };
  return { clips, rows: Object.values(clips).flatMap(c => c.poses), bake: (q, out, o) => A.bake(rig, q, out, o) };
}

// ---------------------------------------------------------------- main
if (process.argv[1] && fileURLToPath(import.meta.url) === path.resolve(process.argv[1])) {
  const t0 = Date.now(), only = process.argv.slice(2), man = path.join(OUT, '..', 'humans.json');
  fs.mkdirSync(OUT, { recursive: true });
  const B = loadBase(SRC), Jsh = sharedSkeleton(B), old = fs.existsSync(man) ? JSON.parse(fs.readFileSync(man, 'utf8')) : { variants: [] };
  const { buildClipset, grips } = await import('./lib/clipset.mjs');
  let anim = null; if (!only.length || only.includes('anim')) {
    let bytes = null; anim = await buildClipset(B, Jsh, SRC, b => { bytes = b; return 'humans/anim.bin'; });
    const extra = await godotClips(B, Jsh), w = anim.w * 4, add = new Float32Array((anim.h + extra.rows.length) * w); add.set(new Float32Array(bytes.buffer, bytes.byteOffset, bytes.length / 4));
    let row = anim.h; for (const [name, c] of Object.entries(extra.clips)) { anim.table[name] = { row, frames: c.poses.length, fps: 30, speed: 0, loop: false, ...(c.meta || {}) }; for (const q of c.poses) extra.bake(q, add, w * row++); }
    anim.h = row; fs.writeFileSync(path.join(OUT, 'anim.bin'), Buffer.from(add.buffer));
  }
  const done = new Map(old.variants.map(v => [v.id, v]));
  for (const spec of LITE) { if (only.length && !only.includes(spec.id)) continue; const v = await buildLite(B, Jsh, spec); done.set(v.id, v); console.log(`  ${v.id}: tris ${v.tris.join('/')}`); }
  const h = v => v.toArray().map(x => +x.toFixed(5));
  const skeleton = { height: 1.75, bones: NAMES.map((name, i) => ({ name, parent: PARENT[i], rest: h(PARENT[i] < 0 ? Jsh[i] : Jsh[i].clone().sub(Jsh[PARENT[i]])), pos: h(Jsh[i]) })) };
  const m = { source: 'tools/build-godot-humans.mjs (MakeHuman base mesh CC0, CMU motion capture)', skeleton, ...(anim ? { clips: anim.table, boneTex: { file: anim.file, w: anim.w, h: anim.h } } : { clips: old.clips, boneTex: old.boneTex }), ...grips(Jsh), head: { bone: IDX.head, eye: h(Jsh[IDX.head].clone().add({ x: 0, y: .09, z: .1 })) }, variants: LITE.map(s => done.get(s.id)).filter(Boolean) };
  fs.writeFileSync(man, JSON.stringify(m, null, 1));
  console.log(`godot humans: ${m.variants.length} variants, ${Object.keys(m.clips || {}).length} clips in ${((Date.now() - t0) / 1000).toFixed(1)}s`);
}
