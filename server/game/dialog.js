// Talk, trade, jobs and recruiting. A menu is {text, choices:[{id,text,locked?}]}.
import { HALF, ZS } from '../../shared/constants.js';
import { ITEMS } from '../../shared/items.js';
import { BUILDABLES } from '../../shared/buildables.js';
import { HURT } from '../../shared/placelife.js';
import * as Inv from './inv.js';
import { hyp, clamp } from './util.js';
import { VALUE } from './society.js';

const BYE = { id: 'bye', text: 'Leave' }, JOBS = { guard: 'Watch the place', follow: 'Come with me', chop: 'Cut wood', build: 'Build and repair', forage: 'Look for supplies', rest: 'Take it easy' };
const BIND = ['bandage', 'poultice', 'cloth'];
const FOOD = ['beans', 'cooked_meat', 'jerky', 'potato', 'apple', 'soda', 'water'];
const JOB_TEXT = {
  antibiotics: 'Walt cut his hand a week ago and the fever will not break. Two bottles of antibiotics would do it. The hospital has them, and so do a thousand of the dead. He does not have long.',
  clear: 'There is a house in the west suburb we could use, but it is not empty. Go in quietly and clear every last one. I will know when it is done.',
  missing: 'My brother Tomas went south-west past the lake road, to the old cabin. He should have been back days ago. Please, find him.',
  logs: 'The palisade is rotting faster than I can patch it. Bring me six logs. Mind the noise when you fell them.',
};
const GIVER = { doctor: 'antibiotics', leader: 'clear', scavenger: 'missing', carpenter: 'logs' };

