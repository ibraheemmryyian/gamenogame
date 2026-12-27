// Every sound in the game, computed from oscillators, noise and resonators. Pure JS: runs in a worker and in node tests.
// Each recipe returns a Float32Array at rate SR. Loops are made seamless by cross-fading their tail into their head.
export const SR = 32000;
const TAU = Math.PI * 2, clamp = (v, a, b) => v < a ? a : v > b ? b : v, lerp = (a, b, t) => a + (b - a) * t;

export function rngOf(seed) { let s = seed >>> 0 || 1; return () => { s = (s + 0x6d2b79f5) >>> 0; let t = Math.imul(s ^ s >>> 15, s | 1); t ^= t + Math.imul(t ^ t >>> 7, t | 61); return ((t ^ t >>> 14) >>> 0) / 4294967296; }; }
const buf = s => new Float32Array(Math.ceil(s * SR));
class Biquad { // RBJ cookbook
  constructor(type, f, q = .707, g = 0) { this.x1 = this.x2 = this.y1 = this.y2 = 0; this.type = type; this.set(f, q, g); }
  set(f, q = this.q, g = 0) {
    this.q = q; const w = TAU * clamp(f, 10, SR * .47) / SR, c = Math.cos(w), a = Math.sin(w) / (2 * q), A = 10 ** (g / 40); let b0, b1, b2, a0, a1, a2;
    if (this.type === 'lp') { b0 = b2 = (1 - c) / 2; b1 = 1 - c; a0 = 1 + a; a1 = -2 * c; a2 = 1 - a; }
    else if (this.type === 'hp') { b0 = b2 = (1 + c) / 2; b1 = -1 - c; a0 = 1 + a; a1 = -2 * c; a2 = 1 - a; }
    else if (this.type === 'bp') { b0 = a; b1 = 0; b2 = -a; a0 = 1 + a; a1 = -2 * c; a2 = 1 - a; }
    else { b0 = 1 + a * A; b1 = -2 * c; b2 = 1 - a * A; a0 = 1 + a / A; a1 = -2 * c; a2 = 1 - a / A; } // peak
    this.b0 = b0 / a0; this.b1 = b1 / a0; this.b2 = b2 / a0; this.a1 = a1 / a0; this.a2 = a2 / a0; return this;
  }
  run(x) { const y = this.b0 * x + this.b1 * this.x1 + this.b2 * this.x2 - this.a1 * this.y1 - this.a2 * this.y2; this.x2 = this.x1; this.x1 = x; this.y2 = this.y1; this.y1 = y; return y; }
}
const filt = (b, type, f, q, g) => { const k = new Biquad(type, f, q, g); for (let i = 0; i < b.length; i++) b[i] = k.run(b[i]); return b; };
const mix = (out, b, at = 0, g = 1) => { const o = Math.floor(at * SR); for (let i = 0; i < b.length && i + o < out.length; i++) if (i + o >= 0) out[i + o] += b[i] * g; return out; };
const env = (b, atk, dec, curve = 1) => { for (let i = 0; i < b.length; i++) { const t = i / SR; b[i] *= t < atk ? t / atk : Math.exp(-(((t - atk) / dec) ** curve)); } return b; };
const noise = (s, r) => { const b = buf(s); for (let i = 0; i < b.length; i++) b[i] = r() * 2 - 1; return b; };
const brown = (s, r) => { const b = buf(s); let v = 0; for (let i = 0; i < b.length; i++) { v = v * .997 + (r() * 2 - 1) * .08; b[i] = v; } return b; };
const drive = (b, k) => { for (let i = 0; i < b.length; i++) b[i] = Math.tanh(b[i] * k); return b; };
export const peakOf = b => { let p = 0; for (const v of b) p = Math.max(p, Math.abs(v)); return p; };
const norm = (b, to = .9) => { const p = peakOf(b); if (p > 0) for (let i = 0; i < b.length; i++) b[i] *= to / p; return b; };
/** remove DC, fade the ends so nothing clicks */
const finish = (b, to = .9, tail = .02) => { filt(b, 'hp', 22, .707); const n = Math.min(b.length, tail * SR | 0); for (let i = 0; i < n; i++) b[b.length - 1 - i] *= i / n; for (let i = 0; i < 24 && i < b.length; i++) b[i] *= i / 24; return norm(b, to); };
const loop = (b, x = .5, to = .8) => { filt(b, 'hp', 22, .707); const n = x * SR | 0, L = b.length - n, o = b.slice(0, L); for (let i = 0; i < n; i++) { const t = i / n; o[i] = b[i] * Math.sqrt(t) + b[L + i] * Math.sqrt(1 - t); } return norm(o, to); };
/** struck resonant body: modes = [freq, decay, gain] */
const modal = (s, modes, r, detune = .02) => { const b = buf(s); for (const [f, d, g] of modes) { const w = TAU * f * (1 + (r() - .5) * detune) / SR, ph = r() * .3; for (let i = 0; i < b.length; i++) b[i] += Math.sin(w * i + ph) * Math.exp(-i / SR / d) * g; } return b; };
const sweep = (s, f0, f1, d) => { const b = buf(s); let p = 0; for (let i = 0; i < b.length; i++) { const t = i / SR; p += TAU * (f1 + (f0 - f1) * Math.exp(-t / d)) / SR; b[i] = Math.sin(p); } return b; };
const grains = (s, r, n, make) => { const o = buf(s); for (let i = 0; i < n; i++) { const [at, b, g] = make(i, n); mix(o, b, at, g); } return o; };

