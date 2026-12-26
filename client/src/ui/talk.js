// Talking and trading. Choices are numbered for the keyboard; locked ones say why.
import { h, fill, spatialNav } from './dom.js'; import { SlotGrids } from './slots.js'; import { ITEMS } from '../../../shared/items.js';

export class Talk {
  constructor(app) { this.app = app; this.el = h('div.talk', { role: 'dialog', 'aria-label': 'Conversation' }); this.open = false; }
  show(m) {
    this.open = true; this.npc = m.npc; const st = this.app.state, a = st.actors.get(m.npc), f = a?.faction && st.factions[a.faction]; this.choices = (m.choices || []).slice(0, 9);
    const who = [a?.role && a.role[0].toUpperCase() + a.role.slice(1), f?.name].filter(Boolean).join(', ') || m.role || ''; const leave = !this.choices.some(c => !c.locked && /^(leave|bye|end|close)/i.test(c.id));
    fill(this.el, h('div.in', {}, h('div', {}, h('h2', {}, m.name || a?.name || 'Stranger'), h('div.who', {}, who, f ? `${who ? '. ' : ''}They see you as ${(f.standing || 'a stranger').replace(/^stranger$/, 'a stranger')}` : ''), h('p.say', {}, m.text || '')),
      h('div.choices', {}, this.choices.map((c, i) => h('button.choice', { disabled: !!c.locked, onclick: () => this.pick(i) }, h('span.num', {}, i + 1), h('span', {}, c.text, c.locked && h('small', {}, typeof c.locked === 'string' ? c.locked : 'Not possible right now')))), leave && h('button.choice', { onclick: () => this.app.closeAll() }, h('span', {}, 'E'), h('span', {}, 'Leave')))));
    this.el.classList.add('on'); this.el.querySelector('.choice:not(:disabled)')?.focus({ focusVisible: false });
  }
  pick(i) { const c = this.choices[i]; if (!c || c.locked) return; this.app.sound('pencil'); this.app.send('dialog', { npc: this.npc, choice: c.id }); if (c.id === 'bye') { this.open = false; this.el.classList.remove('on'); this.app.closeAll(); } }
  key(e) { const d = /^Digit([1-9])$/.exec(e.code); if (d) { this.pick(d[1] - 1); return true; } if (e.code === 'KeyE') { this.app.closeAll(); return true; } return spatialNav(this.el, e.key); }
  /** walking away counts as saying goodbye: it frees them to go back to work */
  close() { if (this.open) this.app.send('dialog', { npc: this.npc, choice: 'bye' }); this.hide(); }
  hide() { this.open = false; this.el.classList.remove('on'); }
}

