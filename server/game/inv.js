// Inventory transactions. A container is a fixed-length array of null | [itemId, n, meta?].
// Every function either applies completely or reports exactly how much it moved: nothing is ever created or lost here.
import { ITEMS, MAX_WEIGHT } from '../../shared/items.js';
import { isCount } from './util.js';

export const SLOTS = 24;
export const empty = (n = SLOTS) => new Array(n).fill(null);
export const slotOk = (inv, i) => Number.isInteger(i) && i >= 0 && i < inv.length;
export const count = (inv, id) => { let n = 0; for (const s of inv) if (s && s[0] === id) n += s[1]; return n; };
export const weight = inv => { let w = 0; for (const s of inv) if (s) w += ITEMS[s[0]].weight * s[1]; return Math.round(w * 1000) / 1000; };
const mk = (id, n, meta) => meta ? [id, n, meta] : [id, n];
const newMeta = id => ITEMS[id].kind === 'weapon' ? { mag: 0 } : undefined;

/** Add up to n; returns the number that did NOT fit (space or weight). */
export function add(inv, id, n, meta, maxW = MAX_WEIGHT) {
  const def = ITEMS[id]; if (!def || !isCount(n)) return n;
  let left = n;
  if (Number.isFinite(maxW)) { const room = maxW - weight(inv); left = Math.min(n, Math.max(0, Math.floor(room / def.weight + 1e-6))); }
  const over = n - left;
  if (!meta && def.stack > 1) for (const s of inv) if (left && s && s[0] === id && !s[2] && s[1] < def.stack) { const k = Math.min(left, def.stack - s[1]); s[1] += k; left -= k; }
  for (let i = 0; i < inv.length && left; i++) if (!inv[i]) { const k = Math.min(left, def.stack); inv[i] = mk(id, k, meta ? { ...meta } : newMeta(id)); left -= k; }
  return left + over;
}
/** Remove exactly n of an item, or nothing. */
export function take(inv, id, n) {
  if (!isCount(n) || count(inv, id) < n) return false;
  for (let i = inv.length - 1; i >= 0 && n; i--) { const s = inv[i]; if (!s || s[0] !== id) continue; const k = Math.min(n, s[1]); s[1] -= k; n -= k; if (!s[1]) inv[i] = null; }
  return true;
}
/** Remove n from one slot; returns the removed stack or null if the request is impossible. */
export function takeAt(inv, i, n) {
  const s = slotOk(inv, i) ? inv[i] : null; if (!s || !isCount(n) || n > s[1]) return null;
  if (n === s[1]) { inv[i] = null; return s; }
  s[1] -= n; return mk(s[0], n, s[2] && { ...s[2] });
}
/** Drag between slots: merge, split or swap. */
export function move(inv, from, to, n) {
  if (!slotOk(inv, from) || !slotOk(inv, to) || from === to || !inv[from]) return false;
  const a = inv[from], b = inv[to], k = n === undefined ? a[1] : n; if (!isCount(k) || k > a[1]) return false;
  if (!b) { inv[to] = takeAt(inv, from, k); return true; }
  if (b[0] === a[0] && !a[2] && !b[2] && ITEMS[a[0]].stack > 1) {
    const m = Math.min(k, ITEMS[a[0]].stack - b[1]); if (!m) return false;
    b[1] += m; a[1] -= m; if (!a[1]) inv[from] = null; return true;
  }
  if (k !== a[1]) return false;
  inv[from] = b; inv[to] = a; return true;
}
/** Move n from a slot of `src` into `dst`; returns how many really moved. */
export function transfer(src, i, n, dst, maxW) {
  const s = slotOk(src, i) ? src[i] : null; if (!s || !isCount(n)) return 0;
  const want = Math.min(n, s[1]), left = add(dst, s[0], want, s[2], maxW), done = want - left;
  if (done) { s[1] -= done; if (!s[1]) src[i] = null; }
  return done;
}
export const clone = inv => inv.map(s => s && mk(s[0], s[1], s[2] && { ...s[2] }));
const assign = (inv, from) => { for (let i = 0; i < inv.length; i++) inv[i] = from[i]; };
/** Craft one recipe atomically. */
export function craft(inv, recipe, maxW = MAX_WEIGHT) {
  const c = clone(inv);
  for (const [id, n] of Object.entries(recipe.in)) if (!take(c, id, n)) return false;
  if (add(c, recipe.out[0], recipe.out[1], undefined, maxW)) return false;
  assign(inv, c); return true;
}
/** [[slot,n],...] with repeated slots summed; null if any entry is impossible. */
export function pick(inv, list) {
  const m = new Map();
  for (const e of list) { if (!Array.isArray(e) || !slotOk(inv, e[0]) || !isCount(e[1])) return null; m.set(e[0], (m.get(e[0]) || 0) + e[1]); }
  for (const [i, n] of m) if (!inv[i] || inv[i][1] < n) return null;
  return [...m];
}
/** Swap two selections between containers atomically. limits are carry weights. */
export function exchange(a, give, b, get, maxA = MAX_WEIGHT, maxB = Infinity) {
  const ga = pick(a, give), gb = pick(b, get); if (!ga || !gb) return false;
  const ca = clone(a), cb = clone(b), fromA = ga.map(([i, n]) => takeAt(ca, i, n)), fromB = gb.map(([i, n]) => takeAt(cb, i, n));
  for (const [id, n, meta] of fromA) if (add(cb, id, n, meta, maxB)) return false;
  for (const [id, n, meta] of fromB) if (add(ca, id, n, meta, maxA)) return false;
  assign(a, ca); assign(b, cb); return true;
}
/** Repair-free load check: throws on a corrupt container rather than quietly running with it. */
export function check(inv, where) {
  if (!Array.isArray(inv)) throw new Error(`bad inventory in ${where}`);
  for (const s of inv) if (s && (!ITEMS[s[0]] || !isCount(s[1]) || s[1] > ITEMS[s[0]].stack)) throw new Error(`bad stack ${JSON.stringify(s)} in ${where}`);
  return inv;
}
