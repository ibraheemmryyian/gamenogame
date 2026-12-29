// Everyone who is not a player: who they are, where they live, what they remember. Behaviour is in npcai.js,
// walking in npcmove.js, talk, trade and jobs in dialog.js. People die for good.
import { rankOf } from '../../shared/progress.js';
import { HALF, NF } from '../../shared/constants.js';
import { ITEMS } from '../../shared/items.js';
import { soundAt } from '../../shared/acoustics.js';
import * as Inv from './inv.js';
import { hyp, angDiff } from './util.js';
import { npcMove } from './npcmove.js'; import { npcAi } from './npcai.js'; import { dialog } from './dialog.js';
import { eyeY } from './combat.js';

const HAVEN = [ // name, role, sex, home building offset, work spot [dx,dz] from the settlement centre or a building type
  ['Marta Voss', 'leader', 'f', 0, [-6, -14]], ['Ilya Brandt', 'guard', 'm', 3, [40, -4]], ['Dana Okoro', 'guard', 'f', 3, [40, 4]], ['Ruben Sayle', 'guard', 'm', 4, [40, -4]], ['Kess Moran', 'guard', 'f', 4, [40, 4]],
  ['Amara Lind', 'doctor', 'f', 1, 'b1'], ['Bo Hartley', 'trader', 'm', 6, 'b5'], ['Jon Pell', 'farmer', 'm', 0, [22, 2]], ['Edda Kvist', 'carpenter', 'f', 0, 'b2'], ['Priya Nair', 'scavenger', 'f', 1, [4, 6]], ['Walt Greer', 'cook', 'm', 1, [-2, 3]],
  ['Nessa Boyle', 'tailor', 'f', 6, 'b6'], ['Sol Ferro', 'hunter', 'm', 4, [26, -16]], ['Oren Tak', 'mechanic', 'm', 6, [20, -12]],
];
const DOGS = [['Harlan Creed', 'boss', 'm', 'shotgun'], ['Tick', 'guard', 'm', 'pistol'], ['Mags', 'guard', 'f', 'carbine'], ['Dutch', 'guard', 'm', 'pistol'], ['Skinner', 'patrol', 'm', 'pistol'], ['Lena Rook', 'patrol', 'f', 'rifle'], ['Boone', 'patrol', 'm', 'pistol'], ['Crane', 'raider', 'm', 'shotgun'], ['Vik', 'raider', 'm', 'pistol'], ['Sister Ash', 'raider', 'f', 'carbine']];
const ROAM = [['Rae Collins', 'f', 'friendly'], ['Theo Marsh', 'm', 'wary'], ['Ines Duarte', 'f', 'friendly'], ['Caleb Stroud', 'm', 'treacherous'], ['Mina Zhao', 'f', 'wary'], ['Gus Whitlock', 'm', 'friendly'], ['Petra Hale', 'f', 'treacherous'], ['Anton Reyes', 'm', 'wary'],
  ['Joss Weller', 'm', 'friendly'], ['Freya Lund', 'f', 'wary'], ['Mack Dorsey', 'm', 'friendly'], ['Orla Quinn', 'f', 'friendly'], ['Silas Pike', 'm', 'treacherous'], ['Hana Mori', 'f', 'wary'], ['Desmond Ray', 'm', 'friendly'], ['Tova Berg', 'f', 'friendly']];
const FIRST_F = ['Alma', 'Bea', 'Carys', 'Dora', 'Elin', 'Faye', 'Greta', 'Ivy', 'June', 'Lotte', 'Nell', 'Rosa'], FIRST_M = ['Abel', 'Bram', 'Cole', 'Dov', 'Emil', 'Finn', 'Hugo', 'Ivan', 'Karl', 'Luis', 'Niall', 'Omar'], LAST = ['Ash', 'Birch', 'Calder', 'Dunn', 'Eriksen', 'Frost', 'Garza', 'Holt', 'Ito', 'Kemp', 'Lowe', 'Mercer', 'Novak', 'Oakes', 'Price', 'Rusk', 'Shaw', 'Vance', 'Wren', 'Yates'];
const SAVE = ['id', 'name', 'faction', 'role', 'look', 'x', 'y', 'z', 'yaw', 'node', 'hp', 'inv', 'slot', 'home', 'work', 'op', 'dispo', 'boss', 'job', 'loyalty', 'missing', 'shift', 'fedDay', 'met', 'kills', 'stock', 'base', 'escort', 'paidUntil', 'stay', 'lame', 'hunter', 'why', 'passing', 'line'];

