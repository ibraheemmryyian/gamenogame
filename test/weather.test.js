// The weather is the client's own, and it matters to everything that lives.
import { test } from 'node:test'; import assert from 'node:assert/strict';
import { makeSim, run, spawn, teleport } from '../server/game/testkit.mjs'; import { Horde } from '../server/sim/horde.js'; import { HALF, DAY_SECONDS, ZS } from '../shared/constants.js'; import { NOISE } from '../shared/noise.js';
import { WEATHERS, preset, weatherAt, pick, carry, sight } from '../shared/weather.js'; import { BIRD } from '../shared/wildlife.js';
const sent = (sim, t, f = () => true) => sim.sent.filter(m => m.t === t && f(m));

test('all kinds of weather come round, change slowly, and only bad weather gets in the way', () => {
  const seen = new Set(); for (let b = 0; b < 400; b++) seen.add(pick(1337, b)); assert.deepEqual([...seen].sort(), [...WEATHERS].sort()); let was = weatherAt(1337, 1, 0); for (let h = .02; h < 72; h += .02) { const w = weatherAt(1337, 1, h); for (const k of Object.keys(w)) assert.ok(Math.abs(w[k] - was[k]) < .06, `${k} at ${h}`); was = w; }
  for (const k of ['clear', 'cloudy']) { assert.equal(carry(preset(k)), 1); assert.equal(sight(preset(k)), 1); } assert.ok(carry(preset('storm')) < .6); assert.ok(sight(preset('fog')) < .6); assert.ok(carry(preset('fog')) > .95, 'fog hides you, it does not muffle you');
  const sim = makeSim({ weather: null }); assert.deepEqual(sim.weather.now, weatherAt(sim.seed, sim.day, sim.hour)); sim.time += DAY_SECONDS / 3; run(sim, 3); const now = weatherAt(sim.seed, sim.day, sim.hour); for (const k of Object.keys(now)) assert.ok(Math.abs(sim.weather.now[k] - now[k]) < .02, k);
});
test('rain covers a shot, and half as much of one fired indoors', () => {
  const heard = kind => { const sim = makeSim({ weather: kind }), b = sim.world.buildings[0], n = sim.world.bnode(b, 0, b.w >> 1, b.d >> 1); sim.noise(-700, 1, -33, 'rifle'); sim.noise(sim.world.worldX(n), 1, sim.world.worldZ(n), 'rifle', { node: n }); return sim.horde.heard.map(q => q.r); };
  const [a, b] = heard('clear'), [c, d] = heard('storm'); assert.equal(a, NOISE.rifle); assert.equal(b, NOISE.rifle); assert.ok(c < a * .6); assert.ok(d > c && d < b);
});
test('the dead see less far in fog', () => {
  const far = kind => { const sim = makeSim({ Horde, weather: kind }); return sim.weather.sight; }; assert.ok(far('fog') < far('clear') * .6); const sim = makeSim({ Horde, weather: 'fog' }); spawn(sim, 'Ann'); run(sim, .2); assert.equal(sim.horde.haze, sim.weather.sight);
});
test('an open fire goes out in the rain and cannot be lit; one under a roof burns on', () => {
  const sim = makeSim(), A = spawn(sim, 'Ann'); A.connected = true; const at = (x, z) => sim.structs.create('campfire', Math.floor(x + HALF), Math.floor(z + HALF), undefined, 0, A.id, { done: 1 }).s, f = at(A.x + 2, A.z), g = at(A.x - 6, A.z), c = sim.structs.pos(g); assert.ok(f.on && g.on);
  const real = sim.weather.covered.bind(sim.weather); sim.weather.covered = (x, z, n) => Math.hypot(x - c.x, z - c.z) < 1 || real(x, z, n); sim.weather.hold('rain'); run(sim, 3); assert.equal(f.on, false); assert.equal(g.on, true); assert.ok(sent(sim, 'sound', m => m.k === 'fire_hiss').length); assert.match(sim.structs.interact(A, f.id), /Too wet/); sim.weather.hold('clear'); assert.equal(sim.structs.interact(A, f.id), null); assert.ok(f.on);
});
test('blood washes away, birds sit it out, and you get nearer to a deer', () => {
  const left = kind => { const sim = makeSim({ weather: kind }); sim.wild.bleedOn(0, 0, 0, 1); let s = 0; while (sim.wild.traces.size && [...sim.wild.traces.values()].some(T => T.kind === 'blood') && s < 900) { run(sim, 5); s += 5; } return s; }; const dry = left('clear'), wet = left('storm'); assert.ok(wet < dry / 4, `${wet} s against ${dry} s`);
  const near = kind => makeSim({ weather: kind }).wild.keen(); assert.ok(near('storm') < near('clear') * .75);
});
test('people who live somewhere go in when it rains, and can tell you what is coming', () => {
  const sim = makeSim({ npcs: true }), a = sim.places.folk('blackwater')[0]; run(sim, 40); sim.weather.hold('storm'); run(sim, 90); assert.ok(sim.world.bOf[a.node] >= 0, 'indoors'); assert.ok(!a.failed);
  sim.weather.hold(null); let told = null; for (let k = 0; k < 40 && !told; k++) { sim.time += DAY_SECONDS / 8; const b = Math.floor((sim.day * 24 + sim.hour) / 3), next = pick(sim.seed, b + 1), l = sim.places.word(a); if (/^(?!.*It will rain by|.*storm by|.*Fog coming in by)/.test(l)) continue; told = l; assert.match(l, { rain: /It will rain by/, storm: /storm by/, fog: /Fog coming in by/ }[next]); } assert.ok(told);
});
