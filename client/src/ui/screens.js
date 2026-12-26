// Full-screen states: title, pause, settings, death, lost connection.
import { h, fill, setText, setVar, spatialNav } from './dom.js'; import { Strip } from './strip.js'; import { keyLabel } from './hud.js'; import { KEYS, MOUSE_HELP } from '../input.js'; import { plural, roadView } from './logic.js';

export class Title {
  constructor(app) {
    this.app = app; this.cv = h('canvas.trace', { 'aria-hidden': 'true' }); this.strip = new Strip(this.cv, { marks: false, max: 40, gain: 1.5 }); this.name = h('input', { type: 'text', maxlength: '20', autocomplete: 'off', spellcheck: 'false', placeholder: 'Your name', value: app.settings.name || '' });
    this.pass = h('input', { type: 'password', maxlength: '64', autocomplete: 'off', placeholder: 'Server password' }); this.passBox = h('label', { hidden: true }, 'Password', this.pass); this.pass.addEventListener('keydown', e => { if (e.key !== 'Escape') e.stopPropagation(); }); this.where = h('p.where');
    this.goText = h('span', {}, 'Loading'); this.bar = h('i'); this.go = h('button.go', { type: 'submit', disabled: true }, this.goText, this.bar); this.err = h('p.err', { role: 'alert' });
    // your typing is the first noise you make
    this.name.addEventListener('input', () => { this.strip.pulse(18 + Math.random() * 60, .8); app.sound('pencil'); }); this.name.addEventListener('keydown', e => { if (e.key !== 'Escape') e.stopPropagation(); });
    this.el = h('div.screen.title.on', {}, h('div.in', {}, h('h1', {}, 'Hush'), this.cv, h('p.lede', {}, 'Every sound you make travels a set distance, and everything dead inside it turns to look. Walk, and 7 metres hear you. Fire a rifle, and 260 do.'), h('form', { onsubmit: e => { e.preventDefault(); if (!this.go.disabled) app.play(this.name.value.trim() || 'Survivor', this.pass.value); } }, h('label', {}, 'Name', this.name), this.passBox, this.go), this.err, this.where), h('div.foot', {}, h('button.link', { onclick: () => app.openSettings() }, 'Settings and controls'), h('button.link', { onclick: () => app.openServers() }, 'Other servers'), h('span', {}, 'Headphones recommended. You will hear them before you see them.'))); this.t = 0;
  }
  /** what this server says about itself (/info): its name, and whether it wants a password */
  server(info) { setText(this.where, info.name ? `On ${info.name}${info.motd ? `: ${info.motd}` : ''}` : ''); if (info.locked) this.askPassword(); }
  askPassword(focus) { this.passBox.hidden = false; if (focus) this.pass.focus(); }
  progress(f, label) { setVar(this.go, '--v', f.toFixed(3)); if (this.go.disabled) setText(this.goText, `Loading ${Math.floor(f * 100)}%`); this.go.title = label || ''; }
  ready() { this.go.disabled = false; setText(this.goText, 'Play'); this.bar.style.display = 'none'; }
  waiting(t) { this.go.disabled = !!t; setText(this.goText, t || 'Play'); }
  fail(t) { setText(this.err, t || ''); }
  update(dt) { this.t -= dt; if (this.t <= 0) { this.t = 1.6 + Math.random() * 2.6; this.strip.pulse(Math.random() < .2 ? 260 : 6 + Math.random() * 26); } this.strip.draw(dt); }
  show(on) { this.el.classList.toggle('on', on); }
}
export class Pause {
  constructor(app) { this.el = h('div.screen.plain.narrow', { role: 'dialog', 'aria-label': 'Paused' }, h('div.in', {}, h('h1', {}, 'Stay low'), h('p', {}, 'The world does not stop while this is open.'), h('div.stack', {}, h('button', { onclick: () => app.closeAll() }, 'Back to it'), h('button', { onclick: () => app.openBook('journal') }, 'Journal'), h('button', { onclick: () => app.openSettings() }, 'Settings and controls'), h('button', { onclick: () => app.quit() }, 'Leave the valley')))); }
  show(on) { this.el.classList.toggle('on', on); if (on) this.el.querySelector('button').focus({ focusVisible: false }); }
  key(e) { return spatialNav(this.el, e.key); }
}
export class Settings {
  /** a setting changed outside this screen (a key in play) */
  redraw() { for (const d of this.draws || []) d(); }
  constructor(app) {
    this.app = app; const s = app.settings, range = (key, label, min, max, step, fmt) => { const out = h('output.num', {}, fmt(s[key])), id = `set-${key}`; return h('div.opt', {}, h('label', { for: id }, label), h('input', { type: 'range', id, min: String(min), max: String(max), step: String(step), value: String(s[key]), oninput: e => { s[key] = +e.target.value; out.textContent = fmt(s[key]); app.applySettings(); } }), out); };
    const seg = (key, label, opts) => { const row = h('div.seg', { role: 'group', 'aria-label': label }), draw = () => fill(row, opts.map(([v, t]) => h('button', { 'aria-pressed': String(s[key] === v), onclick: () => { s[key] = v; draw(); app.applySettings(key); row.querySelector('[aria-pressed=true]').focus({ focusVisible: false }); } }, t))); draw(); (this.draws ||= []).push(draw); return h('div.opt', {}, h('span', {}, label), row); };
    this.note = h('p', { style: { color: 'var(--chalk-dim)' } });
    this.el = h('div.screen.plain.solid', { role: 'dialog', 'aria-label': 'Settings' }, h('div.in', {}, h('h1', {}, 'Settings'), h('div.opts', {}, h('div', {}, range('sens', 'Mouse speed', .2, 3, .05, v => v.toFixed(2)), range('fov', 'Field of view', 55, 95, 1, v => `${v}`), range('volume', 'Volume', 0, 1, .02, v => `${Math.round(v * 100)}%`), range('music', 'Music', 0, 1, .02, v => `${Math.round(v * 100)}%`), seg('invert', 'Look up with', [[false, 'Mouse up'], [true, 'Mouse down']]), seg('view', 'Camera', [['third', 'Over the shoulder'], ['first', 'First person']]), seg('quality', 'Picture', [['low', 'Low'], ['medium', 'Medium'], ['high', 'High']]), this.note), h('div.keys', {}, Object.values(KEYS).map(([c, t]) => [h('span.cap', {}, keyLabel(c)), h('span', {}, t)]), MOUSE_HELP.map(([c, t]) => [h('span.cap', {}, c), h('span', {}, t)]))), h('div', {}, h('button.btn.big', { onclick: () => app.closeSettings() }, 'Done'))));
  }
  show(on) { this.open = on; this.el.classList.toggle('on', on); if (on) this.el.querySelector('input').focus({ focusVisible: false }); }
  key(e) { return document.activeElement?.type === 'range' && /Left|Right/.test(e.key) ? false : spatialNav(this.el, e.key); }
}
export class Death {
  constructor(app) { this.app = app; this.box = h('div.in'); this.el = h('div.screen.dead', { role: 'dialog', 'aria-label': 'You died' }, this.box); }
  show(m, beds) {
    const d = m.days || 0, whole = Math.floor(d), hours = Math.round((d - whole) * 24), lasted = whole ? plural(whole, 'day') + (hours ? ` and ${plural(hours, 'hour')}` : '') : hours ? plural(hours, 'hour') : 'less than an hour';
    fill(this.box, h('h1', {}, `You lasted ${lasted}`), h('p', {}, m.by ? `Killed by ${m.by}.` : 'Nobody saw what happened.', m.by === 'the dead' ? ` You put down ${m.kills || 'none'} of them first.` : ` You put down ${m.kills || 'none'} of the dead.`), h('p', { style: { color: 'var(--chalk-dim)' } }, 'What you carried is still on your body, where you fell.'), m.prog && h('p', { style: { color: 'var(--chalk-dim)' } }, keptText(m.prog)), h('div.wake', {}, h('button.btn', { disabled: true, onclick: () => this._go('coast') }, 'Start again on the west road'), beds.map(b => h('button.btn', { disabled: true, onclick: () => this._go(b.id) }, `Wake at your ${b.name}`)))); this.el.classList.add('on');
    setTimeout(() => { for (const b of this.box.querySelectorAll('button')) b.disabled = false; this.box.querySelector('button')?.focus({ focusVisible: false }); }, 2100);
  }
  _go(at) { this.app.send('respawn', { at }); } hide() { this.el.classList.remove('on'); } get on() { return this.el.classList.contains('on'); } key(e) { return spatialNav(this.el, e.key); }
}
export class Notice {
  constructor() { this.box = h('div.in'); this.el = h('div.screen.plain.narrow', { role: 'alertdialog' }, this.box); }
  show(title, text, action) { fill(this.box, h('h1', {}, title), h('p', {}, text), action && h('div', {}, h('button.btn.big', { onclick: action[1] }, action[0]))); this.el.classList.add('on'); } hide() { this.el.classList.remove('on'); }
}
export class Resume { constructor(onclick) { this.el = h('div.screen.resume', {}, h('button', { onclick }, 'Click to look around')); } show(on) { if (this.on !== on) { this.on = on; this.el.classList.toggle('on', on); } } }
/** the death screen's line on what carries over to the next life */
export function keptText(prog) { const n = prog.known?.length || 0, R = roadView(prog); return `You stay a ${R.name}${n ? ` and still know ${plural(n, 'schematic')}` : ''}. Your skills keep half of what they were.`; }
