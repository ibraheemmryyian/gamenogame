// Downloads every source asset into assets-src/. Resumable: existing files are skipped.
// usage: node tools/fetch-assets.mjs [ph|mh|cmu|packs|pack=<name> ...]
import { inside, polyUrl, selfCheck } from './lib/safe.mjs';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import * as S from './sources.mjs';
import { download, downloadBig, fetchBuf, pool } from './lib/net.mjs';
import { extractZip } from './lib/zip.mjs';

selfCheck(); // the guards on file names and addresses work, or nothing is fetched
const SRC = path.join(path.dirname(fileURLToPath(import.meta.url)), '..', 'assets-src');
const args = process.argv.slice(2), only = args.filter(a => a.startsWith('pack=')).map(a => a.slice(5));
const want = new Set(args.map(a => a.split('=')[0].replace(/^pack$/, 'packs'))), on = k => !want.size || want.has(k);
const log = s => console.log(s), errs = [];

async function phInfo(id) {
  const f = path.join(SRC, 'ph', 'info', id + '.json');
  if (!fs.existsSync(f)) { fs.mkdirSync(path.dirname(f), { recursive: true }); fs.writeFileSync(f, await fetchBuf('https://api.polyhaven.com/files/' + id)); }
  return JSON.parse(fs.readFileSync(f, 'utf8'));
}
async function ph() {
  const jobs = [];
  errs.push(...await pool(Object.entries(S.PH_MODELS), 6, async ([id, res]) => {
    const j = await phInfo(id), g = j.gltf?.[res]?.gltf || j.gltf?.['1k']?.gltf;
    if (!g) throw new Error('no gltf for ' + id);
    const dir = path.join(SRC, 'ph', 'models', id);
    jobs.push([polyUrl(g.url), path.join(dir, id + '.gltf'), g.size]);
    for (const [p, v] of Object.entries(g.include || {})) jobs.push([polyUrl(v.url), inside(dir, p), v.size]);
  }));
  errs.push(...await pool([...new Set(Object.values(S.PH_TEXTURES))], 6, async id => {
    const j = await phInfo(id), dir = path.join(SRC, 'ph', 'textures', id);
    for (const [key, out] of [['Diffuse', 'diff'], ['nor_gl', 'nor'], ['arm', 'arm']]) {
      const e = j[key]?.['1k']?.jpg; if (!e) { log(`  ${id}: no ${key}`); continue; }
      jobs.push([polyUrl(e.url), path.join(dir, out + '.jpg'), e.size]);
    }
  }));
  errs.push(...await pool(Object.entries(S.PH_HDRIS), 3, async ([name, id]) => {
    const e = (await phInfo(id)).hdri['2k'].hdr; jobs.push([polyUrl(e.url), path.join(SRC, 'ph', 'hdri', name + '.hdr'), e.size]);
  }));
  jobs.sort((a, b) => a[2] - b[2]);
  log(`poly haven: ${jobs.length} files, ${(jobs.reduce((s, j) => s + (j[2] || 0), 0) / 1e6) | 0} MB`);
  let n = 0;
  errs.push(...await pool(jobs, 8, async ([u, f, s]) => { await download(u, f, s); if (++n % 100 === 0) log(`  poly haven ${n}/${jobs.length}`); }));
}
async function mh() {
  const f = ['3dobjs/base.obj', 'rigs/default.mhskel', 'rigs/default_weights.mhw', 'eyes/high-poly/high-poly.mhclo', 'eyes/high-poly/high-poly.obj', 'eyes/materials/brown_eye.png', 'eyes/low-poly/low-poly.mhclo', 'eyes/low-poly/low-poly.obj'];
  const T = n => f.push('targets/' + n + '.target');
  for (const g of ['male', 'female']) for (const a of ['young', 'old']) {
    for (const r of ['african', 'asian', 'caucasian']) T(`macrodetails/${r}-${g}-${a}`);
    for (const m of ['min', 'average', 'max']) for (const w of ['min', 'average', 'max']) {
      T(`macrodetails/universal-${g}-${a}-${m}muscle-${w}weight`);
    }
  }
  for (const n of S.MH_DETAILS) T(n);
  errs.push(...await pool(f, 8, p => download(S.MH_BASE + p, path.join(SRC, 'mh', 'data', p))));
}
async function cmu() {
  errs.push(...await pool(S.CMU, 8, t => download(`${S.CMU_BASE}${t.split('_')[0].padStart(3, '0')}/${t}.bvh`, path.join(SRC, 'cmu', t + '.bvh'))));
}
async function packs() {
  errs.push(...await pool(Object.entries(S.MH_PACKS), 4, async ([name, lic]) => {
    if (only.length && !only.includes(name)) return;
    const zip = path.join(SRC, 'mh', 'zips', name + '.zip'), dir = path.join(SRC, 'mh', 'packs', name), done = path.join(dir, '.done');
    if (fs.existsSync(done)) return;
    await downloadBig(S.MH_HOSTS.map(h => `${h}${name}/${name}_${lic}.zip`), zip, log);
    fs.rmSync(dir, { recursive: true, force: true });
    log(`  ${name}: ${extractZip(zip, dir)} files`); fs.writeFileSync(done, '');
  }));
}
const t0 = Date.now();
await Promise.all([on('ph') && ph(), on('mh') && mh(), on('cmu') && cmu(), on('packs') && packs()]);
log(`fetch done in ${((Date.now() - t0) / 1000) | 0}s, ${errs.length} failures`);
if (errs.length) process.exitCode = 1;
