// The story: Last Signal. Somebody is flying the supply drops, and Haven wants to talk to them. Seven chapters, shared by
// everyone on the server (there is one Haven and one radio), saved with the world, and never lost on death.
//   1 Static          Oren builds a set that can talk back.
//   2 Walls first     Edda makes Haven sound before anyone keys a transmitter.
//   3 Clean bill      Amara clears the fever, or the pilot will not land.
//   4 A longer ear    an aerial off the works at Harlow.
//   5 The long climb  somebody calls from the top of the tallest tower.
//   6 Landing lights  from the pilot's own station.
//   7 Hold Haven      light the beacon and keep the settlement until the helicopter is down.
// Beside it, each of the eight outer places holds somebody to decide about (server/game/sides.js); Haven grows with
// what is done for it, and a new rank on the road brings a calling to choose (server/game/callings.js).
// The client only draws what view() says, so the words and the rules live here.
// Each player also gets `next`, one line saying what to do now, and the compass mark that goes with it.
// Wire: `story` (the view for that player; after welcome and whenever it changes), `storyBeat {title, text, hint?}`,
// `storyCall {s, text}` (a slow thing started), client `interact {kind:'story', id}` (0 the tower, else one of the view's
// `points`), dialog choices `story:*`, and `dialog` with a negative npc for a decision that has no person to stand for it.
import { HALF, FLOOR_H, DAY_SECONDS, NF } from '../../shared/constants.js';
import { PLACES } from '../../shared/places.js';
import { rankOf } from '../../shared/progress.js';
import { ITEMS } from '../../shared/items.js';
import { BUILDABLES } from '../../shared/buildables.js';
import { ANIM } from '../../shared/protocol.js';
import * as Inv from './inv.js';
import { SIDES, RADIO } from './sides.js';
import { CALLINGS, has, pending } from './callings.js';
import { dirName } from './events.js';
import { hyp, log } from './util.js';

export const CALL_S = 10, HOLD_S = 300, HOLD_R = 90, AWAY_S = 30, RETRY_S = 90, FETCH_S = 8, REACH = 3;
/** what buys a way back in, left at the gate by somebody Haven has turned away */
export const AMENDS = [{ id: 'food', text: 'Leave food for the store', needs: { beans: 4 } }, { id: 'scrap', text: 'Leave scrap for the wall', needs: { scrap: 8 } }, { id: 'meds', text: 'Leave dressings for the sick', needs: { bandage: 4 } }];
const GATE_ID = 50, GATE_NPC = -300;
/** deeds at which Haven becomes something more */
export const LEVELS_AT = [3, 8, 14];
const LEVEL_WORDS = ['Haven is holding on', 'Haven keeps a store: draw rations from Marta each day', 'Haven has grown: a new watcher, and better rations', 'Haven is a town: the fullest store there is'];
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
  { id: 'static', kind: 'bring', title: 'Static', giver: 'Oren Tak', ask: 'About the radio', needs: { electronics: 4, scrap: 6 },
    brief: 'The supply drops are not luck. Someone is flying them.',
    talk: 'Those crates do not fall by themselves. Somebody up there is choosing where. Bring me electronics and scrap and I will build something that can ask them why.',
    beat: ['Somebody answers', '"This is Kestrel. Anyone on this band? Anyone at all?"'] },
  { id: 'walls', kind: 'bring', title: 'Walls first', giver: 'Edda Kvist', ask: 'Oren got an answer', needs: { plank: 16, nails: 40 },
    brief: 'A transmitter is loud. Haven has to stand before anyone keys it.',
    talk: 'Oren wants to shout at the sky. Fine. Everything that hears it walks here. Planks and nails first, or he keys that thing over my dead body.',
    beat: ['The walls are sound', 'People heard the hammering. Two of them have come to stand watch.'] },
  { id: 'bill', kind: 'bring', title: 'Clean bill', giver: 'Amara Lind', ask: 'What does the pilot want?', needs: { bandage: 8, antibiotics: 2, water: 6 },
    brief: 'Kestrel will not set down where there is fever.',
    talk: 'Kestrel asked one thing: is there fever in your camp? If I cannot say no and mean it, that bird never lands. Bandages, antibiotics and clean water.',
    beat: ['No fever in Haven', '"Good. Then we can talk about landing. I can barely hear you, Haven. Get higher."'] },
  { id: 'aerial', kind: 'fetch', title: 'A longer ear', giver: 'Oren Tak', ask: 'What did we miss?', site: 'ironworks', at: ['warehouse', 1], verb: 'Strip the aerial', goal: 'Take the aerial from the works at Harlow',
    brief: 'The set hears too little. There is an aerial at Harlow Ironworks.',
    talk: 'I caught one word in five. The ironworks out east ran their own band, and the aerial is still on a rack in the warehouse. Unbolting it will not be quiet.',
    beat: ['A longer ear', '"There you are. Haven, you have a bad aerial no longer. Now get it up high."'] },
  { id: 'climb', kind: 'call', title: 'The long climb', giver: 'Oren Tak', ask: 'How do we get higher?', goal: 'Call Kestrel from the top of the tallest tower',
    brief: 'From the ground the set only whispers. Call from the tallest tower.',
    talk: 'From down here we are a whisper. The tallest tower downtown clears everything. Take the stairs all the way up and call from the top floor. The stairs will not be empty.',
    beat: ['Loud and clear', '"Light a beacon when you are ready and keep it burning. I need five minutes to find you. So will everything else."'] },
  { id: 'lights', kind: 'fetch', title: 'Landing lights', giver: 'Marta Voss', ask: 'Where does she put down?', site: 'station', at: ['warehouse', 0], verb: 'Pack the landing lights', goal: 'Take the landing lights from Kestrel Station',
    brief: 'Kestrel cannot put down in the dark. Her station has lights.',
    talk: 'She asks for lights and we have candles. She says her own station has a set in the store shed. Bring it here before she changes her mind.',
    beat: ['Lights for Kestrel', '"You went to my station. I have not been able to. Thank you. Light them when you are ready to hold."'] },
  { id: 'hold', kind: 'hold', title: 'Hold Haven', giver: 'Marta Voss', ask: 'About the beacon', goal: 'Light the beacon, then hold Haven until Kestrel lands',
    brief: 'Light the beacon and keep Haven until Kestrel is down.',
    talk: 'Once it is lit it does not go out. Five minutes. Eat first, load everything, and stay inside the fence.',
    beat: ['Haven holds', 'Kestrel lifts the sick out over what is left of the herd. "Keep that set warm. I will be back."'] },
];
const WATCH = [{ name: 'Cass Ilves', sex: 'f', role: 'guard', gun: 'rifle', ammo: 'ammo_762', line: 'Somebody has to watch while you sleep.' },
  { name: 'Hollis Grant', sex: 'm', role: 'guard', gun: 'shotgun', ammo: 'ammo_12g', line: 'I heard hammers. Hammers mean people.' }];

