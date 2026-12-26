// World events: shared names and timings. The server runs them (server/game/events.js); clients draw and announce them.
// Wire: `event {E}` when one starts or changes, `eventGone {id}` when it is over, `events:[E]` in welcome.
// E = { id, kind, phase, name, text, x, y, z, r, ends, ...kind fields } (see docs/plans/2026-12-26-world-events.md)
export const EVENT = { DROP: 'drop', HERD: 'herd', TRUCE: 'truce', STASH: 'stash' };
export const EVENT_LABEL = { drop: 'Supply drop', herd: 'Herd', truce: 'Ceasefire', stash: 'Lockbox' };
/** seconds of prying, by kind, to open what an event leaves behind */
export const PRY_S = { drop: 6, stash: 8 };
/** how close you must stand to pry */
export const PRY_REACH = 2.4;
/** where a helicopter is along its legs, `at` seconds after the first leg began. legs: [{x0,z0,x1,z1,dur}] */
export function legPos(legs, at) {
  let t = Math.max(0, at);
  for (let i = 0; i < legs.length; i++) {
    const L = legs[i]; if (t <= L.dur || i === legs.length - 1) { const k = Math.min(1, t / L.dur); return { x: L.x0 + (L.x1 - L.x0) * k, z: L.z0 + (L.z1 - L.z0) * k, yaw: Math.atan2(L.x1 - L.x0, L.z1 - L.z0), leg: i, done: t >= L.dur && i === legs.length - 1 }; }
    t -= L.dur;
  }
  return null;
}