// ---- voice: glottal pulse with fry and breath through moving formants. Curves are functions of 0..1.
const VOWEL = { a: [730, 1090, 2440], o: [430, 820, 2300], u: [310, 700, 2200], e: [530, 1700, 2450], r: [420, 1250, 1650], h: [620, 1400, 2700] };
export function voice(r, { s = 1.4, f0 = t => 90, from = 'o', to = 'a', breath = .3, fry = .5, rough = .25, grit = 2.2, amp = t => Math.sin(Math.PI * t) ** .6, size = 1, wet = 0 }) {
  const out = buf(s), A = VOWEL[from], B = VOWEL[to], F = [0, 1, 2, 3].map(() => new Biquad('bp', 500, 6)), hp = new Biquad('hp', 60, .7);
  let ph = 0, cyc = 0, jit = 1, sh = 1, lpN = 0, wob = r() * 9, gur = 0;
  for (let i = 0; i < out.length; i++) {
    const t = i / out.length;
    if (i % 32 === 0) for (let k = 0; k < 4; k++) { const f = k < 3 ? lerp(A[k], B[k], t) * size : 3300 * size; F[k].set(f * (1 + .05 * Math.sin(i / SR * 11 + k + wob)), [4.5, 7, 9, 8][k]); }
    const f = f0(t) * jit; ph += f / SR;
    if (ph >= 1) { ph -= 1; cyc++; jit = 1 + (r() - .5) * rough; sh = 1 - r() * rough - (cyc & 1 ? fry : 0); }
    const g = ph < .6 ? Math.sin(Math.PI * ph / .6) ** 2 * (ph < .45 ? 1 : 1 - (ph - .45) * 4) : 0; // sharp closure gives the buzz
    const n = r() * 2 - 1; lpN += (n - lpN) * .55; gur = wet ? gur * .9995 + (r() < wet / 900 ? 1 : 0) : 0;
    const src = (g - .22) * 2.2 * sh * (1 + gur) + lpN * breath * (.35 + g);
    const v = F[0].run(src) * 1.5 + F[1].run(src) * 1.15 + F[2].run(src) * .7 + F[3].run(src) * .42 + src * .08;
    out[i] = hp.run(Math.tanh(v * grit)) * amp(t);
  }
  return out;
}
const groan = (r, k) => { const b = 58 + r() * 34, v = Object.keys(VOWEL); return finish(voice(r, { s: 1.5 + r() * 1.5, f0: t => b * (1 + .22 * Math.sin(Math.PI * (t * .8 + .1)) + .05 * Math.sin(t * 23 + k)), from: v[k % 5], to: v[(k * 2 + 1) % 5], breath: .55, fry: .62, rough: .36, grit: 1.8, size: .84 + r() * .2, wet: 3, amp: t => Math.min(1, t * 6) * (1 - t) ** .7 * (.8 + .2 * Math.sin(t * 37)) }), .8); };
const snarl = r => { const b = 105 + r() * 40; return finish(mix(voice(r, { s: .75 + r() * .3, f0: t => b * (1 + 1.1 * t * (1 - t) * 2), from: 'r', to: 'a', breath: .8, fry: .5, rough: .5, grit: 4, size: .95, wet: 6, amp: t => Math.min(1, t * 14) * (1 - t) ** .5 }), voice(r, { s: .8, f0: t => b * .51, from: 'u', to: 'r', breath: .2, fry: .7, rough: .5, grit: 3, size: .8 }), 0, .6)); };
const scream = (r, k) => { const b = 330 + r() * 170; const rise = t => b * (.62 + .75 * Math.min(1, t * 4) - .35 * Math.max(0, t - .6) + .04 * Math.sin(t * 90)); return finish(mix(voice(r, { s: 1.3 + r() * .5, f0: rise, from: k & 1 ? 'e' : 'r', to: 'a', breath: 1.3, fry: .35, rough: .3, grit: 5, size: 1.12, wet: 3, amp: t => Math.min(1, t * 9) * (1 - t ** 3) }), voice(r, { s: 1.4, f0: t => rise(t) * .497, from: 'r', to: 'h', breath: .6, fry: .6, rough: .6, grit: 5, size: .9 }), .01, .65)); };
const bite = r => { const b = 130 + r() * 60, o = voice(r, { s: .5, f0: t => b * (1.5 - t), from: 'a', to: 'u', breath: 1, fry: .55, rough: .6, grit: 5, wet: 9, amp: t => Math.min(1, t * 30) * (1 - t) ** 1.4 }); return finish(mix(o, env(filt(noise(.12, r), 'bp', 1900, 1.2), .002, .02), .19, .8)); };
const gurgle = r => finish(voice(r, { s: 1.6, f0: t => 95 * (1 - .55 * t), from: 'a', to: 'u', breath: .9, fry: .7, rough: .7, grit: 2.4, wet: 16, amp: t => Math.min(1, t * 20) * (1 - t) ** 1.2 }), .75);

// ---- many throats at once: overlapping voices, no single one stands out
function crowd(r, seconds, voices, make, cut) { const o = buf(seconds + 1); for (let i = 0; i < voices; i++) mix(o, make(r, i), r() * (seconds + .8) - .4, .5 + r() * .7); if (cut) filt(o, 'lp', cut, .6); return loop(drive(norm(o, 1.1), 1.3), 1, .75); }