export class Story {
  constructor(sim) {
    this.sim = sim; this.chapter = 0; this.got = {}; this.helpers = []; this.done = false; this.hold = null; this.retryAt = 0; this.callers = new Map(); this.partial = new Map(); this.acc = 0;
    this.heard = new Set(); this.told = new Set(); this.sent = new Map();   // who has asked about this chapter, who has had the opening, what each last got
    this.found = new Set(); this.sides = {}; this.level = 0; this.rations = {}; this.radioDay = 0; this.spots = new Map();
  }
  // --- places --------------------------------------------------------------------------------------
  haven() { const s = this.sim.world.sites.find(q => q.id === 'haven'); return { x: s.x - HALF, z: s.z - HALF, r: s.r }; }
  /** the tallest tower in the world */
  tower() {
    if (!this._tower) this._tower = this.sim.world.buildings.filter(b => b.type === 'tower' || b.type === 'highrise').reduce((best, b) => !best || b.floors > best.floors ? b : best, null);
    return this._tower;
  }
  get C() { return CHAPTERS[this.chapter]; }
  place(id) { const s = this.sim.world.sites.find(q => q.id === id); return s && { x: s.x - HALF, z: s.z - HALF, r: s.r, name: s.name }; }
  /** a standing spot on the ground floor of the nth building of a type at a place */
  spot(site, [type, nth]) {
    const key = `${site}:${type}:${nth}`; if (this.spots.has(key)) return this.spots.get(key);
    const w = this.sim.world, at = w.buildings.filter(b => b.site === site), list = at.filter(b => b.type === type), b = list.length ? list[nth % list.length] : at[0]; let out = null;
    if (b) for (const r of b.layout.rooms.filter(q => q.f === 0 && !['corridor', 'stairs', 'bath'].includes(q.kind))) {
      // the free cell nearest the middle of the room: the very middle may have a table on it
      const mx = r.x + (r.w >> 1), mz = r.z + (r.d >> 1), cells = [];
      for (let z = r.z; z < r.z + r.d; z++) for (let x = r.x; x < r.x + r.w; x++) cells.push([Math.abs(x - mx) + Math.abs(z - mz), x, z]);
      const free = cells.sort((a, c) => a[0] - c[0]).find(([, x, z]) => !(w.flags[w.bnode(b, 0, x, z)] & NF.BLOCKED)); if (!free) continue;
      const n = w.bnode(b, 0, free[1], free[2]); out = { x: w.worldX(n), y: +w.nodeY(n, w.worldX(n), w.worldZ(n)).toFixed(2), z: w.worldZ(n), node: n, b: b.id }; break;
    }
    this.spots.set(key, out); return out;
  }
  /** just outside Haven's gate: where somebody who is not let in can still be heard */
  gate() {
    if (this._gate) return this._gate;
    const w = this.sim.world, f = w.fences.find(q => q.site === 'haven'), g = f.gates[0];
    const n = this.sim.nav.free(w.groundCell((g.dir === 1 ? f.x1 + 2 : f.x0 - 3) - HALF, g.at + g.w / 2 - HALF)), x = w.worldX(n), z = w.worldZ(n);
    return (this._gate = { x, y: +w.nodeY(n, x, z).toFixed(2), z, node: n });
  }
  /** Haven, or the one the story goes through, will not have this player */
  shunned(p) { const g = this.giver(); return ['banished', 'kill'].includes(this.sim.society.standing('haven', p.id)) || (!!g && this.sim.people.op(g, p) < -30); }
  /** the one the story needs can be woken for it, and following them indoors is not breaking in */
  wakes(a) { return !this.done && a === this.giver(); }
  expects(p, b) { const g = !this.done && this.giver(); return !!g && this.sim.world.bOf[g.node] === b.id; }
  /** somebody who dies defending Haven gets up again inside it */
  rally(p) { const H = this.haven(); return this.hold && !this.shunned(p) && hyp(p.x, p.z, H.x, H.z) <= HOLD_R ? this.sim.nav.free(this.sim.world.groundCell(H.x, H.z)) : -1; }
  /** everything that can be pressed right now: the chapter's own errand, then the places', then the gate */
  points(p = null) {
    const out = [], C = this.C;
    if (p && (this.shunned(p) || (!this.done && !this.giver()))) out.push({ id: GATE_ID, ...this.gate(), label: 'Haven\'s gate', verb: 'Call through the gate' });
    if (!this.done && C.kind === 'fetch') { const s = this.spot(C.site, C.at); if (s) out.push({ id: 1, ...s, label: C.verb, verb: C.verb }); }
    SIDES.forEach((S, i) => {
      if (!this.found.has(S.id)) return; const state = this.sides[S.id];
      if (!state) { const s = this.spot(S.id, S.note); if (s) out.push({ id: 10 + i, ...s, label: S.read, verb: S.read }); }
      else if (state.stage === 'read') { const s = this.spot(S.id, S.who); if (s) out.push({ id: 30 + i, ...s, label: S.meet, verb: S.meet }); }
    });
    return out;
  }
  _near(p, s) { return hyp(p.x, p.z, s.x, s.z) <= REACH && Math.abs(p.y - s.y) < 2; }
  atTop(p) { const b = this.tower(), w = this.sim.world; return !!b && w.bOf[p.node] === b.id && w.floorOf(p.node) >= b.floors - 1; }
  /** who to talk to for this chapter. People die for good, so someone else in Haven takes over. */
  giver() {
    const all = [...this.sim.people.npcs.values()].filter(a => a.alive && a.faction === 'haven' && !a.boss && !a.missing), want = this.C.giver;
    return all.find(a => a.name === want) || all.find(a => a.name === 'Marta Voss') || all[0] || null;
  }

