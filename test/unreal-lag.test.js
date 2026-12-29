// The Unreal combat rules over a bad line: 80, 150 and 250 ms there and back, with loss. A websocket loses nothing, so a lost
// packet shows as a stall (the resend) with everything behind it arriving in a bunch.
import { test } from 'node:test'; import assert from 'node:assert/strict';
import { makeSim, run, spawn, teleport, give, flat } from '../server/game/testkit.mjs'; import { eyeY } from '../server/game/combat.js';
import { SLACK, MAX_REWIND } from '../server/game/unrealfeel.js';
import { RNG } from '../shared/rng.js';

const sim = makeSim(), F = flat(sim, 100, 535, 10), P = spawn(sim, 'Cal'), Q = spawn(sim, 'Dee');
let T = 1000; sim.clock = () => T;
const LINES = [[80, .02], [150, .05], [250, .08]];

const reset = () => { sim.horde.state.fill(9); sim.sent.length = 0; teleport(sim, P, F.wx, F.wz); teleport(sim, Q, F.wx + 9, F.wz - 9); for (const a of [P, Q]) { a.hp = 100; a.stamina = 100; a.busy = a.reload = null; a.nextFire = a.nextSwing = 0; a.bleed = 0; a.alive = true; sim.actors.set(a.id, a); } };
const hold = (a, id, meta) => { a.inv.fill(null); give(a, [id, 1, meta]); a.slot = a.inv.findIndex(s => s?.[0] === id); return a.inv[a.slot]; };

/** send times -> arrival times, in order, with resends stalling the line */
function arrivals(sends, rtt, loss, seed) {
  const r = new RNG(seed); let last = 0;
  return sends.map(t => { let d = rtt / 2000 * (.85 + .3 * r.next()); if (r.next() < loss) d += rtt / 1000 + .05; const at = Math.max(last, t + d); last = at; return at; });
}
/** run the server at 20 Hz while handing it messages at their own arrival times; `move(t)` places people each step */
function play(events, until, move) {
  const start = T; let i = 0, tick = start;
  while (T < start + until) {
    const nextTick = tick + .05, ev = events[i];
    if (ev && start + ev.at <= nextTick) { T = Math.max(T, start + ev.at); ev.run(T - start); i++; continue; }
    T = tick = nextTick; if (move) move(T - start); sim.tick(.05);
  }
}

test('a full burst is not thinned out by jitter, and nobody fires faster than the gun', () => {
  for (const [rtt, loss] of LINES) {
    reset(); const it = hold(P, 'carbine', { mag: 30 }); const gap = 60 / 680, frame = 1 / 60, sends = [];
    for (let t = 0, next = 0; sends.length < 25; t += frame) if (t >= next) { sends.push(t); next = t + gap; }
    for (const [v, floor] of [[2, 24], [undefined, 0]]) {
      it[2].mag = 30; P.nextFire = 0;
      const at = arrivals(sends, rtt, loss, rtt);
      play(at.map(a => ({ at: a, run: () => sim.combat.fire(P, { o: [P.x, eyeY(P), P.z], d: [0, 1, 0], seed: 1, v }) })), 4);
      const landed = 30 - it[2].mag;
      console.log(`  ${rtt} ms, ${loss * 100}% lost: ${landed} of 25 shots counted${v ? '' : ' (web rules)'}`);
      assert.ok(landed >= floor, `${rtt} ms: ${landed}`);
    }
  }
  reset(); const it = hold(P, 'pistol', { mag: 15 }); const gap = 60 / 320;
  play(Array.from({ length: 200 }, (_, k) => ({ at: k * .01, run: () => sim.combat.fire(P, { o: [P.x, eyeY(P), P.z], d: [0, 1, 0], seed: 1, v: 2 }) })), 2);
  const fired = 15 - it[2].mag; assert.ok(fired <= Math.floor((2 + SLACK) / gap) + 1, `${fired} in two seconds`);
});

