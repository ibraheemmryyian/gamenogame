// Reputation and crime. A crime is only a crime once a living witness has told a guard or the leader.
import { HALF } from '../../shared/constants.js';
import { ITEMS } from '../../shared/items.js';
import { clamp, hyp } from './util.js';

export const VALUE = { pistol: 60, rifle: 140, carbine: 170, shotgun: 120, bow: 45, knife: 10, machete: 24, bat: 12, crowbar: 16, axe: 20, sledge: 24, ammo_9mm: 1, ammo_762: 3, ammo_556: 1.5, ammo_12g: 2.5, arrow: 1.5, suppressor: 80, beans: 6, jerky: 4, raw_meat: 3, cooked_meat: 9, apple: 2, potato: 3, water: 5, soda: 3, bandage: 6, medkit: 45, antibiotics: 40, painkillers: 9, hammer: 14, flashlight: 8, noisemaker: 14, grenade: 50, molotov: 18, log: 3, plank: 1.2, scrap: 1.5, nails: .15, cloth: 1.5, electronics: 7, fuel: 22, tin: .4, duct_tape: 6, herbs: 1, poultice: 6, repair_kit: 25, ext_mag: 70, bat_nailed: 16, sheet_metal: 7, schematic: 60 };
export const CRIMES = {
  theft: { rep: -6, op: -12, text: 'stealing' }, trespass: { rep: -3, op: -6, text: 'breaking into a home' }, vandal: { rep: -8, op: -10, text: 'wrecking our defences' },
  assault: { rep: -16, op: -40, text: 'attacking someone' }, murder: { rep: -65, op: -90, text: 'murder' }, horde: { rep: -12, op: -15, text: 'leading the dead to our gate' },
};
export const FACTION_NAME = { haven: 'Haven', dogs: 'The Quarry Dogs' };

export class Society {
  constructor(sim) { this.sim = sim; this.rep = { haven: {}, dogs: {} }; this.crimes = []; this.fines = {}; this.cool = new Map(); this.t = 0; this.nextCrime = 1; this.fresh = []; }
  get(f, pid) { return this.rep[f]?.[pid] || 0; }
  add(f, pid, v, why) {
    if (!this.rep[f] || !v) return; const old = this.get(f, pid), now = clamp(Math.round((old + v) * 100) / 100, -100, 100); this.rep[f][pid] = now;
    if (Math.trunc(old) !== Math.trunc(now) || Math.abs(v) >= 1) this.sim.out.to(pid, { t: 'rep', faction: f, value: Math.round(now), why, standing: this.standing(f, pid) });
  }
  standing(f, pid) { const v = this.get(f, pid); return v <= -60 ? 'kill' : v <= -30 ? 'banished' : (this.fines[pid]?.fine || 0) > 0 && f === 'haven' ? 'wanted' : v < 20 ? 'stranger' : v < 50 ? 'known' : 'trusted'; }
  view(pid) { return Object.fromEntries(Object.keys(this.rep).map(f => [f, { name: FACTION_NAME[f], rep: Math.round(this.get(f, pid)), standing: this.standing(f, pid) }])); }
  /** price multipliers a faction applies to this person */
  prices(f, pid, op = 0) { const v = this.get(f, pid) + op * .3; return { sell: clamp(1.5 - v / 160, .85, 2.4), buy: clamp(.5 + v / 250, .25, .8) }; }

  /** Something wrong was done. Nothing happens unless somebody notices. */
  crime(kind, who, { faction = 'haven', x, y, z, victim = null, item = null, n = 0 }) {
    if (who.kind !== 'player' || faction !== 'haven') return null; const C = CRIMES[kind], t = this.sim.time, ck = `${kind}:${who.id}:${victim ? victim.id : ''}`;
    if (kind !== 'theft') { if (t < (this.cool.get(ck) || 0)) return null; this.cool.set(ck, t + (kind === 'trespass' || kind === 'horde' ? 120 : 12)); }
    const seen = this.sim.people.witnesses(faction, who, x, y, z, victim); const rec = { id: this.nextCrime++, kind, by: who.id, faction, x, y, z, at: t, victim: victim ? victim.name : null, victimId: victim ? victim.id : 0, item, n, value: item ? Math.max(1, Math.round((VALUE[item] || 1) * n)) : 0, witnesses: seen.map(a => a.id), reported: false };
    this.fresh.push(rec); if (!seen.length) return rec; this.crimes.push(rec); for (const a of seen) a.op[who.id] = clamp((a.op[who.id] || 0) + C.op, -100, 100);
    this.sim.out.to(who.id, { t: 'crime', text: `Someone saw you ${kind === 'murder' ? 'commit murder' : C.text}`, witnesses: seen.length }); this.sim.people.sawCrime(seen, rec, who); return rec;
  }
  /** somebody drawn by a scream arrives while the culprit is still standing there */
  addWitness(rec, npc) { if (rec.reported || rec.witnesses.includes(npc.id)) return; rec.witnesses.push(npc.id); npc.op[rec.by] = clamp((npc.op[rec.by] || 0) + CRIMES[rec.kind].op, -100, 100); if (!this.crimes.includes(rec)) this.crimes.push(rec); this.sim.out.to(rec.by, { t: 'crime', text: 'Someone found you at the scene', witnesses: rec.witnesses.length }); }
  /** what this person still means to tell a guard */
  pending(npc) { return this.crimes.find(c => !c.reported && c.witnesses.includes(npc.id)) || null; }
  /** the news arrives: from now on the faction knows */
  report(npc) {
    let n = 0; for (const c of this.crimes) if (!c.reported && c.witnesses.includes(npc.id)) {
      c.reported = true; n++; const C = CRIMES[c.kind]; this.add(c.faction, c.by, C.rep, `${npc.name} reported you for ${C.text}`);
      const f = this.fines[c.by] || (this.fines[c.by] = { fine: 0, goods: {} }); f.fine += c.kind === 'theft' ? c.value * 2 : { trespass: 5, vandal: 25, assault: 40, murder: 200, horde: 60 }[c.kind]; if (c.item) f.goods[c.item] = (f.goods[c.item] || 0) + c.n; this.sim.people.learned(c);
    }
    this.crimes = this.crimes.filter(c => !c.reported); return n;
  }
  /** a witness died or left: their memory is gone with them */
  forgetWitness(id) { for (const c of this.crimes) c.witnesses = c.witnesses.filter(w => w !== id); this.crimes = this.crimes.filter(c => c.witnesses.length); }
  clearFine(pid) { delete this.fines[pid]; }

