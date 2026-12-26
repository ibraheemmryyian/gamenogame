// WebSocket client: JSON messages by type, binary snapshots by kind, automatic reconnect with the saved token.
import { BIN } from '../../shared/protocol.js';

const store = { // localStorage can be blocked; the game still works, only the identity is lost on reload
  get(k) { try { return localStorage.getItem(k); } catch (e) { console.warn('[net] storage unavailable:', e.message); return null; } },
  set(k, v) { try { localStorage.setItem(k, v); } catch (e) { console.warn('[net] storage unavailable:', e.message); } },
};

/** close codes for a join the server will not take: 4003 password, 4004 full, 4005 too many wrong passwords */
export const REFUSED = new Set([4003, 4004, 4005]);

export class Net {
  /** on(type, msg) for JSON; on('zombies'|'actors'|'swarm', ArrayBuffer) for snapshots; on('status', {state, attempt, inMs}) where state is connecting, joined, lost or refused */
  constructor(url, { name, password, tokenKey = 'hush.token', on, WS = globalThis.WebSocket }) {
    Object.assign(this, { url, name, password, tokenKey, on, WS });
    this.ws = null; this.open = false; this.joined = false; this.attempt = 0; this.closed = false; this.timer = 0;
    this.bytesIn = 0; this.msgsIn = 0;
  }
  connect() {
    clearTimeout(this.timer); this.closed = false;
    this.on('status', { state: 'connecting', attempt: this.attempt });
    const ws = this.ws = new this.WS(this.url); ws.binaryType = 'arraybuffer';
    ws.onopen = () => { this.open = true; ws.send(JSON.stringify({ t: 'join', name: this.name, token: store.get(this.tokenKey), ...(this.password ? { password: this.password } : {}) })); };
    ws.onmessage = ev => { if (ws === this.ws) this._message(ev.data); };
    ws.onerror = () => console.warn('[net] socket error');
    ws.onclose = ev => {
      if (ws !== this.ws) return;
      this.open = this.joined = false;
      if (this.closed) return;
      if (REFUSED.has(ev.code)) { this.closed = true; this.on('status', { state: 'refused', code: ev.code, reason: ev.reason }); return; } // trying again would only be refused again
      const inMs = Math.min(8000, 700 * 2 ** this.attempt++);
      this.on('status', { state: 'lost', attempt: this.attempt, inMs, code: ev.code, reason: ev.reason });
      this.timer = setTimeout(() => this.connect(), inMs);
    };
  }
  _message(data) {
    this.msgsIn++;
    if (typeof data !== 'string') {
      this.bytesIn += data.byteLength;
      const kind = new Uint8Array(data, 0, 1)[0];
      if (kind === BIN.ZOMBIES) this.on('zombies', data);
      else if (kind === BIN.ACTORS) this.on('actors', data);
      else if (kind === BIN.SWARM) this.on('swarm', data);
      else console.warn('[net] unknown binary kind', kind);
      return;
    }
    this.bytesIn += data.length;
    let m; try { m = JSON.parse(data); } catch (e) { console.error('[net] bad JSON:', e.message, data.slice(0, 200)); return; }
    if (m.t === 'welcome') { this.joined = true; this.attempt = 0; if (m.token) store.set(this.tokenKey, m.token); this.on('status', { state: 'joined' }); }
    this.on(m.t, m);
  }
  send(t, body = {}) {
    if (!this.joined || this.ws.readyState !== 1) return false;
    this.ws.send(JSON.stringify({ t, ...body })); return true;
  }
  close() { this.closed = true; clearTimeout(this.timer); this.ws?.close(); }
}
export { store };