const SURF = { // body freq, scrape band, scrape level, grit count
  grass: [90, 2600, .5, 16], dirt: [105, 1500, .42, 12], asphalt: [140, 2300, .34, 7], concrete: [165, 1900, .28, 4], wood: [120, 900, .16, 2], water: [80, 1100, .8, 20],
};
function step(r, surf, hard = 1) {
  const [f, b, lv, g] = SURF[surf], o = buf(.34);
  mix(o, env(sweep(.16, f * 1.9, f, .02), .002, .035), 0, .9 * hard); mix(o, env(filt(noise(.03, r), 'lp', 2400), .0005, .006), 0, .5 * hard);
  for (const at of [0, .045 + r() * .03]) mix(o, env(filt(filt(noise(.16, r), 'bp', b * (.8 + r() * .5), .7), 'hp', 300), .012, .04), at, lv * (at ? 1 : 1.3));
  mix(o, grains(.26, r, g, () => [r() * .13, env(filt(noise(.018, r), 'bp', b * (.8 + r() * 2), 2.5), .0004, .004), .15 + r() * .3]), 0, surf === 'wood' ? .3 : 1);
  if (surf === 'wood') mix(o, modal(.25, [[132, .05, .7], [287, .03, .35], [455, .02, .2]], r, .12), .001, .8);
  if (surf === 'water') mix(o, grains(.3, r, 7, () => [r() * .2, env(sweep(.07, 500 + r() * 900, 900 + r() * 900, .02), .004, .02), .16]), 0, 1);
  return finish(o, .8);
}
/** gun: crack, muzzle blast, chest thump, mechanical action. near = what the shooter hears */
function gun(r, { crack = 1, body = 95, thump = 1, dur = .55, bright = 5200, action = .2, blast = .07 }) {
  const o = buf(dur);
  mix(o, env(filt(noise(.05, r), 'hp', 1800), .0001, .0045), 0, 1.5 * crack);
  const n = env(filt(noise(dur, r), 'lp', bright, .8), .0004, blast, .75); mix(o, drive(n, 3.2), 0, 1);
  mix(o, env(filt(noise(dur, r), 'lp', 420, 1), .001, blast * 2.3), 0, 2.4 * thump); mix(o, env(sweep(dur, body * 3.4, body * .55, .028), .0008, .1), 0, 1.7 * thump);
  drive(norm(o, 2.1), 1.5); mix(o, modal(.12, [[2100, .012, .5], [3350, .008, .4], [980, .02, .3]], r), .06, action); return finish(o, .97);
}
/** what rolls back from the valley afterwards */
function tail(r, { s = 2.8, bright = 1500, body = 70 }) {
  const o = buf(s), n = noise(s, r), l1 = new Biquad('lp', bright), l2 = new Biquad('lp', bright), slaps = Array.from({ length: 6 }, (_, i) => [.09 + i * .13 + r() * .12, .75 ** i]);
  for (let i = 0; i < o.length; i++) { const t = i / SR; if (i % 64 === 0) { const f = 130 + bright * Math.exp(-t * 2.1); l1.set(f); l2.set(f * 1.3); } let e = .3 * Math.exp(-t * 1.9) * Math.min(1, t * 25); for (const [a, g] of slaps) if (t > a) e += g * .55 * Math.exp(-(t - a) * 13) * Math.min(1, (t - a) * 160); o[i] = l2.run(l1.run(n[i])) * e; }
  mix(o, env(sweep(s, body * 1.4, body * .5, .2), .03, .32), 0, .16); return finish(o, .85, .3);
}
const suppressed = (r, big) => { const o = buf(.3); mix(o, env(filt(filt(noise(.3, r), 'lp', big ? 1900 : 1500, 1), 'hp', 180), .0012, .03), 0, 1.3); mix(o, env(sweep(.2, 240, 80, .02), .001, .035), 0, .8); mix(o, modal(.12, [[1900, .014, .4], [2900, .009, .3], [840, .02, .4]], r), .045, .5); if (big) mix(o, env(filt(noise(.05, r), 'hp', 2500), .0002, .006), .004, .5); return finish(o, .8); };
const glass = (r, n = 44) => { const o = buf(1.5); mix(o, env(filt(noise(.2, r), 'hp', 2600), .0004, .03), 0, 1); mix(o, env(filt(noise(.12, r), 'bp', 420, 1), .001, .03), 0, .9); mix(o, grains(1.5, r, n, i => { const f = 2300 + r() * 6200; return [i < n * .4 ? r() * .07 : .12 + r() ** 1.6 * .85, modal(.16, [[f, .035, .5], [f * 1.47, .02, .35], [f * 2.09, .012, .2]], r), (.15 + r() * .4) * (i < n * .4 ? 1 : .55)]; }), 0, 1); return finish(o); };
const thud = (r, hard) => { const o = buf(.7); mix(o, env(sweep(.4, 170, 62, .03), .001, .08), 0, 1.2); mix(o, modal(.5, [[118, .08, .7], [196, .06, .6], [331, .035, .4], [612, .02, .25]], r, .06), 0, .9); mix(o, env(filt(noise(.2, r), 'lp', 1300), .0008, .02), 0, hard); mix(o, grains(.5, r, 6, () => [.03 + r() * .2, modal(.07, [[1450 + r() * 900, .012, .5]], r), .1 * hard]), 0, 1); return finish(drive(norm(o, 1.2), 1.4)); };
const creak = (r, up) => { const s = .75, o = buf(s), F = [410, 930, 1740].map(f => new Biquad('bp', f * (.9 + r() * .2), 14)); let ph = 0; for (let i = 0; i < o.length; i++) { const t = i / o.length, f = lerp(up ? 26 : 44, up ? 58 : 24, t) * (1 + .35 * Math.sin(t * 19)); ph += f / SR; let x = 0; if (ph >= 1) { ph -= 1; x = 14 * (.5 + r()); } o[i] = (F[0].run(x) + F[1].run(x) + F[2].run(x) * .6) * Math.sin(Math.PI * t) ** .5; } mix(o, modal(.12, [[1250, .012, .5], [2240, .01, .35]], r), up ? 0 : .58, up ? .18 : .1); if (!up) mix(o, env(sweep(.16, 160, 80, .02), .001, .04), .57, .4); return finish(o, .7); };
const chop = r => { const o = buf(.5); mix(o, env(filt(noise(.08, r), 'bp', 1700, .8), .0003, .009), 0, 1.1); mix(o, modal(.4, [[196, .055, 1], [342, .04, .7], [688, .02, .45], [1210, .012, .25]], r, .08), 0, 1); mix(o, grains(.3, r, 7, () => [.02 + r() * .14, env(filt(noise(.02, r), 'bp', 2600 + r() * 2000, 2), .0005, .004), .2]), 0, 1); return finish(o); };
const hammer = r => { const o = buf(.4); mix(o, env(filt(noise(.03, r), 'hp', 1500), .0002, .004), 0, .9); mix(o, modal(.35, [[2380, .045, .42], [3710, .03, .28], [5230, .02, .16], [212, .05, .9], [470, .025, .5]], r, .04), 0, 1); return finish(o); };
const metal = (r, f = 520, d = .35, n = 7) => finish(modal(1.1, Array.from({ length: n }, (_, i) => [f * (1 + i * (.83 + r() * .3)), d / (1 + i * .55), 1 / (1 + i * .5)]), r, .05), .85);
const tins = r => finish(grains(1.6, r, 22, () => [r() ** 1.4 * 1.2, modal(.22, [[700 + r() * 900, .04, .7], [1900 + r() * 1300, .03, .5], [3600 + r() * 900, .015, .3]], r), .2 + r() * .5]));
const treefall = r => { const s = 4.2, o = buf(s); mix(o, grains(2.4, r, 70, i => { const at = (i / 70) ** .6 * 2.2; return [at, env(filt(noise(.03, r), 'bp', 700 + r() * 1800, 1.5), .0003, .006), .15 + at * .22]; }), 0, 1); const w = filt(noise(1.7, r), 'bp', 1500, .5); for (let i = 0; i < w.length; i++) w[i] *= (i / w.length) ** 2.2; mix(o, w, .75, .9); mix(o, thud(r, .7), 2.4, 1.5); mix(o, env(filt(brown(1.6, r), 'lp', 160), .004, .35), 2.4, 3); mix(o, env(filt(noise(1.4, r), 'bp', 2100, .5), .01, .4), 2.42, .55); return finish(o); };
const boom = r => { const o = buf(3.2); mix(o, env(filt(noise(.1, r), 'hp', 1500), .0002, .01), 0, 1.4); mix(o, drive(env(filt(noise(2.4, r), 'lp', 900, .7), .001, .28, .7), 4), 0, 1); mix(o, env(sweep(2.4, 130, 26, .11), .001, .5), 0, 2); mix(o, tail(r, { s: 3.1, bright: 900, body: 45 }), .06, .8); mix(o, grains(2.4, r, 40, () => [.25 + r() * 1.6, env(filt(noise(.03, r), 'bp', 900 + r() * 2500, 1.4), .0004, .006), .12]), 0, 1); return finish(drive(norm(o, 1.8), 1.4), .98, .4); };
const cloth = (r, s = .35, f = 2600, k = 1) => { const o = filt(filt(noise(s, r), 'bp', f, .6), 'hp', 500); for (let i = 0; i < o.length; i++) { const t = i / o.length; o[i] *= Math.sin(Math.PI * t) * (.4 + .6 * Math.abs(Math.sin(t * 17 * k + r() * .04))); } return finish(o, .6); };
const swish = r => { const s = .26, n = noise(s, r), f = new Biquad('bp', 500, 1.6), o = buf(s); for (let i = 0; i < o.length; i++) { const t = i / o.length, h = Math.sin(Math.PI * t); if (i % 16 === 0) f.set(380 + 1500 * h, 1.6); o[i] = f.run(n[i]) * h ** 2; } return finish(o, .6); };
const flesh = r => { const o = buf(.4); mix(o, env(sweep(.2, 150, 58, .02), .001, .05), 0, 1.2); mix(o, env(filt(noise(.2, r), 'lp', 850, 1), .001, .03), 0, 1); mix(o, grains(.3, r, 9, () => [r() * .14, env(filt(noise(.02, r), 'bp', 700 + r() * 1300, 3), .001, .006), .4]), 0, 1); return finish(o); };
const body = r => { const o = thud(r, .15); filt(o, 'lp', 500); mix(o, cloth(r, .3, 1300), .02, .3); mix(o, flesh(r), .12, .4); return finish(o); };
const click = (r, a) => { const o = buf(.18); for (const [at, f, g] of a) mix(o, modal(.08, [[f, .008, .6], [f * 1.63, .006, .4], [f * .41, .012, .4]], r), at, g); return finish(o, .6); };
const reload = r => { const o = buf(.9); mix(o, click(r, [[0, 1500, 1], [.04, 900, .6]]), 0, .7); mix(o, cloth(r, .3, 1700), .15, .3); mix(o, click(r, [[0, 1100, 1], [.03, 2100, .6]]), .5, 1); mix(o, env(sweep(.08, 220, 110, .01), .001, .02), .5, .6); return finish(o, .7); };
const bolt = r => { const o = buf(.6); mix(o, click(r, [[0, 1700, .8]]), 0, .7); mix(o, filt(cloth(r, .16, 2900), 'hp', 1200), .05, .4); mix(o, click(r, [[0, 1250, 1], [.02, 2300, .5]]), .27, 1); return finish(o, .7); };
const bow = r => { const o = buf(.5); mix(o, modal(.4, [[118, .07, 1], [236, .045, .5], [356, .03, .3]], r), 0, 1); mix(o, swish(r), .01, .7); return finish(o, .75); };
const gulp = r => finish(grains(1, r, 3, i => [.05 + i * .3, env(sweep(.13, 210, 420, .05), .02, .04), 1]), .5);
const crunch = r => finish(grains(1, r, 26, i => [(i % 3) * .3 + r() * .09, env(filt(noise(.02, r), 'bp', 1300 + r() * 1500, 1.4), .0008, .005), .5]), .5);
const breath = (r, inn) => { const o = filt(filt(noise(.8, r), 'bp', inn ? 1500 : 900, .8), 'lp', 3200); for (let i = 0; i < o.length; i++) o[i] *= Math.sin(Math.PI * i / o.length) ** 1.6; return finish(o, .5); };
const beat = r => { const o = buf(1); for (const [at, g] of [[0, 1], [.24, .7]]) mix(o, env(sweep(.25, 72, 38, .03), .006, .055), at, g); return finish(filt(o, 'lp', 160), .8); };
const pencil = r => finish(filt(grains(.22, r, 40, i => [i / 40 * .16, env(filt(noise(.006, r), 'bp', 4200 + r() * 1800, 1.4), .0006, .002), .3 + r() * .5]), 'hp', 1500), .35);
const page = r => { const o = cloth(r, .32, 3800, .6); mix(o, env(filt(noise(.03, r), 'hp', 2500), .0005, .006), .24, .3); return finish(o, .4); };
const ring = r => { const o = buf(1.2); for (let k = 0; k < 24; k++) mix(o, modal(.2, [[2140, .06, .6], [3280, .05, .5], [5310, .03, .3]], r, .01), k / 20, .6); return loop(o, .2); }; // wind-up clock
const chirp = (r, k) => { const s = .5 + r() * .5, o = buf(s), base = 2600 + r() * 2200, n = 2 + k % 4; let p = 0; for (let i = 0; i < o.length; i++) { const t = i / o.length, seg = t * n % 1; p += TAU * base * (1 + .22 * Math.sin(seg * Math.PI * (1 + k % 3)) - .1 * seg) / SR; o[i] = Math.sin(p) * Math.max(0, Math.sin(Math.PI * seg)) ** 2 * (1 - t * .5); } return finish(o, .45); };
const crow = r => { const o = buf(1.2); for (let k = 0; k < 3; k++) mix(o, voice(r, { s: .27, f0: t => 470 * (1 - .25 * t), from: 'a', to: 'e', breath: 1, fry: .4, rough: .5, grit: 5, size: 1.6 }), k * .38, 1); return finish(o, .5); };
// ---- loops
const engine = r => { const s = 2.5, o = buf(s); for (let i = 0; i < o.length; i++) { const t = i / SR, ph = t * 27 % 1, f = Math.exp(-ph * 9) * Math.sin(TAU * 62 * ph / 27 * 2); o[i] = f * 1.4 + .3 * Math.sin(TAU * 54 * t) + .2 * Math.sin(TAU * 108 * t + 1); } mix(o, filt(noise(s, r), 'bp', 900, .6), 0, .16); for (let k = 0; k < s * 27; k++) mix(o, env(filt(noise(.015, r), 'bp', 2300, 1.5), .0005, .003), k / 27 + r() * .002, .25); return loop(drive(norm(o, 1.4), 1.6), .37037 * .5); };
const saw = r => { const s = 3, o = buf(s); let p = 0; for (let i = 0; i < o.length; i++) { const t = i / SR, bite = .5 + .5 * Math.sin(TAU * t / 1.25); p += (1180 - 260 * bite) / SR; o[i] = ((p % 1) * 2 - 1) * (.35 + .4 * bite) + Math.sin(TAU * p * 2.02) * .3; } mix(o, filt(noise(s, r), 'bp', 3100, .7), 0, .7); return loop(drive(norm(o, 1.3), 1.5), .5); };
const alarm = r => { const o = buf(2.2); let p = 0; for (let i = 0; i < o.length; i++) { const t = i / SR, hi = t * 1.82 % 1 < .5; p += (hi ? 930 : 690) / SR; const q = p % 1; o[i] = (q < .5 ? 1 : -1) * .5 + Math.sin(TAU * p * 3) * .3; } filt(o, 'bp', 1500, .5); return loop(drive(norm(o, 1.2), 1.4), .05); };
const radio = r => { const s = 6, o = mix(buf(s), filt(noise(s, r), 'bp', 1900, .5), 0, .35); for (let k = 0; k < 14; k++) { const b = 105 + r() * 25; mix(o, voice(r, { s: .2 + r() * .3, f0: t => b * (1 + .15 * Math.sin(t * 5)), from: 'aoeur'[k % 5], to: 'eauor'[k % 5], breath: .2, fry: .05, rough: .04, grit: 1.5 }), .1 + k * .36, .55); } filt(o, 'hp', 420); filt(o, 'lp', 2700); return loop(drive(norm(o, 1.4), 1.6), .4); };
const windL = r => { const s = 11, o = buf(s), n = brown(s, r), h = noise(s, r), b = new Biquad('bp', 400, .8), w = new Biquad('bp', 900, 5); const p1 = r() * 9, p2 = r() * 9; for (let i = 0; i < o.length; i++) { const t = i / SR, g = .5 + .3 * Math.sin(t * .8 + p1) + .2 * Math.sin(t * 1.9 + p2); if (i % 128 === 0) { b.set(230 + 420 * g, .7); w.set(620 + 500 * g, 6); } o[i] = b.run(n[i] * 3 + h[i] * .4) * (.35 + g) + w.run(h[i]) * .22 * g * g; } return loop(o, 2, .7); };
const rainL = r => { const s = 5, o = filt(filt(noise(s, r), 'hp', 1400), 'lp', 7500); for (let i = 0; i < o.length; i++) o[i] *= .3; mix(o, grains(s, r, 900, () => { const f = 1500 + r() * 5000; return [r() * s, env(filt(noise(.012, r), 'bp', f, 2), .0004, .003), .15 + r() * .5]; }), 0, 1); mix(o, filt(brown(s, r), 'lp', 300), 0, .18); return loop(o, 1, .6); };
const cityL = r => { const s = 12, o = filt(brown(s, r), 'lp', 220); filt(o, 'hp', 40); mix(o, filt(noise(s, r), 'bp', 480, .5), 0, .025); for (let k = 0; k < 4; k++) mix(o, filt(metal(r, 170 + r() * 90, .8, 5), 'lp', 520), 1 + k * 2.5 + r(), .05); return loop(o, 2, .6); }; // loose sheet metal, a dead city breathing
const forestL = r => { const s = 9, o = filt(noise(s, r), 'bp', 2700, .5); const a = r() * 9; for (let i = 0; i < o.length; i++) { const t = i / SR; o[i] *= .35 + .3 * Math.sin(t * .7 + a) + .18 * Math.sin(t * 1.6 + 2 * a); } return loop(o, 2, .5); };
const fireL = r => { const s = 4, o = filt(brown(s, r), 'lp', 420); mix(o, filt(noise(s, r), 'bp', 1200, .5), 0, .06); mix(o, grains(s, r, 90, () => [r() * s, env(filt(noise(.02, r), 'bp', 900 + r() * 3200, 1.6), .0003, .003 + r() * .004), .2 + r() * .9]), 0, 1); return loop(o, .5, .7); };
const rumbleL = r => { const s = 7, o = filt(brown(s, r), 'lp', 85, 1); for (let i = 0; i < o.length; i++) { const t = i / SR; o[i] += .07 * Math.sin(TAU * 31 * t + 2 * Math.sin(t * 1.3)) * (.6 + .4 * Math.sin(t * 2.1)); } mix(o, grains(s, r, 60, () => [r() * s, env(sweep(.3, 80, 38, .04), .004, .07), .1 + r() * .3]), 0, .5); return loop(o, 1.5, .85); };
// world events: a helicopter's blade slap over a turbine, a road flare spitting, a crate lid levered off, a herd's din
const heliL = r => { const s = 4.25, o = buf(s), n = filt(brown(s, r), 'lp', 420); for (let i = 0; i < o.length; i++) { const t = i / SR, ph = t * 4.75 % 1, chop = Math.exp(-ph * 8); o[i] = n[i] * (.3 + 2.2 * chop) + .45 * chop * Math.sin(TAU * 46 * ph) + .012 * Math.sin(TAU * 1830 * t) + .008 * Math.sin(TAU * 2410 * t); } mix(o, filt(noise(s, r), 'bp', 700, .7), 0, .05); return loop(drive(norm(o, 1), 1.5), .25, .8); };
const flareL = r => { const s = 4, o = filt(filt(noise(s, r), 'bp', 2600, .5), 'lp', 6000); for (let i = 0; i < o.length; i++) o[i] *= .32 + .08 * Math.sin(i / SR * 9); mix(o, grains(s, r, 140, () => [r() * s, env(filt(noise(.015, r), 'bp', 1800 + r() * 4000, 2), .0002, .002 + r() * .003), .3 + r() * .8]), 0, 1); return loop(o, .4, .7); };
const pry = r => { const o = buf(1.1); mix(o, creak(r, r() < .5), 0, .8); mix(o, metal(r, 300 + r() * 200, .22, 6), .55 + r() * .2, .7); mix(o, env(filt(noise(.1, r), 'hp', 1800), .0005, .01), .6, .5); return finish(o, .75); };
const herd = r => { const s = 5, o = buf(s + 3); for (let k = 0; k < 12; k++) mix(o, groan(r, k), r() * s, .18 + r() * .2); filt(o, 'lp', 850); mix(o, filt(brown(s + 3, r), 'lp', 160), 0, .4); return finish(o, .8, .6); };
// hundreds of feet, hands on plaster
const trampleL = r => loop(filt(grains(6, r, 420, () => [r() * 6, step(r, r() < .5 ? 'concrete' : 'dirt', .7), .1 + r() * .35]), 'lp', 1500), 1, .75);
// ---- dread: detuned low strings and a breath of dissonance. Three intensities.
function dread(r, k) {
  const s = 16, o = buf(s + 3), root = [43.65, 41.2, 38.89][k], notes = [[1, 1], [1.004, .8], [1.4983, .4], [2.0 * 1.0595, k ? .22 : .08], [2.83, k > 1 ? .2 : 0], [4.24, k > 1 ? .09 : .02]];
  for (const [m, g] of notes) { if (!g) continue; const f = root * m, ph = r() * 9, lf = .11 + r() * .16; let p = 0, lp = 0; for (let i = 0; i < o.length; i++) { const t = i / SR; p += f * (1 + .0025 * Math.sin(t * 4.7 + ph)) / SR; const bow = (p % 1) * 2 - 1; lp += (bow - lp) * (.018 + .02 * (.5 + .5 * Math.sin(t * lf * TAU + ph)) * (1 + k)); o[i] += lp * g * (.65 + .35 * Math.sin(t * lf * TAU + ph)); } }
  if (k > 0) mix(o, filt(voice(r, { s: s + 3, f0: t => root * 4 * 1.0595, from: 'u', to: 'o', breath: 1.4, fry: 0, rough: .03, grit: .8, amp: t => .5 + .5 * Math.sin(t * 19) }), 'lp', 900), 0, .1 * k); return loop(filt(o, 'lp', 700 + 500 * k), 3, .7);
}
const toll = (r, k) => finish(env(modal(5, [[[65.4, 61.7, 73.4][k % 3], 1.6, 1], [[130.8, 123.5, 146.8][k % 3] * 1.003, 1.1, .5], [[196, 174.6, 233][k % 3], .8, .22], [523 * 1.01, .3, .06]], r, .002), .02, 2.2), .6, 1);
// impulse responses, already decorrelated left/right
export function impulse(r, s, bright, early) { return [0, 1].map(() => { const o = buf(s), l = new Biquad('lp', bright); for (let i = 0; i < o.length; i++) { const t = i / SR; if (i % 64 === 0) l.set(300 + bright * Math.exp(-t * 3 / s)); o[i] = l.run(r() * 2 - 1) * Math.exp(-t * 6.2 / s) * (t < .004 ? 0 : 1); } for (let k = 0; k < early; k++) { const i = (.005 + r() * .06 * (s > 1 ? 4 : 1)) * SR | 0; o[i] += (r() < .5 ? -1 : 1) * (2.2 - i / SR * 8); } let e = 0; for (const v of o) e += v * v; const g = 1 / Math.sqrt(e); for (let i = 0; i < o.length; i++) o[i] *= g; return o; }); }

