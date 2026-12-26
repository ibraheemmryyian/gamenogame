// Puts the interface together and decides which layer is on top. Game logic stays in main.js; this only shows and asks.
import './style.css';
import { Hud } from './hud.js'; import { Book } from './book.js'; import { Talk, Trade } from './talk.js'; import { Title, Pause, Settings, Death, Notice, Resume } from './screens.js'; import { paperTexture, trapTab } from './dom.js'; import { Servers } from './servers.js';

export class UI {
  constructor(root, app) {
    this.app = app; document.documentElement.style.setProperty('--paper-img', `url(${paperTexture()})`);
    this.hud = new Hud(t => app.chatDone(t)); this.book = new Book(app); this.talk = new Talk(app); this.trade = new Trade(app); this.death = new Death(app); this.pause = new Pause(app); this.title = new Title(app); this.settings = new Settings(app); this.servers = new Servers(app); this.notice = new Notice(); this.resume = new Resume(() => app.resume()); this.paused = false;
    root.append(this.hud.el, this.resume.el, this.book.el, this.talk.el, this.trade.el, this.death.el, this.pause.el, this.title.el, this.settings.el, this.servers.el, this.notice.el);
  }
  /** the layer that owns the keyboard, or null while playing */
  get top() { return this.servers.open ? this.servers : this.settings.open ? this.settings : this.death.on ? this.death : this.trade.open ? this.trade : this.talk.open ? this.talk : this.book.open ? this.book : this.paused ? this.pause : null; }
  get panel() { return !!this.top; }
  closePanels() { this.book.open && this.book.close(); this.talk.open && this.talk.close(); this.trade.open && this.trade.close(); if (this.paused) { this.paused = false; this.pause.show(false); } }
  openPause() { this.closePanels(); this.paused = true; this.pause.show(true); }
  key(e) { const t = this.top; if (!t || (e.repeat && !e.key.startsWith('Arrow'))) return false; if (e.key === 'Tab' && t !== this.book) { trapTab(t.el, e); return true; } if (t.key?.(e)) { e.preventDefault(); return true; } return false; }
}
