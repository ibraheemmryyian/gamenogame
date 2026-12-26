// Slot grids shared by pack, containers and trade: pointer drag, right-click to split, double-click for the main action,
// and the same by keyboard (Enter lifts and puts down).
import { h } from './dom.js';
import { icon } from './icons.js';
import { ITEMS } from '../../../shared/items.js';
import { tierOf, condOf, RARITY } from '../../../shared/loot.js';

export class SlotGrids {
  constructor({ root, onDrop, onSelect, onMain, onSplit }) { Object.assign(this, { root, onDrop, onSelect, onMain, onSplit }); this.lift = null; this.drag = null; }
  /** group: name of the container this slot belongs to */
  slot(group, i, s, { cls = '', label = '', worth } = {}) {
    const d = s && ITEMS[s[0]], t = s ? tierOf(s[0]) : 0, c = d?.wear ? condOf(s[2]) : 100, el = h('div.slot', { class: `${cls}${s ? '' : ' void'}${t ? ' r' + t : ''}`, tabindex: '0', role: 'button', 'data-g': group, 'data-i': i, 'aria-label': s ? `${d?.name || s[0]}, ${s[1]}${t ? ', ' + RARITY[t].toLowerCase() : ''}${c < 100 ? `, condition ${Math.round(c)}%` : ''}${label ? ', ' + label : ''}` : 'Empty', title: d?.name || null }, s && icon(s[0]), s && s[1] > 1 && h('span.n.num', {}, s[1]), s?.[2]?.mag > 0 && h('span.n.num', {}, s[2].mag), s?.[2]?.sup && !worth && h('span.sup', {}, 'sup'), s && worth !== undefined && h('span.worth.num', {}, worth >= 10 ? Math.round(worth) : +worth.toFixed(1)), c < 100 && h('i.cond', { class: c <= 0 ? 'gone' : c < 25 ? 'low' : '', style: { '--c': (c / 100).toFixed(3) } }));
    el.addEventListener('pointerdown', e => { if (!s) return; if (e.button === 2) { this.onSplit?.(group, i); return; } if (e.button) return; if (e.shiftKey) { this.onMain?.(group, i, true); return; } this.onSelect?.(group, i); this._start(e, group, i, s); });
    el.addEventListener('contextmenu', e => e.preventDefault()); el.addEventListener('dblclick', () => s && this.onMain?.(group, i, false)); el.addEventListener('focus', () => { if (s && !this.drag && el.matches(':focus-visible')) this.onSelect?.(group, i); });
    el.addEventListener('keydown', e => { if (e.key !== 'Enter' && e.key !== ' ') return; e.preventDefault(); e.stopPropagation(); if (this.lift) { const l = this.lift; this.lift = null; this.root.querySelectorAll('.slot.lift').forEach(q => q.classList.remove('lift')); if (l.group !== group || l.i !== i) this.onDrop(l, { group, i }); } else if (s) { this.lift = { group, i }; el.classList.add('lift'); } });
    return el;
  }
  _start(e, group, i, s) {
    const x0 = e.clientX, y0 = e.clientY; let ghost = null, over = null; const src = e.currentTarget;
    const move = ev => { if (!ghost) { if (Math.hypot(ev.clientX - x0, ev.clientY - y0) < 5) return; ghost = h('div.drag', {}, icon(s[0])); this.root.append(ghost); this.root.querySelector(`.slot[data-g="${group}"][data-i="${i}"]`)?.classList.add('lift'); this.drag = { group, i }; } ghost.style.transform = `translate(${ev.clientX}px, ${ev.clientY}px) translate(-50%, -50%)`; const t = document.elementFromPoint(ev.clientX, ev.clientY)?.closest('.slot'); if (t !== over) { over?.classList.remove('over'); over = t; over?.classList.add('over'); } };
    const end = ev => { removeEventListener('pointermove', move); removeEventListener('pointerup', end); removeEventListener('pointercancel', end); if (!ghost) return; ghost.remove(); over?.classList.remove('over'); this.drag = null; this.root.querySelectorAll('.slot.lift').forEach(q => q.classList.remove('lift')); if (ev.type === 'pointercancel') return; const at = document.elementFromPoint(ev.clientX, ev.clientY), t = at?.closest('.slot'); if (t) { const to = { group: t.dataset.g, i: +t.dataset.i }; if (to.group !== group || to.i !== i) this.onDrop({ group, i }, to); } else if (at && !at.closest('.book')) this.onDrop({ group, i }, null); };
    addEventListener('pointermove', move); addEventListener('pointerup', end); addEventListener('pointercancel', end);
  }
}
