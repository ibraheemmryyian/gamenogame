// The voices of the wild, computed from oscillators and noise like every other sound in the game: animals, birds,
// insects, and the small noises of a place. Our own work, free to use (CC0). tools/unreal-export-audio.mjs writes them
// beside the rest. A name here is a cry in shared/wildlife.js or a voice in Wildlife/Rules/Z1WildAir.cpp.
import { SR, rngOf } from '../../client/src/audio/synth.js';

const TAU = Math.PI * 2, clamp = (v, a, b) => Math.max(a, Math.min(b, v)), mk = s => new Float32Array(Math.ceil(s * SR));
const add = (o, b, at = 0, g = 1) => { const k = Math.floor(at * SR); for (let i = 0; i < b.length && i + k < o.length; i++) if (i + k >= 0) o[i + k] += b[i] * g; return o; };
/** one-pole pair band-pass whose centre may move: f and q are numbers or functions of 0..1 */
function band(b, f, q = 2, kind = 'bp') {
  const o = new Float32Array(b.length); let l = 0, h = 0; const F = typeof f === 'function' ? f : () => f;
  let g = 0; const k = 1 / q; for (let i = 0; i < b.length; i++) { if (i % 16 === 0) g = Math.tan(Math.PI * clamp(F(i / b.length), 20, SR * .45) / SR); const v = (b[i] - (k + g) * h - l) / (1 + g * (k + g)); const bp = h + g * v; h = bp + g * v; const lp = l + g * bp; l = lp + g * bp; o[i] = kind === 'bp' ? bp * k : kind === 'lp' ? lp : v; }
  return o;
}
const white = (s, r) => { const b = mk(s); for (let i = 0; i < b.length; i++) b[i] = r() * 2 - 1; return b; };
const shape = (b, f) => { for (let i = 0; i < b.length; i++) b[i] *= f(i / b.length, i / SR); return b; };
/** a tone whose pitch is f(0..1) with overtones and a little unsteadiness */
function tone(s, f, r, { over = [1], shake = 0, rough = 0 } = {}) {
  const b = mk(s); let p = 0, j = 0, jt = 0; for (let i = 0; i < b.length; i++) { const t = i / b.length; if (i % 90 === 0) jt = r() * 2 - 1; j += (jt - j) * .02; p += TAU * f(t) * (1 + shake * j) / SR; let v = 0; for (let k = 0; k < over.length; k++) v += over[k] * Math.sin(p * (k + 1)); b[i] = v * (1 - rough * (.5 + .5 * Math.sin(p * .5)) * (.6 + .4 * r())); }
  return b;
}
/** a throat: a buzzing source through resonances. f0 in Hz over 0..1, formants [hz, q, gain] */
function throat(s, f0, formants, r, { breath = .25, rough = .2, grit = 2 } = {}) {
  const src = mk(s); let p = 0, a = 1, d = 1; for (let i = 0; i < src.length; i++) { p += f0(i / src.length) * d / SR; if (p >= 1) { p -= 1; a = 1 - rough * r(); d = 1 + rough * .16 * (r() - .5); } src[i] = ((p < .5 ? Math.sin(TAU * p) ** 2 : 0) - .25) * a * 1.6 + (r() * 2 - 1) * breath * (.3 + (p < .5 ? .7 : 0)); }
  const o = mk(s); for (const [f, q, g] of formants) add(o, band(src, f, q), 0, g); for (let i = 0; i < o.length; i++) o[i] = Math.tanh(o[i] * grit); return o;
}
const swell = (up, down) => t => Math.min(1, t / up) * Math.min(1, (1 - t) / down);
const hit = (s, f, q, r, d) => shape(band(white(s, r), f, q), (t, x) => Math.exp(-x / d));
/** no DC, no clicks, peak at `to` */
function done(b, to = .85) {
  let m = 0; for (const v of b) m += v; m /= b.length; const n = Math.min(b.length >> 1, SR * .004 | 0), e = Math.min(b.length >> 1, SR * .02 | 0); let p = 0; for (let i = 0; i < b.length; i++) { b[i] = (b[i] - m) * Math.min(1, i / n, (b.length - 1 - i) / e); p = Math.max(p, Math.abs(b[i])); }
  if (p > 0) for (let i = 0; i < b.length; i++) b[i] *= to / p; return b;
}
const many = (n, make) => Array.from({ length: n }, (_, k) => r => make(r, k));
/** a flock's worth of wing beats: soft claps, thick at first and thinning */
const wings = (s, r, n, f) => { const o = mk(s); for (let k = 0; k < n; k++) { let at = r() * .35; const step = .075 + r() * .05, F = f * (.7 + .6 * r()), g = .3 + .7 * r(); for (; at < s - .1; at += step * (.92 + .16 * r())) add(o, hit(.06, F, .8, r, .012), at, g * Math.exp(-at / (s * .38))); } return o; };
const bark = (r, f, s, size = 1) => shape(throat(s, t => f * (1 + .55 * Math.sin(Math.PI * Math.min(1, t * 1.5))), [[620 * size, 3, 1.3], [1250 * size, 4, 1], [2500 * size, 4, .45]], r, { breath: .7, rough: .45, grit: 3.2 }), t => Math.min(1, t * 22) * (1 - t) ** 1.3);
const caw = (r, f, s) => shape(throat(s, t => f * (1.05 - .22 * t + .06 * Math.sin(t * 9)), [[1250, 4, 1.2], [1750, 5, 1], [3100, 5, .6]], r, { breath: .55, rough: .7, grit: 3.5 }), t => Math.min(1, t * 12) * (1 - t ** 4) * (.75 + .25 * Math.sin(t * 5)));