export const dialog = {
  _talkable(p, id) {
    const a = this.npcs.get(id); if (!a || !a.alive) return { err: 'Nobody there' }; if (hyp(a.x, a.z, p.x, p.z) > 4 || Math.abs(a.y - p.y) > 2) return { err: 'Too far away' };
    if (this.hostile(a, p) || a.faction === 'dogs') return { err: `${a.name} is not here to talk` }; if (this.asleep(a) && !this.sim.story.wakes(a)) return { err: `${a.name} is asleep` }; if (a.task === 'fight') return { err: `${a.name} is busy staying alive` }; return { a };
  },
  sendDialog(a, p, m) {
    a.talkTo = p.id; a.talkUntil = this.sim.time + (m.arrest ? 25 : 12); if (a.speed < 3 && !a.escort) { this.halt(a); a.lock = this.sim.time + 5; a.yaw = Math.atan2(p.x - a.x, p.z - a.z); } const msg = { t: 'dialog', npc: a.id, name: a.name, text: m.text, choices: m.choices || [BYE] }; if (m.trade) msg.trade = this.tradeView(a, p); this.sim.out.to(p.id, msg);
  },
  /** interact kind npc, or dialog without/with a choice. Returns an error text or null */
  talk(p, id, choice) {
    const { a, err } = this._talkable(p, id); if (err) return err; p.welcomeUntil = this.sim.time + 90; // invited in while talking
    if (choice === 'bye') { a.lock = 0; a.talkUntil = 0; return null; } const m = choice === undefined || choice === 'hello' ? this.menu(a, p) : this.choose(a, p, choice); if (typeof m === 'string') return m; if (m) this.sendDialog(a, p, m); if (choice === 'refuse' && m) a.talkUntil = 0; return null;
  },
  op(a, p) { return a.op[p.id] ?? this.sim.ties.first(a, p); },
  greeting(a, p) {
    const S = this.sim.society, st = S.standing('haven', p.id), op = this.op(a, p); if (a.missing) return a.escort ? 'I can walk. Just not fast. Lead on.' : 'Who is that? I am hurt. Twisted my leg getting away from them. Did Priya send you?'; if (a.boss === p.id) return a.loyalty < 40 ? 'I am still here. Do not make me regret it.' : 'What do you need?'; if (a.boss) return 'I work with somebody else now.';
    if (a.faction === 'haven') {
      if (this.asleep(a) && st !== 'banished') return 'What time is it? All right. I am up.';
      const lost = this.dead.filter(d => d.faction === 'haven').slice(-1)[0]; if (st === 'banished') return 'You have some nerve. Go before the guards see you.'; if (op < -30) return 'I have nothing to say to you.'; if (lost && lost.known && lost.byId === p.id) return `We know what you did to ${lost.name}.`;
      if (lost && this.sim.day - lost.day < 3) return lost.by && lost.known ? `We buried ${lost.name}. ${lost.by} did that. We will not forget it.` : `We lost ${lost.name}. Keep your voice down, all right?`;
      if (this.quests.antibiotics.state === 'done' && a.role === 'cook') return 'I owe you my life. That is not a thing I say lightly.'; const line = { leader: 'Haven stands because we stay quiet and look after each other. Do both and you are welcome.', guard: 'Keep your gun holstered inside the walls. One shot brings all of them.', doctor: 'If you are bleeding, sit. If you are bitten, tell me now, not later.', trader: 'Fair weight, fair price. For friends, better than fair.', farmer: 'Soil does not care that the world ended.', carpenter: 'Every hammer blow carries. Remember that when you build.', scavenger: 'You go out there too? Then you know.', cook: 'Soup is thin today.', tailor: 'Cloth, if you find any. I can always use cloth.', hunter: 'A bow does not wake the city. A rifle does.', mechanic: 'I could light this place up with a generator. Marta says no. Marta is right.' }[a.role] || a.line || 'Stay safe.';
      return st === 'trusted' ? `Good to see you, ${p.name}. ${line}` : line;
    }
    if (a.lame) return HURT.ask; const tie = this.sim.ties.line(a, p); if (tie) return tie; if (op < -20) return 'Say what you want and go.'; if (a.why) return a.why; if (a.stay) { a.introduced = true; return this.sim.places.talk(a); } return { friendly: 'Not many people left who say hello first. What do you want?', wary: 'Hands where I can see them. Talk.', treacherous: 'Hey, friend. Travelling alone?' }[a.dispo] || 'What?';
  },
  menu(a, p) {
    const S = this.sim.society, choices = [], st = S.standing('haven', p.id), Q = this.quests; if (a.missing) { if (!a.escort) choices.push({ id: 'escort', text: 'Priya is worried. I will take you home.' }); return { text: this.greeting(a, p), choices: [...choices, BYE] }; }
    if (a.lame) return { text: this.greeting(a, p), choices: [{ id: 'bind', text: 'Let me see to that leg', locked: !BIND.some(f => Inv.count(p.inv, f)) || undefined }, BYE] };
    if (a.boss === p.id) { for (const [k, text] of Object.entries(JOBS)) choices.push({ id: 'job:' + k, text: (a.job === k ? '(now) ' : '') + text }); choices.push({ id: 'food', text: 'Share some food', locked: !FOOD.some(f => Inv.count(p.inv, f)) || undefined }, { id: 'stay', text: `How are you holding up? (loyalty ${Math.round(a.loyalty)})` }, { id: 'dismiss', text: 'We should part ways' }, BYE); return { text: this.greeting(a, p), choices }; }
    if (a.boss || (a.faction === 'haven' && st === 'banished') || this.op(a, p) < -30) return { text: this.greeting(a, p), choices: [BYE] }; if ((a.role === 'guard' || a.role === 'leader') && st === 'wanted') return this.arrestMenu(a, p); if (this.trades(a)) choices.push({ id: 'trade', text: 'Show me what you have' }); choices.push(...this.sim.story.choices(a, p));
    const q = a.faction === 'haven' && GIVER[a.role]; if (q && !(q === 'missing' && a.name !== 'Priya Nair')) { const s = Q[q]; if (s.state === 'open' || (q === 'logs' && s.state === 'done')) choices.push({ id: 'quest', text: 'Is there anything I can do?' }); else if (s.state === 'taken') choices.push({ id: 'turnin', text: { antibiotics: 'I have the antibiotics', clear: 'About that house', missing: 'About Tomas', logs: 'I brought the logs' }[q] }); }
    if (a.role === 'doctor') choices.push({ id: 'heal', text: `Patch me up (${this.healPrice(p)} credit or goods)`, locked: (p.hp >= 95 && !p.bleed) || undefined }); if (a.role === 'leader') choices.push({ id: 'standing', text: 'Where do I stand here?' }); if (a.faction === 'haven') choices.push({ id: 'news', text: 'Any news?' });
    if (a.faction === 'survivors') { choices.push({ id: 'food', text: 'Share some food', locked: !FOOD.some(f => Inv.count(p.inv, f)) || undefined }, { id: 'recruit', text: 'I have a place. Come and join me.' }, { id: 'news', text: 'What have you seen out there?' }); } choices.push(BYE); return { text: this.greeting(a, p), choices };
  },
  choose(a, p, c) {
    const Q = this.quests, S = this.sim.society, back = text => ({ text, choices: this.menu(a, p).choices }), has = this.menu(a, p).choices.find(q => q.id === c); if (['pay', 'surrender', 'refuse'].includes(c)) return this.settle(a, p, c); if (!has) return 'You cannot say that now'; if (has.locked) return 'Not possible right now';
    if (c.startsWith('story:')) { const said = this.sim.story.choose(a, p, c); return said === null ? null : back(said); }
    const q = GIVER[a.role]; if (c.startsWith('job:')) { const e = this.order(p, a.id, c.slice(4)); return e || back('All right.'); }
    switch (c) {
      case 'trade': return { text: this.sim.society.standing('haven', p.id) === 'trusted' && a.faction === 'haven' ? 'For you, good prices.' : 'Have a look.', choices: [{ id: 'hello', text: 'Back' }, BYE], trade: true };
      case 'escort': a.escort = p.id; a.op[p.id] = this.op(a, p) + 30; if (Q.missing.state === 'open') Q.missing = { state: 'taken', by: p.id }; return { text: 'Slowly, then. And quietly.', choices: [BYE] };
      case 'quest': { if (q === 'clear') { const b = this._clearTarget(); if (!b) return back('Nothing needs clearing. That is a sentence I did not expect to say.'); Q.clear = { state: 'taken', by: p.id, b: b.id }; return back(`${JOB_TEXT.clear} It is at ${Math.round(b.x + b.w / 2 - HALF)}, ${Math.round(b.z + b.d / 2 - HALF)}.`); } Q[q] = { ...Q[q], state: 'taken', by: p.id }; return back(JOB_TEXT[q]); }
      case 'turnin': return back(this.turnIn(a, p, q));
      case 'heal': { const cost = this.healPrice(p); if (!this.charge(p, cost)) return back('I cannot work for nothing. Bring me something of worth.'); p.hp = 100; p.bleed = 0; p.invDirty = true; return back('Done. Try not to undo it.'); }
      case 'standing': { const v = Math.round(S.get('haven', p.id)); return back({ stranger: 'We do not know you well. Work changes that.', known: 'People speak well of you.', trusted: 'You are one of us in all but name.', wanted: 'You owe us. Settle it.', banished: 'You should not be here.', kill: '...' }[S.standing('haven', p.id)] + ` (${v})`); }
      case 'news': return back(this.news(a, p));
      case 'food': { const f = FOOD.find(k => Inv.count(p.inv, k)); if (!f || !Inv.take(p.inv, f, 1)) return back('With what?'); p.invDirty = true; Inv.add(a.inv, f, 1, undefined, Infinity); a.op[p.id] = clamp(this.op(a, p) + 10, -100, 100); if (a.boss) a.loyalty = clamp(a.loyalty + 8, 0, 100); return back('Thank you. I mean it.'); }
      case 'bind': return this.sim.happen.bind(a, p, BIND);
      case 'recruit': { const e = this.recruit(a, p); return e ? back(e) : back('All right. I am with you. Do not make me sorry.'); }
      case 'stay': return back(a.loyalty > 70 ? 'Better than I have been in a long time.' : a.loyalty > 40 ? 'I eat, I sleep. That is something.' : 'Hungry. Tired. Thinking about the road.'); case 'dismiss': this.quit(a, false); a.op[p.id] = 0; return { text: 'Good luck, then.', choices: [BYE] };
    } return 'You cannot say that now';
  },
  news(a) {
    const D = this.dogs, bits = []; const loud = this.sim.structs.loudSources().filter(s => typeof s.s.owner === 'number'); if (loud.length) bits.push('Somebody is running machines out there. You can hear it for miles, and so can they.'); if (a.faction === 'haven') { const g = Object.values(D.grudge).reduce((m, n) => m + n, 0); if (g) bits.push('The Quarry Dogs are looking for whoever killed their people.'); if (this.quests.clear.state === 'done') bits.push('The west house is ours now. Sleeping four.'); if (this.quests.antibiotics.state === 'failed') bits.push('Walt died of the fever.'); }
    if (a.faction === 'survivors' && !a.boss) { const w = this.sim.places.word(a); if (w) return w; }
    const last = this.dead.filter(d => d.faction === 'survivors').slice(-1)[0]; if (last) bits.push(`They found ${last.name} dead.`); bits.push('The hospital is packed to the roof. Break one window and they pour out of all of them.'); return bits.slice(0, 2).join(' ');
  },
  _clearTarget() { const w = this.sim.world; let best = null, bd = Infinity; for (const b of w.buildings) if (b.site === 'suburb') { const n = this._deadIn(b); if (!n || n > 30) continue; const d = hyp(b.x, b.z, 250, 960) + n * 4; if (d < bd) { bd = d; best = b; } } return best; },
  _deadIn(b) { const h = this.sim.horde, w = this.sim.world; let n = 0; h.queryRadius(b.x + b.w / 2 - HALF, b.z + b.d / 2 - HALF, Math.hypot(b.w, b.d) / 2 + 1, i => { if (h.state[i] !== ZS.DEAD && w.bOf[h.node[i]] === b.id) n++; }); return n; },
  turnIn(a, p, q) {
    const Q = this.quests; if (q === 'antibiotics') { if (!Inv.take(p.inv, 'antibiotics', 2)) return 'Two bottles. Please hurry.'; p.invDirty = true; this.finishQuest(q, p.id); return 'You did it. He will live. We will remember this.'; } if (q === 'clear') { const n = this._deadIn(this.sim.world.buildings[Q.clear.b]); if (n) return `Not yet. There are still ${n === 1 ? 'one of them' : `about ${n}`} inside.`; this.finishQuest(q, p.id); return 'Quiet as a church. Well done.'; }
    if (q === 'missing') return 'Have you found him? The cabin is south-west, past the lake road.'; if (!this.sim.timber.takeLogs(p, 6)) return 'Six logs. Whole ones. Lay them down here.'; p.invDirty = true; this.finishQuest(q, p.id); return 'Good timber. That will hold a while.';
  },
  finishQuest(q, pid) {
    const Q = this.quests, S = this.sim.society, R = { antibiotics: [16, 90, 'You saved Walt'], clear: [12, 60, 'You cleared the west house'], missing: [20, 40, 'You brought Tomas home'], logs: [5, 24, 'You helped mend the palisade'] }[q]; Q[q] = { ...Q[q], state: 'done', by: pid, done: (Q[q].done || 0) + 1, day: this.sim.day }; S.add('haven', pid, R[0], R[2]); const p = this.sim.players.all.get(pid); if (p) p.credit.haven = (p.credit.haven || 0) + R[1];
    this.sim.out.to(pid, { t: 'toast', text: `${R[2]}. ${R[1]} credit with Haven`, tone: 'good' }); if (q === 'logs') for (const s of this.sim.structs.all.values()) if (s.owner === 'haven') { s.hp = BUILDABLES[s.def].hp; this.sim.structs.send(s); }
    for (const a of this.npcs.values()) if (a.faction === 'haven' && (GIVER[a.role] === q || (q === 'missing' && a.role === 'scavenger') || (q === 'antibiotics' && a.role === 'cook'))) a.op[pid] = clamp((a.op[pid] || 0) + 30, -100, 100);
  },

  // --- trade
  trades(a) { return a.stock || (a.faction === 'survivors' && !a.boss); },
  _forSale(a, i) { const s = a.inv[i]; if (!s) return false; const k = ITEMS[s[0]].kind; return a.stock ? !(k === 'melee' && s[0] === 'knife') : k !== 'weapon' && k !== 'melee' && k !== 'ammo'; },
  _purse(a) { return a.faction === 'haven' ? 'haven' : 'npc' + a.id; }, _prices(a, p) { return a.faction === 'haven' ? this.sim.society.prices('haven', p.id, this.op(a, p)) : { sell: clamp(1.4 - this.op(a, p) / 160, .9, 2), buy: .55 }; },
  price(id, k, n = 1) { return Math.round(VALUE[id] * k * 100) / 100 * n; },
  tradeView(a, p) { const P = this._prices(a, p), buy = {}; for (const s of p.inv) if (s) buy[s[0]] = this.price(s[0], P.buy); return { stock: a.inv.map((s, i) => s && this._forSale(a, i) ? [s[0], s[1], this.price(s[0], P.sell), s[2] || null] : null), rep: Math.round(this.sim.society.get('haven', p.id)), buy, credit: Math.floor(p.credit[this._purse(a)] || 0) }; },
  trade(p, id, give, take) {
    const { a, err } = this._talkable(p, id); if (err) return err; if (!this.trades(a) || (a.faction === 'haven' && this.sim.society.standing('haven', p.id) === 'banished')) return `${a.name} will not trade with you`; const g = Inv.pick(p.inv, give), k = Inv.pick(a.inv, take); if (!g || !k || (!g.length && !k.length)) return 'That offer makes no sense'; if (k.some(([i]) => !this._forSale(a, i))) return 'That is not for sale';
    const P = this._prices(a, p), purse = this._purse(a), have = p.credit[purse] || 0, worth = g.reduce((s, [i, n]) => s + this.price(p.inv[i][0], P.buy, n), 0), cost = k.reduce((s, [i, n]) => s + this.price(a.inv[i][0], P.sell, n), 0); if (worth + have + 1e-6 < cost) return `Not enough. You are ${Math.ceil(cost - worth - have)} short`;
    if (!Inv.exchange(p.inv, g, a.inv, k)) return 'Too much to carry'; p.credit[purse] = Math.round(Math.min(2000, have + worth - cost) * 100) / 100; p.invDirty = true; a.op[p.id] = clamp(this.op(a, p) + 1, -100, 100); this.sendDialog(a, p, { text: 'A pleasure.', choices: [{ id: 'hello', text: 'Back' }, BYE], trade: true }); return null;
  },
  healPrice(p) { return Math.round((8 + (100 - p.hp) * .35) * this.sim.society.prices('haven', p.id).sell); },
  /** take credit first, then goods of at least that worth; all or nothing */
  charge(p, cost) {
    const c = p.credit.haven || 0; if (c >= cost) { p.credit.haven = c - cost; return true; } let due = cost - c; const plan = []; for (const { i } of p.inv.map((s, i) => ({ s, i })).filter(q => q.s && q.i !== p.slot).sort((x, y) => VALUE[y.s[0]] * .5 - VALUE[x.s[0]] * .5)) { if (due <= 0) break; const v = VALUE[p.inv[i][0]] * .5; if (v > due * 3 + 10) continue; const n = Math.min(p.inv[i][1], Math.ceil(due / v)); plan.push([i, n]); due -= n * v; } if (due > 0) return false; for (const [i, n] of plan) Inv.takeAt(p.inv, i, n); p.credit.haven = 0; p.invDirty = true; return true;
  },

  // --- the law
  arrestMenu(a, p) { const f = this.sim.society.fines[p.id]; return { text: `Stop right there. We know what you did. You owe Haven ${Math.round(f.fine)}.`, choices: [{ id: 'pay', text: `Pay ${Math.round(f.fine)} in credit or goods` }, { id: 'surrender', text: 'Hand over the goods and your best weapon' }, { id: 'refuse', text: 'Refuse' }], arrest: true }; },
  openArrest(a, p) { this.sendDialog(a, p, this.arrestMenu(a, p)); },
  settle(a, p, c) {
    const S = this.sim.society, f = S.fines[p.id]; if (!f || a.faction !== 'haven' || !(a.role === 'guard' || a.role === 'leader')) return 'There is nothing to settle'; const end = text => { p.arrests = 0; return { text, choices: [BYE] }; };
    if (c === 'pay') { if (!this.charge(p, f.fine)) return { ...this.arrestMenu(a, p), text: 'That does not cover it.' }; S.clearFine(p.id); S.add('haven', p.id, 2, 'You paid your debt'); return end('That settles it. Do not let it happen again.'); }
    if (c === 'surrender') { for (const [it, n] of Object.entries(f.goods)) Inv.take(p.inv, it, Math.min(n, Inv.count(p.inv, it)) || 1); let b = -1; p.inv.forEach((s, i) => { if (s && (ITEMS[s[0]].kind === 'weapon' || ITEMS[s[0]].kind === 'melee') && (b < 0 || VALUE[s[0]] > VALUE[p.inv[b][0]])) b = i; }); if (b >= 0) Inv.takeAt(p.inv, b, 1); p.reload = null; p.invDirty = true; S.clearFine(p.id); return end('Keep your head down from now on.'); }
    S.add('haven', p.id, Math.min(-15, -31 - S.get('haven', p.id)), 'You defied the guards'); a.warned[p.id] = this.sim.time; return end('Then get out. You have until I count to ten.');
  },

  // --- recruits
  recruit(a, p) {
    const S = this.sim.structs, mine = [...this.npcs.values()].filter(q => q.boss === p.id), beds = S.basesOf(p.id).filter(s => BUILDABLES[s.def].spawn).reduce((n, s) => n + (s.def === 'shelter' ? 2 : 1), 0); if (a.faction !== 'survivors') return 'My place is here.'; if (this.sim.society.get('haven', p.id) < -15) return 'I have heard about you. No.'; if (!beds) return 'Come with you where? You have no roof to offer.'; if (beds <= mine.length) return 'You have no bed for me.'; if (mine.length >= 6) return 'You have enough mouths to feed.';
    if (this.op(a, p) < (a.dispo === 'wary' ? 20 : 8) + (p.murders || 0) * 10) return a.dispo === 'wary' ? 'I do not know you. Ask me again when I do.' : 'Maybe. Show me you look after people first.'; const b = S.basesOf(p.id).find(s => BUILDABLES[s.def].spawn), c = S.pos(b); a.boss = p.id; a.base = { x: c.x, z: c.z }; a.job = 'guard'; a.role = 'recruit'; a.loyalty = 55 + Math.min(20, this.op(a, p) / 3); a.fedDay = this.sim.day; a.goal = null; a.visit = null; this.sim.out.all({ t: 'actor', ...this.card(a) }); return null;
  },
  order(p, id, job) {
    const a = this.npcs.get(id); if (!a || a.boss !== p.id) return 'They do not take orders from you'; if (job === 'dismiss') { this.quit(a, false); return null; } if (!JOBS[job]) return 'Unknown job'; if (a.job === job) return null;
    a.job = job; a.goal = null; a.failed = false; a.waitUntil = 0; a.unload = false; a.lock = 0; this.halt(a); const near = this.sim.structs.basesOf(p.id).filter(s => BUILDABLES[s.def].spawn)[0]; if (near) { const c = this.sim.structs.pos(near); a.base = { x: c.x, z: c.z }; } return null;
  },
};
