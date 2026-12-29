// The story: Last Signal. Somebody is flying the supply drops, and Haven wants to talk to them. Five chapters, shared by
// everyone on the server (there is one Haven and one radio), saved with the world, and never lost on death.
//   1 Static          Oren builds a set that can talk back.
//   2 Walls first     Edda makes Haven sound before anyone keys a transmitter.
//   3 Clean bill      Amara clears the fever, or the pilot will not land.
//   4 The long climb  somebody calls from the top of the tallest tower.
//   5 Hold Haven      light the beacon and keep the settlement until the helicopter is down.
// The client only draws what view() says, so the words and the rules live here.
// Each player also gets `next`, one line saying what to do now, and the compass mark that goes with it.
// Wire: `story` (the view for that player; after welcome and whenever it changes), `storyBeat {title, text, hint?}`,
// `storyCall {s}` (the call from the tower started), client `interact {kind:'story', id:0}`, dialog choices `story:*`.
import { HALF, FLOOR_H } from '../../shared/constants.js';
import { ITEMS } from '../../shared/items.js';
import { BUILDABLES } from '../../shared/buildables.js';
import { ANIM } from '../../shared/protocol.js';
import * as Inv from './inv.js';
import { dirName } from './events.js';
import { hyp, log } from './util.js';

export const CALL_S = 10, HOLD_S = 300, HOLD_R = 90, AWAY_S = 30, RETRY_S = 90;
const SIREN_EVERY = 12, CALL_EVERY = 2, BEACON_EVERY = 4, LURE_EVERY = 15, GUIDE_EVERY = 1;
/** what a building is called on the compass */
const PLACE_WORD = { hardware: 'hardware store', warehouse: 'warehouse', apartment: 'apartments', tower: 'tower', highrise: 'high-rise', house: 'house', store: 'shop', office: 'offices', police: 'police station', hospital: 'hospital', cabin: 'cabin', barn: 'barn', gas: 'fuel stop', barracks: 'barracks', pharmacy: 'pharmacy' };
/** how else to come by a thing the chapter needs */
const ALSO = { bandage: ', or make them from cloth', plank: ', or cut them from logs' };
/** [seconds into the siege, how many dead, compass angle they come from]: the waves that come for the beacon */
const WAVES = [[0, 25, .6], [75, 35, 3.4], [150, 45, 5], [215, 40, 2]];
/** seconds before the end at which the helicopter is called, so that it is down as the clock runs out */
const PILOT_LEAD = 60;

export const CHAPTERS = [
  { title: 'Static', giver: 'Oren Tak', ask: 'About the radio', needs: { electronics: 4, scrap: 6 },
    brief: 'The supply drops are not luck. Someone is flying them.',
    talk: 'Those crates do not fall by themselves. Somebody up there is choosing where. Bring me electronics and scrap and I will build something that can ask them why.',
    beat: ['Somebody answers', '"This is Kestrel. Anyone on this band? Anyone at all?"'] },
  { title: 'Walls first', giver: 'Edda Kvist', ask: 'Oren got an answer', needs: { plank: 16, nails: 40 },
    brief: 'A transmitter is loud. Haven has to stand before anyone keys it.',
    talk: 'Oren wants to shout at the sky. Fine. Everything that hears it walks here. Planks and nails first, or he keys that thing over my dead body.',
    beat: ['The walls are sound', 'People heard the hammering. Two of them have come to stand watch.'] },
  { title: 'Clean bill', giver: 'Amara Lind', ask: 'What does the pilot want?', needs: { bandage: 8, antibiotics: 2, water: 6 },
    brief: 'Kestrel will not set down where there is fever.',
    talk: 'Kestrel asked one thing: is there fever in your camp? If I cannot say no and mean it, that bird never lands. Bandages, antibiotics and clean water.',
    beat: ['No fever in Haven', '"Good. Then we can talk about landing. I can barely hear you, Haven. Get higher."'] },
  { title: 'The long climb', giver: 'Oren Tak', ask: 'How do we get higher?', goal: 'Call Kestrel from the top of the tallest tower',
    brief: 'From the ground the set only whispers. Call from the tallest tower.',
    talk: 'From down here we are a whisper. The tallest tower downtown clears everything. Take the stairs all the way up and call from the top floor. The stairs will not be empty.',
    beat: ['Loud and clear', '"Light a beacon when you are ready and keep it burning. I need five minutes to find you. So will everything else."'] },
  { title: 'Hold Haven', giver: 'Marta Voss', ask: 'About the beacon', goal: 'Light the beacon, then hold Haven until Kestrel lands',
    brief: 'Light the beacon and keep Haven until Kestrel is down.',
    talk: 'Once it is lit it does not go out. Five minutes. Eat first, load everything, and stay inside the fence.',
    beat: ['Haven holds', 'Kestrel lifts the sick out over what is left of the herd. "Keep that set warm. I will be back."'] },
];
const WATCH = [['Cass Ilves', 'f', 'rifle', 'ammo_762', [40, -8]], ['Hollis Grant', 'm', 'shotgun', 'ammo_12g', [40, 8]]];

