// What the weather does on the server: rain and wind cover sound, fog and rain shorten sight, fires in the open go out,
// blood and tracks wash away, animals lie low. The numbers and the weather itself are in shared/weather.js.
import { BUILDABLES } from '../../shared/buildables.js';
import { weatherAt, preset, carry, sight, wash, DOUSE } from '../../shared/weather.js';
import { hyp } from './util.js';

export class Weather {
  constructor(sim) { this.sim = sim; this.forced = null; this.acc = 0; this.now = null; this.look(); }
  /** hold one kind of weather, or null to let it run; tests use it */
  hold(kind) { this.forced = kind ? preset(kind) : null; this.look(); }
  look() { const s = this.sim; this.now = this.forced || weatherAt(s.seed, s.day, s.hour); this.carry = carry(this.now); this.sight = sight(this.now); this.wash = wash(this.now); return this.now; }
  /** a roof over this spot: indoors, or under a shelter somebody built */
  covered(x, z, node = -1) {
    const w = this.sim.world; if (node >= 0 && w.bOf[node] >= 0) return true; if (w.bOf[w.groundCell(x, z)] >= 0) return true;
    for (const s of this.sim.structs.all.values()) if (s.def === 'shelter' && this.sim.structs.complete(s)) { const c = this.sim.structs.pos(s); if (hyp(c.x, c.z, x, z) < 2.4) return true; } return false;
  }
  /** too wet for an open fire there? */
  douses(x, z, node) { return this.now.rain >= DOUSE && !this.covered(x, z, node); }
  tick(dt) {
    if ((this.acc += dt) < 2) return; const step = this.acc; this.acc = 0; this.look(); const sim = this.sim, S = sim.structs;
    if (this.now.rain >= DOUSE) for (const s of S.all.values()) if (s.on && BUILDABLES[s.def].cook) { const c = S.pos(s); if (this.douses(c.x, c.z, s.node)) { s.on = false; S.send(s); sim.wild.cry('fire_hiss', c.x, s.y + .2, c.z); } }
    if (this.wash > 1.3) for (const T of sim.wild.traces.values()) if ((T.kind === 'blood' || T.kind === 'track') && T.until) T.until -= step * (this.wash - 1);
  }
}
