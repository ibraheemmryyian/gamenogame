// Outputs are never half-written and never change under a manifest that is already being served:
// data files carry a hash of their content in the name, manifests are written aside and renamed.
import fs from 'node:fs';
import path from 'node:path';
import { createHash } from 'node:crypto';
export function writeAtomic(file, data) {
  const tmp = `${file}.${process.pid}.tmp`; fs.writeFileSync(tmp, data);
  // Windows refuses the rename for a moment while a reader has the target open
  for (let k = 0; ; k++) { try { fs.renameSync(tmp, file); return; } catch (e) { if (k >= 40 || !/EPERM|EBUSY|EACCES/.test(e.code)) { fs.rmSync(tmp, { force: true }); throw e; } Atomics.wait(new Int32Array(new SharedArrayBuffer(4)), 0, 0, 50); } }
}
// dir/name.<hash>.ext below root -> the name relative to root
export function writeHashed(root, rel, data) {
  const e = path.extname(rel), h = createHash('sha1').update(data).digest('hex').slice(0, 8), out = `${rel.slice(0, -e.length)}.${h}${e}`, f = path.join(root, out);
  if (!fs.existsSync(f)) writeAtomic(f, data); return out;
}
// removes files in root/dir that neither the new nor the previous manifest names, so a page that is loading right now still finds its files
export function sweep(root, dir, ...manifests) { const keep = new Set(manifests.flatMap(m => JSON.stringify(m || {}).match(new RegExp(`${dir}/[^"]+`, 'g')) || [])); for (const f of fs.readdirSync(path.join(root, dir))) if (!keep.has(`${dir}/${f}`)) fs.rmSync(path.join(root, dir, f)); }