export class Story {
  constructor(sim) {
    this.sim = sim; this.chapter = 0; this.got = {}; this.helpers = []; this.done = false; this.hold = null; this.retryAt = 0; this.callers = new Map(); this.acc = 0;
    this.heard = new Set(); this.told = new Set(); this.sent = new Map();   // who has asked about this chapter, who has had the opening, what each last got
  }
  // --- places --------------------------------------------------------------------------------------
  haven() { const s = this.sim.world.sites.find(q => q.id === 'haven'); return { x: s.x - HALF, z: s.z - HALF, r: s.r }; }
  /** the tallest tower in the world */
  tower() {
    if (!this._tower) this._tower = this.sim.world.buildings.filter(b => b.type === 'tower' || b.type === 'highrise').reduce((best, b) => !best || b.floors > best.floors ? b : best, null);
    return this._tower;
  }
  atTop(p) { const b = this.tower(), w = this.sim.world; return !!b && w.bOf[p.node] === b.id && w.floorOf(p.node) >= b.floors - 1; }
  /** who to talk to for this chapter. People die for good, so someone else in Haven takes over. */
  giver() {
    const all = [...this.sim.people.npcs.values()].filter(a => a.alive && a.faction === 'haven' && !a.boss && !a.missing), want = CHAPTERS[this.chapter].giver;
    return all.find(a => a.name === want) || all.find(a => a.name === 'Marta Voss') || all[0] || null;
  }

  // --- what the client draws -----------------------------------------------------------------------
  view(p = null) {
    const C = CHAPTERS[this.chapter], H = this.haven(), b = this.tower(), who = this.giver()?.name || C.giver;
    const v = { t: 'story', n: this.chapter + 1, of: CHAPTERS.length, title: C.title, brief: C.brief, done: this.done, hold: 0, call: false, goals: [], where: null };
    v.next = ''; if (this.done) { v.brief = 'Haven got through. Kestrel is coming back.'; return v; }
    if (C.needs) {
      v.goals = Object.entries(C.needs).map(([id, n]) => ({ text: ITEMS[id].name, have: this.got[id] || 0, goal: n }));
      v.where = { x: H.x, z: H.z, label: `${who}, Haven` };
    } else if (this.chapter === 3 && b) {
      v.call = true; v.goals = [{ text: C.goal, have: 0, goal: 1 }];
      v.where = { x: b.x + b.w / 2 - HALF, z: b.z + b.d / 2 - HALF, y: +(b.baseY + (b.floors - 1) * FLOOR_H).toFixed(2), w: b.w, d: b.d, floors: b.floors, label: 'Tallest tower' };
    } else if (this.hold) {
      v.hold = Math.max(1, Math.ceil(this.hold.end - this.sim.time)); v.goals = [{ text: 'Stay inside Haven', have: 0, goal: 1 }]; v.where = { x: H.x, z: H.z, label: 'Haven' };
    } else {
      v.goals = [{ text: 'Light the beacon', have: 0, goal: 1 }]; v.where = { x: H.x, z: H.z, label: `${who}, Haven` };
    }
    if (p) this._guide(p, v);
    return v;
  }
  /** each player hears only what has changed for them */
  show() { for (const p of this.sim.players.online()) this._tell(p); }
  _tell(p) { const v = this.view(p), s = JSON.stringify(v); if (this.sent.get(p.id) === s) return; this.sent.set(p.id, s); this.sim.out.to(p.id, v); }
  /** what a player is sent on joining: the view, and the first time, what this is all about */
  welcome(p) {
    const v = this.view(p); this.sent.set(p.id, JSON.stringify(v)); const out = [v];
    if (!this.done && !this.told.has(p.id)) {
      this.told.add(p.id);
      out.push({ t: 'storyBeat', title: 'Last Signal', text: `Somebody is flying the supply drops. Follow the gold mark to Haven and talk to ${this.giver()?.name || CHAPTERS[this.chapter].giver}.`, hint: 'E talks and opens doors. Tab is your pack. M is the map.' });
    }
    return out;
  }