export const WILD = {
  // --- what the server says (CRY in shared/wildlife.js)
  birds_up: many(3, (r, k) => { const s = 2.2, o = wings(s, r, 16, 900 + 300 * k); for (let i = 0; i < 9; i++) add(o, shape(tone(.09 + r() * .06, t => 2600 + 900 * Math.sin(t * 5 + k), r, { over: [1, .3], shake: .05 }), swell(.2, .4)), r() * .9, .10); return done(o, .8); }),
  crow_call: many(4, (r, k) => { const n = 2 + k % 3, o = mk(.42 * n + .4), f = 410 + 90 * r(); for (let i = 0; i < n; i++) add(o, caw(r, f * (1 - .03 * i), .24 + .08 * r()), i * (.36 + .05 * r()), 1 - .1 * i); return done(o, .75); }),
  deer_alarm: many(3, r => { const o = mk(.75); add(o, shape(band(white(.55, r), t => 2600 - 900 * t, 1.1), t => Math.min(1, t * 30) * (1 - t) ** 1.6), 0, 1.1); add(o, shape(tone(.34, t => 1050 + 260 * Math.sin(t * 3), r, { over: [1, .5, .3], shake: .12, rough: .4 }), swell(.05, .7)), .01, .35); return done(o, .8); }),
  boar_grunt: many(4, r => { const n = 1 + (r() * 3 | 0), o = mk(.32 * n + .3); for (let i = 0; i < n; i++) add(o, shape(throat(.2 + .1 * r(), t => 62 + 22 * Math.sin(t * 3), [[260, 3, 1.6], [620, 3, .9], [1300, 4, .3]], r, { breath: .7, rough: .8, grit: 2.6 }), swell(.15, .5)), i * .28, .7 + .3 * r()); return done(o, .75); }),
  boar_charge: many(2, r => { const o = mk(1.3); add(o, shape(throat(1.0, t => 190 + 420 * Math.sin(Math.min(1, t * 1.6) * 1.9) + 40 * Math.sin(t * 60), [[800, 3, 1.1], [1700, 3, 1.1], [3000, 4, .7]], r, { breath: .8, rough: .6, grit: 4 }), swell(.05, .4)), 0, 1); for (let i = 0; i < 5; i++) add(o, hit(.12, 110, 1.2, r, .03), i * .17 + .1, 1.2); return done(o, .85); }),
  dog_bark: many(4, (r, k) => { const n = 1 + k % 3, f = 230 + 110 * r(), o = mk(.34 * n + .25), z = .85 + .25 * r(); for (let i = 0; i < n; i++) add(o, bark(r, f * (1 + .06 * (r() - .5)), .16 + .05 * r(), z), i * (.27 + .06 * r()), .8 + .2 * r()); return done(o, .85); }),
  dog_growl: many(3, r => done(shape(throat(1.5 + .5 * r(), t => 58 + 16 * Math.sin(t * 7) + 14 * t, [[330, 3, 1.5], [700, 3, 1], [1900, 3, .2]], r, { breath: .16, rough: .75, grit: 2.6 }), t => Math.min(1, t * 5) * Math.min(1, (1 - t) * 5) * (.75 + .25 * Math.sin(t * 37))), .7)),
  dog_howl: many(3, r => { const f = 300 + 90 * r(), s = 2.6 + r(); return done(shape(tone(s, t => f * (.62 + .52 * Math.sin(Math.min(1, t * 3.2) * 1.571) - .2 * Math.max(0, t - .7) / .3) * (1 + .006 * Math.sin(t * s * 34)), r, { over: [1, .42, .22, .07], shake: .012 }), swell(.14, .28)), .7); }),
  dog_yelp: many(3, r => { const o = mk(.8); for (let i = 0; i < 2 + (r() * 2 | 0); i++) add(o, shape(tone(.15, t => 1150 - 480 * t + 200 * Math.sin(t * 3), r, { over: [1, .55, .35, .2], shake: .05, rough: .2 }), swell(.08, .6)), i * .2, 1 - i * .2); return done(o, .8); }),
  fox_call: many(3, r => { const s = .75 + .3 * r(), f = 650 + 160 * r(); return done(shape(throat(s, t => f * (.75 + .55 * Math.sin(Math.min(1, t * 1.3) * 2.6)), [[1100, 3, 1.1], [2100, 4, 1], [3600, 4, .6]], r, { breath: .9, rough: .75, grit: 4 }), swell(.07, .35)), .75); }),
  animal_die: many(3, r => { const o = mk(1.3), f = 420 + 160 * r(); add(o, shape(throat(.7, t => f * (1.25 - .75 * t), [[700, 3, 1.2], [1500, 4, .8], [2600, 4, .35]], r, { breath: .5, rough: .55, grit: 2.4 }), swell(.05, .6)), 0, .8); add(o, hit(.3, 90, .9, r, .06), .62, 1.7); add(o, shape(band(white(.45, r), 900, .8), t => (1 - t) ** 2), .66, .3); return done(o, .8); }),
  feeding: many(4, r => { const o = mk(1.9); for (let i = 0; i < 7; i++) { const at = r() * 1.5; add(o, shape(band(white(.16 + .1 * r(), r), t => 700 + 1500 * t * r() + 300, 3), t => Math.sin(Math.PI * t) * (.5 + .5 * Math.sin(t * 60))), at, .5 + .5 * r()); if (r() < .4) add(o, hit(.05, 2600, 2, r, .008), at + .05, .6); } add(o, shape(throat(1.5, t => 74 + 18 * Math.sin(t * 5), [[380, 3, 1.2], [900, 4, .5]], r, { breath: .5, rough: .8 }), swell(.2, .3)), .2, .22); return done(o, .75); }),

  fire_hiss: many(3, r => { const o = mk(2.6); add(o, shape(band(white(2.5, r), t => 5200 - 2600 * t, .8), t => Math.min(1, t * 14) * (1 - t) ** 1.8 * (.7 + .3 * Math.sin(t * 50 + 4 * r()))), 0, 1); for (let i = 0; i < 14; i++) add(o, hit(.06, 900 + 2200 * r(), 5, r, .008), r() ** 2 * 2.2, .8 * r()); return done(o, .5); }),
  sizzle: many(3, r => { const o = mk(3); for (let i = 0; i < 170; i++) add(o, hit(.03, 2600 + 4200 * r(), 2.5, r, .004), r() * 2.85, .2 + .8 * r() ** 3); add(o, shape(band(white(2.9, r), 6200, .9), t => Math.min(1, t * 8) * (1 - t) * (.6 + .4 * Math.sin(t * 34 + 3 * r()))), 0, .3); return done(o, .4); }),

  // --- your own hands, and feet that are not yours
  butcher: many(1, r => { const o = mk(3.8); for (let i = 0; i < 9; i++) { const at = .1 + i * .4 + r() * .08; add(o, shape(band(white(.28, r), t => 1500 + 1400 * t, 2.2), t => Math.sin(Math.PI * t) ** 1.5), at, .55 + .3 * r()); add(o, shape(band(white(.12, r), 480, 2), t => Math.sin(Math.PI * t)), at + .2, .8); } return done(o, .6); }),
  rummage: many(1, r => { const o = mk(2.4); for (let i = 0; i < 12; i++) { const at = r() * 2.1; add(o, shape(band(white(.1 + .2 * r(), r), 1400 + 2600 * r(), 1.1), t => Math.sin(Math.PI * t) ** 2), at, .3 + .5 * r()); if (r() < .4) add(o, hit(.1, 500 + 900 * r(), 5, r, .02), at, .8); } return done(o, .55); }),
  hoof: many(5, r => { const o = mk(.2); add(o, hit(.18, 95 + 40 * r(), 1.1, r, .028), 0, 1.5); add(o, hit(.05, 750 + 300 * r(), 1.5, r, .008), 0, .5); add(o, hit(.12, 2300, .8, r, .02), .012, .12); return done(o, .6); }),
  paw: many(5, r => { const o = mk(.14); add(o, hit(.12, 210 + 80 * r(), 1, r, .016), 0, 1); add(o, hit(.08, 2900, .9, r, .012), .008, .22); return done(o, .35); }),

  // --- the place (VoiceNames in Z1WildAir.cpp)
  songbird: many(7, (r, k) => {
    const o = mk(1.6), base = 2700 + 1500 * r(), kind = k % 4; let at = 0; const note = (s, f, g = 1) => { add(o, shape(tone(s, f, r, { over: [1, .08] }), swell(.15, .3)), at, g); at += s; };
    if (kind === 0) for (let i = 0; i < 6; i++) { note(.07 + .03 * r(), t => base * (1 + .3 * (i % 2) + .12 * Math.sin(t * 3))); at += .05 + .04 * r(); }                   // a tit: two notes, over and over
    else if (kind === 1) for (let i = 0; i < 14; i++) { note(.035, t => base * (1.35 - .03 * i - .15 * t), 1 - i * .04); at += .022; }                                          // a trill running down
    else if (kind === 2) for (let i = 0; i < 4; i++) { const a = r(), b = r(); note(.13 + .14 * r(), t => base * (.75 + .3 * a + .25 * b * Math.sin(t * (3 + 5 * a)) + .02 * Math.sin(t * 60)), .9); at += .06 + .09 * r(); }  // a thrush
    else { note(.32, t => base * .8 * (1 - .06 * t)); at += .06; note(.5, t => base * .62 * (1 + .015 * Math.sin(t * 40))); }                                                   // two long falling notes
    return done(o.subarray(0, Math.min(o.length, Math.ceil((at + .05) * SR))).slice(), .55);
  }),
  woodpecker: many(2, r => { const o = mk(1.1), n = 13 + (r() * 6 | 0); for (let i = 0; i < n; i++) { const at = i * (.052 - .0008 * i), g = Math.sin(Math.PI * (.15 + .8 * i / n)); add(o, hit(.08, 1150, 6, r, .012), at, g); add(o, hit(.08, 420, 5, r, .022), at, g * .7); } return done(o, .6); }),
  owl: many(3, (r, k) => { const f = 370 + 60 * r(), P = [[0, .22, .7], [.42, .16, .6], [.66, .16, .7], [.98, .95, 1]].slice(k === 2 ? 3 : 0), o = mk(2.2), z = P[0][0]; for (const [at, s, g] of P) add(o, shape(tone(s, t => f * (1 + .05 * Math.sin(Math.PI * t) - .06 * t) * (1 + (s > .5 ? .012 * Math.sin(t * s * 45) : 0)), r, { over: [1, .1, .05] }), swell(.2, .35)), at - z, g); return done(o, .6); }),
  cicada: many(2, r => { const s = 6, b = band(white(s, r), 5200 + 700 * r(), 9), b2 = band(white(s, r), 7600, 12); for (let i = 0; i < b.length; i++) { const x = i / SR; b[i] = (b[i] + b2[i] * .6) * (.35 + .65 * Math.max(0, Math.sin(x * TAU * 88))) * (.6 + .4 * Math.sin(x * TAU * 6.5)); } return done(shape(b, swell(.22, .3)), .4); }),
  cricket: many(5, r => { const f = 4100 + 700 * r(), n = 3 + (r() * 2 | 0), o = mk(n * .042 + .14), g = 1.5; for (let i = 0; i < n; i++) add(o, shape(tone(.026, t => f * (1 - .02 * t), r, { over: [1, .12] }), t => Math.sin(Math.PI * t) ** g), i * .040); return done(o, .4); }),
  frog: many(5, (r, k) => { if (k < 3) { const s = .28 + .2 * r(), f = 95 + 40 * r(); return done(shape(throat(s, t => f * (1 + .25 * t), [[520 + 160 * r(), 7, 1.6], [1250, 6, .8]], r, { breath: .08, rough: .15, grit: 2 }), swell(.2, .3)), .55); } const o = mk(.6); for (let i = 0; i < 2; i++) add(o, shape(tone(.11, t => 1250 + 80 * k + 650 * t, r, { over: [1, .25] }), swell(.2, .5)), i * .19, 1 - .15 * i); return done(o, .45); }),
  leaf_rustle: many(4, r => { const o = mk(1.1); for (let i = 0; i < 22; i++) add(o, shape(band(white(.03 + .06 * r(), r), 2600 + 3400 * r(), 1.4), t => Math.sin(Math.PI * t)), r() * .95, .2 + .8 * r()); return done(shape(o, t => Math.sin(Math.PI * t) ** .6), .4); }),
  twig: many(4, r => { const o = mk(.3); add(o, hit(.06, 1900 + 900 * r(), 2.5, r, .006), 0, 1); add(o, hit(.1, 700 + 300 * r(), 4, r, .014), .002, .8); if (r() < .6) add(o, hit(.05, 2600, 2, r, .005), .05 + .06 * r(), .5); return done(o, .6); }),
  tree_creak: many(3, r => { const s = 1.4 + r(), o = mk(s); let at = .05, gap = .035 + .02 * r(); while (at < s - .15) { add(o, hit(.07, 330 + 60 * Math.sin(at * 3), 9, r, .012), at, .5 + .5 * r()); add(o, hit(.05, 820, 10, r, .008), at, .4); at += gap * (.75 + .5 * Math.sin(at * 2.4) ** 2 + .2 * r()); } return done(shape(o, swell(.25, .35)), .5); }),
  shutter: many(3, r => { const o = mk(1.2); add(o, shape(tone(.5, t => 640 + 190 * Math.sin(t * 3.4), r, { over: [1, .6, .5, .3], shake: .08, rough: .5 }), swell(.3, .4)), 0, .16); add(o, hit(.3, 210, 2.5, r, .045), .52, 1.5); add(o, hit(.1, 1300, 2, r, .012), .52, .5); add(o, hit(.2, 230, 2.5, r, .035), .74 + .05 * r(), .55); return done(o, .7); }),
  sign_creak: many(3, r => { const s = 1.1 + .4 * r(), f = 880 + 260 * r(); return done(shape(tone(s, t => f * (1 + .22 * Math.sin(t * 5.5)), r, { over: [1, .5, .7, .25, .3], shake: .05, rough: .55 }), t => Math.sin(Math.PI * t) ** .8 * (.55 + .45 * Math.sin(t * 9 + 1) ** 2)), .4); }),
  can_roll: many(3, r => { const o = mk(1.8); let at = 0, gap = .13; while (at < 1.6) { const g = Math.exp(-at * .9) * (.6 + .4 * r()); for (const [f, q] of [[1480, 22], [2650, 25], [4100, 20]]) add(o, hit(.16, f * (1 + .015 * (r() - .5)), q, r, .035), at, g * 3); at += gap * (.8 + .5 * r()); gap *= 1.06; } return done(o, .45); }),
  drip: many(5, r => { const f = 900 + 900 * r(), o = mk(.32); add(o, shape(tone(.1, t => f * (1 + .9 * t), r), (t, x) => Math.min(1, t * 12) * Math.exp(-x / .022)), .01, 1); add(o, hit(.03, 4200, 1.5, r, .004), 0, .35); return done(o, .4); }),
  water_lap: many(4, r => { const s = 1.3 + .5 * r(), o = shape(band(white(s, r), t => 420 + 520 * Math.sin(Math.PI * t), 1.2), t => Math.sin(Math.PI * t) ** 1.6); for (let i = 0; i < 9; i++) { const f = 500 + 700 * r(); add(o, shape(tone(.05 + .04 * r(), t => f * (1 + .5 * t), r), swell(.2, .6)), .2 + r() * (s - .5), .14 * r() + .04); } return done(o, .4); }),
  fly_buzz: many(3, r => { const s = 1.9, f = 185 + 40 * r(), a = r() * 6; return done(shape(tone(s, t => f * (1 + .09 * Math.sin(t * 11 + a) + .05 * Math.sin(t * 29)), r, { over: [1, .8, .6, .5, .35, .25, .2], shake: .05, rough: .2 }), t => Math.min(1, t * 6) * Math.min(1, (1 - t) * 6) * (.35 + .65 * Math.sin(t * 7 + a) ** 2)), .35); }),

  // --- the outer places, each with one sound of its own
  chain_clang: many(4, r => { const o = mk(2.8), f = 210 + 60 * r(), n = 1 + (r() * 3 | 0); for (let i = 0; i < n; i++) { const at = i * (.34 + .2 * r()), g = 1 - .28 * i; for (const [m, q, d, v] of [[1, 40, .55, 1.5], [2.76, 60, .38, 1.1], [5.4, 70, .2, .7], [8.9, 70, .09, .4]]) add(o, hit(Math.min(2.6, d * 5), f * m * (1 + .006 * (r() - .5)), q, r, d), at, g * v * 3); for (let k = 0; k < 7; k++) add(o, hit(.05, 2400 + 1800 * r(), 6, r, .008), at + .03 + r() * .3, .25 * g); } return done(o, .55); }),
  wind_chime: many(4, r => { const o = mk(3.2), N = [1, 1.125, 1.25, 1.5, 1.667]; for (let i = 0, at = .02; i < 5 + (r() * 4 | 0); i++, at += .1 + .3 * r()) { const f = 1180 * N[r() * 5 | 0]; for (const [m, d, g] of [[1, .7, 1], [2.756, .28, .4], [5.404, .1, .16]]) add(o, shape(tone(Math.min(1.4, 3.2 - at), t => f * m, r), (t, x) => Math.min(1, x * 700) * Math.exp(-x / d)), at, g * (.35 + .65 * r())); } return done(o, .4); }),
  halyard: many(4, r => { const o = mk(2), gap = .16 + .12 * r(); for (let at = .02; at < 1.7; at += gap * (.7 + .7 * r())) { const g = .4 + .6 * r(); add(o, hit(.22, 1650 + 120 * r(), 26, r, .05), at, g * 2.4); add(o, hit(.16, 3900, 24, r, .025), at, g); add(o, hit(.05, 700, 2, r, .01), at, g * .6); } return done(o, .42); }),
  stone_fall: many(4, r => { const o = mk(2.4); let gap = .05; for (let at = .02, k = 0; at < 1.9 && k < 18; k++) { const g = Math.exp(-at * 1.1) * (.4 + .6 * r()), f = 420 + 1300 * r(); add(o, hit(.12, f, 5, r, .016), at, g * 1.4); add(o, hit(.2, f * .4, 2, r, .03), at, g); at += gap * (.6 + r()); gap *= 1.12; } for (let i = 0; i < 40; i++) add(o, hit(.03, 3000 + 2500 * r(), 2, r, .006), .1 + r() * 1.9, .12 * r()); return done(o, .5); }),
  boat_knock: many(4, r => { const o = mk(1.9); for (let i = 0; i < 1 + (r() * 3 | 0); i++) { const at = .03 + i * (.42 + .2 * r()), g = 1 - .25 * i; add(o, hit(.34, 128 + 24 * r(), 6, r, .06), at, g * 2.2); add(o, hit(.18, 310 + 60 * r(), 7, r, .03), at, g); } add(o, shape(tone(.7, t => 300 + 60 * Math.sin(t * 4), r, { over: [1, .5, .4, .2], shake: .1, rough: .6 }), swell(.3, .4)), .8, .022); return done(o, .5); }),
  apple_drop: many(4, r => { const o = mk(.75); for (let i = 0; i < 4; i++) add(o, shape(band(white(.05 + .05 * r(), r), 3000 + 2400 * r(), 1.4), t => Math.sin(Math.PI * t)), i * .07, .06); add(o, hit(.2, 105 + 25 * r(), 1.3, r, .03), .34, 1.5); add(o, hit(.06, 900, 1.5, r, .01), .34, .35); add(o, hit(.12, 120, 1.2, r, .02), .5, .3); return done(o, .45); }),
};
export function renderWild(name, variant) { let h = 90210 + variant * 7919; for (const c of name) h = Math.imul(h ^ c.charCodeAt(0), 16777619); return WILD[name][variant](rngOf(h)); }
