// Combat rules only the Unreal client asks for. Each request carries `v: 2` (or `block` in its state), which the web client
// never sends, so the web game plays as it did: bullets through thin wood and bodies, where a hit landed, blocking, shoving,
// and tired arms that swing slower instead of refusing. The Unreal numbers are in unreal/Source/Z1/Player/Rules.
import { HALF, EDGE } from '../../shared/constants.js';
import { ANIM } from '../../shared/protocol.js';

/** how much thin cover a round can spend: a wooden door costs 1, a wall inside a house 2 */
export const POWER = { pistol: 1, shotgun: 1, carbine: 2, rifle: 3 };
/** how many bodies a round goes on through after the first */
export const THROUGH = { carbine: 1, rifle: 2 };
export const THROUGH_BODY = .65;
export const BLOCK = { cost: 6, per: .35, keep: .3, facing: .25, regen: .4 };
export const SHOVE = { stamina: 14, rate: .9, reach: 1.9, cone: .9, dmg: 3, knock: 2, stagger: .8 };
export const WEARY = 30;

/** Messages arrive bunched on a bad line. An Unreal client's next shot or swing may run this far ahead of its turn: the
 *  turns themselves still move on by the weapon's own time, so nobody fires faster over any stretch longer than this. */
export const SLACK = .35;
export const MAX_REWIND = .45;
/** too soon? `next` is the turn, `unreal` widens the allowance from `tolerance` to SLACK */
export const early = (next, now, unreal, tolerance) => now < (next || 0) - (unreal ? SLACK : tolerance);
/** how far back to look for the bodies: what the client says it was drawing, within reason; else the usual guess */
export const rewind = (sim, at, usual) => typeof at === 'number' ? Math.min(MAX_REWIND, Math.max(0, sim.time - at)) : usual;

const COST = { wall_log: null, wall_metal: null, wall_scrap: null, wall_plank: 1.5, gate: null, barricade: 1 };

/** what stands where this ray stopped: the price of going through it, or null if nothing goes through */
export function coverCost(sim, x, y, z, dx, dy, dz) {
  const w = sim.world, len = Math.hypot(dx, dy, dz) || 1;
  if (w.timber !== null) { // planks and plank doors are thin, logs are not
    const h = w.timber.hit(x - dx / len * .1, y - dy / len * .1, z - dz / len * .1, x + dx / len * .1, y + dy / len * .1, z + dz / len * .1);
    if (h) return h.p.k === 'plank' || h.p.k === 'door' ? 1 : null;
  }
  const gx = x + HALF, gz = z + HALF, ex = Math.abs(gx - Math.round(gx)), ez = Math.abs(gz - Math.round(gz));
  if (Math.min(ex, ez) > .02) return null; // a floor or the ground, not a wall
  const alongX = ex < ez, d = alongX ? (dx > 0 ? 1 : 3) : dz > 0 ? 2 : 0;
  const nearX = alongX ? Math.round(gx) - (dx > 0 ? 1 : 0) : Math.floor(gx), nearZ = alongX ? Math.floor(gz) : Math.round(gz) - (dz > 0 ? 1 : 0);
  const n = w._nodeAtAir(nearX, nearZ, y), m = w._nodeAtAir(nearX + (alongX ? Math.sign(dx) : 0), nearZ + (alongX ? 0 : Math.sign(dz)), y);
  // a building's own side of the edge is the true one (see world.raycast)
  const inN = n >= 0 && w.bOf[n] >= 0, inM = m >= 0 && w.bOf[m] >= 0;
  const node = inN ? n : inM ? m : n, dir = inN || !inM ? d : (d + 2) % 4;
  if (node < 0) return null;
  const k = w.edge(node, dir);
  if (k === EDGE.DOOR) return 1;
  if (k === EDGE.STRUCT) { const s = sim.structs.edgeOf.get(sim.ekey(node, dir)); return s ? COST[s.def] ?? null : null; }
  if (k === EDGE.WALL || k === EDGE.WINDOW) return inN && inM && w.bOf[n] === w.bOf[m] ? 2 : null; // brick outer walls stop everything
  return null;
}

export const zoneOf = (head, above, low = .8) => head ? 'head' : above < low ? 'legs' : 'body';

/** may this person raise a guard: bare hands or something to parry with */
export const canBlock = (item) => !item || item.kind === 'melee';

/** a blow, a bite or a claw from in front, against a raised guard: most of it is taken on the arms. Returns the damage left */
export function blocked(sim, a, dmg, dx, dz) {
  if (!a.block || !(dx || dz)) return dmg;
  if (-(Math.sin(a.yaw) * dx + Math.cos(a.yaw) * dz) < BLOCK.facing) return dmg; // it came from the side or behind
  const cost = BLOCK.cost + dmg * BLOCK.per;
  if (a.stamina < cost * .5) return dmg; // too spent to hold it up
  a.stamina = Math.max(0, a.stamina - cost); a.blockedAt = sim.time;
  sim.out.to(a.id, { t: 'blocked', dmg: Math.round(dmg), dx: +dx.toFixed(2), dz: +dz.toFixed(2) });
  return dmg * BLOCK.keep;
}

/** how much of a swing is left when the arms are tired: {power, slow} multiply the damage and the time until the next */
export function weary(stamina) {
  const k = Math.min(1, Math.max(0, stamina / WEARY));
  return { power: .6 + .4 * k, slow: 1.35 - .35 * k };
}

/** push away whatever is close in front: hardly hurts, buys room */
export function shove(combat, a, yaw) {
  const sim = combat.sim, h = sim.horde, now = sim.clock();
  if (early(a.nextSwing, now, true, 0) || a.busy) return null;
  const spent = a.stamina < SHOVE.stamina * .5;
  a.nextSwing = Math.max(now, a.nextSwing || 0) + SHOVE.rate * (spent ? 1.5 : 1); a.stamina = Math.max(0, a.stamina - SHOVE.stamina); a.yaw = yaw;
  combat.anim(a, ANIM.MELEE, .35); sim.out.near(a.x, a.z, 90, { t: 'swing', id: a.id, shove: true });
  const near = (x, y, z) => { const d = Math.hypot(x - a.x, z - a.z), dir = Math.atan2(x - a.x, z - a.z); return Math.abs(y - a.y) < 1.6 && d < SHOVE.reach && (d < .6 || Math.abs(Math.atan2(Math.sin(dir - yaw), Math.cos(dir - yaw))) < SHOVE.cone) && sim.sees(a.x, a.y + 1.3, a.z, x, y + 1.1, z) ? dir : null; };
  const list = [];
  h.queryRadius(a.x, a.z, SHOVE.reach, i => { if (h.state[i] === 9) return; const dir = near(h.x[i], h.y[i], h.z[i]); if (dir !== null) list.push({ i, dir }); });
  for (const e of list) h.damage(e.i, spent ? 1 : SHOVE.dmg, { from: a.id, knock: spent ? 1 : SHOVE.knock, dirX: Math.sin(e.dir), dirZ: Math.cos(e.dir) });
  let hit = list.length;
  for (const b of [...sim.actors.values()]) {
    if (b === a || !b.alive) continue; const dir = near(b.x, b.y, b.z); if (dir === null) continue; hit++;
    combat.hurt(b, SHOVE.dmg, { by: a.id, kind: 'melee', dx: Math.sin(dir), dz: Math.cos(dir) }); b.nextSwing = Math.max(b.nextSwing || 0, now + SHOVE.stagger);
  }
  if (hit) combat._mark(a, { melee: true, kill: false });
  sim.noise(a.x, a.y + 1, a.z, 'melee', { by: a.id, node: a.node });
  return null;
}