  // --- what to do now ------------------------------------------------------------------------------
  /** fills in `next` for this player, and moves the mark to where that is */
  _guide(p, v) {
    const C = CHAPTERS[this.chapter], H = this.haven(), g = this.giver(), who = g?.name || C.giver;
    const inHaven = Math.abs(p.x - H.x) <= H.r && Math.abs(p.z - H.z) <= H.r, atGate = !inHaven && Math.abs(p.x - H.x) <= H.r + 18 && Math.abs(p.z - H.z) <= H.r + 18;
    const toGiver = text => {
      if (g && inHaven) v.where = { x: Math.round(g.x / 3) * 3, z: Math.round(g.z / 3) * 3, label: who };
      else v.where = { x: H.x, z: H.z, label: `${who}, Haven` };
      v.next = atGate ? 'Stand at Haven\'s gate and a guard will let you in' : g && inHaven && this.sim.people.asleep(g) ? `${who} is asleep until morning` : text;
    };
    if (this.hold) { v.next = 'Stay inside Haven until Kestrel is down'; return; }
    if (this.chapter === 3) {
      const b = this.tower(); if (!b) return; const inside = this.sim.world.bOf[p.node] === b.id;
      v.next = this.atTop(p) ? 'Press E to call Kestrel' : inside ? `Climb: floor ${this.sim.world.floorOf(p.node) + 1} of ${b.floors}` : 'Go to the tallest tower and take the stairs up'; return;
    }
    if (!this.heard.has(p.id)) return toGiver(inHaven ? `Find ${who} and press E to talk` : `Go to Haven and talk to ${who}`);
    if (!C.needs) return toGiver(`When Haven is ready, tell ${who} to light the beacon`);
    const lack = Object.entries(C.needs).map(([id, n]) => [id, n - (this.got[id] || 0) - Inv.count(p.inv, id)]).find(([, n]) => n > 0);
    if (!lack) return toGiver(`Take what you carry to ${who} in Haven`);
    const [id, n] = lack, at = this._nearest(id, p);
    v.next = `Find ${n} more ${ITEMS[id].name}${ALSO[id] || ''}`;
    if (at) v.where = { x: at.x, z: at.z, label: `${ITEMS[id].name}: ${PLACE_WORD[at.type] || 'building'}` };
  }
  /** the closest building outside Haven that has one lying in it now, low floors first */
  _nearest(item, p) {
    const L = this.sim.loot, w = this.sim.world; let best = null, bd = Infinity;
    for (let i = 0; i < L.spots.length; i++) {
      const s = L.spots[i]; if (s.own) continue; const d = hyp(s.x, s.z, p.x, p.z) + s.f * 25; if (d >= bd || L.get(i)?.item !== item) continue;
      bd = d; best = w.buildings[s.b];
    }
    return best && { x: best.x + best.w / 2 - HALF, z: best.z + best.d / 2 - HALF, type: best.type };
  }

