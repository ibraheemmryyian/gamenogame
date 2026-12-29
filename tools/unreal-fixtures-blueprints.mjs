// What the blueprint building rules (unreal/Source/Z1/Building/Rules/Z1Blueprints) are tested against: ghosts,
// reasons, and what finished structures do to the map, as the web client (client/src/build.js) answers them.
// Each line is: op <tab> arguments... <tab> what the JavaScript answered.
//   node tools/unreal-fixtures-blueprints.mjs <outDir> [seed]     (unreal/Tests/blueprints_test.cpp runs this)
import fs from 'node:fs';
import path from 'node:path';
import { World } from '../shared/world.js';
import { RNG } from '../shared/rng.js';
import { BUILDABLES } from '../shared/buildables.js';
import { ITEMS } from '../shared/items.js';
import { N, HALF, EDGE, NF, DX, DZ, WORLD_SEED } from '../shared/constants.js';
import { WorldSync, placed, snap, whyNot, rotFromYaw, structCentre, costLines, buildNoise, BuildMode } from '../client/src/build.js';
import { structAction, Player } from '../client/src/player.js';

const out = process.argv[2];
if (!out) throw new Error('usage: node tools/unreal-fixtures-blueprints.mjs <outDir> [seed]');
fs.mkdirSync(out, { recursive: true });
const r = new RNG(Number(process.argv[3] || 5)), lines = [];
const emit = (...t) => lines.push(t.join('\t'));
const w = new World(WORLD_SEED), sync = new WorldSync(w), mode = new BuildMode(sync);
const DEFS = Object.keys(BUILDABLES);
const structLine = S => [S.id, S.def, S.x, S.z, S.node, S.rot, S.y, S.done, S.need, S.open ? 1 : 0].join(',');
const spot = p => p ? `${p.x},${p.z},${p.node},${p.rot}` : '-';

/** somewhere worth building: by a door or window on any storey, or out in the open */
function place() {
  if (r.chance(.6)) {
    const b = r.pick(w.buildings), f = r.chance(.6) ? 0 : r.int(0, b.floors - 1), x = r.int(-3, b.w + 2), z = r.int(-3, b.d + 2);
    const inside = x >= 0 && z >= 0 && x < b.w && z < b.d;
    return { node: inside ? w.bnode(b, f, x, z) : (b.z + z) * N + b.x + x };
  }
  const x = r.int(10, N - 10), z = r.int(10, N - 10); return { node: z * N + x };
}
let id = 1;
for (let scene = 0; scene < 260; scene++) {
  sync.reset(); emit('reset');
  const base = place().node, bx = w.cellX(base), bz = w.cellZ(base);
  for (let k = 0; k < 70; k++) {
    let node = base;
    for (let h = r.int(0, 7); h > 0; h--) { const m = w.neighbor(node, r.int(0, 3)); if (m >= 0) node = m; }
    const def = BUILDABLES[r.pick(DEFS)], yaw = r.range(-7, 7), px = w.worldX(node) + r.range(-.5, .5), pz = w.worldZ(node) + r.range(-.5, .5);
    const player = { x: px, z: pz, yaw, node }, aim = { x: px + r.range(-9, 9), z: pz + r.range(-9, 9) }, turn = r.int(0, 3);
    mode.start(def.id); mode.turn = turn; const g = mode.update(aim, player);
    emit('aim', def.id, aim.x, aim.z, turn, px, pz, yaw, node, `${spot(mode.at)}|${mode.at ? mode.reason || '' : ''}`);
    const at = mode.at;
    if (at && !mode.reason && r.chance(.75)) {
      const S = { id: id++, def: def.id, x: at.x, z: at.z, node: at.node, rot: at.rot, y: w.nodeY(at.node, w.worldX(at.node), w.worldZ(at.node)), need: Object.values(def.cost).reduce((a, b) => a + b, 0), open: false };
      S.done = r.chance(.85) ? S.need : r.int(0, S.need - 1); sync.setStruct(S);
      check('set', structLine(S), S);
      const c = structCentre(S, w); emit('centre', S.id, [c.x, c.y, c.z].map(v => v.toFixed(6)).join(','));
    } else if (sync.structs.size && r.chance(.5)) {
      const S = r.pick([...sync.structs.values()]), what = r.weighted([['remove', 2], ['toggle', 3], ['edge', 3], ['under', 1], ['finish', 2]]);
      const edges = placed(BUILDABLES[S.def], w, S)?.edges || [];
      if (what === 'remove') { sync.removeStruct(S.id); check('remove', String(S.id), S); }
      else if (what === 'toggle') { const T = { ...S, open: !S.open }; sync.setStruct(T); check('set', structLine(T), T); }
      else if (what === 'finish') { const T = { ...S, done: S.need }; sync.setStruct(T); check('set', structLine(T), T); }
      else if (edges.length) {
        const [n, d] = r.pick(edges), kind = r.pick([EDGE.OPEN, EDGE.DOOR, EDGE.DOOR_OPEN, EDGE.WINDOW_BROKEN, EDGE.STRUCT]);
        if (what === 'edge') sync.setEdge(n, d, kind); else sync.underEdge(n, d, kind);
        check(what, `${n},${d},${kind}`, S);
      }
    }
  }
}
/** what the map says around a structure after a change */
function check(op, arg, S) {
  const def = BUILDABLES[S.def], g = placed(def, w, S), seen = [];
  if (g) {
    for (const [n, d] of g.edges) { const m = w.neighbor(n, d); seen.push(`${w.edge(n, d)}/${m >= 0 ? w.edge(m, (d + 2) % 4) : '-'}`); }
    for (const c of g.cells) seen.push(w.flags[c] & NF.BLOCKED ? 'B' : '.');
  }
  emit(op, arg, seen.join(' '));
}