export class Trade {
  constructor(app) {
    this.app = app; this.open = false; this.give = new Map(); this.take = new Map(); this.el = h('div.scrim.trade', { role: 'dialog', 'aria-label': 'Trade' });
    const flip = (g, i, all) => { const m = g === 'inv' ? this.give : this.take, s = this._list(g)[i]; if (!s) return; const have = m.get(i) || 0; if (have >= s[1]) m.delete(i); else m.set(i, all ? s[1] : have + Math.max(1, Math.ceil(s[1] / 10))); if ((m.get(i) || 0) > s[1]) m.set(i, s[1]); this.draw(); };
    this.grids = new SlotGrids({ root: this.el, onSelect: (g, i) => { if (!this.el.querySelector(`.slot[data-g="${g}"][data-i="${i}"]`)?.matches(':focus-visible')) flip(g, i); }, onMain: (g, i) => flip(g, i, true), onSplit: (g, i) => { (g === 'inv' ? this.give : this.take).delete(i); this.draw(); }, onDrop: (a, b) => { if (b && b.group === a.group) return; const m = a.group === 'inv' ? this.give : this.take, s = this._list(a.group)[a.i]; if (s) m.set(a.i, s[1]); this.draw(); } });
  }
  _list(g) { return g === 'inv' ? this.app.state.you.inv : this.m.trade.stock; }
  show(m) {
    // stock entries are [item, n, price, meta]; empty and not-for-sale slots are null but keep their index
    const raw = m.trade.stock || []; m.trade.stock = raw.map(s => s && [s[0], s[1], s[3] || null]); m.trade.price = raw.map(s => s ? +s[2] || 0 : 0);
    const again = this.open && this.npc === m.npc; this.m = m; this.npc = m.npc; this.open = true; if (!again) { this.give.clear(); this.take.clear(); } this.el.classList.add('on'); this.draw(); if (!again) this.el.querySelector('.slot:not(.void)')?.focus({ focusVisible: false }); }
  /** worth of a pile at the prices this person offers you */
  worth(side) { const t = this.m.trade, inv = this.app.state.you.inv; let v = 0; for (const [i, n] of this[side]) v += side === 'give' ? (t.buy?.[inv[i]?.[0]] || 0) * n : t.price[i] * n; return v; }
  draw() {
    if (!this.open) return; const st = this.app.state, t = this.m.trade, a = document.activeElement, key = a?.dataset?.g ? `.slot[data-g="${a.dataset.g}"][data-i="${a.dataset.i}"]` : null, vis = a?.matches?.(':focus-visible'); for (const [m, l] of [[this.give, st.you.inv], [this.take, t.stock]]) for (const [i, n] of m) { if (!l[i]) m.delete(i); else if (n > l[i][1]) m.set(i, l[i][1]); }
    const cells = (g, l, m) => l.map((s, i) => { if (!s && g === 'box') return null; const e = this.grids.slot(g, i, s, { cls: m.has(i) ? 'offer' : '', worth: g === 'inv' ? t.buy?.[s?.[0]] : t.price[i], label: m.has(i) ? `${m.get(i)} offered` : '' }); if (m.has(i)) { e.querySelector('.n')?.remove(); e.append(h('span.n.num', {}, `${m.get(i)} of ${s[1]}`)); } return e; });
    const names = (m, l) => [...m].map(([i, n]) => `${n} ${ITEMS[l[i][0]]?.name || l[i][0]}`).join(', '), g = this.worth('give'), k = this.worth('take'), credit = t.credit || 0, short = g + credit + 1e-6 < k, any = this.give.size || this.take.size;
    const say = !any ? 'Click what you want, and what you will give for it. Each click adds more, right-click clears.' : [this.take.size ? `You take ${names(this.take, t.stock)}` : 'You take nothing', this.give.size ? ` for ${names(this.give, st.you.inv)}.` : '.'].join('');
    fill(this.el, h('div.book', {}, h('div.tabs'), h('div.leafs', {}, h('div.spread', {}, h('div.page', {}, h('div.head', {}, h('h2', {}, 'Your pack')), h('div.scroll', {}, h('div.slots', {}, cells('inv', st.you.inv, this.give)))), h('div.page', {}, h('div.head', {}, h('h2', {}, `${this.m.name || 'Trader'} has`), h('span.num', {}, `Your credit: ${credit}`)), h('div.scroll', {}, t.stock.some(Boolean) ? h('div.slots', {}, cells('box', t.stock, this.take)) : h('p.empty', {}, 'Nothing left to trade today.'))),
      h('div.deal', {}, h('p', {}, say, any ? h('b', { class: short ? 'miss' : '' }, ` ${short ? `That is ${Math.ceil(k - g - credit)} short.` : k - g > .5 ? `${Math.ceil(k - g)} comes off your credit.` : g - k > .5 ? `${Math.floor(g - k)} goes on your credit.` : 'An even trade.'}`) : null), h('div.acts', {}, h('button.btn', { 'data-k': 'deal', disabled: !any || short, onclick: () => { this.app.send('trade', { npc: this.npc, give: [...this.give], take: [...this.take] }); this.give.clear(); this.take.clear(); } }, 'Offer the trade'), h('button.btn.quiet', { 'data-k': 'back', onclick: () => this.app.send('dialog', { npc: this.npc, choice: 'hello' }) }, 'Back to talking'), h('button.btn.quiet', { 'data-k': 'leave', onclick: () => this.app.closeAll() }, 'Leave')))))));
    if (key) this.el.querySelector(key)?.focus({ focusVisible: vis });
  }
  key(e) { return spatialNav(this.el, e.key); }
  close() { if (this.open) this.app.send('dialog', { npc: this.npc, choice: 'bye' }); this.hide(); }
  hide() { this.open = false; this.el.classList.remove('on'); }
}