export class People {
  constructor(sim) {
    this.sim = sim; this.npcs = new Map(); this.dead = []; this.roamNext = 0; this.gates = []; this.stockDay = 0; this.t = 0;
    this.quests = { antibiotics: { state: 'open' }, clear: { state: 'open' }, missing: { state: 'open' }, logs: { state: 'open', done: 0 } };
    this.dogs = { intel: [], base: null, raid: null, scout: null, grudge: {}, nextRaid: 0 };
  }
  // --- creation
  add(o) {
    const w = this.sim.world, node = this.sim.nav.free(o.node), id = this.sim.actorId();
    const a = { id, kind: 'npc', name: o.name, faction: o.faction, role: o.role, look: { body: o.sex, outfit: o.outfit ?? id % 6, seed: this.sim.rng.int(0, 1e6) }, node, x: w.worldX(node), z: w.worldZ(node), y: 0, yaw: this.sim.rng.range(-3, 3), hp: 100, inv: Inv.empty(o.slots || 12), slot: 0, home: o.home ?? node, work: o.work ?? node, op: {}, dispo: o.dispo || 'friendly', boss: 0, job: null, loyalty: 60, missing: !!o.missing, shift: o.shift || 0, fedDay: 0, met: {}, kills: 0, stock: !!o.stock };
    a.y = w.nodeY(node, a.x, a.z); for (const [it, n] of o.items || []) { const left = Inv.add(a.inv, it, n, ITEMS[it].kind === 'weapon' ? { mag: ITEMS[it].mag } : undefined, Infinity); if (left) throw new Error(`npc ${o.name} cannot hold ${it}`); }
    this._live(a); if (this.sim.ready) this.sim.out.all({ t: 'actor', ...this.card(a) }); return a;
  }
  _live(a) { Object.assign(a, { kind: 'npc', alive: true, speed: 0, crouch: false, light: false, pitch: 0, anim: 0, animUntil: 0, hist: [], angry: {}, warned: {}, dest: null, path: null, route: null, thinkAt: this.sim.time + this.sim.rng.range(0, .3), lastHurt: -99, task: null, siege: false }); this.npcs.set(a.id, a); this.sim.actors.set(a.id, a); }
  populate() {
    const w = this.sim.world, H = w.sites.find(s => s.id === 'haven'), D = w.sites.find(s => s.id === 'raiders'), hb = w.buildings.filter(b => b.site === 'haven'), cell = (s, dx, dz) => w.groundCell(s.x + dx + .5 - HALF, s.z + dz + .5 - HALF);
    const inside = b => { const r = b.layout.rooms.find(q => q.f === 0 && !['corridor', 'stairs', 'bath'].includes(q.kind)); return w.bnode(b, 0, r.x + (r.w >> 1), r.z + (r.d >> 1)); };
    const beds = new Set(), bed = b => { let n = this.sim.nav.free(inside(b)); for (let k = 0; beds.has(n) && k < 60; k++) { const m = w.neighbor(n, this.sim.rng.int(0, 3)); if (m >= 0 && this.sim.nav.step(n, [0, 1, 2, 3].find(d => w.neighbor(n, d) === m), null) >= 0 && w.bOf[m] === b.id) n = m; } beds.add(n); return n; };
    HAVEN.forEach(([name, role, sex, home, work], i) => {
      const arms = role === 'guard' ? [[i % 2 ? 'rifle' : 'pistol', 1], ['machete', 1], [i % 2 ? 'ammo_762' : 'ammo_9mm', 40], ['bandage', 2]] : role === 'leader' || role === 'hunter' ? [['pistol', 1], ['machete', 1], ['ammo_9mm', 30]] : [['knife', 1]]; if (role === 'carpenter') arms.push(['hammer', 1]);
      this.add({ name, role, sex, faction: 'haven', home: bed(hb[home]), work: this.sim.nav.free(typeof work === 'string' ? inside(hb[+work[1]]) : cell(H, ...work)), node: typeof work === 'string' ? inside(hb[+work[1]]) : cell(H, work[0], work[1] + i % 3), items: arms, shift: role === 'guard' ? (i <= 2 ? 0 : 1) : 0, slots: role === 'trader' || role === 'doctor' ? 24 : 12, stock: role === 'trader' || role === 'doctor' });
    });
    const cabin = w.buildings.filter(b => b.site === 'cabin').sort((a, b) => hyp(a.x, a.z, 180, 1180) - hyp(b.x, b.z, 180, 1180))[0];
    this.add({ name: 'Tomas Nair', role: 'scavenger', sex: 'm', faction: 'haven', node: inside(cabin), home: bed(hb[1]), work: this.sim.nav.free(cell(H, 6, 8)), items: [['knife', 1], ['scrap', 4]], missing: true }).hp = 40;
    const db = w.buildings.filter(b => b.site === 'raiders'); DOGS.forEach(([name, role, sex, gun], i) => this.add({ name, role, sex, faction: 'dogs', dispo: 'hostile', node: cell(D, -14 + i * 2, role === 'guard' ? -2 : 4), home: bed(db[i % 3]), work: role === 'guard' ? cell(D, [-32, -30, 10][i - 1] ?? 0, [-6, 6, 0][i - 1] ?? 0) : cell(D, -10 + i * 2, 5), items: [[gun, 1], ['machete', 1], [ITEMS[gun].ammo, 30], ['bandage', 1]] }));
    for (let i = 0; i < 8; i++) this.newRoamer();
    const S = this.sim.structs, own = (def, x, z, rot, owner) => { const r = S.create(def, x, z, undefined, rot, owner, { done: 1 }); if (r.err) throw new Error(`cannot place ${def} for ${owner}: ${r.err}`); return r.s; };
    for (const f of w.fences) if (f.site === 'haven' || f.site === 'raiders') for (const g of f.gates) for (let q = 0; q < g.w; q += 2) this.gates.push(own('gate', g.dir === 1 ? f.x1 - 1 : f.x0, g.at + q, g.dir, f.site === 'haven' ? 'haven' : 'dogs').id);
    own('campfire', H.x - 2, H.z + 6, 0, 'haven'); own('campfire', D.x - 6, D.z + 6, 0, 'dogs'); this.restock();
  }
  newRoamer(at) {
    const r = this.sim.rng; let who = null; for (let k = 0; k < ROAM.length && !who; k++) { const q = ROAM[this.roamNext++ % ROAM.length]; if (![...this.npcs.values()].some(a => a.name === q[0]) && !this.dead.some(d => d.name === q[0])) who = q; } 
    if (!who) { const q = this.stranger(); if (q) who = [...q, r.weighted([['friendly', 4], ['wary', 4], ['treacherous', 2]])]; } // strangers from further away
    if (!who) return null;
    const pts = this.sim.nav.pts.filter(p => Math.hypot(p.x, p.z) > 330 && !this.sim.society.inHaven(p.x, p.z, 30) && hyp(p.x, p.z, this.camp().x, this.camp().z) > 180), quiet = q => { let n = 0; this.sim.horde.queryRadius(q.x, q.z, 70, () => n++); return n; }, p = at || Array.from({ length: 14 }, () => r.pick(pts)).map(q => [quiet(q), q]).sort((a, b) => a[0] - b[0])[0][1], gun = r.pick(['pistol', 'shotgun', 'bow', 'pistol', 'rifle']);
    return this.add({ name: who[0], role: 'survivor', sex: who[1], faction: 'survivors', dispo: who[2], node: p.node, items: [[gun, 1], [r.pick(['knife', 'bat', 'machete', 'axe']), 1], [ITEMS[gun].ammo, r.int(8, 20)], ['beans', 2], ['bandage', 1]] });
  }
  /** [name, sex] of somebody nobody here has met */
  stranger() { const r = this.sim.rng; for (let k = 0; k < 40; k++) { const sex = r.pick(['m', 'f']), nm = `${r.pick(sex === 'f' ? FIRST_F : FIRST_M)} ${r.pick(LAST)}`; if (![...this.npcs.values()].some(a => a.name === nm) && !this.dead.some(d => d.name === nm)) return [nm, sex]; } return null; }
  /** While Creed lives, drifters keep joining the Dogs: one walks in from the edge of the map and takes the place of someone who died. */
  newDog() {
    const l = [...this.npcs.values()].filter(a => a.faction === 'dogs'), boss = l.find(a => a.role === 'boss'), role = ['patrol', 'raider', 'guard'].find(q => l.filter(a => a.role === q).length < 3), at = this.edgeRoad(), who = this.stranger(); if (!boss || !role || !at || !who) return null;
    const mate = l.find(a => a.role === role) || boss, gun = this.sim.rng.pick(['pistol', 'pistol', 'shotgun', 'carbine']); return this.add({ name: who[0], role, sex: who[1], faction: 'dogs', dispo: 'hostile', node: at.node, home: mate.home, work: mate.work, items: [[gun, 1], ['machete', 1], [ITEMS[gun].ammo, 30], ['bandage', 1]] });
  }
  /** shopkeepers get goods once a day; what players sold them stays on the shelf */
  restock() {
    this.stockDay = this.sim.day; const G = { trader: [['ammo_9mm', 40], ['ammo_12g', 12], ['beans', 6], ['water', 4], ['nails', 80], ['plank', 12], ['hammer', 1], ['flashlight', 1], ['cloth', 8], ['axe', 1], ['fuel', 1], ['noisemaker', 2], ['pistol', 1]], doctor: [['bandage', 8], ['painkillers', 4], ['medkit', 1]] };
    for (const a of this.npcs.values()) { if (a.faction !== 'haven') continue; for (const [it, n] of G[a.role] || []) { const k = n - Inv.count(a.inv, it); if (k > 0) Inv.add(a.inv, it, k, ITEMS[it].kind === 'weapon' ? { mag: 0 } : undefined, Infinity); } if (a.role === 'guard' || a.role === 'leader') for (const s of a.inv) if (s && ITEMS[s[0]].kind === 'weapon') { const am = ITEMS[s[0]].ammo, k = 30 - Inv.count(a.inv, am); if (k > 0) Inv.add(a.inv, am, k, undefined, Infinity); } }
  }
  card(a) { const c = { id: a.id, name: a.name, npc: a.kind === 'npc', faction: a.boss ? 'recruit' : a.faction, look: a.look, role: a.role || 'player' }; if (a.boss) c.boss = a.boss; if (a.kind === 'player') c.rank = rankOf(a.record?.done || []); return c; }

