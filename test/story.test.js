// The story (server/game/story.js): five chapters shared by the whole server.
import test from 'node:test';
import assert from 'node:assert/strict';
import { makeSim, spawn, teleport, give, run, count } from '../server/game/testkit.mjs';
import { CHAPTERS, HOLD_S, AWAY_S, RETRY_S, CALL_S, AMENDS } from '../server/game/story.js';
import { SIDES } from '../server/game/sides.js';

const at = (sim, id) => { sim.story.chapter = CHAPTERS.findIndex(C => C.id === id); };
const nextTo = (sim, p, a) => { p.x = a.x + 1; p.z = a.z; p.y = a.y; p.node = a.node; };
const talk = (sim, p, choice) => { const a = sim.story.giver(); a.task = null; a.lock = 0; nextTo(sim, p, a); const hour = sim.people.asleep; sim.people.asleep = () => false; const e = sim.people.talk(p, a.id, choice); sim.people.asleep = hour; return e; };
const last = (sim, t) => sim.sent.filter(m => m.t === t).at(-1);

test('the view names the chapter, its needs and who to see', () => {
  const sim = makeSim({ npcs: true }), v = sim.story.view();
  assert.equal(v.n, 1); assert.equal(v.of, 7); assert.equal(v.title, 'Static');
  assert.deepEqual(v.goals, [{ text: 'Electronics', have: 0, goal: 4 }, { text: 'Scrap Metal', have: 0, goal: 6 }]);
  assert.equal(v.where.label, 'Oren Tak, Haven');
});

test('supplies are handed over in parts, shared by everyone, and the chapter turns', () => {
  const sim = makeSim({ npcs: true }), a = spawn(sim, 'ana'), b = spawn(sim, 'bo');
  give(a, ['electronics', 3]);
  assert.equal(talk(sim, a, 'story:give'), null);
  assert.equal(count(a.inv, 'electronics'), 0); assert.equal(sim.story.got.electronics, 3); assert.equal(sim.story.chapter, 0);
  assert.match(last(sim, 'dialog').text, /1 Electronics, 6 Scrap Metal/);
  give(b, ['electronics', 2], ['scrap', 8]);
  assert.equal(talk(sim, b, 'story:give'), null);
  assert.equal(count(b.inv, 'electronics'), 1, 'only what was needed'); assert.equal(count(b.inv, 'scrap'), 2);
  assert.equal(sim.story.chapter, 1); assert.deepEqual(sim.story.got, {});
  assert.equal(last(sim, 'storyBeat').title, 'Somebody answers');
  assert.equal(sim.story.giver().name, 'Edda Kvist');
  assert.ok(a.credit.haven >= 20 && b.credit.haven >= 20, 'both helpers are remembered');
  assert.ok(sim.events.active('drop'), 'the pilot answers with a drop');
});

test('somebody else in Haven takes over from the dead', () => {
  const sim = makeSim({ npcs: true });
  [...sim.people.npcs.values()].find(a => a.name === 'Oren Tak').alive = false;
  assert.equal(sim.story.giver().name, 'Marta Voss');
});

test('finishing the walls brings two people to stand watch', () => {
  const sim = makeSim({ npcs: true }), p = spawn(sim, 'ana'); at(sim, 'walls'); const before = sim.people.npcs.size;
  give(p, ['plank', 16], ['nails', 40]);
  assert.equal(talk(sim, p, 'story:give'), null);
  assert.equal(sim.story.chapter, 2); assert.equal(sim.people.npcs.size, before + 2);
});

test('the top of the tallest tower can be walked to', () => {
  const sim = makeSim(), b = sim.story.tower(), w = sim.world;
  assert.ok(b.floors >= 10);
  const start = w.bnode(b, 0, ...(() => { const r = b.layout.rooms.find(q => q.f === 0); return [r.x, r.z]; })());
  const seen = new Set([start]), q = [start]; let top = false;
  while (q.length && !top) { const n = q.shift(); for (let d = 0; d < 4; d++) { const m = w.neighbor(n, d); if (m < 0 || seen.has(m) || w.bOf[m] !== b.id || sim.nav.step(n, d, null) < 0) continue; seen.add(m); q.push(m); if (w.floorOf(m) >= b.floors - 1) { top = true; break; } } }
  assert.ok(top, 'no way up');
});