  // --- talking -------------------------------------------------------------------------------------
  /** the story's lines in this person's menu */
  choices(a, p) {
    if (a !== this.giver()) return [];
    if (this.done) return [{ id: 'story:ask', text: 'Heard from Kestrel?' }];
    const C = CHAPTERS[this.chapter], out = [{ id: 'story:ask', text: C.ask }];
    if (C.needs && this._offer(p).length) out.push({ id: 'story:give', text: `Hand over ${this._offer(p).map(([id, n]) => `${n} ${ITEMS[id].name}`).join(', ')}` });
    if (this.chapter === 4 && !this.hold) out.push({ id: 'story:light', text: 'Light the beacon', locked: this.sim.time < this.retryAt || undefined });
    return out;
  }
  _offer(p) {
    const needs = CHAPTERS[this.chapter].needs || {};
    return Object.entries(needs).map(([id, n]) => [id, Math.min(n - (this.got[id] || 0), Inv.count(p.inv, id))]).filter(([, n]) => n > 0);
  }
  _left() { return Object.entries(CHAPTERS[this.chapter].needs || {}).map(([id, n]) => [id, n - (this.got[id] || 0)]).filter(([, n]) => n > 0).map(([id, n]) => `${n} ${ITEMS[id].name}`).join(', '); }
  /** what they say to a story choice */
  choose(a, p, c) {
    this.heard.add(p.id);
    if (c === 'story:ask') {
      if (this.done) return 'Every week, near enough. You did that.';
      const C = CHAPTERS[this.chapter];
      return C.needs ? `${C.talk} Still needed: ${this._left()}.` : this.hold ? 'Hold. Just hold.' : C.talk;
    }
    if (c === 'story:give') {
      const offer = this._offer(p); if (!offer.length) return 'You have nothing I need yet.';
      for (const [id, n] of offer) { if (Inv.take(p.inv, id, n)) this.got[id] = (this.got[id] || 0) + n; }
      p.invDirty = true; if (!this.helpers.includes(p.id)) this.helpers.push(p.id);
      const left = this._left(); if (left) { this.show(); return `Good. Still needed: ${left}.`; }
      this._turn(); return 'That is everything. Now we can do this properly.';
    }
    if (c === 'story:light') { this._light(); return 'Lit. Get to the fence.'; }
    return 'You cannot say that now';
  }

  // --- the call from the tower ---------------------------------------------------------------------
  call(p) {
    if (this.done || this.chapter !== 3) return 'Nobody to call yet';
    if (!this.atTop(p)) return 'You need to be on the top floor of the tallest tower';
    if (p.busy) return null;
    this.sim.combat.anim(p, ANIM.WORK, CALL_S); this.callers.set(p.id, 0);
    p.busy = { until: this.sim.time + CALL_S, story: true, done: () => { if (this.chapter !== 3 || !this.atTop(p)) return null; if (!this.helpers.includes(p.id)) this.helpers.push(p.id); this._turn(); return null; } };
    this.sim.out.to(p.id, { t: 'storyCall', s: CALL_S }); return null;
  }

  // --- turning a chapter ---------------------------------------------------------------------------
  _beat() { const [title, text] = CHAPTERS[this.chapter].beat; this.sim.out.all({ t: 'storyBeat', title, text }); log('story', `chapter ${this.chapter + 1} done`); }
  _reward() {
    const sim = this.sim, H = this.haven();
    for (const id of this.helpers) {
      const p = sim.players.all.get(id); if (!p) continue;
      sim.society.add('haven', id, 6, 'You helped bring Kestrel closer'); p.credit.haven = (p.credit.haven || 0) + 20;
      if (this.chapter === 2) for (const [item, n] of [['medkit', 1], ['antibiotics', 1]]) { const left = Inv.add(p.inv, item, n); if (left) sim.loot.drop(item, left, null, p.x, p.y, p.z, p.node); p.invDirty = true; }
    }
    if (this.chapter === 0) { const E = sim.events.start('drop', { crash: false }); if (E) { E.text = 'Kestrel is sending something down. Listen for the helicopter'; sim.events.show(E); } }
    if (this.chapter === 1) {
      for (const s of sim.structs.all.values()) if (s.owner === 'haven') { s.hp = BUILDABLES[s.def].hp; sim.structs.send(s); }
      if (sim.people.npcs.size) for (const [name, sex, gun, ammo, [dx, dz]] of WATCH) {
        const node = sim.nav.free(sim.world.groundCell(H.x + dx, H.z + dz)); if (node < 0 || [...sim.people.npcs.values()].some(a => a.name === name)) continue;
        sim.people.add({ name, role: 'guard', sex, faction: 'haven', node, home: node, work: node, items: [[gun, 1], ['machete', 1], [ammo, 40], ['bandage', 2]] });
      }
    }
  }
  _turn() {
    this._beat(); this._reward(); this.got = {}; this.helpers = []; this.heard.clear();
    if (this.chapter < CHAPTERS.length - 1) this.chapter++; else this.done = true;
    this.show();
  }

