// The deadfall: set, sprung by the dead, set again by hand.
import { test } from 'node:test'; import assert from 'node:assert/strict';
import { makeSim, run, spawn, teleport, flat } from '../server/game/testkit.mjs'; import { Horde } from '../server/sim/horde.js'; import { World } from '../shared/world.js'; import { ZS } from '../shared/constants.js';
const F = flat(makeSim(), 100, 535, 9);
const ok = e => assert.equal(e, null);
const make = (place, data = null) => makeSim({ data, Horde: class extends Horde { constructor(w, o) { super(w, { ...o, place }); } } });
const build = sim => { const p = spawn(sim, 'Ann'); teleport(sim, p, F.wx - 6, F.wz); const r = sim.structs.create('deadfall', F.x, F.z, sim.world.groundCell(F.wx, F.wz), 0, p.id, { done: 1 }); assert.ok(r.s, r.err); return { p, s: r.s }; };

test('one of the dead walking under it brings the log down once, and a hand sets it again', () => {
  const sim = make([{ x: F.wx, z: F.wz, type: 0 }]), { p, s } = build(sim), h = sim.horde; assert.equal(s.on, true); assert.match(sim.structs.reset(p, s), /already/);
  run(sim, 1); assert.equal(s.on, false, 'sprung'); assert.equal(h.state[0], ZS.DEAD, 'and it killed'); assert.ok(sim.sent.some(m => m.t === 'struct' && m.on === false));
  teleport(sim, p, F.wx - 1.5, F.wz); ok(sim.structs.interact(p, s.id)); assert.equal(s.on, true); run(sim, 1); assert.equal(s.on, true, 'the dead one does not set it off again');
});
test('it waits while nothing is under it, and stays as it was across a restart', () => {
  const sim = make([{ x: F.wx + 9, z: F.wz + 9, type: 0 }]), { s } = build(sim); run(sim, 1); assert.equal(s.on, true); s.on = false; const back = make([], JSON.parse(JSON.stringify(sim.serialize()))); assert.equal(back.structs.all.get(s.id).on, false);
});