// ---- combat detail: where bullets land, blows of different weights, the click of a hit that counted
/** a swing through the air; f = centre of the whoosh, s = length. Heavy tools are low and long, knives short and high */
const whoosh = (r, s, f0, f1, q = 1.4) => { const n = noise(s, r), f = new Biquad('bp', f0, q), o = buf(s); for (let i = 0; i < o.length; i++) { const t = i / o.length, h = Math.sin(Math.PI * Math.min(1, t * 1.15)) ** 1.4; if (i % 16 === 0) f.set(f0 + (f1 - f0) * h, q); o[i] = f.run(n[i]) * h ** 1.6; } mix(o, filt(cloth(r, s * .8, 1800), 'lp', 2600), 0, .25); return finish(o, .62); };
/** a bullet into something hard: crack, chips, dust */
const impactHard = r => { const o = buf(.45); mix(o, env(filt(noise(.03, r), 'hp', 2200), .0002, .004), 0, 1.3); mix(o, env(filt(noise(.12, r), 'bp', 900 + r() * 500, 1), .0006, .02), 0, .8); mix(o, grains(.4, r, 14, () => [.01 + r() ** 1.5 * .3, env(filt(noise(.015, r), 'bp', 2400 + r() * 3000, 2), .0003, .003), .25 + r() * .3]), 0, 1); return finish(o, .85); };
const impactWood = r => { const o = buf(.4); mix(o, env(filt(noise(.03, r), 'bp', 1600, .8), .0003, .006), 0, 1); mix(o, modal(.3, [[230 + r() * 60, .05, 1], [410 + r() * 80, .03, .55], [760, .018, .3]], r, .1), 0, .9); mix(o, grains(.3, r, 8, () => [.01 + r() * .12, env(filt(noise(.02, r), 'bp', 1800 + r() * 1800, 2), .0004, .004), .25]), 0, 1); return finish(o, .85); };
const impactMetal = r => { const o = buf(.9); mix(o, env(filt(noise(.02, r), 'hp', 2600), .0002, .003), 0, 1); mix(o, modal(.85, [[1180 + r() * 900, .16, .8], [2950 + r() * 900, .09, .5], [4700 + r() * 600, .05, .3], [640 + r() * 200, .2, .4]], r, .03), 0, .9); return finish(o, .8); };
const impactDirt = r => { const o = buf(.35); mix(o, env(filt(noise(.2, r), 'lp', 900, .8), .0008, .025), 0, 1.1); mix(o, env(sweep(.15, 130, 60, .02), .001, .03), 0, .7); mix(o, grains(.3, r, 10, () => [.01 + r() * .18, env(filt(noise(.015, r), 'bp', 1200 + r() * 1600, 1.8), .0004, .004), .18]), 0, 1); return finish(o, .75); };
const ricochet = r => { const s = .7, o = buf(s); let p = 0; const f0 = 3800 + r() * 1800, f1 = 900 + r() * 600; for (let i = 0; i < o.length; i++) { const t = i / SR; p += TAU * (f1 + (f0 - f1) * Math.exp(-t / .16)) / SR; o[i] = Math.sin(p) * Math.exp(-t / .22) * Math.min(1, t * 400) * (.7 + .3 * Math.sin(t * 90)); } mix(o, env(filt(noise(.3, r), 'bp', 2600, 3), .002, .08), 0, .4); return finish(o, .6); };
/** a round passing your head: a crack, then the air tearing past */
const whizz = r => { const s = .32, o = buf(s); mix(o, env(filt(noise(.02, r), 'hp', 3000), .0002, .0025), 0, 1); const n = noise(s, r), f = new Biquad('bp', 3000, 2.5); for (let i = 0; i < o.length; i++) { const t = i / o.length; if (i % 16 === 0) f.set(3400 - 2300 * t, 2.5); o[i] += f.run(n[i]) * Math.sin(Math.PI * Math.min(1, t * 3)) * (1 - t) ** 1.5 * 1.2; } return finish(o, .7); };
/** the hit-confirm click, close and dry */
const tick = (r, hi) => { const o = buf(.12); mix(o, modal(.09, [[hi, .012, 1], [hi * 1.51, .008, .5], [hi * .5, .02, .35]], r, .01), 0, 1); mix(o, env(filt(noise(.01, r), 'hp', 3000), .0001, .0015), 0, .4); return finish(o, .6); };
const killTick = r => { const o = buf(.35); mix(o, tick(r, 1900), 0, .9); mix(o, tick(r, 1250), .06, .8); mix(o, env(sweep(.2, 120, 55, .02), .002, .04), .05, .5); return finish(o, .65); };
/** what your own hands feel when a blow lands: flesh, a thump, sometimes bone */
const smack = r => { const o = buf(.45); mix(o, flesh(r), 0, .9); mix(o, env(sweep(.25, 170, 50, .025), .001, .06), 0, 1.1); if (r() < .6) mix(o, env(filt(noise(.03, r), 'bp', 2100, 1.5), .0003, .006), .004, .7); return finish(drive(norm(o, 1.2), 1.3), .8); };
/** spent brass on the ground */
const brass = r => { const o = buf(.8); for (let k = 0; k < 3; k++) mix(o, modal(.25, [[3900 + r() * 1400, .05, .7], [6100 + r() * 1500, .03, .4], [2400 + r() * 500, .06, .3]], r, .02), k ? .09 + k * .07 + r() * .08 : 0, k ? .45 / k : 1); return finish(o, .5); };
const shellCase = r => { const o = buf(.6); mix(o, modal(.3, [[720 + r() * 200, .05, .9], [1650 + r() * 300, .03, .4]], r, .05), 0, 1); mix(o, modal(.3, [[760 + r() * 200, .04, .6]], r, .05), .14 + r() * .08, .5); return finish(o, .5); }; // plastic hull, duller
/** webbing, straps and a canteen shifting when you run */
const gear = r => { const o = cloth(r, .28, 2100, .7); mix(o, modal(.12, [[2600 + r() * 900, .02, .4], [4100, .012, .2]], r), .05 + r() * .1, .25); return finish(o, .45); };