const climb = (sim, p) => { const b = sim.story.tower(), w = sim.world, r = b.layout.rooms.find(q => q.f === b.floors - 1); const n = w.bnode(b, b.floors - 1, r.x, r.z); p.node = n; p.x = w.worldX(n); p.z = w.worldZ(n); p.y = p.gy = w.nodeY(n, p.x, p.z); };

test('the call goes out only from the top floor, and takes a while', () => {
  const sim = makeSim({ npcs: true }), p = spawn(sim, 'ana'); at(sim, 'climb');
  assert.match(sim.story.call(p), /top floor/);
  climb(sim, p); assert.ok(sim.story.atTop(p));
  assert.equal(sim.story.view().call, true);
  assert.equal(sim.story.call(p), null); run(sim, CALL_S - 1); assert.equal(sim.story.C.id, 'climb');
  run(sim, 2); assert.equal(sim.story.C.id, 'lights');
  assert.ok(sim.horde.heard.some(n => n.kind === 'radio'), 'the call is loud');
});

const light = sim => { const p = spawn(sim, 'ana'); at(sim, 'hold'); assert.equal(talk(sim, p, 'story:light'), null); const H = sim.story.haven(); teleport(sim, p, H.x + 3, H.z + 3); return p; };
const keepAlive = p => () => { p.hp = 100; p.food = p.water = 100; p.alive = true; p.connected = true; };

test('holding Haven until the helicopter is down wins', () => {
  const sim = makeSim({ npcs: true }), p = light(sim);
  assert.equal(sim.story.view().hold, HOLD_S);
  run(sim, HOLD_S + 60, keepAlive(p));
  assert.equal(sim.story.done, true);
  assert.ok(sim.sent.some(m => m.t === 'storyBeat' && m.title === 'Haven holds'));
  assert.ok(sim.sent.some(m => m.t === 'event' && m.name === 'Kestrel'), 'the helicopter came');
  assert.ok(sim.sent.some(m => m.t === 'event' && m.kind === 'herd'), 'herds came');
});

test('leaving Haven loses the night, and the beacon can be lit again', () => {
  const sim = makeSim({ npcs: true }), p = light(sim);
  teleport(sim, p, -700, -33); run(sim, AWAY_S + 2, keepAlive(p));
  assert.equal(sim.story.hold, null); assert.equal(sim.story.done, false); assert.equal(sim.story.C.id, 'hold');
  talk(sim, p, 'story:light'); assert.equal(sim.story.hold, null, 'not yet');
  run(sim, RETRY_S, keepAlive(p)); assert.equal(talk(sim, p, 'story:light'), null); assert.ok(sim.story.hold);
});

test('the story is saved with the world', () => {
  const sim = makeSim({ npcs: true }), p = spawn(sim, 'ana'); give(p, ['electronics', 2]); talk(sim, p, 'story:give');
  const data = JSON.parse(JSON.stringify(sim.serialize())), again = makeSim({ data });
  assert.equal(again.story.got.electronics, 2); assert.equal(again.story.chapter, 0); assert.deepEqual(again.story.helpers, [p.id]);
  delete data.story; assert.equal(makeSim({ data }).story.chapter, 0, 'an older save starts at the beginning');
});

test('every chapter has its words', () => { for (const C of CHAPTERS) assert.ok(C.id && C.title && C.brief && C.talk && C.beat.length === 2 && (C.needs || C.goal)); });