test('queued swings and shoves arrive whole, and spam is refused', () => {
  for (const [rtt, loss] of LINES) {
    reset(); hold(P, 'machete'); const sends = Array.from({ length: 8 }, (_, k) => k * .66);
    let swings = 0;
    play(arrivals(sends, rtt, loss, rtt + 1).map(a => ({ at: a, run: () => { P.stamina = 100; sim.sent.length = 0; sim.combat.melee(P, 0, 0, 1, true); swings += sim.sent.some(m => m.t === 'swing') ? 1 : 0; } })), 8);
    console.log(`  ${rtt} ms: ${swings} of 8 swings`); assert.ok(swings >= 7, `${rtt} ms: ${swings}`);
  }
  reset(); hold(P, 'machete'); let swings = 0, shoves = 0;
  play(Array.from({ length: 300 }, (_, k) => ({ at: k * .01, run: () => { P.stamina = 100; sim.sent.length = 0; if (k % 2) sim.combat.shove(P, 0); else sim.combat.melee(P, 0, 0, 1, true); if (sim.sent.some(m => m.t === 'swing')) k % 2 ? shoves++ : swings++; } })), 3);
  assert.ok(swings + shoves <= 7, `${swings} swings and ${shoves} shoves in three seconds`);
});

test('a shot at a running player is judged against what the shooter saw', () => {
  const speed = 4.6, z = 14; // metres a second across, metres away
  for (const [rtt, loss] of LINES) {
    const hits = [];
    for (const sendsAt of [false, true]) {
      reset(); const it = hold(P, 'rifle', { mag: 5 }); let n = 0;
      const where = t => -5 + speed * (t % 2.2);
      const events = [], r = new RNG(rtt); let onTime = 0; // shots whose packet was not held up for a resend
      for (let k = 0; k < 20; k++) {
        const shot = .8 + k * 2.2 + r.next(); // when the trigger is pulled
        const down = rtt / 2000, interp = .12, seen = shot - down - interp; // the runner the shooter sees
        const up = arrivals([shot], rtt, loss, 977 * k + rtt)[0] - shot; if (up + down + interp <= MAX_REWIND) onTime++;
        events.push({ at: shot + up, run: () => { it[2].mag = 5; P.nextFire = 0; const d = [where(seen), 1.1 - 1.62, z], l = Math.hypot(...d); const hp = Q.hp; sim.combat.fire(P, { o: [P.x, eyeY(P), P.z], d: d.map(q => q / l), seed: k, v: 2, at: sendsAt ? born + seen : undefined }); if (Q.hp < hp) n++; Q.hp = 100; Q.alive = true; sim.actors.set(Q.id, Q); } });
      }
      P.aim = true; P.speed = 0; const born = sim.time; // what the server clock read when the run began
      play(events, 46, t => { Q.x = F.wx + where(t); Q.z = F.wz + z; Q.hp = 100; });
      hits.push(n); if (sendsAt) assert.ok(n >= onTime - 1, `${rtt} ms: ${n} of ${onTime} shots that arrived in time`);
    }
    console.log(`  ${rtt} ms, running player at ${z} m: ${hits[0]} of 20 hit without the view time, ${hits[1]} with it`);
    assert.ok(hits[1] >= 16, `${rtt} ms: ${hits[1]}`);
    assert.ok(hits[1] >= hits[0]);
  }
});

test('nobody can rewind further than the limit', () => {
  reset(); hold(P, 'rifle', { mag: 5 }); Q.x = F.wx - 6; Q.z = F.wz + 10; run(sim, 1); Q.x = F.wx + 6; run(sim, 1);
  const d = [-6, 1.1 - 1.62, 10], l = Math.hypot(...d); P.nextFire = 0; P.aim = true; P.speed = 0;
  sim.combat.fire(P, { o: [P.x, eyeY(P), P.z], d: d.map(q => q / l), seed: 1, v: 2, at: sim.time - 5 }); assert.equal(Q.hp, 100, 'five seconds ago is not a thing to shoot at');
});
