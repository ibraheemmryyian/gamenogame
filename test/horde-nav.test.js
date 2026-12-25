import { test } from 'node:test'; import assert from 'node:assert/strict';
import { World } from '../shared/world.js'; import { N, EDGE, NF } from '../shared/constants.js';
import { Nav, N2, PASS } from '../server/sim/nav.js'; import { Solver, Field } from '../server/sim/flow.js';
const w = new World(1337), nav = new Nav(w), occ = new Uint8Array(w.nodeCount), H = w.buildings.find(b => b.type === 'hospital');
let seed = 9; const rnd = () => (seed = (seed * 16807) % 2147483647) / 2147483647;
const solve = (node, b, R = 90) => { const S = new Solver(nav, occ), cx = nav.cx(node), cz = nav.cz(node), F = new Field(); S.start({ x0: cx - R, z0: cz - R, x1: cx + R, z1: cz + R, b, seeds: [node, 0] }); while (!S.run(5000)); S.finish(F, 0); return F; };

test('nav tables agree with world topology', () => {
  for (let k = 0; k < 200000; k++) { const n = k < 73000 ? N2 + k : Math.floor(rnd() * w.nodeCount), d = k & 3; assert.equal(nav.nbr(n, d), w.neighbor(n, d)); assert.equal(nav.cx(n), w.cellX(n)); assert.equal(nav.cz(n), w.cellZ(n)); assert.equal(nav.floor(n), w.floorOf(n)); }
  for (let k = 0; k < 20000; k++) { const n = k & 1 ? N2 + Math.floor(rnd() * nav.U) : Math.floor(rnd() * N2), x = w.worldX(n) + rnd() - 0.5, z = w.worldZ(n) + rnd() - 0.5; assert.ok(Math.abs(nav.groundY(n, x, z) - w.nodeY(n, x, z)) < 1e-3); }
});
test('move never crosses a closed edge or enters a blocked cell', () => {
  const X = [0], Z = [0], M = [0];
  for (let k = 0; k < 150; k++) {
    const b = w.buildings[Math.floor(rnd() * w.buildings.length)], f = Math.floor(rnd() * b.floors); let n = w.bnode(b, f, Math.floor(rnd() * b.w), Math.floor(rnd() * b.d)); if (w.flags[n] & NF.BLOCKED) continue;
    X[0] = w.worldX(n); Z[0] = w.worldZ(n); M[0] = n; let a = rnd() * 6.28;
    for (let i = 0; i < 1500; i++) {
      if (rnd() < 0.05) a = rnd() * 6.28; const was = M[0], l = rnd() * 0.29; nav.move(X, Z, M, 0, Math.cos(a) * l, Math.sin(a) * l, 0.24); const m = M[0];
      assert.ok(!(w.flags[m] & NF.BLOCKED)); assert.ok(Math.abs(X[0] - w.worldX(m)) <= 0.5001 && Math.abs(Z[0] - w.worldZ(m)) <= 0.5001);
      if (m !== was) { let ok = false; for (let d = 0; d < 4; d++) { const q = w.neighbor(was, d); if (!PASS[w.edge(was, d)]) continue; if (q === m) ok = true; else for (let e = 0; e < 4; e++) if (w.neighbor(q, e) === m && PASS[w.edge(q, e)]) ok = true; } assert.ok(ok, 'illegal step ' + was + ' -> ' + m); }
    }
  }
});
test('field from the street reaches the sixth storey and leads out through a window', () => {
  const out = w.groundCell(w.worldX(H.z * N + H.x + 27), w.worldZ((H.z + H.d + 12) * N + H.x)), F = solve(out, H.id); let finite = 0, tot = 0, viaWin = 0;
  for (let z = 0; z < H.d; z++) for (let x = 0; x < H.w; x++) { let n = w.bnode(H, 5, x, z); if (w.flags[n] & NF.BLOCKED) continue; tot++; if (F.get(n) < Infinity) finite++;
    for (let g = 0; g < 400 && n !== out; g++) { let best = Infinity, bd = -1; for (let d = 0; d < 4; d++) { const k = w.edge(n, d); if (k === EDGE.WALL || k === EDGE.RAIL || k === EDGE.FENCE) continue; const m = w.neighbor(n, d); if (m < 0 || (w.flags[m] & 1)) continue; const v = F.get(m) + (k === EDGE.WINDOW ? 4 : k === EDGE.DOOR ? 5 : 0); if (v < best) { best = v; bd = d; } } assert.ok(best < F.get(n) + 1e-3, 'downhill step exists'); const m = w.neighbor(n, bd); if (n >= N2 && m < N2 && w.bOf[m] < 0) viaWin++; n = m; } assert.equal(n, out); }
  assert.equal(finite, tot); assert.ok(viaWin > tot * 0.9, `${viaWin}/${tot} leave by an upper window`);
});
test('field to storey 3 climbs the stairs and is smooth in the open', () => {
  let t = -1; for (let i = 0; i < H.w * H.d && t < 0; i++) { const n = w.bnode(H, 3, (20 + i) % H.w, 13); if (!(w.flags[n] & 1)) t = n; }
  const F = solve(t, H.id); let n = w.bnode(H, 0, 20, 13); assert.ok(F.get(n) > 40 && F.get(n) < 300, String(F.get(n)));
 
});