  // --- what the client draws -----------------------------------------------------------------------
  view(p = null) {
    const C = this.C, H = this.haven(), b = this.tower(), who = this.giver()?.name || C.giver;
    const v = { t: 'story', n: this.chapter + 1, of: CHAPTERS.length, title: C.title, brief: C.brief, done: this.done, hold: 0, call: false, goals: [], where: null, next: '', points: [], extra: [], book: this._book(p) };
    v.points = this.points(p).filter(q => !p || hyp(p.x, p.z, q.x, q.z) < 200).map(q => ({ id: q.id, x: q.x, y: q.y, z: q.z, label: q.label, verb: q.verb }));
    if (this.done) v.brief = 'Haven got through. Kestrel is coming back.';
    else if (C.kind === 'bring') {
      v.goals = Object.entries(C.needs).map(([id, n]) => ({ text: ITEMS[id].name, have: this.got[id] || 0, goal: n }));
      v.where = { x: H.x, z: H.z, label: `${who}, Haven` };
    } else if (C.kind === 'fetch') {
      const s = this.spot(C.site, C.at); v.goals = [{ text: C.goal, have: 0, goal: 1 }]; if (s) v.where = { x: s.x, z: s.z, label: this.place(C.site).name };
    } else if (C.kind === 'call' && b) {
      v.call = true; v.goals = [{ text: C.goal, have: 0, goal: 1 }];
      v.where = { x: b.x + b.w / 2 - HALF, z: b.z + b.d / 2 - HALF, y: +(b.baseY + (b.floors - 1) * FLOOR_H).toFixed(2), w: b.w, d: b.d, floors: b.floors, label: 'Tallest tower' };
    } else if (this.hold) {
      v.hold = Math.max(1, Math.ceil(this.hold.end - this.sim.time)); v.goals = [{ text: 'Stay inside Haven', have: 0, goal: 1 }]; v.where = { x: H.x, z: H.z, label: 'Haven' };
    } else {
      v.goals = [{ text: 'Light the beacon', have: 0, goal: 1 }]; v.where = { x: H.x, z: H.z, label: `${who}, Haven` };
    }
    if (p) { if (!this.done) this._guide(p, v); this._beside(p, v); }
    return v;
  }
  /** what is going on where this player is standing, and anything else waiting for them */
  _beside(p, v) {
    for (const S of SIDES) {
      const at = this.place(S.id), state = this.sides[S.id]; if (!at || !this.found.has(S.id) || state?.stage === 'done' || hyp(p.x, p.z, at.x, at.z) > at.r + 60) continue;
      v.extra.push(`${at.name}: ${state ? S.meet : S.read}`); if (state?.until) v.extra.push(`Before ${this._when(state.until)}`);
      if (this.done) { const s = this.spot(S.id, state ? S.who : S.note); if (s) v.where = { x: s.x, z: s.z, label: at.name }; }
      break;
    }
    if (pending(p, rankOf(p.record?.done || []))) v.extra.push('A new calling to choose: see Marta in Haven');
  }
  _when(t) { const days = (t - this.sim.time) / DAY_SECONDS; return days > 1 ? 'two days pass' : days > .5 ? 'a day passes' : 'the day is out'; }
  /** the lines of the field book's story page */
  _book(p) {
    const out = [`Places found: ${this.found.size} of ${SIDES.length}`, `${LEVEL_WORDS[this.level]}.`];
    for (const S of SIDES) { if (!this.found.has(S.id)) continue; const state = this.sides[S.id], name = this.place(S.id).name; out.push(state?.stage === 'done' ? `${name}. ${this._fate(S, state)}` : `${name}: ${state ? 'somebody is waiting for an answer' : 'something to look into'}.`); }
    for (const [i, pair] of CALLINGS.entries()) { const c = pair.find(q => q.id === p?.record?.calls?.[i]); if (c) out.push(`Calling: ${c.name}. ${c.does}.`); }
    return out;
  }
  _fate(S, state) { return state.choice === 'late' ? S.late : S.options.find(o => o.id === state.choice)?.fate || ''; }
  _chose(flag) { return SIDES.map(S => S.options.find(o => o.id === this.sides[S.id]?.choice)).filter(o => o && o[flag]); }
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
    const C = this.C, H = this.haven(), g = this.giver(), who = g?.name || C.giver;
    const inHaven = Math.abs(p.x - H.x) <= H.r && Math.abs(p.z - H.z) <= H.r, atGate = !inHaven && Math.abs(p.x - H.x) <= H.r + 18 && Math.abs(p.z - H.z) <= H.r + 18;
    const toGiver = text => {
      if (g && inHaven) v.where = { x: Math.round(g.x / 3) * 3, z: Math.round(g.z / 3) * 3, label: who };
      else v.where = { x: H.x, z: H.z, label: `${who}, Haven` };
      v.next = atGate ? 'Stand at Haven\'s gate and a guard will let you in' : g && inHaven && this.sim.people.asleep(g) ? `Wake ${who}: press E` : text;
    };
    if (this.shunned(p) || !g) {
      const G = this.gate(); v.where = { x: G.x, z: G.z, label: 'Haven\'s gate' };
      v.next = g ? 'Haven will not have you. Call through the gate to make it right' : 'Nobody is left in Haven. Use the set at the gate'; return;
    }
    if (this.hold) { v.next = 'Stay inside Haven until Kestrel is down'; return; }
    if (this.sim.society.standing('haven', p.id) === 'wanted' && (g.role === 'leader' || g.role === 'guard')) return toGiver(`Haven says you owe it. Talk to ${who} and settle up`);
    if (C.kind === 'call') {
      const b = this.tower(); if (!b) return; const inside = this.sim.world.bOf[p.node] === b.id;
      v.next = this.atTop(p) ? 'Press E to call Kestrel' : inside ? `Climb: floor ${this.sim.world.floorOf(p.node) + 1} of ${b.floors}` : 'Go to the tallest tower and take the stairs up'; return;
    }
    if (!this.heard.has(p.id) && !(C.kind === 'fetch' && this.heard.size)) return toGiver(inHaven ? `Find ${who} and press E to talk` : `Go to Haven and talk to ${who}`);
    if (C.kind === 'fetch') { const s = this.spot(C.site, C.at); v.next = s && this._near(p, s) ? `Press E: ${C.verb.toLowerCase()}` : `${C.goal}. Follow the mark`; return; }
    if (C.kind === 'hold') return toGiver(`When Haven is ready, tell ${who} to light the beacon`);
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
      const s = L.spots[i]; if (s.own || w.buildings[s.b].site === 'haven') continue; const d = hyp(s.x, s.z, p.x, p.z) + s.f * 25; if (d >= bd || L.get(i)?.item !== item) continue;
      bd = d; best = w.buildings[s.b];
    }
    return best && { x: best.x + best.w / 2 - HALF, z: best.z + best.d / 2 - HALF, type: best.type };
  }

  // --- talking -------------------------------------------------------------------------------------
  /** the story's lines in this person's menu */
  choices(a, p) {
    const out = [], C = this.C;
    if (a === this.quartermaster()) {
      if (this.level > 0 && this.rations[p.id] !== this.sim.day) out.push({ id: 'story:rations', text: 'Draw today\'s rations' });
      if (pending(p, rankOf(p.record?.done || []))) out.push({ id: 'story:calling', text: 'What should I be for Haven?' });
    }
    if (a !== this.giver()) return out;
    if (this.done) return [{ id: 'story:ask', text: 'Heard from Kestrel?' }, ...out];
    const mine = [{ id: 'story:ask', text: C.ask }];
    if (C.kind === 'bring' && this._offer(p).length) mine.push({ id: 'story:give', text: `Hand over ${this._offer(p).map(([id, n]) => `${n} ${ITEMS[id].name}`).join(', ')}` });
    if (C.kind === 'hold' && !this.hold) mine.push({ id: 'story:light', text: 'Light the beacon', locked: this.sim.time < this.retryAt || undefined });
    return [...mine, ...out];
  }
  /** Marta keeps the store; if she is gone, whoever the story is talking through does */
  quartermaster() { return [...this.sim.people.npcs.values()].find(a => a.alive && a.name === 'Marta Voss' && !a.boss) || this.giver(); }
  _offer(p) {
    const needs = this.C.needs || {};
    return Object.entries(needs).map(([id, n]) => [id, Math.min(n - (this.got[id] || 0), Inv.count(p.inv, id))]).filter(([, n]) => n > 0);
  }
  _left() { return Object.entries(this.C.needs || {}).map(([id, n]) => [id, n - (this.got[id] || 0)]).filter(([, n]) => n > 0).map(([id, n]) => `${n} ${ITEMS[id].name}`).join(', '); }
  _give(p, items) { for (const [item, n] of items) { const left = Inv.add(p.inv, item, n); if (left) this.sim.loot.drop(item, left, null, p.x, p.y, p.z, p.node); } p.invDirty = true; }
  _rations(p) {
    if (this.rations[p.id] === this.sim.day) return 'You have had today\'s. Tomorrow.';
    const items = [['water', 2], ['beans', 2]]; if (this.level >= 2) items.push(['bandage', 2], ['ammo_9mm', 15]); if (this.level >= 3) items.push(['medkit', 1], ['ammo_12g', 8]); if (this._chose('apples').length) items.push(['apple', 4]);
    this.rations[p.id] = this.sim.day; this._give(p, has(p, 'quartermaster') ? items.map(([i, n]) => [i, n * 2]) : items); return 'Your share. Haven looks after its own.';
  }
  /** what they say to a story choice */
  choose(a, p, c) {
    if (c === 'story:rations') return this._rations(p);
    if (c === 'story:calling') { this._offerCalling(p); return null; }
    this.heard.add(p.id);
    if (c === 'story:ask') {
      if (this.done) return 'Every week, near enough. You did that.';
      const C = this.C;
      return C.kind === 'bring' ? `${C.talk} Still needed: ${this._left()}.` : this.hold ? 'Hold. Just hold.' : C.talk;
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

  // --- decisions with nobody standing there: the places, and callings ------------------------------
  _ask(p, npc, name, text, choices) { this.sim.out.to(p.id, { t: 'dialog', npc, name, role: '', text, choices }); }
  _offerCalling(p) {
    const pair = pending(p, rankOf(p.record?.done || [])); if (!pair) return;
    this._ask(p, -200, 'Your calling', 'You have earned your place. What will you be better at, for good?', [...pair.map(c => ({ id: c.id, text: `${c.name}: ${c.does.toLowerCase()}` })), { id: 'bye', text: 'Think about it' }]);
  }
  _meet(p, i) {
    const S = SIDES[i], lack = o => Object.entries(o.needs || {}).some(([id, n]) => Inv.count(p.inv, id) < n);
    const wants = o => o.needs ? ` (${Object.entries(o.needs).map(([id, n]) => `${n} ${ITEMS[id].name}`).join(', ')})` : '';
    this._ask(p, -(100 + i), S.name, S.ask, [...S.options.map(o => ({ id: o.id, text: o.text + wants(o), locked: lack(o) || undefined })), { id: 'bye', text: 'Not now' }]);
  }
  _atGate(p) {
    const wants = o => ` (${Object.entries(o.needs).map(([id, n]) => `${n} ${ITEMS[id].name}`).join(', ')})`, lack = o => Object.entries(o.needs).some(([id, n]) => Inv.count(p.inv, id) < n);
    if (this.shunned(p)) return this._ask(p, GATE_NPC, 'Sentry at the gate', 'Not one step further. People got hurt. What have you brought to make it right?', [...AMENDS.map(o => ({ id: o.id, text: o.text + wants(o), locked: lack(o) || undefined })), { id: 'bye', text: 'Walk away' }]);
    const out = []; if (this.C.kind === 'bring' && this._offer(p).length) out.push({ id: 'story:give', text: 'Leave what the job needs' }); if (this.C.kind === 'hold' && !this.hold) out.push({ id: 'story:light', text: 'Light the beacon', locked: this.sim.time < this.retryAt || undefined });
    this._ask(p, GATE_NPC, 'The set at the gate', this.C.talk, [...out, { id: 'bye', text: 'Leave' }]);
  }
  /** Haven starts over with somebody */
  _forgive(p) {
    const sim = this.sim, S = sim.society;
    S.add('haven', p.id, -S.get('haven', p.id), 'Haven gives you one more chance'); S.clearFine(p.id); S.crimes = S.crimes.filter(c => c.by !== p.id);
    for (const a of sim.people.npcs.values()) if (a.faction === 'haven') { if (a.op[p.id] < 0) a.op[p.id] = 0; delete a.angry?.[p.id]; }
  }
  /** a dialog answer whose npc is below zero */
  answer(p, npc, choice) {
    if (choice === 'bye' || choice === undefined) return null;
    if (npc === GATE_NPC) {
      if (!this._near(p, this.gate())) return 'Too far away';
      if (this.shunned(p)) {
        const o = AMENDS.find(q => q.id === choice); if (!o || Object.entries(o.needs).some(([id, n]) => Inv.count(p.inv, id) < n)) return 'You do not have what that takes';
        for (const [id, n] of Object.entries(o.needs)) Inv.take(p.inv, id, n);
        p.invDirty = true; this._forgive(p); this._ask(p, npc, 'Sentry at the gate', 'All right. Once. Keep your head down in there.', [{ id: 'bye', text: 'Leave' }]); this.show(); return null;
      }
      if (this.giver() || !['story:give', 'story:light'].includes(choice)) return 'Nobody there';
      this.choose(null, p, choice); return null;
    }
    if (npc === -200) {
      const c = pending(p, rankOf(p.record?.done || []))?.find(q => q.id === choice); if (!c) return 'You cannot choose that now';
      (p.record.calls ||= []).push(c.id); this.sim.players.sendProg(p); this.sim.out.to(p.id, { t: 'storyBeat', title: c.name, text: `${c.does}.` }); this.show(); return null;
    }
    const i = -npc - 100, S = SIDES[i], o = S?.options.find(q => q.id === choice); if (!o || this.sides[S.id]?.stage !== 'read') return 'That has been settled';
    const at = this.spot(S.id, S.who); if (!at || !this._near(p, at)) return 'Too far away';
    if (Object.entries(o.needs || {}).some(([id, n]) => Inv.count(p.inv, id) < n)) return 'You do not have what that takes';
    for (const [id, n] of Object.entries(o.needs || {})) Inv.take(p.inv, id, n);
    p.invDirty = true; this._resolve(p, S, o, at); this._ask(p, npc, S.name, o.say, [{ id: 'bye', text: 'Leave' }]); return null;
  }
  _resolve(p, S, o, at) {
    const sim = this.sim; this.sides[S.id] = { stage: 'done', choice: o.id, by: p.id };
    if (o.gift) this._give(p, o.gift);
    if (o.loot) for (const [item, n] of o.loot) sim.loot.drop(item, Math.min(n, ITEMS[item].stack), ITEMS[item].kind === 'weapon' ? { mag: ITEMS[item].mag } : null, at.x, at.y, at.z, at.node);
    if (o.loud) { sim.noise(at.x, at.y + 1, at.z, 'car_alarm', { by: p.id, node: at.node }); sim.horde.gather?.(at.x, at.z, { max: 30, from: 40, to: 80, clear: [...sim.players.online()] }); }
    if (o.rep) sim.society.add('haven', p.id, o.rep, 'You told Haven about the ferryman');
    if (o.haven) { sim.society.add('haven', p.id, Math.min(8, o.haven * 2), `You did right by ${this.place(S.id).name}`); p.credit.haven = (p.credit.haven || 0) + 10 * o.haven; }
    if (o.join) this._join(o.join);
    if (o.plate) this._mend();
    sim.out.all({ t: 'storyBeat', title: S.title, text: o.fate }); log('story', `${S.id}: ${o.id}`);
    this._grow(); this.show();
  }

  // --- Haven ----------------------------------------------------------------------------------------
  /** chapters turned and people helped */
  deeds() { return this.chapter + (this.done ? 1 : 0) + this._chose('haven').reduce((n, o) => n + o.haven, 0); }
  _grow() {
    const to = LEVELS_AT.filter(n => this.deeds() >= n).length;
    while (this.level < to) {
      this.level++; this.sim.out.all({ t: 'storyBeat', title: 'Haven grows', text: `${LEVEL_WORDS[this.level]}.` });
      if (this.level === 2) this._join({ name: 'Mara Quill', sex: 'f', role: 'guard', gun: 'rifle', ammo: 'ammo_762', line: 'Heard Haven was worth standing on a wall for.' });
      if (this.level === 3) this._mend();
    }
  }
  /** somebody comes to live at Haven, for as long as they stay alive */
  _join({ name, sex, role, gun, ammo, line }) {
    const sim = this.sim, H = this.haven(); if (!sim.people.npcs.size || [...sim.people.npcs.values()].some(a => a.name === name)) return;
    const i = [...sim.people.npcs.values()].filter(a => a.faction === 'haven').length, a = i * 2.4, node = sim.nav.free(sim.world.groundCell(H.x + Math.sin(a) * 14, H.z + Math.cos(a) * 14)); if (node < 0) return;
    const items = gun ? [[gun, 1], ['machete', 1], [ammo, 40], ['bandage', 2]] : [['knife', 1]];
    sim.people.add({ name, role, sex, faction: 'haven', node, home: node, work: node, items }).line = line;
  }
  /** Haven's own walls and gates made whole, and more than whole once the smith has been at them */
  _mend() {
    const plated = this._chose('plate').length;
    for (const s of this.sim.structs.all.values()) if (s.owner === 'haven') { s.hp = BUILDABLES[s.def].hp * (plated ? 1.6 : 1); this.sim.structs.send(s); }
  }

  // --- the call from the tower ---------------------------------------------------------------------
  call(p, id = 0) {
    if (id === 0) {
      if (this.done || this.C.kind !== 'call') return 'Nobody to call yet';
      if (!this.atTop(p)) return 'You need to be on the top floor of the tallest tower';
      return this._slow(p, CALL_S, 'Calling Kestrel, stay still', () => this.atTop(p));
    }
    const at = this.points(p).find(q => q.id === id); if (!at) return 'Nothing there';
    if (!this._near(p, at)) return 'Too far away';
    if (id === GATE_ID) { this._atGate(p); return null; }
    if (id === 1) return this._slow(p, FETCH_S, `${this.C.verb}, stay still`, () => this._near(p, at));
    if (id >= 30) { this._meet(p, id - 30); return null; }
    const S = SIDES[id - 10]; this.sides[S.id] = { stage: 'read', ...(S.days ? { until: this.sim.time + S.days * DAY_SECONDS } : {}) };
    this.sim.out.to(p.id, { t: 'storyBeat', title: S.title, text: S.log }); this.show(); return null;
  }
  /** something that takes a while and can be heard: moving off or being hurt stops it, and the next go starts where it stopped */
  _slow(p, seconds, text, still) {
    if (p.busy) return null;
    const chapter = this.chapter, key = `${p.id}:${chapter}`, left = seconds - (this.partial.get(key) || 0); this.sim.combat.anim(p, ANIM.WORK, left); this.callers.set(p.id, { next: 0, since: this.sim.time, key, seconds });
    p.busy = { until: this.sim.time + left, story: true, done: () => { if (this.chapter !== chapter || !still()) return null; if (!this.helpers.includes(p.id)) this.helpers.push(p.id); this._turn(); return null; } };
    this.sim.out.to(p.id, { t: 'storyCall', s: left, text }); return null;
  }

  // --- turning a chapter ---------------------------------------------------------------------------
  _beat() { const [title, text] = this.C.beat; this.sim.out.all({ t: 'storyBeat', title, text }); log('story', `chapter ${this.chapter + 1} done`); }
  _reward() {
    const sim = this.sim;
    for (const id of this.helpers) {
      const p = sim.players.all.get(id); if (!p) continue;
      sim.society.add('haven', id, 6, 'You helped bring Kestrel closer'); p.credit.haven = (p.credit.haven || 0) + 20;
      if (this.C.id === 'bill') this._give(p, [['medkit', 1], ['antibiotics', 1]]);
    }
    if (this.C.id === 'static') { const E = sim.events.start('drop', { crash: false }); if (E) { E.text = 'Kestrel is sending something down. Listen for the helicopter'; sim.events.show(E); } }
    if (this.C.id === 'walls') {
      this._mend();
      for (const who of WATCH) this._join(who);
    }
  }
  _turn() {
    this._beat(); this._reward(); this.got = {}; this.helpers = []; this.heard.clear(); this.partial.clear();
    if (this.chapter < CHAPTERS.length - 1) this.chapter++; else { this.done = true; this._epilogue(); }
    this._grow(); this.show();
  }

  /** how everybody ended up */
  _epilogue() {
    for (const S of SIDES) { const state = this.sides[S.id]; if (state?.stage === 'done') this.sim.out.all({ t: 'storyBeat', title: this.place(S.id).name, text: this._fate(S, state), quiet: true }); }
  }

  // --- the siege -----------------------------------------------------------------------------------
  _light() {
    if (this.C.kind !== 'hold' || this.hold || this.done || this.sim.time < this.retryAt) return;
    const t = this.sim.time, early = this._chose('early').length, length = HOLD_S - (early ? 60 : 0);
    this.hold = { t0: t, end: t + length, wave: 0, away: 0, siren: t, beacon: t, lure: t, pilot: 0 };
    this.sim.out.all({ t: 'storyBeat', title: 'The beacon is lit', text: `${early ? 'Kestrel is fuelled and close: four' : 'Five'} minutes. Stay inside Haven. The dead have heard it.` });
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
      const k = S.wave++, [, base, a] = WAVES[k];
      // what was done out there is counted tonight
      if (k === 2 && this._chose('charges').length) { sim.out.all({ t: 'storyBeat', title: 'The haul road', text: 'Ferrante fires his charges. A whole column of the dead never arrives.' }); sim.noise(H.x - 180, sim.world.heightAt(H.x - 180, H.z) + 1, H.z, 'explosion', { by: 0, node: sim.world.groundCell(H.x - 180, H.z) }); continue; }
      const count = base + (k === 0 ? this._chose('dead').reduce((n, o) => n + o.dead, 0) : 0); sim.horde.gather?.(H.x, H.z, { max: count, side: a, clear: [...sim.players.online()] });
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
      const p = this.sim.players.all.get(id), c = this.callers.get(id);
      if (!p || !p.alive || !p.busy?.story) { this.partial.set(c.key, Math.min(c.seconds - 2, (this.partial.get(c.key) || 0) + this.sim.time - c.since)); this.callers.delete(id); continue; }
      if (this.sim.time >= c.next) { c.next = this.sim.time + CALL_EVERY; this.sim.noise(p.x, p.y + 1, p.z, 'radio', { by: p.id, node: p.node }); }
    }
    if (this.hold) this._siege(dt);
    if ((this.acc += dt) >= GUIDE_EVERY) { this.acc = 0; this._watch(); this.show(); }
  }

  /** who has walked into a new place, who has waited too long, and what the morning radio says */
  _watch() {
    const sim = this.sim, online = [...sim.players.online()].filter(p => p.alive); if (!online.length) return;
    for (const P of PLACES) {
      if (this.found.has(P.id)) continue; const at = this.place(P.id); if (!at || !online.some(p => hyp(p.x, p.z, at.x, at.z) < at.r + 20)) continue;
      this.found.add(P.id); sim.out.all({ t: 'storyBeat', title: at.name, text: `A new place in the field book. ${this.found.size} of ${PLACES.length} found.` });
    }
    for (const S of SIDES) {
      const state = this.sides[S.id]; if (!state?.until || state.stage !== 'read' || sim.time < state.until) continue;
      this.sides[S.id] = { stage: 'done', choice: 'late' }; sim.out.all({ t: 'storyBeat', title: S.title, text: S.late });
    }
    if (sim.day !== this.radioDay && sim.hour >= 8) {
      const first = !this.radioDay; this.radioDay = sim.day; if (first) return;
      const lines = RADIO[this.done ? 'done' : this.C.id], text = lines[sim.day % lines.length];
      sim.out.all({ t: 'chat', from: 'Radio', text }); sim.out.all({ t: 'storyBeat', title: 'Morning radio', text, quiet: true });
    }
  }

  // --- saving ----------------------------------------------------------------------------------------
  // a siege does not survive a restart: the beacon can simply be lit again
  serialize() { return { id: this.C.id, got: this.got, helpers: this.helpers, done: this.done, heard: [...this.heard], told: [...this.told], found: [...this.found], sides: this.sides, level: this.level, rations: this.rations, radioDay: this.radioDay }; }
  restore(d) {
    // saves of the five-chapter story held a number: find the same chapter by name
    const id = d.id ?? ['static', 'walls', 'bill', 'climb', 'hold'][d.chapter | 0]; this.chapter = Math.max(0, CHAPTERS.findIndex(C => C.id === id)); this.got = { ...d.got }; this.helpers = [...(d.helpers || [])]; this.done = !!d.done; this.heard = new Set(d.heard); this.told = new Set(d.told);
    this.found = new Set(d.found); this.sides = { ...d.sides }; this.level = d.level || 0; this.rations = { ...d.rations }; this.radioDay = d.radioDay || 0;
  }
}
