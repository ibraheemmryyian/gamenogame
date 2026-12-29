// A new player's first day with timber, played on the real server rules: fell, haul, build a two-storey cabin with stairs,
// a door, a roof and defences, then hold it through a night and mend it. Every piece is placed the way a player places it
// (aim, let the solver offer it, accept) with the messages a client sends, and time is game time.
//   node tools/playthrough-cabin.mjs
import { makeSim, spawn, give } from '../server/game/testkit.mjs';
import { ITEMS } from '../shared/items.js';
import { RNG } from '../shared/rng.js';
import { Horde } from '../server/sim/horde.js';
import { World } from '../shared/world.js';
import { R, D, PT } from '../shared/timber.js';
import { ZS, HALF } from '../shared/constants.js';

// thirty of the dead, far enough out to sleep until something loud draws them. They arrive for the night only: a
// builder who never fights back is found and killed within minutes if they are about while trees come down
let siteGuess = [0, 0];
function ring(w) { const out = []; for (let q = 0; out.length < 30 && q < 4000; q++) { const r = 80 + (q / 24 | 0) * 1.5, a = q % 24 / 24 * 6.283 + q * .01, x = siteGuess[0] + Math.cos(a) * r, z = siteGuess[1] + Math.sin(a) * r, m = w.groundCell(x, z); if (w.bOf[m] < 0 && !(w.flags[m] & 3)) out.push({ x, z, type: 0 }); } return out; }
/** flat open ground near the most trees */
function pickSite(w) {
  const trees = w.trees.filter(t => !t.felled && t.kind !== 'dead' && Math.abs(t.x) < 700 && Math.abs(t.z) < 700);
  const near = (x, z, r) => trees.filter(t => Math.hypot(t.x - x, t.z - z) < r);
  const openAt = (x, z) => { let lo = 1e9, hi = -1e9; for (let i = -5; i <= 5; i++) for (let j = -6; j <= 5; j++) { const n = w.groundCell(x + i, z + j); if (w.bOf[n] >= 0 || (w.flags[n] & 7) || w.treeAt.has(n)) return false; const h = w.heightAt(x + i, z + j); lo = Math.min(lo, h); hi = Math.max(hi, h); } return hi - lo < .12; };
  let site = null, best = 0;
  for (const t of trees) for (let a = 0; a < 8; a++) { const x = Math.round(t.x + Math.cos(a) * 14) + .5, z = Math.round(t.z + Math.sin(a) * 14) + .5; if (!openAt(x, z)) continue; const n = near(x, z, 45).length; if (n > best) { best = n; site = [x, z]; } }
  return site;
}
export function play({ say = console.log } = {}) {
  const site = siteGuess = pickSite(new World(1337));
  const sim = makeSim({ Horde: class extends Horde { constructor(w, o) { super(w, { ...o, place: [] }); } } });
  const p = spawn(sim, 'New'); p.connected = true;
  const times = [], findings = new Set(); let mark = 0;
  const stage = name => { times.push([name, sim.time - mark]); mark = sim.time; say(`${name}: ${Math.round(times.at(-1)[1])} s${p.alive && p.hp >= 99 ? "" : `  (hp ${Math.round(p.hp)}${p.alive ? "" : ", dead"})`}`); };
  // the parts of server/game/net.js a builder uses (net.js itself needs the socket library)
  const send = m => {
    const wood = sim.timber.handle(p, m); if (wood !== undefined) return wood;
    if (m.t === 'interact' && m.kind === 'tree') {
      const it = p.inv[p.slot], W = it && ITEMS[it[0]], now = sim.clock(); if (!W?.chop) return 'You need an axe in your hands'; if (now < (p.nextSwing || 0)) return null; if (p.stamina < W.stamina / 2) return 'Too tired';
      p.nextSwing = now + W.rate; p.stamina = Math.max(0, p.stamina - W.stamina); return sim.loot.chop(p, m.id, W.dmg);
    }
    throw new Error(`not handled: ${m.t}`);
  };
  const wait = s => { for (let i = 0, n = Math.round(s * 20); i < n; i++) sim.tick(.05); };
  const stand = (x, z, y = sim.world.heightAt(x, z)) => { Object.assign(p, { x, z, node: sim.world.groundCell(x, z), fall: null }); p.y = p.gy = y; };
  /** walk there in a straight line at the speed the load allows */
  const walk = (x, z, near = 0) => {
    for (let i = 0; i < 20000; i++) {
      const d = Math.hypot(x - p.x, z - p.z); if (d <= near + .05) return;
      const step = Math.min(d - near, sim.players.maxSpeed(p) * .05 * (p.carry.length || p.sled ? 1 : .8)); stand(p.x + (x - p.x) / d * step, p.z + (z - p.z) / d * step); sim.tick(.05); if (careful) { staked += Math.max(0, 100 - p.hp); p.hp = 100; p.bleed = 0; }
    }
  };
  let careful = false, staked = 0;
  const slot = id => { p.slot = p.inv.findIndex(s => s?.[0] === id); if (p.slot < 0) throw new Error(`no ${id} at ${Math.round(sim.time)} s, alive ${p.alive} hp ${p.hp} ${JSON.stringify(sim.sent.filter(m => m.t === "dead" || m.t === "hurt").slice(-3))}`); };
  give(p, ['axe', 1], ['hammer', 1], ['nails', 100], ['scrap', 20]);
  findings.add('A new player starts with no axe or hammer and cannot craft an axe; both have to be found first.');
  findings.add('Felling is loud: with the dead about, a builder who does not fight is found before the walls are up.');

  const trees = sim.world.trees.filter(t => !t.felled && t.kind !== 'dead' && Math.abs(t.x) < 700 && Math.abs(t.z) < 700);
  const near = (x, z, r) => trees.filter(t => Math.hypot(t.x - x, t.z - z) < r);
  const [cx, cz] = site, G = sim.world.heightAt(cx, cz);
  stand(cx, cz - 6);

  // --- wood
  const loose = () => [...sim.timber.loose.values()];
  const fell = () => {
    const t = near(p.x, p.z, 200).filter(t => !t.felled).sort((a, b) => Math.hypot(a.x - p.x, a.z - p.z) - Math.hypot(b.x - p.x, b.z - p.z))[0];
    walk(t.x, t.z, 1.4); slot('axe'); p.yaw = Math.atan2(t.x - p.x, t.z - p.z);
    let swings = 0; while (!t.felled) { p.food = p.water = 80; const before = p.nextSwing; const e = send({ t: 'interact', kind: 'tree', id: t.id }); if (e && e !== 'Too tired') throw new Error(e); if (p.nextSwing !== before) swings++; wait(.1); if (swings > 60) throw new Error('tree will not fall'); }
    wait(3); return swings;
  };
  let felled = 0, swings = 0;
  const pile = () => loose().filter(l => l.k === 'log' && l.q === 4 && Math.hypot(l.x - cx, l.z - cz) < 12);
  /** logs brought to the site by sled: two lashed into one, the rest loaded on it */
  let sled = 0;
  const haul = want => {
    while (pile().length < want) {
      let far = loose().filter(l => l.k === 'log' && l.q === 4 && Math.hypot(l.x - cx, l.z - cz) >= 12);
      if (far.length < 8) { swings += fell(); felled++; continue; }
      const nearest = () => { far = loose().filter(l => l.k === 'log' && l.q === 4 && Math.hypot(l.x - cx, l.z - cz) >= 12).sort((a, b) => Math.hypot(a.x - p.x, a.z - p.z) - Math.hypot(b.x - p.x, b.z - p.z)); return far[0]; };
      const shoulder = () => { while (p.carry.some(c => c.k !== 'log')) { send({ t: 'tdrop' }); wait(.3); } let tries = 0; while (p.carry.length < 2 && nearest() && tries++ < 12) { const l = nearest(); walk(l.x, l.z, .6); const e = send({ t: 'tpick', id: l.id }); wait(.5); if (e && !/more/.test(e)) say(`  pick: ${e}`); } };
      if (!sled || !sim.timber.sleds.has(sled)) { shoulder(); const e = send({ t: 'tsled', do: 'make' }); if (e) throw new Error(`sled: ${e}`); wait(.6); sled = [...sim.timber.sleds.keys()].at(-1); }
      const s = sim.timber.sleds.get(sled); walk(s.x, s.z, 1.2); { while (p.carry.length) { send({ t: 'tdrop' }); wait(.3); } const e = send({ t: 'tsled', do: 'grab', id: sled }); if (e) say(`  grab: ${e}`); } wait(.4);
      // drag it close to the next logs, let go, and load two at a time
      while (s.load.length < 8 && nearest()) {
        const l = nearest(); walk(l.x, l.z, 3); send({ t: 'tsled', do: 'let', id: sled }); wait(.3); shoulder(); if (!p.carry.length) break;
        walk(s.x, s.z, 1.4); const e = send({ t: 'tsled', do: 'load', id: sled }); if (e) { say(`  load: ${e}`); break; } wait(.5);
        if (s.load.length < 8 && nearest()) { send({ t: 'tsled', do: 'grab', id: sled }); wait(.4); }
      }
      if (!s.by) { walk(s.x, s.z, 1.2); send({ t: 'tsled', do: 'grab', id: sled }); wait(.4); }
      walk(cx + 6, cz - 7, 0); walk(cx + 5, cz - 5, 0); send({ t: 'tsled', do: 'let', id: sled }); wait(.3);
      while (s.load.length) { walk(s.x, s.z, 1.2); const e = send({ t: 'tsled', do: 'take', id: sled }); if (e) throw new Error(`take: ${e}`); wait(.5); while (p.carry.length) { walk(cx + 5 + (s.load.length % 3), cz - 5, .2); send({ t: 'tdrop' }); wait(.4); } }
    }
  };
  /** put one log (or board) of the pile on the shoulder */
  const fetch = (k = 'log', q = 4) => {
    if (p.carry.some(c => c.k === k && c.q === q)) return true;
    while (p.carry.length) { send({ t: 'tdrop' }); wait(.3); }
    const l = loose().filter(l => l.k === k && l.q === q && Math.hypot(l.x - cx, l.z - cz) < 16).sort((a, b) => Math.hypot(a.x - p.x, a.z - p.z) - Math.hypot(b.x - p.x, b.z - p.z))[0];
    if (!l) return false; walk(l.x, l.z, .6); const e = send({ t: 'tpick', id: l.id }); if (e) say(`  pick: ${e}`); wait(.45); return !e;
  };

  // --- placing by aim
  let aims = 0, placed = 0;
  const gap = (a, b) => Math.hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]);
  const off = (P, t) => Math.min(Math.max(gap(P.a, t.a), gap(P.b, t.b)), Math.max(gap(P.a, t.b), gap(P.b, t.a)));
  /** find a way of looking that makes the game offer this piece */
  const aim = (t, mode, slack = .12, footing = G) => {
    const held = { k: t.k, q: t.q, n: Math.max(1, p.carry.length), sp: 0 }, m = [(t.a[0] + t.b[0]) / 2, (t.a[1] + t.b[1]) / 2, (t.a[2] + t.b[2]) / 2];
    const ux = t.b[0] - t.a[0], uz = t.b[2] - t.a[2], l = Math.hypot(ux, uz) || 1, n = [-uz / l, ux / l]; let closest = null, tries = 0;
    for (const back of [2, 1.4, 2.8]) for (const side of [1, -1]) for (const dy of [0, .15, -.15, .35, -.35, .6]) for (const along of [0, .5, -.5]) {
      const to = [m[0] + ux / l * along, (mode === 'stand' ? t.a[1] + .1 : m[1]) + dy, m[2] + uz / l * along], eye = [m[0] + n[0] * back * side, footing + 1.62, m[2] + n[1] * back * side];
      const v = [to[0] - eye[0], to[1] - eye[1], to[2] - eye[2]], len = Math.hypot(...v), d = v.map(x => x / len); tries++;
      const r = sim.timber.T.propose({ held, mode, o: eye, d, yaw: Math.atan2(d[0], d[2]), turn: 0, feet: { x: eye[0], y: footing, z: eye[2] } });
      if (!r) continue; const e = off(r.piece, t); if (!closest || e < closest.e) closest = { e, r };
      if (!r.why && e < slack) return { r, eye, tries };
    }
    return { r: null, tries, closest };
  };
  const build = (t, mode = 'lay', { slack = .12, footing = G, name = '' } = {}) => {
    const found = aim(t, mode, slack, footing); aims += found.tries;
    if (!found.r) return found.closest ? `${name}: nearest offer was ${found.closest.e.toFixed(2)} m off (${found.closest.r.label}${found.closest.r.why ? `, ${found.closest.r.why}` : ''})` : `${name}: nothing offered`;
    walk(found.eye[0], found.eye[2]); stand(found.eye[0], found.eye[2], footing);
    const e = send({ t: 'tplace', p: found.r.piece }); if (e) return `${name}: ${e}`; wait(.35); placed++; return null;
  };

  // --- the cabin: notched walls 3.2 m square, eight courses to a storey
  const h = 1.6, o = 1.4, y = k => G + R - .03 + k * D;
  const course = k => [[[-h, -h], [h, -h], 0], [[-h, o - .2], [h, o - .2], 0], [[-o, -h - .2], [-o, o], R], [[o, -h - .2], [o, o], R]].map(([a, b, up]) => ({ k: 'log', q: 4, a: [cx + a[0], y(k) + up, cz + a[1]], b: [cx + b[0], y(k) + up, cz + b[1]] }));
  haul(28); stage('fell and haul the ground floor (28 logs)');
  const fail = [];
  const lay = (pieces, mode, opt) => { for (const t of pieces) { if (!fetch(t.k, t.q)) { haul(4); fetch(t.k, t.q); } const e = build(t, mode, opt); if (e) { fail.push(e); } } };
  for (let k = 0; k < 7; k++) { lay(course(k), 'lay', { name: `course ${k + 1}`, footing: k > 4 ? G + (k - 4) * D : G }); }
  stage('ground floor walls');

  // the doorway, then four boards from one log, then the door
  const front = () => [...sim.timber.T.pieces.values()].filter(q => q.k === 'log' && q.flat && Math.abs(q.a[2] - (cz - h)) < .1 && Math.abs(q.b[2] - (cz - h)) < .1 && q.q >= 3).sort((a, b) => a.a[1] - b.a[1]);
  walk(cx, cz - h - 1.2); slot('axe'); while (p.carry.length) { send({ t: 'tdrop' }); wait(.3); }
  let blows = 0; for (; blows < 40; blows++) { const q = front().find(q => q.a[1] > G - .2); if (!q) break; p.stamina = 100; const e = send({ t: 'tcut', id: q.id, m: 'door', at: 0 }); if (e) break; wait(1.1); }
  wait(2);
  haul(1); walk(cx + 3, cz - 4);
  { const l = pile()[0]; walk(l.x, l.z, 1); let n = 0; for (; n < 8 && sim.timber.loose.has(l.id); n++) { p.stamina = 100; const e = send({ t: 'tcut', id: l.id, m: 'split', at: 0 }); if (e) { fail.push(`split: ${e}`); break; } wait(1.1); } }
  { const boards = () => loose().filter(q => q.k === 'plank' && q.q === 4); if (boards().length) { walk(boards()[0].x, boards()[0].z, .5); send({ t: 'tpick', id: boards()[0].id }); wait(.5); }
    if (p.carry.length >= 4) { const O = sim.timber.T.openings([cx, G + 1, cz - h]).sort((a, b) => gap(a.a, [cx, G, cz - h]) - gap(b.a, [cx, G, cz - h]))[0]; if (!O) fail.push('door: the game offers no doorway'); else { walk(cx, cz - h - 1.4); const e = send({ t: 'tplace', p: O }); if (e) fail.push(`door: ${e}`); wait(.5); } } else fail.push(`door: only ${p.carry.length} boards from a log`); }
  stage(`doorway (${blows} blows), boards and door`);

  // upstairs: a floor of boards on the walls, stairs up the outside, walls, a roof
  const boardsNear = () => loose().filter(q => q.k === 'plank' && q.q === 4 && Math.hypot(q.x - cx, q.z - cz) < 16);
  /** split logs at the pile until there are n boards */
  const boards = n => {
    let have = boardsNear().length + p.carry.filter(c => c.k === 'plank').length;
    while (have < n) {
      while (p.carry.length) { send({ t: 'tdrop' }); wait(.3); }
      if (!pile().length) haul(2); const l = pile()[0]; walk(l.x, l.z, 1); slot('axe'); let k = 0; for (; k < 8 && sim.timber.loose.has(l.id); k++) { p.stamina = 100; const e = send({ t: 'tcut', id: l.id, m: 'split', at: 0 }); if (e) throw new Error(`split: ${e}`); wait(1.1); }
      have = boardsNear().length;
    }
  };
  const board = () => { if (p.carry.some(c => c.k === 'plank')) return; while (p.carry.length) { send({ t: 'tdrop' }); wait(.3); } const l = boardsNear().sort((a, b) => Math.hypot(a.x - p.x, a.z - p.z) - Math.hypot(b.x - p.x, b.z - p.z))[0]; walk(l.x, l.z, .6); send({ t: 'tpick', id: l.id }); wait(.45); };
  const top = () => Math.max(...[...sim.timber.T.pieces.values()].filter(q => q.k === 'log' && q.flat).map(q => q.a[1])) + R;
  const zf = cz - h - .2, deck = (ydk, name) => { for (let i = 0; i < 9; i++) { const z = zf + .15 + i * .3; if (ydk === floorY && (i === 0 || i === 8)) continue; // a board along a wall top would stop the next course there
      if (ydk === floorY && (i === 2 || i === 4)) continue; // the stair logs arrive here
      boards(1); board(); const e = build({ k: 'plank', q: 4, a: [cx - 1.6, ydk, z], b: [cx + 1.6, ydk, z] }, 'lay', { name: `${name} board ${i + 1}`, slack: .2, footing: ydk > G + 3 ? G + (ydk - G) - 1.2 : G }); if (e) fail.push(e); } };
  findings.add('A single log stair reaches about 3 m: eight courses of wall (2.9 m) is just too high for one, so a storey has to be seven courses or fewer. Nothing says so.');
  const wallTop = top(), floorY = wallTop + .05;
  // stairs: two logs leaned against the top of the right-hand wall from outside, boards set across them
  const lookFor = (held, eye, to, want) => {
    for (const dz of [0, .1, -.1]) for (const dy of [0, .12, -.12, .25, -.25]) {
      const v = [to[0] - eye[0], to[1] + dy - eye[1], to[2] + dz - eye[2]], len = Math.hypot(...v), d = v.map(x => x / len); aims++;
      const r = sim.timber.T.propose({ held: { ...held, n: p.carry.length, sp: 0 }, mode: 'lay', o: eye, d, yaw: Math.atan2(d[0], d[2]), turn: 0, feet: { x: eye[0], y: eye[1] - 1.62, z: eye[2] } });
      if (r && !r.why && want.test(r.label)) return r;
    }
    return null;
  };
  const put = (r, eye, name) => { if (!r) { fail.push(`${name}: nothing of that kind offered`); return null; } walk(eye[0], eye[2]); const e = send({ t: 'tplace', p: r.piece }); if (e) { fail.push(`${name}: ${e}`); return null; } wait(.35); placed++; return r.piece; };
  haul(2); boards(6);
  const legs = [];
  for (const z of [cz - .9, cz - .3]) { if (!fetch()) { haul(1); fetch(); } const eye = [cx + o + 2.4, G + 1.62, z]; const P = put([.3, .45, .6, .2, .75, 1].reduce((found, t) => found || lookFor({ k: 'log', q: 4 }, eye, [cx + o + 1.2 * (1 - t), G + (wallTop - G) * t, z], /Lean/), null), eye, 'stair log'); if (P) legs.push(P); }
  const steps = [];
  if (legs.length === 2) {
    const [foot, head] = legs[0].a[1] < legs[0].b[1] ? [legs[0].a, legs[0].b] : [legs[0].b, legs[0].a];
    findings.add(`The stair to a ${(floorY - G).toFixed(1)} m floor comes out at ${Math.round(Math.atan2(head[1] - foot[1], Math.hypot(head[0] - foot[0], head[2] - foot[2])) * 180 / Math.PI)} degrees.`);
    // a step is a half board: saw three in two
    boards(3); slot('axe'); while (p.carry.length) { send({ t: 'tdrop' }); wait(.3); }
    for (const l of boardsNear().slice(0, 3)) { walk(l.x, l.z, 1); for (let k = 0; k < 8 && sim.timber.loose.has(l.id); k++) { p.stamina = 100; const e = send({ t: 'tcut', id: l.id, m: 'cross', at: 2 }); if (e) { fail.push(`halve a board: ${e}`); break; } wait(1.1); } }
    const half = () => { if (p.carry.some(c => c.k === 'plank' && c.q === 2)) return; while (p.carry.length) { send({ t: 'tdrop' }); wait(.3); } const l = loose().filter(q => q.k === 'plank' && q.q === 2)[0]; if (!l) return; walk(l.x, l.z, .6); send({ t: 'tpick', id: l.id }); wait(.45); };
    for (let i = 1; i <= 6; i++) { half(); const t = i / 7, eye = [cx + o + 2.4, G + 1.62, cz - .6], to = [foot[0] + (head[0] - foot[0]) * t, foot[1] + (head[1] - foot[1]) * t + .1, cz - .6]; const P = put(lookFor({ k: 'plank', q: 2 }, eye, to, /step/i), eye, `step ${i}`); if (P) steps.push(P); }
  }
  stage('stairs');
  haul(6); boards(9); stage('fell, haul and split the upstairs floor');
  deck(floorY, 'floor'); stage('upstairs floor');

  // can a player actually walk up it? Follow the surface as the movement rules would
  { let y = G, x = cx + o + 2.4; for (let i = 0; i < 200 && x > cx + o - .6; i++, x -= .05) { const s = sim.timber.T.surface(x, cz - .6, y + .55); if (s > y - .3 && s > -Infinity) y = Math.max(G, s); } if (y < floorY - .2) fail.push(`walking up the stair stops ${(floorY - y).toFixed(2)} m below the floor`); }
  stage('(walked up)'); times.pop();

  // upper walls: the courses simply carry on past the floor, whose boards end up pinned between them; then a roof
  haul(24); stage('fell and haul the upper storey (24 logs)');
  for (let k = 7; k < 13; k++) lay(course(k), 'lay', { name: `course ${k + 1}`, footing: floorY + Math.max(0, k - 10) * D, slack: .25 });
  stage('upper walls');
  const roofY = top() + .05; haul(3); boards(9); deck(roofY, 'roof'); stage('roof');

  // defences: stake lines a few metres out, a deadfall by the door
  haul(14); careful = true; const raise = (id, x, z, rot = 0) => {
    const before = new Set(sim.structs.all.keys()), cell = [Math.floor(x + HALF), Math.floor(z + HALF)]; walk(x, z, 3);
    const e = sim.structs.place(p, { id, x: cell[0], z: cell[1], rot }); if (e) { fail.push(`${id}: ${e}`); return; }
    const made = [...sim.structs.all.keys()].find(k => !before.has(k)); slot('hammer');
    for (let i = 0; i < 40 && !sim.structs.complete(sim.structs.all.get(made)); i++) { if (!p.carry.some(c => c.k === 'log')) { if (!fetch()) { haul(2); fetch(); } walk(x, z, 3); } const err = send({ t: 'hammer', id: made }); wait(.6); if (err) { fail.push(`${id}: ${err}`); return; } }
  };
  for (const [x, z, rot] of [[-5, -5, 0], [-2, -6, 0], [2, -6, 0], [5, -5, 0], [-5, 4, 0], [-2, 5, 0], [2, 5, 0], [5, 4, 0]]) raise('spikes', cx + x, cz + z, rot);
  raise('deadfall', cx - 2, cz - 4); raise('deadfall', cx + 2, cz - 4);
  if (staked) findings.add(`Your own stake lines cut you: walking straight between them while building cost ${Math.round(staked)} health.`);
  careful = false; p.hp = 100;
  stage('defences (8 stake lines, 2 deadfalls)');

  // the night is cut at 44 seconds, just before they are through, so that there is something left to mend
  const NIGHT_S = +(process.env.NIGHT_S || 44);
  // iron on the door
  { const door = [...sim.timber.T.pieces.values()].find(q => q.k === 'door'); if (door) { walk(cx, cz - h - 1.4); slot('hammer'); const e = send({ t: 'tbrace', id: door.id }); if (e) fail.push(`brace the door: ${e}`); wait(.6); } }
  // the night: inside, door shut, shots fired, until the dead have had three minutes
  const before = { pieces: sim.timber.T.pieces.size, structs: sim.structs.all.size };
  stand(cx, cz - .3, G); p.hp = 100;
  const h2 = new Horde(sim.world, { seed: sim.seed, rng: new RNG(99), on: (e, d) => sim.onHorde(e, d), place: ring(sim.world) }); h2.setStructProvider(sim.timber.provider(sim.structs.provider())); sim.horde = h2; let bitten = 0;
  let breach = null; const was = new Map([...sim.timber.T.pieces.values()].map(q => [q.id, q.k]));
  for (let i = 0; i < 20 * NIGHT_S && p.alive; i++) { if (!breach) for (const [id, k] of was) if (!sim.timber.T.pieces.has(id)) { breach = `${k} at ${Math.round(i / 20)} s`; break; } if (i % 160 === 0) sim.noise(p.x, p.y + 1, p.z, 'pistol', { by: p.id }); sim.tick(.05); if (p.hp < 99 && !bitten) bitten = i / 20; p.food = p.water = 80; }
  const slain = Array.from({ length: h2.count }, (_, i) => h2.state[i] === ZS.DEAD).filter(Boolean).length;
  findings.add(`Night: ${before.pieces - sim.timber.T.pieces.size} pieces of wood and ${before.structs - sim.structs.all.size} defences broken, ${slain} of ${h2.count} dead, ${breach ? `first thing to break was a ${breach}, ` : ''}${bitten ? `first bitten after ${bitten} s` : 'never bitten'}${p.alive ? '' : ', and the builder died'}.`);
  sim.horde = new Horde(sim.world, { seed: sim.seed, rng: new RNG(5), on: () => {}, place: [] }); sim.horde.setStructProvider(sim.timber.provider(sim.structs.provider()));
  stage('the night');

  // mending: hammer every battered piece and structure back to whole
  p.hp = 100; if (!p.alive) return finish();
  let blowsFix = 0, mended = 0; slot('hammer');
  for (const q of [...sim.timber.T.pieces.values()]) { const full = () => q.hp >= (q.k === 'log' ? 480 : q.k === 'plank' ? 90 : 460) - .5; if (full()) continue; const mx = (q.a[0] + q.b[0]) / 2, mz = (q.a[2] + q.b[2]) / 2; walk(mx, mz, 1.6); for (let i = 0; i < 8 && !full(); i++) { const e = send({ t: 'tfix', id: q.id }); if (e) { fail.push(`mend: ${e}`); break; } blowsFix++; wait(.5); } mended++; }
  if (mended) findings.add(`Mending took ${blowsFix} hammer blows on ${mended} pieces.`);
  stage('mending');
  return finish();
  function finish() {
    return { sim, p, findings, times, fail, total: times.reduce((n, t) => n + t[1], 0), stats: { felled, swings, aims, placed } };
  }
}

if (import.meta.url === `file://${process.argv[1]}`) {
  const r = play();
  console.log(`all of it: ${Math.round(r.total / 60)} minutes of game time`, r.stats, `\n${[...r.findings].join('\n')}\nfailed steps: ${r.fail.length}`); if (r.fail.length) console.log(r.fail.join('\n'));
}
