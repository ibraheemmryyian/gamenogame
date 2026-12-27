// The field book: pack and crafting (or whatever you opened), building plans, the map, the journal.
import { h, fill, setText, spatialNav } from './dom.js';
import { icon } from './icons.js'; import { SlotGrids } from './slots.js'; import { PaperMap } from './map.js'; import { cap } from './hud.js';
import { ITEMS, MAX_WEIGHT } from '../../../shared/items.js'; import { BUILDABLES } from '../../../shared/buildables.js'; import { NOISE } from '../../../shared/noise.js';
import { CATEGORIES, TIER_TEXT, costLines, buildNoise, isBuilt, structCentre } from '../build.js';
import { weightOf, itemActions, itemFacts, sortedRecipes, split, clock, standingWord, plural, stripPos, roadView, skillView } from './logic.js';
import { tierOf } from '../../../shared/loot.js'; import { levelOf, KEEP_ON_DEATH } from '../../../shared/progress.js';

const TABS = [['pack', 'Pack', 'pack'], ['plans', 'Building', 'build'], ['map', 'Map', 'map'], ['journal', 'Journal', 'journal'], ['road', 'Road', 'road']];
const USE = { note: 'Read it', repair: 'Mend the weapon in your hand' };
const VERB = { use: 'Use', attach: 'Fit to the gun in your hand', hold: 'Take in hand', belt: 'Put on belt', split: 'Split in half', drop: 'Drop' };
export class Book {
  constructor(app) {
    this.app = app; this.tab = 'pack'; this.sel = null; this.cat = CATEGORIES[0].id; this.plan = CATEGORIES[0].items[0]; this.open = false; this.craftSel = 0;
    this.when = h('span.when.num'); this.tabEls = TABS.map(([id, name, act]) => h('button', { role: 'tab', 'aria-selected': 'false', onclick: () => this.show(id) }, name, h('small', {}, act === 'pack' ? 'Tab' : cap(act).textContent)));
    this.spread = h('div.spread'); this.el = h('div.scrim', { role: 'dialog', 'aria-label': 'Field book', onpointerdown: e => { if (e.target === this.el) app.closeAll(); } }, h('div.book', {}, h('div.tabs', { role: 'tablist' }, this.tabEls, this.when), h('div.leafs', {}, this.spread)));
    this.grids = new SlotGrids({ root: this.el, onDrop: (a, b) => this._drop(a, b), onSelect: (g, i) => this._select(g, i), onMain: (g, i, quick) => this._main(g, i, quick), onSplit: (g, i) => this._split(g, i) });
    this.map = null; this.notes = [];
  }
  show(tab) { if (this.tab !== tab || !this.open) this.app.sound('page'); this.tab = tab; this.open = true; this.el.classList.add('on'); this.grids.lift = null; this.build(); this._focus(); }
  _focus() { (this.el.querySelector('.spread button:not(:disabled), .spread .slot:not(.void)') || this.tabEls[0]).focus({ focusVisible: false }); }
  close() { this.open = false; this.el.classList.remove('on'); this.app.state.box = null; }
  /** state changed: redraw the open page, keeping focus and scroll */
  refresh() {
    if (!this.open || this.tab === 'map' || this.grids.drag) return; const a = document.activeElement, key = a?.dataset?.g ? `.slot[data-g="${a.dataset.g}"][data-i="${a.dataset.i}"]` : a?.dataset?.k ? `[data-k="${CSS.escape(a.dataset.k)}"]` : null, sc = [...this.el.querySelectorAll('.scroll')].map(e => e.scrollTop), vis = a?.matches?.(':focus-visible');
    this.build(); [...this.el.querySelectorAll('.scroll')].forEach((e, i) => { e.scrollTop = sc[i] || 0; }); if (key) this.el.querySelector(key)?.focus({ focusVisible: vis, preventScroll: true });
  }
  build() {
    const s = this.app.state; this.tabEls.forEach((e, i) => e.setAttribute('aria-selected', TABS[i][0] === this.tab)); this.tabEls[0].firstChild.textContent = 'Pack'; setText(this.when, `Day ${s.day}, ${clock(s.hour)}`);
    this.spread.className = `spread${this.tab === 'map' ? ' one' : ''}`; fill(this.spread, this[`_${this.tab}`]());
  }
  key(e) { // returns true when handled
    if (this.tab === 'map' && document.activeElement?.tagName !== 'INPUT' && e.key.startsWith('Arrow') && !e.shiftKey && this.map) { const d = { ArrowUp: [0, 60], ArrowDown: [0, -60], ArrowLeft: [60, 0], ArrowRight: [-60, 0] }[e.key]; this.map.pan(...d); this.drawMap(); return true; }
    return document.activeElement?.tagName !== 'INPUT' && spatialNav(this.el, e.key);
  }
  // ---- pack
  _item() { const s = this.app.state, q = this.sel; if (!q) return null; const inv = q.group === 'box' ? s.box?.store : s.you.inv; return inv?.[q.i] ? { ...q, s: inv[q.i] } : null; }
  _pack() {
    const st = this.app.state, inv = st.you.inv, w = weightOf(inv), it = this._item(), mk = (g, list, from, to) => list.slice(from, to).map((s, k) => this.grids.slot(g, from + k, s, { cls: `${it?.group === g && it.i === from + k ? 'sel' : ''}${g === 'inv' && from + k === st.you.slot ? ' held-now' : ''}` }));
    const left = h('div.page', {}, h('div.head', {}, h('h2', {}, 'Pack'), h('span', { class: w > MAX_WEIGHT ? 'over num' : 'num' }, `${w.toFixed(1)} of ${MAX_WEIGHT} kg`)), h('div.slots', {}, mk('inv', inv, 6, inv.length)), h('h3', {}, 'On your belt, keys 1 to 6'), h('div.slots', {}, mk('inv', inv, 0, 6)), this._about(it));
    return [left, st.box ? this._box(st.box, mk) : this._craft()];
  }
  _about(it) {
    if (!it) return h('div.about', {}, h('p.empty', {}, 'Drag to move things. Right-click splits a stack, double-click uses it, and dropping it off the page leaves it on the ground.'));
    const st = this.app.state, d = ITEMS[it.s[0]], acts = it.group === 'box' ? ['take'] : [...(st.box ? ['store'] : []), ...itemActions(st.you.inv, it.i, st.you.slot)];
    return h('div.about', {}, h('div.title', { class: `r${tierOf(d.id)}` }, d.name, it.s[1] > 1 ? ` x${it.s[1]}` : ''), h('div.facts', {}, itemFacts(d.id, it.s[2], st.prog?.known).map(([a, b]) => h('span', {}, a, ' ', h('b.num', {}, b)))), h('div.acts', {}, acts.map((a, i) => h('button.btn', { class: i ? 'quiet' : '', 'data-k': `act-${a}`, onclick: () => this.act(a, it) }, a === 'take' ? 'Take' : a === 'store' ? 'Put away' : a === 'use' && USE[d.kind] ? USE[d.kind] : VERB[a])), it.group === 'inv' && it.i === st.you.slot && it.s[2]?.sup && h('button.btn.quiet', { 'data-k': 'act-unsup', onclick: () => this.app.send('attach', { i: -1 }) }, 'Take off suppressor'), it.group === 'inv' && it.i === st.you.slot && it.s[2]?.ext && h('button.btn.quiet', { 'data-k': 'act-unext', onclick: () => this.app.send('attach', { i: -2 }) }, 'Take off long magazine')));
  }
  act(a, it) {
    const app = this.app, inv = app.state.you.inv; if (a === 'use') app.useItem(it.i); else if (a === 'attach') app.send('attach', { i: it.i }); else if (a === 'hold') app.equip(it.i); else if (a === 'drop') app.send('drop', { i: it.i, n: it.s[1] });
    else if (a === 'belt') { const to = inv.slice(0, 6).indexOf(null); app.move(it.i, to < 0 ? (app.state.you.slot >= 0 ? app.state.you.slot : 5) : to); } else if (a === 'split') this._split('inv', it.i); else if (a === 'take' || a === 'store') this._transfer(it.group, it.i, it.s[1]);
  }
  _select(group, i) { if (this.sel?.group === group && this.sel.i === i) return; this.sel = { group, i }; const el = this.el.querySelector('.about'), it = this._item(); this.el.querySelectorAll('.slot.sel').forEach(e => e.classList.remove('sel')); this.el.querySelector(`.slot[data-g="${group}"][data-i="${i}"]`)?.classList.add('sel'); if (el) el.replaceWith(this._about(it)); }
  _main(group, i, quick) { const st = this.app.state; if (st.box && (quick || group === 'box')) { const s = (group === 'box' ? st.box.store : st.you.inv)[i]; if (s) this._transfer(group, i, s[1]); return; } if (group !== 'inv') return; const a = itemActions(st.you.inv, i, st.you.slot)[0]; if (a && a !== 'drop' && a !== 'split') this.act(a, { group, i, s: st.you.inv[i] }); }
  _split(group, i) { const inv = this.app.state.you.inv, s = inv[i]; if (group !== 'inv' || !s || s[1] < 2) return; let to = inv.indexOf(null, 6); if (to < 0) to = inv.indexOf(null); if (to < 0) { this.app.toast('No free slot to split into', 'bad'); return; } this.app.move(i, to, split(s[1])); }
  _drop(a, b) {
    const st = this.app.state; if (!b) { if (a.group === 'inv' && st.you.inv[a.i]) this.app.send('drop', { i: a.i, n: st.you.inv[a.i][1] }); return; }
    if (a.group === 'inv' && b.group === 'inv') { this.sel = { group: 'inv', i: b.i }; this.app.move(a.i, b.i); } else if (a.group !== b.group) { const s = (a.group === 'box' ? st.box?.store : st.you.inv)?.[a.i]; if (s) this._transfer(a.group, a.i, s[1]); }
  }
  _transfer(group, i, n) { const b = this.app.state.box; if (b) { this.app.sound('loot'); this.app.send('store', { id: b.id, dir: group === 'box' ? 'out' : 'in', i, n }); } }
  _box(b, mk) {
    const any = b.store.some(Boolean), S = this.app.state.structs.get(b.id);
    return h('div.page', {}, h('div.head', {}, h('h2', {}, b.name), h('span', {}, plural(b.store.filter(Boolean).length, 'stack'))), h('div.scroll', {}, h('div.slots', {}, mk('box', b.store, 0, b.store.length))), !any && h('p.empty', {}, b.kind === 'corpse' ? 'Nothing left on the body.' : S?.def === 'sawmill' ? 'No planks yet. Carry logs here and press E to feed the saw.' : 'Empty. Drag things here to store them.'), h('div.acts', {}, h('button.btn', { 'data-k': 'all', disabled: !any, onclick: () => { for (let i = 0; i < b.store.length; i++) if (b.store[i]) this._transfer('box', i, b.store[i][1]); } }, 'Take everything'), h('button.btn.quiet', { 'data-k': 'shut', onclick: () => this.app.closeAll() }, 'Close')));
  }
  _craft() {
    const st = this.app.state, bench = this.app.nearBench(), lvl = levelOf(st.prog?.skills?.craft || 0);
    return h('div.page', {}, h('div.head', {}, h('h2', {}, 'Make'), h('span', {}, bench ? 'At a workbench' : 'By hand', lvl ? `, crafting ${lvl}` : '')), h('div.scroll', {}, sortedRecipes(st.you.inv, bench, st.prog?.known).map(({ r, s }) => h('button.row', { class: s.ok ? '' : s.locked ? 'no locked' : 'no', 'data-k': `craft-${r.id}`, disabled: !s.ok, onclick: () => this.app.craft(r) }, icon(r.out[0]), h('span', {}, h('span.nm', {}, ITEMS[r.out[0]].name, r.out[1] > 1 ? ` x${r.out[1]}` : ''), h('div.sub', {}, s.need.map((q, i) => [i ? ', ' : '', h('span', { class: q.ok ? '' : 'miss' }, `${q.n} ${ITEMS[q.id].name}`, q.ok ? '' : ` (have ${q.have})`)]))), h('span.sub', {}, h('div.num', {}, `${r.time} s`), s.locked ? h('div.miss', {}, 'Needs its schematic') : s.bench && h('div.miss', {}, 'Needs a workbench'), r.noise && h('div', {}, `Carries ${NOISE[r.noise]} m`))))));
  }
  // ---- plans
  _plans() {
    const st = this.app.state, inv = st.you.inv, cat = CATEGORIES.find(c => c.id === this.cat), d = BUILDABLES[this.plan], n = buildNoise(d), lines = costLines(d.cost, inv), pips = t => h('span.pips', { 'aria-label': `Threat ${t} of 3` }, [1, 2, 3].map(i => h('i', { class: i <= t ? 'f' : '' }))), hammer = inv.some(s => s?.[0] === 'hammer');
    const pick = (id, focus) => { this.plan = id; this.refresh(); if (focus) this.el.querySelector(`[data-k="plan-${id}"]`)?.focus(); };
    return [h('div.page', {}, h('div.head', {}, h('h2', {}, 'Building')), h('div.groups', { role: 'tablist' }, CATEGORIES.map(c => h('button', { role: 'tab', 'data-k': `cat-${c.id}`, 'aria-selected': String(c.id === this.cat), onclick: () => { this.cat = c.id; pick(c.items[0]); } }, c.name))),
      h('div.scroll', {}, cat.items.map(id => { const q = BUILDABLES[id], m = buildNoise(q), miss = costLines(q.cost, inv).filter(l => !l.ok); return h('button.row', { class: id === this.plan ? 'sel' : '', 'data-k': `plan-${id}`, style: { 'grid-template-columns': 'minmax(0, 1fr) auto' }, onclick: () => pick(id, true), ondblclick: () => this.app.startPlan(id) }, h('span', {}, h('span.nm', {}, q.name), h('div.sub', {}, miss.length ? h('span.miss', {}, 'Short of ', miss.map(l => l.name.toLowerCase()).join(', ')) : 'You have everything')), h('span.sub', {}, pips(q.tier), h('div.num', {}, m.running ? `Runs at ${m.running} m` : 'Silent once built'))); }))),
    h('div.page', {}, h('div.head', {}, h('h2', {}, d.name), h('span', {}, `Threat `, pips(d.tier))), h('p', {}, describe(d)), h('div.costs', {}, h('span.hd', {}, 'Material'), h('span.hd', {}, 'Needs'), h('span.hd', {}, 'You have'), lines.map(l => [h('span', {}, l.name), h('span.num', {}, l.need), h('span.num', { class: l.ok ? '' : 'miss' }, l.have)])),
      h('div.carry', {}, h('h3', {}, 'How far it carries'), this._ruler([['Each blow', n.hammer, 'hammer'], ...(n.running ? [['Running', n.running, '']] : [])]), h('p', {}, QUIET.has(d.id) ? `${plural(n.blows, 'piece')}, put together by hand. Nobody hears it.` : `${plural(n.blows, 'hammer blow')}, each heard ${n.hammer} m away.`, n.running ? ` Running, it is heard ${n.running} m away for as long as it is on.` : ''), h('p', {}, TIER_TEXT[d.tier] + '.')),
      h('div.about', {}, !hammer && !QUIET.has(d.id) && h('p.miss', {}, 'You need a hammer to build this.'), h('div.acts', {}, h('button.btn.big', { 'data-k': 'place', onclick: () => this.app.startPlan(d.id) }, 'Mark it out')), h('p.empty', {}, 'Marking out is free and silent. Then carry the material there and build it piece by piece.')))];
  }
  _ruler(rows) { const max = 260, at = m => Math.sqrt(m / max) * 100; return h('div.rule', {}, [10, 50, 100, 200].map(m => [h('i', { style: { left: `${at(m)}%` } }), h('span', { style: { left: `${at(m)}%` } }, `${m} m`)]), rows.sort((a, b) => b[1] - a[1]).map(([, m, c]) => h('b', { class: c, style: { width: `${Math.min(100, at(m))}%` } }))); }
  // ---- map
  _map() {
    const app = this.app, cv = h('canvas', { 'aria-label': 'Map of the valley' }), wrap = h('div.mapwrap', {}, cv), first = !this.map; this.map ||= new PaperMap(cv); this.map.cv = cv; this.map.g = cv.getContext('2d'); if (this.map.world !== app.world) { this.map.setWorld(app.world); } if (first && app.me) this.map.centre(app.me.x, app.me.z, 2.4);
    this.noteAt = this.noteAt || null; const input = h('input', { type: 'text', maxlength: '60', placeholder: this.noteAt ? 'What is here?' : 'Click the map first', 'aria-label': 'New note' }), add = () => { const t = input.value.trim(); if (!t) return; const p = this.noteAt || { x: app.me.x, z: app.me.z }; this.notes.push({ x: Math.round(p.x), z: Math.round(p.z), text: t }); this.noteAt = null; app.saveNotes(this.notes); app.sound('pencil'); this.build(); };
    input.addEventListener('keydown', e => { e.stopPropagation(); if (e.key === 'Enter') add(); if (e.key === 'Escape') input.blur(); });
    let moved = 0, down = null; wrap.addEventListener('pointerdown', e => { down = [e.clientX, e.clientY]; moved = 0; wrap.setPointerCapture(e.pointerId); }); wrap.addEventListener('pointermove', e => { if (!down) return; const dx = e.clientX - down[0], dy = e.clientY - down[1]; moved += Math.abs(dx) + Math.abs(dy); down = [e.clientX, e.clientY]; if (moved > 4) { wrap.classList.add('pan'); this.map.pan(dx, dy); this.drawMap(); } });
    wrap.addEventListener('pointerup', e => { down = null; wrap.classList.remove('pan'); if (moved > 4) return; const r = cv.getBoundingClientRect(); this.noteAt = this.map.toWorld(e.clientX - r.x, e.clientY - r.y); input.placeholder = 'What is here?'; input.focus(); this.drawMap(); }); wrap.addEventListener('wheel', e => { const r = cv.getBoundingClientRect(); this.map.zoomAt(e.clientX - r.x, e.clientY - r.y, e.deltaY < 0 ? 1.25 : .8); this.drawMap(); }, { passive: true });
    requestAnimationFrame(() => this.drawMap());
    return [wrap, h('div.page.mapside', {}, h('h2', {}, 'Your notes'), h('div.scroll', {}, this.notes.length ? this.notes.map((n, i) => h('div.mapnote', {}, h('button', { onclick: () => { this.map.centre(n.x, n.z, Math.max(4, this.map.zoom)); this.drawMap(); } }, h('span.handnote', {}, n.text)), h('button', { 'aria-label': `Rub out ${n.text}`, onclick: () => { this.notes.splice(i, 1); app.saveNotes(this.notes); this.build(); } }, 'Rub out'))) : h('p.empty', {}, 'Click anywhere on the map, then write what you found.')), input, h('div.acts', {}, h('button.btn', { onclick: add }, 'Write it down'), h('button.btn.quiet', { onclick: () => { this.map.centre(app.me.x, app.me.z, Math.max(3, this.map.zoom)); this.drawMap(); } }, 'Where am I')), h('p.empty', {}, 'Drag to move, wheel to zoom.'))];
  }
  drawMap() { if (!this.open || this.tab !== 'map' || !this.map) return; const app = this.app, st = app.state; this.map.draw({ me: app.me, notes: this.noteAt ? [...this.notes, { ...this.noteAt, text: '' }] : this.notes, homes: [...st.structs.values()].filter(S => BUILDABLES[S.def]?.spawn && isBuilt(S) && S.owner === st.id).map(S => structCentre(S, app.world)), shaking: [...st.agit].filter(([, a]) => a.level > .15).map(([b, a]) => [b, a.level]), events: app.events?.mapMarks() || [] }); }
  // ---- the road: rank, milestones, skills and what you know. All of it outlasts death except half of each skill.
  _road() {
    const pr = this.app.state.prog, R = roadView(pr), rec = pr?.record || {}, known = pr?.known || [], next = R.stages.find(q => q.next);
    const left = h('div.page', {}, h('div.head', {}, h('h2', {}, R.name), h('span', {}, next ? `Next: ${next.rank}` : 'The end of the road')), h('div.scroll', {}, R.stages.slice(1).map(q => h('div.stage', { class: q.reached ? 'got' : q.next ? 'next' : '' },
      h('h3', {}, q.rank, h('small', {}, q.reached ? ' reached' : '')), h('p', {}, q.about), h('ul', {}, q.milestones.map(m => h('li', { class: m.done ? 'done' : '' }, m.text, m.goal > 1 && !m.done ? h('span.num', {}, ` ${m.have} of ${m.goal}`) : ''))),
      q.kit.length ? h('p.kit', {}, 'Fresh starts also get ', q.kit.map(([id, n]) => `${n > 1 ? n + ' ' : ''}${ITEMS[id].name.toLowerCase()}`).join(' and ')) : null))));
    const right = h('div.page', {}, h('h2', {}, 'What you are good at'), h('div', {}, skillView(pr).map(k => h('div.skill', {}, h('b', {}, k.name, h('span.num', {}, ` ${k.level}`)), h('i', { style: { '--v': k.v.toFixed(3) } }), h('small', {}, k.does)))),
      h('p', { style: { color: 'var(--ink-soft)' } }, `Dying costs ${Math.round((1 - KEEP_ON_DEATH) * 100)}% of every skill. Your rank and what you have learned stay.`), h('h2', {}, 'What you know how to make'),
      known.length ? h('ul', {}, known.map(id => h('li', {}, ITEMS[id]?.name || id))) : h('p.empty', {}, 'Nothing beyond the basics. Schematics turn up downtown, high in the towers and at the Checkpoint.'),
      h('h2', {}, 'Your record'), h('p', {}, `${plural(rec.deaths || 0, 'death')}. Longest life ${rec.bestDays || 0} days, ${rec.totalDays || 0} days alive in all. Highest storey ${rec.floor || 0}.`));
    return [left, right];
  }
  // ---- journal
  _journal() {
    const st = this.app.state, F = Object.entries(st.factions), col = v => v <= -20 ? 'var(--grease)' : v < 20 ? 'var(--ink)' : 'var(--pencil)';
    const loud = ['walk', 'run', 'glass', 'chop', 'pistol_suppressed', 'generator', 'pistol', 'rifle', 'explosion'], nm = { walk: 'Jogging', run: 'Running', glass: 'Breaking glass', chop: 'Felling a tree', pistol_suppressed: 'Suppressed pistol', generator: 'Generator', pistol: 'Pistol', rifle: 'Rifle', explosion: 'Explosion' };
    return [h('div.page', {}, h('h2', {}, 'Where you stand'), F.length ? h('div', {}, F.map(([id, f]) => h('div.stand', {}, h('b', {}, f.name || id), h('i', { style: { '--v': Math.max(-1, Math.min(1, f.rep / 100)), '--c': col(f.rep) } }), h('span', { style: { color: col(f.rep) } }, f.standing && f.standing !== 'stranger' ? WORDS[f.standing] || f.standing : standingWord(f.rep))))) : h('p.empty', {}, 'You have not met anyone yet.'), h('h2', { style: { 'margin-top': '.4em' } }, 'What carries'), h('div.scroll', {}, h('div.costs', { style: { 'grid-template-columns': 'auto minmax(0, 1fr) auto', 'align-items': 'center' } }, loud.map(k => [h('span', {}, nm[k]), h('span', { style: { height: '5px', background: NOISE[k] >= 100 ? 'var(--grease)' : 'var(--ink)', width: `${stripPos(NOISE[k]) * 100}%` } }), h('span.num', {}, `${NOISE[k]} m`)])))),
      h('div.page', {}, h('h2', {}, 'What people know'), h('div.scroll', {}, st.journal.length ? [...st.journal].reverse().map(j => h('div.entry', { class: j.kind === 'crime' ? 'crime' : '' }, j.text, h('small', {}, `Day ${j.day}, ${clock(j.hour)}`, j.note ? `. ${j.note}` : ''))) : h('p.empty', {}, 'Nothing on record. A theft or a killing only counts once a living witness has told someone.')))];
  }
}
const WORDS = { kill: 'Shoot on sight', banished: 'Banished', wanted: 'Wanted, owes a fine', known: 'Known', trusted: 'Trusted' };
const QUIET = new Set(['campfire', 'bed', 'tin_alarm', 'spikes']);
function describe(d) {
  const T = { wall_log: 'Two metres of standing logs. Slow to beat down, and the wood is all around you.', wall_plank: 'Quick to raise, quick to lose.', wall_scrap: 'Sheet metal over timber. Holds a crowd a long time.', wall_metal: 'Plates you cut and drilled at a bench. The strongest wall, and so few pieces that it goes up quietly. Making the plates takes their schematic.', gate: 'Opens for you and your allies only.', barricade: 'Boards nailed over a door or a window, on any storey.', spikes: 'Sharpened stakes. They walk into it, and it wears down as they do.', campfire: 'Cooks food and gives light. Light is seen.', shelter: 'A roof of logs. You can wake here after you die.', bed: 'Somewhere to wake up after you die.', chest: 'Holds 24 stacks.', workbench: 'Needed for ammunition, suppressors and first aid kits.', tower: 'A deck four metres up. They cannot reach you there, but they will gather.', garden: 'Grows potatoes, slowly and without a sound.', rain: 'Fills with drinking water over time.', tin_alarm: 'Rattles when something walks through it.', generator: 'Powers floodlights, fences, the sawmill and the radio within 30 m. Burns fuel.', floodlight: 'Turns night into day around it. Needs power.', sawmill: 'Cuts logs into planks by itself. Needs power.', fence_electric: 'Shocks whatever beats on it. Needs power.', radio: 'Calls survivors to join you. The dead hear it too. Needs power.' };
  return T[d.id] || d.name;
}