  // --- hooks from combat
  assaulted(src, victim, dmg, fatal) {
    if (src.kind !== 'player' || fatal) return; const at = { x: victim.x, y: victim.y, z: victim.z, victim };
    if (victim.kind === 'npc') { if (victim.faction === 'haven' && !victim.boss) this.crime('assault', src, at); } else if (this.inHaven(victim.x, victim.z) && !(this.sim.time - (victim.struck?.[src.id] ?? -99) < 20)) this.crime('assault', src, at);
    if (victim.kind === 'player') (src.struck || (src.struck = {}))[victim.id] = this.sim.time; // whoever strikes first is the attacker
  }
  killed(killer, v) {
    if (killer.kind !== 'player') return; const at = { x: v.x, y: v.y, z: v.z, victim: v };
    if (v.kind === 'npc' && v.faction === 'haven') this.crime('murder', killer, at); else if (v.kind === 'player' && this.inHaven(v.x, v.z)) this.crime('murder', killer, at);
    if (v.faction === 'dogs') { this.add('dogs', killer.id, -20, 'You killed one of the Dogs'); if (this.sim.people.witnesses('haven', killer, v.x, v.y, v.z, null).length) this.add('haven', killer.id, 4, 'Haven saw you put down a Dog'); }
  }
  zombieKilled(a, x, z) { if (a.kind !== 'player') return; const s = this.sim.world.sites[0]; if (hyp(x, z, s.x - HALF, s.z - HALF) < 85 && this.get('haven', a.id) < 40 && this.sim.people.factionEyes('haven', x, z, 60)) this.add('haven', a.id, .2, 'You keep the dead off the walls'); }
  /** the doctor's and the tailor's places are open to anyone while they work there */
  isPublic(b) { const h = this.sim.hour; if (h < 6 || h >= 22) return false; for (const a of this.sim.people.npcs.values()) if (a.faction === 'haven' && !a.boss && a.role !== 'guard' && this.sim.world.bOf[a.work] === b.id) return true; return false; }
  inHaven(x, z, m = 0) { const f = this.sim.world.fences.find(q => q.site === 'haven'); return x + HALF > f.x0 - m && x + HALF < f.x1 + m && z + HALF > f.z0 - m && z + HALF < f.z1 + m; }
  tick(dt) {
    // on the night of the beacon the dead come for the radio, so nobody is blamed for them
    if ((this.t -= dt) > 0) return; this.t = 2; this.fresh = this.fresh.filter(r => this.sim.time - r.at < 30); const sim = this.sim, w = sim.world, h = sim.horde;
    for (const p of sim.players.online()) {
      const b = w.bOf[p.node] >= 0 ? w.buildings[w.bOf[p.node]] : null; if (b && b.site === 'haven' && (b.type === 'house' || b.type === 'cabin') && !this.isPublic(b) && this.get('haven', p.id) < 20 && !(p.welcomeUntil > sim.time) && !sim.story?.expects(p, b)) this.crime('trespass', p, { x: p.x, y: p.y, z: p.z });
      if (!sim.story?.hold && this.inHaven(p.x, p.z, 45)) { let n = 0; h.queryRadius(p.x, p.z, 45, i => { if (h.target[i] === p.id && h.state[i] >= 3 && h.state[i] <= 4) n++; }); if (n >= 8) this.crime('horde', p, { x: p.x, y: p.y, z: p.z }); }
    }
    for (const [k, t] of this.cool) if (t < sim.time) this.cool.delete(k);
  }
  serialize() { return { rep: this.rep, crimes: this.crimes, fines: this.fines, nextCrime: this.nextCrime }; }
  restore(d) { this.rep = d.rep; this.crimes = d.crimes; this.fines = d.fines; this.nextCrime = d.nextCrime; }
}
for (const id of Object.keys(ITEMS)) if (!(VALUE[id] > 0)) throw new Error(`no value for item ${id}`);
