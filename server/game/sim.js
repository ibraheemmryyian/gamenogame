// The authoritative simulation: owns the world, the horde and every game system, and is free of sockets and files.
// `out` is how it speaks: out.to(actorId,msg), out.near(x,z,r,msg,exceptId), out.all(msg).
import { World } from '../../shared/world.js';
import { N, HALF, DAY_SECONDS, START_HOUR, EDGE, NF, ZS } from '../../shared/constants.js';
import { NOISE } from '../../shared/noise.js';
import { RNG, hash32 } from '../../shared/rng.js';
import { DOOR_HP } from '../sim/motion.js';
import { Nav } from './nav.js'; import { Players } from './players.js'; import { Combat } from './combat.js'; import { Loot } from './loot.js';
import { Structs } from './structs.js'; import { Events } from './events.js'; import { TimberYard } from './timber.js'; import { People } from './people.js'; import { Society } from './society.js'; import { Story } from './story.js'; import { Wildlife } from './wildlife.js'; import { Happenings } from './happenings.js'; import { PlaceLife } from './placelife.js'; import { Weather } from './weather.js'; import { Stories } from './stories.js'; import { Ties } from './ties.js';
import { log } from './util.js';

export const SAVE_VERSION = 1;
export class Sim {
  constructor({ seed, Horde, out, data = null, clock = null, npcs = true }) {
    if (data && data.version !== SAVE_VERSION) throw new Error(`save version ${data.version}, expected ${SAVE_VERSION}`);
    if (data && data.seed !== seed) throw new Error(`save belongs to seed ${data.seed}, server started with seed ${seed}`);
    this.seed = seed; this.out = out; this.time = data ? data.time : 0; this.clock = clock || (() => this.time);
    this.rng = new RNG(data ? data.rng : hash32(seed, 4242)); this.nextId = data ? data.nextId : 1; this.nextActor = data ? data.nextActor : 1;
    this.world = new World(seed); this.actors = new Map(); // id -> living, present actor
    this.edgeDelta = new Map(); // canonical edge -> [node,dir,kind,broken]; structures are layered on top and saved separately
    this.ready = false;
    if (data) { for (const id of data.felled) this.world.fellTree(id); for (const [n, d, k, b] of data.edges) { this.world.setEdge(n, d, k); this.edgeDelta.set(this.ekey(n, d), [n, d, k, b]); } }
    this.structs = new Structs(this); this.timber = new TimberYard(this); this.nav = new Nav(this.world, (n, d, who) => this.structs.walkCost(n, d, who));
    this.society = new Society(this); this.loot = new Loot(this); this.combat = new Combat(this); this.players = new Players(this); this.people = new People(this); this.events = new Events(this); this.story = new Story(this); this.wild = new Wildlife(this); this.happen = new Happenings(this); this.places = new PlaceLife(this); this.weather = new Weather(this); this.stories = new Stories(this); this.ties = new Ties(this);
    if (data) this.structs.restore(data.structs); if (data?.timber) this.timber.restore(data.timber); // saves from before timber simply have none
    const opts = { seed, rng: new RNG(hash32(seed, 99)), on: (e, d) => this.onHorde(e, d) };
    this.horde = data ? Horde.restore(this.world, data.horde, opts) : new Horde(this.world, opts);
    this.horde.setStructProvider(this.timber.provider(this.structs.provider()));
    this.nav.now = () => this.time; this.nav.dangerAt = (x, z) => { let n = 0; this.horde.queryRadius(x, z, 32, i => { const s = this.horde.state[i]; if (s !== ZS.DORMANT && s !== ZS.DEAD) n++; }); return n; };
    if (data) { this.society.restore(data.society); this.loot.restore(data.loot); this.players.restore(data.players); this.players.restoreCrews(data.crews); this.people.restore(data.people); if (data.events) this.events.restore(data.events); if (data.story) this.story.restore(data.story); if (data.wild) this.wild.restore(data.wild); if (data.happen) this.happen.restore(data.happen); if (data.places) this.places.restore(data.places); if (data.stories) this.stories.restore(data.stories); if (data.ties) this.ties.restore(data.ties); } else if (npcs) { this.people.populate(); this.places.populate(); }
    this.ready = true;
  }
  get hour() { return (START_HOUR + this.time / DAY_SECONDS * 24) % 24; }
  get day() { return Math.floor((START_HOUR / 24) + this.time / DAY_SECONDS) + 1; }
  get dark() { const h = this.hour; return h < 6 || h > 20.5; }
  id() { return this.nextId++; }
  /** actor ids travel as u16 and stay with a person for life; 0 means nobody */
  actorId() { if (this.nextActor > 65535) throw new Error('actor ids exhausted'); return this.nextActor++; }