// ---- tower decks: who stands on one, and how far they can walk up there (the web client's own two methods)
for (let scene = 0; scene < 120; scene++) {
  sync.reset(); emit('reset');
  const def = BUILDABLES.tower, x = r.int(20, N - 30), z = r.int(20, N - 30), node = z * N + x;
  const S = { id: id++, def: 'tower', x, z, node, rot: r.int(0, 3), y: w.nodeY(node, w.worldX(node), w.worldZ(node)), need: 42, open: false };
  S.done = r.chance(.85) ? S.need : r.int(0, S.need - 1); sync.setStruct(S); check('set', structLine(S), S);
  for (let k = 0; k < 30; k++) {
    const px = x - HALF + r.range(-1.5, 4.5), pz = z - HALF + r.range(-1.5, 4.5), py = S.y + r.range(-1, 6), on = Player.prototype._deckAt.call({ sync }, px, py, pz);
    let walk = '';
    if (on) { const me = { deck: on, x: px, z: pz, world: w }, dx = r.range(-3, 3), dz = r.range(-3, 3); Player.prototype._walk.call(me, dx, dz); walk = `${dx}:${dz}|${me.x.toFixed(6)},${me.z.toFixed(6)}`; }
    emit('deck', px, py, pz, on ? walk.split('|')[0] : '-', on ? `${on.id}|${(on.y + def.deckY).toFixed(6)}|${walk.split('|')[1]}` : 'ground');
  }
}

// ---- words
for (let k = 0; k < 600; k++) {
  const def = BUILDABLES[r.pick(DEFS)], need = Object.values(def.cost).reduce((a, b) => a + b, 0);
  const S = { id: 1, def: def.id, done: r.chance(.8) ? need : r.int(0, need - 1), need, hp: r.chance(.4) ? def.hp : r.range(1, def.hp), fuel: r.chance(.3) ? 0 : r.range(0, 900), stock: r.chance(.5) ? 0 : r.int(1, 4), queue: r.int(0, 3), on: r.chance(.5), open: r.chance(.5), logs: r.int(0, 12) };
  const on = r.chance(.3), a = structAction(S, def, { deck: on ? { id: 1 } : null });
  emit('action', def.id, S.done, S.need, S.hp, S.fuel, S.stock, S.queue, S.on ? 1 : 0, S.open ? 1 : 0, on ? 1 : 0, S.logs, `${a.name}|${a.verb || ''}|${a.detail}|${a.act || ''}`);
}
for (const def of Object.values(BUILDABLES)) {
  for (let k = 0; k < 12; k++) {
    const inv = Object.keys(def.cost).concat('cloth').map(i => r.chance(.6) ? [i, r.int(1, 14)] : null);
    emit('cost', def.id, inv.filter(Boolean).map(e => e.join(':')).join(',') || '-', costLines(def.cost, inv).map(c => `${c.id}=${c.name}=${c.need}=${c.have}=${c.ok ? 1 : 0}`).join(';'));
  }
  const n = buildNoise(def); emit('noise', def.id, `${n.blows}|${n.name || ''}`);
}
for (let y = -7; y <= 7; y += .05) emit('yaw', y, rotFromYaw(y));

fs.writeFileSync(path.join(out, 'blueprints.trace'), lines.join('\n') + '\n');
if (process.env.TRACE_STATS) {
  const by = new Map();
  for (const l of lines) { const t = l.split('\t'), why = t[0] === 'aim' ? `aim ${t[t.length - 1].split('|')[1] || (t[t.length - 1].startsWith('-') ? 'none' : 'fits')}` : t[0]; by.set(why, (by.get(why) || 0) + 1); }
  console.log([...by].map(([k, v]) => `${k}=${v}`).join('\n'));
}