// ---- the arsenal: each gun's own report, and the clatter of working it
/** a .22: a flat pop and a little snap, no chest at all */
const rimfire = r => { const o = buf(.25); mix(o, env(filt(noise(.03, r), 'hp', 2600), .0001, .003), 0, 1.1); mix(o, env(filt(noise(.2, r), 'bp', 2400, .9), .0003, .016), 0, .9); mix(o, env(sweep(.08, 420, 180, .01), .0005, .012), 0, .5); mix(o, modal(.1, [[2600, .01, .4], [4100, .007, .25]], r), .03, .3); return finish(o, .8); };
/** a nail gun: a pneumatic thunk, the air going out, the nail driving home */
const nailgun = r => { const o = buf(.35); mix(o, env(sweep(.12, 300, 90, .015), .0008, .03), 0, 1.2); mix(o, env(filt(filt(noise(.25, r), 'hp', 1800), 'lp', 7000), .002, .05), .004, .55); mix(o, modal(.2, [[1700 + r() * 300, .02, .6], [3100, .012, .35], [700, .03, .4]], r), 0, .8); mix(o, click(r, [[0, 2400, .7]]), .05, .3); return finish(o, .8); };
/** a crossbow: the string's thwack and the prod humming after it */
const xbow = r => { const o = buf(.6); mix(o, env(filt(noise(.04, r), 'bp', 1400, 1.2), .0004, .006), 0, 1); mix(o, modal(.5, [[92, .09, 1], [184, .06, .55], [276, .04, .3], [610, .02, .25]], r), .002, 1); mix(o, click(r, [[0, 1900, .8], [.012, 3100, .4]]), 0, .5); mix(o, swish(r), .01, .35); return finish(o, .75); };
const pump = r => { const o = buf(.55); mix(o, click(r, [[0, 1300, 1], [.015, 700, .6]]), 0, .8); mix(o, filt(cloth(r, .12, 1900), 'hp', 700), .02, .45); mix(o, click(r, [[0, 1150, 1], [.02, 2100, .7], [.035, 600, .7]]), .2, 1); return finish(o, .7); };
const lever = r => { const o = buf(.5); mix(o, click(r, [[0, 1500, .9], [.01, 2600, .5]]), 0, .8); mix(o, filt(cloth(r, .1, 3200), 'hp', 1500), .03, .35); mix(o, click(r, [[0, 1900, 1], [.012, 980, .8]]), .17, 1); return finish(o, .7); };
const shellIn = r => { const o = buf(.3); mix(o, click(r, [[0, 1250 + r() * 200, .8], [.04, 2100, .5]]), 0, 1); mix(o, filt(cloth(r, .08, 2600), 'hp', 900), .02, .25); return finish(o, .6); };
const breakOpen = r => { const o = buf(1.2); mix(o, click(r, [[0, 900, 1], [.03, 1700, .6]]), 0, 1); mix(o, grains(.4, r, 2, i => [.18 + i * .05, modal(.3, [[720 + r() * 200, .05, .9], [1650, .03, .4]], r, .05), .4]), 0, 1); mix(o, click(r, [[0, 1300, .8]]), .7, .6); mix(o, click(r, [[0, 800, 1], [.02, 2200, .6]]), 1.0, 1); return finish(o, .7); };
/** a club or wrench meeting bone: the ring carries far */
const clang = r => { const o = buf(.9); mix(o, flesh(r), 0, .6); mix(o, modal(.85, [[880 + r() * 500, .14, .7], [2210 + r() * 600, .08, .45], [3900 + r() * 500, .05, .25]], r, .03), .004, .8); return finish(o, .8); };
const many = (n, f) => Array.from({ length: n }, (_, k) => r => f(r, k));
/** name -> list of variants (functions of a random source) */
export const RECIPES = {
  ...Object.fromEntries(Object.keys(SURF).map(k => [`step_${k}`, many(5, r => step(r, k))])),
  pistol: many(4, r => gun(r, { body: 120, thump: .8, blast: .045, dur: .4, bright: 6200 })), rifle: many(4, r => gun(r, { crack: 1.5, body: 82, thump: 1.25, blast: .085, dur: .7, bright: 5200, action: .1 })), shotgun: many(3, r => gun(r, { crack: .8, body: 64, thump: 1.7, blast: .11, dur: .8, bright: 3600, action: .1 })),
  tail_small: many(1, r => tail(r, { s: 2.2, bright: 1700, body: 90 })), tail_big: many(2, r => tail(r, { s: 3.4, bright: 1300, body: 62 })),
  pistol_suppressed: many(2, r => suppressed(r, false)), rifle_suppressed: many(2, r => suppressed(r, true)), bow: many(2, bow), explosion: many(1, boom),
  rimfire: many(3, rimfire), rimfire_suppressed: many(2, r => finish(filt(suppressed(r, false), 'hp', 500), .5)), nailgun: many(3, nailgun), crossbow: many(2, xbow),
  revolver: many(4, r => gun(r, { crack: 1.25, body: 104, thump: 1.1, blast: .07, dur: .6, bright: 5600, action: .08 })), smg: many(4, r => gun(r, { body: 128, thump: .7, blast: .035, dur: .3, bright: 6600, action: .1 })), smg_suppressed: many(2, r => suppressed(r, false)),
  coach: many(3, r => gun(r, { crack: .9, body: 56, thump: 2, blast: .13, dur: .95, bright: 3300, action: .05 })), lever: many(4, r => gun(r, { crack: 1.3, body: 90, thump: 1.15, blast: .075, dur: .65, bright: 5000, action: .05 })),
  rifle_heavy: many(4, r => gun(r, { crack: 1.6, body: 74, thump: 1.45, blast: .095, dur: .75, bright: 4800, action: .12 })), rifle_heavy_suppressed: many(2, r => suppressed(r, true)),
  pump: many(2, pump), lever_action: many(2, lever), shell_in: many(3, shellIn), break_open: many(2, breakOpen), blade: many(3, r => whoosh(r, .17, 900, 3200, 1.8)), melee_heavy: many(3, r => whoosh(r, .42, 240, 1000, 1.2)), clang: many(3, clang),
  glass: many(3, r => glass(r)), door: [r => creak(r, true), r => creak(r, false)], door_bash: many(4, r => thud(r, .9)), chop: many(4, chop), tree_fall: many(1, treefall), hammer: many(4, hammer), metal: many(3, r => metal(r, 380 + r() * 300)), tin_alarm: many(2, tins), splinter: many(2, r => glass(r, 0) && finish(mix(thud(r, 1), grains(.5, r, 26, () => [r() * .3, env(filt(noise(.02, r), 'bp', 800 + r() * 2200, 1.6), .0004, .005), .6]), 0, 1))),
  melee: many(3, swish), hit: many(4, flesh), body_fall: many(3, body), loot: many(3, r => cloth(r)), place: many(2, r => thud(r, .4)), land: many(2, r => finish(mix(step(r, 'dirt', 1.6), body(r), 0, .5), .85)), vault: many(2, r => finish(mix(cloth(r, .5, 1900), step(r, 'wood'), .32, .8), .7)),
  reload: many(2, reload), bolt: many(2, bolt), dry: many(2, r => click(r, [[0, 1900, 1]])), pin: many(1, r => click(r, [[0, 3100, 1], [.05, 2200, .7]])), eat: many(2, crunch), drink: many(2, gulp), bandage: many(1, r => cloth(r, 1.1, 3000, 2)), light: many(1, r => click(r, [[0, 2600, 1], [.02, 1700, .5]])),
  z_idle: many(8, groan), z_alert: many(5, snarl), z_scream: many(5, scream), z_attack: many(5, bite), z_die: many(4, gurgle),
  breath_in: many(2, r => breath(r, true)), breath_out: many(2, r => breath(r, false)), heart: many(1, beat), hurt: many(3, r => finish(voice(r, { s: .38, f0: t => 165 * (1.2 - .5 * t), from: 'a', to: 'o', breath: .7, fry: .1, rough: .12, grit: 2, amp: t => Math.min(1, t * 20) * (1 - t) ** 1.3 }), .7)),
  swing_light: many(4, r => whoosh(r, .17, 700, 2600, 1.6)), swing_heavy: many(4, r => whoosh(r, .42, 260, 1100, 1.2)), swing_mid: many(4, r => whoosh(r, .28, 420, 1700, 1.4)),
  impact_hard: many(5, impactHard), impact_wood: many(4, impactWood), impact_metal: many(4, impactMetal), impact_dirt: many(4, impactDirt), ricochet: many(3, ricochet), whizz: many(4, whizz),
  hit_tick: many(2, r => tick(r, 2300 + r() * 200)), hit_kill: many(1, killTick), smack: many(4, smack), brass: many(4, brass), shell_case: many(2, shellCase), gear: many(4, gear),
  pencil: many(3, pencil), page: many(3, page), chirp: many(8, chirp), crow: many(2, crow), toll: many(3, toll),
  'loop:generator': many(1, engine), 'loop:sawmill': many(1, saw), 'loop:car_alarm': many(1, alarm), 'loop:noisemaker': many(1, ring), 'loop:radio': many(1, radio), 'loop:heli': many(1, heliL), 'loop:flare': many(1, flareL), crate_pry: many(3, pry), herd: many(2, herd), 'loop:fire': many(1, fireL),
  'loop:wind': many(1, windL), 'loop:rain': many(1, rainL), 'loop:city': many(1, cityL), 'loop:forest': many(1, forestL), 'loop:rumble': many(1, rumbleL), 'loop:trample': many(1, trampleL),
  'loop:horde_far': many(1, r => crowd(r, 9, 34, (q, i) => groan(q, i), 700)), 'loop:horde_mid': many(1, r => crowd(r, 8, 46, (q, i) => i % 3 ? groan(q, i) : snarl(q), 2600)), 'loop:horde_near': many(1, r => crowd(r, 7, 62, (q, i) => i % 5 === 0 ? scream(q, i) : i % 2 ? snarl(q) : groan(q, i), 0)),
  'loop:dread0': many(1, r => dread(r, 0)), 'loop:dread1': many(1, r => dread(r, 1)), 'loop:dread2': many(1, r => dread(r, 2)),
};
export function render(name, variant, seed = 1) { let h = seed + variant * 7919; for (const c of name) h = Math.imul(h ^ c.charCodeAt(0), 16777619); return RECIPES[name][variant](rngOf(h)); }
/** level and spectrum summary used by the tests */
export function analyse(b) {
  let bad = 0, sum = 0, dc = 0, jump = 0; for (let i = 0; i < b.length; i++) { const v = b[i]; if (!Number.isFinite(v)) bad++; sum += v * v; dc += v; if (i) jump = Math.max(jump, Math.abs(v - b[i - 1])); }
  const band = (lo, hi) => { const a = new Biquad('hp', lo), c = new Biquad('lp', hi); let e = 0; for (const v of b) { const y = c.run(a.run(v)); e += y * y; } return e; }; const L = band(20, 250), M = band(250, 2000), H = band(2000, 12000), T = L + M + H || 1;
  return { seconds: b.length / SR, peak: peakOf(b), rms: Math.sqrt(sum / b.length), dc: dc / b.length, bad, low: L / T, mid: M / T, high: H / T, seam: Math.abs(b[0] - b[b.length - 1]), jump };
}