  // --- edges -----------------------------------------------------------------------------------
  /** one key for both sides of an edge; upper-storey exterior edges exist on one side only */
  ekey(n, dir) {
    if (dir < 2 || this.world.links.has(n * 4 + dir)) return n * 4 + dir;
    const m = this.world.neighbor(n, dir); return m < 0 || (n >= N * N && m < N * N) ? n * 4 + dir : m * 4 + (dir + 2) % 4;
  }
  recordEdge(n, dir, kind, why, broken = 0) { this.edgeDelta.set(this.ekey(n, dir), [n, dir, kind, broken]); this.out.all({ t: 'edge', node: n, dir, kind, why }); }
  /** permanent world change (door, glass). Structures use layerEdge. */
  setEdge(n, dir, kind, why, broken = 0) { this.world.setEdge(n, dir, kind); this.recordEdge(n, dir, kind, why, broken); this.navChanged(n); }
  layerEdge(n, dir, kind) { this.world.setEdge(n, dir, kind); if (this.ready) { this.out.all({ t: 'edge', node: n, dir, kind, why: 'struct' }); this.navChanged(n); } }
  navChanged(n) { if (this.horde) this.horde.invalidateNav(this.world.worldX(n), this.world.worldZ(n)); }
  isBroken(n, dir) { return !!this.edgeDelta.get(this.ekey(n, dir))?.[3]; }
  edgePos(n, dir) { const w = this.world; return { x: w.worldX(n) + [0, .5, 0, -.5][dir], z: w.worldZ(n) + [-.5, 0, .5, 0][dir], y: w.nodeY(n, w.worldX(n), w.worldZ(n)) + 1 }; }

  /** tell those near how far a door or barricade has been broken, when that changes: 0 sound, 1 cracked, 2 splintering, 3 gone */
  wearEdge(n, dir, left) {
    const stage = left <= 0 ? 3 : left <= 0.34 ? 2 : left <= 0.67 ? 1 : 0, key = this.ekey(n, dir); this.worn ||= new Map();
    if ((this.worn.get(key) || 0) === stage) return; if (stage === 3 || !stage) this.worn.delete(key); else this.worn.set(key, stage);
    const p = this.edgePos(n, dir); this.out.near(p.x, p.z, 120, { t: 'wear', n, d: dir, s: stage });
  }

