// The server browser: join a friend by address, keep favourites, and pick from the public list this server uses.
import { h, fill, spatialNav } from './dom.js'; import { parseAddress, socketUrl, Favourites, fetchInfo, fetchList, playersText } from '../servers.js';

export class Servers {
  constructor(app) {
    this.app = app; this.fav = new Favourites(app.store); this.open = false; this.gen = 0;
    const stop = e => { if (e.key !== 'Escape') e.stopPropagation(); };
    this.addr = h('input', { type: 'text', maxlength: '200', autocomplete: 'off', spellcheck: 'false', placeholder: '203.0.113.7:3000', 'aria-label': 'Server address', onkeydown: stop });
    this.found = h('div.srv-rows'); this.saved = h('div.srv-rows'); this.pub = h('div.srv-rows'); this.pubNote = h('p.dim');
    this.el = h('div.screen.plain.solid.servers', { role: 'dialog', 'aria-label': 'Servers' }, h('div.in', {},
      h('h1', {}, 'Servers'),
      h('form.srv-join', { onsubmit: e => { e.preventDefault(); this.check(); } }, h('label', {}, 'Join a friend by address', this.addr), h('button.btn', { type: 'submit' }, 'Find')), this.found,
      h('h2', {}, 'Saved'), this.saved,
      h('h2', {}, 'Public list'), this.pubNote, this.pub,
      h('div', {}, h('button.btn.big', { onclick: () => app.closeServers() }, 'Back'))));
  }
  show(on) { this.open = on; this.el.classList.toggle('on', on); if (on) { this.refresh(); this.addr.focus({ focusVisible: false }); } }
  key(e) { return document.activeElement === this.addr ? false : spatialNav(this.el, e.key); }

  /** one line per server: what it is, who is on it, and the buttons */
  row(origin, info, name) {
    const here = origin === location.origin, ok = info?.ok, title = (ok ? info.name : name) || parseAddress(origin).address;
    const facts = !info ? 'Checking' : ok ? [playersText(info), info.ms != null && `${info.ms} ms`, info.locked && 'password'].filter(Boolean).join('   ') : location.protocol === 'https:' && origin.startsWith('http:') ? 'Cannot be checked from a secure (https) page. Joining still works.' : `Not answering (${info.why})`;
    const saved = this.fav.has(origin), btn = (t, f, cls = 'btn') => h(`button.${cls}`, { onclick: f }, t);
    return h('div.srv', {}, h('div', {}, h('b', {}, title, here ? '  (you are here)' : ''), ok && info.motd ? h('div.dim', {}, info.motd) : null, h('div.dim', {}, facts), h('div.dim.small', {}, `${parseAddress(origin).address}   Windows game: server=${socketUrl(origin)}`)),
      h('div.srv-act', {}, btn(here ? 'Play here' : 'Join', () => this.join(origin)), btn(saved ? 'Forget' : 'Save', () => { if (saved) this.fav.remove(origin); else this.fav.add(origin, ok ? info.name : name); this.refresh(); }, 'btn.quiet')));
  }
  async check() {
    const a = parseAddress(this.addr.value); if (!a) { fill(this.found, h('p.err', {}, 'That does not look like an address. Try something like 203.0.113.7:3000.')); return; }
    fill(this.found, this.row(a.origin, null)); const info = await fetchInfo(a.origin); fill(this.found, this.row(a.origin, info));
  }
  join(origin) { if (origin === location.origin) { this.app.closeServers(); return; } location.assign(origin + '/'); }
  async refresh() {
    const gen = ++this.gen, live = () => gen === this.gen && this.open;
    const fill1 = async (box, list, empty) => { if (!list.length) { fill(box, h('p.dim', {}, empty)); return; } fill(box, list.map(s => this.row(s.origin, null, s.name))); const infos = await Promise.all(list.map(s => fetchInfo(s.origin))); if (!live()) return; fill(box, list.map((s, i) => this.row(s.origin, infos[i], s.name))); infos.forEach((q, i) => { if (q.ok) this.fav.rename(list[i].origin, q.name); }); };
    fill1(this.saved, this.fav.list, 'Servers you save show here, so you can find them again.');
    const reg = this.app.info?.registry; fill(this.pub);
    if (!reg) { fill(this.pubNote, 'This server does not use a public server list. Ask your friend for their address and type it above.'); return; }
    fill(this.pubNote, `From ${reg}`);
    try { const list = await fetchList(reg); if (!live()) return; if (!list.length) { fill(this.pub, h('p.dim', {}, 'Nobody is listed right now.')); return; } const listed = list.map(s => ({ ok: true, ...s, ms: null })); fill(this.pub, list.map((s, i) => this.row(s.origin, listed[i], s.name))); const infos = await Promise.all(list.map(s => fetchInfo(s.origin))); if (live()) fill(this.pub, list.map((s, i) => this.row(s.origin, infos[i].ok ? infos[i] : listed[i], s.name))); }
    catch (e) { if (live()) fill(this.pub, h('p.err', {}, `The public list could not be loaded (${e.message}).`)); }
  }
}
