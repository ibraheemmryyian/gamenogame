// What a server says about itself at GET /info, for server lists and the join screen. Public: no names, tokens or positions.
import fs from 'node:fs'; import { createHash, timingSafeEqual } from 'node:crypto';

/** bump when a web or Godot client built for one version can no longer play on the other */
export const PROTOCOL = 1;
export const VERSION = JSON.parse(fs.readFileSync(new URL('../../package.json', import.meta.url), 'utf8')).version;

export function serverInfo(sim, cfg) {
  return { game: 'hush', protocol: PROTOCOL, version: VERSION, name: cfg.name, motd: cfg.motd, players: sim.players.onlineCount(), maxPlayers: cfg.maxPlayers, locked: !!cfg.password, day: sim.day, seed: sim.seed, registry: cfg.registry || null };
}

const digest = s => createHash('sha256').update(String(s ?? '')).digest();
/** constant-time password check */
export const samePassword = (given, want) => timingSafeEqual(digest(given), digest(want));

/** counts wrong passwords per address: after `limit` within `windowS` that address waits `lockS` */
export class Lockout {
  constructor({ limit = 8, windowS = 60, lockS = 60, now = () => performance.now() / 1000 } = {}) { Object.assign(this, { limit, windowS, lockS, now }); this.m = new Map(); }
  locked(ip) { const e = this.m.get(ip); return !!e && e.until > this.now(); }
  fail(ip) {
    const t = this.now(); let e = this.m.get(ip); if (!e || t - e.t0 > this.windowS) { e = { n: 0, t0: t, until: 0 }; this.m.set(ip, e); }
    if (++e.n >= this.limit) { e.until = t + this.lockS; e.n = 0; e.t0 = t; }
    if (this.m.size > 5000) for (const [k, v] of this.m) if (t - v.t0 > this.windowS && v.until < t) this.m.delete(k);
  }
}
