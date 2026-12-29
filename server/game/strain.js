// How much weight each piece of timber is holding up. Server only: what gives way under it falls by the usual rules,
// so nothing here is needed to predict where a piece may go.
//
// Weight runs downward. Every piece passes its own weight, and whatever rests on it, to the lower pieces holding it, in
// equal shares; soil and masonry take a share too. One pass over what is joined together (a sort and a walk), so the cost
// follows the size of the build that changed, not of the world.
import { mass } from '../../shared/timber.js';

/** what a piece can hold besides itself, in sixteenths of a log (a whole log weighs 16) */
export const CAP = { post: 400, beam: 240, board: 120, bedded: 960 };
/** strained past this share of its capacity, a piece groans; past all of it, it starts to give */
export const GROAN = .8;

/** bedded along most of its length, on the ground or on the course below: it is crushed, not bent */
function bedded(p) {
  if (Array.isArray(p.earth) && p.earth[1] - p.earth[0] > .7) return true;
  for (const c of p.on.values()) if (c.s[1] - c.s[0] > .7) return true;
  return false;
}

/** how high a piece sits: a post by its foot, anything else by its middle */
const level = p => p.up ? Math.min(p.a[1], p.b[1]) : (p.a[1] + p.b[1]) / 2;

export function capacity(p, full) {
  if (p.k === 'door') return Infinity;
  const whole = p.up ? CAP.post : bedded(p) ? CAP.bedded : p.k === 'plank' ? CAP.board : CAP.beam;
  return whole * (p.rf ? 2 : 1) * (.4 + .6 * Math.min(1, p.hp / full)); // a battered piece holds less
}

/** everything joined to `ids`, and what each of those holds: a Map of piece -> weight carried */
export function weigh(pieces, ids) {
  const joined = new Set(), queue = [];
  const take = id => { const p = pieces.get(id); if (p && p.ok && !joined.has(p)) { joined.add(p); queue.push(p); } };
  for (const id of ids) take(id);
  while (queue.length) { const p = queue.pop(); for (const id of p.on.keys()) take(id); for (const id of p.under) take(id); }
  // highest first, so a piece has all its own load before it hands it on. A support is always lower than what it holds,
  // so nothing can hand weight round in a circle
  const order = [...joined].sort((p, q) => level(q) - level(p)), carried = new Map(order.map(p => [p, 0]));
  for (const p of order) {
    if (p.earth === true) continue; // it stands on the ground itself: everything goes straight down
    const below = [];
    for (const id of p.on.keys()) { const q = pieces.get(id); if (q && carried.has(q) && level(q) < level(p) - .02) below.push(q); }
    const share = (mass(p) + carried.get(p)) / (below.length + (p.earth ? 1 : 0) || 1);
    for (const q of below) carried.set(q, carried.get(q) + share);
  }
  return carried;
}