test('each player is told what to do now, and where', () => {
  const sim = makeSim({ npcs: true }), p = spawn(sim, 'ana'), H = sim.story.haven();
  let v = sim.story.view(p);
  assert.equal(v.next, 'Go to Haven and talk to Oren Tak'); assert.equal(v.where.label, 'Oren Tak, Haven');
  const [first, opening] = sim.story.welcome(p);
  assert.equal(first.t, 'story'); assert.equal(opening.t, 'storyBeat'); assert.match(opening.text, /talk to Oren Tak/); assert.match(opening.hint, /E talks/);
  assert.equal(sim.story.welcome(p).length, 1, 'the opening is told once');
  talk(sim, p, 'story:ask'); teleport(sim, p, H.x - H.r - 120, H.z);
  v = sim.story.view(p);
  assert.equal(v.next, 'Find 4 more Electronics'); assert.match(v.where.label, /^Electronics: /);
  assert.ok(Math.abs(v.where.x - H.x) > H.r || Math.abs(v.where.z - H.z) > H.r, 'never points at what Haven owns');
  give(p, ['electronics', 4]); assert.match(sim.story.view(p).next, /more Scrap Metal/);
  give(p, ['scrap', 6]); assert.equal(sim.story.view(p).next, 'Take what you carry to Oren Tak in Haven');
  at(sim, 'climb'); assert.match(sim.story.view(p).next, /tallest tower/);
  climb(sim, p); assert.equal(sim.story.view(p).next, 'Press E to call Kestrel');
});

test('a player is sent the view again only when it changes', () => {
  const sim = makeSim({ npcs: true }), p = spawn(sim, 'ana'); p.connected = true;
  const views = () => sim.sent.filter(m => m.t === 'story' && m.to === p.id).length;
  run(sim, 1.2); const n = views(); assert.ok(n >= 1);
  run(sim, 5, () => { p.hp = 100; }); assert.equal(views(), n);
  give(p, ['electronics', 1]); talk(sim, p, 'story:give'); assert.ok(views() > n);
});

// --- the eight places, Haven and callings --------------------------------------------------------
const stand = (sim, p, s) => { p.node = s.node; p.x = s.x; p.z = s.z; p.y = p.gy = s.y; };
const point = (sim, id) => sim.story.points().find(q => q.id === id);
const quiet = p => () => { p.hp = 100; p.food = p.water = 100; p.alive = true; p.connected = true; };
const read = (sim, p, i) => { const S = SIDES[i]; sim.story.found.add(S.id); const q = point(sim, 10 + i); stand(sim, p, q); assert.equal(sim.story.call(p, q.id), null); return point(sim, 30 + i); };

test('every place has a spot to read at and somebody to answer, reachable from outside', () => {
  const sim = makeSim(), w = sim.world;
  assert.equal(SIDES.length, 8);
  for (const S of SIDES) {
    assert.ok(sim.story.place(S.id), S.id);
    for (const where of [S.note, S.who]) {
      const s = sim.story.spot(S.id, where); assert.ok(s, `${S.id} ${where}`);
      const b = w.buildings[s.b]; assert.equal(b.site, S.id); assert.equal(b.type, where[0], `${S.id} has no ${where[0]}`);
      const seen = new Set([s.node]), q = [s.node]; let out = false;
      while (q.length && !out && seen.size < 6000) { const n = q.shift(); for (let d = 0; d < 4; d++) { const m = w.neighbor(n, d); if (m < 0 || seen.has(m) || sim.nav.step(n, d, null) < 0) continue; seen.add(m); q.push(m); if (w.bOf[m] < 0) { out = true; break; } } }
      assert.ok(out, `${S.id} ${where}: walled in`);
    }
    assert.ok(S.options.every(o => o.id && o.text && o.say && o.fate), S.id);
  }
});

test('walking up to a place finds it, and there is something to read', () => {
  const sim = makeSim({ npcs: true }), p = spawn(sim, 'ana'), m = sim.story.place('millbrook'); teleport(sim, p, m.x, m.z + 20);
  run(sim, 1.5, quiet(p));
  assert.ok(sim.story.found.has('millbrook'));
  assert.ok(sim.sent.some(x => x.t === 'storyBeat' && x.title === 'Millbrook'));
  const v = sim.story.view(p); assert.ok(v.extra.includes('Millbrook: Read the duty log')); assert.ok(v.points.some(q => q.verb === 'Read the duty log'));
});

