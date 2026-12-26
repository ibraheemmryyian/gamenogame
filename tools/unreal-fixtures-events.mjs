// What the web client says about world events (client/src/events.js, shared/events.js), for the Unreal client's
// plain C++ to reproduce. usage: node tools/unreal-fixtures-events.mjs <outDir>   (unreal/Tests/events_test.cpp does this)
import fs from 'node:fs';
import path from 'node:path';
import { EventsPlay } from '../client/src/events.js';
import { legPos } from '../shared/events.js';
import { RNG } from '../shared/rng.js';

const out = process.argv[2];
if (!out) throw new Error('usage: node tools/unreal-fixtures-events.mjs <outDir>');
fs.mkdirSync(out, { recursive: true });
const r = new RNG(777), n = (a, b) => +r.range(a, b).toFixed(3), lines = [];
const leg = () => ({ x0: n(-700, 700), z0: n(-700, 700), x1: n(-700, 700), z1: n(-700, 700), dur: n(1, 30) });
const row = (...a) => lines.push(a.join('\t'));

for (let i = 0; i < 200; i++) {
  const legs = Array.from({ length: r.int(1, 2) }, leg), at = n(-5, 70), q = legPos(legs, at);
  row('L', at, legs.length, ...legs.flatMap(L => [L.x0, L.z0, L.x1, L.z1, L.dur]), q.x, q.z, q.yaw, q.leg, q.done ? 1 : 0);
}

const TEXTS = ['Radio: a helicopter', 'The helicopter went down. The crate is in the wreck', 'It was wired to a siren', 'Ana broke the ceasefire at the farm', 'The crate is down', 'Ana got the crate open'];
let toast = null;
const app = { toast: (text, tone) => { toast = tone || '.'; }, log() {}, audio: { own(k) { if (k === 'toll') toast = `${toast}+toll`; } }, renderer: null };
for (let s = 0; s < 400; s++) {
  const play = new EventsPlay(app), px = n(-30, 30), py = n(0, 3), pz = n(-30, 30), now = 100;
  app.player = { x: px, y: py, z: pz };
  row('S');
  const count = r.int(1, 5);
  for (let i = 0; i < count; i++) {
    // half of them close to the player, so that prying is often within reach
    const near = r.chance(.5), kind = r.pick(['drop', 'herd', 'truce', 'stash']), id = r.int(1, 4), open = r.chance(.25), crash = r.chance(.4);
    const E = { id, kind, phase: kind === 'drop' ? r.pick(['radio', 'inbound', 'down', 'open']) : 'on', name: kind, text: r.pick(TEXTS),
      x: +(px + (near ? n(-2, 2) : n(-300, 300))).toFixed(3), y: +(py + (r.chance(.8) ? n(-1, 1) : n(3, 30))).toFixed(3), z: +(pz + (near ? n(-2, 2) : n(-300, 300))).toFixed(3), r: n(0, 110) };
    if (kind === 'stash') { E.open = open; E.floor = r.int(2, 30); }
    if (kind === 'drop') { E.open = open; E.crash = crash; if (r.chance(.6)) { E.legs = Array.from({ length: r.int(1, 2) }, leg); E.at = n(-10, 40); } }
    const recv = n(60, 100), quiet = r.chance(.2);
    toast = null; play.set({ t: 'event', ...E }, quiet);
    play.all.get(E.id).recv = recv; // the client stamps the time itself; the test says when
    row('E', recv, quiet ? 1 : 0, E.id, E.kind, E.phase, E.text, E.x, E.y, E.z, E.r, E.open ? 1 : 0, E.crash ? 1 : 0, E.floor || 0, E.at || 0, E.legs?.length || 0, ...(E.legs || []).flatMap(L => [L.x0, L.z0, L.x1, L.z1, L.dur]));
    row('N', toast === null ? '-' : toast);
  }
  const marks = play.marks(now);
  row('M', now, marks.length);
  for (const m of marks) row('m', String(m.id), m.label, m.x, m.z, m.r || 0, m.near || 0, m.strong ? 1 : 0, m.moving ? 1 : 0);
  const a = n(0, 6.28), cam = { x: +(px - Math.sin(a) * 2).toFixed(3), z: +(pz - Math.cos(a) * 2).toFixed(3), dir: [+Math.sin(a).toFixed(4), 0, +Math.cos(a).toFixed(4)] };
  const t = play.target(cam);
  row('T', px, py, pz, cam.x, cam.z, cam.dir[0], cam.dir[2], t ? t.id : 0, t ? t.name : '-');
}
fs.writeFileSync(path.join(out, 'events_cases.tsv'), lines.join('\n') + '\n');
console.log(`event fixtures -> ${out}`);
