// World events on the client: the radio announcing them, compass and map marks, the helicopter's sound, prying a crate.
// The server decides everything (server/game/events.js); this only tells the player and lets them reach for it.
import { PRY_S, PRY_REACH, legPos } from '../../shared/events.js';
import { NOISE } from '../../shared/noise.js';
import { ANIM } from '../../shared/protocol.js';
import { bearingTo } from './ui/logic.js';

const PIN_EVERY = .25, HERD_SHOW = 650, FAR_SHOW = 1600;

export class EventsPlay {
  constructor(app) { this.app = app; this.all = new Map(); this.pinT = 0; }
  message(t, m) { if (t === 'event') { this.set(m); return true; } if (t === 'eventGone') { this.gone(m.id); return true; } if (t === 'pry') { this.pry(m); return true; } return false; }
  welcome(list = []) { const keep = new Set(list.map(E => E.id)); for (const id of [...this.all.keys()]) if (!keep.has(id)) this.gone(id); for (const E of list) this.set(E, true); }
  set(m, quiet = false) {
    const { t: _t, ...E } = m, old = this.all.get(E.id); E.recv = performance.now() / 1000; this.all.set(E.id, E); this.app.renderer?.setEvent?.(E);
    if (quiet || (old && old.text === E.text)) return; // a herd says where it is every few seconds; only news is announced
    const bad = /went down|siren|broke the ceasefire/.test(E.text); this.app.toast(E.text, bad ? 'bad' : old ? '' : 'warn'); this.app.log('event', E.name, E.text);
    if (!old) this.app.audio.own('toll', .32, { bus: 'music', send: .5 });
  }
  gone(id) { this.all.delete(id); this.app.renderer?.removeEvent?.(id); }
  /** the server agreed: we are prying */
  pry(m) { const E = this.all.get(m.id); this.app.busy = { label: E?.kind === 'stash' ? 'Forcing the lockbox' : 'Prying the crate open', hint: 'It is loud. Walking off or getting hit stops it', t: 0, dur: m.s || PRY_S[E?.kind] || 6, anim: ANIM.WORK }; this.app.audio.own('crate_pry', .45); }
  /** where the helicopter is now, from the legs the server sent */
  heli(E, now) { if (!E.legs) return null; const q = legPos(E.legs, E.at + (now - E.recv)); return q && E.at + (now - E.recv) >= 0 && !(q.done && !E.crash) ? q : null; }
  /** what to point at, and how to call it */
  marks(now = performance.now() / 1000) {
    const out = [];
    for (const E of this.all.values()) {
      if (E.kind === 'drop') { if (!E.open) out.push({ id: E.id, x: E.x, z: E.z, r: E.r, label: E.phase === 'down' ? (E.crash ? 'Wreck' : 'Crate') : 'Supply drop', strong: true }); const q = this.heli(E, now); if (q && E.phase !== 'down') out.push({ id: `h${E.id}`, x: q.x, z: q.z, label: 'Helicopter', strong: true, moving: true }); }
      else if (E.kind === 'herd') out.push({ id: E.id, x: E.x, z: E.z, r: E.r, label: 'Herd', strong: true, near: HERD_SHOW });
      else if (E.kind === 'truce') out.push({ id: E.id, x: E.x, z: E.z, r: E.r, label: 'Ceasefire', strong: false });
      else if (E.kind === 'stash' && !E.open) out.push({ id: E.id, x: E.x, z: E.z, label: `Lockbox, floor ${E.floor}`, strong: false });
    } return out;
  }
  update(dt) {
    const app = this.app, p = app.player, now = performance.now() / 1000; if (!p) return;
    if (app.audio.ctx) for (const E of this.all.values()) { if (E.kind !== 'drop') continue; const at = app.renderer?.heliAt?.(E.id), q = at ? { x: at.x, y: at.y, z: at.z } : null; if (q && !(E.crash && E.phase !== 'inbound')) app.audio.loop(`heli:${E.id}`, 'loop:heli', { ...q, r: NOISE.helicopter * 1.6 }, .5, .95); }
    if ((this.pinT -= dt) > 0) return; this.pinT = PIN_EVERY;
    for (const m of this.marks(now)) { const d = Math.hypot(m.x - p.x, m.z - p.z); if (d > (m.near || FAR_SHOW)) continue; app.hud.compass.heard(`ev:${m.id}`, m.label, bearingTo(p.x, p.z, m.x, m.z), Math.max(3, d - (m.r || 0) * .5), m.strong); }
  }
  /** something of an event within reach: the crate or the lockbox */
  target(cam) {
    const p = this.app.player; let best = null, bd = PRY_REACH;
    for (const E of this.all.values()) { if (!PRY_S[E.kind] || E.open || (E.kind === 'drop' && E.phase !== 'down')) continue; const d = Math.hypot(E.x - p.x, E.z - p.z); if (d > bd || Math.abs(E.y - p.y) > 1.8) continue; const dx = E.x - cam.x, dz = E.z - cam.z, l = Math.hypot(dx, dz) || 1; if ((dx * cam.dir[0] + dz * cam.dir[2]) / l < .35 && d > 1) continue; bd = d; best = E; }
    return best && { kind: 'event', id: best.id, name: best.kind === 'stash' ? 'Lockbox' : best.crash ? 'Crate in the wreck' : 'Supply crate', verb: 'Pry open', hold: .3, detail: `Takes ${PRY_S[best.kind]} seconds and the dead can hear it` };
  }
  /** for the paper map: world positions */
  mapMarks() { return this.marks().filter(m => !m.moving); }
}