test('a choice takes what it costs, is made once, and changes who lives at Haven', () => {
  const sim = makeSim({ npcs: true }), p = spawn(sim, 'ana'), meet = read(sim, p, 0);
  assert.match(sim.sent.at(-1 - [...sim.sent].reverse().findIndex(m => m.t === 'storyBeat')).text, /Odile Renn/);
  stand(sim, p, meet); assert.equal(sim.story.call(p, meet.id), null);
  const d = last(sim, 'dialog'); assert.equal(d.npc, -100); assert.equal(d.choices[0].locked, true, 'no beans yet'); assert.match(d.choices[0].text, /4 Canned Beans/);
  assert.match(sim.story.answer(p, d.npc, 'bring'), /do not have/);
  give(p, ['beans', 5]); const before = sim.people.npcs.size;
  assert.equal(sim.story.answer(p, d.npc, 'bring'), null);
  assert.equal(count(p.inv, 'beans'), 1); assert.equal(sim.people.npcs.size, before + 1);
  assert.equal([...sim.people.npcs.values()].at(-1).name, 'Odile Renn');
  assert.match(sim.story.answer(p, d.npc, 'stay'), /settled/);
  assert.ok(sim.story.view(p).book.some(l => /Millbrook\. Odile Renn teaches/.test(l)));
  assert.equal(sim.story.level, 1, 'three deeds make Haven keep a store');
});

test('the motel does not wait', () => {
  const sim = makeSim({ npcs: true }), p = spawn(sim, 'ana'), i = SIDES.findIndex(S => S.id === 'motel'); read(sim, p, i);
  assert.ok(sim.story.sides.motel.until > sim.time);
  sim.story.sides.motel.until = sim.time + .5; run(sim, 2, quiet(p));
  assert.equal(sim.story.sides.motel.choice, 'late'); assert.ok(sim.story.view(p).book.some(l => /in time/.test(l)));
});

test('rations come once a day, and callings once a rank', () => {
  const sim = makeSim({ npcs: true }), p = spawn(sim, 'ana'); sim.story.level = 1;
  const marta = sim.story.quartermaster(); assert.equal(marta.name, 'Marta Voss');
  const ask = c => { marta.task = null; nextTo(sim, p, marta); sim.people.asleep = () => false; return sim.people.talk(p, marta.id, c); };
  const water = count(p.inv, 'water'); assert.equal(ask('story:rations'), null); assert.equal(count(p.inv, 'water'), water + 2);
  assert.match(String(ask('story:rations')), /cannot say/);
  p.record.done = ['search10', 'make1', 'day1'];
  assert.equal(ask('story:calling'), null); const d = last(sim, 'dialog'); assert.equal(d.npc, -200); assert.equal(d.choices.length, 3);
  assert.equal(sim.story.answer(p, -200, 'hands'), null); assert.deepEqual(p.record.calls, ['hands']);
  assert.match(sim.story.answer(p, -200, 'eye'), /cannot choose/);
});

test('what was done out there shows on the last night', () => {
  const sim = makeSim({ npcs: true }), p = light(sim); assert.ok(p);
  const sim2 = makeSim({ npcs: true }); sim2.story.sides.station = { stage: 'done', choice: 'fuel' }; sim2.story.sides.quarry = { stage: 'done', choice: 'wire' };
  const q = light(sim2); assert.equal(sim2.story.view(q).hold, HOLD_S - 60);
  run(sim2, HOLD_S, quiet(q));
  assert.equal(sim2.story.done, true);
  assert.ok(sim2.sent.some(m => m.t === 'storyBeat' && m.title === 'The haul road'));
  assert.ok(sim2.sent.some(m => m.t === 'storyBeat' && m.quiet && /Ferrante/.test(m.text)), 'the epilogue remembers');
});

test('places and choices are saved, and a five-chapter save finds its chapter', () => {
  const sim = makeSim({ npcs: true }), p = spawn(sim, 'ana'); read(sim, p, 1); sim.story.level = 2;
  const data = JSON.parse(JSON.stringify(sim.serialize())), again = makeSim({ data });
  assert.deepEqual(again.story.sides.airfield, { stage: 'read' }); assert.ok(again.story.found.has('airfield')); assert.equal(again.story.level, 2);
  data.story = { chapter: 3, got: {}, helpers: [], done: false }; assert.equal(makeSim({ data }).story.C.id, 'climb');
});

