// MakeHuman data readers: base mesh, morph targets, .mhclo proxies, .mhmat materials, rig weights.
import fs from 'node:fs';
import path from 'node:path';

const lines = f => fs.readFileSync(f, 'utf8').split(/\r?\n/);
// -> {pos:Float64Array, uv:[], faces:[{v:[],t:[],g}]}
export function readObj(file) {
  const pos = [], uv = [], faces = []; let g = '';
  for (const l of lines(file)) {
    const p = l.trim().split(/\s+/);
    if (p[0] === 'v') pos.push(+p[1], +p[2], +p[3]);
    else if (p[0] === 'vt') uv.push(+p[1], +p[2]);
    else if (p[0] === 'g') g = p[1] || '';
    else if (p[0] === 'f') {
      const v = [], t = [];
      for (const c of p.slice(1)) { const [a, b] = c.split('/'); v.push(+a - 1); t.push(b ? +b - 1 : 0); }
      faces.push({ v, t, g });
    }
  }
  if (!uv.length) uv.push(0, 0);
  return { pos: Float64Array.from(pos), uv: Float64Array.from(uv), faces };
}
export function addTarget(pos, file, w) {
  if (!w) return;
  if (!fs.existsSync(file)) { console.log('  missing target ' + path.basename(file)); return; }
  for (const l of lines(file)) {
    if (!l || l[0] === '#') continue;
    const p = l.trim().split(/\s+/); if (p.length < 4) continue;
    const i = +p[0] * 3; pos[i] += +p[1] * w; pos[i + 1] += +p[2] * w; pos[i + 2] += +p[3] * w;
  }
}
const tri3 = x => ({ min: Math.max(0, 1 - 2 * x), average: 1 - Math.abs(2 * x - 1), max: Math.max(0, 2 * x - 1) });
export function shapeBody(base, dataDir, s) {
  const pos = Float64Array.from(base.pos), T = (n, w) => w > 1e-3 && addTarget(pos, path.join(dataDir, 'targets', n + '.target'), w);
  const age = { young: 1 - s.old, old: s.old }, mu = tri3(s.muscle), we = tri3(s.weight);
  for (const a in age) {
    for (const r in s.race) T(`macrodetails/${r}-${s.sex}-${a}`, age[a] * s.race[r]);
    for (const m in mu) for (const w in we) T(`macrodetails/universal-${s.sex}-${a}-${m}muscle-${w}weight`, age[a] * mu[m] * we[w]);
  }
  for (const [n, w] of Object.entries(s.details || {})) T(n, w);
  return pos;
}
export function readMhclo(file) {
  const c = { refs: [], del: new Set(), scale: [null, null, null], obj: '', mat: '', zDepth: 50 }; let mode = '';
  for (const l of lines(file)) {
    const s = l.trim(); if (!s || s[0] === '#') continue;
    const p = s.split(/\s+/);
    if (/^[a-z_]/i.test(p[0]) && !/^-?\d/.test(p[0])) {
      const key = p[0]; if (/^(verts|delete_verts|weights)$/.test(key)) mode = key; // single-line settings may sit inside the vertex list
      if (key === 'obj_file') c.obj = p.slice(1).join(' '); else if (key === 'material') c.mat = p.slice(1).join(' ');
      else if (/^[xyz]_scale$/.test(key)) c.scale['xyz'.indexOf(key[0])] = [+p[1], +p[2], +p[3]];
      // newer MakeClothes files give a left and right box per axis instead (vertex pair + their reference coordinates); both sides are mirrored, so one is enough
      else if (/^(l_|r_)?shear_[xyz]$/.test(key)) c.scale['xyz'.indexOf(key.at(-1))] ??= [+p[1], +p[2], Math.abs(+p[3] - +p[4])];
      else if (key === 'z_depth') c.zDepth = +p[1];
      continue;
    }
    if (mode === 'verts') {
      if (p.length === 1) c.refs.push({ i: [+p[0]], w: [1], d: [0, 0, 0] });
      else if (p.length >= 9) c.refs.push({ i: [+p[0], +p[1], +p[2]], w: [+p[3], +p[4], +p[5]], d: [+p[6], +p[7], +p[8]] });
      else if (p.length >= 6) c.refs.push({ i: [+p[0], +p[1], +p[2]], w: [+p[3], +p[4], +p[5]], d: [0, 0, 0] });
    } else if (mode === 'delete_verts') {
      for (let k = 0; k < p.length; k++) {
        if (p[k + 1] === '-') { for (let q = +p[k]; q <= +p[k + 2]; q++) c.del.add(q); k += 2; } else if (/^\d+$/.test(p[k])) c.del.add(+p[k]);
      }
    }
  }
  return c;
}
export function fitMhclo(c, bodyPos) {
  // the offsets are in the author's units: without a reference length they cannot be used
  const need = c.refs.some(r => r.d.some(Boolean)); if (need && c.scale.some(s => !s)) throw new Error('mhclo has offsets but no scale or shear reference: ' + c.obj);
  const S = c.scale.map((s, a) => s ? Math.abs(bodyPos[s[0] * 3 + a] - bodyPos[s[1] * 3 + a]) / s[2] : 1);
  const out = new Float64Array(c.refs.length * 3);
  c.refs.forEach((r, k) => { for (let a = 0; a < 3; a++) { let v = r.d[a] * S[a]; r.i.forEach((i, q) => { v += r.w[q] * bodyPos[i * 3 + a]; }); out[k * 3 + a] = v; } });
  return out;
}
export function readMhmat(file) {
  const m = {}; if (!fs.existsSync(file)) return m;
  for (const l of lines(file)) { const p = l.trim().split(/\s+/); if (p.length > 1 && p[0][0] !== '#' && p[0][0] !== '/') m[p[0]] = p.slice(1).join(' '); }
  m.dir = path.dirname(file); return m;
}
// find an asset folder's file by basename anywhere below the given roots
export function findFile(roots, name) {
  for (const r of roots) {
    const st = [r];
    while (st.length) { const d = st.pop(); for (const e of fs.existsSync(d) ? fs.readdirSync(d, { withFileTypes: true }) : []) { const f = path.join(d, e.name); if (e.isDirectory()) st.push(f); else if (e.name.toLowerCase() === name.toLowerCase()) return f; } }
  }
  return null;
}
