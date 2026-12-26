// Heads-up display. Writes to the DOM only when a value changes; the strip and compass are canvases.
import { h, fill, setText, setVar, show, bloodTexture } from './dom.js';
import { Strip, Compass } from './strip.js';
import { icon } from './icons.js';
import { vitals, bearing, bearingTo, threatLevel, SOUND_LABEL } from './logic.js';
import { ITEMS } from '../../../shared/items.js';
import { KEYS } from '../input.js';

export const keyLabel = code => code.replace(/^Key|^Digit/, '').replace('ShiftLeft', 'Shift').replace('Escape', 'Esc');
export const cap = action => h('span.cap', {}, KEYS[action] ? keyLabel(KEYS[action][0]) : action);

export class Hud {
  constructor(onChat) {
    this.onChat = onChat; this.vit = new Map(); this.tagPool = []; this.loud = 0; this.word = ''; this.beltKey = '';
    const cv = () => h('canvas', { 'aria-hidden': 'true' });
    this.compassCv = cv(); this.waveCv = cv(); this.strip = new Strip(this.waveCv); this.compass = new Compass(this.compassCv);
    this.notes = h('div.notes', { role: 'status', 'aria-live': 'polite' }); this.net = h('div.netmark');
    this.lines = h('div.chatlines'); this.chatIn = h('input', { type: 'text', maxlength: '200', placeholder: 'Say something to everyone, Enter to send. /crew to build together', 'aria-label': 'Chat message' }); this.chat = h('div.chat', {}, this.lines, this.chatIn);
    this.chatIn.addEventListener('keydown', e => { e.stopPropagation(); if (e.key === 'Enter') { const t = this.chatIn.value.trim(); this.chatIn.value = ''; this.openChat(false); this.onChat(t); } else if (e.key === 'Escape') { this.openChat(false); this.onChat(''); } });
    this.vitals = h('div.vitals'); this.stam = h('div.stam', { 'aria-hidden': 'true' }); this.metres = h('span.num'); this.read = h('div.read', {}, this.metres, h('small', {}, 'm')); this.out = h('div.out');
    this.loudEl = h('div.loud', { 'aria-label': 'Loudness' }, this.stam, this.read, h('div.wave', {}, this.waveCv), this.out);
    this.ammo = h('div.ammo.num'); this.heldName = h('div.name'); this.mode = h('div.mode'); this.held = h('div.held', {}, this.mode, this.heldName, this.ammo); this.belt = h('div.belt');
    this.cross = h('div.cross', {}, h('i'), h('i'), h('i'), h('i'), h('i')); this.mark = h('div.hitmark', { 'aria-hidden': 'true' }, h('i'), h('i'), h('i'), h('i')); this.pCap = h('span.cap'); this.pWhat = h('span.what'); this.pDetail = h('div.detail'); this.hold = h('div.hold'); this.prompt = h('div.prompt', {}, h('div.line', {}, this.pCap, this.pWhat), this.hold, this.pDetail);
    this.blood = h('div.blood', { style: { 'background-image': `url(${bloodTexture()})` } }); this.flash = h('div.flash'); this.hits = h('div.hits'); this.tags = h('div.tags'); this.busy = h('div.hold');
    this.planName = h('b'); this.planWhy = h('span'); this.planbar = h('div.planbar', {}, this.planName, h('span', {}, cap('Left mouse'), ' Place'), h('span', {}, cap('reload'), ' Turn'), h('span', {}, cap('Right mouse'), ' Put away'), this.planWhy);
    this.el = h('div.hud', {}, this.blood, h('div.shade'), h('div.compass', {}, this.compassCv), this.notes, this.net, h('div.left', {}, this.chat, this.vitals), this.loudEl, h('div.right', {}, this.held, this.belt),
      h('div.centre', {}, this.flash, this.tags, this.cross, this.mark, this.hits, this.prompt, this.planbar));
    this.flashV = 0;
  }
  toast(text, tone = '') { const n = h('div.note', { class: tone }, text); this.notes.append(n); while (this.notes.children.length > 5) this.notes.firstChild.remove(); setTimeout(() => n.remove(), 6000); }
  say(from, text) { this.lines.append(h('p', {}, from ? [h('b', {}, from), ' ', text] : h('i', {}, text))); while (this.lines.children.length > 7) this.lines.firstChild.remove(); const p = this.lines.lastChild; setTimeout(() => { p.style.display = this.chat.classList.contains('open') ? '' : 'none'; p.dataset.old = '1'; }, 14000); }
  openChat(on) { this.chat.classList.toggle('open', on); for (const p of this.lines.children) if (p.dataset.old) p.style.display = on ? '' : 'none'; if (on) this.chatIn.focus(); else this.chatIn.blur(); }
  /** something audible. mine = this player made it */
  heard(m, me, mine) {
    if (mine) { this.strip.pulse(m.r, m.k === 'sneak' || m.k === 'loot' ? .5 : 1); if (m.r >= this.loud * .8) this.peakT = .7; this.loud = Math.max(this.loud, m.r); return; }
    if (!SOUND_LABEL[m.k] || m.k === 'moan') return; const d = Math.hypot(m.x - me.x, m.z - me.z); if (d < 2) return; const strong = m.r >= 100 || m.k === 'scream' || m.k === 'door_bash';
    this.compass.heard(`${SOUND_LABEL[m.k]}:${Math.round(m.x / 14)}:${Math.round(m.z / 14)}`, m.k, bearingTo(me.x, me.z, m.x, m.z), d, strong);
  }
  /** our blow or bullet landed */
  hitmark(head, kill) { const m = this.mark; m.className = 'hitmark'; void m.offsetWidth; m.className = `hitmark on${head ? ' head' : ''}${kill ? ' kill' : ''}`; }
  hurt(yaw, dx, dz, dmg) { this.flashV = Math.min(1, this.flashV + .25 + dmg / 45); if (dx || dz) { const deg = bearing(Math.atan2(-dx, -dz)) - bearing(yaw), i = h('i', { style: { '--a': `${deg}deg` } }); this.hits.append(i); setTimeout(() => i.remove(), 1500); } }
  setBelt(inv, slot) {
    const key = JSON.stringify([inv.slice(0, 6), slot]); if (key === this.beltKey) return; this.beltKey = key;
    fill(this.belt, [0, 1, 2, 3, 4, 5].map(i => { const s = inv[i]; return h('div.cell', { class: i === slot ? 'sel' : '' }, h('span.key', {}, i + 1), s && icon(s[0]), s && s[1] > 1 && h('span.n', {}, s[1])); }));
  }
  /** v: view state assembled by main every frame */
  update(dt, v) {
    const y = v.you; this.peakT = (this.peakT || 0) - dt; this.loud = Math.max(y.loudness || 0, this.loud - (this.peakT > 0 ? 0 : dt * Math.max(8, this.loud * 1.3))); const shown = this.loud < 1 ? 0 : Math.round(this.loud);
    setText(this.metres, shown); if (this.still !== (shown < 3)) { this.still = shown < 3; this.read.classList.toggle('still', this.still); } show(this.loudEl, true); if (this.hot !== shown >= 100) { this.hot = shown >= 100; this.loudEl.classList.toggle('hot', this.hot); }
    this.strip.draw(dt, this.loud); this.compass.draw(dt, bearing(v.yaw));
    const th = threatLevel(v.threat); if (th.i !== this.thI) { this.thI = th.i; this.out.className = `out t${th.i}`; const near = v.shaking; fill(this.out, h('b', {}, th.word), ' out there'); }
    setVar(this.stam, '--v', (y.stamina / 100).toFixed(2)); show(this.stam, y.stamina < 99); if (this.low !== y.stamina < 20) { this.low = y.stamina < 20; this.stam.classList.toggle('low', this.low); }
    const list = vitals(y), seen = new Set(); list.forEach(q => { seen.add(q.id); let r = this.vit.get(q.id); if (!r) { r = h('div.vital', {}, h('span'), h('i'), h('em')); this.vit.set(q.id, r); this.vitals.append(r); } const cls = `vital s${q.sev}`; if (r.className !== cls) r.className = cls; setText(r.children[0], q.text); r.children[1].style.visibility = q.v === undefined ? 'hidden' : ''; if (q.v !== undefined) setVar(r.children[1], '--v', q.v.toFixed(2)); setText(r.children[2], q.help || ''); }); for (const [id, r] of this.vit) if (!seen.has(id)) { r.remove(); this.vit.delete(id); }
    const d = v.item ? ITEMS[v.item] : null; setText(this.heldName, d ? d.name + (v.meta?.sup ? ', suppressed' : '') : 'Bare hands'); const gun = d?.kind === 'weapon'; if (gun) { const k = `${v.ammo}/${y.reserve}/${v.reloading}`; if (this.ammoKey !== k) { this.ammoKey = k; fill(this.ammo, v.reloading ? h('small', {}, 'Reloading') : [String(v.ammo), h('small', {}, String(y.reserve ?? 0))]); this.ammo.classList.toggle('empty', v.ammo === 0 && !v.reloading); } } this.ammo.style.display = gun ? '' : 'none'; setText(this.mode, v.mode || '');
    this.setBelt(y.inv, y.slot);
    setVar(this.cross, '--g', `${(gun ? 3 + v.spread * v.pxPerRad : 6).toFixed(1)}px`); const cls = `cross${gun ? '' : ' dot'}${v.aim ? ' aim' : ''}`; if (this.cross.className !== cls) this.cross.className = cls; this.cross.style.visibility = v.plan ? 'hidden' : '';
    const t = v.target; show(this.prompt, !!t && !v.plan || !!v.busy); if (v.busy) { this.pCap.style.display = 'none'; setText(this.pWhat, v.busy.label); setText(this.pDetail, v.busy.hint || ''); show(this.hold, true); setVar(this.hold, '--v', v.busy.v.toFixed(3)); this.pWhat.classList.remove('steal'); }
    else if (t) { this.pCap.style.display = t.verb ? '' : 'none'; setText(this.pCap, t.key ? keyLabel(KEYS[t.key][0]) : 'E'); setText(this.pWhat, t.verb ? `${t.verb} ${/^(Take|Talk to|Steal|Search|Feed|Climb through)/.test(t.verb) ? t.name.replace(/^(Broken window|Abandoned car|Body)/, s => 'the ' + s.toLowerCase()) : 'the ' + t.name.toLowerCase()}` : t.name); setText(this.pDetail, t.detail || ''); this.pWhat.classList.toggle('steal', !!t.steal); show(this.hold, v.hold > 0); setVar(this.hold, '--v', v.hold.toFixed(3)); }
    show(this.planbar, !!v.plan); if (v.plan) { setText(this.planName, v.plan.name); setText(this.planWhy, v.plan.reason || 'Fits here'); this.planWhy.classList.toggle('why', !!v.plan.reason); }
    this.flashV = Math.max(0, this.flashV - dt * 1.6); setVar(this.flash, '--v', this.flashV.toFixed(2)); setVar(this.blood, '--v', (Math.max(0, 1 - y.hp / 62) * .95).toFixed(2));
    setText(this.net, v.net || '');
    v.tags.forEach((q, i) => { const e = this.tagPool[i] || (this.tagPool[i] = this.tags.appendChild(h('span'))); setText(e, q.name); e.style.display = ''; e.style.opacity = q.a.toFixed(2); e.style.transform = `translate(${q.x.toFixed(1)}px, ${q.y.toFixed(1)}px) translate(-50%, -100%)`; }); for (let i = v.tags.length; i < this.tagPool.length; i++) this.tagPool[i].style.display = 'none';
  }
}