const banish = (sim, p) => sim.society.add('haven', p.id, -45, 'test');
const toGate = (sim, p) => { const G = sim.story.gate(); teleport(sim, p, G.x, G.z); };

test('somebody Haven has turned away can make it right at the gate', () => {
  const sim = makeSim({ npcs: true }), p = spawn(sim, 'ana'); banish(sim, p);
  assert.ok(sim.story.shunned(p));
  const v = sim.story.view(p); assert.match(v.next, /gate/); assert.equal(v.where.label, "Haven's gate");
  assert.match(sim.story.call(p, 50), /Too far/);
  toGate(sim, p); assert.equal(sim.story.call(p, 50), null);
  const d = last(sim, 'dialog'); assert.ok(d.choices.filter(c => AMENDS.some(a => a.id === c.id)).every(c => c.locked), 'nothing to give yet');
  assert.match(sim.story.answer(p, d.npc, 'scrap'), /do not have/);
  give(p, ['scrap', 8]); assert.equal(sim.story.answer(p, d.npc, 'scrap'), null);
  assert.equal(count(p.inv, 'scrap'), 0); assert.equal(sim.society.standing('haven', p.id), 'stranger'); assert.ok(!sim.story.shunned(p));
});

test('when nobody is left in Haven the set at the gate carries the story on', () => {
  const sim = makeSim({ npcs: true }), p = spawn(sim, 'ana');
  for (const a of sim.people.npcs.values()) if (a.faction === 'haven') a.alive = false;
  give(p, ['electronics', 4], ['scrap', 6]); toGate(sim, p);
  assert.equal(sim.story.call(p, 50), null); const d = last(sim, 'dialog');
  assert.equal(sim.story.answer(p, d.npc, 'story:give'), null); assert.equal(sim.story.C.id, 'walls');
});

test('the one the story needs can be woken, and a house they are in is open', () => {
  const sim = makeSim({ npcs: true }), p = spawn(sim, 'ana'), a = sim.story.giver(); a.task = 'sleep'; nextTo(sim, p, a);
  assert.equal(sim.people.talk(p, a.id), null); assert.match(last(sim, 'dialog').text, /up/);
  const other = [...sim.people.npcs.values()].find(b => b.alive && b.faction === 'haven' && b !== a); other.task = 'sleep'; nextTo(sim, p, other);
  assert.match(sim.people.talk(p, other.id), /asleep/);
  const b = sim.world.buildings.find(q => q.site === 'haven' && q.type === 'house'); a.node = sim.world.bnode(b, 0, 1, 1); assert.ok(sim.story.expects(p, b));
});

test('on the night of the beacon nobody is arrested, blamed for the dead, or left outside for dying', () => {
  const sim = makeSim({ npcs: true }), p = light(sim), H = sim.story.haven();
  const guard = [...sim.people.npcs.values()].find(a => a.role === 'guard' && a.faction === 'haven'); banish(sim, p);
  assert.equal(sim.people.police(guard), false);
  sim.society.add('haven', p.id, 45, 'test'); p.hp = 0; p.alive = false; p.diedAt = sim.time - 3;
  assert.equal(sim.players.respawn(p, 'coast'), null); assert.ok(Math.hypot(p.x - H.x, p.z - H.z) < 20, 'gets up inside Haven');
});

test('a slow thing that is interrupted carries on where it stopped', () => {
  const sim = makeSim({ npcs: true }), p = spawn(sim, 'ana'); at(sim, 'climb'); climb(sim, p);
  assert.equal(sim.story.call(p), null); run(sim, 6); p.busy = null; run(sim, 1.2);
  assert.equal(sim.story.call(p), null); assert.ok(last(sim, 'storyCall').s < CALL_S - 5, `left ${last(sim, 'storyCall').s}`);
  run(sim, CALL_S - 5); assert.equal(sim.story.C.id, 'lights');
});