  // --- the siege -----------------------------------------------------------------------------------
  _light() {
    if (this.chapter !== 4 || this.hold || this.done || this.sim.time < this.retryAt) return;
    const t = this.sim.time;
    this.hold = { t0: t, end: t + HOLD_S, wave: 0, away: 0, siren: t, beacon: t, lure: t, pilot: 0 };
    this.sim.out.all({ t: 'storyBeat', title: 'The beacon is lit', text: 'Five minutes. Stay inside Haven. The dead have heard it.' });
    this.show();
  }
  _fail(why) {
    if (this.hold?.pilot) { const E = this.sim.events.list.get(this.hold.pilot); if (E && E.phase !== 'down') this.sim.events.end(E); }
    this.hold = null; this.retryAt = this.sim.time + RETRY_S;
    this.sim.out.all({ t: 'storyBeat', title: 'Kestrel turns back', text: `${why} Light the beacon again when Haven is ready.` });
    this.show();
  }
  _inside() { const H = this.haven(); return [...this.sim.players.online()].filter(p => p.alive && hyp(p.x, p.z, H.x, H.z) <= HOLD_R); }
  _noise(kind) { const H = this.haven(), y = this.sim.world.heightAt(H.x, H.z); this.sim.noise(H.x, y + 2, H.z, kind, { by: 0, node: this.sim.world.groundCell(H.x, H.z) }); }
  _siege(dt) {
    const sim = this.sim, t = sim.time, S = this.hold, H = this.haven(), inside = this._inside();
    if (!inside.length) {
      if (S.away === 0) sim.out.all({ t: 'toast', text: 'Nobody is inside Haven. Get back or Kestrel turns away', tone: 'bad' });
      if ((S.away += dt) >= AWAY_S) return this._fail('There was nobody left to meet it.');
    } else S.away = 0;
    if (t >= S.siren) { S.siren = t + SIREN_EVERY; this._noise('siren'); }
    if (t >= S.beacon) { S.beacon = t + BEACON_EVERY; this._noise('radio'); }
    if (t >= S.lure && sim.horde.lure) { S.lure = t + LURE_EVERY; sim.horde.lure(H.x, H.z, { maxDist: 260, max: 20 }); }
    while (S.wave < WAVES.length && t - S.t0 >= WAVES[S.wave][0]) {
      const [, count, a] = WAVES[S.wave++]; sim.horde.gather?.(H.x, H.z, { max: count, side: a, clear: [...sim.players.online()] });
      const E = sim.events.start('herd', { x: H.x + Math.sin(a) * 130, z: H.z + Math.cos(a) * 130, tx: H.x, tz: H.z });
      if (E) { E.text = `The dead are coming at Haven from the ${dirName(H.x, H.z, E.x, E.z)}`; sim.events.show(E); }
      sim.out.all({ t: 'toast', text: S.wave === 1 ? 'They heard it. Hold the fence' : S.wave === WAVES.length ? 'The last of them. Hold on' : 'More of them', tone: 'bad' });
    }
    if (!S.pilot && S.end - t <= PILOT_LEAD) {
      const E = sim.events.start('drop', { x: H.x + 14, z: H.z - 10, crash: false });
      if (E) { S.pilot = E.id; E.name = 'Kestrel'; E.text = 'Kestrel is coming in over Haven. Hold on'; sim.events.show(E); }
      else S.pilot = -1; // no open ground: the clock alone decides
    }
    if (t >= S.end) {
      const E = sim.events.list.get(S.pilot);
      if (E && E.phase !== 'down' && t < S.end + 45) return; // still on its way in
      this.helpers = inside.map(p => p.id); this.hold = null; return this._turn();
    }
  }

  tick(dt) {
    for (const [id] of this.callers) {
      const p = this.sim.players.all.get(id);
      if (!p || !p.alive || !p.busy?.story) { this.callers.delete(id); continue; }
      if (this.sim.time >= this.callers.get(id)) { this.callers.set(id, this.sim.time + CALL_EVERY); this.sim.noise(p.x, p.y + 1, p.z, 'radio', { by: p.id, node: p.node }); }
    }
    if (this.hold) this._siege(dt);
    if ((this.acc += dt) >= GUIDE_EVERY) { this.acc = 0; this.show(); }
  }

  // --- saving ----------------------------------------------------------------------------------------
  // a siege does not survive a restart: the beacon can simply be lit again
  serialize() { return { chapter: this.chapter, got: this.got, helpers: this.helpers, done: this.done, heard: [...this.heard], told: [...this.told] }; }
  restore(d) { this.chapter = Math.max(0, Math.min(CHAPTERS.length - 1, d.chapter | 0)); this.got = { ...d.got }; this.helpers = [...(d.helpers || [])]; this.done = !!d.done; this.heard = new Set(d.heard); this.told = new Set(d.told); }
}