  // --- senses shared by everyone
  asleep(a) { return a.task === 'sleep'; }
  /** can this person see that actor right now? */
  sees(a, b, range = 45) {
    const d = hyp(a.x, a.z, b.x, b.z); if (this.sim.dark && !b.light) range *= .45; if (this.sim.world.bOf[b.node] < 0) range *= this.sim.weather.sight; if (b.crouch) range *= .75; if (d > range || this.asleep(a)) return false;
    if (d > 5 && Math.abs(angDiff(Math.atan2(b.x - a.x, b.z - a.z), a.yaw)) > 1.75) return false; return this.sim.sees(a.x, eyeY(a), a.z, b.x, eyeY(b) - .15, b.z);
  }
  witnesses(faction, who, x, y, z, victim) { const out = []; for (const a of this.npcs.values()) { if (!a.alive || a.faction !== faction || a.boss || a.id === who.id) continue; if (a === victim) { if (hyp(a.x, a.z, who.x, who.z) < 90) out.push(a); continue; } if (hyp(a.x, a.z, x, z) < 60 && this.sees(a, who)) out.push(a); } return out; }
  factionEyes(faction, x, z, r) { for (const a of this.npcs.values()) if (a.faction === faction && !a.missing && !this.asleep(a) && hyp(a.x, a.z, x, z) < r && this.sim.sees(a.x, a.y + 1.6, a.z, x, this.sim.world.heightAt(x, z) + 1.4, z)) return true; return false; }
  hear(x, y, z, r, kind, node, by) {
    if (!(r > 0)) return; const w = this.sim.world, through = soundAt(w, x, y, z, node, r, r, kind);
    for (const a of this.npcs.values()) { if (a.id === by) continue; const d = hyp(a.x, a.z, x, z); if (d > r) continue; const got = through(a.x, a.y, a.z, a.node); if (!got || got.len >= r * got.T) continue; this.heard(a, x, z, kind, d, by); }
  }
  /** will a attack b on sight? */
  hostile(a, b) {
    if (a === b || !b.alive) return false; if (a.stay && this.sim.ties.war(a, b)) return true; if (a.angry?.[b.id] > this.sim.time) return true; const boss = b.boss || (b.kind === 'player' ? b.id : 0);
    if (a.boss) return b.faction === 'dogs' || (b.angry?.[a.boss] > this.sim.time) || (b.kind === 'npc' && b.angry?.[a.id] > this.sim.time);
    const loner = q => q.kind === 'npc' && q.faction === 'survivors' && !q.boss; if ((a.faction === 'dogs' && loner(b)) || (b.faction === 'dogs' && loner(a))) return false; // the Dogs live off people on the road, they do not shoot them on sight: see shakedown()
    if (a.faction === 'dogs') return b.faction !== 'dogs'; if (b.faction === 'dogs') return !(a.missing); if (a.faction === 'haven' && boss) return this.sim.society.standing('haven', boss) === 'kill'; return false;
  }
  // --- things that happen to people
  onHurt(a, src, kind) {
    if (!src) return; a.angry[src.id] = this.sim.time + 150; a.task = null; if (src.kind === 'player') { a.op[src.id] = Math.max(-100, (a.op[src.id] || 0) - 25); if (a.boss === src.id) a.loyalty -= 30; }
    for (const b of this.npcs.values()) if (b !== a && b.alive && ((b.faction === a.faction && a.faction !== 'survivors') || (a.boss && b.boss === a.boss)) && this.sees(b, src, 60)) b.angry[src.id] = this.sim.time + 90;
    if (a.faction === 'haven' && kind !== 'fire') this.sim.noise(a.x, a.y + 1.5, a.z, 'scream', { by: a.id, node: a.node });
  }
  died(a, killer, kind) {
    a.how = kind; this.npcs.delete(a.id); a.alive = false; this.sim.ties.died(a, killer, kind); this.sim.stories.died(a); const seen = killer ? this.witnesses(a.faction, killer, a.x, a.y, a.z, null).length > 0 : false; this.dead.push({ id: a.id, name: a.name, role: a.role, faction: a.faction, day: this.sim.day, by: killer ? killer.name : null, byId: killer ? killer.id : 0, kind, known: seen }); if (this.dead.length > 200) this.dead.shift();
    this.sim.society.forgetWitness(a.id); if (a.boss) this.sim.out.to(a.boss, { t: 'toast', text: `${a.name} is dead`, tone: 'bad' }); if (a.faction === 'dogs' && killer) this.dogKilled(a, killer, seen); if (a.missing && this.quests.missing.state !== 'done') this.quests.missing = { ...this.quests.missing, state: 'failed' };
  }
  tick(dt) {
    const sim = this.sim, t = sim.time; sim.nav.budget = Math.min(18000, sim.nav.budget + 9000);
    for (const a of [...this.npcs.values()]) {
      if (!a.alive) continue; if (t >= a.thinkAt) { a.thinkAt = t + .25; this.think(a); if (!a.alive) continue; } if (!a.lock || t > a.lock || a.moveAnyway) this.walk(a, dt); else a.speed = 0;
    }
    if ((this.t -= dt) <= 0) { this.t = .5; this.gatekeep(); this.dogsPlan(); this.daily(); }
  }
  /** Haven's gate opens for anyone the guards tolerate, while a guard is there to do it */
  gatekeep() {
    const sim = this.sim, h = sim.horde; for (const id of this.gates) {
      const s = sim.structs.all.get(id); if (!s || s.owner !== 'haven') continue; const c = sim.structs.pos(s); let want = false, risk = false; h.queryRadius(c.x, c.z, 14, i => { if (h.state[i] >= 2 && h.state[i] <= 4) risk = true; });
      if (!risk) for (const p of sim.players.online()) if (hyp(p.x, p.z, c.x, c.z) < 5.5 && !['kill', 'banished'].includes(sim.society.standing('haven', p.id)) && [...this.npcs.values()].some(a => a.role === 'guard' && a.faction === 'haven' && hyp(a.x, a.z, c.x, c.z) < 26 && !this.asleep(a))) want = true;
      if (want) { s.keep = sim.time + 3; sim.structs.setOpen(s, true); } else if (s.open && (sim.time > (s.keep || 0) || risk)) sim.structs.setOpen(s, false);
    }
  }
  say(a, p, text, tone = 'talk') { this.sim.out.to(p.id, { t: 'toast', text: `${a.name}: ${text}`, tone, npc: a.id }); }
  serialize() { return { npcs: [...this.npcs.values()].map(a => Object.fromEntries(SAVE.map(k => [k, a[k]]))), dead: this.dead, quests: this.quests, dogs: { ...this.dogs, scout: null, raid: null }, gates: this.gates, stockDay: this.stockDay, roamNext: this.roamNext, nextArrival: this.nextArrival, nextDog: this.nextDog }; }
  restore(d) {
    for (const o of d.npcs) { Inv.check(o.inv, `npc ${o.name}`); const a = { ...o }; if (this.sim.world.flags[a.node] & NF.BLOCKED) a.node = this.sim.nav.free(a.node); this._live(a); }
    this.dead = d.dead; this.quests = d.quests; this.dogs = d.dogs; this.gates = d.gates; this.stockDay = d.stockDay; this.roamNext = d.roamNext; this.nextArrival = d.nextArrival; this.nextDog = d.nextDog;
  }
}
Object.assign(People.prototype, npcMove, npcAi, dialog);