  // --- noise -----------------------------------------------------------------------------------
  /** The only way anything makes a sound. Zombies, people and clients all hear the same event. */
  noise(x, y, z, kind, { by = 0, node, quiet = false, scale = 1, echo = false } = {}) {
    if (NOISE[kind] === undefined) throw new Error(`unknown noise ${kind}`); if (node === undefined) node = this.world.nodeAt(x, z, y);
    const cover = this.weather.carry, r = NOISE[kind] * scale * (this.world.bOf[node] >= 0 ? (1 + cover) / 2 : cover); // scale: underfoot surface only. Rain and wind cover the rest, half as much indoors
    if (!echo) this.horde.noise(x, y, z, r, { kind, node, srcActor: by || undefined });
    this.people.hear(x, y, z, r, kind, node, by); this.wild.hear(x, y, z, r, kind);
    if (!quiet) this.out.near(x, z, Math.max(24, r * 1.4), { t: 'sound', k: kind, x: +x.toFixed(2), y: +y.toFixed(2), z: +z.toFixed(2), r, by });
  }
  onHorde(e, d) {
    if (!this.ready) return;
    switch (e) {
      case 'attack': return this.combat.bite(d);
      case 'glass': { this.recordEdge(d.node, d.dir, EDGE.WINDOW_BROKEN, 'glass', 1); this.edgeNoise(d.node, d.dir, 'glass', 0, true); return; }
      case 'door': { if (!(d.hp > 0)) this.recordEdge(d.node, d.dir, EDGE.DOOR_OPEN, 'door', 1); this.wearEdge(d.node, d.dir, d.hp / DOOR_HP); this.edgeNoise(d.node, d.dir, 'door_bash', 0, true); return; }
      case 'agitation': { const b = this.world.buildings[d.b]; return this.out.near(b.x + b.w / 2 - HALF, b.z + b.d / 2 - HALF, 320, { t: 'agit', b: d.b, level: d.level, count: d.count }); }
      case 'moan': return this.out.near(d.x, d.z, 60, { t: 'sound', k: d.scream ? 'scream' : 'moan', x: d.x, y: d.y, z: d.z, r: d.scream ? NOISE.scream : NOISE.moan, by: 0 });
      case 'pour': return this.out.near(d.x, d.z, 320, { t: 'pour', b: d.b, x: d.x, y: d.y, z: d.z });
      case 'death': return this.out.near(d.x, d.z, 280, { t: 'zdead', id: d.id, x: d.x, y: d.y, z: d.z, yaw: d.yaw ?? this.horde.yaw?.[d.id] ?? 0 });
      case 'pile': return;
      default: log('horde', `unhandled event ${e}`);
    }
  }
  edgeNoise(n, dir, kind, by = 0, echo = false, scale = 1) { const p = this.edgePos(n, dir); this.noise(p.x, p.y, p.z, kind, { node: n, by, echo, scale }); } // echo: the horde made and already heard it

  // --- loop ------------------------------------------------------------------------------------
  tick(dt) {
    this.time += dt; this.weather.tick(dt);
    this.players.tick(dt); this.people.tick(dt); this.combat.tick(dt); this.loot.tick(dt); this.events.tick(dt); this.story.tick(dt); this.structs.tick(dt); this.timber.tick(dt); this.society.tick(dt); this.wild.tick(dt); this.happen.tick(dt); this.places.tick(dt); this.stories.tick(dt); this.ties.tick(dt);
    const list = []; for (const a of this.actors.values()) if (a.alive) { a.visible = true; if (a.missing && !a.escort && !this.playersNear(a.x, a.z, 80)) continue; /* someone waiting to be found stays findable: the dead only notice them once you are close */ list.push(this.timber.actorView(a)); } this.wild.prey(list);
    if (this.horde.setNight) this.horde.setNight(this.dark ? 1 : 0); if (this.horde.setHaze) this.horde.setHaze(this.weather.sight); if (this.horde.setCover) this.horde.setCover(this.weather.carry); this.horde.tick(dt, this.time, list);
  }
  /** is there an unobstructed line between two eye points? */
  sees(ax, ay, az, bx, by, bz) { return this.world.raycast(ax, ay, az, bx, by, bz) >= 0.999; }
  playersNear(x, z, r) { for (const p of this.players.online()) if ((p.x - x) ** 2 + (p.z - z) ** 2 < r * r) return true; return false; }
  removeBlock(n) { this.world.flags[n] &= ~NF.BLOCKED; this.navChanged(n); }

  serialize() {
    return { version: SAVE_VERSION, size: N, seed: this.seed, time: this.time, rng: this.rng.s, nextId: this.nextId, nextActor: this.nextActor,
      felled: this.world.trees.filter(t => t.felled).map(t => t.id), edges: [...this.edgeDelta.values()], structs: this.structs.serialize(), timber: this.timber.serialize(), horde: this.horde.serialize(),
      society: this.society.serialize(), loot: this.loot.serialize(), players: this.players.serialize(), crews: this.players.serializeCrews(), people: this.people.serialize(), events: this.events.serialize(), story: this.story.serialize(), wild: this.wild.serialize(), happen: this.happen.serialize(), places: this.places.serialize(), stories: this.stories.serialize(), ties: this.ties.serialize() };
  }
}
