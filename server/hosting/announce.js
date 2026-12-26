// Tells a server list (server/registry.js) that this server is up, every 30 seconds while it runs.
// The list checks from outside that the port answers, so its reply also tells the host whether friends can reach them.
import { log, warn, errText } from '../game/util.js';
import { PROTOCOL } from './info.js';

export class Announcer {
  constructor({ registry, port, every = 30, fetch = globalThis.fetch }) { Object.assign(this, { registry, port, every, fetch }); this.timer = null; this.state = ''; this.last = null; }
  start() { const run = () => this.once().catch(e => warn('list', errText(e))); run(); this.timer = setInterval(run, this.every * 1000); this.timer.unref?.(); return this; }
  async once() {
    let r, body; try { r = await this.fetch(`${this.registry}/api/announce`, { method: 'POST', headers: { 'content-type': 'application/json' }, body: JSON.stringify({ port: this.port, protocol: PROTOCOL }), signal: AbortSignal.timeout(8000) }); body = await r.json().catch(() => ({})); }
    catch (e) { return this._say('down', `cannot reach the server list at ${this.registry} (${e.cause?.code || e.message}). Friends can still join by address.`); }
    this.last = body;
    if (r.ok && body.listed) return this._say('ok', `listed on ${this.registry} as ${body.address}`, true);
    return this._say(`no:${body.why}`, `the server list did not add this server: ${body.why || `answer ${r.status}`}`);
  }
  _say(state, text, good) { if (state === this.state) return; this.state = state; (good ? log : warn)('list', text); }
  async stop() {
    clearInterval(this.timer); if (this.state !== 'ok') return;
    try { await this.fetch(`${this.registry}/api/leave`, { method: 'POST', headers: { 'content-type': 'application/json' }, body: JSON.stringify({ port: this.port }), signal: AbortSignal.timeout(3000) }); } catch (e) { warn('list', `could not tell the list we are closing: ${e.message}`); }
  }
}
